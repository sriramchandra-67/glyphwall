#include "Preview.hpp"
#include <glyphfall/media.hpp>
#include <glyphfall/scene.hpp>
#include <epoxy/egl.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

namespace {
using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;
using namespace std::chrono_literals;

// Keep all GL calls, including resource destruction, on the preview thread.
// Use the same profile and framebuffer orientation as glyphfall capture.
struct Offscreen {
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

    ~Offscreen() {
        if (context) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroyContext(display, context);
        }
        if (display)
            eglTerminate(display);
        eglReleaseThread();
    }
};

QImage readFrame(const gf::Target& target) {
    QImage image(target.size.w, target.size.h, QImage::Format_RGBA8888);
    if (image.isNull())
        throw std::runtime_error("Insufficient memory for preview. Choose a smaller output.");
    target.bind();
    glReadPixels(0, 0, image.width(), image.height(), GL_RGBA, GL_UNSIGNED_BYTE, image.bits());
    gf::checkGL("Preview readback");
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    image.flip();
    return image;
#else
    return std::move(image).mirrored();
#endif
}
} // namespace

struct Preview::Impl {
    Preview* owner;
    std::mutex mutex;
    std::condition_variable wake;
    std::optional<PreviewRequest> pending;
    std::atomic<quint64> generation = 0;
    bool closing = false, queued = false;
    std::thread worker;

    explicit Impl(Preview* owner) : owner(owner), worker([this] { run(); }) {}
    ~Impl() {
        replace({}, true);
        worker.join();
    }

    void replace(std::optional<PreviewRequest> request, bool close = false) {
        std::lock_guard lock(mutex);
        ++generation;
        pending = std::move(request);
        closing = close;
        wake.notify_one();
    }

    void run() {
        for (;;) {
            std::unique_lock lock(mutex);
            wake.wait(lock, [&] { return closing || (pending && !queued); });
            if (closing)
                return;
            auto job = generation.load();
            auto request = std::move(*pending);
            pending.reset();
            lock.unlock();
            QString error;
            const char* hint = "";
            try {
                render(request, job, hint);
            } catch (const std::exception& e) {
                error = QString::fromUtf8(hint) + QString::fromUtf8(e.what());
            }
            if (job == generation)
                QMetaObject::invokeMethod(
                    owner,
                    [this, job, id = request.id, error] {
                        if (job == generation)
                            emit owner->finished(id, error);
                    },
                    Qt::QueuedConnection);
        }
    }

    // Status reports a PTS within one loop. Stream supports interruption even
    // during a long seek. Fall back to the engine's empty layer on timeout.
    gf::Picture outgoing(const PreviewRequest& r, quint64 job) {
        if (r.outgoing.empty() || !std::isfinite(r.oldTime) || r.oldTime < 0)
            return {};
        gf::Stream stream(r.outgoing);
        auto deadline = Clock::now() + 2s;
        while (job == generation && Clock::now() < deadline && stream.error().empty()) {
            auto pic = stream.at(r.oldTime);
            if (pic && (stream.still() ||
                        (pic->pts <= r.oldTime + 1e-8 && r.oldTime + 1e-8 < pic->pts + pic->duration)))
                return pic;
            std::this_thread::sleep_for(2ms);
        }
        return {};
    }

    void render(const PreviewRequest& r, quint64 job, const char*& hint) {
        auto [w, h] = r.size;
        if (w < 1 || h < 1 || w > 8192 || h > 8192 || w * h > 4096 * 4096)
            throw std::runtime_error("Choose an output up to 8192 px per side and 16 megapixels.");
        const auto& s = r.settings;
        const double transition = s.effect == gf::Effect::None ? 0. : s.durationMs / 1000.;
        QString note;
        gf::Picture previous;
        if (transition > 0) {
            previous = outgoing(r, job);
            note = previous ? QStringLiteral("Approx. outgoing") : QStringLiteral("Neutral background");
        }
        if (job != generation)
            return;

        Offscreen egl;
        egl.open();
        if (job != generation)
            return;
        constexpr auto assets = "Check shaders and fonts under GLYPHFALL_ROOT. ";
        constexpr auto media = "Choose a readable image or video. ";
        hint = assets;
        gf::Motion motion(r.root);
        gf::Scene scene(r.root, motion, r.size);
        if (previous) {
            auto old = r.oldSettings;
            old.effect = gf::Effect::None;
            scene.handoff(scene.prepare(previous, old), old);
            scene.draw(previous, 0);
            previous.reset();
        }
        if (job != generation)
            return;
        hint = media;
        gf::Decoder incoming(r.source);
        if (job != generation)
            return;
        hint = assets;
        const double end = transition + (incoming.still() ? 0. : 3.);
        scene.handoff(scene.prepare(incoming.at(0), s), s);
        glFinish();

        // One queued frame maximum. Backpressure changes the sampling rate,
        // never the media clock. Sample both t=0 and the exact final time.
        const auto start = Clock::now();
        const double interval = 1. / std::clamp(s.fps, 1, 60);
        double elapsed = 0;
        for (;;) {
            if (job != generation)
                return;
            hint = media;
            auto frame = incoming.at(elapsed);
            if (job != generation)
                return;
            hint = "Check the GPU driver and renderer assets. ";
            scene.draw(frame, elapsed);
            auto image = readFrame(*scene.front);
            double progress = end ? elapsed / end : 1.;
            std::unique_lock lock(mutex);
            if (job != generation)
                return;
            queued = true;
            QMetaObject::invokeMethod(
                owner,
                [this, job, id = r.id, image, progress, note] {
                    {
                        std::lock_guard lock(mutex);
                        queued = false;
                        wake.notify_one();
                    }
                    if (job == generation)
                        emit owner->frame(id, image, progress, note);
                },
                Qt::QueuedConnection);
            if (elapsed >= end)
                return;
            wake.wait_until(lock, start + Seconds(std::min(end, elapsed + interval)),
                            [&] { return job != generation; });
            wake.wait(lock, [&] { return !queued || job != generation; });
            elapsed = std::min(end, Seconds(Clock::now() - start).count());
        }
    }
};

Preview::Preview(QObject* parent) : QObject(parent), p(std::make_unique<Impl>(this)) {
}
Preview::~Preview() = default;
void Preview::start(PreviewRequest request) {
    p->replace(std::move(request));
}
void Preview::cancel() {
    p->replace({});
}
