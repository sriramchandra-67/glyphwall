#pragma once
#include <glyphfall/core.hpp>
namespace gf {
// Synchronous open and first frame, called on preparation thread, then transferred
// exclusively to a playback thread. Immutable frames are safe to share.
class Decoder {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    explicit Decoder(const Path&);
    ~Decoder();
    Picture at(double seconds); // monotonically increasing, loop, initial picture at zero
    bool still() const;
    double fps() const;
};
// Nonblocking poll on the event thread, local file only. Construction opens
// on a worker. Initially at() returns null. Once ready at(0) stays available
// until a later timestamp is requested. error() empty until failure.
class Stream {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    explicit Stream(const Path&, double start = 0);
    ~Stream();
    Picture at(double seconds);
    std::string error() const;
    bool still() const;
    double fps() const;
};
} // namespace gf
