#pragma once
#include <memory>

namespace gf {
// Construct and destroy on the render thread. GPU objects must have shorter lifetimes.
class Offscreen {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    Offscreen();
    ~Offscreen();
};
} // namespace gf
