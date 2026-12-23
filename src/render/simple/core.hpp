// The simple renderer: the engine's primitives, camera, sun and sky drawn flat
// shaded on the processor into an indexed picture (fill.hpp), for machines with
// no shaders. It has no depth buffer: faces are drawn back to front, the flat
// ground boxes first, then the sun's shadows on the ground, then everything
// else in an order found from the primitives' boxes.
//
// Single-precision floats only, nothing per dot, no exceptions, no RTTI, one
// thread, and no heap use in a frame once its lists have grown to size.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "render/frustum.hpp"
#include "render/simple/fill.hpp"
#include "render/simple/retained.hpp"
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
