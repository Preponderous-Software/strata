// The four primitives as a few flat faces each.
#include <algorithm>
#include <cassert>
#include <cmath>

#include "render/simple/core.hpp"

namespace strata::render::simple {
namespace {

constexpr float kPi = 3.14159265f;

}  // namespace

void Core::buildMeshes() {
    // Rings of `sectors` points, top ring first; neighbouring rings are joined
    // by quads and the first and last may be closed with a cap.
    struct Ring {
        float radius, y, cap;
    };
    auto build = [](Mesh& mesh, const Ring* rings, int ringCount, int sectors, bool caps) {
        for (int r = 0; r < ringCount; ++r) {
            for (int j = 0; j < sectors; ++j) {
                const float phi = 2.0f * kPi * static_cast<float>(j) / static_cast<float>(sectors);
                mesh.vertices.push_back({rings[r].radius * std::cos(phi), rings[r].y, rings[r].radius * std::sin(phi),
                                         rings[r].cap});
            }
        }
        auto add = [&mesh](MeshFace face) {
            // The unit shape's outward normal, from the face's centre.
            glm::vec3 sum(0.0f), area(0.0f);
            for (int i = 0; i < face.count; ++i) {
                const MeshVertex& a = mesh.vertices[face.index[i]];
                const MeshVertex& b = mesh.vertices[face.index[(i + 1) % face.count]];
                const glm::vec3 pa(a.x, a.y + a.cap, a.z), pb(b.x, b.y + b.cap, b.z);
                area += glm::cross(pa, pb);
                sum += pa;
            }
            if (glm::dot(area, area) < 1e-12f) return;
            face.normal = glm::normalize(area);
            mesh.faces.push_back(face);
        };
        for (int r = 0; r + 1 < ringCount; ++r) {
            for (int j = 0; j < sectors; ++j) {
                const int next = (j + 1) % sectors;
                MeshFace face{};
                face.count = 4;
                face.index[0] = static_cast<uint8_t>(r * sectors + j);
                face.index[1] = static_cast<uint8_t>(r * sectors + next);
                face.index[2] = static_cast<uint8_t>((r + 1) * sectors + next);
                face.index[3] = static_cast<uint8_t>((r + 1) * sectors + j);
                add(face);
            }
        }
        if (caps) {
            MeshFace top{}, bottom{};
            top.count = bottom.count = static_cast<uint8_t>(sectors);
            for (int j = 0; j < sectors; ++j) {
                top.index[j] = static_cast<uint8_t>(sectors - 1 - j);
                bottom.index[j] = static_cast<uint8_t>((ringCount - 1) * sectors + j);
            }
            add(top);
            add(bottom);
        }
        assert(mesh.vertices.size() <= static_cast<size_t>(kMaxMeshVertices));
        mesh.light.resize(mesh.faces.size());
    };

    // A hexagon a little wider than the circle, to cover about the same area.
    const Ring wall[2] = {{0.53f, 1.0f, 0.0f}, {0.53f, -1.0f, 0.0f}};
    build(cylinder_, wall, 2, 6, true);

    const int stacks[3] = {3, 4, 6};
    const int sectors[3] = {6, 8, 10};
    for (int lod = 0; lod < 3; ++lod) {
        Ring rings[8];
        const int n = stacks[lod];
        for (int i = 0; i <= n; ++i) {
            const float theta = kPi * static_cast<float>(i) / static_cast<float>(n);
            rings[i] = {0.52f * std::sin(theta), 0.5f * std::cos(theta), 0.0f};
        }
        build(sphere_[lod], rings, n + 1, sectors[lod], false);
        // The capsule: the same sphere cut at its equator, the halves half the
        // item's height above and below the centre.
        const int half = lod == 2 ? 3 : 2;
        int count = 0;
        for (int end = 0; end < 2; ++end) {
            for (int i = 0; i <= half; ++i) {
                const float theta = 0.5f * kPi * (static_cast<float>(i) / static_cast<float>(half) +
                                                  static_cast<float>(end));
                rings[count++] = {0.52f * std::sin(theta), 0.5f * std::cos(theta), end == 0 ? 0.5f : -0.5f};
            }
        }
        build(capsule_[lod], rings, count, sectors[lod], false);
    }
    const Mesh* all[7] = {&cylinder_, &capsule_[0], &capsule_[1], &capsule_[2], &sphere_[0], &sphere_[1], &sphere_[2]};
    meshLights_[0] = 6;  // after the box's
    for (int m = 0; m < 7; ++m) meshLights_[m + 1] = meshLights_[m] + static_cast<uint32_t>(all[m]->faces.size());
}

void Core::drawCube(const StrataRenderItem& item, const Box& box, bool ground) {
    const glm::vec3 centre = (box.min + box.max) * 0.5f, half = box.max - centre;
    const glm::vec3 c = clip(centre);
    const glm::vec3 ax = glm::vec3(viewProj_[0][0], viewProj_[0][1], viewProj_[0][3]) * half.x;
    const glm::vec3 ay = glm::vec3(viewProj_[1][0], viewProj_[1][1], viewProj_[1][3]) * half.y;
    const glm::vec3 az = glm::vec3(viewProj_[2][0], viewProj_[2][1], viewProj_[2][3]) * half.z;
    glm::vec3 corner[8];
    for (int k = 0; k < 8; ++k) corner[k] = c + (k & 1 ? ax : -ax) + (k & 2 ? ay : -ay) + (k & 4 ? az : -az);

    const glm::vec3 color(item.color[0], item.color[1], item.color[2]);
    const float fog = fogAmount(ground ? centre + glm::vec3(0.0f, half.y, 0.0f) : centre);
    const bool perspective = camera_.projection[11] != 0.0f;
    float xs[8], ys[8];
    const bool front = project(corner, 8, xs, ys);
    const bool lamps = !ground && nearLamp(box);
    for (int f = 0; f < 6; ++f) {
        const int axis = f >> 1;
        const float side = (f & 1) != 0 ? 1.0f : -1.0f;
        // Seen from outside: the eye is beyond the face's plane.
        const bool seen = perspective ? (eye_[axis] - centre[axis]) * side > half[axis] : view_[axis][2] * side > 0.0f;
        if (!seen) continue;
        if (ground && tiled_ && axis != 1 && box.max.y <= groundY_ &&
            (side > 0.0f ? box.max[axis] < tiles_.max[axis] - 0.01f : box.min[axis] > tiles_.min[axis] + 0.01f)) {
            continue;  // against another tile
        }
        glm::vec3 light = axisLight_[f];
        if (lamps) {
            glm::vec3 middle = centre, normal(0.0f);
            middle[axis] += side * half[axis];
            normal[axis] = side;
            light += lampsOn(box, middle, normal);
        }
        const Pattern pattern = shade(color, light, fog);
        const uint8_t* at = kCubeFaces[f];
        if (front) {
            const float fx[4] = {xs[at[0]], xs[at[1]], xs[at[2]], xs[at[3]]};
            const float fy[4] = {ys[at[0]], ys[at[1]], ys[at[2]], ys[at[3]]};
            canvas_.fillConvex(fx, fy, 4, pattern);
        } else {
            const glm::vec3 face[4] = {corner[at[0]], corner[at[1]], corner[at[2]], corner[at[3]]};
            polygon(face, 4, pattern, false);
        }
    }
}

glm::vec3 Core::middleOf(const Mesh& mesh, const MeshFace& face, const glm::vec3& centre, const glm::vec3& scale) {
    glm::vec3 sum(0.0f);
    for (int i = 0; i < face.count; ++i) {
        const MeshVertex& v = mesh.vertices[face.index[i]];
        sum += glm::vec3(v.x, v.y + v.cap, v.z);
    }
    return centre + sum * scale / static_cast<float>(face.count);
}

void Core::drawMesh(const StrataRenderItem& item, Mesh& mesh) {
    // The light on each face depends only on its normal: work it out once a frame.
    if (mesh.lightFrame != frameNumber_) {
        mesh.lightFrame = frameNumber_;
        for (size_t i = 0; i < mesh.faces.size(); ++i) mesh.light[i] = lightOn(mesh.faces[i].normal, 1.0f);
    }
    const glm::vec3 centre(item.position[0], item.position[1], item.position[2]);
    const glm::vec3 scale(std::fabs(item.scale[0]), std::fabs(item.scale[1]), std::fabs(item.scale[2]));
    glm::vec3 clips[kMaxMeshVertices];
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        const MeshVertex& v = mesh.vertices[i];
        glm::vec3 world = centre + glm::vec3(v.x, v.y + v.cap, v.z) * scale;
        world.y = std::max(world.y, floor_);
        clips[i] = clip(world);
    }
    const glm::vec3 color(item.color[0], item.color[1], item.color[2]);
    const float fog = fogAmount(centre);
    float xs[kMaxMeshVertices], ys[kMaxMeshVertices];
    const bool front = project(clips, static_cast<int>(mesh.vertices.size()), xs, ys);
    const Box box = boxOf(item);
    const bool lamps = nearLamp(box);
    auto lightOf = [&](size_t f) {
        if (!lamps) return mesh.light[f];
        const MeshFace& face = mesh.faces[f];
        return mesh.light[f] + lampsOn(box, middleOf(mesh, face, centre, scale), face.normal);
    };
    for (size_t f = 0; f < mesh.faces.size(); ++f) {
        const MeshFace& face = mesh.faces[f];
        if (!front) {
            glm::vec3 corners[8];
            for (int i = 0; i < face.count; ++i) corners[i] = clips[face.index[i]];
            polygon(corners, face.count, shade(color, lightOf(f), fog), true);
            continue;
        }
        float fx[8], fy[8];
        for (int i = 0; i < face.count; ++i) {
            fx[i] = xs[face.index[i]];
            fy[i] = ys[face.index[i]];
        }
        // Counter-clockwise from outside is clockwise in top-down dots. Faces
        // turned away are dropped before any colour is worked out.
        const float area = face.count == 4
                               ? (fx[2] - fx[0]) * (fy[3] - fy[1]) - (fx[3] - fx[1]) * (fy[2] - fy[0])
                               : (fx[2] - fx[0]) * (fy[4] - fy[0]) - (fx[4] - fx[0]) * (fy[2] - fy[0]);
        if (area >= 0.0f) continue;
        canvas_.fillConvex(fx, fy, face.count, shade(color, lightOf(f), fog));
    }
}

void Core::drawItem(const StrataRenderItem& item, const Object& object) {
    if (made(item)) {
        drawPart(item);
        return;
    }
    // Fewer faces for what is small on screen.
    const float size = std::max(object.x1 - object.x0, object.y1 - object.y0);
    const int lod = size < 14.0f ? 0 : size < 60.0f ? 1 : 2;
    // A round shape a few dots across looks the same as its box.
    if (size < 6.0f && item.kind != STRATA_PRIMITIVE_CUBE) {
        drawCube(item, object.box, false);
        return;
    }
    switch (item.kind) {
        case STRATA_PRIMITIVE_CUBE: drawCube(item, object.box, false); break;
        case STRATA_PRIMITIVE_CYLINDER: drawMesh(item, cylinder_); break;
        case STRATA_PRIMITIVE_SPHERE: drawMesh(item, sphere_[lod]); break;
        case STRATA_PRIMITIVE_CAPSULE: drawMesh(item, capsule_[lod]); break;
        default: break;
    }
}

}  // namespace strata::render::simple
