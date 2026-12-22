#include "wgl.hpp"
#include <glyphfall/offscreen.hpp>
#include <epoxy/wgl.h>
#include <mutex>
#include <stdexcept>

// A fresh preview worker has empty libepoxy dispatch tables. Bootstrap
// using opengl32 directly and notify libepoxy after binding a real context.
#undef wglCreateContext
#undef wglMakeCurrent
#undef wglGetCurrentContext
#undef wglDeleteContext

namespace gf::native {
namespace {
bool makeCurrent(HDC dc, HGLRC context) {
    if (!wglMakeCurrent(dc, context))
        return false;
    epoxy_handle_external_wglMakeCurrent();
    return true;
}

constexpr auto windowClass = L"Glyphfall.WGL";
void registerAnchor() {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = windowClass;
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = DefWindowProcW;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Cannot register the WGL window class");
}

void checkDriver() {
    GLint profile = 0, imageUnits = 0, workGroup = 0;
    glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);
    glGetIntegerv(GL_MAX_COMPUTE_IMAGE_UNIFORMS, &imageUnits);
    glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &workGroup);
    if (!epoxy_is_desktop_gl() || epoxy_gl_version() < 43 ||
        !(profile & GL_CONTEXT_CORE_PROFILE_BIT) || !glGetString(GL_RENDERER) ||
        imageUnits < 1 || workGroup < 256 || glGetError() != GL_NO_ERROR)
        throw std::runtime_error("Glyphfall needs desktop OpenGL 4.3 core with compute shaders");
    glDisable(GL_DITHER);
}
} // namespace

WglContext::WglContext() {
    try {
        registerAnchor();
        anchor = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, windowClass, L"", WS_POPUP,
                                 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!anchor || !(dc = GetDC(anchor)))
            throw std::runtime_error("Cannot allocate a hidden WGL drawable");
        descriptor.nSize = sizeof descriptor;
        descriptor.nVersion = 1;
        descriptor.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        descriptor.iPixelType = PFD_TYPE_RGBA;
        descriptor.cColorBits = 24;
        descriptor.cAlphaBits = 8;
        format = ChoosePixelFormat(dc, &descriptor);
        if (!format || !DescribePixelFormat(dc, format, sizeof descriptor, &descriptor) ||
            !(descriptor.dwFlags & PFD_DOUBLEBUFFER) || !SetPixelFormat(dc, format, &descriptor))
            throw std::runtime_error("Cannot select a double-buffered WGL pixel format");

        // WGL exposes the core context creation entry point only after a
        // legacy context has loaded the adapter's driver on this thread.
        // libepoxy changes its global dispatch strategy during the first
        // two bindings. Complete both before another worker enters WGL.
        static std::mutex initialization;
        std::lock_guard guard(initialization);
        context = wglCreateContext(dc);
        if (!context || !park() || !wglGetProcAddress("wglCreateContextAttribsARB"))
            throw std::runtime_error("Desktop OpenGL 4.3 unavailable. Check the graphics driver.");
        const int attributes[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 4, WGL_CONTEXT_MINOR_VERSION_ARB, 3,
                                  WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
        auto core = wglCreateContextAttribsARB(dc, nullptr, attributes);
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context);
        context = core;
        if (!context || !park())
            throw std::runtime_error("Driver cannot create a desktop OpenGL 4.3 core context");
        checkDriver();
    } catch (...) {
        release();
        throw;
    }
}
void WglContext::release() noexcept {
    if (context) {
        if (wglGetCurrentContext() == context)
            wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context);
    }
    if (dc)
        ReleaseDC(anchor, dc);
    if (anchor)
        DestroyWindow(anchor);
}
WglContext::~WglContext() {
    release();
}
bool WglContext::park() const {
    return makeCurrent(dc, context);
}
bool WglContext::bind(HDC surface) const {
    if (!GetPixelFormat(surface) && !SetPixelFormat(surface, format, &descriptor))
        return false;
    if (GetPixelFormat(surface) != format || !makeCurrent(surface, context))
        return false;
    if (epoxy_has_wgl_extension(surface, "WGL_EXT_swap_control"))
        wglSwapIntervalEXT(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer(GL_BACK);
    glReadBuffer(GL_BACK);
    return true;
}
} // namespace gf::native

namespace gf {
struct Offscreen::Impl {
    native::WglContext context;
};
Offscreen::Offscreen() : p(std::make_unique<Impl>()) {}
Offscreen::~Offscreen() = default;
} // namespace gf
