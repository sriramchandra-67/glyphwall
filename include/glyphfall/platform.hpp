#pragma once
#include <glyphfall/core.hpp>
namespace gf {
struct Output {
    std::string name;
    Size size;
    bool ready;
};
class Desktop {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    // backend auto|wayland|x11. Make one OpenGL 4.3 core context current on return
    // and keep it current through dispatch and output removal, even if no outputs.
    explicit Desktop(std::string backend);
    ~Desktop();
    std::string backend() const;
    std::vector<Output> outputs() const; // configured, ready if can draw
    void
    begin(const std::string& name); // lazy create selected native window as needed, bind default FBO
    void present(const std::string& name); // swap, request callback
    void dispatch(int controlFd,
                  int timeoutMs); // poll native + control, return on either or timeout (-1 allowed)
};
} // namespace gf
