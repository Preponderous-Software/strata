// View-volume culling: the four side planes of a view-projection matrix and
// a box test against them.
//
// Only the side planes are used. The near and far planes depend on the depth
// convention (GL, zero-to-one, reversed-Z) and, for a shadow cascade, anything
// between the light and the cascade must still cast into it, so a z test could
// drop a visible or shadow-casting object. A box is culled only when it lies
// wholly outside one side plane, so everything inside the volume is kept.
// Pure arithmetic: no GL, so it is unit-tested directly.
#pragma once

#include <array>

#include <glm/glm.hpp>

#include "render/ray_pick.hpp"  // Aabb

namespace strata::render {

struct Frustum {
    // Planes (a, b, c, d) with unit (a, b, c); a point p is inside when
    // dot(abc, p) + d >= 0. Order: left, right, bottom, top.
    std::array<glm::vec4, 4> planes{};
    bool valid = false;  // false: nothing is ever culled
};

// Gribb-Hartmann extraction from clip = viewProj * world. `margin` pushes
// every plane outwards by that many world units (filter taps, normal offset).
Frustum frustumFromViewProj(const glm::mat4& viewProj, float margin = 0.0f);

// True when the box may touch the volume (conservative: never false for a
// box that touches it). An invalid frustum accepts everything.
bool frustumIntersectsAabb(const Frustum& frustum, const Aabb& box);

}  // namespace strata::render
