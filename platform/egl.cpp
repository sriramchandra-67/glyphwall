#include <glyphfall/offscreen.hpp>
#include <epoxy/gl.h>
#include <epoxy/egl.h>
#include <stdexcept>
namespace gf {
// Keep all GL calls, including resource destruction, on the preview thread.
// Use the same profile and framebuffer orientation as glyphfall capture.
struct Offscreen::Impl {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;

    void open() {
        auto getDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
            eglGetProcAddress("eglGetPlatformDisplayEXT"));
        if (getDisplay)
            display = getDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        if (!display || !eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API))
            throw std::runtime_error("Surfaceless EGL unavailable. Check libglvnd and the GPU driver.");

        EGLint config[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
                           EGL_NONE};
        EGLConfig c{};
        EGLint n = 0;
        EGLint attrs[] = {EGL_CONTEXT_MAJOR_VERSION,
                          4,
                          EGL_CONTEXT_MINOR_VERSION,
                          3,
                          EGL_CONTEXT_OPENGL_PROFILE_MASK,
                          EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                          EGL_NONE};
        if (eglChooseConfig(display, config, &c, 1, &n) && n)
            context = eglCreateContext(display, c, EGL_NO_CONTEXT, attrs);
        if (!context || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context))
            throw std::runtime_error("Preview requires a GPU driver with surfaceless OpenGL 4.3.");
        glDisable(GL_DITHER);
    }

    ~Impl() {
        if (context) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroyContext(display, context);
        }
        if (display)
            eglTerminate(display);
        eglReleaseThread();
    }
};

Offscreen::Offscreen() : p(std::make_unique<Impl>()) {
    p->open();
}
Offscreen::~Offscreen() = default;
} // namespace gf
