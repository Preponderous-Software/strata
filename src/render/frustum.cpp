#include "render/frustum.hpp"

#include <cmath>

namespace strata::render {

Frustum frustumFromViewProj(const glm::mat4& m, float margin) {
    Frustum f;
    // glm is column-major: row r of the matrix is (m[0][r], m[1][r], m[2][r], m[3][r]).
    const auto row = [&m](int r) { return glm::vec4(m[0][r], m[1][r], m[2][r], m[3][r]); };
    const glm::vec4 r0 = row(0), r1 = row(1), r3 = row(3);
    f.planes = {r3 + r0, r3 - r0, r3 + r1, r3 - r1};
    for (glm::vec4& p : f.planes) {
        const float len = glm::length(glm::vec3(p));
        if (!(len > 1e-12f) || !std::isfinite(len)) return Frustum{};  // degenerate: cull nothing
        p /= len;
        p.w += margin;
    }
    f.valid = true;
    return f;
}

bool frustumIntersectsAabb(const Frustum& f, const Aabb& box) {
    if (!f.valid) return true;
    for (const glm::vec4& p : f.planes) {
        // The box corner furthest along the plane normal.
        const glm::vec3 v(p.x >= 0.0f ? box.max.x : box.min.x, p.y >= 0.0f ? box.max.y : box.min.y,
                          p.z >= 0.0f ? box.max.z : box.min.z);
        if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0.0f) return false;
    }
    return true;
}

}  // namespace strata::render
