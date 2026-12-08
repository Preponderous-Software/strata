#include <glm/gtc/matrix_transform.hpp>

#include "render/cascades.hpp"
#include "test.hpp"

using namespace strata::render;

namespace {

CascadeInput baseInput() {
    CascadeInput in;
    in.view = glm::lookAt(glm::vec3(10, 20, 30), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
    in.tanHalfFovY = std::tan(glm::radians(30.0f));
    in.aspect = 16.0f / 9.0f;
    in.nearPlane = 0.5f;
    in.farPlane = 400.0f;
    in.shadowDistance = 150.0f;
    in.count = 4;
    in.lambda = 0.6f;
    in.mapSize = 2048;
    in.toLight = glm::normalize(glm::vec3(0.4f, 0.8f, 0.3f));
    return in;
}

}  // namespace

TEST(splits_are_ordered_and_span_near_to_far) {
    const auto s = practicalSplits(0.5f, 150.0f, 4, 0.6f);
    CHECK_NEAR(s[0], 0.5, 1e-6);
    CHECK_NEAR(s[4], 150.0, 1e-4);
    for (int i = 0; i < 4; ++i) CHECK(s[i] < s[i + 1]);
}

TEST(lambda_zero_is_uniform_and_one_is_logarithmic) {
    const auto u = practicalSplits(1.0f, 101.0f, 4, 0.0f);
    CHECK_NEAR(u[1], 26.0, 1e-4);
    CHECK_NEAR(u[2], 51.0, 1e-4);
    const auto l = practicalSplits(1.0f, 10000.0f, 4, 1.0f);
    CHECK_NEAR(l[1], 10.0, 1e-3);
    CHECK_NEAR(l[2], 100.0, 1e-2);
}

TEST(bounding_sphere_contains_the_slice_corners) {
    const float tanHalf = 0.6f, aspect = 1.5f, a = 2.0f, b = 40.0f;
    float c = 0, r = 0;
    sliceBoundingSphere(tanHalf, aspect, a, b, c, r);
    for (float z : {a, b}) {
        for (float sx : {-1.0f, 1.0f}) {
            for (float sy : {-1.0f, 1.0f}) {
                const glm::vec3 corner(sx * z * tanHalf * aspect, sy * z * tanHalf, z);
                CHECK(glm::length(corner - glm::vec3(0, 0, c)) <= r + 1e-3f);
            }
        }
    }
}

TEST(cascade_size_does_not_change_when_the_camera_turns) {
    CascadeInput in = baseInput();
    const Cascades a = computeCascades(in);
    in.view = glm::lookAt(glm::vec3(10, 20, 30), glm::vec3(50, -5, -20), glm::vec3(0, 1, 0));
    const Cascades b = computeCascades(in);
    REQUIRE(a.count == 4 && b.count == 4);
    for (int i = 0; i < 4; ++i) {
        CHECK_NEAR(a.radius[i], b.radius[i], 1e-6);
        CHECK_NEAR(a.texelWorld[i], b.texelWorld[i], 1e-9);
    }
}

TEST(snapping_holds_the_projection_still_for_sub_texel_moves) {
    CascadeInput in = baseInput();
    const Cascades a = computeCascades(in);
    // Move the camera by a tiny fraction of the finest texel: every cascade
    // either keeps its matrix exactly or jumps by a whole texel, never less.
    in.view = glm::translate(in.view, glm::vec3(a.texelWorld[0] * 0.01f, 0, 0));
    const Cascades b = computeCascades(in);
    for (int i = 0; i < 4; ++i) {
        const glm::vec4 originA = a.viewProj[i] * glm::vec4(0, 0, 0, 1);
        const glm::vec4 originB = b.viewProj[i] * glm::vec4(0, 0, 0, 1);
        const float texelsMoved = (originB.x - originA.x) * 2048.0f / 2.0f;
        const float fraction = std::fabs(texelsMoved - std::round(texelsMoved));
        CHECK(fraction < 1e-2f);
    }
}

TEST(each_cascade_covers_its_slice) {
    const CascadeInput in = baseInput();
    const Cascades cascades = computeCascades(in);
    const glm::mat4 inverseView = glm::inverse(in.view);
    float sliceNear = in.nearPlane;
    for (int i = 0; i < cascades.count; ++i) {
        const float sliceFar = cascades.splitFar[i];
        for (float z : {sliceNear, sliceFar}) {
            for (float sx : {-1.0f, 1.0f}) {
                for (float sy : {-1.0f, 1.0f}) {
                    const glm::vec4 viewCorner(sx * z * in.tanHalfFovY * in.aspect, sy * z * in.tanHalfFovY, -z, 1);
                    const glm::vec4 clip = cascades.viewProj[i] * (inverseView * viewCorner);
                    CHECK(std::fabs(clip.x) <= 1.0f + 1e-3f);
                    CHECK(std::fabs(clip.y) <= 1.0f + 1e-3f);
                    CHECK(clip.z >= -1.0f - 1e-3f && clip.z <= 1.0f + 1e-3f);
                }
            }
        }
        sliceNear = sliceFar;
    }
    CHECK_NEAR(cascades.splitFar[3], 150.0, 1e-3);
}

TEST(shadow_distance_is_clamped_to_the_far_plane) {
    CascadeInput in = baseInput();
    in.farPlane = 60.0f;
    const Cascades c = computeCascades(in);
    CHECK_NEAR(c.splitFar[c.count - 1], 60.0, 1e-4);
}

// ABI 1.20: orthographic cameras.

TEST(orthographic_extents_are_read_from_the_projection) {
    const glm::mat4 ortho = glm::ortho(-8.0f, 12.0f, -3.0f, 5.0f, 1.0f, 100.0f);
    float hw = 0, hh = 0, cx = 0, cy = 0;
    CHECK(orthographicExtents(&ortho[0][0], hw, hh, cx, cy));
    CHECK_NEAR(hw, 10.0, 1e-5);
    CHECK_NEAR(hh, 4.0, 1e-5);
    CHECK_NEAR(cx, 2.0, 1e-5);
    CHECK_NEAR(cy, 1.0, 1e-5);
    const glm::mat4 perspective = glm::perspective(glm::radians(60.0f), 1.5f, 0.1f, 100.0f);
    CHECK(!orthographicExtents(&perspective[0][0], hw, hh, cx, cy));
}

TEST(orthographic_cascades_cover_their_box_slices) {
    CascadeInput in = baseInput();
    in.orthographic = true;
    in.halfWidth = 30.0f;
    in.halfHeight = 17.0f;
    in.centreX = 2.0f;
    in.centreY = -1.0f;
    in.nearPlane = 1.0f;
    const Cascades cascades = computeCascades(in);
    const glm::mat4 inverseView = glm::inverse(in.view);
    float sliceNear = in.nearPlane;
    for (int i = 0; i < cascades.count; ++i) {
        const float sliceFar = cascades.splitFar[i];
        for (float z : {sliceNear, sliceFar}) {
            for (float sx : {-1.0f, 1.0f}) {
                for (float sy : {-1.0f, 1.0f}) {
                    // An orthographic slice's corners do not spread with depth.
                    const glm::vec4 viewCorner(in.centreX + sx * in.halfWidth, in.centreY + sy * in.halfHeight, -z, 1);
                    const glm::vec4 clip = cascades.viewProj[i] * (inverseView * viewCorner);
                    CHECK(std::fabs(clip.x) <= 1.0f + 1e-3f);
                    CHECK(std::fabs(clip.y) <= 1.0f + 1e-3f);
                    CHECK(clip.z >= -1.0f - 1e-3f && clip.z <= 1.0f + 1e-3f);
                }
            }
        }
        sliceNear = sliceFar;
    }
}

TEST(orthographic_slice_sphere_is_the_box_diagonal) {
    float centre = 0, radius = 0;
    orthoSliceBoundingSphere(3.0f, 4.0f, 10.0f, 34.0f, centre, radius);
    CHECK_NEAR(centre, 22.0, 1e-5);
    CHECK_NEAR(radius, 13.0, 1e-4);  // sqrt(3^2 + 4^2 + 12^2)
}

// ABI 1.23: shadow_distance 0 fits the view to the scene.

TEST(fit_distance_is_the_deepest_corner_rounded_up_to_a_quarter_octave) {
    const CascadeInput in = baseInput();  // the eye is at (10, 20, 30), looking at the origin
    const strata::render::Aabb ground{glm::vec3(-100, -1, -100), glm::vec3(100, 0, 100)};
    const float fit = fitShadowDistance(in.view, &ground, 1, in.nearPlane, in.farPlane, 150.0f);
    float deepest = 0.0f;
    for (int corner = 0; corner < 8; ++corner) {
        const glm::vec3 p((corner & 1) ? 100.0f : -100.0f, (corner & 2) ? 0.0f : -1.0f, (corner & 4) ? 100.0f : -100.0f);
        deepest = std::max(deepest, -(in.view * glm::vec4(p, 1.0f)).z);
    }
    CHECK(fit >= deepest);
    CHECK(fit < deepest * 1.19f);  // 2^(1/4) is 1.189
    // The same scene a little deeper changes nothing unless it crosses a step.
    const strata::render::Aabb nudged{ground.min, ground.max + glm::vec3(0.0f, 0.0f, 0.1f)};
    CHECK_NEAR(fitShadowDistance(in.view, &nudged, 1, in.nearPlane, in.farPlane, 150.0f), fit, 1e-3);
}

TEST(fit_distance_is_capped_floored_and_falls_back_with_nothing_in_front) {
    const CascadeInput in = baseInput();
    const strata::render::Aabb huge{glm::vec3(-5000, 0, -5000), glm::vec3(5000, 1, 5000)};
    CHECK_NEAR(fitShadowDistance(in.view, &huge, 1, in.nearPlane, in.farPlane, 150.0f), in.farPlane, 1e-4);
    const strata::render::Aabb tiny{glm::vec3(9.9f, 19.9f, 29.0f), glm::vec3(10.1f, 20.1f, 29.2f)};  // right at the eye
    CHECK_NEAR(fitShadowDistance(in.view, &tiny, 1, in.nearPlane, in.farPlane, 150.0f), 2.0 * in.nearPlane, 1e-4);
    CHECK_NEAR(fitShadowDistance(in.view, nullptr, 0, in.nearPlane, in.farPlane, 150.0f), 150.0, 1e-4);
    const strata::render::Aabb behind{glm::vec3(10, 20, 100), glm::vec3(20, 30, 120)};  // behind the camera
    CHECK_NEAR(fitShadowDistance(in.view, &behind, 1, in.nearPlane, in.farPlane, 150.0f), 150.0, 1e-4);
}

TEST(light_rotation_looks_along_minus_to_light_and_has_no_translation) {
    const glm::vec3 toLight = glm::normalize(glm::vec3(0.4f, 0.8f, 0.3f));
    const glm::mat4 r = lightRotation(toLight);
    const glm::vec4 forward = r * glm::vec4(-toLight, 0.0f);  // maps -toLight onto view -z
    CHECK_NEAR(forward.x, 0.0, 1e-5);
    CHECK_NEAR(forward.y, 0.0, 1e-5);
    CHECK_NEAR(forward.z, -1.0, 1e-5);
    CHECK_NEAR(r[3][0], 0.0, 1e-6);
    CHECK_NEAR(r[3][1], 0.0, 1e-6);
    CHECK_NEAR(r[3][2], 0.0, 1e-6);
}

TEST(light_rotation_straight_up_or_down_picks_another_up_vector) {
    for (const float y : {1.0f, -1.0f}) {
        const glm::mat4 r = lightRotation(glm::vec3(0.0f, y, 0.0f));
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) CHECK(std::isfinite(r[c][row]));
        const glm::vec4 forward = r * glm::vec4(0.0f, -y, 0.0f, 0.0f);
        CHECK_NEAR(forward.z, -1.0, 1e-5);
    }
}
