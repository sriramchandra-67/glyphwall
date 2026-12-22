#pragma once
#include <windows.h>

namespace gf::native {
// The private drawable outlives every Explorer window, keeping GL objects
// available while a replacement presentation surface is being negotiated.
class WglContext {
    HWND anchor = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;
    int format = 0;
    PIXELFORMATDESCRIPTOR descriptor{};
    void release() noexcept;

  public:
    WglContext();
    ~WglContext();
    WglContext(const WglContext&) = delete;
    WglContext& operator=(const WglContext&) = delete;
    bool bind(HDC surface) const;
    bool park() const;
};
} // namespace gf::native
