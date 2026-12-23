// The C++ API of strata.hpp in a STRATA_SIMPLE_ONLY build, on the C ABI, for
// games written against strata::Engine. There are no exceptions here: a call
// that fails changes nothing and strata_last_error() says why; create returns
// nullptr, and the calls that make something return 0.
#include <cmath>
#include <utility>

#include "strata/strata.hpp"

namespace strata {

struct Engine::Impl {
    StrataEngine* engine = nullptr;
    std::string description;
    StrataFrameStats stats{};
    StrataLightStats lights{};
};

Engine::Engine(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Engine::~Engine() { strata_destroy(impl_->engine); }

std::unique_ptr<Engine> Engine::create(const EngineDesc& desc) {
    StrataEngineDesc raw{};
    raw.struct_size = sizeof raw;
    raw.abi_version = STRATA_ABI_VERSION;
    // whatever surface was asked for, there is only memory to draw into
    raw.surface = STRATA_SURFACE_HEADLESS;
    raw.flags = desc.flags | STRATA_FLAG_SIMPLE_RENDERER;
    raw.width = desc.width;
    raw.height = desc.height;
    auto impl = std::make_unique<Impl>();
    if (strata_create(&raw, &impl->engine) != STRATA_OK) return nullptr;
    impl->description = strata_gpu_description(impl->engine);
    return std::unique_ptr<Engine>(new Engine(std::move(impl)));
}

const std::string& Engine::gpuDescription() const { return impl_->description; }
bool Engine::pollEvent(StrataEvent&) { return false; }
void Engine::drawableSize(int32_t& width, int32_t& height) const {
    strata_get_drawable_size(impl_->engine, &width, &height);
}
void Engine::resize(int32_t width, int32_t height) { strata_resize(impl_->engine, width, height); }
bool Engine::supports(int32_t feature) const { return strata_supports(impl_->engine, feature) != 0; }
void Engine::setIndexedTarget(uint8_t* pixels, size_t capacityBytes, int32_t strideBytes) {
    strata_set_indexed_target(impl_->engine, pixels, static_cast<int32_t>(capacityBytes), strideBytes);
}
void Engine::setTriangleOutput(StrataTriangleOutput output, void* user) {
    strata_set_triangle_output(impl_->engine, output, user);
}
void Engine::setSceneOutput(const StrataSceneOutput* output) { strata_set_scene_output(impl_->engine, output); }
void Engine::setScenePlacement(bool enabled) { strata_set_scene_placement(impl_->engine, enabled ? 1 : 0); }
void Engine::indexedPicture(const uint8_t** pixels, int32_t* width, int32_t* height, int32_t* strideBytes) {
    strata_get_indexed_picture(impl_->engine, pixels, width, height, strideBytes);
}
void Engine::indexedPalette(uint8_t rgb[768]) const { strata_get_indexed_palette(impl_->engine, rgb, 768); }
void Engine::setCamera(const StrataCamera& camera) { strata_set_camera(impl_->engine, &camera); }
void Engine::setLighting(const StrataLighting& lighting) { strata_set_lighting(impl_->engine, &lighting); }
void Engine::setSunDirection(const float* toSun) { strata_set_sun_direction(impl_->engine, toSun); }
void Engine::setAmbient(const float* tint, const float* lift) { strata_set_ambient(impl_->engine, tint, lift); }
void Engine::setSunIntensity(float intensity, const float* tint) {
    strata_set_sun_intensity(impl_->engine, intensity, tint);
}
void Engine::setPointLights(const StrataPointLight* lights, size_t count) {
    strata_set_point_lights(impl_->engine, lights, static_cast<int32_t>(count));
}
void Engine::setTerrain(const StrataTerrainTile* tile) { strata_set_terrain(impl_->engine, tile); }
uint32_t Engine::addMesh(const StrataMesh& mesh) {
    uint32_t id = 0;
    strata_add_mesh(impl_->engine, &mesh, &id);
    return id;
}
uint32_t Engine::addTexturedMesh(const StrataTexturedMesh& mesh) {
    uint32_t id = 0;
    strata_add_textured_mesh(impl_->engine, &mesh, &id);
    return id;
}
void Engine::removeMesh(uint32_t id) { strata_remove_mesh(impl_->engine, id); }
void Engine::clearMeshes() { strata_clear_meshes(impl_->engine); }
void Engine::setMeshTransform(uint32_t id, const float* model) {
    strata_set_mesh_transform(impl_->engine, id, model);
}
void Engine::setMeshVisible(uint32_t id, bool visible) {
    strata_set_mesh_visible(impl_->engine, id, visible ? 1 : 0);
}
void Engine::beginFrame(const StrataFrameDesc& desc) { strata_begin_frame(impl_->engine, &desc); }
void Engine::submitPrimitives(const StrataRenderItem* items, size_t count) {
    strata_submit_primitives(impl_->engine, items, static_cast<int32_t>(count));
}
void Engine::submitLines(const StrataLineVertex* vertices, size_t count) {
    strata_submit_lines(impl_->engine, vertices, static_cast<int32_t>(count));
}
void Engine::submitLines(const StrataLineVertex* vertices, size_t count, uint32_t flags) {
    strata_submit_lines_ex(impl_->engine, vertices, static_cast<int32_t>(count), flags);
}
void Engine::submitPoints(const StrataPoint* points, size_t count) {
    strata_submit_points(impl_->engine, points, static_cast<int32_t>(count));
}
void Engine::submitText(const StrataText* texts, size_t count) {
    strata_submit_text(impl_->engine, texts, static_cast<int32_t>(count));
}
void Engine::submitRects(const StrataRect* rects, size_t count) {
    strata_submit_rects(impl_->engine, rects, static_cast<int32_t>(count));
}
void Engine::endFrame() { strata_end_frame(impl_->engine); }
void Engine::present() { strata_present(impl_->engine); }
const StrataFrameStats& Engine::frameStats() const {
    strata_get_frame_stats(impl_->engine, &impl_->stats);
    return impl_->stats;
}

StrataSolarPosition solarPosition(double unixSecondsUtc, double latitudeDegrees, double longitudeDegrees) {
    StrataSolarPosition out{};
    out.to_sun[1] = 1.0f;
    strata_solar_position(unixSecondsUtc, latitudeDegrees, longitudeDegrees, &out);
    return out;
}

}  // namespace strata
