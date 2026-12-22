#include <glyphfall/control.hpp>
#include <glyphfall/policy.hpp>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <windows.h>
#include <dwmapi.h>
#include <tlhelp32.h>
#include <wtsapi32.h>

namespace gf {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// Compare Win32 image paths without depending on the user's current language.
// Do not resolve through the filesystem (the program may have been removed).
std::string key(Path path) {
    auto s = path.lexically_normal().native();
    if (s.starts_with(LR"(\\?\UNC\)"))
        s = L"\\\\" + s.substr(8);
    else if (s.starts_with(LR"(\\?\)"))
        s.erase(0, 4);
    int count = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, s.data(),
                              int(s.size()), nullptr, 0, nullptr, nullptr, 0);
    if (!count)
        return {};
    std::wstring folded(count, L'\0');
    if (!LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, s.data(),
                       int(s.size()), folded.data(), count, nullptr, nullptr, 0))
        return {};
    auto bytes = Path(folded).u8string();
    return {bytes.begin(), bytes.end()};
}

Path executable(DWORD pid) {
    DWORD size = 32768;
    std::wstring buf(size, L'\0');
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return {};
    BOOL ok = QueryFullProcessImageNameW(process, 0, buf.data(), &size);
    CloseHandle(process);
    return ok ? Path(buf.substr(0, size)) : Path{};
}

struct Region {
    HRGN value;
    ~Region() { DeleteObject(value); }
};
struct Survey {
    Conditions& state;
    const Policy& policy;
    MONITORINFO primary{};
    Region remaining{nullptr};
    HWND foreground = GetForegroundWindow();
    std::map<DWORD, Application> apps;
    DWORD session = 0;
    bool accurate = true;

    Survey(Conditions& state, const Policy& policy) : state(state), policy(policy) {}

    void window(HWND hwnd) {
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd) || hwnd == GetShellWindow() ||
            hwnd == GetDesktopWindow() || (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) &
                (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TOOLWINDOW)))
            return;
        DWORD cloaked = 0;
        DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
        if (cloaked)
            return;
        wchar_t cls[256]{};
        GetClassNameW(hwnd, cls, 256);
        for (auto excluded : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"})
            if (wcscmp(cls, excluded) == 0)
                return;
        RECT frame{}, intersection{};
        if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof frame))
            && !GetWindowRect(hwnd, &frame))
            return;
        if (!IntersectRect(&intersection, &frame, &primary.rcMonitor))
            return;
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (!pid || pid == GetCurrentProcessId() || siblingProcess(pid, L"glyphfall-gui.exe"))
            return;
        auto& app = apps[pid];
        app.focused |= hwnd == foreground;
        bool fills = EqualRect(&intersection, &primary.rcMonitor);
        bool zoomed = IsZoomed(hwnd);
        bool framed = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
        app.fullscreen |= fills && !(zoomed && framed);
        app.maximized |= zoomed && (!fills || framed);

        // Subtract the union of opaque visible regions from the work area so
        // tiled windows count, gaps don't, and the taskbar is never required.
        Region opaque{CreateRectRgnIndirect(&frame)};
        Region shape{CreateRectRgn(0, 0, 0, 0)};
        RECT outer{};
        if (GetWindowRgn(hwnd, shape.value) != ERROR && GetWindowRect(hwnd, &outer)) {
            OffsetRgn(shape.value, outer.left, outer.top);
            CombineRgn(opaque.value, opaque.value, shape.value, RGN_AND);
        }
        if (CombineRgn(remaining.value, remaining.value, opaque.value, RGN_DIFF) == ERROR)
            accurate = false;
    }

    void includeBackgroundApps() {
        // Query full image paths only for matching basenames, including apps
        // without a main window. Inaccessible processes can still match by name.
        std::vector<std::string> names;
        for (auto& rule : policy.rules) {
            if (!rule.enabled)
                continue;
            auto i = rule.path.find_last_of("/\\");
            names.push_back(rule.path.substr(i + 1));
        }
        if (names.empty())
            return;
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return;
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof entry;
        for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry)) {
            DWORD pid = entry.th32ProcessID, sid;
            auto name = key(entry.szExeFile);
            if (std::ranges::find(names, name) == names.end() || pid == GetCurrentProcessId() ||
                !ProcessIdToSessionId(pid, &sid) || sid != session ||
                siblingProcess(pid, L"glyphfall-gui.exe"))
                continue;
            auto& app = apps[pid];
            app.filename = name;
            app.path = key(executable(pid));
        }
        CloseHandle(snapshot);
    }

    void sample() {
        state.apps.clear();
        state.covered = false;
        primary.cbSize = sizeof primary;
        ProcessIdToSessionId(GetCurrentProcessId(), &session);
        if (GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &primary)) {
            remaining.value = CreateRectRgnIndirect(&primary.rcWork);
            BOOL ok = EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
                try {
                    reinterpret_cast<Survey*>(param)->window(hwnd);
                    return TRUE;
                } catch (...) {
                    return FALSE;
                }
            }, reinterpret_cast<LPARAM>(this));
            RECT bounds{};
            state.covered = ok && accurate && GetRgnBox(remaining.value, &bounds) == NULLREGION;
        }
        includeBackgroundApps();
        for (auto& [_, app] : apps)
            state.apps.push_back(std::move(app));
    }
};
} // namespace

struct PowerMonitor::Impl {
    Policy policy;
    Conditions state;
    Decision result;
    bool manual = false, urgent = true;
    Clock::time_point next{}, checkConfig{};
    std::filesystem::file_time_type modified{};
    Path config = xdgPath(false).parent_path() / "performance.json";
    HWND window = nullptr;
    HWINEVENTHOOK foreground = nullptr;
    HPOWERNOTIFY display = nullptr;
    // One daemon event loop per session. Out-of-context callbacks arrive on
    // the registering thread, without loading code into any target process.
    static inline thread_local Impl* monitor = nullptr;
    static constexpr wchar_t className[] = L"Glyphfall.Power";

    static LRESULT CALLBACK dispatch(HWND hwnd, UINT message, WPARAM what, LPARAM data) {
        auto* self = monitor;
        if (!self)
            return DefWindowProcW(hwnd, message, what, data);
        if (message == WM_WTSSESSION_CHANGE) {
            if (what == WTS_SESSION_LOCK || what == WTS_SESSION_UNLOCK)
                self->state.locked = what == WTS_SESSION_LOCK;
            self->urgent = true;
        } else if (message == WM_POWERBROADCAST) {
            if (what == PBT_APMSUSPEND)
                self->state.suspended = true;
            if (what == PBT_APMRESUMEAUTOMATIC || what == PBT_APMRESUMESUSPEND)
                self->state.suspended = false;
            if (what == PBT_POWERSETTINGCHANGE && data) {
                auto* setting = reinterpret_cast<POWERBROADCAST_SETTING*>(data);
                if (setting->PowerSetting == GUID_SESSION_DISPLAY_STATUS &&
                    setting->DataLength == sizeof(DWORD))
                    self->state.displayOff = setting->Data[0] == 0;
            }
            self->urgent = true;
            return TRUE;
        }
        return DefWindowProcW(hwnd, message, what, data);
    }
    static void CALLBACK changed(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
        if (monitor)
            monitor->next = Clock::now() + 150ms;
    }
    Impl() {
        WNDCLASSW cls{};
        cls.lpfnWndProc = dispatch;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = className;
        RegisterClassW(&cls);
        monitor = this;
        window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, className, L"", WS_POPUP,
                                 0, 0, 0, 0, nullptr, nullptr, cls.hInstance, nullptr);
        if (window) {
            WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
            display = RegisterPowerSettingNotification(window, &GUID_SESSION_DISPLAY_STATUS,
                                                       DEVICE_NOTIFY_WINDOW_HANDLE);
        }
        foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                     changed, 0, 0, WINEVENT_OUTOFCONTEXT);
        LPWSTR info = nullptr;
        DWORD bytes = 0;
        if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION,
                                        WTSSessionInfoEx, &info, &bytes)) {
            auto* session = reinterpret_cast<WTSINFOEXW*>(info);
            if (bytes >= sizeof(WTSINFOEXW) && session->Level == 1)
                state.locked = session->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK;
            WTSFreeMemory(info);
        }
    }
    ~Impl() {
        if (foreground)
            UnhookWinEvent(foreground);
        if (display)
            UnregisterPowerSettingNotification(display);
        if (window) {
            WTSUnRegisterSessionNotification(window);
            DestroyWindow(window);
        }
        UnregisterClassW(className, GetModuleHandleW(nullptr));
        monitor = nullptr;
    }
    void reload() {
        std::error_code ec;
        auto stamp = std::filesystem::last_write_time(config, ec);
        if (ec == std::errc::no_such_file_or_directory) {
            modified = {};
            policy = {};
        } else if (!ec && modified != stamp) {
            try {
                std::ifstream input(config);
                auto update = parsePolicy(Json::parse(input));
                for (auto& rule : update.rules) {
                    Path path = pathFromUtf8(rule.path);
                    rule.path = key(rule.filenameOnly ? path.filename() : path);
                    if (rule.path.empty())
                        rule.enabled = false;
                }
                policy = std::move(update);
                modified = stamp;
            } catch (const std::exception&) {
                // Keep the last valid snapshot. The editor reports parse errors.
            }
        }
    }
    Decision evaluate(bool manualPause) {
        auto now = Clock::now();
        if (!urgent && now < next && now < checkConfig && manualPause == manual)
            return result;
        if (now >= checkConfig) {
            reload();
            checkConfig = now + 2s;
        }
        SYSTEM_POWER_STATUS power{};
        if (GetSystemPowerStatus(&power)) {
            state.battery = power.ACLineStatus == 0;
            state.saver = power.SystemStatusFlag == 1;
        }
        if (!state.locked && !state.suspended && !state.displayOff)
            Survey(state, policy).sample();
        manual = manualPause;
        urgent = false;
        next = now + 1s;
        result = decide(policy, state, manualPause);
        return result;
    }
};
PowerMonitor::PowerMonitor() : p(std::make_unique<Impl>()) {}
PowerMonitor::~PowerMonitor() = default;
Decision PowerMonitor::evaluate(bool manualPause) { return p->evaluate(manualPause); }
} // namespace gf
