#include <glyphfall/media.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <thread>

#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace gf {
namespace {
constexpr double epsilon = 1e-8;
constexpr auto forever = std::numeric_limits<double>::infinity();

void check(int result, const char* action) {
    if (result >= 0)
        return;
    char message[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(result, message, sizeof message);
    throw std::runtime_error(std::string(action) + ": " + message);
}
template <class T> T* require(T* p) {
    if (!p)
        throw std::bad_alloc();
    return p;
}
template <class T, void (*Free)(T**)> struct Owner {
    T* ptr = nullptr;
    ~Owner() { Free(&ptr); }
    T* operator->() const { return ptr; }
    operator T*() const { return ptr; }
};

// Give libavformat only this descriptor. No URL interpretation, sequence
// expansion, playlists or other secondary file opens.
struct Input {
    int fd = -1;
    int64_t size = 0;
    AVIOContext* io = nullptr;
    const std::atomic_bool* stop = nullptr;

    ~Input() {
        if (io) {
            av_freep(&io->buffer);
            avio_context_free(&io);
        }
        if (fd >= 0)
            close(fd);
    }
    static int cancelled(void* opaque) {
        auto* flag = static_cast<Input*>(opaque)->stop;
        return flag && flag->load();
    }
    static int readBytes(void* opaque, uint8_t* bytes, int length) {
        if (cancelled(opaque))
            return AVERROR_EXIT;
        auto n = read(static_cast<Input*>(opaque)->fd, bytes, length);
        return n < 0 ? AVERROR(errno) : n == 0 ? AVERROR_EOF : int(n);
    }
    static int64_t seek(void* opaque, int64_t offset, int whence) {
        auto& self = *static_cast<Input*>(opaque);
        if (whence == AVSEEK_SIZE)
            return self.size;
        #ifdef _WIN32
        auto pos = _lseeki64(self.fd, offset, whence & ~AVSEEK_FORCE);
#else
        auto pos = lseek(self.fd, offset, whence & ~AVSEEK_FORCE);
#endif
        return pos < 0 ? AVERROR(errno) : pos;
    }
    void openFile(const Path& path, AVFormatContext* fmt, const std::atomic_bool* flag) {
        stop = flag;
        if (!std::filesystem::is_regular_file(path))
            throw std::runtime_error("Expected a regular local file: " + utf8(path));
#ifdef _WIN32
        fd = _wopen(path.c_str(), _O_RDONLY | _O_BINARY | _O_NOINHERIT);
        struct _stat64 st{};
        if (fd < 0 || _fstat64(fd, &st) < 0 || (st.st_mode & _S_IFMT) != _S_IFREG)
            throw std::runtime_error("Cannot open regular media file: " + utf8(path));
#else
        fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0)
            check(AVERROR(errno), "Open media");
        struct stat st{};
        if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode))
            throw std::runtime_error("Invalid media file");
#endif
        size = st.st_size;
        constexpr int capacity = 65536;
        auto* buf = static_cast<uint8_t*>(require(av_malloc(capacity)));
        io = avio_alloc_context(buf, capacity, 0, this, readBytes, nullptr, seek);
        if (!io) {
            av_free(buf);
            throw std::bad_alloc();
        }
        fmt->pb = io;
        fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
        fmt->interrupt_callback = {cancelled, this};
        fmt->io_open = [](AVFormatContext*, AVIOContext**, const char*, int, AVDictionary**) {
            return AVERROR(EPERM);
        };
        check(av_opt_set(fmt, "format_whitelist",
                         "png_pipe,jpeg_pipe,webp_pipe,mov,mp4,m4a,3gp,3g2,mj2,matroska,webm", 0),
              "Limit media formats");
    }
};

int coefficients(AVColorSpace space) {
    switch (space) {
    case AVCOL_SPC_BT709:
        return SWS_CS_ITU709;
    case AVCOL_SPC_FCC:
        return SWS_CS_FCC;
    case AVCOL_SPC_SMPTE240M:
        return SWS_CS_SMPTE240M;
    case AVCOL_SPC_BT2020_NCL:
    case AVCOL_SPC_BT2020_CL:
        return SWS_CS_BT2020;
    default:
        return SWS_CS_ITU601;
    }
}

// JPEG variants have the same memory layout. Tell swscale the range
// explicitly so a full-range stream can reuse the cached converter.
AVPixelFormat planar(AVPixelFormat format) {
    switch (format) {
    case AV_PIX_FMT_YUVJ420P:
        return AV_PIX_FMT_YUV420P;
    case AV_PIX_FMT_YUVJ422P:
        return AV_PIX_FMT_YUV422P;
    case AV_PIX_FMT_YUVJ444P:
        return AV_PIX_FMT_YUV444P;
    case AV_PIX_FMT_YUVJ440P:
        return AV_PIX_FMT_YUV440P;
    case AV_PIX_FMT_YUVJ411P:
        return AV_PIX_FMT_YUV411P;
    default:
        return format;
    }
}

// Orthogonal display matrices include phone rotations and mirrored images.
// Translate the transformed top-left corner back into positive coordinates.
void orient(Frame& out, const AVFrame* raw, const AVCodecParameters* params) {
    const auto* side = av_frame_get_side_data(raw, AV_FRAME_DATA_DISPLAYMATRIX);
    const auto* coded = av_packet_side_data_get(params->coded_side_data, params->nb_coded_side_data,
                                                AV_PKT_DATA_DISPLAYMATRIX);
    int32_t m[9];
    if (side && side->size >= sizeof m)
        std::memcpy(m, side->data, sizeof m);
    else if (coded && coded->size >= sizeof m)
        std::memcpy(m, coded->data, sizeof m);
    else
        return;
    auto axis = [](int32_t n) { return (n > 0) - (n < 0); };
    int a = axis(m[0]), b = axis(m[1]), c = axis(m[3]), d = axis(m[4]);
    if (a == 1 && d == 1 && !b && !c)
        return;
    if (a * a + b * b != 1 || c * c + d * d != 1 || a * c + b * d != 0)
        throw std::runtime_error("Unsupported non-orthogonal display matrix");
    int w = out.w, h = out.h;
    if (b) {
        std::swap(out.w, out.h);
        out.sar = 1 / out.sar;
    }
    std::vector<uint8_t> dst(out.rgba.size());
    int left = (a < 0 || c < 0) ? out.w - 1 : 0, top = (b < 0 || d < 0) ? out.h - 1 : 0;
    for (int y = 0; y < h; ++y) {
        int pos = left + c * y + (top + d * y) * out.w;
        for (int x = 0; x < w; ++x, pos += a + b * out.w)
            std::memcpy(dst.data() + 4 * pos, out.rgba.data() + 4 * (x + y * w), 4);
    }
    out.rgba.swap(dst);
}

// A decoded frame is shared for its entire display interval. The interval
// is on the continuous playback clock, while picture->pts wraps each loop.
struct Sample {
    Picture picture;
    double begin = 0, end = 0;
};

class Source {
    Input input;
    Owner<AVFormatContext, avformat_close_input> format;
    Owner<AVCodecContext, avcodec_free_context> codec;
    Owner<AVPacket, av_packet_free> packet{require(av_packet_alloc())};
    Owner<AVFrame, av_frame_free> frame{require(av_frame_alloc())};
    Owner<AVFrame, av_frame_free> pending{require(av_frame_alloc())};
    Owner<SwsContext, sws_free_context> converter;
    AVStream* stream = nullptr;
    bool draining = false;
    double tick = 0, base = 0, pts = 0, next = 0;
    int64_t origin = AV_NOPTS_VALUE;

    void checkStop() {
        if (Input::cancelled(&input))
            throw std::runtime_error("Playback stopped");
    }
    bool readFrame(AVFrame* dst) {
        for (;;) {
            checkStop();
            int r = avcodec_receive_frame(codec, dst);
            if (r == AVERROR_EOF)
                return false;
            if (r >= 0) {
                if (dst->flags & AV_FRAME_FLAG_CORRUPT || dst->decode_error_flags)
                    throw std::runtime_error("Damaged video frame");
                return true;
            }
            if (r != AVERROR(EAGAIN) || draining)
                check(r, "Decode frame");
            r = av_read_frame(format, packet);
            if (r == AVERROR_EOF) {
                check(avcodec_send_packet(codec, nullptr), "Drain decoder");
                draining = true;
            } else {
                check(r, "Read media packet");
                if (packet->stream_index == stream->index)
                    check(avcodec_send_packet(codec, packet), "Submit media packet");
                av_packet_unref(packet);
            }
        }
    }
    void lookAhead() {
        const double step = frame->duration > 0 ? frame->duration * tick : 1 / rate;
        next = pts + step;
        if (readFrame(pending)) {
            const auto ts = pending->best_effort_timestamp;
            if (ts != AV_NOPTS_VALUE && origin != AV_NOPTS_VALUE) {
                const double candidate = (double(ts) - origin) * tick;
                if (candidate > pts)
                    next = candidate;
            }
        } else {
            // Round off timebase quantization of the very last frame.
            if (stream->duration * tick > pts && std::abs(stream->duration * tick - next) <= tick)
                next = stream->duration * tick;
        }
    }
    void advance(double target) {
        if (pending->data[0]) {
            av_frame_unref(frame);
            av_frame_move_ref(frame, pending);
            pts = next;
        } else {
            // Loop only after the delayed frames have been drained. Once
            // the period is known we can skip whole loops in a single seek.
            base += next * std::max(1., std::floor((target - base + epsilon) / next));
            int64_t start = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
            check(av_seek_frame(format, stream->index, start, AVSEEK_FLAG_BACKWARD), "Rewind video");
            avcodec_flush_buffers(codec);
            draining = false;
            if (!readFrame(frame))
                throw std::runtime_error("No frame after rewind");
            pts = 0;
        }
        lookAhead();
    }
    Picture pixels() {
        checkStop();
        auto out = std::make_shared<Frame>();
        int w = out->w = frame->width, h = out->h = frame->height;
        out->pts = pts;
        out->duration = still ? 0 : next - pts;
        auto sar = av_guess_sample_aspect_ratio(format, stream, frame);
        if (sar.num > 0 && sar.den > 0)
            out->sar = av_q2d(sar);
        auto pixelFormat = planar(AVPixelFormat(frame->format));
        converter.ptr = sws_getCachedContext(converter, w, h, pixelFormat, w, h, AV_PIX_FMT_RGBA,
                                             SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!converter.ptr)
            throw std::runtime_error("Unsupported pixel format");
        auto matrix = frame->colorspace;
        if (matrix == AVCOL_SPC_UNSPECIFIED)
            matrix = stream->codecpar->color_space;
        auto range = frame->color_range;
        if (range == AVCOL_RANGE_UNSPECIFIED)
            range = stream->codecpar->color_range;
        if (pixelFormat != frame->format)
            range = AVCOL_RANGE_JPEG;
        if (!(av_pix_fmt_desc_get(pixelFormat)->flags & AV_PIX_FMT_FLAG_RGB)) {
            const int* table = sws_getCoefficients(coefficients(matrix));
            check(sws_setColorspaceDetails(converter, table, range == AVCOL_RANGE_JPEG, table, 1, 0,
                                           65536, 65536),
                  "Set color conversion");
        }
        const size_t bytes = size_t(w) * h * 4;
        out->rgba.resize(bytes + AV_INPUT_BUFFER_PADDING_SIZE);
        uint8_t* dst[4] = {out->rgba.data()};
        int stride[4] = {4 * w};
        int rows = sws_scale(converter, frame->data, frame->linesize, 0, h, dst, stride);
        if (rows != h)
            throw std::runtime_error("Incomplete color conversion");
        out->rgba.resize(bytes);
#if LIBAVUTIL_VERSION_MAJOR >= 61
        if (frame->alpha_mode == AVALPHA_MODE_PREMULTIPLIED) {
            for (size_t i = 0; i < bytes; i += 4) {
                int alpha = out->rgba[i + 3];
                if (alpha == 0 || alpha == 255)
                    continue;
                for (int c = 0; c < 3; ++c)
                    out->rgba[i + c] = std::min(255, (255 * out->rgba[i + c] + alpha / 2) / alpha);
            }
        }
#endif
        orient(*out, frame, stream->codecpar);
        return out;
    }

  public:
    double rate = 0;
    bool still = false;
    Source(const Source&) = delete;
    Source& operator=(const Source&) = delete;
    explicit Source(const Path& path, const std::atomic_bool* stop = nullptr) {
        format.ptr = require(avformat_alloc_context());
        input.openFile(path, format, stop);
        checkStop();
        check(avformat_open_input(&format.ptr, nullptr, nullptr, nullptr), "Open media container");
        check(avformat_find_stream_info(format, nullptr), "Probe media streams");
        const AVCodec* decoder = nullptr;
        int index = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
        check(index, "Find supported video stream");
        stream = format->streams[index];
        if (stream->disposition & AV_DISPOSITION_ATTACHED_PIC)
            throw std::runtime_error("No video stream beyond cover art");
        for (unsigned i = 0; i < format->nb_streams; ++i)
            if (format->streams[i] != stream)
                format->streams[i]->discard = AVDISCARD_ALL;
        codec.ptr = require(avcodec_alloc_context3(decoder));
        check(avcodec_parameters_to_context(codec, stream->codecpar), "Read codec parameters");
        codec->pkt_timebase = stream->time_base;
        codec->thread_count = 2;
        codec->max_pixels = 4096LL * 8192;
        codec->err_recognition = AV_EF_EXPLODE | AV_EF_CRCCHECK;
        check(avcodec_open2(codec, decoder, nullptr), "Open video decoder");
        tick = av_q2d(stream->time_base);
        auto guessed = av_guess_frame_rate(format, stream, nullptr);
        rate = guessed.num > 0 && guessed.den > 0 ? av_q2d(guessed) : 30;
        if (!readFrame(frame))
            throw std::runtime_error("Media contains no readable frames");
        origin = frame->best_effort_timestamp;
        lookAhead();
        still = !pending->data[0];
        if (still) {
            rate = 0;
            next = forever;
        }
    }
    Sample sample(double target) {
        // Only convert the last frame due. Never queue expired frames.
        while (base + next <= target + epsilon)
            advance(target);
        return {pixels(), base + pts, base + next};
    }
};
} // namespace

struct Decoder::Impl {
    Source source;
    Sample current;
    explicit Impl(const Path& path) : source(path), current(source.sample(0)) {}
};
Decoder::Decoder(const Path& file) : p(std::make_unique<Impl>(file)) {
}
Decoder::~Decoder() = default;
bool Decoder::still() const {
    return p->source.still;
}
double Decoder::fps() const {
    return p->source.rate;
}
Picture Decoder::at(double seconds) {
    if (!std::isfinite(seconds))
        throw std::invalid_argument("Invalid media time");
    if (seconds + epsilon >= p->current.end)
        p->current = p->source.sample(seconds);
    return p->current.picture;
}

struct Stream::Impl {
    std::mutex mutex;
    std::condition_variable changed;
    std::atomic_bool stop = false;
    double target = 0, rate = 0;
    bool image = false;
    std::string failure;
    std::deque<Sample> queue;
    std::thread worker;

    Impl(const Path& file, double start)
        : target(start), worker([this, file, start] { run(file, start); }) {}
    ~Impl() {
        {
            std::lock_guard lock(mutex);
            stop = true;
        }
        changed.notify_one();
        worker.join();
    }
    void run(const Path& file, double time) {
        try {
            Source source(file, &stop);
            while (!stop) {
                auto frame = source.sample(time);
                std::unique_lock lock(mutex);
                if (stop)
                    return;
                rate = source.rate;
                image = source.still;
                queue.push_back(std::move(frame));
                if (image)
                    return;
                // Keep one visible frame and up to three future frames.
                // At 4K and above allow only one future frame.
                const size_t capacity = queue.back().picture->rgba.size() >= 24 * 1024 * 1024 ? 2 : 4;
                changed.wait(lock, [&] { return stop || queue.size() < capacity; });
                time = std::max(target, queue.back().end);
            }
        } catch (const std::exception& e) {
            std::lock_guard lock(mutex);
            failure = utf8(file) + ": " + e.what();
        }
    }
};
Stream::Stream(const Path& file, double start) : p(std::make_unique<Impl>(file, start)) {
}
Stream::~Stream() = default;
bool Stream::still() const {
    std::lock_guard lock(p->mutex);
    return p->image;
}
double Stream::fps() const {
    std::lock_guard lock(p->mutex);
    return p->rate;
}
std::string Stream::error() const {
    std::lock_guard lock(p->mutex);
    return p->failure;
}
Picture Stream::at(double seconds) {
    std::lock_guard lock(p->mutex);
    if (p->queue.empty())
        return {};
    if (std::isfinite(seconds))
        p->target = std::max(p->target, seconds);
    while (p->queue.size() > 1 && p->queue[1].begin <= p->target + epsilon)
        p->queue.pop_front();
    p->changed.notify_one();
    return p->queue.front().picture;
}
} // namespace gf
