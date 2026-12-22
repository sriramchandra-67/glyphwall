#include <glyphfall/core.hpp>
#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <fstream>
#include <cmath>
#include <stdexcept>

namespace gf {
namespace {
// Divide pixels that straddle a quadrant boundary by area, even at odd sizes.
Glyph measure(const uint8_t* pixels, int stride, int w, int h) {
    Glyph g;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float ink = pixels[y * stride + x] / 255.f;
            if (!ink)
                continue;
            g.ink += ink;
            g.cx += ink * (x + .5f);
            g.cy += ink * (y + .5f);
            // Quarter-pixel units give an exact integral overlap in each bin.
            for (int i = 4 * y / h; i <= (4 * y + 3) / h; ++i) {
                int dy = std::min(4 * y + 4, (i + 1) * h) - std::max(4 * y, i * h);
                for (int j = 4 * x / w; j <= (4 * x + 3) / w; ++j) {
                    int dx = std::min(4 * x + 4, (j + 1) * w) - std::max(4 * x, j * w);
                    g.mask[i * 4 + j] += ink * (dx * dy) / (w * h);
                }
            }
        }
    }
    g.cx = g.ink ? g.cx / (w * g.ink) : .5f;
    g.cy = g.ink ? g.cy / (h * g.ink) : .5f;
    g.ink /= w * h;
    return g;
}

void check(FT_Error error, const char* operation) {
    if (error)
        throw std::runtime_error(std::string(operation) + " failed, FreeType error " +
                                 std::to_string(error));
}
} // namespace

Atlas makeAtlas(const Path& font, int w) {
    if (w < 1 || w > 512)
        throw std::invalid_argument("Unsupported atlas cell width");
    FT_Library library;
    check(FT_Init_FreeType(&library), "FreeType initialization");
    std::unique_ptr<FT_LibraryRec_, decltype(&FT_Done_FreeType)> lib(library, FT_Done_FreeType);
    FT_Face face;
    std::ifstream input(font, std::ios::binary);
    std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(input), {});
    if (bytes.empty() || FT_New_Memory_Face(library, bytes.data(), long(bytes.size()), 0, &face))
        throw std::runtime_error("Cannot open font " + utf8(font));
    std::unique_ptr<FT_FaceRec_, decltype(&FT_Done_Face)> owned(face, FT_Done_Face);
    if (!FT_IS_SCALABLE(face) || !FT_IS_FIXED_WIDTH(face))
        throw std::runtime_error("Expected a scalable monospace font");

    Atlas a;
    a.cw = w;
    a.ch = 2 * w;
    a.pad = 2;
    int pitch = w + 2 * a.pad, line = a.ch + 2 * a.pad, stride = 16 * pitch;
    a.pixels.resize(stride * line * 6);

    // Use a common baseline and fractional advances. Disabling grid fitting
    // keeps stroke weight and position continuous across neighbouring sizes.
    auto em = std::lround(64.0 * w * face->units_per_EM / face->max_advance_width);
    check(FT_Set_Char_Size(face, 0, em, 72, 72), "Font sizing");
    for (int k = 0; k < 95; ++k) {
        auto index = FT_Get_Char_Index(face, k + 32);
        if (!index)
            throw std::runtime_error("Missing printable ASCII glyph");
        check(FT_Load_Glyph(face, index, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP), "Glyph loading");
        auto slot = face->glyph;
        check(FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL), "Glyph rasterization");
        auto& b = slot->bitmap;
        auto cell = a.pixels.data() + (line * (k / 16) + a.pad) * stride + pitch * (k % 16) + a.pad;
        int y0 = std::lround(.72 * a.ch) - slot->bitmap_top;
        for (int y = 0; y < int(b.rows); ++y) {
            if (y0 + y < 0 || y0 + y >= a.ch)
                continue;
            for (int x = 0; x < int(b.width); ++x) {
                int u = x + slot->bitmap_left;
                if (u >= 0 && u < w)
                    cell[(y0 + y) * stride + u] = b.buffer[y * b.pitch + x];
            }
        }
        a.glyphs[k] = measure(cell, stride, w, a.ch);
    }
    return a;
}
} // namespace gf
