// Lamps: point lights on flat faces. What stands near one has each face lit
// for its middle, what a lamp is inside of glows, and the ground gets a pool:
// rings of flat colour, cut to the ground boxes as the sun's shadows are.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "render/simple/core.hpp"

namespace strata::render::simple {
namespace {

// The rings' outer edges, as parts of the widest one.
constexpr float kRing[Core::kPoolRings + 1] = {1.0f, 0.8f, 0.62f, 0.45f, 0.29f, 0.14f, 0.0f};
// Beyond this part of its reach a pool is too faint to show.
constexpr float kPoolReach = 0.8f;

bool samePlace(const StrataPointLight& a, const StrataPointLight& b) {
    return std::memcmp(a.position, b.position, sizeof a.position) == 0 &&
           std::memcmp(&a.range, &b.range, sizeof a.range) == 0;
}

// strata.h, StrataPointLight: the light at this part of the range, squared.
float falloff(float x2) {
    const float window = std::max(1.0f - x2 * x2, 0.0f);
    return window * window / (1.0f + 16.0f * x2);
}

}  // namespace

StrataStatus Core::setLamps(const StrataPointLight* lamps, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        const StrataPointLight& l = lamps[i];
        float sum = l.range + l.intensity;
        for (int k = 0; k < 3; ++k) sum += l.position[k] + l.color[k];
        const bool color = l.color[0] >= 0.0f && l.color[0] <= 1.0f && l.color[1] >= 0.0f && l.color[1] <= 1.0f &&
                           l.color[2] >= 0.0f && l.color[2] <= 1.0f;
        if (!std::isfinite(sum) || !(l.range > 0.0f) || !(l.intensity >= 0.0f) || !color ||
            (l.flags & ~STRATA_POINT_LIGHT_CAST_SHADOWS) != 0) {
            return refuse(STRATA_ERROR_INVALID_ARGUMENT,
                          "a point light needs a finite position, range > 0, a color in [0, 1], intensity >= 0 and "
                          "known flags");
        }
    }
    bool moved = count != lamps_.size(), changed = moved;
    for (size_t i = 0; i < count && !moved; ++i) {
        moved = !samePlace(lamps[i], lamps_[i]);
        changed = changed || moved || std::memcmp(&lamps[i], &lamps_[i], sizeof lamps[i]) != 0;
    }
    if (!changed) return STRATA_OK;
    // Lamps that move in frame after frame are carried: choosing anew what
    // they light would cost the whole scene each time.
    const bool had = !lamps_.empty();
    // (a flicker too: the day's light would otherwise be redone every frame)
    if (had) {
        lampRun_ = frameNumber_ - lampChanged_ <= 1 ? lampRun_ + 1 : 1;
        lampChanged_ = frameNumber_;
    }
    lamps_.assign(lamps, lamps + count);
    if (count == 0) {
        lampsMove_ = false;
        lampRun_ = 0;
        scene_.built.clear();
        ++scene_.light;
        return STRATA_OK;
    }
    if (lampsMove_) return STRATA_OK;  // the parts see for themselves (parts.cpp)
    if (lampRun_ >= 3) {
        lampsMove_ = true;
        moved = true;
    }
    if (moved) scene_.built.clear();  // what is lit by them is chosen when the scene is built
    ++scene_.light;
    return STRATA_OK;
}

bool Core::nearLamp(const Box& box) const {
    for (const StrataPointLight& l : lamps_) {
        const glm::vec3 at(l.position[0], l.position[1], l.position[2]);
        const glm::vec3 d = at - glm::clamp(at, box.min, box.max);
        if (glm::dot(d, d) < 0.8f * l.range * l.range) return true;
    }
    return false;
}

// How much of a lamp's light a face of something with these bounds gets.
float Core::lampOn(const StrataPointLight& l, const Box& box, const glm::vec3& middle, const glm::vec3& normal) {
    const glm::vec3 at(l.position[0], l.position[1], l.position[2]);
    if (glm::clamp(at, box.min, box.max) == at) return 1.0f;
    const glm::vec3 d = at - middle;
    const float d2 = glm::dot(d, d), facing = glm::dot(d, normal);
    if (facing <= 0.0f || d2 >= l.range * l.range) return 0.0f;
    return falloff(d2 / (l.range * l.range)) * facing / std::sqrt(d2);
}

glm::vec3 Core::lampsOn(const Box& box, const glm::vec3& middle, const glm::vec3& normal) const {
    glm::vec3 sum(0.0f);
    if (!sun_) return sum;
    for (const StrataPointLight& l : lamps_) {
        sum += glm::vec3(l.color[0], l.color[1], l.color[2]) * (l.intensity * lampOn(l, box, middle, normal));
    }
    return sum;
}

float Core::poolRadius(const StrataPointLight& lamp) const {
    const float high = lamp.position[1] - groundY_;
    if (!hasGround_ || high <= 0.0f || high >= lamp.range) return 0.0f;
    return kPoolReach * std::sqrt(lamp.range * lamp.range - high * high);
}

void Core::poolRing(const StrataPointLight& lamp, int ring, glm::vec2* outline) const {
    constexpr float c = 0.8660254f;
    constexpr float kCircle[kPoolSides][2] = {{1, 0},  {c, 0.5f},   {0.5f, c},   {0, 1},  {-0.5f, c},  {-c, 0.5f},
                                              {-1, 0}, {-c, -0.5f}, {-0.5f, -c}, {0, -1}, {0.5f, -c}, {c, -0.5f}};
    const float radius = poolRadius(lamp) * kRing[ring];
    for (int i = 0; i < kPoolSides; ++i) {
        outline[i] = glm::vec2(lamp.position[0] + radius * kCircle[i][0], lamp.position[2] + radius * kCircle[i][1]);
    }
}

// The light on the ground in one ring, taken half way across it.
glm::vec3 Core::poolLight(const StrataPointLight& lamp, int ring) const {
    const float high = lamp.position[1] - groundY_;
    const float out = poolRadius(lamp) * 0.5f * (kRing[ring] + kRing[ring + 1]);
    const float d2 = high * high + out * out;
    const float shine = lamp.intensity * falloff(d2 / (lamp.range * lamp.range)) * high / std::sqrt(d2);
    return lightOn(glm::vec3(0.0f, 1.0f, 0.0f), 1.0f) + glm::vec3(lamp.color[0], lamp.color[1], lamp.color[2]) * shine;
}

void Core::drawPools() {
    if (!sun_) return;
    for (const StrataPointLight& lamp : lamps_) {
        const float radius = poolRadius(lamp);
        if (radius <= 0.0f || lamp.intensity <= 0.0f) continue;
        for (const Ground& g : ground_) {  // in ground order, a path over the grass
            const StrataRenderItem& under = items_[g.item];
            if (made(under)) continue;
            const glm::vec3 color(under.color[0], under.color[1], under.color[2]);
            const glm::vec3 top((g.box.min.x + g.box.max.x) * 0.5f, g.box.max.y, (g.box.min.z + g.box.max.z) * 0.5f);
            for (int ring = 0; ring < kPoolRings; ++ring) {
                glm::vec2 outline[kPoolSides], piece[kMaxPolygon];
                poolRing(lamp, ring, outline);
                const glm::vec2 lo(outline[6].x, outline[9].y), hi(outline[0].x, outline[3].y);
                const int count = onGround(g.box, outline, kPoolSides, lo, hi, piece);
                if (count == 0) continue;
                glm::vec3 clips[kMaxPolygon];
                for (int i = 0; i < count; ++i) clips[i] = clip(glm::vec3(piece[i].x, g.box.max.y, piece[i].y));
                polygon(clips, count, shade(color, poolLight(lamp, ring), fogAmount(top)), false);
            }
        }
    }
}

}  // namespace strata::render::simple
