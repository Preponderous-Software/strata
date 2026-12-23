// strata.hpp -- Strata's C++ API.
//
// This is the engine's real interface; the C ABI in strata.h is a thin shim
// over it. A C++ game (the colony sim) links the static library target
// `strata::static` and uses this header directly. The shared library exports
// only the C ABI.
//
// Data types are the C ABI's plain structs, so there is one definition of a
// render item, a camera or a lighting setup, not two that can drift.
//
// Copyright (c) 2026 Daniel McCoy Stephenson. MIT licence; see LICENSE.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "strata/strata.h"

namespace strata {

// Thrown by every Engine member that can fail.
class Error : public std::runtime_error {
public:
    Error(StrataStatus status, const std::string& message) : std::runtime_error(message), status_(status) {}
    StrataStatus status() const { return status_; }

private:
    StrataStatus status_;
};

struct EngineDesc {
    int32_t surface = STRATA_SURFACE_WINDOW;
    int32_t width = 1280;
    int32_t height = 720;
    uint32_t flags = 0;
    std::string title = "Strata";
    StrataGetProcAddressFn getProcAddress = nullptr;  // host context only
    void* getProcAddressUser = nullptr;
};

class Engine {
public:
    // Creates the surface (window, headless context or the host's context),
    // loads GL 4.5 core and builds the renderer. Throws strata::Error.
    static std::unique_ptr<Engine> create(const EngineDesc& desc);
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    const std::string& gpuDescription() const;

    // Platform events first, then injected ones (pushEvent, the drive
    // channel). A stepped, driven engine waits here at the start of a frame.
    bool pollEvent(StrataEvent& out);
    // ABI 1.12. Queues a copy of an event for pollEvent, on any surface.
    // Throws INVALID_ARGUMENT for a type outside STRATA_EVENT_*, and
    // INVALID_STATE when 4096 events are already queued.
    void pushEvent(const StrataEvent& event);
    // ABI 1.12. Seconds to advance this frame: since the previous call on a
    // monotonic clock (0 the first time), or the step a driver granted when
    // the engine is driven with a stepped clock. Call once a frame.
    double frameSeconds();
    // ABI 1.12. True if a harness drove this engine (STRATA_DRIVE, see
    // docs/DRIVE.md). Stays true after it disconnects. Games use it to keep
    // a driven run away from the player's saves.
    bool driven() const;
    void drawableSize(int32_t& width, int32_t& height) const;
    void resize(int32_t width, int32_t height);

    // ABI 1.28. See strata_supports and "the simple renderer" in strata.h. The
    // last four throw UNSUPPORTED under OpenGL.
    bool supports(int32_t feature) const;
    void setIndexedTarget(uint8_t* pixels, size_t capacityBytes, int32_t strideBytes);
    void setTriangleOutput(StrataTriangleOutput output, void* user);
    void setSceneOutput(const StrataSceneOutput* output);
    void setScenePlacement(bool enabled);
    void indexedPicture(const uint8_t** pixels, int32_t* width, int32_t* height, int32_t* strideBytes);
    void indexedPalette(uint8_t rgb[768]) const;
    void rasterCounts(uint32_t counts[4]) const;

    void setCamera(const StrataCamera& camera);
    void setLighting(const StrataLighting& lighting);
    // ABI 1.6. Places the sun (a vector towards it, world space); nullptr goes
    // back to the lighting's time_of_day and latitude_degrees.
    void setSunDirection(const float* toSun);
    // ABI 1.16. See strata_set_ambient and strata_set_sun_intensity.
    void setAmbient(const float* tint, const float* lift);
    void setSunIntensity(float intensity, const float* tint);
    // Replaces the point lights (copied). count 0 removes them; at most
    // STRATA_MAX_POINT_LIGHTS. Validates every light before changing any.
    void setPointLights(const StrataPointLight* lights, size_t count);
    // ABI 1.20. Replaces the spot lights (copied), as setPointLights does;
    // at most STRATA_MAX_SPOT_LIGHTS, and shadow casters of both lists
    // together at most STRATA_MAX_SHADOWED_POINT_LIGHTS.
    void setSpotLights(const StrataSpotLight* lights, size_t count);
    // ABI 1.20. Exposure, tonemap and sRGB encode of the lit scene; see
    // strata_set_color_output.
    void setColorOutput(uint32_t flags, float exposure);
    // ABI 1.27. Bloom, SSAO and vignette; see strata_set_post_fx. nullptr: all off.
    void setPostFx(const StrataPostFx* fx);
    // ABI 1.21. STRATA_LIGHT_CULLING_*; see strata_set_light_culling.
    void setLightCulling(int32_t mode);
    // ABI 1.24. STRATA_OVERLAY_ORDER_*; see strata_set_overlay_order.
    void setOverlayOrder(int32_t order);
    // ABI 1.26; see strata_set_host_target and strata_set_near_clip_ring.
    void setHostTarget(uint32_t framebuffer, int32_t width, int32_t height, int32_t depthConvention);
    void setNearClipRing(float radius);
    // ABI 1.21. The light culling's numbers for the most recent end_frame.
    const StrataLightStats& lightStats() const;
    // Replaces the terrain tile (copied into a mesh); nullptr removes it.
    void setTerrain(const StrataTerrainTile* tile);
    // Adds a static mesh (copied); returns its id, never 0. Validates first;
    // at most STRATA_MAX_MESHES.
    uint32_t addMesh(const StrataMesh& mesh);
    // Removes one mesh; throws INVALID_ARGUMENT for an unknown id.
    void removeMesh(uint32_t id);
    void clearMeshes();
    // ABI 1.7. Textures (RGBA8, copied; STRATA_TEXTURE_* flags), textured
    // meshes and per-mesh model matrices (16 floats, column-major; nullptr
    // restores the identity).
    uint32_t createTextureRgba8(int32_t width, int32_t height, const uint8_t* rgba, uint32_t flags);
    void destroyTexture(uint32_t id);
    uint32_t addTexturedMesh(const StrataTexturedMesh& mesh);
    void setMeshTransform(uint32_t id, const float* model);
    // ABI 1.19. Hides a mesh (skipped when drawing, casting shadows and
    // picking) or shows it again, keeping its GPU buffers.
    void setMeshVisible(uint32_t id, bool visible);
    // ABI 1.20. A mesh's material (copied; nullptr restores the default):
    // alpha cutout, emission, normal map, two-sided faces.
    void setMeshMaterial(uint32_t id, const StrataMaterial* material);
    // ABI 1.22. One mesh drawn once per instance (see strata_add_instanced_mesh
    // and strata_set_mesh_instances). Validates first; throws INVALID_ARGUMENT.
    uint32_t addInstancedMesh(const StrataTexturedMesh& mesh, uint32_t maxInstances);
    void setMeshInstances(uint32_t id, const StrataMeshInstance* instances, uint32_t count);
    // ABI 1.8. Replaces a width x height rectangle at (x, y) of a texture
    // (RGBA8, rows top to bottom, copied); rebuilds its mip chain if it has
    // one. Throws INVALID_ARGUMENT for an unknown id or a rectangle outside
    // the texture, and then changes nothing.
    void updateTextureRgba8(uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, const uint8_t* rgba);
    // ABI 1.8. The nearest static mesh triangle along a ray (world space;
    // direction finite and non-zero, normalised here; maxDistance > 0), both
    // faces counting. mesh_id is 0 when nothing is hit. See
    // strata_raycast_meshes for the memory this costs.
    StrataRayHit raycastMeshes(const float origin[3], const float direction[3], float maxDistance) const;
    // ABI 1.8. Hides and captures the cursor so mouse motion arrives as dx/dy
    // only (first-person look). Window surface only: throws UNSUPPORTED on
    // headless and host-context surfaces, unless the engine is driven
    // (ABI 1.12), when injected motion becomes relative instead.
    void setRelativeMouseMode(bool enabled);
    // ABI 1.17. Borderless desktop fullscreen, or back to a window. Window
    // surface only: throws UNSUPPORTED on headless and host-context surfaces.
    void setFullscreen(bool enabled);
    bool isFullscreen() const;

    void beginFrame(const StrataFrameDesc& desc);
    void submitPrimitives(const StrataRenderItem* items, size_t count);
    // Overlays (ABI 1.5): unlit lines, points and screen text for this frame.
    void submitLines(const StrataLineVertex* vertices, size_t count);
    void submitPoints(const StrataPoint* points, size_t count);
    void submitText(const StrataText* texts, size_t count);
    // ABI 1.11: lines with STRATA_LINES_* flags, and filled screen rectangles.
    void submitLines(const StrataLineVertex* vertices, size_t count, uint32_t flags);
    void submitRects(const StrataRect* rects, size_t count);
    // ABI 1.13: wide lines with STRATA_LINES_ON_TOP / STRATA_LINES_ROUND_CAPS.
    void submitWideLines(const StrataWideLineVertex* vertices, size_t count, uint32_t flags);
    // ABI 1.14: text anchored at world positions (count x 3 floats), projected
    // at endFrame; see strata_submit_world_text.
    void submitWorldText(const StrataText* texts, const float* anchors, size_t count);
    // ABI 1.14: a world point with the current camera onto the drawable as it
    // is now. Returns whether it is in front; see strata_project_point.
    bool projectPoint(const float world[3], float outPixels[2], float* outDepth) const;
    void endFrame();
    void present();

    const StrataFrameStats& frameStats() const;

    // RGBA8, top row first.
    void readPixels(std::vector<uint8_t>& rgba, int32_t& width, int32_t& height);
    // ABI 1.9. The last frame's depth: planar distance along the view axis in
    // world units, top row first, +infinity where nothing was drawn. Headless
    // surfaces only: throws UNSUPPORTED on a window or host context.
    void readDepth(std::vector<float>& depth, int32_t& width, int32_t& height);
    void saveScreenshotPng(const std::string& path);

    struct Impl;

private:
    explicit Engine(std::unique_ptr<Impl> impl);
    static std::unique_ptr<Engine> finish(std::unique_ptr<Impl> impl);  // hooks up the drive channel
    std::unique_ptr<Impl> impl_;
};

// Defaults for a lighting mode. LEGACY returns Beyond Nations'
// PrimitiveRenderer constants.
StrataLighting lightingDefaults(int32_t mode);

// ABI 1.6. The sun's position at a moment (seconds since 1970-01-01 UTC) and
// place (degrees, north and east positive). Throws INVALID_ARGUMENT.
StrataSolarPosition solarPosition(double unixSecondsUtc, double latitudeDegrees, double longitudeDegrees);

// Right-handed look-at view and an OpenGL (depth -1..1) perspective.
StrataCamera cameraLookAt(const float eye[3], const float target[3], const float up[3], float fovYDegrees,
                          float aspect, float nearPlane, float farPlane);

// ABI 1.20. The same view and an OpenGL (depth -1..1) orthographic projection
// halfHeight world units tall above the view axis, halfHeight * aspect wide.
StrataCamera cameraOrtho(const float eye[3], const float target[3], const float up[3], float halfHeight,
                         float aspect, float nearPlane, float farPlane);

}  // namespace strata
