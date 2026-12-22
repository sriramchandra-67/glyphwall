#include <glyphfall/control.hpp>
#include <glyphfall/tray.hpp>
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <deque>
#include <mutex>
#include <thread>

namespace gf {
namespace {
// Localized OS error messages can contain malformed UTF-8. Never let a tooltip
// conversion unwind through the render loop, and only convert what can fit.
std::wstring tooltip(const std::string& value) {
    wchar_t text[128];
    int n = MultiByteToWideChar(CP_UTF8, 0, value.data(),
                                int(std::min<size_t>(value.size(), 128)), text, 128);
    return {text, size_t(n)};
}
} // namespace

bool notifyPicker(unsigned message, bool waitForExit) {
    auto name = sessionName() + L"-picker";
    HWND window = FindWindowExW(HWND_MESSAGE, nullptr, name.c_str(), nullptr);
    DWORD pid = 0;
    if (!window || !GetWindowThreadProcessId(window, &pid) ||
        !siblingProcess(pid, L"glyphfall-gui.exe"))
        return waitForExit; // Nothing from this installation needs closing.
    if (message == showPicker)
        AllowSetForegroundWindow(pid);
    HANDLE process = waitForExit ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
    if (waitForExit && !process)
        return false;
    bool sent = PostMessageW(window, message, 0, 0);
    if (process) {
        sent = sent && WaitForSingleObject(process, 10000) == WAIT_OBJECT_0;
        CloseHandle(process);
    }
    return sent;
}

struct Tray::Impl {
    static constexpr UINT callback = WM_APP + 1;
    static constexpr UINT refresh = WM_APP + 2;
    const DWORD owner = GetCurrentThreadId();
    const UINT restart = RegisterWindowMessageW(L"TaskbarCreated");
    const bool offline;
    HWND window = nullptr;
    NOTIFYICONDATAW icon{};
    bool installed = false;
    HANDLE ownership = nullptr;
    std::mutex mutex;
    std::deque<std::string> commands;
    std::wstring label;
    bool paused = false, navigate = false, retry = false;
    std::jthread worker;

    explicit Impl(bool offline) : offline(offline) {
        if (_wgetenv(L"GF_TEST_HOME"))
            return;
        // Shell menu tracking has its own pump, so an open menu cannot stall playback.
        worker = std::jthread([this](std::stop_token token) {
            WNDCLASSW wc{};
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"Glyphfall.Tray";
            wc.lpfnWndProc = procedure;
            RegisterClassW(&wc);
            auto handle = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"Glyphfall", WS_POPUP,
                                          0, 0, 0, 0, nullptr, nullptr, wc.hInstance, this);
            if (!handle)
                return;
            {
                std::lock_guard guard(mutex);
                window = handle;
            }
            icon.cbSize = sizeof(icon);
            icon.hWnd = handle;
            icon.uID = 1;
            icon.uCallbackMessage = callback;
            icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
            icon.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
            if (!icon.hIcon)
                icon.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
            publish();
            MSG msg{};
            while (!token.stop_requested() && GetMessageW(&msg, nullptr, 0, 0) > 0)
                DispatchMessageW(&msg);
            if (installed)
                Shell_NotifyIconW(NIM_DELETE, &icon);
            if (ownership)
                CloseHandle(ownership);
            {
                std::lock_guard guard(mutex);
                window = nullptr;
            }
            DestroyWindow(handle);
        });
    }
    ~Impl() {
        worker.request_stop();
        std::lock_guard guard(mutex);
        if (window) {
            PostMessageW(window, WM_CANCELMODE, 0, 0);
            PostMessageW(window, WM_CLOSE, 0, 0);
        }
    }

    void publish() {
        if (!ownership) {
            auto key = L"Local\\" + sessionName() + L"-tray";
            ownership = CreateMutexW(nullptr, FALSE, key.c_str());
            if (!ownership || GetLastError() == ERROR_ALREADY_EXISTS) {
                if (ownership)
                    CloseHandle(ownership);
                ownership = nullptr;
                SetTimer(icon.hWnd, 1, 1000, nullptr);
                return;
            }
        }
        {
            std::lock_guard guard(mutex);
            auto tip = label.empty() ? L"Glyphfall" : label.c_str();
            wcsncpy_s(icon.szTip, tip, _TRUNCATE);
        }
        installed = Shell_NotifyIconW(installed ? NIM_MODIFY : NIM_ADD, &icon);
        if (installed)
            KillTimer(icon.hWnd, 1);
        else
            SetTimer(icon.hWnd, 1, 2000, nullptr);
    }
    void open() {
        if (!notifyPicker(showPicker))
            launchSibling(L"glyphfall-gui.exe", L"");
    }
    void menu() {
        auto menu = CreatePopupMenu();
        std::string pauseAction;
        {
            std::lock_guard guard(mutex);
            AppendMenuW(menu, MF_DISABLED, 0, label.c_str());
            AppendMenuW(menu, MF_STRING, 1, L"Open Glyphfall");
            if (!offline) {
                auto flags = navigate ? MF_STRING : MF_GRAYED;
                AppendMenuW(menu, flags, 2, L"Previous");
                AppendMenuW(menu, flags, 3, L"Next");
                AppendMenuW(menu, MF_STRING, 4, paused ? L"Resume" : L"Pause");
                pauseAction = paused ? "resume" : "pause";
                if (retry)
                    AppendMenuW(menu, MF_STRING, 5, L"Retry desktop attachment");
            }
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 6, L"Exit Glyphfall");
        }
        SetMenuDefaultItem(menu, 1, FALSE);
        POINT cursor{};
        GetCursorPos(&cursor);
        SetForegroundWindow(icon.hWnd);
        auto choice = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                     cursor.x, cursor.y, 0, icon.hWnd, nullptr);
        DestroyMenu(menu);
        PostMessageW(icon.hWnd, WM_NULL, 0, 0);
        if (choice == 1)
            open();
        else if (choice >= 2 && choice <= 6) {
            std::string actions[] = {"prev", "next", pauseAction, "retry", "stop"};
            // Let an in-flight Apply finish or cancel before the daemon disappears.
            // The offline tray already runs in the picker process and must never wait on itself.
            if (choice == 6)
                notifyPicker(exitPicker, !offline);
            std::lock_guard guard(mutex);
            commands.push_back(actions[choice - 2]);
            PostThreadMessageW(owner, WM_NULL, 0, 0);
        }
    }
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(window, GWLP_USERDATA,
                              LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto self = reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (self) {
            if (message == self->restart) {
                self->installed = false;
                self->publish();
                return 0;
            }
            if (message == refresh || message == WM_TIMER) {
                self->publish();
                return 0;
            }
            if (message == callback) {
                if (l == WM_LBUTTONUP)
                    self->open();
                if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU)
                    self->menu();
                return 0;
            }
            if (message == WM_CLOSE) {
                PostQuitMessage(0);
                return 0;
            }
        }
        return DefWindowProcW(window, message, w, l);
    }
};

Tray::Tray(bool offline) : p(std::make_unique<Impl>(offline)) {}
Tray::~Tray() = default;

void Tray::update(const Json& status) {
    auto reason = status.value("reason", "");
    auto error = status.value("host_error", "");
    auto note = error.empty() ? status.value("last_error", "") : error;
    bool manual = status.value("manual_paused", false);
    if (reason.empty())
        reason = status.value("paused", false) ? "Paused" : "Running";
    if (p->offline)
        reason = "Picker only";
    std::wstring label = L"Glyphfall · " + tooltip(reason);
    if (!note.empty())
        label += L" · " + tooltip(note);
    std::lock_guard guard(p->mutex);
    p->paused = manual;
    p->retry = !error.empty();
    p->navigate = status.value("playlist_count", 0) > 1;
    if (label != p->label) {
        p->label = std::move(label);
        if (p->window)
            PostMessageW(p->window, Impl::refresh, 0, 0);
    }
}

std::string Tray::takeCommand() {
    std::lock_guard guard(p->mutex);
    if (p->commands.empty())
        return {};
    auto command = std::move(p->commands.front());
    p->commands.pop_front();
    return command;
}
} // namespace gf
