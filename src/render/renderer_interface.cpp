// The IRenderer defaults: what a renderer that leaves a call out answers.
#include "render/renderer_interface.hpp"

#include "core/error.hpp"

namespace strata::render {
namespace {

[[noreturn]] void unsupported(const char* what) {
    fail(STRATA_ERROR_UNSUPPORTED, "this renderer does not support %s", what);
}

}  // namespace

bool IRenderer::supports(int32_t feature) const {
    // Everything but the indexed picture: the OpenGL renderer's answer.
    return feature != STRATA_FEATURE_INDEXED_PICTURE;
}

void IRenderer::setPointLights(const StrataPointLight* lights, size_t count) {
    (void)lights;
    if (count > 0) unsupported("setPointLights");
}

void IRenderer::setSpotLights(const StrataSpotLight* lights, size_t count) {
    (void)lights;
    if (count > 0) unsupported("setSpotLights");
}

void IRenderer::setColorOutput(uint32_t flags, float exposure) {
    (void)exposure;
    if (flags != 0) unsupported("setColorOutput");
}

void IRenderer::setPostFx(const StrataPostFx* fx) {
    if (fx != nullptr && fx->flags != 0) unsupported("setPostFx");
}

void IRenderer::setLightCulling(int32_t mode) {
    if (mode != STRATA_LIGHT_CULLING_NONE) unsupported("setLightCulling");
}

void IRenderer::setOverlayOrder(int32_t order) {
    (void)order;
    unsupported("setOverlayOrder");
}

void IRenderer::setHostTarget(uint32_t framebuffer, int32_t width, int32_t height, int32_t depthConvention) {
    (void)framebuffer;
    (void)width;
    (void)height;
    (void)depthConvention;
    unsupported("setHostTarget");
}

void IRenderer::setNearClipRing(float radius) {
    (void)radius;
    unsupported("setNearClipRing");
}

const StrataLightStats& IRenderer::lightStats() const {
    static const StrataLightStats kNone{};
    return kNone;
}

void IRenderer::setTerrain(const StrataTerrainTile* tile) {
    if (tile != nullptr) unsupported("setTerrain");
}

uint32_t IRenderer::addMesh(const StrataMesh& mesh) {
    (void)mesh;
    unsupported("addMesh");
}

uint32_t IRenderer::addTexturedMesh(const StrataTexturedMesh& mesh) {
    (void)mesh;
    unsupported("addTexturedMesh");
}

void IRenderer::setMeshTransform(uint32_t id, const float* model) {
    (void)id;
    (void)model;
    unsupported("setMeshTransform");
}

void IRenderer::setMeshVisible(uint32_t id, bool visible) {
    (void)id;
    (void)visible;
    unsupported("setMeshVisible");
}

void IRenderer::setMeshMaterial(uint32_t id, const StrataMaterial* material) {
    (void)id;
    (void)material;
    unsupported("setMeshMaterial");
}

uint32_t IRenderer::addInstancedMesh(const StrataTexturedMesh& mesh, uint32_t maxInstances) {
    (void)mesh;
    (void)maxInstances;
    unsupported("addInstancedMesh");
}

void IRenderer::setMeshInstances(uint32_t id, const StrataMeshInstance* instances, uint32_t count) {
    (void)id;
    (void)instances;
    (void)count;
    unsupported("setMeshInstances");
}

void IRenderer::removeMesh(uint32_t id) {
    (void)id;
    unsupported("removeMesh");
}

void IRenderer::clearMeshes() {
}

uint32_t IRenderer::createTexture(int32_t width, int32_t height, const uint8_t* rgba, uint32_t flags) {
    (void)width;
    (void)height;
    (void)rgba;
    (void)flags;
    unsupported("createTexture");
}

void IRenderer::destroyTexture(uint32_t id) {
    (void)id;
    unsupported("destroyTexture");
}

void IRenderer::updateTexture(uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, const uint8_t* rgba) {
    (void)id;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)rgba;
    unsupported("updateTexture");
}

StrataRayHit IRenderer::raycastMeshes(const float* origin, const float* direction, float maxDistance) const {
    (void)origin;
    (void)direction;
    (void)maxDistance;
    unsupported("raycastMeshes");
}

void IRenderer::submitLines(const StrataLineVertex* vertices, size_t count) {
    (void)vertices;
    if (count > 0) unsupported("submitLines");
}

void IRenderer::submitLines(const StrataLineVertex* vertices, size_t count, uint32_t flags) {
    (void)vertices;
    (void)flags;
    if (count > 0) unsupported("submitLines");
}

void IRenderer::submitPoints(const StrataPoint* points, size_t count) {
    (void)points;
    if (count > 0) unsupported("submitPoints");
}

void IRenderer::submitText(const StrataText* texts, size_t count) {
    (void)texts;
    if (count > 0) unsupported("submitText");
}

void IRenderer::submitWorldText(const StrataText* texts, const float* anchors, size_t count) {
    (void)texts;
    (void)anchors;
    if (count > 0) unsupported("submitWorldText");
}

void IRenderer::submitRects(const StrataRect* rects, size_t count) {
    (void)rects;
    if (count > 0) unsupported("submitRects");
}

void IRenderer::submitWideLines(const StrataWideLineVertex* vertices, size_t count, uint32_t flags) {
    (void)vertices;
    (void)flags;
    if (count > 0) unsupported("submitWideLines");
}

void IRenderer::readDepth(std::vector<float>& depthTopDown, int& width, int& height) {
    (void)depthTopDown;
    (void)width;
    (void)height;
    unsupported("readDepth");
}

void IRenderer::setIndexedTarget(uint8_t* pixels, size_t capacityBytes, int32_t strideBytes) {
    (void)pixels;
    (void)capacityBytes;
    (void)strideBytes;
    unsupported("setIndexedTarget");
}

void IRenderer::setTriangleOutput(StrataTriangleOutput output, void* user) {
    (void)output;
    (void)user;
    unsupported("setTriangleOutput");
}

void IRenderer::setSceneOutput(const StrataSceneOutput* output) {
    if (output != nullptr) unsupported("setSceneOutput");
}

void IRenderer::setScenePlacement(bool enabled) {
    if (enabled) unsupported("setScenePlacement");
}

void IRenderer::indexedPicture(const uint8_t** pixels, int32_t* width, int32_t* height, int32_t* strideBytes) {
    (void)pixels;
    (void)width;
    (void)height;
    (void)strideBytes;
    unsupported("indexedPicture");
}

void IRenderer::indexedPalette(uint8_t rgb[768]) const {
    (void)rgb;
    unsupported("indexedPalette");
}

void IRenderer::rasterCounts(uint32_t counts[4]) const {
    (void)counts;
    unsupported("rasterCounts");
}

}  // namespace strata::render
