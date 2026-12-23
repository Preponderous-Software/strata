// The retained scene (strata.h, strata_set_scene_output): what the simple
// renderer keeps from frame to frame for a host whose chip holds the scene
// itself. The layout of the memory is the P32 graphics chip's (p32.md
// "Scenes"): a block that describes the picture, lights, an order list, screen
// triangles for the sky, and objects of world-space points and faces.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "strata/strata.h"

namespace strata::render::simple {

// The cube's corners are numbered by bits: 1 = +x, 2 = +y, 4 = +z.
inline constexpr uint8_t kCubeFaces[6][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4},
                                             {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};

// The most objects a frame's points and lines are written as.
inline constexpr uint32_t kOverlayObjects = 8;

// A lamp that reaches this far lights everything much the same wherever it is.
inline constexpr float kFarLamp = 32.0f;

// An entry of the order list as it is worked out; its place in the scene
// memory is looked up when the list is written.
struct SceneEntry {
    uint32_t item = 0;
    uint8_t shape = 0;  // 0..2 the level of detail, 3 the box
    float fog = 0.0f;
};

struct SceneItem {
    uint32_t box = 0;
    uint32_t mesh[3] = {0, 0, 0};
    // The shadow: two copies, one drawn from while the other is written.
    uint32_t shadow[2] = {0, 0};
    uint32_t shadowRoom = 0;  // bytes of one copy
    uint8_t shadowNow = 0;
    uint32_t caster = 0;  // its place among those that cast a shadow
    bool casts = false;
    bool shadowBuilt = false;
    // Near a lamp: where its own lights start, for each shape; 0 for none.
    uint32_t lamp[4] = {0, 0, 0, 0};
    glm::vec3 shadowTop{0.0f};  // where its fog is taken
    uint32_t object = 0;  // a part's, in its own space, when the chip places it
};

// A ground box, kept for the shadows: lower tops first, then by its left side.
struct SceneGround {
    glm::vec3 min{0.0f}, max{0.0f};
    uint32_t color = 0;
};

struct RetainedScene {
    StrataSceneOutput host{};
    bool on = false;
    bool places = false;  // strata_set_scene_placement

    std::vector<StrataRenderItem> built;  // the items the memory was made from
    bool known = false;                   // built is what the last frame had
    std::vector<SceneItem> items;
    int width = 0, height = 0;

    // Where things lie. Two slots of what changes every frame.
    uint32_t slot[2] = {0, 0};
    uint32_t lightsAt = 0, listAt = 0, skyAt = 0, listRoom = 0, skyRoom = 0;
    uint32_t used = 0, fixed = 0;
    // Lights: the ones all share, then the pools', then those of what is near a lamp.
    uint32_t lights = 0, poolLights = 0;
    std::vector<uint32_t> nearLamps;  // items
    std::vector<uint32_t> poolWords;  // the pools' entries
    std::vector<uint32_t> poolLamp;   // and whose each is
    bool shining = false;
    // For each light of what is near a lamp, how much of each lamp's it gets:
    // worked out once, as neither moves.
    std::vector<float> share;
    int now = 0;
    uint32_t sky = 0;  // screen triangles written this frame

    std::vector<SceneGround> ground;
    std::vector<uint32_t> levels;  // where each height of ground starts, and the end
    float widest = 0.0f;
    std::vector<SceneEntry> groundOrder, objectOrder;

    // The order being worked out, a piece a frame, for the eye as it was.
    enum class Step : uint8_t { none, bounds, sort, link, take };
    Step step = Step::none;
    size_t at = 0;
    int scan = 0;
    bool valid = false;
    glm::vec3 eye{0.0f}, jobEye{0.0f}, forward{0.0f}, jobForward{0.0f};
    glm::mat4 jobView{1.0f}, jobViewProj{1.0f};
    float lens[2] = {0.0f, 0.0f};  // the projection's, at the job's start
    std::vector<SceneEntry> nextGround, nextObjects;

    // The order list's entries as the chip reads them, two words each, written
    // into the slot in one go.
    std::vector<uint32_t> groundWords, shadowWords, objectWords;
    std::vector<uint32_t> casters;
    uint32_t nothing = 0;  // an object without faces
    size_t cursor = 0;     // whose shadow is looked at next
    bool shadowsAll = false;
    glm::vec3 sun{0.0f};   // as the frame before had it
    bool failed = false;
    // A chip that places: the shapes all placed primitives share, and the sets
    // of lamps (for parts, and for the terrain's), written in place.
    uint32_t meshObject[7] = {}, boxObject = 0;
    uint32_t sets[2] = {};
    // Items that change frame after frame: when each last did (0 never), and
    // how often since the order was started.
    std::vector<uint32_t> changedAt;
    uint32_t stale = 0;
    // Near a lamp, what is to be lit again in each slot, and the list being lit.
    std::vector<uint32_t> relight[2];
    const std::vector<uint32_t>* only = nullptr;
    // The lights of what is unlit and of the parts' faces; the points and lines.
    uint32_t white = 0, partBase = 0;
    uint32_t overlayAt[2] = {0, 0};
    uint32_t discAt[2] = {0, 0};  // the ground's discs (night.cpp)
    size_t terrainWords = 0;       // of groundWords, the terrain's
    // What the sky and the lights were worked out from, counted, and what each
    // slot holds.
    uint32_t meshes = 0;  // the ones any object uses, a bit each
    uint32_t light = 1, lit[2] = {0, 0};
    // What each slot's sky was made from: the light, how the eye looks up or
    // down, and how far down it goes.
    struct Sky {
        uint32_t light = 0;
        int rows = -1;
        float up = 0.0f, ahead = 0.0f, lens = 0.0f, shift = 0.0f;
    } skyOf[2];
};

}  // namespace strata::render::simple
