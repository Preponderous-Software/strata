// The sun's shadows: each primitive's outline projected along the light onto
// the ground plane, cut to each ground box it lies on and filled with that
// box's colour in shadow. Filling with a fixed colour means overlapping
// shadows do not darken twice, as with a shadow map.
#include <algorithm>
#include <cmath>

#include "render/simple/core.hpp"

namespace strata::render::simple {
namespace {

constexpr int kMaxPoints = 16;

float cross(const glm::vec2& o, const glm::vec2& a, const glm::vec2& b) {
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

// The outline swept by a convex polygon (either winding) moved from `from` to
// `to`: the edges facing that way go with `to`, the others stay at `from`, and
// the two vertices between them appear at both. Returns at most n + 2 points.
int swept(const glm::vec2* base, int n, const glm::vec2& from, const glm::vec2& to, glm::vec2* out) {
    const glm::vec2 way = to - from;
    const float winding = cross(base[0], base[1], base[2]) < 0.0f ? -1.0f : 1.0f;
    auto faces = [&](int a, int b) {
        const glm::vec2 edge = base[b] - base[a];
        return (edge.x * way.y - edge.y * way.x) * winding < 0.0f;
    };
    bool before = faces(n - 1, 0);
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const bool after = faces(i, i + 1 == n ? 0 : i + 1);
        out[count++] = base[i] + (before ? to : from);
        if (after != before) out[count++] = base[i] + (after ? to : from);
        before = after;
    }
    return count;
}

// Keeps the part of a convex polygon where sign * p[axis] <= sign * limit.
int cut(const glm::vec2* in, int n, glm::vec2* out, int axis, float limit, float sign) {
    int count = 0;
    for (int i = 0; i < n; ++i) {
        const glm::vec2& a = in[i];
        const glm::vec2& b = in[i + 1 == n ? 0 : i + 1];
        const float da = sign * (limit - a[axis]), db = sign * (limit - b[axis]);
        if (da >= 0.0f) out[count++] = a;
        if ((da >= 0.0f) != (db >= 0.0f)) out[count++] = a + (b - a) * (da / (da - db));
    }
    return count;
}

}  // namespace

bool Core::shadowsNow() const {
    return sun_ && hasGround_ && lighting_.cascade_count != 0 && sky_.shadowStrength > 0.0f && toLight_.y > 0.01f;
}

// Anything that does not rise clear of the ground casts nothing.
bool Core::casts(const StrataRenderItem& item) const {
    if (made(item)) return false;
    const bool tall = item.kind == STRATA_PRIMITIVE_CYLINDER || item.kind == STRATA_PRIMITIVE_CAPSULE;
    return item.position[1] + std::fabs(item.scale[1]) * (tall ? 1.0f : 0.5f) > groundY_ + 0.3f;
}

// A circle of eight points across the light, for the round ends.
void Core::shadowCircle(glm::vec3* circle) const {
    const glm::vec3 u = glm::normalize(glm::cross(toLight_, glm::vec3(0.0f, 0.0f, 1.0f)));
    const glm::vec3 v = glm::cross(toLight_, u);
    for (int i = 0; i < 8; ++i) {
        const float c = (i == 0 ? 1.0f : i == 4 ? -1.0f : i == 2 || i == 6 ? 0.0f : i == 1 || i == 7 ? 0.7071f : -0.7071f);
        const float s = (i == 2 ? 1.0f : i == 6 ? -1.0f : i == 0 || i == 4 ? 0.0f : i < 4 ? 0.7071f : -0.7071f);
        circle[i] = (u * c + v * s) * 0.54f;
    }
}

int Core::shadowOutline(const StrataRenderItem& item, const glm::vec3* circle, glm::vec2* outline) const {
    // Ground metres moved per metre of height.
    const float slideX = toLight_.x / toLight_.y, slideZ = toLight_.z / toLight_.y;
    const glm::vec3 centre(item.position[0], item.position[1], item.position[2]);
    const glm::vec3 scale(std::fabs(item.scale[0]), std::fabs(item.scale[1]), std::fabs(item.scale[2]));
    const bool tall = item.kind == STRATA_PRIMITIVE_CYLINDER || item.kind == STRATA_PRIMITIVE_CAPSULE;
    const float halfHigh = scale.y * (tall ? 1.0f : 0.5f);

    // Where a point at this height above the ground lands, from the spot
    // under it.
    auto slid = [&](float y) {
        const float height = std::max(y - groundY_, 0.0f);
        return glm::vec2(-slideX * height, -slideZ * height);
    };
    int n = 0;
    const glm::vec2 at(centre.x, centre.z);
    if (item.kind == STRATA_PRIMITIVE_CUBE) {
        const float x = scale.x * 0.5f, z = scale.z * 0.5f;
        const glm::vec2 base[4] = {at + glm::vec2(-x, -z), at + glm::vec2(x, -z), at + glm::vec2(x, z),
                                   at + glm::vec2(-x, z)};
        n = swept(base, 4, slid(centre.y - halfHigh), slid(centre.y + halfHigh), outline);
    } else if (item.kind == STRATA_PRIMITIVE_CYLINDER) {
        glm::vec2 base[6];
        for (int i = 0; i < 6; ++i) {
            const MeshVertex& m = cylinder_.vertices[static_cast<size_t>(i)];
            base[i] = at + glm::vec2(m.x * scale.x, m.z * scale.z);
        }
        n = swept(base, 6, slid(centre.y - halfHigh), slid(centre.y + halfHigh), outline);
    } else if (item.kind == STRATA_PRIMITIVE_CAPSULE) {
        glm::vec2 base[8];
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c = circle[i] * scale;
            base[i] = at + glm::vec2(c.x - slideX * c.y, c.z - slideZ * c.y);
        }
        n = swept(base, 8, slid(centre.y - 0.5f * scale.y), slid(centre.y + 0.5f * scale.y), outline);
    } else {
        // A sphere's ring across the light lands as an ellipse, in order.
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 p = centre + circle[i] * scale;
            outline[n++] = glm::vec2(p.x, p.z) + slid(p.y);
        }
    }
    return n;
}

int Core::onGround(const Box& box, const glm::vec2* outline, int size, const glm::vec2& lo, const glm::vec2& hi,
                   glm::vec2* out) const {
    if (lo.x >= box.max.x || hi.x <= box.min.x || lo.y >= box.max.z || hi.y <= box.min.z ||
        box.max.y < groundY_ - 0.01f) {
        return 0;
    }
    glm::vec2 a[kMaxPolygon], b[kMaxPolygon];
    const glm::vec2* piece = outline;
    glm::vec2* spare = a;
    int count = size;
    auto keep = [&](int axis, float limit, float sign) {
        count = cut(piece, count, spare, axis, limit, sign);
        piece = spare;
        spare = spare == a ? b : a;
    };
    if (lo.x < box.min.x) keep(0, box.min.x, -1.0f);
    if (hi.x > box.max.x) keep(0, box.max.x, 1.0f);
    if (lo.y < box.min.z) keep(1, box.min.z, -1.0f);
    if (hi.y > box.max.z) keep(1, box.max.z, 1.0f);
    if (count < 3) return 0;
    std::copy(piece, piece + count, out);
    return count;
}

void Core::drawShadows() {
    if (!shadowsNow() || ground_.empty()) return;
    glm::vec3 circle[8];
    shadowCircle(circle);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 shadowed = lightOn(up, 1.0f - sky_.shadowStrength);

    for (const StrataRenderItem& item : items_) {
        if (!casts(item)) continue;
        glm::vec2 outline[kMaxPoints];
        const int n = shadowOutline(item, circle, outline);
        drawShadow(outline, n, shadowed);
    }
}

// Fills the outline on every ground box it lies on.
void Core::drawShadow(const glm::vec2* outline, int size, const glm::vec3& shadowed) {
    glm::vec2 lo = outline[0], hi = outline[0];
    for (int i = 1; i < size; ++i) {
        const glm::vec2& p = outline[i];
        if (p.x < lo.x) lo.x = p.x;
        if (p.x > hi.x) hi.x = p.x;
        if (p.y < lo.y) lo.y = p.y;
        if (p.y > hi.y) hi.y = p.y;
    }
    if (!frustumIntersectsAabb(frustum_, Aabb{{lo.x, groundY_, lo.y}, {hi.x, groundY_ + 0.3f, hi.y}})) return;

    auto on = [&](Ground& g) {
        glm::vec2 piece[kMaxPolygon];
        const int count = onGround(g.box, outline, size, lo, hi, piece);
        if (count == 0 || made(items_[g.item])) return;
        glm::vec3 clips[kMaxPolygon];
        for (int i = 0; i < count; ++i) clips[i] = clip(glm::vec3(piece[i].x, g.box.max.y, piece[i].y));
        if (!g.shadowReady) {
            const StrataRenderItem& under = items_[g.item];
            const glm::vec3 color(under.color[0], under.color[1], under.color[2]);
            const glm::vec3 top((g.box.min.x + g.box.max.x) * 0.5f, g.box.max.y, (g.box.min.z + g.box.max.z) * 0.5f);
            g.shadow = shade(color, shadowed, fogAmount(top));
            g.shadowReady = true;
        }
        polygon(clips, count, g.shadow, false);
    };
    if (byMinX_.empty()) {  // ground order, so a path's piece lands on top of the grass's
        for (Ground& g : ground_) on(g);
        return;
    }
    const float from = lo.x - widestGround_;
    auto first = std::lower_bound(byMinX_.begin(), byMinX_.end(), from, [this](int i, float x) {
        return ground_[static_cast<size_t>(i)].box.min.x < x;
    });
    for (; first != byMinX_.end(); ++first) {
        Ground& g = ground_[static_cast<size_t>(*first)];
        if (g.box.min.x >= hi.x) break;
        on(g);
    }
}

}  // namespace strata::render::simple
