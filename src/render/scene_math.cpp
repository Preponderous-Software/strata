// The lighting defaults and camera builders of strata.hpp: plain arithmetic,
// shared with the simple-renderer-only build (no exceptions, no GL).
#include <cstring>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cmath>

#include "render/scene_math.hpp"
#include "strata/strata.hpp"

namespace strata::render {

bool projectPoint(const StrataCamera& camera, int width, int height, const float world[3], float outPixels[2],
                  float* outDepth) {
    // Column-major: element (row r, column c) is m[c * 4 + r].
    const float* v = camera.view;
    const float* p = camera.projection;
    float view[4];
    for (int r = 0; r < 4; ++r) view[r] = v[r] * world[0] + v[4 + r] * world[1] + v[8 + r] * world[2] + v[12 + r];
    float clip[4];
    for (int r = 0; r < 4; ++r) {
        clip[r] = p[r] * view[0] + p[4 + r] * view[1] + p[8 + r] * view[2] + p[12 + r] * view[3];
    }
    const float depth = -view[2];  // the camera looks down -Z in view space
    if (outDepth) *outDepth = depth;
    const bool inFront = depth > 0.0f && clip[3] > 0.0f && std::isfinite(clip[0] / clip[3]) &&
                         std::isfinite(clip[1] / clip[3]);
    if (outPixels) {
        outPixels[0] = 0.0f;
        outPixels[1] = 0.0f;
        if (inFront) {
            outPixels[0] = (clip[0] / clip[3] * 0.5f + 0.5f) * static_cast<float>(width);
            outPixels[1] = (0.5f - clip[1] / clip[3] * 0.5f) * static_cast<float>(height);
        }
    }
    return inFront;
}

}  // namespace strata::render

namespace strata {

StrataLighting lightingDefaults(int32_t mode) {
    StrataLighting l{};
    l.mode = mode;
    // BN's PrimitiveRenderer: LightDirection = normalize(-0.35, -0.85, -0.4), Ambient = 0.35.
    const glm::vec3 d = glm::normalize(glm::vec3(-0.35f, -0.85f, -0.4f));
    l.legacy_direction[0] = d.x;
    l.legacy_direction[1] = d.y;
    l.legacy_direction[2] = d.z;
    l.legacy_ambient = 0.35f;
    l.time_of_day = 0.4f;
    l.latitude_degrees = 35.0f;
    l.cascade_count = 4;
    l.shadow_map_size = 2048;
    l.shadow_distance = 150.0f;
    l.split_lambda = 0.6f;
    l.fog = 1;
    if (mode == STRATA_LIGHTING_SPACE) {
        // A faint fill so night sides are not pure black; the fields the
        // mode ignores keep the SUN defaults.
        l.legacy_ambient = 0.03f;
        l.fog = 0;
    }
    return l;
}

StrataCamera cameraLookAt(const float eye[3], const float target[3], const float up[3], float fovYDegrees,
                          float aspect, float nearPlane, float farPlane) {
    StrataCamera c{};
    const glm::vec3 e(eye[0], eye[1], eye[2]);
    const glm::mat4 view = glm::lookAt(e, glm::vec3(target[0], target[1], target[2]), glm::vec3(up[0], up[1], up[2]));
    const glm::mat4 projection = glm::perspective(glm::radians(fovYDegrees), aspect, nearPlane, farPlane);
    std::memcpy(c.view, glm::value_ptr(view), sizeof c.view);
    std::memcpy(c.projection, glm::value_ptr(projection), sizeof c.projection);
    c.eye[0] = e.x;
    c.eye[1] = e.y;
    c.eye[2] = e.z;
    c.near_plane = nearPlane;
    c.far_plane = farPlane;
    return c;
}

StrataCamera cameraOrtho(const float eye[3], const float target[3], const float up[3], float halfHeight,
                         float aspect, float nearPlane, float farPlane) {
    StrataCamera c = cameraLookAt(eye, target, up, 60.0f, 1.0f, nearPlane, farPlane);
    const float halfWidth = halfHeight * aspect;
    const glm::mat4 projection = glm::ortho(-halfWidth, halfWidth, -halfHeight, halfHeight, nearPlane, farPlane);
    std::memcpy(c.projection, glm::value_ptr(projection), sizeof c.projection);
    return c;
}

}  // namespace strata
