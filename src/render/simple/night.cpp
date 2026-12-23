// Night scenes. The palette's levels are squared and everything is handed over
// as square roots (Core::tone). On a terrain, lamps and soft points become
// discs of flat faces lying on the ground, under everything that stands on it:
// a lamp's pool, and behind a glowing thing a patch where the eye's line
// through it meets the ground. Each face takes the light of every lamp and the
// colour of every glow at its own middle, so discs that cross agree.
#include <algorithm>
#include <cmath>
#include <cstring>

#include <glm/gtc/type_ptr.hpp>

#include "render/simple/core.hpp"

#include "render/simple/parallel.hpp"

namespace strata::render::simple {
namespace {

constexpr float kRound[16][2] = {{1, 0},           {0.924f, 0.383f},   {0.707f, 0.707f},   {0.383f, 0.924f},
                                 {0, 1},           {-0.383f, 0.924f},  {-0.707f, 0.707f},  {-0.924f, 0.383f},
                                 {-1, 0},          {-0.924f, -0.383f}, {-0.707f, -0.707f}, {-0.383f, -0.924f},
                                 {0, -1},          {0.383f, -0.924f},  {0.707f, -0.707f},  {0.924f, -0.383f}};
// The rings' outer edges as parts of the whole, by how many there are.
constexpr float kRings[5][4] = {{1}, {1}, {0.55f, 1}, {0.3f, 0.62f, 1}, {0.2f, 0.42f, 0.68f, 1}};
// A lamp whose light on the ground below it is less than this has no pool.
constexpr float kFaintPool = 0.25f;
// How much of a glow's colour lies on the ground, and of haze's.
constexpr float kGlowShare = 0.28f, kHazeShare = 0.6f;

float falloff(float x2) {  // strata.h, StrataPointLight
    const float window = std::max(1.0f - x2 * x2, 0.0f);
    return window * window / (1.0f + 16.0f * x2);
}

}  // namespace

uint32_t Core::tone(uint32_t rgb) const {
    if (!night_) return rgb;
    constexpr float k = 1.0f / 255.0f;
    const glm::vec3 t = tone(glm::vec3(static_cast<float>(rgb >> 16 & 255u) * k, static_cast<float>(rgb >> 8 & 255u) * k,
                                       static_cast<float>(rgb & 255u) * k));
    return packColor(t.x, t.y, t.z);
}

void Core::buildDiscs() {
    discs_.clear();
    if (!discsOn()) return;
    const TerrainGrid& ground = *scenery_.ground();
    const glm::vec3 right(view_[0][0], view_[1][0], view_[2][0]), up(view_[0][1], view_[1][1], view_[2][1]);
    // Keeps the disc if any of it can show.
    auto add = [&](const Disc& disc) {
        if (static_cast<int>(discs_.size()) >= kMostDiscs) return false;
        const glm::vec3 at(disc.centre.x, ground.height(disc.centre.x, disc.centre.y), disc.centre.y);
        const glm::vec3 c = clip(at);
        const float x = disc.reach * std::fabs(camera_.projection[0]), y = disc.reach * std::fabs(camera_.projection[5]);
        if (std::fabs(c.x) - x > c.z + disc.reach || std::fabs(c.y) - y > c.z + disc.reach) return false;
        discs_.push_back(disc);
        return true;
    };

    // The pools, the strongest first.
    std::pair<float, Disc> pools[STRATA_MAX_POINT_LIGHTS];
    int n = 0;
    for (const StrataPointLight& l : lamps_) {
        if (l.range >= kFarLamp) continue;
        const float high = l.position[1] - ground.height(l.position[0], l.position[2]);
        if (high <= 0.0f || high >= l.range) continue;
        if (l.intensity * falloff(high * high / (l.range * l.range)) < kFaintPool) continue;
        const float radius = std::min(0.8f * std::sqrt(l.range * l.range - high * high), 0.55f * l.range);
        pools[n++] = {l.intensity * l.range, Disc{{l.position[0], l.position[2]}, {radius, 0.0f}, {0.0f, radius},
                                                  glm::vec3(0.0f), radius, radius > 4.0f ? 4 : 2,
                                                  radius > 4.0f ? 1 : 2}};
    }
    std::sort(pools, pools + n, [](const auto& a, const auto& b) { return a.first > b.first; });
    for (int i = 0; i < n; ++i) add(pools[i].second);

    // Behind what glows: where the eye's lines meet the ground. Small ones,
    // then haze, which is thinned to what covers it.
    for (const bool haze : {false, true}) {
        const size_t from = discs_.size();
        for (const Glow& g : glows_) {
            if (g.haze != haze) continue;
            const float floor = ground.height(g.at.x, g.at.z);
            const float high = eye_.y - floor;
            auto onGround = [&](const glm::vec3& p) {
                const float down = std::max(eye_.y - p.y, 0.25f * high);
                const glm::vec3 hit = eye_ + (p - eye_) * (high / down);
                return glm::vec2(hit.x, hit.z);
            };
            if (!(high > 0.0f) || !(eye_.y > g.at.y)) continue;
            const glm::vec2 centre = onGround(g.at);
            const glm::vec2 u = onGround(g.at + right * g.radius) - centre, v = onGround(g.at + up * g.radius) - centre;
            const float reach = std::sqrt(std::max(glm::dot(u, u), glm::dot(v, v)));
            bool covered = false;
            for (size_t i = from; haze && i < discs_.size() && !covered; ++i) {
                const glm::vec2 d = discs_[i].centre - centre;
                covered = glm::dot(d, d) < 0.6f * discs_[i].reach * discs_[i].reach;
            }
            if (covered || !(reach > 0.01f)) continue;
            add({centre, u, v, g.color * (haze ? kHazeShare : kGlowShare), reach, reach > 2.0f ? 3 : 2, reach > 2.0f ? 1 : 2});
        }
    }
}

void Core::meshDisc(const Disc& disc, DiscMesh& out) const {
    const TerrainGrid& ground = *scenery_.ground();
    // a glow's small disc is flat, at its middle's height
    const float level = ground.height(disc.centre.x, disc.centre.y);
    const bool follow = disc.add.x + disc.add.y + disc.add.z <= 0.0f;
    auto put = [&](const glm::vec2& p) {
        out.point[out.points++] = {p.x, (follow ? ground.height(p.x, p.y) : level) + 0.02f, p.y};
    };
    const int sides = kDiscSides / disc.step;
    out.points = out.faces = 0;
    put(disc.centre);
    for (int r = 0; r < disc.rings; ++r) {
        const float out1 = kRings[disc.rings][r];
        for (int s = 0; s < kDiscSides; s += disc.step) {
            put(disc.centre + (disc.u * kRound[s][0] + disc.v * kRound[s][1]) * out1);
        }
    }
    // What can reach the disc.
    int lamps[STRATA_MAX_POINT_LIGHTS], far[STRATA_MAX_POINT_LIGHTS], glows[kMostDiscs];
    int lampCount = 0, farCount = 0, glowCount = 0;
    for (size_t i = 0; i < lamps_.size(); ++i) {
        const StrataPointLight& l = lamps_[i];
        if (l.range >= kFarLamp) {
            far[farCount++] = static_cast<int>(i);
            continue;
        }
        if (l.intensity < kWeakLamp) continue;  // its glow shows it
        const glm::vec2 d = glm::vec2(l.position[0], l.position[2]) - disc.centre;
        const float near = 0.7f * l.range + disc.reach;
        if (glm::dot(d, d) < near * near) lamps[lampCount++] = static_cast<int>(i);
    }
    for (size_t i = 0; i < discs_.size(); ++i) {
        const Disc& g = discs_[i];
        const glm::vec2 d = g.centre - disc.centre;
        const float near = g.reach + disc.reach;
        if (g.add.x + g.add.y + g.add.z > 0.0f && glm::dot(d, d) < near * near) glows[glowCount++] = static_cast<int>(i);
    }
    const glm::vec3 base = lightOn(glm::vec3(0.0f, 1.0f, 0.0f), 1.0f);
    // The lamps' light is taken once for each ring of a small disc and once for
    // each quarter of it on a wide one; the ground's colour once for a glow,
    // and at every face of a pool.
    const int quarters = disc.step == 1 ? 4 : 1;
    glm::vec3 lit[kDiscRings][4];
    float strength[kDiscRings][4];
    for (int r = 0; r < disc.rings; ++r) {
        const float at = 0.5f * ((r > 0 ? kRings[disc.rings][r - 1] : 0.0f) + kRings[disc.rings][r]);
        for (int q = 0; q < quarters; ++q) {
            const float* way = kRound[4 * q + 2];
            const glm::vec2 p = quarters == 4 ? disc.centre + (disc.u * way[0] + disc.v * way[1]) * at : disc.centre;
            const glm::vec3 middle(p.x, level, p.y);
            // What a lamp gives a point, as on flat ground facing up.
            auto shine = [&](int i) {
                const StrataPointLight& l = lamps_[static_cast<size_t>(i)];
                const float x = l.position[0] - middle.x, y = l.position[1] - middle.y, z = l.position[2] - middle.z;
                const float d2 = x * x + y * y + z * z, range2 = l.range * l.range;
                if (d2 >= range2 || y <= 0.0f) return glm::vec3(0.0f);
                return glm::vec3(l.color[0], l.color[1], l.color[2]) *
                       (l.intensity * falloff(d2 / range2) * y / std::sqrt(d2));
            };
            glm::vec3 fill(0.0f), near(0.0f);
            for (int k = 0; k < farCount; ++k) fill += shine(far[k]);
            for (int k = 0; k < lampCount; ++k) near += shine(lamps[k]);
            // levelled off as on the parts (parts.cpp)
            strength[r][q] = std::max(near.x, std::max(near.y, near.z));
            // (the sky's blue gives way to the lamp, or the two add up to grey)
            lit[r][q] = (base + fill) * (1.0f / (1.0f + 2.5f * strength[r][q])) +
                        near * (1.0f / (1.0f + 0.15f * strength[r][q]));
        }
    }
    const glm::vec3 flat = ground.color(disc.centre.x, disc.centre.y);
    // each glow's axes, divided by their lengths squared
    glm::vec2 glowU[kMostDiscs], glowV[kMostDiscs];
    for (int k = 0; k < glowCount; ++k) {
        const Disc& g = discs_[static_cast<size_t>(glows[k])];
        glowU[k] = g.u * (1.0f / glm::dot(g.u, g.u));
        glowV[k] = g.v * (1.0f / glm::dot(g.v, g.v));
    }
    auto face = [&](int a, int b, int c, int d, int ring, int side) {
        uint8_t* corner = out.corner[out.faces];
        corner[0] = static_cast<uint8_t>(a);
        corner[1] = static_cast<uint8_t>(b);
        corner[2] = static_cast<uint8_t>(c);
        corner[3] = static_cast<uint8_t>(d);
        const float x = (out.point[a].x + out.point[c].x) * 0.5f, z = (out.point[a].z + out.point[c].z) * 0.5f;
        const int q = quarters == 4 ? side * 4 / sides : 0;
        // Under a strong lamp the ground takes the lamp's colour more than its
        // own: a warm pool, not a patchwork of tinted squares.
        glm::vec3 under = follow ? ground.color(x, z) : flat;
        const float grey = 0.3f * under.x + 0.55f * under.y + 0.15f * under.z;
        under += (glm::vec3(grey) - under) * std::min(1.2f * strength[ring][q], 0.9f);
        glm::vec3 color = under * lit[ring][q];
        for (int k = 0; k < glowCount; ++k) {
            const int g = glows[k];
            const glm::vec2 from = glm::vec2(x, z) - discs_[static_cast<size_t>(g)].centre;
            const float a2 = from.x * glowU[k].x + from.y * glowU[k].y, b2 = from.x * glowV[k].x + from.y * glowV[k].y;
            const float left = 1.0f - (a2 * a2 + b2 * b2);
            if (left > 0.0f) {
                // a cold halo gives way to a warm lamp, or they mix to mud
                const glm::vec3& add = discs_[static_cast<size_t>(g)].add;
                color += add * (add.z > add.x ? left / (1.0f + 5.0f * strength[ring][q]) : left);
            }
        }
        out.color[out.faces++] = color;
    };
    for (int s = 0; s < sides; s += 2) face(0, 1 + s, 2 + s, 1 + (s + 2) % sides, 0, s);
    for (int r = 1; r < disc.rings; ++r) {
        const int in = 1 + (r - 1) * sides, to = in + sides;
        for (int s = 0; s < sides; ++s) {
            const int next = (s + 1) % sides;
            face(in + s, to + s, to + next, in + next, r, s);
        }
    }
}

void Core::drawDiscs() {
    DiscMesh mesh;
    for (const Disc& disc : discs_) {
        meshDisc(disc, mesh);
        const float fog = fogAmount(mesh.point[0]);
        for (int f = 0; f < mesh.faces; ++f) {
            glm::vec3 clips[4];
            for (int i = 0; i < 4; ++i) clips[i] = clip(mesh.point[mesh.corner[f][i]]);
            polygon(clips, 4, shade(mesh.color[f], glm::vec3(1.0f), fog), false);
        }
    }
}

// The same discs as objects of the host's scene, their fog in their colours.
bool Core::sceneDiscs(uint32_t& count, Word*& list) {
    RetainedScene& s = scene_;
    discMeshes_.resize(kMostDiscs);
    discMade_.resize(kMostDiscs, Disc{});
    discWords_.resize(kMostDiscs * kDiscFaces * 3);
    // a scene laid out anew numbers its lights anew
    if (discWhite_ != s.white) {
        discWhite_ = s.white;
        std::fill(discMade_.begin(), discMade_.end(), Disc{});
        discHeld_[0].clear();
        discHeld_[1].clear();
    }
    discStamp_.resize(kMostDiscs, 1);
    discHeld_[0].resize(kMostDiscs, 0);
    discHeld_[1].resize(kMostDiscs, 0);
    // With a chip that places, discs are what is left to the processor: each is
    // then made half as often, all but the first (the strongest lamp's pool).
    const uint32_t every = s.places ? 2u : 1u;
    const glm::vec3 haze = tone(sky_.fogColor);
    const size_t listed = std::min(discs_.size(), static_cast<size_t>(s.listRoom - std::min(count, s.listRoom)));
    if (listed != 0 && s.discAt[s.now] == 0) {
        s.discAt[s.now] = sceneAlloc(kMostDiscs * kDiscRoom);
        if (s.discAt[s.now] == 0) return false;
    }
    // Its mesh of the frame before still serves where a disc has hardly moved.
    laneList_.clear();
    for (size_t k = 0; k < listed; ++k) {
        const glm::vec2 moved = discs_[k].centre - discMade_[k].centre;
        if ((k + frameNumber_) % (k == 0 ? 2u : 3u * every) == 0 || discMade_[k].rings != discs_[k].rings ||
            discMade_[k].step != discs_[k].step || glm::dot(moved, moved) > 0.6f) {
            laneList_.push_back(static_cast<uint32_t>(k));
            ++discStamp_[k];
        }
    }
    inLanes([this, &s, &haze](int lane) {
        for (size_t i = static_cast<size_t>(lane); i < laneList_.size(); i += kLanes) {
            const size_t k = laneList_[i];
            DiscMesh& mesh = discMeshes_[k];
            meshDisc(discs_[k], mesh);
            discMade_[k] = discs_[k];
            // its faces as the chip reads them, ready to be copied
            const float fog = fogAmount(mesh.point[0]);
            Word* word = &discWords_[k * kDiscFaces * 3];
            for (int f = 0; f < mesh.faces; ++f, word += 3) {
                glm::vec3 c = tone(mesh.color[f]);
                if (fog > 0.0f) c += (haze - c) * fog;
                std::memcpy(word, mesh.corner[f], 4);
                word[1] = packColor(c.x, c.y, c.z);
                word[2] = s.white;
            }
        }
    });
    for (size_t k = 0; k < listed; ++k) {
        const uint32_t at = s.discAt[s.now] + static_cast<uint32_t>(k) * kDiscRoom;
        uint8_t* to = static_cast<uint8_t*>(s.host.memory) + at;
        list[0] = at;
        list[1] = 0;
        list += 2;
        ++count;
        if (s.places && discHeld_[s.now][k] == discStamp_[k]) continue;
        discHeld_[s.now][k] = discStamp_[k];
        const DiscMesh& mesh = discMeshes_[k];
        const uint32_t head[2] = {static_cast<uint32_t>(mesh.points) | static_cast<uint32_t>(mesh.faces) << 16, 1u};
        std::memcpy(to, head, 8);
        std::memcpy(to + 8, mesh.point, static_cast<size_t>(mesh.points) * 12);
        std::memcpy(to + 8 + mesh.points * 12, &discWords_[k * kDiscFaces * 3], static_cast<size_t>(mesh.faces) * 12);
    }
    return true;
}

}  // namespace strata::render::simple
