#include <glyphfall/control.hpp>
#include <windows.h>
#include <cassert>
#include <future>
#include <fstream>
#include <iostream>

using namespace gf;
namespace fs = std::filesystem;

// The launcher resolves its sibling by filename. Put two copies of this test in an
// empty private directory, so no launch can reach the real wallpaper process.
int mockDaemon() {
    auto root = xdgPath(false).parent_path();
    std::ofstream(root / std::to_wstring(GetCurrentProcessId())) << "started";
    Socket server;
    if (WaitForSingleObject(reinterpret_cast<HANDLE>(server.fd), 10000) != WAIT_OBJECT_0)
        return 1;
    server.acceptOne([](Client peer, Options options) {
        assert(options.command == "stop");
        peer->reply({{"ok", true}});
    });
    return 0;
}
int launchClients() {
    auto root = xdgPath(false).parent_path();
    if (!siblingProcess(GetCurrentProcessId(), L"glyphfall.exe") ||
        !fs::equivalent(root / "helper.exe", root / "glyphfall.exe"))
        return 1;
    std::vector<std::future<bool>> clients;
    for (int i = 0; i < 16; ++i)
        clients.push_back(std::async(std::launch::async, startDaemon, true));
    for (auto& client : clients)
        assert(client.get());
    for (int attempt = 0; attempt < 100; ++attempt) {
        try {
            return stopOwnedDaemon() ? 0 : 1;
        } catch (const std::system_error& e) {
            if (e.code().value() != ERROR_FILE_NOT_FOUND)
                throw;
            Sleep(25);
        }
    }
    return 1;
}
void testLauncher(const Path& root) {
    assert(fs::create_directory(root));
    std::wstring exe(32768, 0);
    exe.resize(GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size())));
    auto helper = root / "helper.exe";
    fs::copy_file(exe, helper);
    fs::create_hard_link(helper, root / "glyphfall.exe");
    auto command = L"\"" + helper.wstring() + L"\" --clients";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    bool started = CreateProcessW(helper.c_str(), command.data(), nullptr, nullptr, FALSE,
                                  CREATE_NO_WINDOW, nullptr, root.c_str(), &startup, &process);
    assert(started);
    CloseHandle(process.hThread);
    DWORD code = 1;
    auto wait = WaitForSingleObject(process.hProcess, 15000);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    assert(wait == WAIT_OBJECT_0 && code == 0);
    assert(std::distance(fs::directory_iterator(root), fs::directory_iterator{}) == 3);
    for (const auto& file : fs::directory_iterator(root))
        fs::remove(file);
    fs::remove(root);
}
int main(int argc, char** argv) {
    if (argc == 3 && std::string_view(argv[1]) == "daemon")
        return mockDaemon();
    if (argc == 2 && std::string_view(argv[1]) == "--clients")
        return launchClients();
    auto root = fs::temp_directory_path() /
                (L"Glyphfall pipe " + std::to_wstring(GetCurrentProcessId()) + L"-" +
                 std::to_wstring(GetTickCount64()));
    _wputenv_s(L"GF_TEST_HOME", root.c_str());
    testLauncher(root);
    assert(xdgPath(true) == root / "playlist.json");
    try {
        request({"status"}, 1000);
        assert(false);
    } catch (const std::system_error& error) {
        assert(error.code().value() == ERROR_FILE_NOT_FOUND);
    }
    Socket server;
    // The installer must ignore a daemon owned by a different executable.
    assert(stopOwnedDaemon());
    try {
        Socket duplicate;
        assert(false);
    } catch (const std::runtime_error&) {
    }
    assert(request({"daemon"}, 2000).contains("error"));
    assert(request({"capture"}, 2000).contains("error"));
    assert(request({"adjust", "--cols", "-1"}, 2000).contains("error"));
    try {
        request({"set", std::string(65536, 'x')}, 1000);
        assert(false);
    } catch (const std::runtime_error&) {
    }
    try {
        request({"status"}, 50);
        assert(false);
    } catch (const std::system_error& error) {
        assert(error.code().value() == ERROR_TIMEOUT);
    }
    server.acceptOne([](Client peer, Options) { peer->reply({{"ok", true}}); });
    const std::string file = "C:/壁紙/photo one.jpg";
    Options original({"set", file, "--seed", "42", "--replay", "--no-spaces"});
    auto roundtrip = controlOptions({{"version", 1}, {"args", controlArguments(original)}});
    assert(roundtrip.paths == original.paths && roundtrip.values == original.values);
    std::vector<std::future<Json>> tasks;
    for (int n = 0; n < 24; ++n) {
        tasks.emplace_back(std::async(std::launch::async, [&] {
            return request({"set", file, "--seed", "42"}, 5000);
        }));
    }
    for (size_t n = 0; n < tasks.size(); ++n) {
        auto ready = WaitForSingleObject(reinterpret_cast<HANDLE>(server.fd), 5000);
        assert(ready == WAIT_OBJECT_0);
        server.acceptOne([&](Client peer, Options options) {
            assert(options.command == "set" && options.paths.at(0) == file);
            peer->reply({{"seed", options.get("seed")}});
        });
    }
    for (auto& task : tasks)
        assert(task.get().at("seed") == "42");
    std::cout << "Pipe startup, exclusivity, validation, disconnect, concurrency and Unicode passed\n";
}
