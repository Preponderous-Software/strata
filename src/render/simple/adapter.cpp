#include "render/simple/adapter.hpp"

#include <algorithm>

#include "core/error.hpp"
#include "render/scene_math.hpp"
#include "render/simple/core.hpp"

namespace strata::render::simple {
namespace {

class MemorySurface final : public platform::Surface {
public:
    MemorySurface(int width, int height) : width_(width), height_(height) {}
    void* procAddress(const char*) override { return nullptr; }
    bool needsOffscreenTarget() const override { return true; }
    void drawableSize(int& width, int& height) const override {
        width = width_;
        height = height_;
    }
    void resize(int width, int height) override {
        width_ = width;
        height_ = height;
    }
    const char* kind() const override { return "headless"; }

private:
    int width_, height_;
};

class SimpleRenderer final : public IRenderer {
public:
    SimpleRenderer(platform::Surface& surface, bool night) : surface_(surface) {
        core_.setNight(night);
        follow();
    }

    bool supports(int32_t feature) const override {
        return feature == STRATA_FEATURE_PRIMITIVES || feature == STRATA_FEATURE_SUN_SHADOWS ||
               feature == STRATA_FEATURE_SKY_AND_FOG || feature == STRATA_FEATURE_INDEXED_PICTURE ||
               feature == STRATA_FEATURE_TERRAIN || feature == STRATA_FEATURE_MESHES;
    }

    void setCamera(const StrataCamera& camera) override { check(core_.setCamera(camera)); }
    void setLighting(const StrataLighting& lighting) override { check(core_.setLighting(lighting)); }
    void setSunDirection(const float* toSun) override { check(core_.setSunDirection(toSun)); }
    void setAmbient(const float* tint, const float* lift) override { check(core_.setAmbient(tint, lift)); }
    void setSunIntensity(float intensity, const float* tint) override {
        check(core_.setSunIntensity(intensity, tint));
    }
    void setPointLights(const StrataPointLight* lights, size_t count) override {
        check(core_.setLamps(lights, count));
    }
    void setTerrain(const StrataTerrainTile* tile) override { check(core_.setTerrain(tile)); }
    uint32_t addMesh(const StrataMesh& mesh) override {
        uint32_t id = 0;
        check(core_.addMesh(mesh, 0, id));
        return id;
    }
    uint32_t addTexturedMesh(const StrataTexturedMesh& mesh) override {
        if (mesh.texture != 0) fail(STRATA_ERROR_UNSUPPORTED, "the simple renderer draws no textures");
        uint32_t id = 0;
        check(core_.addMesh(mesh.mesh, mesh.flags, id));
        return id;
    }
    void removeMesh(uint32_t id) override { check(core_.removeMesh(id)); }
    void clearMeshes() override { core_.clearMeshes(); }
    void setMeshTransform(uint32_t id, const float* model) override { check(core_.setMeshTransform(id, model)); }
    void setMeshVisible(uint32_t id, bool visible) override { check(core_.setMeshVisible(id, visible)); }
    void submitPoints(const StrataPoint* points, size_t count) override {
        if (count > 0) check(core_.submitPoints(points, count));
    }
    void submitLines(const StrataLineVertex* vertices, size_t count) override {
        if (count > 0) check(core_.submitLines(vertices, count));
    }
    // Nothing hides a line here, so it is on top either way.
    void submitLines(const StrataLineVertex* vertices, size_t count, uint32_t flags) override {
        if ((flags & ~STRATA_LINES_ON_TOP) != 0) fail(STRATA_ERROR_INVALID_ARGUMENT, "unknown line flags");
        submitLines(vertices, count);
    }
    void beginFrame(const StrataFrameDesc& desc) override {
        follow();
        check(core_.beginFrame(desc));
    }
    void submit(const StrataRenderItem* items, size_t count) override { check(core_.submit(items, count)); }
    void endFrame() override { check(core_.endFrame()); }
    const StrataFrameStats& stats() const override { return core_.stats(); }

    void readPixels(std::vector<uint8_t>& rgba, int& width, int& height) override {
        width = core_.width();
        height = core_.height();
        uint8_t palette[768];
        writePalette(palette, core_.night());
        rgba.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        for (int y = 0; y < height; ++y) {
            const uint8_t* row = core_.picture() + static_cast<size_t>(y) * static_cast<size_t>(core_.stride());
            uint8_t* out = rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
            for (int x = 0; x < width; ++x, out += 4) {
                std::copy_n(palette + 3 * row[x], 3, out);
                out[3] = 255;
            }
        }
    }

    bool projectPoint(const float world[3], int width, int height, float outPixels[2],
                      float* outDepth) const override {
        return render::projectPoint(core_.camera(), width, height, world, outPixels, outDepth);
    }

    void setIndexedTarget(uint8_t* pixels, size_t capacityBytes, int32_t strideBytes) override {
        follow();
        check(core_.setTarget(pixels, capacityBytes, strideBytes));
    }
    void setTriangleOutput(StrataTriangleOutput output, void* user) override {
        core_.setTriangleOutput(output, user);
    }
    void setSceneOutput(const StrataSceneOutput* output) override {
        follow();
        check(core_.setSceneOutput(output));
    }
    void setScenePlacement(bool enabled) override {
        follow();
        core_.setScenePlacement(enabled);
    }
    void indexedPicture(const uint8_t** pixels, int32_t* width, int32_t* height, int32_t* strideBytes) override {
        *pixels = core_.picture();
        *width = core_.width();
        *height = core_.height();
        *strideBytes = core_.stride();
    }
    void indexedPalette(uint8_t rgb[768]) const override { writePalette(rgb, core_.night()); }
    void rasterCounts(uint32_t counts[4]) const override {
        const FillCounts& c = core_.fillCounts();
        counts[0] = c.polygons;
        counts[1] = c.spans;
        counts[2] = c.words;
        counts[3] = c.bytes;
    }

private:
    void follow() {
        int width = 0, height = 0;
        surface_.drawableSize(width, height);
        core_.resize(width, height);
    }
    void check(StrataStatus status) const {
        if (status != STRATA_OK) fail(status, "%s", core_.error());
    }

    platform::Surface& surface_;
    Core core_;
};

}  // namespace

std::unique_ptr<platform::Surface> createMemorySurface(int width, int height) {
    return std::make_unique<MemorySurface>(width, height);
}

std::unique_ptr<IRenderer> createSimpleRenderer(platform::Surface& surface, bool night) {
    return std::make_unique<SimpleRenderer>(surface, night);
}

}  // namespace strata::render::simple
