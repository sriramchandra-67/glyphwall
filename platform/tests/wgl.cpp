#include "../wgl.hpp"
#include <glyphfall/offscreen.hpp>
#include <epoxy/wgl.h>
#include <iostream>
#include <future>
#include <stdexcept>

namespace {
void require(bool ok, const char* action) {
    if (!ok)
        throw std::runtime_error(action);
}
} // namespace

int main() {
    try {
        for (int iteration = 0; iteration < 4; ++iteration) {
            gf::Offscreen capture;
            if (!iteration)
                std::cout << glGetString(GL_RENDERER) << " / " << glGetString(GL_VERSION) << '\n';
            auto shader = glCreateShader(GL_COMPUTE_SHADER);
            require(wglGetCurrentContext() && shader, "No compute support");
            glDeleteShader(shader);
        }
        require(!wglGetCurrentContext(), "A context remained current on shutdown");
        // Each new picker instance starts a fresh render worker. libepoxy
        // switches to thread-local dispatch after the first context change.
        for (int i = 0; i < 3; ++i) {
            std::async(std::launch::async, [] {
                gf::Offscreen capture;
                require(glGetString(GL_VERSION) != nullptr, "Fresh worker has no GL context");
            }).get();
        }
        gf::native::WglContext context;
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 16, 16);
        require(wglMakeCurrent(nullptr, nullptr) && context.park(), "Could not restore current context");
        HWND parent = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0,
                                      800, 800, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(parent, "Cannot create the hidden test parent");
        for (int size : {160, 320, 640}) {
            HWND surface = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                           L"STATIC", L"", WS_CHILD | WS_DISABLED | WS_CLIPSIBLINGS,
                                           0, 0, size, size, parent, nullptr,
                                           GetModuleHandleW(nullptr), nullptr);
            require(surface && SetLayeredWindowAttributes(surface, 0, 255, LWA_ALPHA),
                    "Cannot create hidden test window");
            HDC dc = GetDC(surface);
            require(dc && context.bind(dc), "Cannot bind replacement surface");
            require(glIsTexture(texture), "Texture lost across surface change");
            require(SetWindowPos(surface, nullptr, 0, 0, size + 80, size, SWP_NOACTIVATE | SWP_NOZORDER),
                    "Resize failed");
            glClearColor(.25f, .5f, 1.f, 1.f);
            glClear(GL_COLOR_BUFFER_BIT);
            require(SwapBuffers(dc) && glGetError() == GL_NO_ERROR, "Swap failed");
            require(context.park(), "Could not detach presentation surface");
            ReleaseDC(surface, dc);
            DestroyWindow(surface);
        }
        DestroyWindow(parent);
        glDeleteTextures(1, &texture);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
