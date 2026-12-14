#include <glm/gtc/matrix_transform.hpp>

#include "render/frustum.hpp"
#include "test.hpp"

using namespace strata::render;

namespace {

// Camera at the origin looking down -z, 90 degree vertical fov, square.
Frustum cameraFrustum(float margin = 0.0f) {
    const glm::mat4 proj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 100.0f);
    const glm::mat4 view = glm::lookAt(glm::vec3(0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
    return frustumFromViewProj(proj * view, margin);
}

Aabb box(glm::vec3 c, float h) { return Aabb{c - glm::vec3(h), c + glm::vec3(h)}; }

}  // namespace

TEST(frustum_keeps_boxes_in_view) {
    const Frustum f = cameraFrustum();
    CHECK(f.valid);
    CHECK(frustumIntersectsAabb(f, box({0, 0, -10}, 1)));
    CHECK(frustumIntersectsAabb(f, box({9, 9, -10}, 0.5f)));  // inside the 45 degree edge
}

TEST(frustum_culls_boxes_wholly_outside_each_side) {
    const Frustum f = cameraFrustum();
    CHECK(!frustumIntersectsAabb(f, box({-30, 0, -10}, 1)));  // left
    CHECK(!frustumIntersectsAabb(f, box({30, 0, -10}, 1)));   // right
    CHECK(!frustumIntersectsAabb(f, box({0, -30, -10}, 1)));  // below
    CHECK(!frustumIntersectsAabb(f, box({0, 30, -10}, 1)));   // above
}

TEST(frustum_keeps_boxes_straddling_a_plane) {
    const Frustum f = cameraFrustum();
    CHECK(frustumIntersectsAabb(f, box({10, 0, -10}, 2)));   // crosses the right edge
    CHECK(frustumIntersectsAabb(f, box({0, 0, -10}, 500)));  // the camera is inside it
}

TEST(frustum_does_not_cull_by_depth) {
    // Only the four side planes cull; depth is left to the depth test (a shadow caster beyond far must stay).
    const Frustum f = cameraFrustum();
    CHECK(frustumIntersectsAabb(f, box({0, 0, -500}, 1)));
}

TEST(frustum_margin_widens_the_volume) {
    const Aabb b = box({11.5f, 0, -10}, 0.4f);  // just outside the right edge
    CHECK(!frustumIntersectsAabb(cameraFrustum(0.0f), b));
    CHECK(frustumIntersectsAabb(cameraFrustum(3.0f), b));
}

TEST(frustum_works_for_orthographic_and_reversed_z) {
    const glm::mat4 view = glm::lookAt(glm::vec3(0, 50, 0), glm::vec3(0), glm::vec3(0, 0, -1));
    const glm::mat4 ortho = glm::ortho(-10.0f, 10.0f, -10.0f, 10.0f, 0.0f, 100.0f);
    glm::mat4 rev = ortho;
    rev[2][2] = -rev[2][2];  // reversed depth changes only the z row
    rev[3][2] = 1.0f - rev[3][2];
    for (const glm::mat4& p : {ortho, rev}) {
        const Frustum f = frustumFromViewProj(p * view);
        CHECK(frustumIntersectsAabb(f, box({0, 0, 0}, 1)));
        CHECK(frustumIntersectsAabb(f, box({9, 0, 9}, 0.5f)));
        CHECK(!frustumIntersectsAabb(f, box({15, 0, 0}, 1)));
        CHECK(!frustumIntersectsAabb(f, box({0, 0, -15}, 1)));
    }
}

TEST(frustum_degenerate_matrix_culls_nothing) {
    const Frustum f = frustumFromViewProj(glm::mat4(0.0f));
    CHECK(!f.valid);
    CHECK(frustumIntersectsAabb(f, box({1e6f, 0, 0}, 1)));
}
