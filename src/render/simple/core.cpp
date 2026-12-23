// The simple renderer's frame: state, sky, what to draw and in what order.
// The primitives' faces are in shapes.cpp, the sun's shadows in shadows.cpp.
#include "render/simple/core.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <glm/gtc/type_ptr.hpp>

namespace strata::render::simple {
namespace {

// In days: about eight minutes.
constexpr float kLightStep = 0.0055f;

bool finite(const float* v, int n) {
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(v[i])) return false;
    }
    return true;
}

}  // namespace

Core::Core() {
    camera_.view[0] = camera_.view[5] = camera_.view[10] = camera_.view[15] = 1.0f;
    camera_.projection[0] = camera_.projection[5] = camera_.projection[10] = camera_.projection[15] = 1.0f;
    camera_.near_plane = 0.1f;
    camera_.far_plane = 300.0f;
    lighting_.mode = STRATA_LIGHTING_LEGACY;
    lighting_.legacy_direction[1] = -1.0f;
    lighting_.legacy_ambient = 0.35f;
    for (int i = 0; i <= kSkySteps + 1; ++i) {
        skyCurve_[i] = std::pow(static_cast<float>(i) / static_cast<float>(kSkySteps), 1.1f);
    }
    buildMeshes();
}

StrataStatus Core::refuse(StrataStatus status, const char* message) {
    error_ = message;
    return status;
}

void Core::resize(int width, int height) {
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    host_ = nullptr;
    stride_ = (width + 3) & ~3;
    ownWords_.assign(static_cast<size_t>(stride_ / 4) * static_cast<size_t>(height), 0u);
    own_ = reinterpret_cast<uint8_t*>(ownWords_.data());
    canvas_.attach(own_, width_, height_, stride_);
}

StrataStatus Core::setTarget(uint8_t* pixels, size_t capacity, int stride) {
    if (pixels == nullptr) {
        host_ = nullptr;
        stride_ = (width_ + 3) & ~3;
        canvas_.attach(own_, width_, height_, stride_);
        return STRATA_OK;
    }
    if (reinterpret_cast<uintptr_t>(pixels) % 4 != 0 || stride % 4 != 0 || stride < width_ ||
        capacity < static_cast<size_t>(stride) * static_cast<size_t>(height_)) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT,
                      "an indexed target must be 4-byte aligned, with a stride that is a multiple of 4 and at least "
                      "the width, and room for stride * height bytes");
    }
    host_ = pixels;
    stride_ = stride;
    canvas_.attach(host_, width_, height_, stride_);
    return STRATA_OK;
}

StrataStatus Core::setCamera(const StrataCamera& c) {
    if (!finite(c.view, 16) || !finite(c.projection, 16) || !finite(c.eye, 3) || !(c.near_plane > 0.0f) ||
        !(c.far_plane > c.near_plane) || !std::isfinite(c.far_plane)) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT, "camera values must be finite, with 0 < near < far");
    }
    camera_ = c;
    return STRATA_OK;
}

StrataStatus Core::setLighting(const StrataLighting& l) {
    if (l.mode == STRATA_LIGHTING_SPACE) {
        return refuse(STRATA_ERROR_UNSUPPORTED, "the simple renderer has no SPACE lighting");
    }
    if (l.mode == STRATA_LIGHTING_LEGACY) {
        const glm::vec3 d(l.legacy_direction[0], l.legacy_direction[1], l.legacy_direction[2]);
        if (!finite(l.legacy_direction, 3) || !(glm::dot(d, d) > 1e-12f) ||
            !(l.legacy_ambient >= 0.0f && l.legacy_ambient <= 1.0f)) {
            return refuse(STRATA_ERROR_INVALID_ARGUMENT,
                          "legacy lighting needs a non-zero direction and an ambient in [0, 1]");
        }
    } else if (l.mode != STRATA_LIGHTING_SUN || !std::isfinite(l.time_of_day) ||
               !(std::fabs(l.latitude_degrees) <= 90.0f) || l.cascade_count < 0 || l.cascade_count > 4) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT,
                      "lighting needs a known mode, a finite time of day, latitude in [-90, 90] and 0..4 cascades");
    }
    lighting_ = l;
    return STRATA_OK;
}

StrataStatus Core::setSunDirection(const float* toSun) {
    if (toSun == nullptr) {
        hasSunDirection_ = false;
        return STRATA_OK;
    }
    const glm::vec3 d(toSun[0], toSun[1], toSun[2]);
    if (!finite(toSun, 3) || !(glm::dot(d, d) > 1e-12f)) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT, "the sun direction must be a finite, non-zero vector");
    }
    hasSunDirection_ = true;
    sunDirection_ = glm::normalize(d);
    return STRATA_OK;
}

StrataStatus Core::setAmbient(const float* tint, const float* lift) {
    if ((tint && !finite(tint, 3)) || (lift && !finite(lift, 3))) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT, "ambient values must be finite");
    }
    levels_.ambientTint = tint ? glm::vec3(tint[0], tint[1], tint[2]) : glm::vec3(1.0f);
    levels_.ambientLift = lift ? glm::vec3(lift[0], lift[1], lift[2]) : glm::vec3(0.0f);
    return STRATA_OK;
}

StrataStatus Core::setSunIntensity(float intensity, const float* tint) {
    if (!(intensity >= 0.0f) || !std::isfinite(intensity) || (tint && !finite(tint, 3))) {
        return refuse(STRATA_ERROR_INVALID_ARGUMENT, "sun intensity and tint must be finite and not negative");
    }
    levels_.keyIntensity = intensity;
    levels_.keyTint = tint ? glm::vec3(tint[0], tint[1], tint[2]) : glm::vec3(1.0f);
    return STRATA_OK;
}

StrataStatus Core::beginFrame(const StrataFrameDesc& desc) {
    if (frameOpen_) return refuse(STRATA_ERROR_INVALID_STATE, "begin_frame called twice without end_frame");
    frame_ = desc;
    frameOpen_ = true;
    points_.clear();
    lines_.clear();
    submitted_ = 0;
    handedOver_ = false;
    stats_ = StrataFrameStats{};
    return STRATA_OK;
}

StrataStatus Core::submit(const StrataRenderItem* items, size_t count) {
    if (!frameOpen_) return refuse(STRATA_ERROR_INVALID_STATE, "submit_primitives called outside begin_frame/end_frame");
    handedOver_ = true;
    size_t i = 0;
    // A scene as it was is passed over in one go.
    while (i < count && submitted_ < items_.size() && sceneSame(items_[submitted_], items[i])) {
        ++submitted_;
        ++i;
    }
    for (; i < count; ++i) {
        const StrataRenderItem& item = items[i];
        // (the one already there was checked when it came)
        if (submitted_ < items_.size() && sceneSame(items_[submitted_], item)) {
            ++submitted_;
            continue;
        }
        if (item.kind < 0 || item.kind >= STRATA_PRIMITIVE_KIND_COUNT || !finite(item.position, 3) ||
            !finite(item.scale, 3) || !finite(item.color, 3)) {
            ++stats_.items_rejected;
            continue;
        }
        if (submitted_ < items_.size()) {
            items_[submitted_] = item;
        } else {
            items_.push_back(item);
        }
        ++submitted_;
        itemsChanged_ = true;
    }
    return STRATA_OK;
}

StrataStatus Core::endFrame() {
    if (!frameOpen_) return refuse(STRATA_ERROR_INVALID_STATE, "end_frame called without begin_frame");
    frameOpen_ = false;
    canvas_.counts = FillCounts{};
    if (!handedOver_ && scene_.on && scene_.host.keep_items != 0) submitted_ = users_;
    if (submitted_ != users_) itemsChanged_ = true;
    users_ = submitted_;
    syncParts();
    if (width_ <= 0 || height_ <= 0) return STRATA_OK;
    prepareFrame();
    buildOverlay();
    buildDiscs();
    if (scene_.on) return sceneFrame();
    scene_.known = false;
    // What follows takes the lists a half-made order is in.
    scene_.step = RetainedScene::Step::none;
    scene_.valid = false;
    drawSky();
    collect();
    drawGround();
    drawShadows();
    drawPools();
    drawObjects();
    drawOverlay();
    if (canvas_.hasOutput()) canvas_.flush();
    stats_.draw_calls = static_cast<int32_t>(canvas_.counts.polygons);
    return STRATA_OK;
}

void Core::prepareFrame() {
    ++frameNumber_;
    view_ = glm::make_mat4(camera_.view);
    viewProj_ = glm::make_mat4(camera_.projection) * view_;
    eye_ = glm::vec3(camera_.eye[0], camera_.eye[1], camera_.eye[2]);
    frustum_ = frustumFromViewProj(viewProj_);
    halfWidth_ = 0.5f * static_cast<float>(width_);
    halfHeight_ = 0.5f * static_cast<float>(height_);
    // An orthographic projection keeps w at 1, so nothing is clipped there.
    nearW_ = camera_.projection[11] != 0.0f ? camera_.near_plane : 0.0f;
    sun_ = lighting_.mode == STRATA_LIGHTING_SUN;
    fog_ = sun_ && lighting_.fog != 0;
    if (sun_) {
        // The same sun as last time is the same sky: no sums to do.
        const glm::vec3 sun = hasSunDirection_ ? sunDirection_ : glm::vec3(0.0f);
        // A host's scene takes a new light only when the day has moved on by
        // a few minutes: the whole table and the sky are worked out from it.
        StrataLighting lighting = lighting_;
        if (scene_.on && skyKnown_ && std::fabs(lighting.time_of_day - skyFrom_.time_of_day) < kLightStep) {
            lighting.time_of_day = skyFrom_.time_of_day;
        }
        if (!skyKnown_ || std::memcmp(&skyFrom_, &lighting, sizeof lighting) != 0 ||
            std::memcmp(&skyLevels_, &levels_, sizeof levels_) != 0 || std::memcmp(&skySun_, &sun, sizeof sun) != 0) {
            sky_ = hasSunDirection_ ? evaluateSkyForSun(sunDirection_)
                                    : evaluateSky(lighting_.time_of_day, lighting_.latitude_degrees);
            applyLightLevels(sky_, levels_);
            skyFrom_ = lighting_;
            skyLevels_ = levels_;
            skySun_ = sun;
            skyKnown_ = true;
            ++scene_.light;
        }
        toLight_ = sky_.toLight;
        // The engine's fog: from 0.35 of the far plane to the far plane.
        fogStart_ = camera_.far_plane * 0.35f;
        fogScale_ = 1.0f / std::max(camera_.far_plane - fogStart_, 1e-3f);
    } else {
        skyKnown_ = false;
        ++scene_.light;
        toLight_ = -glm::normalize(glm::vec3(lighting_.legacy_direction[0], lighting_.legacy_direction[1],
                                             lighting_.legacy_direction[2]));
    }
    for (int f = 0; f < 6; ++f) {
        glm::vec3 normal(0.0f);
        normal[f / 2] = (f & 1) != 0 ? 1.0f : -1.0f;
        axisLight_[f] = lightOn(normal, 1.0f);
    }
}

// One colour a row, taken down the middle column.
void Core::drawSky() {
    const bool sky = sun_ && (frame_.clear_flags & STRATA_CLEAR_SKY) != 0;
    if (!sky) {
        if ((frame_.clear_flags & STRATA_CLEAR_COLOR) == 0) return;
        const glm::vec3 t = tone(glm::vec3(frame_.clear_color[0], frame_.clear_color[1], frame_.clear_color[2]));
        const float c[3] = {t.x, t.y, t.z};
        if (canvas_.hasOutput()) {
            const uint32_t color = packColor(c[0], c[1], c[2]);
            canvas_.band(0, height_, color, color);
            return;
        }
        const Pattern flat = colors_.pattern(c[0], c[1], c[2]);
        for (int y = 0; y < height_; ++y) canvas_.fillRow(y, flat);
        return;
    }
    if (canvas_.hasOutput()) {
        // The host's triangles blend between rows that are kSkyBand apart.
        constexpr int kSkyBand = 8;
        glm::vec3 color = skyAt(0.0f);
        uint32_t above = packColor(color.x, color.y, color.z);
        for (int y = 0; y < height_; y += kSkyBand) {
            const int end = std::min(y + kSkyBand, height_);
            color = skyAt(static_cast<float>(end));
            const uint32_t below = packColor(color.x, color.y, color.z);
            canvas_.band(y, end, above, below);
            above = below;
        }
        return;
    }
    for (int y = 0; y < height_; ++y) {
        const glm::vec3 color = skyAt(static_cast<float>(y) + 0.5f);
        canvas_.fillRow(y, colors_.pattern(color.x, color.y, color.z));
    }
}

// The sky's colour at a height in dots from the top.
glm::vec3 Core::skyAt(float y) const {
    const float* p = camera_.projection;
    const bool perspective = p[11] != 0.0f;
    const float ndc = 1.0f - 2.0f * y / static_cast<float>(height_);
    const float up = perspective ? (ndc + p[9]) / p[5] : 0.0f;
    // World height of the view-space direction (0, up, -1).
    const float dirY = (view_[1][1] * up - view_[1][2]) / std::sqrt(up * up + 1.0f);
    // y^0.55 is all but straight in the square root of y: a short table
    // does it without pow, which is double arithmetic in many libraries.
    const float at = std::sqrt(std::min(std::max(dirY, 0.0f), 1.0f)) * static_cast<float>(kSkySteps);
    const int step = static_cast<int>(at);
    const float curve = skyCurve_[step] + (skyCurve_[step + 1] - skyCurve_[step]) * (at - static_cast<float>(step));
    return tone(dirY >= 0.0f ? glm::mix(sky_.horizon, sky_.zenith, curve)
                             : glm::mix(sky_.horizon, sky_.groundAmbient, std::min(-dirY * 3.0f, 1.0f)));
}

glm::vec3 Core::lightOn(const glm::vec3& normal, float shadow) const {
    const float ndl = std::max(glm::dot(normal, toLight_), 0.0f);
    if (!sun_) {
        const float a = lighting_.legacy_ambient;
        return glm::vec3(a + (1.0f - a) * ndl);
    }
    const float t = normal.y * 0.5f + 0.5f;
    return sky_.groundAmbient + (sky_.skyAmbient - sky_.groundAmbient) * t + sky_.lightColor * (ndl * shadow);
}

float Core::fogAmount(const glm::vec3& at) const {
    if (!fog_) return 0.0f;
    const glm::vec3 d = at - eye_;
    const float d2 = glm::dot(d, d);
    if (d2 <= fogStart_ * fogStart_) return 0.0f;
    const float f = std::min((std::sqrt(d2) - fogStart_) * fogScale_, 1.0f);
    return f * f * 0.85f;
}

Pattern Core::shade(const glm::vec3& color, const glm::vec3& light, float fog) const {
    glm::vec3 c = tone(color * light);
    if (fog > 0.0f) c += (tone(sky_.fogColor) - c) * fog;
    if (canvas_.hasOutput()) return {{packColor(c.x, c.y, c.z), 0, 0, 0}};
    return colors_.pattern(c.x, c.y, c.z);
}

bool Core::project(const glm::vec3* clips, int n, float* xs, float* ys) const {
    for (int i = 0; i < n; ++i) {
        if (clips[i].z < nearW_) return false;
        const float inverse = 1.0f / clips[i].z;
        xs[i] = halfWidth_ + clips[i].x * inverse * halfWidth_;
        ys[i] = halfHeight_ - clips[i].y * inverse * halfHeight_;
    }
    return true;
}

void Core::polygon(const glm::vec3* clips, int n, const Pattern& pattern, bool cull) {
    glm::vec3 cut[kMaxPolygon + 4];
    int count = 0;
    bool behind = false;
    for (int i = 0; i < n; ++i) behind = behind || clips[i].z < nearW_;
    if (behind) {
        for (int i = 0; i < n; ++i) {
            const glm::vec3& a = clips[i];
            const glm::vec3& b = clips[i + 1 == n ? 0 : i + 1];
            if (a.z >= nearW_) cut[count++] = a;
            if ((a.z >= nearW_) != (b.z >= nearW_)) cut[count++] = a + (b - a) * ((nearW_ - a.z) / (b.z - a.z));
        }
        if (count < 3) return;
        clips = cut;
        n = count;
    }
    float xs[kMaxPolygon + 4], ys[kMaxPolygon + 4];
    // Not project(): a point cut to the near plane may round to just behind it.
    for (int i = 0; i < n; ++i) {
        const float inverse = 1.0f / clips[i].z;
        xs[i] = halfWidth_ + clips[i].x * inverse * halfWidth_;
        ys[i] = halfHeight_ - clips[i].y * inverse * halfHeight_;
    }
    if (cull) {
        // Counter-clockwise from outside is clockwise in top-down dots.
        float area = 0.0f;
        for (int i = 1; i + 1 < n; ++i) {
            area += (xs[i] - xs[0]) * (ys[i + 1] - ys[0]) - (xs[i + 1] - xs[0]) * (ys[i] - ys[0]);
        }
        if (area >= 0.0f) return;
    }
    canvas_.fillConvex(xs, ys, n, pattern);
}

Core::Box Core::boxOf(const StrataRenderItem& item) {
    const glm::vec3 centre(item.position[0], item.position[1], item.position[2]);
    glm::vec3 half(std::fabs(item.scale[0]) * 0.5f, std::fabs(item.scale[1]) * 0.5f,
                   std::fabs(item.scale[2]) * 0.5f);
    if (item.kind == STRATA_PRIMITIVE_CYLINDER || item.kind == STRATA_PRIMITIVE_CAPSULE) half.y *= 2.0f;
    return Box{centre - half, centre + half};
}

bool Core::flat(const StrataRenderItem& item, const Box& box) {
    return item.kind == STRATA_PRIMITIVE_CUBE &&
           std::fabs(item.scale[1]) <= 0.25f * std::min(std::fabs(item.scale[0]), std::fabs(item.scale[2])) &&
           box.min.y <= 0.6f;
}

void Core::findGround() {
    hasGround_ = false;
    // The ground's height is that of the widest low flat box.
    float widest = 0.0f, covered = 0.0f;
    for (const StrataRenderItem& item : items_) {
        const Box box = boxOf(item);
        const float area = (box.max.x - box.min.x) * (box.max.z - box.min.z);
        if (flat(item, box) && area > widest) {
            widest = area;
            groundY_ = box.max.y;
            hasGround_ = true;
        }
    }
    tiles_ = Box{glm::vec3(1e30f), glm::vec3(-1e30f)};
    for (const StrataRenderItem& item : items_) {
        const Box box = boxOf(item);
        if (!hasGround_ || !flat(item, box) || box.max.y < groundY_ || box.max.y > groundY_) continue;
        covered += (box.max.x - box.min.x) * (box.max.z - box.min.z);
        tiles_.min = glm::min(tiles_.min, box.min);
        tiles_.max = glm::max(tiles_.max, box.max);
    }
    const float whole = (tiles_.max.x - tiles_.min.x) * (tiles_.max.z - tiles_.min.z);
    // Too little cover leaves holes; too much means boxes on top of each other.
    tiled_ = hasGround_ && covered > 0.999f * whole && covered < 1.001f * whole;
    floor_ = hasGround_ && eye_.y > groundY_ ? groundY_ : -1e30f;
}

// Screen bounds of the box, from its centre and half axes in clip space. They
// also say whether it is in view at all, or within margin dots of it.
bool Core::bound(Object& object, float margin) const {
    const Box& box = object.box;
    const glm::vec3 middle = (box.min + box.max) * 0.5f, half = box.max - middle;
    const glm::vec3 c = clip(middle);
    const glm::vec3 ax = glm::vec3(viewProj_[0][0], viewProj_[0][1], viewProj_[0][3]) * half.x;
    const glm::vec3 ay = glm::vec3(viewProj_[1][0], viewProj_[1][1], viewProj_[1][3]) * half.y;
    const glm::vec3 az = glm::vec3(viewProj_[2][0], viewProj_[2][1], viewProj_[2][3]) * half.z;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    int behind = 0;
    const glm::vec3 sides[4] = {c - ax - ay, c + ax - ay, c - ax + ay, c + ax + ay};
    for (int k = 0; k < 8; ++k) {
        const glm::vec3 p = k < 4 ? sides[k] - az : sides[k - 4] + az;
        if (p.z < nearW_) {
            ++behind;
            continue;
        }
        const float inverse = 1.0f / p.z;
        const float x = p.x * inverse, y = p.y * inverse;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    if (behind == 8) return false;
    const float mx = margin / halfWidth_, my = margin / halfHeight_;
    if (behind > 0) {  // crosses the eye's plane: it may cover anything
        x0 = y0 = -1e9f;
        x1 = y1 = 1e9f;
    } else if (x1 < -1.0f - mx || x0 > 1.0f + mx || y1 < -1.0f - my || y0 > 1.0f + my) {
        return false;
    }
    object.x0 = halfWidth_ + x0 * halfWidth_;
    object.x1 = halfWidth_ + x1 * halfWidth_;
    object.y0 = halfHeight_ - y1 * halfHeight_;
    object.y1 = halfHeight_ - y0 * halfHeight_;
    return true;
}

// Sorts this frame's items into the ground (low flat boxes) and the objects in
// view, each with its box and screen bounds.
void Core::collect() {
    ground_.clear();
    objects_.clear();
    // Room for every item at once, so a new view never has to grow a list.
    ground_.reserve(items_.size());
    byMinX_.reserve(items_.size());
    objects_.reserve(items_.size());
    byX_.reserve(items_.size());
    ready_.reserve(items_.size());
    edges_.reserve(items_.size() * 16);
    findGround();
    for (size_t i = 0; i < items_.size(); ++i) {
        const StrataRenderItem& item = items_[i];
        const Box box = boxOf(item);
        const bool onTheGround = isGround(item, box);
        if (made(item) && item.color[2] > 0.0f) continue;  // hidden
        if (!onTheGround && box.max.y <= floor_) continue;
        const glm::vec3 d = (box.min + box.max) * 0.5f - eye_;
        Object object;
        object.item = static_cast<uint32_t>(i);
        object.box = box;
        if (!onTheGround) object.box.min.y = std::max(box.min.y, floor_);
        object.distance = glm::dot(d, d);
        if (!bound(object, 0.0f)) continue;
        ++stats_.instances;
        if (!made(item)) ++stats_.instances_per_kind[item.kind];
        if (onTheGround) {
            ground_.push_back({object.item, box, object.distance});
            continue;
        }
        // Smaller than half a dot each way: it would not show.
        if (object.x1 - object.x0 < 0.5f && object.y1 - object.y0 < 0.5f) continue;
        objects_.push_back(object);
    }
    // Lower tops first (paths lie on the ground), then far to near.
    std::sort(ground_.begin(), ground_.end(), [this](const Ground& a, const Ground& b) {
        const int la = layerOf(items_[a.item].kind), lb = layerOf(items_[b.item].kind);
        if (la != lb) return la < lb;
        if (a.box.max.y < b.box.max.y) return true;
        if (b.box.max.y < a.box.max.y) return false;
        if (a.distance > b.distance) return true;
        if (b.distance > a.distance) return false;
        return a.item < b.item;
    });
    // For the shadows: level ground can be searched by x instead of walked.
    byMinX_.clear();
    widestGround_ = 0.0f;
    if (!ground_.empty() && !(ground_.front().box.max.y < ground_.back().box.max.y)) {
        for (size_t i = 0; i < ground_.size(); ++i) {
            byMinX_.push_back(static_cast<int>(i));
            widestGround_ = std::max(widestGround_, ground_[i].box.max.x - ground_[i].box.min.x);
        }
        std::sort(byMinX_.begin(), byMinX_.end(), [this](int a, int b) {
            const float xa = ground_[static_cast<size_t>(a)].box.min.x, xb = ground_[static_cast<size_t>(b)].box.min.x;
            return xa < xb || (!(xb < xa) && a < b);
        });
    }
}

void Core::drawGround() {
    bool discs = false;  // (night.cpp) they lie right on the terrain
    for (const Ground& g : ground_) {
        if (!discs && items_[g.item].kind != kTerrainItem) {
            drawDiscs();
            discs = true;
        }
        if (made(items_[g.item])) {
            drawPart(items_[g.item]);
        } else {
            drawCube(items_[g.item], g.box, true);
        }
    }
    if (!discs) drawDiscs();
}

// Every primitive fills an axis-aligned box. Two boxes apart along an axis are
// ordered by which side of the gap the eye is on; two that run into each other
// (a door set into a wall) by the axis they overlap least on, relatively.
int Core::compare(const Object& a, const Object& b) const {
    int axis = 0;
    float best = -1e30f;
    for (int k = 0; k < 3; ++k) {
        float gap = std::max(b.box.min[k] - a.box.max[k], a.box.min[k] - b.box.max[k]);
        // An overlap counts against the thinner box: a trunk wholly inside a
        // canopy's width runs into it far less, relatively, from below.
        if (gap < 0.0f) {
            gap /= std::max(std::min(a.box.max[k] - a.box.min[k], b.box.max[k] - b.box.min[k]), 1e-6f);
            gap -= 1e3f;  // any true gap beats any overlap
        }
        if (gap > best) {
            best = gap;
            axis = k;
        }
    }
    // What glows is most often set into or onto what it runs into (a window,
    // a lantern): of two that overlap, it is drawn over.
    if (best < -500.0f) {
        const bool glowA = unlit(items_[a.item]), glowB = unlit(items_[b.item]);
        if (glowA != glowB) return glowA ? 1 : -1;
    }
    const bool aAbove = a.box.min[axis] + a.box.max[axis] > b.box.min[axis] + b.box.max[axis];
    const float split = 0.5f * (std::max(a.box.min[axis], b.box.min[axis]) + std::min(a.box.max[axis], b.box.max[axis]));
    // An orthographic eye is infinitely far back along the view direction.
    const bool eyeAbove = camera_.projection[11] != 0.0f ? eye_[axis] > split : view_[axis][2] > 0.0f;
    return aAbove == eyeAbove ? 1 : -1;
}

void Core::sortAcross() {
    const int count = static_cast<int>(objects_.size());
    edges_.clear();
    byX_.clear();
    ready_.clear();
    for (int i = 0; i < count; ++i) byX_.push_back(i);
    std::sort(byX_.begin(), byX_.end(), [this](int a, int b) {
        const float xa = objects_[static_cast<size_t>(a)].x0, xb = objects_[static_cast<size_t>(b)].x0;
        return xa < xb || (!(xb < xa) && a < b);
    });
}

// Only objects whose screen bounds overlap need an order between them.
int Core::link(int i, float pad) {
    const int count = static_cast<int>(objects_.size());
    const int ia = byX_[static_cast<size_t>(i)];
    int j = i + 1;
    for (; j < count; ++j) {
        const int ib = byX_[static_cast<size_t>(j)];
        Object& a = objects_[static_cast<size_t>(ia)];
        Object& b = objects_[static_cast<size_t>(ib)];
        if (b.x0 >= a.x1 + pad) break;
        if (b.y0 >= a.y1 + pad || a.y0 >= b.y1 + pad) continue;
        const bool aFirst = compare(a, b) < 0;
        Object& first = aFirst ? a : b;
        const int then = aFirst ? ib : ia;
        edges_.push_back({then, first.firstEdge});
        first.firstEdge = static_cast<int>(edges_.size()) - 1;
        ++objects_[static_cast<size_t>(then)].waiting;
    }
    return j - i;
}

// Whatever nothing is waiting behind is drawn, farthest first.
void Core::startOrder() {
    const int count = static_cast<int>(objects_.size());
    for (int i = 0; i < count; ++i) {
        if (objects_[static_cast<size_t>(i)].waiting == 0) ready_.push_back(i);
    }
    std::make_heap(ready_.begin(), ready_.end(), [this](int a, int b) {
        const float da = objects_[static_cast<size_t>(a)].distance, db = objects_[static_cast<size_t>(b)].distance;
        return da < db || (!(db < da) && a > b);
    });
}

int Core::takeNext(int& left) {
    const int count = static_cast<int>(objects_.size());
    auto nearer = [this](int a, int b) {
        const float da = objects_[static_cast<size_t>(a)].distance, db = objects_[static_cast<size_t>(b)].distance;
        return da < db || (!(db < da) && a > b);
    };
    int next = -1;
    if (!ready_.empty()) {
        std::pop_heap(ready_.begin(), ready_.end(), nearer);
        next = ready_.back();
        ready_.pop_back();
    } else {  // a cycle: break it at the farthest object left
        for (int i = 0; i < count; ++i) {
            if (!objects_[static_cast<size_t>(i)].drawn && (next < 0 || nearer(next, i))) next = i;
        }
    }
    Object& object = objects_[static_cast<size_t>(next)];
    if (object.drawn) return -1;
    object.drawn = true;
    --left;
    return next;
}

void Core::release(int next) {
    auto nearer = [this](int a, int b) {
        const float da = objects_[static_cast<size_t>(a)].distance, db = objects_[static_cast<size_t>(b)].distance;
        return da < db || (!(db < da) && a > b);
    };
    for (int e = objects_[static_cast<size_t>(next)].firstEdge; e >= 0; e = edges_[static_cast<size_t>(e)].next) {
        const int to = edges_[static_cast<size_t>(e)].to;
        if (--objects_[static_cast<size_t>(to)].waiting == 0 && !objects_[static_cast<size_t>(to)].drawn) {
            ready_.push_back(to);
            std::push_heap(ready_.begin(), ready_.end(), nearer);
        }
    }
}

void Core::drawObjects() {
    const int count = static_cast<int>(objects_.size());
    sortAcross();
    for (int i = 0; i < count; ++i) link(i, 0.0f);
    startOrder();
    for (int left = count; left > 0;) {
        const int next = takeNext(left);
        if (next < 0) continue;
        Object& object = objects_[static_cast<size_t>(next)];
        drawItem(items_[object.item], object);
        release(next);
    }
}

}  // namespace strata::render::simple
