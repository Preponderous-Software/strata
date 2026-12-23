// The simple renderer's picture: one byte a dot, colour numbers 128..252 being
// a 5x5x5 cube (128 + 25r + 5g + b) blended by a repeating 4x4 dot pattern,
// and the flat convex polygons filled into it.
//
// The pattern repeats every four dots, so a flat colour is four 32-bit words
// (one per row & 3) and a span is filled a word at a time: about one store per
// four dots, and no per-dot arithmetic. Byte x of a row belongs to column
// x & 3 of the pattern, so the buffer and its stride are multiples of four
// (the ends of a span are cut from the same word, little-endian).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "strata/strata.h"

namespace strata::render::simple {

constexpr int kFirstColor = 128;
constexpr int kColorCount = 125;

// A flat colour ready to fill: one word per row & 3. For a host that draws the
// triangles itself it is row[0] alone, 0xRRGGBB.
struct Pattern {
    uint32_t row[4];
};

// The words of each channel for 65 steps (four cube levels of sixteen dots).
class ColorTables {
public:
    ColorTables();
    // r, g and b as the engine's colours, 0..1 (clamped).
    Pattern pattern(float r, float g, float b) const;

private:
    uint32_t words_[3][65][4];
};

// The same colour as 0xRRGGBB.
uint32_t packColor(float r, float g, float b);

// 256 RGB triples: the cube at 128..252, black elsewhere.
// Night: level n is (n / 4) squared of full, for more dark shades.
void writePalette(uint8_t rgb[768], bool night = false);

struct FillCounts {
    uint32_t polygons = 0;
    uint32_t spans = 0;
    uint32_t words = 0;  // 32-bit stores
    uint32_t bytes = 0;  // single-dot stores at the ends of spans
};

// Stores through these are aligned and may alias the picture's bytes.
#if defined(__GNUC__) || defined(__clang__)
using Word __attribute__((may_alias)) = uint32_t;
using HalfWord __attribute__((may_alias)) = uint16_t;
#else
using Word = uint32_t;
using HalfWord = uint16_t;
#endif

class Canvas {
public:
    // pixels and stride_bytes must be multiples of four; stride >= width.
    void attach(uint8_t* pixels, int width, int height, int stride);
    int width() const { return width_; }
    int height() const { return height_; }

    // With an output, polygons become triangles for the host to draw and no dot
    // is stored here; nullptr goes back to filling.
    void setOutput(StrataTriangleOutput output, void* user);
    bool hasOutput() const { return output_ != nullptr; }
    // Hands over what is still waiting.
    void flush();
    // Whole rows y0 to y1, running evenly from one colour to the other. Only
    // with an output.
    void band(int y0, int y1, uint32_t top, uint32_t bottom);

    void fillRow(int y, const Pattern& pattern);
    // A convex polygon of n >= 3 vertices in dots, either winding. A dot is
    // filled when its centre is inside (left and top edges included), so
    // polygons sharing an edge neither overlap nor leave a gap.
    void fillConvex(const float* xs, const float* ys, int n, const Pattern& pattern);

    FillCounts counts;

private:
    static constexpr int kMaxVertices = 48;

    static void span(uint8_t* row, int x0, int x1, uint32_t word, uint32_t& words, uint32_t& bytes);
    void emit(const float* xs, const float* ys, int n, uint32_t color);
    StrataScreenTriangle& next();
    void fillWide(const float* xs, const float* ys, int n, const Pattern& pattern);

    uint8_t* pixels_ = nullptr;
    int width_ = 0, height_ = 0, stride_ = 0;
    StrataTriangleOutput output_ = nullptr;
    void* user_ = nullptr;
    std::vector<StrataScreenTriangle> room_;    // one more than the list, to align it
    StrataScreenTriangle* list_ = nullptr;      // on a multiple of its size
    int waiting_ = 0;
};

}  // namespace strata::render::simple
