// The simple renderer's meshes and terrain, as flat faces of one colour each,
// cut into parts small enough to be ordered back to front and to be one object
// of a host's scene (retained.hpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "strata/strata.h"

namespace strata::render::simple {

// Items the renderer makes for itself, one a part: never submitted by a host.
constexpr int32_t kPartItem = STRATA_PRIMITIVE_KIND_COUNT;       // stands on the ground
constexpr int32_t kFlatItem = STRATA_PRIMITIVE_KIND_COUNT + 1;   // lies flat on it
constexpr int32_t kTerrainItem = STRATA_PRIMITIVE_KIND_COUNT + 2;  // is it

struct PartFace {
    uint8_t corner[4];  // counter-clockwise from outside; the fourth 255 for a triangle
    uint32_t color;     // 0xRRGGBB
    glm::vec3 normal;   // in the mesh's space
};

struct Part {
    std::vector<glm::vec3> points;  // in the mesh's space
    std::vector<PartFace> faces;
    glm::vec3 min{0.0f}, max{0.0f};
    int32_t kind = kPartItem;
};

struct SceneMeshData {
    uint32_t id = 0;  // 0: the terrain
    std::vector<Part> parts;
    glm::mat4 model{1.0f};
    bool moved = false;  // the model is not the identity
    bool visible = true, unlit = false, bothSides = false;
    uint32_t version = 1;
};

// The terrain's faces as a grid, for what lies on it (night.cpp).
struct TerrainGrid {
    glm::vec2 origin{0.0f};
    float side = 1.0f;  // of one face
    int nx = 0, nz = 0;
    std::vector<float> heights;  // (nx + 1) * (nz + 1), in the world
    std::vector<glm::vec3> colors;  // nx * nz
    float height(float x, float z) const;
    glm::vec3 color(float x, float z) const;
};

class Scenery {
public:
    // Bounds of what one part holds: what a scene's object may.
    static constexpr size_t kMostFaces = 120, kMostPoints = 200;
    // About the most faces a terrain is drawn with.
    static constexpr int kTerrainFaces = 900;

    // STRATA_OK, or why not; flags as StrataTexturedMesh's.
    StrataStatus add(const StrataMesh& mesh, uint32_t flags, uint32_t& id);
    bool remove(uint32_t id);
    void clear();
    bool transform(uint32_t id, const float* model);
    bool show(uint32_t id, bool visible);
    StrataStatus terrain(const StrataTerrainTile* tile);

    const TerrainGrid* ground() const { return grid_.nx > 1 && grid_.nz > 1 ? &grid_ : nullptr; }
    const std::vector<SceneMeshData>& meshes() const { return meshes_; }
    // Changes when a part is added or removed.
    uint32_t generation() const { return generation_; }

private:
    SceneMeshData* find(uint32_t id);

    std::vector<SceneMeshData> meshes_;  // the terrain, if any, first
    TerrainGrid grid_;
    uint32_t next_ = 1;
    uint32_t generation_ = 1;
};

}  // namespace strata::render::simple
