#include <glyphfall/core.hpp>
#include <epoxy/gl.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <map>
#include <numeric>
#include <stdexcept>

namespace gf {
namespace {

struct Program {
    GLuint id = 0;
    explicit Program(const Path& path) {
        std::ifstream file(path);
        if (!file)
            throw std::runtime_error("Cannot open " + path.string());
        std::string text(std::istreambuf_iterator<char>(file), {});
        const char* source = text.c_str();
        GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        char log[4096]{};
        if (!ok) {
            glGetShaderInfoLog(shader, sizeof log, nullptr, log);
            glDeleteShader(shader);
            throw std::runtime_error(path.string() + " " + log);
        }
        id = glCreateProgram();
        glAttachShader(id, shader);
        glLinkProgram(id);
        glDetachShader(id, shader);
        glDeleteShader(shader);
        glGetProgramiv(id, GL_LINK_STATUS, &ok);
        if (!ok) {
            glGetProgramInfoLog(id, sizeof log, nullptr, log);
            glDeleteProgram(id);
            throw std::runtime_error(path.string() + " " + log);
        }
    }
    GLint location(const char* name) const { return glGetUniformLocation(id, name); }
    Program(const Program&) = delete;
    ~Program() { glDeleteProgram(id); }
};

struct Texture {
    GLuint id = 0;
    Texture() = default;
    Texture(const Texture&) = delete;
    ~Texture() { glDeleteTextures(1, &id); }

    void allocate(int w, int h, GLenum internal, GLint filter, int levels = 1) {
        glDeleteTextures(1, &id);
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexStorage2D(GL_TEXTURE_2D, levels, internal, w, h);
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("Cannot allocate GPU texture " + std::to_string(w) + "x" +
                                     std::to_string(h));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
};

// Matches std140 Typeface in analyze.comp, less than the GL 4.3 minimum
// supported UBO size. Ranks and densities are calibrated at each strike.
struct Typeface {
    float metric[95][4]{};
    float shape[95][16]{};
    GLuint lookup[256][4]{};

    explicit Typeface(const Atlas& atlas) {
        const auto& glyphs = atlas.glyphs;
        std::array<int, 95> order;
        std::iota(order.begin(), order.end(), 0);
        std::stable_sort(order.begin(), order.end(),
                         [&](int a, int b) { return glyphs[a].ink < glyphs[b].ink; });
        for (int i = 0; i < 95; ++i) {
            const Glyph& g = glyphs[i];
            metric[i][0] = g.ink / glyphs[order.back()].ink;
            metric[i][1] = g.cx;
            metric[i][2] = g.cy;
            float norm2 = 0;
            for (int j = 0; j < 16; ++j) {
                float d = g.mask[j] - g.ink;
                shape[i][j] = d;
                norm2 += d * d;
            }
            if (norm2 > 0)
                for (float& d : shape[i])
                    d /= std::sqrt(norm2);
            lookup[i][0] = order[i];
        }
        // Sparse nonzero levels start with punctuation. The shader decides
        // separately when the source is dark enough to use a genuine space.
        int rank = 1;
        for (int i = 0; i < 256; ++i) {
            while (rank < 94 && 2 * i / 255.f > metric[order[rank]][0] + metric[order[rank + 1]][0])
                ++rank;
            lookup[i][1] = rank;
        }
    }
};

struct Strike {
    Texture atlas;
    GLuint buffer = 0;
    int pad;
    Strike(const Path& font, int cw) {
        Atlas a = makeAtlas(font, cw);
        pad = a.pad;
        int w = 16 * (a.cw + 2 * pad), h = 6 * (a.ch + 2 * pad);
        atlas.allocate(w, h, GL_R8, GL_LINEAR);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, a.pixels.data());
        Typeface table(a);
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_UNIFORM_BUFFER, buffer);
        glBufferData(GL_UNIFORM_BUFFER, sizeof table, &table, GL_STATIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
    }
    Strike(const Strike&) = delete;
    ~Strike() { glDeleteBuffers(1, &buffer); }
};

int strikeWidth(int w, int cols) {
    int cw = std::max(5, (w + cols - 1) / cols);
    if (cw <= 32)
        return cw;
    // Bound the persistent atlas cache even after many arbitrary resizes.
    for (int n : {40, 48, 64, 80})
        if (cw <= n)
            return n;
    return 96;
}

struct Resources {
    Path root;
    Program premultiply, analyze;
    std::map<int, Strike> strikes;
    Texture source;
    std::weak_ptr<const Frame> uploaded;
    int w = 0, h = 0;
    GLint limit = 0;
    explicit Resources(const Path& base)
        : root(base), premultiply(base / "shaders/ascii/premultiply.comp"),
          analyze(base / "shaders/ascii/analyze.comp") {
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    }

    // One staging texture shared within the event thread's context. Outputs
    // displaying the same frame (also both refinement levels) reuse its mip chain.
    void prepare(const Picture& f) {
        glActiveTexture(GL_TEXTURE0);
        if (uploaded.lock() == f) {
            glBindTexture(GL_TEXTURE_2D, source.id);
            return;
        }
        if (f->w > limit || f->h > limit)
            throw std::runtime_error("Source exceeds GL_MAX_TEXTURE_SIZE " + std::to_string(limit));
        uploaded.reset();
        if (w != f->w || h != f->h) {
            w = h = 0;
            int levels = std::bit_width(unsigned(std::max(f->w, f->h)));
            source.allocate(f->w, f->h, GL_RGBA8, GL_LINEAR, levels);
            w = f->w;
            h = f->h;
        } else
            glBindTexture(GL_TEXTURE_2D, source.id);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, f->rgba.data());
        glUseProgram(premultiply.id);
        glBindImageTexture(0, source.id, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA8);
        glDispatchCompute((w + 15) / 16, (h + 15) / 16, 1);
        glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        glGenerateMipmap(GL_TEXTURE_2D);
        glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA8);
        glUseProgram(0);
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("Cannot upload source to OpenGL");
        uploaded = f;
    }
};

std::shared_ptr<Resources> sharedResources(const Path& root) {
    // The context lives on the event thread. The weak reference owns no GL
    // objects and expires when the last Renderer is destroyed before shutdown.
    thread_local std::weak_ptr<Resources> current;
    if (auto r = current.lock(); r && r->root == root)
        return r;
    auto r = std::make_shared<Resources>(root);
    current = r;
    return r;
}

// Read a small fixed thumbnail directly from the two immutable CPU frames.
// This detects simultaneous changes over the picture without a GPU readback.
bool sceneCut(const Frame& a, const Frame& b) {
    if (a.w != b.w || a.h != b.h || a.sar != b.sar)
        return true;
    int sum = 0;
    for (int y = 0; y < 18; ++y)
        for (int x = 0; x < 32; ++x) {
            size_t pos = 4 * (size_t((2 * y + 1) * a.h / 36) * a.w + (2 * x + 1) * a.w / 64);
            for (int c = 0; c < 3; ++c) {
                sum += std::abs(a.rgba[pos + c] * a.rgba[pos + 3] - b.rgba[pos + c] * b.rgba[pos + 3]);
            }
        }
    return sum > 32 * 18 * 3 * 255 * 30;
}

struct Level {
    Texture cells;
    Grid grid;
    bool mono = false, contain = false, spaces = false;
    bool cached = false, history = false;
};
} // namespace

struct Renderer::Impl {
    std::shared_ptr<Resources> gpu;
    Picture picture;
    std::map<int, Level> levels;
    explicit Impl(const Path& root) : gpu(sharedResources(root)) {}
};

Renderer::Renderer(const Path& root) : p(std::make_unique<Impl>(root)) {
}
Renderer::~Renderer() = default;

void Renderer::reset() {
    p->levels.clear();
    p->picture.reset();
}

void Renderer::retain(int a, int b) {
    std::erase_if(p->levels, [&](auto& entry) { return entry.first != a && entry.first != b; });
}

void Renderer::upload(Picture frame) {
    if (!frame || frame->w < 1 || frame->h < 1 ||
        size_t(frame->w) * frame->h * 4 != frame->rgba.size() ||
        !(frame->sar > 0 && std::isfinite(frame->sar)))
        throw std::invalid_argument("Invalid RGBA source dimensions or aspect ratio");
    if (frame == p->picture)
        return;
    p->gpu->prepare(frame);
    bool cut = !p->picture || sceneCut(*p->picture, *frame);
    for (auto& [cols, l] : p->levels) {
        l.history = l.cached && !cut;
        l.cached = false;
    }
    p->picture = std::move(frame);
}

Grid Renderer::analyze(Size size, int cols, const Settings& s) {
    if (!p->picture)
        throw std::logic_error("Renderer requires a source frame");
    auto& gpu = *p->gpu;
    if (size.w <= 0 || size.h <= 0 || cols <= 0 || cols > gpu.limit)
        throw std::invalid_argument("Invalid grid width or output size");
    int64_t rows = (int64_t(size.h) * cols + 2LL * size.w - 1) / (2LL * size.w);
    if (rows > gpu.limit)
        throw std::invalid_argument("Grid height exceeds OpenGL texture limit");
    auto& level = p->levels[cols];
    bool resize = !level.cells.id || level.grid.size != size;
    bool compatible =
        !resize && level.mono == s.mono && level.contain == s.contain && level.spaces == s.spaces;
    if (level.cached && compatible)
        return level.grid;

    glActiveTexture(GL_TEXTURE0);
    int cw = strikeWidth(size.w, cols);
    auto& strike = gpu.strikes.try_emplace(cw, gpu.root / "fonts/mono.ttf", cw).first->second;
    if (resize) {
        level.cells.allocate(cols, int(rows), GL_RGBA32F, GL_NEAREST);
        level.grid = {level.cells.id, strike.atlas.id, cols, int(rows), cw, 2 * cw, strike.pad, size};
    }

    const Frame& f = *p->picture;
    gpu.prepare(p->picture);
    double ratio = double(size.w) * f.h / (double(size.h) * f.w * f.sar);
    double x = s.contain ? std::max(1., ratio) : std::min(1., ratio);
    double y = x / ratio;
    double cellHeight = 2. * size.w / (size.h * double(cols));
    double footprint = std::max(x * f.w / cols / 4., y * f.h * cellHeight / 8.);
    auto& program = gpu.analyze;
    glUseProgram(program.id);
    glUniform2f(program.location("cell"), 1.f / cols, float(cellHeight));
    glUniform2f(program.location("scaleUV"), float(x), float(y));
    glUniform1f(program.location("lod"), float(std::max(0., std::log2(footprint))));
    glUniform1i(program.location("history"), compatible && level.history);
    glUniform1i(program.location("mono"), s.mono);
    glUniform1i(program.location("spaces"), s.spaces);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, strike.buffer);
    glBindImageTexture(0, level.cells.id, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    glDispatchCompute((cols + 7) / 8, (int(rows) + 7) / 8, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, 0);
    glUseProgram(0);

    level.history = true;
    level.cached = true;
    level.mono = s.mono;
    level.contain = s.contain;
    level.spaces = s.spaces;
    return level.grid;
}
} // namespace gf
