// The retained scene: the simple renderer's frame for a host whose chip holds
// the scene and turns, lights and culls it itself (retained.hpp). The memory is
// written once for what stays, and each frame only where the eye is, the light,
// the sky, the order to draw in and a few shadows.
//
// The order is worked out again when the eye has moved enough, a piece a frame,
// and shadows follow the sun a few objects a frame, so a frame's picture may
// lag behind the immediate one's a little.
//
// The chip may still be drawing the last frame while this one is made: what
// differs from frame to frame lies twice, and anything written in place waits
// for the host's ready().
#include <algorithm>
#include <cmath>
#include <cstring>

#include "render/simple/core.hpp"

#include "render/simple/parallel.hpp"

namespace strata::render::simple {
namespace {

constexpr uint32_t kBlock = 88, kEntry = 8, kHead = 8, kPoint = 12, kFace = 12, kLight = 12, kSkyStride = 64;
constexpr uint32_t kBothSides = 1;
// Placed objects: an odd entry, a placement's bytes and flags, a set of lamps.
constexpr uint32_t kPlaced = 1, kPlacement = 68, kFloored = 2, kSet = 64 + 8 * 32;
constexpr uint8_t kNoCorner = 255;
constexpr int kSkyBand = 8;
// A level of detail's box instead.
constexpr int kBoxShape = 3;
// Screen dots: how far outside the picture an object is still listed, as a
// part of the width, and how close two must come to be ordered.
constexpr float kMargin = 0.35f;
constexpr float kPad = 8.0f;
// The eye has moved: work the order out again, a piece a frame; or so far
// that it has to be done at once.
constexpr float kMoved = 0.1f, kJumped = 0.6f;
// Frames the order may be behind what moves every frame, and how recently an
// item must have changed to count as one that does.
constexpr uint32_t kStale = 8, kMoving = 4;
// About the cycles of ordering work a frame.
constexpr int kBudget = 16000;
// A sun angle, as a chord: shadows this far behind cannot wait.
constexpr float kShadowLate = 0.2f;
constexpr int kShadowPoints = 120;
// The most objects the pool of one lamp is made of.
constexpr uint32_t kMostPools = 12;

// An object as the chip reads it.
struct ObjectWriter {
    static constexpr int kMostPoints = 128, kMostFaces = 80;
    float points[kMostPoints][3];
    uint32_t faces[kMostFaces][3];
    int pointCount = 0, faceCount = 0;

    // The number of the point, shared with one at the same place.
    int point(const glm::vec3& p) {
        for (int i = pointCount - 1; i >= 0; --i) {
            if (points[i][0] == p.x && points[i][1] == p.y && points[i][2] == p.z) return i;
        }
        points[pointCount][0] = p.x;
        points[pointCount][1] = p.y;
        points[pointCount][2] = p.z;
        return pointCount++;
    }

    // A face of three or four corners; corners that fall together are dropped.
    void face(const int* corner, int n, uint32_t color, uint32_t light) {
        uint8_t kept[4];
        int count = 0;
        for (int i = 0; i < n; ++i) {
            const auto c = static_cast<uint8_t>(corner[i]);
            if (count > 0 && (kept[count - 1] == c || (i == n - 1 && kept[0] == c))) continue;
            kept[count++] = c;
        }
        if (count < 3) return;
        if (count == 3) kept[3] = kNoCorner;
        std::memcpy(&faces[faceCount][0], kept, 4);
        faces[faceCount][1] = color;
        faces[faceCount][2] = light;
        ++faceCount;
    }

    uint32_t size() const {
        return kHead + static_cast<uint32_t>(pointCount) * kPoint + static_cast<uint32_t>(faceCount) * kFace;
    }

    void write(uint8_t* to, uint32_t flags) const {
        const uint32_t head[2] = {static_cast<uint32_t>(pointCount) | static_cast<uint32_t>(faceCount) << 16, flags};
        std::memcpy(to, head, kHead);
        std::memcpy(to + kHead, points, static_cast<size_t>(pointCount) * kPoint);
        std::memcpy(to + kHead + static_cast<size_t>(pointCount) * kPoint, faces,
                    static_cast<size_t>(faceCount) * kFace);
    }
};

uint32_t rgb(const float* c) {
    auto byte = [](float v) {
        return v >= 1.0f ? 255u : v > 0.0f ? static_cast<uint32_t>(v * 255.0f + 0.5f) : 0u;
    };
    return byte(c[0]) << 16 | byte(c[1]) << 8 | byte(c[2]);
}

void put(uint8_t* to, const glm::vec3& v) { std::memcpy(to, &v.x, 12); }

}  // namespace

StrataStatus Core::setSceneOutput(const StrataSceneOutput* output) {
    if (output == nullptr) {
        scene_.on = false;
        return STRATA_OK;
    }
    if (output->struct_size != sizeof *output || output->memory == nullptr || output->draw == nullptr ||
        reinterpret_cast<uintptr_t>(output->memory) % 4 != 0) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT,
                      "a scene output needs its struct_size, 4-byte aligned memory and a draw function");
    }
    if (output->memory != scene_.host.memory || output->capacity != scene_.host.capacity) {
        scene_.built.clear();  // nothing of it is in this memory
        scene_.width = 0;
        scene_.valid = false;
        scene_.step = RetainedScene::Step::none;
    }
    scene_.host = *output;
    scene_.on = true;
    return STRATA_OK;
}

void Core::setScenePlacement(bool enabled) {
    if (enabled != scene_.places) scene_.built.clear();  // laid out another way
    scene_.places = enabled;
}

uint32_t Core::sceneAlloc(uint32_t bytes) {
    if (scene_.used + bytes > scene_.host.capacity) {
        scene_.failed = true;
        return 0;
    }
    const uint32_t at = scene_.used;
    scene_.used += bytes;
    return at;
}

// Where the slots lie, for this many items and this high a picture.
bool Core::sceneLayout() {
    RetainedScene& s = scene_;
    const uint32_t items = static_cast<uint32_t>(items_.size());
    // ground or object, and a shadow, and the pools
    s.listRoom = items * 2 + static_cast<uint32_t>(lamps_.size()) * kMostPools + kOverlayObjects +
                 (night_ ? static_cast<uint32_t>(kMostDiscs) : 0u);
    s.skyRoom = 2u * static_cast<uint32_t>((height_ + kSkyBand - 1) / kSkyBand);
    s.lightsAt = kBlock;
    s.listAt = s.lightsAt + s.lights * kLight;
    s.skyAt = s.listAt + s.listRoom * kEntry;
    const uint32_t slot = s.skyAt + s.skyRoom * kSkyStride;
    s.used = 0;
    s.failed = false;
    s.slot[0] = sceneAlloc(slot);
    s.slot[1] = sceneAlloc(slot);
    s.nothing = sceneAlloc(kHead);
    if (!s.failed) std::memset(static_cast<uint8_t*>(s.host.memory) + s.nothing, 0, kHead);
    std::fill(std::begin(s.meshObject), std::end(s.meshObject), 0u);
    s.boxObject = 0;
    discHeld_[0].clear();
    discHeld_[1].clear();
    s.sets[0] = s.sets[1] = 0;
    if (s.places) {
        s.sets[0] = sceneAlloc(kSet);
        s.sets[1] = sceneAlloc(kSet);
    }
    s.overlayAt[0] = s.overlayAt[1] = 0;
    s.discAt[0] = s.discAt[1] = 0;
    s.width = width_;
    s.height = height_;
    return !s.failed;
}

// Everything that stays, from the items as they are now. Objects are built when
// they are first listed.
bool Core::sceneRebuild() {
    RetainedScene& s = scene_;
    for (Mesh* mesh : {&cylinder_, &capsule_[0], &capsule_[1], &capsule_[2], &sphere_[0], &sphere_[1], &sphere_[2]}) {
        if (mesh->number.size() == mesh->vertices.size()) continue;
        mesh->number.resize(mesh->vertices.size());
        mesh->numbered.clear();
        for (size_t i = 0; i < mesh->vertices.size(); ++i) {
            const MeshVertex& v = mesh->vertices[i];
            size_t k = 0;
            for (; k < mesh->numbered.size(); ++k) {
                const MeshVertex& w = mesh->vertices[mesh->numbered[k]];
                if (v.x == w.x && v.y + v.cap == w.y + w.cap && v.z == w.z) break;
            }
            if (k == mesh->numbered.size()) mesh->numbered.push_back(static_cast<uint8_t>(i));
            mesh->number[i] = static_cast<uint8_t>(k);
        }
    }
    floor_ = hasGround_ && eye_.y > groundY_ ? groundY_ : -1e30f;
    s.items.assign(items_.size(), SceneItem{});
    sceneLampRoom();
    if (!sceneLayout()) return false;
    s.built = items_;
    s.ground.clear();
    s.casters.clear();
    s.shadowWords.clear();
    for (size_t i = 0; i < items_.size(); ++i) {
        const Box box = boxOf(items_[i]);
        if (!made(items_[i]) && isGround(items_[i], box) && box.max.y >= groundY_ - 0.01f) {
            s.ground.push_back({box.min, box.max, tone(rgb(items_[i].color))});
        }
        SceneItem& item = s.items[i];
        item.casts = hasGround_ && !made(items_[i]) && casts(items_[i]);
        if (item.casts) {
            item.caster = static_cast<uint32_t>(s.casters.size());
            s.casters.push_back(static_cast<uint32_t>(i));
            s.shadowWords.push_back(s.nothing);
            s.shadowWords.push_back(0);
        }
    }
    std::sort(s.ground.begin(), s.ground.end(), [](const SceneGround& a, const SceneGround& b) {
        return a.max.y < b.max.y || (!(b.max.y < a.max.y) && a.min.x < b.min.x);
    });
    s.levels.clear();
    s.widest = 0.0f;
    for (size_t i = 0; i < s.ground.size(); ++i) {
        if (i == 0 || s.ground[i - 1].max.y < s.ground[i].max.y) s.levels.push_back(static_cast<uint32_t>(i));
        s.widest = std::max(s.widest, s.ground[i].max.x - s.ground[i].min.x);
    }
    s.levels.push_back(static_cast<uint32_t>(s.ground.size()));
    if (!scenePools()) return false;
    s.valid = false;
    s.step = RetainedScene::Step::none;
    s.cursor = 0;
    s.shadowsAll = true;
    s.meshes = 0;
    s.lit[0] = s.lit[1] = 0;
    s.relight[0].clear();
    s.relight[1].clear();
    for (std::vector<uint32_t>& seen : slotStamp_) seen.assign(parts_.size(), 0);
    s.skyOf[0].rows = s.skyOf[1].rows = -1;
    return true;
}

// Items that changed since the last frame are built again, where they are. One
// that changes frame after frame does not have the order or all the shadows
// worked out again each time.
bool Core::sceneChanges() {
    RetainedScene& s = scene_;
    bool whole = s.built.size() != items_.size() || s.width != width_ || s.height != height_;
    if (!whole && s.known && !itemsChanged_) return true;
    s.known = true;
    itemsChanged_ = false;
    std::vector<uint32_t> changed;
    s.changedAt.resize(items_.size(), 0);
    if (!whole) {
        for (size_t i = 0; i < items_.size(); ++i) {
            if (sceneSame(s.built[i], items_[i])) continue;
            changed.push_back(static_cast<uint32_t>(i));
            const bool user = !made(items_[i]);
            // The ground decides what the others are.
            whole = whole || flat(s.built[i], boxOf(s.built[i])) || flat(items_[i], boxOf(items_[i])) ||
                    s.built[i].kind != items_[i].kind ||
                    s.items[i].casts != (hasGround_ && user && casts(items_[i])) ||
                    (user && !lampsMove_ && s.items[i].lamp[kBoxShape] == 0 && nearLamp(boxOf(items_[i])));
        }
    }
    if (!whole && changed.empty()) return true;
    if (s.host.ready != nullptr) s.host.ready(s.host.user);
    bool allMoving = true;
    for (const uint32_t i : changed) {
        allMoving = allMoving && s.changedAt[i] != 0 && frameNumber_ - s.changedAt[i] <= kMoving;
        s.changedAt[i] = frameNumber_;
        // what is hidden or shown again has to leave or join the order now
        if (!whole && made(items_[i]) && std::fabs(items_[i].color[2] - s.built[i].color[2]) > 0.0f) allMoving = false;
    }
    if (whole) {
        findGround();
        return sceneRebuild();
    }
    glm::vec3 circle[8];
    shadowCircle(circle);
    laneList_.clear();
    for (const uint32_t i : changed) {
        s.built[i] = items_[i];
        SceneItem& item = s.items[i];
        item.shadowBuilt = false;
        for (int shape = 0; shape <= kBoxShape; ++shape) {
            const uint32_t at = shape == kBoxShape ? item.box : item.mesh[shape];
            if (at == 0) continue;
            // One that has its place and shares nothing is left for the lanes.
            int which = 0;
            const bool alone = made(items_[i]) ? shape == kBoxShape
                                              : item.lamp[shape] == 0 &&
                                                    (!s.places || (at & kPlaced) != 0) &&
                                                    (shape == kBoxShape ||
                                                    (sceneMesh(items_[i], shape, which) != nullptr &&
                                                     (s.meshes & 1u << which) != 0));
            if (alone) {
                laneList_.push_back(i << 2 | static_cast<uint32_t>(shape));
            } else if (!sceneShape(i, shape)) {
                return false;
            }
        }
        if (item.casts && shadowsNow() && !sceneShadow(i, circle)) return false;
    }
    inLanes([this](int lane) {
        for (size_t k = static_cast<size_t>(lane); k < laneList_.size(); k += kLanes) {
            sceneShape(laneList_[k] >> 2, static_cast<int>(laneList_[k] & 3u));
        }
    });
    if (allMoving) {
        ++s.stale;  // the order catches up a piece a frame
    } else {
        s.valid = false;
    }
    return true;
}

// The object of one item: a level of detail of its mesh, or its box.
bool Core::sceneShape(uint32_t index, int shape) {
    if (made(items_[index])) return shape != kBoxShape || sceneShapePart(index);
    const StrataRenderItem& item = items_[index];
    SceneItem& kept = scene_.items[index];
    Box box = boxOf(item);
    const bool ground = isGround(item, box);
    if (scene_.places && !ground && index < scene_.changedAt.size() && scene_.changedAt[index] != 0) {
        return scenePlace(index, shape);
    }
    if (!ground) box.min.y = std::max(box.min.y, floor_);
    const uint32_t color = tone(rgb(item.color));
    ObjectWriter object;
    uint32_t room = 0;
    if (shape == kBoxShape) {
        for (int k = 0; k < 8; ++k) {
            object.points[k][0] = k & 1 ? box.max.x : box.min.x;
            object.points[k][1] = k & 2 ? box.max.y : box.min.y;
            object.points[k][2] = k & 4 ? box.max.z : box.min.z;
        }
        object.pointCount = 8;
        for (int f = 0; f < 6; ++f) {
            const int axis = f >> 1;
            const float side = (f & 1) != 0 ? 1.0f : -1.0f;
            if (ground && tiled_ && axis != 1 && box.max.y <= groundY_ &&
                (side > 0.0f ? box.max[axis] < tiles_.max[axis] - 0.01f : box.min[axis] > tiles_.min[axis] + 0.01f)) {
                continue;  // against another tile
            }
            const int at[4] = {kCubeFaces[f][0], kCubeFaces[f][1], kCubeFaces[f][2], kCubeFaces[f][3]};
            object.face(at, 4, color, kept.lamp[shape] + static_cast<uint32_t>(f));
        }
        room = kHead + 8 * kPoint + 6 * kFace;
    } else {
        int which = 0;
        const Mesh& mesh = *sceneMesh(item, shape, which);
        if ((scene_.meshes & 1u << which) == 0) {
            scene_.meshes |= 1u << which;
            scene_.lit[0] = scene_.lit[1] = 0;
        }
        const uint32_t light = kept.lamp[shape] != 0 ? kept.lamp[shape] : meshLights_[which];
        const glm::vec3 centre(item.position[0], item.position[1], item.position[2]);
        const glm::vec3 scale(std::fabs(item.scale[0]), std::fabs(item.scale[1]), std::fabs(item.scale[2]));
        int number[kMaxMeshVertices];
        auto place = [&](const MeshVertex& v) {
            glm::vec3 world = centre + glm::vec3(v.x, v.y + v.cap, v.z) * scale;
            world.y = std::max(world.y, floor_);
            return world;
        };
        // Above the floor and with a size each way, which vertices fall
        // together is the mesh's alone, and is known.
        if (box.min.y > floor_ && std::min(scale.x, std::min(scale.y, scale.z)) > 1e-3f) {
            for (size_t i = 0; i < mesh.vertices.size(); ++i) number[i] = mesh.number[i];
            for (const uint8_t i : mesh.numbered) {
                const glm::vec3 world = place(mesh.vertices[i]);
                std::memcpy(object.points[object.pointCount++], &world.x, 12);
            }
        } else {
            for (size_t i = 0; i < mesh.vertices.size(); ++i) number[i] = object.point(place(mesh.vertices[i]));
        }
        uint32_t faces = 0;
        for (size_t f = 0; f < mesh.faces.size(); ++f) {
            const MeshFace& face = mesh.faces[f];
            // A fan from the first corner, two triangles at a time.
            for (int i = 1; i + 1 < face.count; i += 2) {
                int corner[4] = {number[face.index[0]], number[face.index[i]], number[face.index[i + 1]], 0};
                const bool four = i + 2 < face.count;
                if (four) corner[3] = number[face.index[i + 2]];
                object.face(corner, four ? 4 : 3, color, light + static_cast<uint32_t>(f));
                ++faces;
            }
        }
        room = kHead + static_cast<uint32_t>(mesh.vertices.size()) * kPoint + faces * kFace;
    }
    uint32_t& at = shape == kBoxShape ? kept.box : kept.mesh[shape];
    if (at == 0) at = sceneAlloc(room);
    if (at == 0) return false;
    object.write(static_cast<uint8_t*>(scene_.host.memory) + at, 0);
    sceneShapeLamps(index, shape);
    return true;
}

void Core::scenePlacement(uint32_t at, uint32_t object, uint32_t flags, uint32_t tint, uint32_t light,
                          const float* matrix) {
    uint8_t* to = static_cast<uint8_t*>(scene_.host.memory) + at;
    const uint32_t words[4] = {object, flags, tint, light};
    std::memcpy(to, words, 16);
    std::memcpy(to + 16, matrix, 48);
    std::memcpy(to + 64, &floor_, 4);
}

// The same item as a placement: the shape lies once, in its own space, and
// only where it is, its colour and its lights are written.
bool Core::scenePlace(uint32_t index, int shape) {
    const StrataRenderItem& item = items_[index];
    SceneItem& kept = scene_.items[index];
    int which = 0;
    const Mesh* mesh = sceneMesh(item, shape, which);
    uint32_t& shared = mesh == nullptr ? scene_.boxObject : scene_.meshObject[which];
    if (shared == 0) {
        ObjectWriter object;
        if (mesh == nullptr) {
            for (int k = 0; k < 8; ++k) {
                for (int axis = 0; axis < 3; ++axis) object.points[k][axis] = (k >> axis & 1) != 0 ? 0.5f : -0.5f;
            }
            object.pointCount = 8;
            for (int f = 0; f < 6; ++f) {
                const int at[4] = {kCubeFaces[f][0], kCubeFaces[f][1], kCubeFaces[f][2], kCubeFaces[f][3]};
                object.face(at, 4, 0xFFFFFFu, static_cast<uint32_t>(f));
            }
        } else {
            for (const uint8_t i : mesh->numbered) {
                const MeshVertex& v = mesh->vertices[i];
                put(reinterpret_cast<uint8_t*>(object.points[object.pointCount++]), glm::vec3(v.x, v.y + v.cap, v.z));
            }
            for (size_t f = 0; f < mesh->faces.size(); ++f) {
                const MeshFace& face = mesh->faces[f];
                for (int i = 1; i + 1 < face.count; i += 2) {
                    int corner[4] = {mesh->number[face.index[0]], mesh->number[face.index[i]],
                                     mesh->number[face.index[i + 1]], 0};
                    const bool four = i + 2 < face.count;
                    if (four) corner[3] = mesh->number[face.index[i + 2]];
                    object.face(corner, four ? 4 : 3, 0xFFFFFFu, static_cast<uint32_t>(f));
                }
            }
        }
        shared = sceneAlloc(object.size());
        if (shared == 0) return false;
        object.write(static_cast<uint8_t*>(scene_.host.memory) + shared, 0);
    }
    if (mesh != nullptr && (scene_.meshes & 1u << which) == 0) {
        scene_.meshes |= 1u << which;
        scene_.lit[0] = scene_.lit[1] = 0;
    }
    uint32_t& at = shape == kBoxShape ? kept.box : kept.mesh[shape];
    if ((at & kPlaced) == 0) {
        const uint32_t record = sceneAlloc(kPlacement);
        if (record == 0) return false;
        at = record | kPlaced;
    }
    float matrix[12] = {};
    if (mesh == nullptr) {
        const Box box = boxOf(item);
        for (int axis = 0; axis < 3; ++axis) {
            matrix[5 * axis] = box.max[axis] - box.min[axis];
            matrix[4 * axis + 3] = box.min[axis] + 0.5f * matrix[5 * axis];
        }
    } else {
        for (int axis = 0; axis < 3; ++axis) {
            matrix[5 * axis] = std::fabs(item.scale[axis]);
            matrix[4 * axis + 3] = item.position[axis];
        }
    }
    const uint32_t light = kept.lamp[shape] != 0 || mesh == nullptr ? kept.lamp[shape] : meshLights_[which];
    scenePlacement(at & ~kPlaced, shared, kFloored, tone(rgb(item.color)), light, matrix);
    sceneShapeLamps(index, shape);
    return true;
}

// What a lamp gives something that stands near one, after it was built again.
void Core::sceneShapeLamps(uint32_t index, int shape) {
    SceneItem& kept = scene_.items[index];
    if (kept.lamp[shape] != 0) {
        // Out of every lamp's reach now as before, its lights stay as they are.
        const size_t faces = shape == kBoxShape ? 6u : 0u;
        const float* share = scene_.share.data() + (kept.lamp[shape] - meshLights_[7]) * lamps_.size();
        bool near = faces == 0;
        for (size_t i = 0; i < faces * lamps_.size(); ++i) near = near || share[i] > 0.0f;
        sceneLampShare(index, shape);
        for (size_t i = 0; i < faces * lamps_.size(); ++i) near = near || share[i] > 0.0f;
        if (scene_.changedAt.size() <= index || scene_.changedAt[index] == 0) {
            scene_.lit[0] = scene_.lit[1] = 0;
        } else if (near) {
            for (std::vector<uint32_t>& list : scene_.relight) {
                if (list.empty() || list.back() != index) list.push_back(index);
            }
        }
    }
}

// What a face of each direction is lit with, for the meshes in use.
void Core::sceneLights() {
    RetainedScene& s = scene_;
    if (s.lit[s.now] == s.light) {
        if (!s.relight[s.now].empty()) {
            s.only = &s.relight[s.now];
            sceneLampLights();
            s.only = nullptr;
            s.relight[s.now].clear();
        }
        return;
    }
    s.lit[s.now] = s.light;
    s.relight[s.now].clear();
    uint8_t* to = static_cast<uint8_t*>(s.host.memory) + s.slot[s.now] + s.lightsAt;
    // With lamps that move, primitives have none of them: a lamp that reaches
    // over everything is then taken as one more light from its direction.
    const glm::vec3 ahead(-view_[0][2], -view_[1][2], -view_[2][2]);
    const glm::vec3 seen = eye_ + ahead * (std::fabs(eye_.y) / std::max(-ahead.y, 0.2f));
    auto farOn = [&](const glm::vec3& n) {
        glm::vec3 sum(0.0f);
        for (size_t l = 0; l < lamps_.size() && lampsMove_ && sun_; ++l) {
            if (lamps_[l].range < kFarLamp) continue;
            const float share = lampOn(lamps_[l], Box{seen, seen}, seen, n);
            const float* c = lamps_[l].color;
            sum += glm::vec3(c[0], c[1], c[2]) * (lamps_[l].intensity * share);
        }
        return sum;
    };
    for (int f = 0; f < 6; ++f) {
        glm::vec3 n(0.0f);
        n[f / 2] = (f & 1) != 0 ? 1.0f : -1.0f;
        putLight(to + f * kLight, axisLight_[f] + farOn(n));
    }
    to += 6 * kLight;
    const Mesh* meshes[7] = {&cylinder_, &capsule_[0], &capsule_[1], &capsule_[2],
                             &sphere_[0], &sphere_[1], &sphere_[2]};
    // lightOn with no shadow on it, its parts worked out once
    const glm::vec3 base = sky_.groundAmbient + (sky_.skyAmbient - sky_.groundAmbient) * 0.5f;
    const glm::vec3 rise = (sky_.skyAmbient - sky_.groundAmbient) * 0.5f, sun = sky_.lightColor, at = toLight_;
    for (int m = 0; m < 7; ++m) {
        const Mesh& mesh = *meshes[m];
        if ((s.meshes & 1u << m) == 0) {
            to += mesh.faces.size() * kLight;
            continue;
        }
        for (const MeshFace& face : mesh.faces) {
            const glm::vec3& n = face.normal;
            glm::vec3 light;
            if (!sun_) {
                light = lightOn(n, 1.0f);
            } else {
                float ndl = n.x * at.x + n.y * at.y + n.z * at.z;
                if (ndl < 0.0f) ndl = 0.0f;
                light.x = base.x + rise.x * n.y + sun.x * ndl;
                light.y = base.y + rise.y * n.y + sun.y * ndl;
                light.z = base.z + rise.z * n.y + sun.z * ndl;
            }
            if (lampsMove_) light += farOn(n);
            putLight(to, light);
            to += kLight;
        }
    }
    // the ground in shadow
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    putLight(to, lightOn(up, sun_ ? 1.0f - sky_.shadowStrength : 1.0f));
    sceneLampLights();
}

const Core::Mesh* Core::sceneMesh(const StrataRenderItem& item, int shape, int& which) const {
    const Mesh* meshes[7] = {&cylinder_, &capsule_[0], &capsule_[1], &capsule_[2],
                             &sphere_[0], &sphere_[1], &sphere_[2]};
    if (shape == kBoxShape || item.kind == STRATA_PRIMITIVE_CUBE ||
        (item.kind == STRATA_PRIMITIVE_CYLINDER && shape != 0)) {
        return nullptr;
    }
    which = item.kind == STRATA_PRIMITIVE_CYLINDER ? 0 : (item.kind == STRATA_PRIMITIVE_CAPSULE ? 1 : 4) + shape;
    return meshes[which];
}

// Which items the lamps reach, and a place for the lights of their faces.
void Core::sceneLampRoom() {
    RetainedScene& s = scene_;
    s.poolLights = meshLights_[7] + 1;
    s.lights = s.poolLights + (lampsMove_ ? 0u : static_cast<uint32_t>(lamps_.size()) * kPoolRings);
    s.nearLamps.clear();
    for (size_t i = 0; i < items_.size() && !lamps_.empty() && !lampsMove_; ++i) {
        const Box box = boxOf(items_[i]);
        const bool moving = s.changedAt.size() > i && s.changedAt[i] != 0;
        if (made(items_[i]) || isGround(items_[i], box) || (!moving && !nearLamp(box))) continue;
        s.nearLamps.push_back(static_cast<uint32_t>(i));
        for (int shape = 0; shape <= kBoxShape; ++shape) {
            int which = 0;
            const Mesh* mesh = sceneMesh(items_[i], shape, which);
            if (mesh == nullptr && shape != kBoxShape) continue;
            s.items[i].lamp[shape] = s.lights;
            s.lights += mesh != nullptr ? static_cast<uint32_t>(mesh->faces.size()) : 6u;
        }
    }
    s.share.assign((s.lights - meshLights_[7]) * lamps_.size(), 0.0f);
    s.white = s.lights++;
    s.partBase = s.lights;
    s.lights += static_cast<uint32_t>(partLight_.size());
}

// How much each lamp gives each face of one shape of an item.
void Core::sceneLampShare(uint32_t index, int shape) {
    const StrataRenderItem& item = items_[index];
    const Box box = boxOf(item);
    float* to = scene_.share.data() + (scene_.items[index].lamp[shape] - meshLights_[7]) * lamps_.size();
    auto face = [&](const glm::vec3& middle, const glm::vec3& normal) {
        for (const StrataPointLight& l : lamps_) *to++ = lampOn(l, box, middle, normal);
    };
    int which = 0;
    if (const Mesh* mesh = sceneMesh(item, shape, which)) {
        const glm::vec3 centre(item.position[0], item.position[1], item.position[2]);
        const glm::vec3 scale(std::fabs(item.scale[0]), std::fabs(item.scale[1]), std::fabs(item.scale[2]));
        for (const MeshFace& f : mesh->faces) face(middleOf(*mesh, f, centre, scale), f.normal);
        return;
    }
    for (int f = 0; f < 6; ++f) {
        const int axis = f >> 1;
        const bool high = (f & 1) != 0;
        glm::vec3 middle = (box.min + box.max) * 0.5f, normal(0.0f);
        middle[axis] = high ? box.max[axis] : box.min[axis];
        normal[axis] = high ? 1.0f : -1.0f;
        face(middle, normal);
    }
}

void Core::sceneLampLights() {
    RetainedScene& s = scene_;
    s.shining = false;
    for (const StrataPointLight& lamp : lamps_) s.shining = s.shining || (sun_ && lamp.intensity > 0.0f);
    uint8_t* lights = static_cast<uint8_t*>(s.host.memory) + s.slot[s.now] + s.lightsAt;
    for (size_t i = 0; i < lamps_.size() && s.only == nullptr && !lampsMove_; ++i) {
        for (int ring = 0; ring < kPoolRings; ++ring) {
            putLight(lights + (s.poolLights + i * kPoolRings + static_cast<size_t>(ring)) * kLight,
                poolLight(lamps_[i], ring));
        }
    }
    // The light of its direction, which is in the table already, and the lamps'.
    glm::vec3 shine[STRATA_MAX_POINT_LIGHTS];
    const size_t lamps = lamps_.size();
    for (size_t l = 0; l < lamps; ++l) {
        const float* c = lamps_[l].color;
        shine[l] = glm::vec3(c[0], c[1], c[2]) * lamps_[l].intensity;
    }
    for (const uint32_t i : s.only != nullptr ? *s.only : s.nearLamps) {
        const SceneItem& kept = s.items[i];
        for (int shape = 0; shape <= kBoxShape; ++shape) {
            if ((shape == kBoxShape ? kept.box : kept.mesh[shape]) == 0) continue;
            int which = 0;
            const Mesh* mesh = sceneMesh(items_[i], shape, which);
            const size_t faces = mesh != nullptr ? mesh->faces.size() : 6;
            const uint8_t* from = lights + (mesh != nullptr ? meshLights_[which] : 0) * kLight;
            uint8_t* to = lights + kept.lamp[shape] * kLight;
            if (!s.shining) {
                std::memcpy(to, from, faces * kLight);
                continue;
            }
            const float* share = s.share.data() + (kept.lamp[shape] - meshLights_[7]) * lamps;
            for (size_t f = 0; f < faces; ++f, from += kLight, to += kLight, share += lamps) {
                glm::vec3 light;
                std::memcpy(&light.x, from, kLight);
                if (night_) light *= light;  // as the table holds its square root
                for (size_t l = 0; l < lamps; ++l) {
                    if (share[l] > 0.0f) light += shine[l] * share[l];
                }
                putLight(to, light);
            }
        }
    }
}

// The pools on the ground: they stay where they are, and only their lights
// change. Lower ground first, on each box the widest ring first.
bool Core::scenePools() {
    RetainedScene& s = scene_;
    s.poolWords.clear();
    s.poolLamp.clear();
    for (size_t l = 0; l < lamps_.size() && !lampsMove_; ++l) {
        const StrataPointLight& lamp = lamps_[l];
        if (poolRadius(lamp) <= 0.0f) continue;
        ObjectWriter object;
        uint32_t written = 0;
        auto finish = [&]() {
            if (object.faceCount == 0) return true;
            const uint32_t at = sceneAlloc(object.size());
            if (at == 0) return false;
            object.write(static_cast<uint8_t*>(s.host.memory) + at, kBothSides);
            s.poolWords.push_back(at);
            s.poolWords.push_back(0);
            s.poolLamp.push_back(static_cast<uint32_t>(l));
            object.pointCount = object.faceCount = 0;
            ++written;
            return true;
        };
        for (const SceneGround& g : s.ground) {
            for (int ring = 0; ring < kPoolRings; ++ring) {
                glm::vec2 outline[kPoolSides], piece[kMaxPolygon];
                poolRing(lamp, ring, outline);
                const glm::vec2 lo(outline[6].x, outline[9].y), hi(outline[0].x, outline[3].y);
                const int count = onGround(Box{g.min, g.max}, outline, kPoolSides, lo, hi, piece);
                if (count == 0) continue;
                if (object.pointCount + count > kShadowPoints || object.faceCount + count > ObjectWriter::kMostFaces) {
                    if (!finish()) return false;
                    if (written == kMostPools) break;  // (no scene here comes near)
                }
                const int first = object.pointCount;
                for (int i = 0; i < count; ++i) {
                    float* to = object.points[object.pointCount++];
                    to[0] = piece[i].x;
                    to[1] = g.max.y;
                    to[2] = piece[i].y;
                }
                const uint32_t light = s.poolLights + static_cast<uint32_t>(l) * kPoolRings + static_cast<uint32_t>(ring);
                for (int i = 1; i + 1 < count; i += 2) {
                    const bool four = i + 2 < count;
                    const int corner[4] = {first, first + i, first + i + 1, four ? first + i + 2 : 0};
                    object.face(corner, four ? 4 : 3, g.color, light);
                }
            }
            if (written == kMostPools) break;
        }
        if (written < kMostPools && !finish()) return false;
    }
    return true;
}

// The sky as the two triangles a band that drawSky hands a triangle unit,
// written where the chip reads them.
void Core::sceneSky() {
    const bool sky = sun_ && (frame_.clear_flags & STRATA_CLEAR_SKY) != 0;
    const bool clear = sky || (frame_.clear_flags & STRATA_CLEAR_COLOR) != 0;
    const int rows = clear ? skyRows() : 0;
    // The same as this slot holds already is left there. (The clear colour may
    // change from frame to frame unseen, so only a sky is kept.)
    RetainedScene::Sky& held = scene_.skyOf[scene_.now];
    const float* p = camera_.projection;
    if (sky && held.rows == rows && held.light == scene_.light && std::fabs(held.up - view_[1][1]) < 1e-4f &&
        std::fabs(held.ahead - view_[1][2]) < 1e-4f && std::fabs(held.lens - p[5]) <= 0.0f &&
        std::fabs(held.shift - p[9]) <= 0.0f) {
        scene_.sky = 2u * static_cast<uint32_t>((rows + kSkyBand - 1) / kSkyBand);
        return;
    }
    held = {scene_.light, sky ? rows : -1, view_[1][1], view_[1][2], p[5], p[9]};
    scene_.sky = 0;
    if (!clear) return;
    Word* to = reinterpret_cast<Word*>(static_cast<uint8_t*>(scene_.host.memory) + scene_.slot[scene_.now] +
                                       scene_.skyAt);
    auto colorAt = [&](int y) {
        if (!sky) return tone(packColor(frame_.clear_color[0], frame_.clear_color[1], frame_.clear_color[2]));
        const glm::vec3 c = skyAt(static_cast<float>(y));
        return packColor(c.x, c.y, c.z);  // skyAt has toned it
    };
    const uint32_t right = static_cast<uint32_t>(width_ * 16) & 0xFFFFu;
    uint32_t above = colorAt(0);
    for (int y = 0; y < rows && scene_.sky + 2 <= scene_.skyRoom; y += kSkyBand) {
        const int end = std::min(y + kSkyBand, height_);
        const uint32_t below = sky ? colorAt(end) : above;
        const uint32_t top = static_cast<uint32_t>(y * 16) << 16, bottom = static_cast<uint32_t>(end * 16) << 16;
        const uint32_t corner[6][2] = {{top, above},          {right | top, above}, {bottom, below},
                                       {right | top, above},  {right | bottom, below}, {bottom, below}};
        for (int k = 0; k < 6; ++k) {
            Word* at = to + (k / 3) * (kSkyStride / 4) + (k % 3) * 3;
            at[0] = corner[k][0];
            at[1] = 0;
            at[2] = corner[k][1];
        }
        to += 2 * (kSkyStride / 4);
        scene_.sky += 2;
        above = below;
    }
}

// The ground is drawn over the sky: where its whole rectangle covers the
// picture from side to side, from there down, no sky is needed.
int Core::skyRows() const {
    if (!hasGround_ || !tiled_ || !(eye_.y > groundY_) || camera_.projection[11] >= 0.0f) return height_;
    const glm::vec2 corner[4] = {{tiles_.min.x, tiles_.min.z},
                                 {tiles_.max.x, tiles_.min.z},
                                 {tiles_.max.x, tiles_.max.z},
                                 {tiles_.min.x, tiles_.max.z}};
    // The rectangle in clip space, cut at the near plane: most of it may lie
    // behind the eye.
    glm::vec3 all[4], clips[8];
    for (int i = 0; i < 4; ++i) all[i] = clip(glm::vec3(corner[i].x, groundY_, corner[i].y));
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        const glm::vec3& a = all[i];
        const glm::vec3& b = all[(i + 1) & 3];
        if (a.z >= nearW_) clips[n++] = a;
        if ((a.z >= nearW_) != (b.z >= nearW_)) clips[n++] = a + (b - a) * ((nearW_ - a.z) / (b.z - a.z));
    }
    if (n < 3) return height_;
    float xs[8], ys[8];
    // (not project(): a point cut to the near plane may round to just behind it)
    for (int i = 0; i < n; ++i) {
        const float inverse = 1.0f / clips[i].z;
        xs[i] = halfWidth_ + clips[i].x * inverse * halfWidth_;
        ys[i] = halfHeight_ - clips[i].y * inverse * halfHeight_;
    }
    auto inside = [&](float x, float y) {
        int above = 0, below = 0;
        for (int i = 0; i < n; ++i) {
            const int j = i + 1 == n ? 0 : i + 1;
            const float side = (xs[j] - xs[i]) * (y - ys[i]) - (ys[j] - ys[i]) * (x - xs[i]);
            above += side > 0.0f;
            below += side < 0.0f;
        }
        return above == 0 || below == 0;
    };
    const float w = static_cast<float>(width_), h = static_cast<float>(height_);
    if (!inside(-1.0f, h + 1.0f) || !inside(w + 1.0f, h + 1.0f)) return height_;
    // The rows that are all ground lie together at the bottom: the first band
    // of them by halves.
    int low = 1, high = (height_ + kSkyBand - 1) / kSkyBand;
    while (low < high) {
        const int middle = (low + high) / 2;
        const float at = static_cast<float>(middle * kSkyBand);
        if (inside(-1.0f, at) && inside(w + 1.0f, at)) {
            high = middle;
        } else {
            low = middle + 1;
        }
    }
    return std::min(low * kSkyBand, height_);
}

// Starts the order again, goes on with it, or leaves it.
void Core::sceneOrder() {
    RetainedScene& s = scene_;
    const glm::vec3 forward(-view_[0][2], -view_[1][2], -view_[2][2]);
    const float lens[2] = {camera_.projection[0], camera_.projection[5]};
    const bool lensChanged = lens[0] != s.lens[0] || lens[1] != s.lens[1];
    // As angles about the middle of the picture, whose distance is about the
    // eye's height over the ground times three.
    const float reach = std::max(3.0f * std::fabs(eye_.y - groundY_), 1.0f);
    auto far = [&](const glm::vec3& eye, const glm::vec3& look, float by) {
        const glm::vec3 d = eye_ - eye, turn = forward - look;
        return glm::dot(d, d) > by * by * reach * reach || glm::dot(turn, turn) > by * by;
    };
    const bool jumped = !s.valid || far(s.eye, s.forward, kJumped);
    const bool moved = lensChanged || s.stale >= kStale || far(s.eye, s.forward, kMoved);
    if (!jumped && s.step == RetainedScene::Step::none && !moved) return;
    if (jumped || s.step == RetainedScene::Step::none) {
        s.step = RetainedScene::Step::bounds;
        s.at = 0;
        s.jobEye = eye_;
        s.jobForward = forward;
        s.jobView = view_;
        s.jobViewProj = viewProj_;
        s.lens[0] = lens[0];
        s.lens[1] = lens[1];
        s.stale = 0;
        objects_.clear();
        ground_.clear();
        s.nextGround.clear();
        s.nextObjects.clear();
    }
    sceneOrderStep(jumped ? 1 << 30 : kBudget);
}

// About budget cycles of the order, for the eye as it was at its start.
void Core::sceneOrderStep(int budget) {
    RetainedScene& s = scene_;
    using Step = RetainedScene::Step;
    const glm::vec3 eye = eye_;
    const glm::mat4 view = view_, viewProj = viewProj_;
    eye_ = s.jobEye;
    view_ = s.jobView;
    viewProj_ = s.jobViewProj;
    const float margin = kMargin * static_cast<float>(width_);
    if (s.step == Step::bounds) {
        for (; s.at < items_.size() && budget > 0; ++s.at, budget -= 300) {
            const StrataRenderItem& item = items_[s.at];
            const Box box = boxOf(item);
            const bool onTheGround = isGround(item, box);
            if (made(item) && item.color[2] > 0.0f) continue;
            if (!onTheGround && box.max.y <= floor_) continue;
            const glm::vec3 d = (box.min + box.max) * 0.5f - eye_;
            Object object;
            object.item = static_cast<uint32_t>(s.at);
            object.box = box;
            if (!onTheGround) object.box.min.y = std::max(box.min.y, floor_);
            object.distance = glm::dot(d, d);
            if (!bound(object, margin)) continue;
            if (onTheGround) {
                ground_.push_back({object.item, box, object.distance});
            } else if (object.x1 - object.x0 >= 0.5f || object.y1 - object.y0 >= 0.5f) {
                objects_.push_back(object);
            }
        }
        if (s.at == items_.size()) s.step = Step::sort;
    }
    if (s.step == Step::sort && budget > 0) {
        std::sort(ground_.begin(), ground_.end(), [this](const Ground& a, const Ground& b) {
            const int la = layerOf(items_[a.item].kind), lb = layerOf(items_[b.item].kind);
            if (la != lb) return la < lb;
            if (a.box.max.y < b.box.max.y) return true;
            if (b.box.max.y < a.box.max.y) return false;
            if (a.distance > b.distance) return true;
            if (b.distance > a.distance) return false;
            return a.item < b.item;
        });
        for (const Ground& g : ground_) {
            s.nextGround.push_back({g.item, kBoxShape,
                                    unlit(items_[g.item]) ? 0.0f : fogAmount((g.box.min + g.box.max) * 0.5f +
                                              glm::vec3(0.0f, (g.box.max.y - g.box.min.y) * 0.5f, 0.0f))});
        }
        sortAcross();
        budget -= 150 * static_cast<int>(objects_.size());
        s.at = 0;
        s.step = Step::link;
    }
    if (s.step == Step::link) {
        for (; s.at < objects_.size() && budget > 0; ++s.at) budget -= 100 + 60 * link(static_cast<int>(s.at), kPad);
        if (s.at == objects_.size()) {
            startOrder();
            s.scan = static_cast<int>(objects_.size());
            s.step = Step::take;
        }
    }
    if (s.step == Step::take) {
        while (s.scan > 0 && budget > 0) {
            budget -= 500;
            const int next = takeNext(s.scan);
            if (next < 0) continue;
            const Object& object = objects_[static_cast<size_t>(next)];
            const StrataRenderItem& item = items_[object.item];
            // as drawItem chooses
            const float size = std::max(object.x1 - object.x0, object.y1 - object.y0);
            int shape = size < 14.0f ? 0 : size < 60.0f ? 1 : 2;
            if (item.kind == STRATA_PRIMITIVE_CUBE || size < 6.0f || made(item)) {
                shape = kBoxShape;
            } else if (item.kind == STRATA_PRIMITIVE_CYLINDER) {
                shape = 0;
            }
            const glm::vec3 centre(item.position[0], item.position[1], item.position[2]);
            const Box box = boxOf(item);
            s.nextObjects.push_back({object.item, static_cast<uint8_t>(shape),
                                     unlit(item) ? 0.0f : fogAmount(shape == kBoxShape ? (box.min + box.max) * 0.5f : centre)});
            release(next);
        }
        if (s.scan == 0) {
            s.groundOrder.swap(s.nextGround);
            s.objectOrder.swap(s.nextObjects);
            scenePack();
            s.eye = s.jobEye;
            s.forward = s.jobForward;
            s.valid = true;
            s.step = Step::none;
        }
    }
    eye_ = eye;
    view_ = view;
    viewProj_ = viewProj;
}

// The shadow of one item on every ground box it lies on, into the copy that is
// not being drawn from.
bool Core::sceneShadow(uint32_t index, const glm::vec3* circle) {
    SceneItem& kept = scene_.items[index];
    glm::vec2 outline[16];
    const int size = shadowOutline(items_[index], circle, outline);
    glm::vec2 lo = outline[0], hi = outline[0];
    for (int i = 1; i < size; ++i) {
        lo = glm::min(lo, outline[i]);
        hi = glm::max(hi, outline[i]);
    }
    ObjectWriter object;
    kept.shadowTop = glm::vec3(0.0f, -1e30f, 0.0f);
    const uint32_t light = meshLights_[7];
    const std::vector<SceneGround>& ground = scene_.ground;
    const float from = lo.x - scene_.widest;
    for (size_t level = 0; level + 1 < scene_.levels.size(); ++level) {
        const auto end = ground.begin() + scene_.levels[level + 1];
        auto under = std::lower_bound(ground.begin() + scene_.levels[level], end, from,
                                      [](const SceneGround& g, float x) { return g.min.x < x; });
        for (; under != end && under->min.x < hi.x; ++under) {
            if (lo.x >= under->max.x || lo.y >= under->max.z || hi.y <= under->min.z) continue;
            glm::vec2 piece[kMaxPolygon];
            const int count = onGround(Box{under->min, under->max}, outline, size, lo, hi, piece);
            if (count == 0) continue;
            // (a piece that would not fit is left out: no scene here comes near)
            if (object.pointCount + count > kShadowPoints || object.faceCount + count > ObjectWriter::kMostFaces) break;
            const float top = under->max.y;
            const int first = object.pointCount;
            for (int i = 0; i < count; ++i) {
                float* to = object.points[first + i];
                to[0] = piece[i].x;
                to[1] = top;
                to[2] = piece[i].y;
            }
            object.pointCount += count;
            if (object.faceCount == 0) {
                kept.shadowTop =
                    glm::vec3((under->min.x + under->max.x) * 0.5f, top, (under->min.z + under->max.z) * 0.5f);
            }
            for (int i = 1; i + 1 < count; i += 2) {
                const bool four = i + 2 < count;
                const int corner[4] = {first, first + i, first + i + 1, four ? first + i + 2 : 0};
                object.face(corner, four ? 4 : 3, under->color, light);
            }
        }
    }
    kept.shadowBuilt = true;
    if (object.faceCount == 0) {
        sceneShadowEntry(index);
        return true;
    }
    if (object.size() > kept.shadowRoom) {
        // Room to grow as the sun gets low. The old copies are not used again,
        // but the one being drawn from is not written over either.
        const uint32_t room = (object.size() + object.size() / 2 + 64) & ~3u;
        const uint32_t a = sceneAlloc(room), b = sceneAlloc(room);
        if (a == 0 || b == 0) return false;
        kept.shadow[0] = a;
        kept.shadow[1] = b;
        kept.shadowRoom = room;
    }
    kept.shadowNow ^= 1;
    object.write(static_cast<uint8_t*>(scene_.host.memory) + kept.shadow[kept.shadowNow], kBothSides);
    sceneShadowEntry(index);
    return true;
}

// Where a caster's shadow is, in the list's words. The object is empty where
// there is none.
void Core::sceneShadowEntry(uint32_t index) {
    RetainedScene& s = scene_;
    const SceneItem& item = s.items[index];
    const bool none = item.shadowTop.y < -1e29f;
    const float fog = none ? 0.0f : fogAmount(item.shadowTop);
    s.shadowWords[2 * item.caster] = none ? s.nothing : item.shadow[item.shadowNow];
    std::memcpy(&s.shadowWords[2 * item.caster + 1], &fog, 4);
}

// Shadows follow the sun a few a frame; when it has jumped, all at once.
void Core::sceneShadows() {
    RetainedScene& s = scene_;
    if (!shadowsNow() || s.casters.empty()) {
        s.shadowsAll = true;
        return;
    }
    const glm::vec3 moved = toLight_ - s.sun;
    const float by = glm::dot(moved, moved);
    const size_t n = s.casters.size();
    size_t due = n / 32 + 2;
    if (s.shadowsAll || by > kShadowLate * kShadowLate) {
        due = n;
        s.sun = toLight_;
    } else if (by > 0.0f) {
        // the round goes on; the sun it started from is moved up at its end
    } else if (s.cursor == 0) {
        return;
    }
    glm::vec3 circle[8];
    shadowCircle(circle);
    for (; due > 0; --due) {
        if (!sceneShadow(s.casters[s.cursor], circle)) return;
        if (++s.cursor == n) {
            s.cursor = 0;
            s.sun = toLight_;
            break;
        }
    }
    s.shadowsAll = false;
}

// The ground's and the objects' entries, as the order was worked out: a shape
// not asked for before is built here.
void Core::scenePack() {
    RetainedScene& s = scene_;
    auto pack = [&](const std::vector<SceneEntry>& order, std::vector<uint32_t>& words) {
        words.clear();
        for (const SceneEntry& e : order) {
            const SceneItem& item = s.items[e.item];
            uint32_t at = e.shape == kBoxShape ? item.box : item.mesh[e.shape];
            if (at == 0 && sceneShape(e.item, e.shape)) at = e.shape == kBoxShape ? item.box : item.mesh[e.shape];
            if (at == 0) continue;
            uint32_t fog;
            std::memcpy(&fog, &e.fog, 4);
            words.push_back(at);
            words.push_back(fog);
        }
    };
    pack(s.groundOrder, s.groundWords);
    pack(s.objectOrder, s.objectWords);
    // The terrain comes first in the ground: the discs go right after it.
    s.terrainWords = 0;
    for (const SceneEntry& e : s.groundOrder) {
        if (items_[e.item].kind != kTerrainItem) break;
        s.terrainWords += 2;
    }
    for (const uint32_t i : s.casters) {
        if (s.items[i].shadowBuilt) sceneShadowEntry(i);
    }
    for (size_t i = 0; i < s.poolLamp.size(); ++i) {
        const float* at = lamps_[s.poolLamp[i]].position;
        const float fog = fogAmount(glm::vec3(at[0], groundY_, at[2]));
        std::memcpy(&s.poolWords[2 * i + 1], &fog, 4);
    }
}

// The order list and the block that describes the picture.
void Core::sceneWrite() {
    RetainedScene& s = scene_;
    uint8_t* memory = static_cast<uint8_t*>(s.host.memory);
    const uint32_t slot = s.slot[s.now];
    Word* list = reinterpret_cast<Word*>(memory + slot + s.listAt);
    uint32_t count = 0;
    auto add = [&](const std::vector<uint32_t>& words, size_t first = 0, size_t end = SIZE_MAX) {
        end = std::min(end, words.size());
        first = std::min(first, end);
        const uint32_t n = std::min(static_cast<uint32_t>((end - first) / 2), s.listRoom - count);
        const uint32_t* from = words.data() + first;
        uint32_t i = 0;
        for (; i + 4 <= n; i += 4, list += 8, from += 8) {
            list[0] = from[0];
            list[1] = from[1];
            list[2] = from[2];
            list[3] = from[3];
            list[4] = from[4];
            list[5] = from[5];
            list[6] = from[6];
            list[7] = from[7];
        }
        for (; i < n; ++i, list += 2, from += 2) {
            list[0] = from[0];
            list[1] = from[1];
        }
        count += n;
    };
    add(s.groundWords, 0, s.terrainWords);
    if (!sceneDiscs(count, list)) return;
    add(s.groundWords, s.terrainWords);
    if (shadowsNow()) add(s.shadowWords);
    if (s.shining) add(s.poolWords);
    add(s.objectWords);
    if (!sceneOverlay(count, list)) return;

    // screen x, screen y and w of a point of the world
    const glm::mat4& m = viewProj_;
    float matrix[12];
    for (int c = 0; c < 4; ++c) {
        matrix[c] = halfWidth_ * (m[c][0] + m[c][3]);
        matrix[4 + c] = halfHeight_ * (m[c][3] - m[c][1]);
        matrix[8 + c] = m[c][3];
    }
    uint8_t* block = memory + slot;
    std::memcpy(block, matrix, 48);
    std::memcpy(block + 48, &nearW_, 4);
    const uint32_t words[6] = {slot + s.lightsAt, (s.listAt - s.lightsAt) / kLight, slot + s.listAt, count,
                               slot + s.skyAt, s.sky};
    std::memcpy(block + 52, words, sizeof words);
    put(block + 76, tone(sky_.fogColor));
    stats_.instances = static_cast<int32_t>(count);
}

StrataStatus Core::sceneFrame() {
    RetainedScene& s = scene_;
    // Nothing of an object is drawn below the ground, from above it: the memory
    // is built for one side or the other.
    if (!s.built.empty()) {
        const float floor = hasGround_ && eye_.y > groundY_ ? groundY_ : -1e30f;
        if (floor < floor_ || floor > floor_) s.built.clear();
    }
    const char* full = "the scene memory is too small for this scene";
    if (s.failed || !sceneChanges()) {
        s.built.clear();
        s.width = 0;
        s.failed = false;
        s.known = false;
        return refuse(STRATA_ERROR_INTERNAL, full);
    }
    s.now ^= 1;
    sceneSky();
    sceneOrder();
    // Waiting here, not at the end: what follows is then done while the
    // picture before is being copied to the screen.
    if (s.host.ready != nullptr) s.host.ready(s.host.user);
    sceneShadows();
    sceneLights();  // after the order, which may bring a mesh into use
    if (s.places) {
        sceneSets();
    } else {
        sceneParts();
    }
    sceneWrite();
    if (s.failed) return refuse(STRATA_ERROR_INTERNAL, full);
    s.host.draw(s.host.user, s.slot[s.now]);
    return STRATA_OK;
}

}  // namespace strata::render::simple
