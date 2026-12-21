#pragma once
#include <glyphfall/app.hpp>
#include <functional>
namespace gf {
struct Peer {
    int fd;
    explicit Peer(int socket) : fd(socket) {}
    ~Peer();
    void reply(Json data) const;
};
using Client = std::shared_ptr<Peer>;
Client openControl(bool nonblocking);
Json readReply(int fd);
class Socket {
    Path path;
    int lock = -1;

  public:
    int fd = -1;
    Socket();
    ~Socket();
    void acceptOne(const std::function<void(Client, Options)>&);
};
Path xdgPath(bool state);
} // namespace gf
