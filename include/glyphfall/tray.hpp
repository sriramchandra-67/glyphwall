#pragma once
#include <glyphfall/app.hpp>
namespace gf {
class Tray {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    explicit Tray(bool offline = false);
    ~Tray();
    void update(const Json& status);
    std::string takeCommand();
};

inline constexpr unsigned showPicker = 0x8000 + 421;
inline constexpr unsigned exitPicker = 0x8000 + 422;
bool notifyPicker(unsigned message, bool waitForExit = false);
} // namespace gf
