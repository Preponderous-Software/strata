// The simple renderer: the engine's primitives, camera, sun and sky drawn flat
// shaded on the processor into an indexed picture (fill.hpp), for machines with
// no shaders. It has no depth buffer: faces are drawn back to front, the flat
// ground boxes first, then the sun's shadows on the ground, then everything
// else in an order found from the primitives' boxes.
//
// Single-precision floats only, nothing per dot, no exceptions, no RTTI, one
// thread, and no heap use in a frame once its lists have grown to size.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include <glm/glm.hpp>

#include "render/frustum.hpp"
#include "render/simple/fill.hpp"
#include "render/simple/retained.hpp"
#include "render/simple/scenery.hpp"
#include "render/sun.hpp"
#include "strata/strata.h"

namespace strata::render::simple {

class Core {
public:
    static constexpr int kPoolRings = 6, kPoolSides = 12;
    Core();

    // Every call that can fail returns a status; error() then says why.
    const char* error() const { return error_; }

    // 0..16384 a side; 0 draws nothing. A new size drops the host's buffer.
    void resize(int width, int height);
    // Night scenes (night.cpp): squared shades, and on a terrain the lamps and
    // soft points become round patches of light on the ground.
    void setNight(bool night) { night_ = night; }
    bool night() const { return night_; }
    int width() const { return width_; }
    int height() const { return height_; }

    // Draw into the host's memory (4-byte aligned, stride a multiple of four
    // and at least the width, capacity at least stride * height); nullptr goes
    // back to the renderer's own buffer.
    StrataStatus setTarget(uint8_t* pixels, size_t capacity, int stride);
    // Hands every frame to the host as triangles instead of drawing it.
    void setTriangleOutput(StrataTriangleOutput output, void* user) { canvas_.setOutput(output, user); }
    // Keeps the scene in the host's memory and hands frames over as what
    // changed (retained.cpp); nullptr goes back.
    StrataStatus setSceneOutput(const StrataSceneOutput* output);
    void setScenePlacement(bool enabled);
    // The picture and its stride in bytes, width() x height() dots.
    const uint8_t* picture() const { return host_ ? host_ : own_; }
    int stride() const { return stride_; }

    StrataStatus setCamera(const StrataCamera& camera);
    StrataStatus setLighting(const StrataLighting& lighting);  // LEGACY and SUN
    StrataStatus setSunDirection(const float* toSun);
    StrataStatus setAmbient(const float* tint, const float* lift);
    StrataStatus setSunIntensity(float intensity, const float* tint);

    // Point lights, checked first; their shadow flag draws no shadows.
    StrataStatus setLamps(const StrataPointLight* lamps, size_t count);

    // Meshes and terrain (scenery.hpp); the lines and points of the frame
    // that is open, drawn over everything else (parts.cpp).
    StrataStatus addMesh(const StrataMesh& mesh, uint32_t flags, uint32_t& id);
    StrataStatus removeMesh(uint32_t id);
    void clearMeshes() { scenery_.clear(); }
    StrataStatus setMeshTransform(uint32_t id, const float* model);
    StrataStatus setMeshVisible(uint32_t id, bool visible);
    StrataStatus setTerrain(const StrataTerrainTile* tile);
    StrataStatus submitPoints(const StrataPoint* points, size_t count);
    StrataStatus submitLines(const StrataLineVertex* vertices, size_t count);

    StrataStatus beginFrame(const StrataFrameDesc& desc);
    StrataStatus submit(const StrataRenderItem* items, size_t count);
    StrataStatus endFrame();

    const StrataFrameStats& stats() const { return stats_; }  // draw_calls: polygons filled
    const FillCounts& fillCounts() const { return canvas_.counts; }
    const StrataCamera& camera() const { return camera_; }

private:
    static constexpr int kMaxPolygon = 40;
    static constexpr int kMaxMeshVertices = 80;  // the finest capsule: 8 rings of 10
    static constexpr int kSkySteps = 32;

    struct MeshVertex {
        float x, y, z, cap;  // world = centre + (x sx, (y + cap) sy, z sz)
    };
    struct MeshFace {
        uint8_t count;
        uint8_t index[8];  // counter-clockwise seen from outside
        glm::vec3 normal;
    };
    struct Mesh {
        std::vector<MeshVertex> vertices;
        std::vector<MeshFace> faces;
        std::vector<glm::vec3> light;  // this frame's light on each face
        uint32_t lightFrame = 0;
        // Which vertex each is in an object of the host's scene (the ones at
        // one place are one point there), and those points' vertices.
        std::vector<uint8_t> number, numbered;
    };
    struct Box {
        glm::vec3 min, max;
    };
    struct Object {  // a primitive to draw this frame
        uint32_t item = 0;
        Box box;
        float x0 = 0, x1 = 0, y0 = 0, y1 = 0;  // screen bounds
        float distance = 0;                    // squared, eye to centre
        int firstEdge = -1;
        int waiting = 0;  // objects that must be drawn before this one
        bool drawn = false;
    };
    struct Edge {
        int to, next;
    };
    struct Ground {
        uint32_t item = 0;
        Box box;
        float distance = 0;
        Pattern shadow{};  // its colour in shadow, worked out when first needed
        bool shadowReady = false;
    };

    StrataStatus refuse(StrataStatus status, const char* message);
    void buildMeshes();
    void prepareFrame();
    void drawSky();
    glm::vec3 skyAt(float y) const;
    void collect();
    void drawGround();
    void drawShadows();
    void drawShadow(const glm::vec2* outline, int n, const glm::vec3& shadowed);
    void drawObjects();
    // The painter's order: each object waits for those that must be drawn
    // before it among the ones whose screen bounds come within pad of its own.
    void sortAcross();
    int link(int i, float pad);  // returns the pairs looked at
    void startOrder();
    int takeNext(int& left);     // -1 when the next pop was one already taken
    void release(int next);
    static Box boxOf(const StrataRenderItem& item);
    static bool flat(const StrataRenderItem& item, const Box& box);
    bool isGround(const StrataRenderItem& item, const Box& box) const {
        if (made(item)) return item.kind != kPartItem;
        return hasGround_ && flat(item, box) && box.max.y <= groundY_ + 0.3f;
    }
    void findGround();
    // The object's screen bounds; false when nothing of it can show.
    bool bound(Object& object, float margin) const;

    // The sun's shadows.
    bool shadowsNow() const;
    bool casts(const StrataRenderItem& item) const;
    int shadowOutline(const StrataRenderItem& item, const glm::vec3* circle, glm::vec2* outline) const;
    void shadowCircle(glm::vec3* circle) const;
    // The part of the outline that lies on the box: its corners, in out.
    int onGround(const Box& box, const glm::vec2* outline, int size, const glm::vec2& lo, const glm::vec2& hi,
                 glm::vec2* out) const;

    // The lamps (lamps.cpp).
    bool nearLamp(const Box& box) const;
    static float lampOn(const StrataPointLight& lamp, const Box& box, const glm::vec3& middle,
                        const glm::vec3& normal);
    // What all of them add to it.
    glm::vec3 lampsOn(const Box& box, const glm::vec3& middle, const glm::vec3& normal) const;
    float poolRadius(const StrataPointLight& lamp) const;  // 0 for none
    void poolRing(const StrataPointLight& lamp, int ring, glm::vec2* outline) const;
    glm::vec3 poolLight(const StrataPointLight& lamp, int ring) const;
    void drawPools();
    // The middle of a mesh's face, of an item with this centre and scale.
    static glm::vec3 middleOf(const Mesh& mesh, const MeshFace& face, const glm::vec3& centre, const glm::vec3& scale);

    // Night (night.cpp).
    static constexpr int kMostDiscs = 16, kDiscSides = 16, kDiscRings = 4;
    static constexpr int kDiscPoints = 1 + kDiscSides * kDiscRings;
    static constexpr int kDiscFaces = kDiscSides / 2 + kDiscSides * (kDiscRings - 1);
    static constexpr uint32_t kDiscRoom = 8 + kDiscPoints * 12 + kDiscFaces * 12;
    struct Glow {  // a soft point that is to lie on the ground
        glm::vec3 at, color;
        float radius;
        bool haze;
    };
    struct Disc {
        glm::vec2 centre, u, v;  // the ellipse on the ground
        glm::vec3 add;           // a glow's own colour; 0 for a lamp's pool
        float reach;             // its longer half axis
        int rings, step;  // step 2: every other side
    };
    struct DiscMesh {
        int points, faces;
        glm::vec3 point[kDiscPoints];
        uint8_t corner[kDiscFaces][4];
        glm::vec3 color[kDiscFaces];  // as seen, before fog
    };
    // The colour as the picture's palette wants it: at night the palette's
    // levels are squared, so it takes square roots (products stay products).
    glm::vec3 tone(const glm::vec3& c) const {
        if (!night_) return c;
        return {std::sqrt(std::max(c.x, 0.0f)), std::sqrt(std::max(c.y, 0.0f)), std::sqrt(std::max(c.z, 0.0f))};
    }
    uint32_t tone(uint32_t rgb) const;
    void putLight(uint8_t* to, const glm::vec3& light) const {
        const glm::vec3 t = tone(light);
        std::memcpy(to, &t.x, 12);
    }
    bool discsOn() const { return night_ && sun_ && scenery_.ground() != nullptr; }
    // Weaker lamps than this light only the terrain under them, by their glow.
    static constexpr float kWeakLamp = 0.5f;
    bool lightsParts(const StrataPointLight& l) const {
        return !night_ || l.intensity >= kWeakLamp || l.range >= kFarLamp;
    }
    void buildDiscs();
    void meshDisc(const Disc& disc, DiscMesh& out) const;
    void drawDiscs();
    bool sceneDiscs(uint32_t& count, Word*& list);
    bool night_ = false;
    std::vector<Glow> glows_;
    std::vector<Disc> discs_;
    // A scene's discs as last worked out: half of them are made anew a frame.
    std::vector<DiscMesh> discMeshes_;
    std::vector<Disc> discMade_;
    std::vector<uint32_t> discWords_;
    uint32_t discWhite_ = 0;
    // Counted as each is made, and what each slot holds of them (a chip that
    // places: a copy that is there already is not made again).
    std::vector<uint32_t> discStamp_, discHeld_[2];

    // Meshes, terrain, points and lines (parts.cpp).
    struct PartRef {
        uint32_t mesh = 0, part = 0;
        uint32_t first = 0;    // its faces' lights start here among all parts'
        uint32_t version = 0;  // its mesh's, as its lights were worked out
    };
    struct OverlayFace {
        uint32_t first;  // its corners, in overlayPoints_
        uint32_t count;
        uint32_t color;  // 0xRRGGBB
    };
    static bool made(const StrataRenderItem& item) { return item.kind >= STRATA_PRIMITIVE_KIND_COUNT; }
    // What is drawn first: the terrain, what lies flat on it, the ground boxes.
    static int layerOf(int32_t kind) { return kind == kTerrainItem ? 0 : kind == kFlatItem ? 1 : 2; }
    void syncParts();
    const SceneMeshData& meshOf(const PartRef& ref) const { return scenery_.meshes()[ref.mesh]; }
    const Part& partOf(const PartRef& ref) const { return scenery_.meshes()[ref.mesh].parts[ref.part]; }
    const PartRef& refOf(const StrataRenderItem& item) const { return parts_[static_cast<size_t>(item.color[0])]; }
    bool unlit(const StrataRenderItem& item) const { return made(item) && meshOf(refOf(item)).unlit; }
    // The part's points in the world.
    void placePart(const PartRef& ref, glm::vec3* out) const;
    // The light on each of its faces, from the sun, the sky and the lamps.
    void lightPart(const PartRef& ref, const glm::vec3* points, glm::vec3* out) const;
    void drawPart(const StrataRenderItem& item);
    void buildOverlay();
    void drawOverlay();
    bool sceneShapePart(uint32_t index);
    void sceneParts();
    bool sceneOverlay(uint32_t& count, Word* list);

    Scenery scenery_;
    std::vector<PartRef> parts_;
    uint32_t partsFrom_ = 0;  // the scenery's generation parts_ was made from
    uint32_t itemsFrom_ = 0;  // and the one the parts' items were made from
    size_t users_ = 0;        // items_ that the host submitted; the parts follow
    std::vector<StrataPoint> points_;
    std::vector<StrataLineVertex> lines_;
    std::vector<OverlayFace> overlay_;
    std::vector<glm::vec3> overlayPoints_;
    // Lamps that move from frame to frame: then only meshes and terrain are lit
    // by them in a host's scene, a few parts a frame.
    bool lampsMove_ = false;
    uint32_t lampChanged_ = 0, lampRun_ = 0;  // the frame a lamp last changed in, and how many in a row
    std::vector<StrataPointLight> shown_;  // the lamps as the parts were lit
    std::vector<glm::vec3> partLight_;
    std::vector<uint8_t> partDirty_;
    std::vector<uint32_t> partStamp_, slotStamp_[2];
    std::vector<glm::vec3> partScratch_, laneScratch_[2];
    std::vector<uint32_t> laneList_;  // what both lanes are working through
    uint32_t partSky_ = 0;  // scene_.light as they were lit
    size_t partNext_ = 0;

    // The retained scene (retained.cpp).
    StrataStatus sceneFrame();
    static bool sceneSame(const StrataRenderItem& a, const StrataRenderItem& b) {
        static_assert(sizeof(StrataRenderItem) == 44);
        const Word* x = reinterpret_cast<const Word*>(&a);
        const Word* y = reinterpret_cast<const Word*>(&b);
        return ((x[0] ^ y[0]) | (x[1] ^ y[1]) | (x[2] ^ y[2]) | (x[3] ^ y[3]) | (x[4] ^ y[4]) | (x[5] ^ y[5]) |
                (x[6] ^ y[6]) | (x[7] ^ y[7]) | (x[8] ^ y[8]) | (x[9] ^ y[9]) | (x[10] ^ y[10])) == 0;
    }
    bool sceneLayout();
    bool sceneRebuild();
    bool sceneChanges();
    uint32_t sceneAlloc(uint32_t bytes);
    bool sceneShape(uint32_t index, int shape);
    // For a chip that places: a primitive that moves as a placement of a shape
    // all share, what a lamp lights of it, and the sets of lamps.
    bool scenePlace(uint32_t index, int shape);
    void sceneShapeLamps(uint32_t index, int shape);
    void scenePlacement(uint32_t at, uint32_t object, uint32_t flags, uint32_t tint, uint32_t light,
                        const float* matrix);
    void sceneSets();
    void sceneLights();
    // The mesh of an item's level of detail and its number among all; null for its box.
    const Mesh* sceneMesh(const StrataRenderItem& item, int shape, int& which) const;
    void sceneLampRoom();
    void sceneLampShare(uint32_t index, int shape);
    void sceneLampLights();
    bool scenePools();
    void sceneSky();
    int skyRows() const;  // down to here the sky may show
    void sceneOrder();
    void sceneOrderStep(int budget);
    bool sceneShadow(uint32_t index, const glm::vec3* circle);
    void sceneShadows();
    void sceneShadowEntry(uint32_t index);
    void scenePack();
    void sceneWrite();
    void drawItem(const StrataRenderItem& item, const Object& object);
    void drawCube(const StrataRenderItem& item, const Box& box, bool ground);
    void drawMesh(const StrataRenderItem& item, Mesh& mesh);
    int compare(const Object& a, const Object& b) const;  // -1: a is behind b
    glm::vec3 lightOn(const glm::vec3& normal, float shadow) const;
    float fogAmount(const glm::vec3& at) const;
    Pattern shade(const glm::vec3& color, const glm::vec3& light, float fog) const;
    // (clip x, clip y, clip w)
    glm::vec3 clip(const glm::vec3& w) const {
        const glm::mat4& m = viewProj_;
        return {m[0][0] * w.x + m[1][0] * w.y + m[2][0] * w.z + m[3][0],
                m[0][1] * w.x + m[1][1] * w.y + m[2][1] * w.z + m[3][1],
                m[0][3] * w.x + m[1][3] * w.y + m[2][3] * w.z + m[3][3]};
    }
    // Screen positions of n clip-space points; false if any is behind the near
    // plane (polygon() then has to clip the faces).
    bool project(const glm::vec3* clips, int n, float* xs, float* ys) const;
    // Clips to the near plane, projects and fills. cull drops faces seen from
    // behind.
    void polygon(const glm::vec3* clips, int n, const Pattern& pattern, bool cull);

    ColorTables colors_;
    Canvas canvas_;
    int width_ = 0, height_ = 0, stride_ = 0;
    std::vector<uint32_t> ownWords_;  // keeps own_ aligned
    uint8_t* own_ = nullptr;
    uint8_t* host_ = nullptr;

    StrataCamera camera_{};
    StrataLighting lighting_{};
    bool hasSunDirection_ = false;
    glm::vec3 sunDirection_{0, 1, 0};
    LightLevels levels_{};
    std::vector<StrataPointLight> lamps_;
    StrataFrameDesc frame_{};
    bool frameOpen_ = false;
    StrataFrameStats stats_{};
    const char* error_ = "";

    // This frame.
    uint32_t frameNumber_ = 0;
    SkyState sky_{};
    glm::mat4 view_{1.0f}, viewProj_{1.0f};
    glm::vec3 eye_{0.0f};
    glm::vec3 toLight_{0, 1, 0};
    bool sun_ = false, fog_ = false;
    float fogStart_ = 0.0f, fogScale_ = 0.0f;
    Frustum frustum_;
    float groundY_ = 0.0f;
    bool hasGround_ = false;
    // When the boxes at ground height tile one rectangle, their inner sides
    // are under their neighbours and are not drawn.
    bool tiled_ = false;
    Box tiles_{};
    float halfWidth_ = 0.0f, halfHeight_ = 0.0f, nearW_ = 0.0f;
    glm::vec3 axisLight_[6]{};           // on -x +x -y +y -z +z
    float skyCurve_[kSkySteps + 2] = {};  // s^1.1: the sky's y^0.55 at y = s^2
    std::vector<int> byMinX_;            // ground boxes, when all are level
    float widestGround_ = 0.0f;
    // Nothing of an object is drawn below this: with no depth buffer the buried
    // part of a trunk or a rock would show through the ground.
    float floor_ = -1e30f;

    Mesh cylinder_, capsule_[3], sphere_[3];
    uint32_t meshLights_[8] = {};  // in a scene: where the lights of each start, and their end
    // Kept from frame to frame: an item that is the one already there is not
    // taken again.
    std::vector<StrataRenderItem> items_;
    size_t submitted_ = 0;
    bool itemsChanged_ = true;
    bool handedOver_ = false;  // submit was called in this frame
    // What the sky was last worked out from.
    StrataLighting skyFrom_{};
    LightLevels skyLevels_{};
    glm::vec3 skySun_{0.0f};
    bool skyKnown_ = false;
    std::vector<Ground> ground_;
    std::vector<Object> objects_;
    std::vector<Edge> edges_;
    std::vector<int> byX_, ready_;
    RetainedScene scene_;
};

}  // namespace strata::render::simple
