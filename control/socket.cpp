#include <glyphfall/control.hpp>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
namespace gf {
namespace {
std::string env(const char* name) {
    auto p = getenv(name);
    return p ? p : "";
}
Path runtime() {
    Path runtime = env("XDG_RUNTIME_DIR");
    struct stat info{};
    if (!runtime.is_absolute() || stat(runtime.c_str(), &info) || !S_ISDIR(info.st_mode) ||
        info.st_uid != getuid() || (info.st_mode & 0077))
        throw std::runtime_error(
            "Set XDG_RUNTIME_DIR to a private directory owned by your user (mode 0700)");
    return runtime / "glyphfall.sock";
}
sockaddr_un address(const Path& path) {
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (path.string().size() >= sizeof(a.sun_path))
        throw std::runtime_error("Runtime path too long");
    std::strcpy(a.sun_path, path.c_str());
    return a;
}
[[noreturn]] void fail(std::string msg) {
    throw std::runtime_error(msg + ": " + std::strerror(errno));
}
std::string receive(int fd) {
    std::array<char, 65536> buf{};
    auto n = recv(fd, buf.data(), buf.size(), MSG_TRUNC);
    if (n < 0)
        fail("Read control packet");
    if (n == 0 || size_t(n) > buf.size())
        throw std::runtime_error("Empty or oversized control packet");
    return {buf.data(), size_t(n)};
}
} // namespace
Path xdgPath(bool state) {
    Path base = env(state ? "XDG_STATE_HOME" : "XDG_CONFIG_HOME");
    if (!base.is_absolute()) {
        base = env("HOME");
        if (!base.is_absolute())
            throw std::runtime_error("Set HOME or XDG config and state directories");
        base /= state ? ".local/state" : ".config";
    }
    return base / "glyphfall" / (state ? "playlist.json" : "config.json");
}
Peer::~Peer() {
    if (fd >= 0)
        close(fd);
}
void Peer::reply(Json data) const {
    auto body = data.dump(-1, ' ', false, Json::error_handler_t::replace);
    if (body.size() > 65536)
        body = R"({"error":"Reply exceeds 64 KiB"})";
    send(fd, body.data(), body.size(), MSG_NOSIGNAL);
}
Socket::Socket() : path(runtime()) {
    lock = open((path.string() + ".lock").c_str(), O_CLOEXEC | O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
    if (lock < 0)
        fail("Cannot create runtime lock");
    if (flock(lock, LOCK_EX | LOCK_NB) < 0)
        fail("Another glyphfall daemon is running");
    fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        fail("Create socket");
    auto a = address(path);
    struct stat st{};
    if (!lstat(path.c_str(), &st)) {
        if (!S_ISSOCK(st.st_mode) || st.st_uid != getuid())
            throw std::runtime_error("Refusing to replace " + path.string());
        unlink(path.c_str());
    }
    if (bind(fd, (sockaddr*)&a, sizeof(a)) || chmod(path.c_str(), 0600) || listen(fd, 64))
        fail("Bind " + path.string());
}
Socket::~Socket() {
    unlink(path.c_str());
    close(fd);
    close(lock);
}
void Socket::acceptOne(const std::function<void(Client, Options)>& dispatch) {
    int remote = accept4(fd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (remote < 0)
        return;
    auto c = std::make_shared<Peer>(remote);
    try {
        pollfd p{remote, POLLIN, 0};
        if (poll(&p, 1, 100) <= 0)
            throw std::runtime_error("Control request timed out");
        auto data = Json::parse(receive(remote));
        if (data.at("version") != 1)
            throw std::runtime_error("Unsupported protocol");
        auto args = data.at("args").get<Args>();
        Options opt(args);
        if (opt.command == "capture" || opt.command == "daemon")
            throw std::runtime_error("Not a client command");
        dispatch(c, std::move(opt));
    } catch (const std::exception& e) {
        c->reply({{"error", e.what()}});
    }
}
Client openControl(bool nonblocking) {
    auto path = runtime();
    auto a = address(path);
    auto c = std::make_shared<Peer>(
        socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | (nonblocking ? SOCK_NONBLOCK : 0), 0));
    if (c->fd < 0)
        fail("Create client");
    if (connect(c->fd, (sockaddr*)&a, sizeof(a))) {
        const int code = errno;
        throw std::system_error(code, std::generic_category(),
                                "Cannot reach " + path.string() + ". Start glyphfall daemon");
    }
    return c;
}
Json readReply(int fd) {
    return Json::parse(receive(fd));
}
int client(const Options& o) {
    auto connection = openControl(false);
    Peer& c = *connection;
    Args args{o.command};
    for (auto& [k, v] : o.values.items()) {
        args.push_back("--" + k);
        if (k != "json" && k != "mono" && k != "color" && k != "spaces" && k != "no-spaces" &&
            k != "replay")
            args.push_back(v.get<std::string>());
    }
    for (auto& f : o.paths)
        args.push_back(std::filesystem::absolute(f).string());
    c.reply({{"version", 1}, {"args", args}});
    pollfd p{c.fd, POLLIN, 0};
    if (poll(&p, 1, 30000) <= 0)
        throw std::runtime_error("No response in 30 s. Check glyphfall status");
    auto data = readReply(c.fd);
    if (data.contains("error"))
        throw std::runtime_error(data["error"].get<std::string>());
    if (o.command == "status")
        std::cout << data.dump(o.has("json") ? -1 : 2) << '\n';
    return 0;
}
} // namespace gf
