// What the engine asks of a renderer. Renderer (renderer.hpp, OpenGL through
// GpuDevice) does all of it; the simple renderer (simple/adapter.hpp, on the
// processor) does part and leaves the rest to the defaults here, which throw
// STRATA_ERROR_UNSUPPORTED. A call that asks for nothing (a count of 0, a
// NULL terrain) is not an error. See strata::Engine for what each call means.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "strata/strata.h"

namespace strata::render {

class IRenderer {
public:
    virtual ~IRenderer() = default;

    virtual bool supports(int32_t feature) const;

    virtual void setCamera(const StrataCamera& camera) = 0;
    virtual void setLighting(const StrataLighting& lighting) = 0;
    virtual void setSunDirection(const float* toSun) = 0;
    virtual void setAmbient(const float* tint, const float* lift) = 0;
    virtual void setSunIntensity(float intensity, const float* tint) = 0;
    virtual void beginFrame(const StrataFrameDesc& desc) = 0;
    virtual void submit(const StrataRenderItem* items, size_t count) = 0;
    virtual void endFrame() = 0;
    virtual const StrataFrameStats& stats() const = 0;
    virtual void readPixels(std::vector<uint8_t>& rgbaTopDown, int& width, int& height) = 0;
    virtual bool projectPoint(const float world[3], int width, int height, float outPixels[2], float* outDepth) const = 0;

    virtual void setPointLights(const StrataPointLight* lights, size_t count);
    virtual void setSpotLights(const StrataSpotLight* lights, size_t count);
    virtual void setColorOutput(uint32_t flags, float exposure);
    virtual void setPostFx(const StrataPostFx* fx);
    virtual void setLightCulling(int32_t mode);
    virtual void setOverlayOrder(int32_t order);
    virtual void setHostTarget(uint32_t framebuffer, int32_t width, int32_t height, int32_t depthConvention);
    virtual void setNearClipRing(float radius);
    virtual const StrataLightStats& lightStats() const;
    virtual void setTerrain(const StrataTerrainTile* tile);
    virtual uint32_t addMesh(const StrataMesh& mesh);
    virtual uint32_t addTexturedMesh(const StrataTexturedMesh& mesh);
    virtual void setMeshTransform(uint32_t id, const float* model);
    virtual void setMeshVisible(uint32_t id, bool visible);
    virtual void setMeshMaterial(uint32_t id, const StrataMaterial* material);
    virtual uint32_t addInstancedMesh(const StrataTexturedMesh& mesh, uint32_t maxInstances);
    virtual void setMeshInstances(uint32_t id, const StrataMeshInstance* instances, uint32_t count);
    virtual void removeMesh(uint32_t id);
    virtual void clearMeshes();
    virtual uint32_t createTexture(int32_t width, int32_t height, const uint8_t* rgba, uint32_t flags);
    virtual void destroyTexture(uint32_t id);
    virtual void updateTexture(uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, const uint8_t* rgba);
    virtual StrataRayHit raycastMeshes(const float* origin, const float* direction, float maxDistance) const;
    virtual void submitLines(const StrataLineVertex* vertices, size_t count);
    virtual void submitLines(const StrataLineVertex* vertices, size_t count, uint32_t flags);
    virtual void submitPoints(const StrataPoint* points, size_t count);
    virtual void submitText(const StrataText* texts, size_t count);
    virtual void submitWorldText(const StrataText* texts, const float* anchors, size_t count);
    virtual void submitRects(const StrataRect* rects, size_t count);
    virtual void submitWideLines(const StrataWideLineVertex* vertices, size_t count, uint32_t flags);
    virtual void readDepth(std::vector<float>& depthTopDown, int& width, int& height);

    // ABI 1.28, the indexed picture: only the simple renderer has one.
    virtual void setIndexedTarget(uint8_t* pixels, size_t capacityBytes, int32_t strideBytes);
    virtual void setTriangleOutput(StrataTriangleOutput output, void* user);
    virtual void setSceneOutput(const StrataSceneOutput* output);  // ABI 1.29
    virtual void setScenePlacement(bool enabled);                  // ABI 1.31
    virtual void indexedPicture(const uint8_t** pixels, int32_t* width, int32_t* height, int32_t* strideBytes);
    virtual void indexedPalette(uint8_t rgb[768]) const;
    virtual void rasterCounts(uint32_t counts[4]) const;
};

}  // namespace strata::render
