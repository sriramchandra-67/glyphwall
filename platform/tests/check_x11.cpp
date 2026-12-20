// Observe an ordinary window above the test background. Run concurrently with the test background in a private X server.
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <string>
#include <thread>

int main() {
    Display* d = XOpenDisplay(nullptr);
    assert(d);
    Window root = DefaultRootWindow(d);
    auto ordinary = XCreateSimpleWindow(d, root, 20, 20, 90, 90, 0, 0, 0x112233);
    XMapWindow(d, ordinary);
    XSync(d, False);
    Window focus, current;
    int revert;
    XGetInputFocus(d, &focus, &revert);
    std::this_thread::sleep_for(std::chrono::milliseconds(1300));
    XGetInputFocus(d, &current, &revert);
    assert(current == focus);

    Window parent, ignored, *children;
    unsigned count;
    XQueryTree(d, root, &ignored, &parent, &children, &count);
    int wallpaper = -1, app = -1;
    for (unsigned i = 0; i < count; ++i) {
        char* name = nullptr;
        if (XFetchName(d, children[i], &name)) {
            if (std::string(name) == "glyphfall") wallpaper = int(i);
            XFree(name);
        }
        if (children[i] == ordinary) app = int(i);
    }
    assert(wallpaper >= 0 && app > wallpaper);
    Window w = children[wallpaper];
    XFree(children);
    int n, order;
    auto rects = XShapeGetRectangles(d, w, ShapeInput, &n, &order);
    assert(n == 0);
    XFree(rects);
    auto hints = XGetWMHints(d, w);
    assert(hints && (hints->flags & InputHint) && !hints->input);
    XFree(hints);
    auto sample = [&](int x, int y) {
        auto image = XGetImage(d, root, x, y, 1, 1, AllPlanes, ZPixmap);
        assert(image);
        auto value = XGetPixel(image, 0, 0);
        XDestroyImage(image);
        return value;
    };
    auto pixel = sample(400, 300);
    std::cerr << "Wallpaper RGB 0x" << std::hex << pixel << ", application RGB 0x" << sample(44,44)
              << ". Empty input shape and unchanged focus.\n";
    assert(std::abs(int((pixel>>16)&255)-77) <= 1);
    assert(std::abs(int((pixel>>8)&255)-128) <= 1);
    assert(std::abs(int(pixel&255)-179) <= 1);
    assert((sample(44,44)&0xffffff) == 0x112233);
    XCloseDisplay(d);
}
