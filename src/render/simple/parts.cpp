// Meshes, terrain, points and lines.
//
// Each part of a mesh is an item of the painter's order like a primitive, made
// by the renderer, and in a host's scene one object with a light for every
// face. Points and lines become small faces that are drawn over everything, in
// the order given: nothing hides them.
//
// Lamps that move light the parts only, a few parts a frame in a host's scene,
// so what a carried lantern lights may lag a little behind it.
#include <algorithm>
#include <cmath>
#include <cstring>

#include <glm/gtc/type_ptr.hpp>

#include "render/simple/core.hpp"

namespace strata::render::simple {
namespace {

// About the faces times lamps lit a frame in a host's scene.
constexpr int kLightBudget = 400;
// Soft dots a frame: what makes the glows.
constexpr int kMostSoftDots = 260;
// Glows fainter than this are left out, and wide faint ones sooner.
constexpr float kFaintGlow = 0.15f, kFaintHaze = 0.18f;
constexpr float kHazeSize = 2.8f;  // a glow wider than this, in the world, is haze

glm::vec3 unpack(uint32_t c) {
    constexpr float k = 1.0f / 255.0f;
    return glm::vec3(static_cast<float>(c >> 16 & 255u) * k, static_cast<float>(c >> 8 & 255u) * k,
                     static_cast<float>(c & 255u) * k);
}

bool finiteAll(const float* v, int n) {
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(v[i])) return false;
    }
    return true;
}

// Has the lamp changed enough for what it lights to be worked out again?
bool differs(const StrataPointLight& a, const StrataPointLight& b) {
    const float by = std::max(0.3f, (a.range < kFarLamp ? 0.03f : 0.15f) * a.range);
    float moved = 0.0f, color = 0.0f;
    for (int k = 0; k < 3; ++k) {
        moved += (a.position[k] - b.position[k]) * (a.position[k] - b.position[k]);
        color = std::max(color, std::fabs(a.color[k] - b.color[k]));
    }
    return moved > by * by || color > 0.1f || std::fabs(a.range - b.range) > 0.08f * b.range ||
           std::fabs(a.intensity - b.intensity) > 0.12f * b.intensity;
}

}  // namespace

StrataStatus Core::addMesh(const StrataMesh& mesh, uint32_t flags, uint32_t& id) {
    const StrataStatus status = scenery_.add(mesh, flags, id);
    if (status != STRATA_OK) return refuse(status, "a mesh needs positions, indices in range and known flags");
    return STRATA_OK;
}

StrataStatus Core::removeMesh(uint32_t id) {
    return scenery_.remove(id) ? STRATA_OK : refuse(STRATA_ERROR_INVALID_ARGUMENT, "there is no mesh with that id");
}

StrataStatus Core::setMeshTransform(uint32_t id, const float* model) {
    if (model != nullptr && !finiteAll(model, 16)) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT, "a model matrix must be finite");
    }
    return scenery_.transform(id, model) ? STRATA_OK
                                         : refuse(STRATA_ERROR_INVALID_ARGUMENT, "there is no mesh with that id");
}

StrataStatus Core::setMeshVisible(uint32_t id, bool visible) {
    return scenery_.show(id, visible) ? STRATA_OK
                                      : refuse(STRATA_ERROR_INVALID_ARGUMENT, "there is no mesh with that id");
}

StrataStatus Core::setTerrain(const StrataTerrainTile* tile) {
    const StrataStatus status = scenery_.terrain(tile);
    if (status != STRATA_OK) return refuse(status, "a terrain tile needs heights, a cell size and 2..1025 samples");
    return STRATA_OK;
}

StrataStatus Core::submitPoints(const StrataPoint* points, size_t count) {
    if (!frameOpen_) return refuse(STRATA_ERROR_INVALID_STATE, "submit_points called outside begin_frame/end_frame");
    for (size_t i = 0; i < count; ++i) {
        // position, sizes and colour are nine floats in a row
        if (!finiteAll(points[i].position, 3) || !finiteAll(points[i].color, 4) ||
            !(points[i].size_pixels >= 0.0f) || !(points[i].world_diameter >= 0.0f)) {
            return refuse(STRATA_ERROR_INVALID_ARGUMENT, "a point needs finite numbers and sizes of 0 or more");
        }
    }
    points_.insert(points_.end(), points, points + count);
    return STRATA_OK;
}

StrataStatus Core::submitLines(const StrataLineVertex* vertices, size_t count) {
    if (!frameOpen_) return refuse(STRATA_ERROR_INVALID_STATE, "submit_lines called outside begin_frame/end_frame");
    if (count % 2 != 0) return refuse(STRATA_ERROR_INVALID_ARGUMENT, "lines take two vertices each");
    for (size_t i = 0; i < count; ++i) {
        if (!finiteAll(vertices[i].position, 3) || !finiteAll(vertices[i].color, 4)) {
            return refuse(STRATA_ERROR_INVALID_ARGUMENT, "a line needs finite numbers");
        }
    }
    lines_.insert(lines_.end(), vertices, vertices + count);
    return STRATA_OK;
}

// An item for every part, after the host's.
void Core::syncParts() {
    const std::vector<SceneMeshData>& meshes = scenery_.meshes();
    if (partsFrom_ != scenery_.generation()) {
        partsFrom_ = scenery_.generation();
        parts_.clear();
        uint32_t faces = 0;
        for (size_t m = 0; m < meshes.size(); ++m) {
            for (size_t p = 0; p < meshes[m].parts.size(); ++p) {
                parts_.push_back({static_cast<uint32_t>(m), static_cast<uint32_t>(p), faces, 0});
                faces += static_cast<uint32_t>(meshes[m].parts[p].faces.size());
            }
        }
        partLight_.assign(faces, glm::vec3(0.0f));
        partDirty_.assign(parts_.size(), 1);
        partStamp_.assign(parts_.size(), 0);
        for (std::vector<uint32_t>& seen : slotStamp_) seen.assign(parts_.size(), 0);
        shown_.clear();
        partSky_ = 0;
        partNext_ = 0;
        scene_.built.clear();
        itemsChanged_ = true;
    }
    if (items_.size() != users_ + parts_.size()) {
        items_.resize(users_ + parts_.size());
        itemsChanged_ = true;
    }
    for (size_t j = 0; j < parts_.size(); ++j) {
        const SceneMeshData& mesh = meshOf(parts_[j]);
        // (a host's item may have taken the place since the last frame)
        const StrataRenderItem& there = items_[users_ + j];
        if (made(there) && there.color[0] == static_cast<float>(j) && there.color[1] == static_cast<float>(mesh.version) &&
            itemsFrom_ == partsFrom_) {
            continue;
        }
        const Part& part = partOf(parts_[j]);
        glm::vec3 centre = (part.min + part.max) * 0.5f, size = part.max - part.min;
        if (mesh.moved) {
            const glm::mat4& m = mesh.model;
            const glm::vec3 half = size * 0.5f;
            centre = glm::vec3(m * glm::vec4(centre, 1.0f));
            size = (glm::abs(glm::vec3(m[0])) * half.x + glm::abs(glm::vec3(m[1])) * half.y +
                    glm::abs(glm::vec3(m[2])) * half.z) *
                   2.0f;
        }
        const StrataRenderItem item = {part.kind,
                                       {centre.x, centre.y, centre.z},
                                       {size.x, size.y, size.z},
                                       {static_cast<float>(j), static_cast<float>(mesh.version),
                                        mesh.visible ? 0.0f : 1.0f, 1.0f}};
        if (!sceneSame(items_[users_ + j], item)) {
            items_[users_ + j] = item;
            itemsChanged_ = true;
        }
    }
    itemsFrom_ = partsFrom_;
}

void Core::placePart(const PartRef& ref, glm::vec3* out) const {
    const SceneMeshData& mesh = meshOf(ref);
    const Part& part = partOf(ref);
    if (!mesh.moved) {
        std::copy(part.points.begin(), part.points.end(), out);
        return;
    }
    const glm::mat4& m = mesh.model;
    const glm::vec3 x(m[0]), y(m[1]), z(m[2]), t(m[3]);
    for (const glm::vec3& p : part.points) *out++ = x * p.x + y * p.y + z * p.z + t;
}

void Core::lightPart(const PartRef& ref, const glm::vec3* points, glm::vec3* out) const {
    const SceneMeshData& mesh = meshOf(ref);
    const Part& part = partOf(ref);
    if (mesh.unlit) {
        std::fill(out, out + part.faces.size(), glm::vec3(1.0f));
        return;
    }
    // the lamps that reach any of it
    glm::vec3 lo = points[0], hi = points[0];
    for (size_t i = 1; i < part.points.size(); ++i) {
        lo = glm::min(lo, points[i]);
        hi = glm::max(hi, points[i]);
    }
    int near[STRATA_MAX_POINT_LIGHTS];
    int nears = 0;
    // At night the near lamps' light on the terrain is its pools (night.cpp).
    const bool pooled = night_ && part.kind == kTerrainItem;
    for (size_t l = 0; sun_ && l < lamps_.size(); ++l) {
        if ((pooled && lamps_[l].range < kFarLamp) || !lightsParts(lamps_[l])) continue;
        const glm::vec3 at = glm::make_vec3(lamps_[l].position);
        const glm::vec3 d = at - glm::clamp(at, lo, hi);
        if (glm::dot(d, d) < lamps_[l].range * lamps_[l].range) near[nears++] = static_cast<int>(l);
    }
    for (const PartFace& face : part.faces) {
        glm::vec3 normal = face.normal;
        if (mesh.moved) {
            normal = glm::mat3(mesh.model) * normal;
            const float d = glm::dot(normal, normal);
            normal = d > 1e-20f ? normal * (1.0f / std::sqrt(d)) : face.normal;
        }
        glm::vec3 middle = (points[face.corner[0]] + points[face.corner[2]]) * 0.5f;
        glm::vec3 lit(0.0f);
        for (int k = 0; k < nears; ++k) {
            const StrataPointLight& lamp = lamps_[static_cast<size_t>(near[k])];
            const float share = lampOn(lamp, Box{middle, middle}, middle, normal);
            if (share > 0.0f) lit += glm::make_vec3(lamp.color) * (lamp.intensity * share);
        }
        // One light for a whole face: what is very close to a lamp would stand
        // out as a bright tile, so what the lamps add levels off.
        const float most = std::max(lit.x, std::max(lit.y, lit.z));
        *out++ = lightOn(normal, 1.0f) + lit * (1.0f / (1.0f + 0.35f * most));
    }
}

void Core::drawPart(const StrataRenderItem& item) {
    const PartRef& ref = refOf(item);
    const SceneMeshData& mesh = meshOf(ref);
    const Part& part = partOf(ref);
    partScratch_.resize(part.points.size() + part.faces.size());
    glm::vec3* points = partScratch_.data();
    glm::vec3* light = points + part.points.size();
    placePart(ref, points);
    lightPart(ref, points, light);
    const Box box = boxOf(item);
    const float fog = mesh.unlit ? 0.0f : fogAmount((box.min + box.max) * 0.5f);
    for (size_t f = 0; f < part.faces.size(); ++f) {
        const PartFace& face = part.faces[f];
        const int n = face.corner[3] == 255 ? 3 : 4;
        glm::vec3 clips[4];
        for (int i = 0; i < n; ++i) clips[i] = clip(points[face.corner[i]]);
        polygon(clips, n, shade(unpack(face.color), light[f], fog), !mesh.bothSides);
    }
}

// The points and lines of the frame as faces in the world.
void Core::buildOverlay() {
    overlay_.clear();
    overlayPoints_.clear();
    glows_.clear();
    if (points_.empty() && lines_.empty()) return;
    overlay_.reserve(512);
    overlayPoints_.reserve(2048);
    const glm::vec3 right(view_[0][0], view_[1][0], view_[2][0]), up(view_[0][1], view_[1][1], view_[2][1]);
    const float focal = std::fabs(camera_.projection[5]) * halfHeight_;
    if (!(focal > 0.0f)) return;
    // world units a dot, at a point; negative when it cannot be seen
    auto dotSize = [&](const glm::vec3& at, float reach) {
        const glm::vec3 c = clip(at);
        if (c.z < nearW_ || !(c.z > 0.0f)) return -1.0f;
        const float unit = c.z / focal;
        const float margin = c.z + reach / unit / halfHeight_ * c.z;
        return std::fabs(c.x) > margin || std::fabs(c.y) > margin ? -1.0f : unit;
    };
    // room for one more face of n corners
    auto face = [&](uint32_t n, const glm::vec3& color) {
        const size_t first = overlayPoints_.size();
        overlay_.push_back({static_cast<uint32_t>(first), n, packColor(color.x, color.y, color.z)});
        overlayPoints_.resize(first + n);
        return overlayPoints_.data() + first;
    };
    auto square = [&](const glm::vec3& at, float half, const glm::vec3& color) {
        const glm::vec3 x = right * half, y = up * half;
        glm::vec3* p = face(4, color);
        p[0] = at - x - y;
        p[1] = at + x - y;
        p[2] = at + x + y;
        p[3] = at - x + y;
    };
    auto disc = [&](const glm::vec3& at, float half, const glm::vec3& color) {
        const glm::vec3 x = right * half, y = up * half, a = x * 0.7071f, b = y * 0.7071f;
        glm::vec3* p = face(8, color);
        p[0] = at + x;
        p[1] = at + a + b;
        p[2] = at + y;
        p[3] = at - a + b;
        p[4] = at - x;
        p[5] = at - a - b;
        p[6] = at - y;
        p[7] = at + a - b;
    };
    constexpr float kRound[16][2] = {{1, 0},          {0.924f, 0.383f},  {0.707f, 0.707f},  {0.383f, 0.924f},
                                     {0, 1},          {-0.383f, 0.924f}, {-0.707f, 0.707f}, {-0.924f, 0.383f},
                                     {-1, 0},         {-0.924f, -0.383f}, {-0.707f, -0.707f}, {-0.383f, -0.924f},
                                     {0, -1},         {0.383f, -0.924f}, {0.707f, -0.707f}, {0.924f, -0.383f}};
    int soft = 0;
    for (size_t i = 0; i < points_.size() && soft < kMostSoftDots; ++i) {
        const StrataPoint& p = points_[i];
        if ((p.flags & STRATA_POINT_SOFT) == 0) continue;
        const glm::vec3 color = glm::make_vec3(p.color);
        const float alpha = std::min(p.color[3], 1.0f);
        const bool haze = p.world_diameter > kHazeSize && alpha < 0.5f;
        // haze (fog, mist) is judged by how thick it is, a glow by how bright
        if (haze ? alpha < kFaintHaze : std::max(color.x, std::max(color.y, color.z)) * alpha < kFaintGlow) continue;
        const glm::vec3 at = glm::make_vec3(p.position);
        const float unit = dotSize(at, p.world_diameter * 0.5f);
        if (unit < 0.0f) continue;
        const float dots = std::max(p.world_diameter / unit, p.size_pixels);
        const float radius = 0.5f * dots * unit;
        if (discsOn() && dots >= 10.0f) {
            glows_.push_back({at, color * alpha, p.world_diameter * 0.5f, haze});
            continue;
        }
        if (dots < 10.0f) {
            square(at, std::max(dots * 0.3f, 1.0f) * unit, color * alpha);
            ++soft;
        } else if (haze) {
            // a few flecks, the same ones from frame to frame
            for (int k = 0; k < 3; ++k, ++soft) {
                const float* r = kRound[(static_cast<int>(i) * 7 + k * 5) & 15];
                const float out = radius * (0.25f + 0.2f * static_cast<float>(k));
                square(at + right * (r[0] * out) + up * (r[1] * out), unit, color * std::min(alpha + 0.4f, 1.0f));
            }
        } else {
            // two rings of dots, the outer one dimmer
            const float bright = std::min(alpha * 1.4f, 1.0f);
            for (int k = 0; k < 16; k += 2, ++soft) {
                const float* r = kRound[k];
                square(at + right * (r[0] * radius * 0.55f) + up * (r[1] * radius * 0.55f), unit, color * bright);
            }
            if (dots >= 24.0f) {
                for (int k = 1; k < 16; k += 2, ++soft) {
                    const float* r = kRound[k];
                    square(at + right * (r[0] * radius * 0.85f) + up * (r[1] * radius * 0.85f), unit,
                           color * (bright * 0.65f));
                }
            }
        }
    }
    for (size_t i = 0; i + 1 < lines_.size(); i += 2) {
        const StrataLineVertex &a = lines_[i], &b = lines_[i + 1];
        const float alpha = std::min(std::max(a.color[3], b.color[3]), 1.0f);
        if (!(alpha > 0.04f)) continue;
        const glm::vec3 from = glm::make_vec3(a.position), to = glm::make_vec3(b.position), middle = (from + to) * 0.5f;
        const float unit = dotSize(middle, glm::length(to - from));
        if (unit < 0.0f || clip(from).z < nearW_ || clip(to).z < nearW_) continue;
        glm::vec3 side = glm::cross(to - from, eye_ - middle);
        const float d = glm::dot(side, side);
        if (!(d > 1e-20f)) continue;
        side *= 0.75f * unit / std::sqrt(d);
        glm::vec3* p = face(4, glm::make_vec3(a.color) * (0.35f + 0.65f * alpha));
        p[0] = from - side;
        p[1] = to - side;
        p[2] = to + side;
        p[3] = from + side;
    }
    for (const StrataPoint& p : points_) {
        if ((p.flags & STRATA_POINT_SOFT) != 0 || !(p.color[3] > 0.04f)) continue;
        const glm::vec3 at = glm::make_vec3(p.position);
        const float unit = dotSize(at, p.world_diameter * 0.5f);
        if (unit < 0.0f) continue;
        const float dots = std::max(std::max(p.world_diameter / unit, p.size_pixels), 1.6f);
        const glm::vec3 color = glm::make_vec3(p.color) * std::min(p.color[3], 1.0f);
        if (dots < 6.0f) {
            square(at, dots * 0.5f * unit, color);
        } else {
            disc(at, dots * 0.5f * unit, color);
        }
    }
}

void Core::drawOverlay() {
    for (const OverlayFace& face : overlay_) {
        glm::vec3 clips[8];
        for (uint32_t i = 0; i < face.count; ++i) clips[i] = clip(overlayPoints_[face.first + i]);
        polygon(clips, static_cast<int>(face.count), shade(unpack(face.color), glm::vec3(1.0f), 0.0f), false);
    }
}

// One part as an object of the host's scene.
bool Core::sceneShapePart(uint32_t index) {
    const StrataRenderItem& item = items_[index];
    const PartRef& ref = refOf(item);
    const SceneMeshData& mesh = meshOf(ref);
    const Part& part = partOf(ref);
    const uint32_t points = static_cast<uint32_t>(part.points.size()), faces = static_cast<uint32_t>(part.faces.size());
    uint32_t& at = scene_.items[index].box;
    const bool fresh = at == 0;
    if (fresh) at = sceneAlloc(8 + points * 12 + faces * 12);
    if (at == 0) return false;
    uint8_t* to = static_cast<uint8_t*>(scene_.host.memory) + at;
    partScratch_.resize(points);
    placePart(ref, reinterpret_cast<glm::vec3*>(to + 8));
    if (!fresh) return true;  // its faces are as they were
    const uint32_t head[2] = {points | faces << 16, mesh.bothSides ? 1u : 0u};
    std::memcpy(to, head, sizeof head);
    Word* face = reinterpret_cast<Word*>(to + 8 + points * 12);
    for (uint32_t f = 0; f < faces; ++f, face += 3) {
        std::memcpy(face, part.faces[f].corner, 4);
        face[1] = tone(part.faces[f].color);
        face[2] = mesh.unlit ? scene_.white : scene_.partBase + ref.first + f;
    }
    return true;
}

// The lights of the parts: worked out again where a lamp or the day has
// changed, a few a frame, and copied into the slot that is being made.
void Core::sceneParts() {
    RetainedScene& s = scene_;
    uint8_t* lights = static_cast<uint8_t*>(s.host.memory) + s.slot[s.now] + s.lightsAt;
    const float white[3] = {1.0f, 1.0f, 1.0f};
    std::memcpy(lights + s.white * 12, white, 12);
    if (parts_.empty()) return;
    bool all = partSky_ != s.light || shown_.size() > lamps_.size() + 1;
    // Where a lamp has changed, what it lit and what it lights is stale.
    const size_t both = std::max(shown_.size(), lamps_.size());
    for (size_t l = 0; l < both && !all; ++l) {
        const bool was = l < shown_.size(), is = l < lamps_.size();
        if (was && is && !differs(lamps_[l], shown_[l])) continue;
        if (is && !lightsParts(lamps_[l])) continue;
        for (size_t j = 0; j < parts_.size(); ++j) {
            if (partDirty_[j] != 0) continue;
            if (night_ && items_[users_ + j].kind == kTerrainItem &&
                (is ? lamps_[l].range : shown_[l].range) < kFarLamp) {
                continue;
            }
            const Box box = boxOf(items_[users_ + j]);
            auto reaches = [&box](const StrataPointLight& lamp) {
                const glm::vec3 at = glm::make_vec3(lamp.position);
                const glm::vec3 d = at - glm::clamp(at, box.min, box.max);
                // (the faint outer part does not show)
                return glm::dot(d, d) < 0.3f * lamp.range * lamp.range;
            };
            if ((was && reaches(shown_[l])) || (is && reaches(lamps_[l]))) partDirty_[j] = 1;
        }
        if (is && l < shown_.size()) shown_[l] = lamps_[l];
    }
    if (all || shown_.size() != lamps_.size()) shown_ = lamps_;
    partSky_ = s.light;
    for (size_t j = 0; j < parts_.size(); ++j) {
        const uint32_t version = meshOf(parts_[j]).version;
        if (all || parts_[j].version == 0) partDirty_[j] = 2;  // now
        if (parts_[j].version != version && !meshOf(parts_[j]).unlit) partDirty_[j] = std::max<uint8_t>(partDirty_[j], 1);
        parts_[j].version = version;
    }
    int budget = night_ ? kLightBudget / 3 : kLightBudget;  // most of it is dark
    const size_t n = parts_.size();
    const size_t start = partNext_ % n;
    for (size_t k = 0; k < n; ++k) {
        const size_t j = (start + k) % n;
        if (partDirty_[j] == 0 || (partDirty_[j] == 1 && budget <= 0)) continue;
        const PartRef& ref = parts_[j];
        const Part& part = partOf(ref);
        if (partDirty_[j] == 1) {
            budget -= static_cast<int>(part.faces.size()) * 4;
            partNext_ = j + 1;
        }
        partDirty_[j] = 0;
        if (meshOf(ref).unlit) continue;
        partScratch_.resize(part.points.size());
        placePart(ref, partScratch_.data());
        lightPart(ref, partScratch_.data(), partLight_.data() + ref.first);
        ++partStamp_[j];
    }
    std::vector<uint32_t>& seen = slotStamp_[s.now];
    for (size_t j = 0; j < n; ++j) {
        if (seen[j] == partStamp_[j]) continue;
        seen[j] = partStamp_[j];
        uint8_t* to = lights + (s.partBase + parts_[j].first) * 12;
        const glm::vec3* from = partLight_.data() + parts_[j].first;
        if (night_) {
            for (size_t f = 0; f < partOf(parts_[j]).faces.size(); ++f) putLight(to + f * 12, from[f]);
        } else {
            std::memcpy(to, from, partOf(parts_[j]).faces.size() * 12);
        }
    }
}

// The points and lines as objects, at the end of the order list.
bool Core::sceneOverlay(uint32_t& count, Word* list) {
    RetainedScene& s = scene_;
    constexpr uint32_t kObjects = kOverlayObjects, kFaces = 60, kPoints = 240;
    constexpr uint32_t kRoom = 8 + kPoints * 12 + kFaces * 12;
    size_t next = 0;
    for (uint32_t k = 0; k < kObjects && next < overlay_.size() && count < s.listRoom; ++k) {
        if (s.overlayAt[s.now] == 0) {
            s.overlayAt[s.now] = sceneAlloc(kObjects * kRoom);
            if (s.overlayAt[s.now] == 0) return false;
        }
        const uint32_t at = s.overlayAt[s.now] + k * kRoom;
        uint8_t* to = static_cast<uint8_t*>(s.host.memory) + at;
        // The corners of the faces that fit lie together and are copied in
        // one go; the faces' words follow them.
        const size_t from = next;
        uint32_t points = 0, faces = 0;
        for (; next < overlay_.size(); ++next) {
            // an eight-cornered dot is three faces of four
            const uint32_t n = overlay_[next].count;
            if (points + n > kPoints || faces + (n - 2) / 2 > kFaces) break;
            points += n;
            faces += (n - 2) / 2;
        }
        const uint32_t head[2] = {points | faces << 16, 1u};  // seen from either side
        std::memcpy(to, head, 8);
        std::memcpy(to + 8, overlayPoints_.data() + overlay_[from].first, points * 12);
        Word* word = reinterpret_cast<Word*>(to + 8 + points * 12);
        for (size_t o = from; o < next; ++o) {
            const OverlayFace& face = overlay_[o];
            const uint32_t base = face.first - overlay_[from].first;
            for (uint32_t f = 0; f < (face.count - 2) / 2; ++f, word += 3) {
                const uint8_t corner[4] = {static_cast<uint8_t>(base), static_cast<uint8_t>(base + 2 * f + 1),
                                           static_cast<uint8_t>(base + 2 * f + 2),
                                           static_cast<uint8_t>(base + 2 * f + 3)};
                std::memcpy(word, corner, 4);
                word[1] = tone(face.color);
                word[2] = s.white;
            }
        }
        list[0] = at;
        list[1] = 0;
        list += 2;
        ++count;
    }
    return true;
}

}  // namespace strata::render::simple
