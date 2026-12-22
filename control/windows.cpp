#include <glyphfall/control.hpp>
#include <windows.h>
#include <sddl.h>
#include <shlobj.h>
#include <algorithm>
#include <deque>
#include <iostream>
#include <mutex>
#include <thread>

namespace gf {
namespace {
constexpr DWORD limit = 65536;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

[[noreturn]] void fail(const char* action, DWORD code = GetLastError()) {
    throw std::system_error(int(code), std::system_category(), action);
}

struct Close {
    void operator()(HANDLE handle) const {
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }
};
using Handle = std::unique_ptr<void, Close>;

Handle event() {
    Handle result(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!result)
        fail("Create IPC event");
    return result;
}

Path applicationDirectory() {
    std::wstring path(32768, 0);
    DWORD n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
    if (!n || n == path.size())
        fail("Resolve executable");
    path.resize(n);
    return Path(path).parent_path();
}

std::wstring logonSid(HANDLE process = GetCurrentProcess()) {
    HANDLE raw;
    if (!OpenProcessToken(process, TOKEN_QUERY, &raw))
        fail("Open logon token");
    Handle token(raw);
    DWORD bytes = 0;
    GetTokenInformation(raw, TokenLogonSid, nullptr, 0, &bytes);
    std::vector<BYTE> buffer(bytes);
    if (!GetTokenInformation(raw, TokenLogonSid, buffer.data(), bytes, &bytes))
        fail("Read logon SID");
    auto groups = reinterpret_cast<TOKEN_GROUPS*>(buffer.data());
    LPWSTR sid = nullptr;
    if (!groups->GroupCount || !ConvertSidToStringSidW(groups->Groups[0].Sid, &sid))
        fail("Convert logon SID");
    std::wstring result(sid);
    LocalFree(sid);
    return result;
}

DWORD session() {
    DWORD id;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &id))
        fail("Read interactive session");
    return id;
}

std::wstring pipeName() {
    return L"\\\\.\\pipe\\" + sessionName();
}

DWORD remaining(Clock::time_point deadline) {
    auto millis = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return DWORD(std::max<int64_t>(0, millis));
}

// Never release the OVERLAPPED structure or its buffer while a cancelled I/O is outstanding.
DWORD transfer(HANDLE pipe, char* bytes, DWORD count, bool writing, Clock::time_point deadline) {
    auto ready = event();
    OVERLAPPED op{};
    op.hEvent = ready.get();
    DWORD done = 0;
    BOOL ok = writing ? WriteFile(pipe, bytes, count, &done, &op)
                      : ReadFile(pipe, bytes, count, &done, &op);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(op.hEvent, remaining(deadline)) != WAIT_OBJECT_0) {
            CancelIoEx(pipe, &op);
            GetOverlappedResult(pipe, &op, &done, TRUE);
            fail("Daemon timed out", ERROR_TIMEOUT);
        }
        ok = GetOverlappedResult(pipe, &op, &done, FALSE);
    }
    if (!ok && GetLastError() != ERROR_MORE_DATA)
        fail(writing ? "Write control packet" : "Read control packet");
    if (!ok || !done || (writing && done != count))
        throw std::runtime_error("Empty, incomplete or oversized control packet");
    return done;
}

Json receive(HANDLE pipe, Clock::time_point deadline) {
    std::vector<char> buffer(limit);
    auto n = transfer(pipe, buffer.data(), limit, false, deadline);
    auto result = Json::parse(buffer.data(), buffer.data() + n, [](int depth, auto, auto&) {
        if (depth > 16)
            throw std::runtime_error("Control packet too deeply nested");
        return true;
    });
    if (!result.is_object())
        throw std::runtime_error("Expected a control object");
    return result;
}

void send(HANDLE pipe, std::string data, Clock::time_point deadline) {
    if (data.size() > limit)
        throw std::runtime_error("Control packet exceeds 64 KiB");
    transfer(pipe, data.data(), DWORD(data.size()), true, deadline);
}
} // namespace

std::wstring sessionName() {
    static const auto name = [] {
        auto id = L"Glyphfall-" + logonSid() + L"-" + std::to_wstring(session());
        if (auto home = _wgetenv(L"GF_TEST_HOME"); home && *home)
            id += L"-test-" + std::to_wstring(std::hash<std::wstring>{}(home));
        return id;
    }();
    return name;
}

Path xdgPath(bool state) {
    Path folder;
    if (auto home = _wgetenv(L"GF_TEST_HOME"); home && *home) {
        folder = home;
        if (!folder.is_absolute())
            throw std::runtime_error("GF_TEST_HOME must be absolute");
    } else {
        wchar_t path[MAX_PATH];
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path)))
            throw std::runtime_error("Cannot locate LocalAppData");
        folder = Path(path) / "Glyphfall";
    }
    return folder / (state ? "playlist.json" : "config.json");
}

bool siblingProcess(DWORD pid, const wchar_t* file) {
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    std::wstring path(32768, 0);
    DWORD length = DWORD(path.size());
    if (!process || !QueryFullProcessImageNameW(process.get(), 0, path.data(), &length))
        return false;
    path.resize(length);
    std::error_code ec;
    return std::filesystem::equivalent(path, applicationDirectory() / file, ec);
}

namespace {
bool launch(const wchar_t* file, const std::wstring& arguments, HANDLE startupLock) {
    auto directory = applicationDirectory();
    auto path = directory / file;
    auto line = L"\"" + path.wstring() + L"\" " + arguments;
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(STARTUPINFOW);
    DWORD flags = CREATE_NO_WINDOW;
    std::vector<BYTE> attributes;
    if (startupLock) {
        // Keep the launch lock alive across the gap before the child binds its pipe.
        // Whitelist just this one inherited handle, even if the picker has other files open.
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        attributes.resize(size);
        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size))
            return false;
        if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                       &startupLock, sizeof(startupLock), nullptr, nullptr)) {
            DeleteProcThreadAttributeList(startup.lpAttributeList);
            return false;
        }
        startup.StartupInfo.cb = sizeof(startup);
        flags |= EXTENDED_STARTUPINFO_PRESENT;
    }
    PROCESS_INFORMATION process{};
    BOOL created = CreateProcessW(path.c_str(), line.data(), nullptr, nullptr, startupLock != nullptr,
                                  flags, nullptr, directory.c_str(), &startup.StartupInfo, &process);
    if (startup.lpAttributeList)
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!created)
        return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
} // namespace

bool launchSibling(const wchar_t* file, const std::wstring& arguments) {
    return launch(file, arguments, nullptr);
}

bool startDaemon(bool restore) {
    const auto prefix = L"Local\\" + sessionName();
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const auto key = prefix + L"-launch";
    Handle startup(CreateMutexW(&inherit, FALSE, key.c_str()));
    if (!startup)
        return false;
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        return true;
    Handle daemon(OpenMutexW(SYNCHRONIZE, FALSE, (prefix + L"-daemon").c_str()));
    return daemon || launch(L"glyphfall.exe", restore ? L"daemon --restore" : L"daemon", startup.get());
}

Peer::~Peer() {
    if (fd != -1)
        CloseHandle(reinterpret_cast<HANDLE>(fd));
}
void Peer::reply(Json data) const {
    if (fd == -1)
        return;
    auto body = data.dump(-1, ' ', false, Json::error_handler_t::replace);
    if (body.size() > limit)
        body = R"({"error":"Reply exceeds 64 KiB"})";
    try {
        send(reinterpret_cast<HANDLE>(fd), std::move(body), Clock::now() + 100ms);
    } catch (const std::exception&) {
        // A disconnected client cannot abort a switch or terminate the daemon.
    }
}

struct Socket::Impl {
    Handle lock, ready = event(), stop = event();
    std::mutex mutex;
    std::deque<std::pair<Client, Options>> requests;
    std::exception_ptr failure;
    std::jthread listener;

    Handle create(bool first) {
        // A logon SID covers exactly this interactive logon, including UAC-linked tokens.
        auto dacl = L"D:P(A;;GA;;;" + logonSid() + L")";
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                dacl.c_str(), SDDL_REVISION_1, &descriptor, nullptr))
            fail("Restrict local control access");
        SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
        DWORD flags = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED;
        if (first)
            flags |= FILE_FLAG_FIRST_PIPE_INSTANCE;
        Handle pipe(CreateNamedPipeW(pipeName().c_str(), flags,
                                     PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT |
                                         PIPE_REJECT_REMOTE_CLIENTS,
                                     PIPE_UNLIMITED_INSTANCES, limit, limit, 200, &security));
        auto error = GetLastError();
        LocalFree(descriptor);
        if (pipe.get() == INVALID_HANDLE_VALUE)
            fail("Create Glyphfall pipe", error);
        return pipe;
    }

    bool connect(HANDLE pipe) {
        auto readyEvent = event();
        OVERLAPPED op{};
        op.hEvent = readyEvent.get();
        if (ConnectNamedPipe(pipe, &op))
            return true;
        if (GetLastError() == ERROR_PIPE_CONNECTED)
            return true;
        if (GetLastError() != ERROR_IO_PENDING)
            return false;
        HANDLE waits[]{stop.get(), op.hEvent};
        DWORD count = 0;
        if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) {
            CancelIoEx(pipe, &op);
            GetOverlappedResult(pipe, &op, &count, TRUE);
            return false;
        }
        return GetOverlappedResult(pipe, &op, &count, FALSE);
    }

    void run(Handle pipe) {
        while (WaitForSingleObject(stop.get(), 0) == WAIT_TIMEOUT) {
            if (!connect(pipe.get())) {
                pipe = create(false);
                continue;
            }
            auto peer = std::make_shared<Peer>(reinterpret_cast<intptr_t>(pipe.release()));
            pipe = create(false);
            try {
                HANDLE handle = reinterpret_cast<HANDLE>(peer->fd);
                ULONG id;
                if (!GetNamedPipeClientSessionId(handle, &id) || id != session())
                    throw std::runtime_error("Wrong interactive session");
                auto options = controlOptions(receive(handle, Clock::now() + 500ms));
                std::lock_guard guard(mutex);
                if (requests.size() >= 64)
                    throw std::runtime_error("Too many pending requests");
                requests.emplace_back(peer, std::move(options));
                SetEvent(ready.get());
            } catch (const std::exception& ex) {
                peer->reply({{"error", ex.what()}});
            }
        }
    }

    Impl() {
        auto key = L"Local\\" + sessionName() + L"-daemon";
        lock.reset(CreateMutexW(nullptr, FALSE, key.c_str()));
        if (!lock || GetLastError() == ERROR_ALREADY_EXISTS)
            throw std::runtime_error("Another Glyphfall daemon is running");
        listener = std::jthread([this, pipe = create(true)]() mutable {
            try {
                run(std::move(pipe));
            } catch (...) {
                std::lock_guard guard(mutex);
                failure = std::current_exception();
                SetEvent(ready.get());
            }
        });
    }
    ~Impl() { SetEvent(stop.get()); }
};

Socket::Socket() : p(std::make_unique<Impl>()), fd(reinterpret_cast<intptr_t>(p->ready.get())) {}
Socket::~Socket() = default;
void Socket::acceptOne(const std::function<void(Client, Options)>& dispatch) {
    std::unique_lock guard(p->mutex);
    if (p->failure)
        std::rethrow_exception(p->failure);
    if (p->requests.empty())
        return;
    auto request = std::move(p->requests.front());
    p->requests.pop_front();
    if (p->requests.empty())
        ResetEvent(p->ready.get());
    guard.unlock();
    dispatch(std::move(request.first), std::move(request.second));
}

namespace {
Handle openPipe(Clock::time_point deadline, ULONG& pid) {
    auto name = pipeName();
    Handle connection;
    for (;;) {
        connection.reset(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                     OPEN_EXISTING, FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT |
                                                        SECURITY_IDENTIFICATION,
                                     nullptr));
        if (connection.get() != INVALID_HANDLE_VALUE)
            break;
        auto code = GetLastError();
        if (code != ERROR_PIPE_BUSY)
            fail("Connect to Glyphfall daemon", code);
        DWORD wait = remaining(deadline);
        if (!wait || !WaitNamedPipeW(name.c_str(), wait))
            fail("Daemon timed out", ERROR_TIMEOUT);
    }
    ULONG id;
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (!GetNamedPipeServerSessionId(connection.get(), &id) || id != session() ||
        !GetNamedPipeServerProcessId(connection.get(), &pid) ||
        !SetNamedPipeHandleState(connection.get(), &mode, nullptr, nullptr))
        throw std::runtime_error("Invalid Glyphfall control endpoint");
    Handle server(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!server || logonSid(server.get()) != logonSid())
        throw std::runtime_error("Control endpoint belongs to a different logon");
    return connection;
}
} // namespace

Json request(const Args& args, int timeoutMs) {
    auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
    ULONG pid;
    auto connection = openPipe(deadline, pid);
    send(connection.get(), Json{{"version", 1}, {"args", args}}.dump(), deadline);
    return receive(connection.get(), deadline);
}

bool stopOwnedDaemon() {
    auto deadline = Clock::now() + 10s;
    ULONG pid;
    auto connection = openPipe(deadline, pid);
    if (!siblingProcess(pid, L"glyphfall.exe"))
        return true; // Another installation does not own these files.
    Handle process(OpenProcess(SYNCHRONIZE, FALSE, pid));
    if (!process)
        return false;
    send(connection.get(), Json{{"version", 1}, {"args", Args{"stop"}}}.dump(), deadline);
    if (!receive(connection.get(), deadline).value("ok", false))
        return false;
    connection.reset();
    return WaitForSingleObject(process.get(), remaining(deadline)) == WAIT_OBJECT_0;
}

int client(const Options& o) {
    auto data = request(controlArguments(o), 30000);
    if (data.contains("error"))
        throw std::runtime_error(data.at("error").get<std::string>());
    if (o.command == "status")
        std::cout << data.dump(o.has("json") ? -1 : 2) << '\n';
    return 0;
}
} // namespace gf
