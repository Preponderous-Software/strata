#include "render/simple/fill.hpp"

#include <cstring>

namespace strata::render::simple {
namespace {

constexpr uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// Smallest integer >= v; v is clamped so that the cast cannot overflow.
int ceilDot(float v) {
    if (!(v > -1000000.0f)) return -1000000;
    if (v > 1000000.0f) return 1000000;
    const int i = static_cast<int>(v);
    return static_cast<float>(i) < v ? i + 1 : i;
}

// What a triangle's corner can hold, less a little: sixteenths in 16 bits.
constexpr float kFarthest = 2000.0f;
constexpr int kListRoom = 1024;

int step64(float v) {
    if (!(v > 0.0f)) return 0;
    if (v >= 1.0f) return 64;
    return static_cast<int>(v * 64.0f + 0.5f);
}

}  // namespace

ColorTables::ColorTables() {
    const int weight[3] = {25, 5, 1};
    for (int c = 0; c < 3; ++c) {
        for (int q = 0; q <= 64; ++q) {
            for (int y = 0; y < 4; ++y) {
                uint8_t bytes[4];
                for (int x = 0; x < 4; ++x) {
                    const int level = (q + 15 - kBayer[y][x]) >> 4;
                    // The cube's base number rides in the blue table.
                    bytes[x] = static_cast<uint8_t>(level * weight[c] + (c == 2 ? kFirstColor : 0));
                }
                std::memcpy(&words_[c][q][y], bytes, 4);
            }
        }
    }
}

Pattern ColorTables::pattern(float r, float g, float b) const {
    const uint32_t* wr = words_[0][step64(r)];
    const uint32_t* wg = words_[1][step64(g)];
    const uint32_t* wb = words_[2][step64(b)];
    // No byte exceeds 252, so the additions never carry between dots.
    return {{wr[0] + wg[0] + wb[0], wr[1] + wg[1] + wb[1], wr[2] + wg[2] + wb[2], wr[3] + wg[3] + wb[3]}};
}

uint32_t packColor(float r, float g, float b) {
    // The smallest byte a host that takes byte * 64 / 255, rounded down, turns
    // into the same one of the 65 steps.
    auto byte = [](float v) { return static_cast<uint32_t>(step64(v) * 255 + 63) >> 6; };
    return byte(r) << 16 | byte(g) << 8 | byte(b);
}

void writePalette(uint8_t rgb[768], bool night) {
    std::memset(rgb, 0, 768);
    for (int i = 0; i < kColorCount; ++i) {
        uint8_t* entry = rgb + 3 * (kFirstColor + i);
        const int level[3] = {i / 25, i / 5 % 5, i % 5};
        for (int k = 0; k < 3; ++k) {
            entry[k] = static_cast<uint8_t>(night ? level[k] * level[k] * 255 / 16 : level[k] * 255 / 4);
        }
    }
}

void Canvas::attach(uint8_t* pixels, int width, int height, int stride) {
    pixels_ = pixels;
    width_ = width;
    height_ = height;
    stride_ = stride;
  }

// One span, inlined into both callers. Heads and tails are at most a byte and
// a halfword each; the middle is eight words a turn.
inline void Canvas::span(uint8_t* row, int x0, int x1, uint32_t word, uint32_t& words, uint32_t& bytes) {
    int x = x0;
    if ((x & 1) != 0 && x < x1) {
        row[x] = static_cast<uint8_t>(word >> ((x & 3) * 8));
        ++x;
        ++bytes;
    }
    if ((x & 2) != 0 && x + 2 <= x1) {
        *reinterpret_cast<HalfWord*>(row + x) = static_cast<uint16_t>(word >> 16);
        x += 2;
        bytes += 2;
    }
    if ((x & 3) == 0) {
        Word* at = reinterpret_cast<Word*>(row + x);
        const int n = (x1 - x) >> 2;
        Word* const end = at + n;
        for (Word* const eights = at + (n & ~7); at != eights; at += 8) {
            at[0] = word;
            at[1] = word;
            at[2] = word;
            at[3] = word;
            at[4] = word;
            at[5] = word;
            at[6] = word;
            at[7] = word;
        }
        while (at != end) *at++ = word;
        words += static_cast<uint32_t>(n);
        x += n * 4;
    }
    if (x + 2 <= x1) {
        *reinterpret_cast<HalfWord*>(row + x) = static_cast<uint16_t>(word >> ((x & 3) * 8));
        x += 2;
        bytes += 2;
    }
    if (x < x1) {
        row[x] = static_cast<uint8_t>(word >> ((x & 3) * 8));
        ++bytes;
    }
}

void Canvas::setOutput(StrataTriangleOutput output, void* user) {
    output_ = output;
    user_ = user;
    waiting_ = 0;
    if (output != nullptr && room_.empty()) {
        room_.resize(kListRoom + 1);
        const auto at = reinterpret_cast<uintptr_t>(room_.data());
        list_ = reinterpret_cast<StrataScreenTriangle*>((at + sizeof *list_ - 1) & ~(sizeof *list_ - 1));
    }
}

void Canvas::flush() {
    if (waiting_ > 0) output_(user_, list_, waiting_);
    waiting_ = 0;
}

inline StrataScreenTriangle& Canvas::next() {
    if (waiting_ == kListRoom) flush();
    return list_[waiting_++];
}

void Canvas::band(int y0, int y1, uint32_t top, uint32_t bottom) {
    const auto right = static_cast<int16_t>(width_ * 16);
    const auto y = static_cast<int16_t>(y0 * 16), below = static_cast<int16_t>(y1 * 16);
    StrataScreenTriangle& a = next();
    a.corner[0] = {0, y, 0, 0, top};
    a.corner[1] = {right, y, 0, 0, top};
    a.corner[2] = {0, below, 0, 0, bottom};
    StrataScreenTriangle& b = next();
    b.corner[0] = {right, y, 0, 0, top};
    b.corner[1] = {right, below, 0, 0, bottom};
    b.corner[2] = {0, below, 0, 0, bottom};
}

// A fan from the first corner, if any of it can show.
void Canvas::emit(const float* xs, const float* ys, int n, uint32_t color) {
    constexpr float kMost = kFarthest * 16.0f;
    int x[kMaxVertices], y[kMaxVertices];
    int minX = 32767, maxX = -32768, minY = 32767, maxY = -32768;
    for (int i = 0; i < n; ++i) {
        const float fx = xs[i] * 16.0f, fy = ys[i] * 16.0f;
        if (!(fx > -kMost && fx < kMost && fy > -kMost && fy < kMost)) {
            fillWide(xs, ys, n, Pattern{{color, 0, 0, 0}});
            return;
        }
        const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
        x[i] = ix;
        y[i] = iy;
        if (ix < minX) minX = ix;
        if (ix > maxX) maxX = ix;
        if (iy < minY) minY = iy;
        if (iy > maxY) maxY = iy;
    }
    // No middle of a dot (8 sixteenths) between its sides, or outside.
    if (maxX <= 8 || maxY <= 8 || minX >= width_ * 16 - 8 || minY >= height_ * 16 - 8) return;
    if ((minX + 7) >> 4 == (maxX + 7) >> 4 || (minY + 7) >> 4 == (maxY + 7) >> 4) return;
    auto set = [&](StrataScreenCorner& corner, int i) {
        corner.x = static_cast<int16_t>(x[i]);
        corner.y = static_cast<int16_t>(y[i]);
        corner.color = color;
    };
    for (int i = 2; i < n; ++i) {
        StrataScreenTriangle& t = next();  // its depths are 0 from the start
        set(t.corner[0], 0);
        set(t.corner[1], i - 1);
        set(t.corner[2], i);
    }
    ++counts.polygons;
}

void Canvas::fillRow(int y, const Pattern& pattern) {
    uint32_t words = 0, bytes = 0;
    span(pixels_ + static_cast<ptrdiff_t>(y) * stride_, 0, width_, pattern.row[y & 3], words, bytes);
    ++counts.spans;
    counts.words += words;
    counts.bytes += bytes;
}

// The two sides of a convex polygon are walked downwards from its top vertex,
// one row at a time, in 16.16 fixed point: a row costs two additions.
void Canvas::fillConvex(const float* xs, const float* ys, int n, const Pattern& pattern) {
    if (output_ != nullptr) return emit(xs, ys, n, pattern.row[0]);
    int topAt = 0;
    float top = ys[0], bottom = ys[0], minX = xs[0], maxX = xs[0];
    for (int i = 1; i < n; ++i) {
        const float x = xs[i], y = ys[i];
        if (y < top) {
            top = y;
            topAt = i;
        }
        if (y > bottom) bottom = y;
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
    }
    if (maxX <= 0.5f || minX >= static_cast<float>(width_) - 0.5f) return;
    int first = ceilDot(top - 0.5f), last = ceilDot(bottom - 0.5f);
    if (first < 0) first = 0;
    if (last > height_) last = height_;
    if (first >= last) return;
    // No dot centre between the leftmost and the rightmost vertex.
    if (ceilDot(minX - 0.5f) >= ceilDot(maxX - 0.5f)) return;
    // Fixed point holds +-32767 dots; anything wider (a face at the near
    // plane) is first cut to the picture's sides.
    if (minX < -16000.0f || maxX > 16000.0f) {
        fillWide(xs, ys, n, pattern);
        return;
    }

    struct Side {
        int at, step, end, x, slope;  // vertex, direction, last row + 1, 16.16
    };
    Side sides[2] = {{topAt, 1, first, 0, 0}, {topAt, n - 1, first, 0, 0}};
    uint8_t* row = pixels_ + static_cast<ptrdiff_t>(first) * stride_;
    uint32_t words = 0, bytes = 0, spans = 0;
    for (int y = first; y < last;) {
        int stop = last;
        for (Side& side : sides) {
            while (side.end <= y) {
                const int a = side.at;
                int b = a + side.step;
                if (b >= n) b -= n;
                side.at = b;
                const int to = ceilDot(ys[b] - 0.5f);
                if (to <= y) continue;
                // The edge is always taken from its upper vertex, so both its
                // polygons compute the same numbers.
                const float slope = (xs[b] - xs[a]) / (ys[b] - ys[a]);
                const float x = xs[a] + (static_cast<float>(y) + 0.5f - ys[a]) * slope;
                // The bias makes x >> 16 the first dot whose centre is at or
                // right of the edge.
                side.x = static_cast<int>((x - 0.5f) * 65536.0f) + 65535;
                side.slope = to - y > 1 ? static_cast<int>(slope * 65536.0f) : 0;
                side.end = to;
            }
            if (side.end < stop) stop = side.end;
        }
        int xa = sides[0].x, xb = sides[1].x;
        const int sa = sides[0].slope, sb = sides[1].slope;
        for (; y < stop; ++y, row += stride_, xa += sa, xb += sb) {
            int x0 = (xa < xb ? xa : xb) >> 16, x1 = (xa < xb ? xb : xa) >> 16;
            if (x0 < 0) x0 = 0;
            if (x1 > width_) x1 = width_;
            if (x0 < x1) {
                ++spans;
                span(row, x0, x1, pattern.row[y & 3], words, bytes);
            }
        }
        sides[0].x = xa;
        sides[1].x = xb;
    }
    ++counts.polygons;
    counts.spans += spans;
    counts.words += words;
    counts.bytes += bytes;
}

// Cuts a huge polygon to just outside the picture's sides (all four, for a
// host's triangles), then fills it.
void Canvas::fillWide(const float* xs, const float* ys, int n, const Pattern& pattern) {
    float ax[kMaxVertices], ay[kMaxVertices], bx[kMaxVertices], by[kMaxVertices];
    auto cut = [](const float* inX, const float* inY, int count, float* outX, float* outY, float limit, float sign) {
        int out = 0;
        for (int i = 0; i < count && out + 2 <= kMaxVertices; ++i) {
            const int j = i + 1 == count ? 0 : i + 1;
            const float da = sign * (limit - inX[i]), db = sign * (limit - inX[j]);
            if (da >= 0.0f) {
                outX[out] = inX[i];
                outY[out++] = inY[i];
            }
            if ((da >= 0.0f) != (db >= 0.0f)) {
                outX[out] = limit;
                outY[out++] = inY[i] + (inY[j] - inY[i]) * (da / (da - db));
            }
        }
        return out;
    };
    int count = cut(xs, ys, n < kMaxVertices ? n : kMaxVertices, ax, ay, -1.0f, -1.0f);
    count = cut(ax, ay, count, bx, by, static_cast<float>(width_) + 1.0f, 1.0f);
    if (output_ != nullptr) {
        count = cut(by, bx, count, ay, ax, -1.0f, -1.0f);
        count = cut(ay, ax, count, by, bx, static_cast<float>(height_) + 1.0f, 1.0f);
    }
    if (count >= 3) fillConvex(bx, by, count, pattern);
}

}  // namespace strata::render::simple
