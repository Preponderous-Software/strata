// The C ABI: a thin shim over strata::Engine.
//
// Every entry point validates its pointers, catches every exception and turns
// it into a status code plus thread-local error text. Nothing throws across
// this boundary and nothing here holds on to a caller's pointer.
#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
#include <new>
#include <string>

#include "render/simple/parallel.hpp"
#include "core/error.hpp"
#include "core/log.hpp"
#include "capi_common.hpp"
#include "strata/strata.h"
#include "strata/strata.hpp"

struct StrataEngine {
    std::unique_ptr<strata::Engine> engine;
};

namespace {

void setError(const std::string& message) { strata::capi::setError(message.c_str()); }

template <typename Fn>
StrataStatus guard(Fn&& fn) {
    try {
        fn();
        return STRATA_OK;
    } catch (const strata::Error& e) {
        setError(e.what());
        return e.status();
    } catch (const std::bad_alloc&) {
        setError("out of memory");
        return STRATA_ERROR_INTERNAL;
    } catch (const std::exception& e) {
        setError(e.what());
        return STRATA_ERROR_INTERNAL;
    } catch (...) {
        setError("unknown internal error");
        return STRATA_ERROR_INTERNAL;
    }
}

using strata::capi::invalid;

}  // namespace

extern "C" {

void strata_set_log_callback(StrataLogFn fn, void* user) { strata::setLogSink(fn, user); }

StrataStatus strata_create(const StrataEngineDesc* desc, StrataEngine** out_engine) {
    if (!out_engine) return invalid("out_engine is NULL");
    *out_engine = nullptr;
    if (!desc) return invalid("desc is NULL");
    if (desc->abi_version != STRATA_ABI_VERSION) {
        setError("the host was built against Strata ABI " + std::to_string(desc->abi_version) +
                 " but this library implements ABI " + std::to_string(STRATA_ABI_VERSION));
        return STRATA_ERROR_ABI_MISMATCH;
    }
    if (desc->struct_size != sizeof(StrataEngineDesc)) {
        setError("StrataEngineDesc.struct_size is " + std::to_string(desc->struct_size) + ", expected " +
                 std::to_string(sizeof(StrataEngineDesc)));
        return STRATA_ERROR_ABI_MISMATCH;
    }
    return guard([&] {
        strata::EngineDesc d;
        d.surface = desc->surface;
        d.width = desc->width;
        d.height = desc->height;
        d.flags = desc->flags;
        d.title = desc->title ? desc->title : "Strata";
        d.getProcAddress = desc->get_proc_address;
        d.getProcAddressUser = desc->get_proc_address_user;
        auto handle = std::make_unique<StrataEngine>();
        handle->engine = strata::Engine::create(d);
        *out_engine = handle.release();
    });
}

void strata_destroy(StrataEngine* engine) {
    if (!engine) return;
    try {
        delete engine;
    } catch (...) {
        // A destructor that throws has nowhere to report to; swallow it rather
        // than take the host down.
    }
}

const char* strata_gpu_description(const StrataEngine* engine) {
    if (!engine) return "";
    return engine->engine->gpuDescription().c_str();
}

int32_t strata_poll_event(StrataEngine* engine, StrataEvent* out) {
    if (!engine || !out) return 0;
    int32_t result = 0;
    guard([&] { result = engine->engine->pollEvent(*out) ? 1 : 0; });
    return result;
}

StrataStatus strata_push_event(StrataEngine* engine, const StrataEvent* event) {
    if (!engine || !event) return invalid("engine and event must not be NULL");
    return guard([&] { engine->engine->pushEvent(*event); });
}

StrataStatus strata_frame_seconds(StrataEngine* engine, double* out_seconds) {
    if (!engine || !out_seconds) return invalid("engine and out_seconds must not be NULL");
    return guard([&] { *out_seconds = engine->engine->frameSeconds(); });
}

int32_t strata_is_driven(const StrataEngine* engine) {
    if (!engine) return 0;
    return engine->engine->driven() ? 1 : 0;
}

StrataStatus strata_get_drawable_size(const StrataEngine* engine, int32_t* width, int32_t* height) {
    if (!engine || !width || !height) return invalid("engine, width and height must not be NULL");
    return guard([&] { engine->engine->drawableSize(*width, *height); });
}

StrataStatus strata_resize(StrataEngine* engine, int32_t width, int32_t height) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->resize(width, height); });
}

StrataStatus strata_set_camera(StrataEngine* engine, const StrataCamera* camera) {
    if (!engine || !camera) return invalid("engine and camera must not be NULL");
    return guard([&] { engine->engine->setCamera(*camera); });
}

StrataStatus strata_set_lighting(StrataEngine* engine, const StrataLighting* lighting) {
    if (!engine || !lighting) return invalid("engine and lighting must not be NULL");
    return guard([&] { engine->engine->setLighting(*lighting); });
}

StrataStatus strata_solar_position(double unix_seconds_utc, double latitude_degrees, double longitude_degrees,
                                   StrataSolarPosition* out) {
    if (!out) return invalid("out must not be NULL");
    return guard([&] { *out = strata::solarPosition(unix_seconds_utc, latitude_degrees, longitude_degrees); });
}

StrataStatus strata_set_sun_direction(StrataEngine* engine, const float to_sun[3]) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setSunDirection(to_sun); });
}

StrataStatus strata_set_ambient(StrataEngine* engine, const float tint[3], const float lift[3]) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setAmbient(tint, lift); });
}

StrataStatus strata_set_sun_intensity(StrataEngine* engine, float intensity, const float tint[3]) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setSunIntensity(intensity, tint); });
}

StrataStatus strata_set_point_lights(StrataEngine* engine, const StrataPointLight* lights, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !lights) return invalid("lights is NULL with a non-zero count");
    return guard([&] { engine->engine->setPointLights(lights, static_cast<size_t>(count)); });
}

StrataStatus strata_set_terrain(StrataEngine* engine, const StrataTerrainTile* tile) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setTerrain(tile); });
}

StrataStatus strata_add_mesh(StrataEngine* engine, const StrataMesh* mesh, uint32_t* out_id) {
    if (!engine || !mesh || !out_id) return invalid("engine, mesh and out_id must not be NULL");
    return guard([&] { *out_id = engine->engine->addMesh(*mesh); });
}

StrataStatus strata_add_textured_mesh(StrataEngine* engine, const StrataTexturedMesh* mesh, uint32_t* out_id) {
    if (!engine || !mesh || !out_id) return invalid("engine, mesh and out_id must not be NULL");
    return guard([&] { *out_id = engine->engine->addTexturedMesh(*mesh); });
}

StrataStatus strata_set_mesh_transform(StrataEngine* engine, uint32_t id, const float model[16]) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setMeshTransform(id, model); });
}

StrataStatus strata_set_mesh_visible(StrataEngine* engine, uint32_t id, int32_t visible) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setMeshVisible(id, visible != 0); });
}

StrataStatus strata_set_mesh_material(StrataEngine* engine, uint32_t id, const StrataMaterial* material) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setMeshMaterial(id, material); });
}

StrataStatus strata_set_spot_lights(StrataEngine* engine, const StrataSpotLight* lights, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !lights) return invalid("lights is NULL with a non-zero count");
    return guard([&] { engine->engine->setSpotLights(lights, static_cast<size_t>(count)); });
}

StrataStatus strata_set_color_output(StrataEngine* engine, uint32_t flags, float exposure) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setColorOutput(flags, exposure); });
}

StrataStatus strata_set_post_fx(StrataEngine* engine, const StrataPostFx* fx) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setPostFx(fx); });
}

StrataStatus strata_add_instanced_mesh(StrataEngine* engine, const StrataTexturedMesh* mesh, uint32_t max_instances,
                                       uint32_t* out_id) {
    if (!engine || !mesh || !out_id) return invalid("engine, mesh and out_id must not be NULL");
    return guard([&] { *out_id = engine->engine->addInstancedMesh(*mesh, max_instances); });
}

StrataStatus strata_set_mesh_instances(StrataEngine* engine, uint32_t id, const StrataMeshInstance* instances,
                                       uint32_t count) {
    if (!engine) return invalid("engine must not be NULL");
    if (!instances && count != 0) return invalid("instances must not be NULL when count is not 0");
    return guard([&] { engine->engine->setMeshInstances(id, instances, count); });
}

StrataStatus strata_set_overlay_order(StrataEngine* engine, int32_t order) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setOverlayOrder(order); });
}

StrataStatus strata_set_host_target(StrataEngine* engine, uint32_t framebuffer, int32_t width, int32_t height,
                                    int32_t depth_convention) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setHostTarget(framebuffer, width, height, depth_convention); });
}

StrataStatus strata_set_near_clip_ring(StrataEngine* engine, float radius) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setNearClipRing(radius); });
}

StrataStatus strata_create_texture_rgba8(StrataEngine* engine, int32_t width, int32_t height, const uint8_t* rgba,
                                         uint32_t flags, uint32_t* out_id) {
    if (!engine || !rgba || !out_id) return invalid("engine, rgba and out_id must not be NULL");
    return guard([&] { *out_id = engine->engine->createTextureRgba8(width, height, rgba, flags); });
}

StrataStatus strata_update_texture_rgba8(StrataEngine* engine, uint32_t id, int32_t x, int32_t y, int32_t width,
                                         int32_t height, const uint8_t* rgba) {
    if (!engine || !rgba) return invalid("engine and rgba must not be NULL");
    return guard([&] { engine->engine->updateTextureRgba8(id, x, y, width, height, rgba); });
}

StrataStatus strata_raycast_meshes(StrataEngine* engine, const float origin[3], const float direction[3],
                                   float max_distance, StrataRayHit* out_hit) {
    if (!engine || !origin || !direction || !out_hit) {
        return invalid("engine, origin, direction and out_hit must not be NULL");
    }
    return guard([&] { *out_hit = engine->engine->raycastMeshes(origin, direction, max_distance); });
}

StrataStatus strata_set_relative_mouse_mode(StrataEngine* engine, int32_t enabled) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setRelativeMouseMode(enabled != 0); });
}

StrataStatus strata_set_fullscreen(StrataEngine* engine, int32_t enabled) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->setFullscreen(enabled != 0); });
}

int32_t strata_is_fullscreen(const StrataEngine* engine) {
    if (!engine) return 0;
    int32_t result = 0;
    guard([&] { result = engine->engine->isFullscreen() ? 1 : 0; });
    return result;
}

StrataStatus strata_destroy_texture(StrataEngine* engine, uint32_t id) {
    if (!engine) return invalid("engine must not be NULL");
    return guard([&] { engine->engine->destroyTexture(id); });
}

StrataStatus strata_remove_mesh(StrataEngine* engine, uint32_t id) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->removeMesh(id); });
}

StrataStatus strata_clear_meshes(StrataEngine* engine) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->clearMeshes(); });
}

StrataStatus strata_begin_frame(StrataEngine* engine, const StrataFrameDesc* desc) {
    if (!engine || !desc) return invalid("engine and desc must not be NULL");
    return guard([&] { engine->engine->beginFrame(*desc); });
}

StrataStatus strata_submit_primitives(StrataEngine* engine, const StrataRenderItem* items, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !items) return invalid("items is NULL with a non-zero count");
    return guard([&] { engine->engine->submitPrimitives(items, static_cast<size_t>(count)); });
}

StrataStatus strata_submit_lines(StrataEngine* engine, const StrataLineVertex* vertices, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !vertices) return invalid("vertices is NULL with a non-zero count");
    return guard([&] { engine->engine->submitLines(vertices, static_cast<size_t>(count)); });
}

StrataStatus strata_submit_points(StrataEngine* engine, const StrataPoint* points, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !points) return invalid("points is NULL with a non-zero count");
    return guard([&] { engine->engine->submitPoints(points, static_cast<size_t>(count)); });
}

StrataStatus strata_submit_text(StrataEngine* engine, const StrataText* texts, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !texts) return invalid("texts is NULL with a non-zero count");
    return guard([&] { engine->engine->submitText(texts, static_cast<size_t>(count)); });
}

StrataStatus strata_submit_world_text(StrataEngine* engine, const StrataText* texts, const float* anchors,
                                      int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && (!texts || !anchors)) return invalid("texts or anchors is NULL with a non-zero count");
    return guard([&] { engine->engine->submitWorldText(texts, anchors, static_cast<size_t>(count)); });
}

StrataStatus strata_project_point(const StrataEngine* engine, const float world[3], float out_pixels[2],
                                  float* out_depth, int32_t* out_in_front) {
    if (!engine || !world) return invalid("engine and world must not be NULL");
    return guard([&] {
        const bool inFront = engine->engine->projectPoint(world, out_pixels, out_depth);
        if (out_in_front) *out_in_front = inFront ? 1 : 0;
    });
}

StrataStatus strata_submit_lines_ex(StrataEngine* engine, const StrataLineVertex* vertices, int32_t count,
                                    uint32_t flags) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !vertices) return invalid("vertices is NULL with a non-zero count");
    return guard([&] { engine->engine->submitLines(vertices, static_cast<size_t>(count), flags); });
}

StrataStatus strata_submit_rects(StrataEngine* engine, const StrataRect* rects, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !rects) return invalid("rects is NULL with a non-zero count");
    return guard([&] { engine->engine->submitRects(rects, static_cast<size_t>(count)); });
}

StrataStatus strata_submit_wide_lines(StrataEngine* engine, const StrataWideLineVertex* vertices, int32_t count,
                                      uint32_t flags) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0) return invalid("count is negative");
    if (count > 0 && !vertices) return invalid("vertices is NULL with a non-zero count");
    return guard([&] { engine->engine->submitWideLines(vertices, static_cast<size_t>(count), flags); });
}

StrataStatus strata_end_frame(StrataEngine* engine) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->endFrame(); });
}

StrataStatus strata_present(StrataEngine* engine) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->present(); });
}

StrataStatus strata_get_frame_stats(const StrataEngine* engine, StrataFrameStats* out) {
    if (!engine || !out) return invalid("engine and out must not be NULL");
    *out = engine->engine->frameStats();
    return STRATA_OK;
}

StrataStatus strata_set_light_culling(StrataEngine* engine, int32_t mode) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setLightCulling(mode); });
}

StrataStatus strata_get_light_stats(const StrataEngine* engine, StrataLightStats* out) {
    if (!engine || !out) return invalid("engine and out must not be NULL");
    *out = engine->engine->lightStats();
    return STRATA_OK;
}

StrataStatus strata_read_pixels_rgba8(StrataEngine* engine, uint8_t* dst, int32_t capacity_bytes, int32_t* out_width,
                                      int32_t* out_height) {
    if (!engine || !dst || !out_width || !out_height) return invalid("engine, dst, out_width and out_height must not be NULL");
    return guard([&] {
        std::vector<uint8_t> rgba;
        int32_t width = 0, height = 0;
        engine->engine->readPixels(rgba, width, height);
        if (capacity_bytes < 0 || rgba.size() > static_cast<size_t>(capacity_bytes)) {
            strata::fail(STRATA_ERROR_INVALID_ARGUMENT, "dst holds %d bytes but the frame needs %zu", capacity_bytes,
                         rgba.size());
        }
        std::memcpy(dst, rgba.data(), rgba.size());
        *out_width = width;
        *out_height = height;
    });
}

StrataStatus strata_read_depth_f32(StrataEngine* engine, float* dst, int32_t capacity_bytes, int32_t* out_width,
                                   int32_t* out_height) {
    if (!engine || !dst || !out_width || !out_height) return invalid("engine, dst, out_width and out_height must not be NULL");
    return guard([&] {
        std::vector<float> depth;
        int32_t width = 0, height = 0;
        engine->engine->readDepth(depth, width, height);
        const size_t bytes = depth.size() * sizeof(float);
        if (capacity_bytes < 0 || bytes > static_cast<size_t>(capacity_bytes)) {
            strata::fail(STRATA_ERROR_INVALID_ARGUMENT, "dst holds %d bytes but the frame's depth needs %zu",
                         capacity_bytes, bytes);
        }
        std::memcpy(dst, depth.data(), bytes);
        *out_width = width;
        *out_height = height;
    });
}

StrataStatus strata_save_screenshot_png(StrataEngine* engine, const char* utf8_path) {
    if (!engine || !utf8_path || !*utf8_path) return invalid("engine and a non-empty path are required");
    return guard([&] { engine->engine->saveScreenshotPng(utf8_path); });
}

int32_t strata_supports(const StrataEngine* engine, int32_t feature) {
    if (!engine || feature < 0 || feature >= STRATA_FEATURE_COUNT) return 0;
    return engine->engine->supports(feature) ? 1 : 0;
}

StrataStatus strata_set_indexed_target(StrataEngine* engine, uint8_t* pixels, int32_t capacity_bytes,
                                       int32_t stride_bytes) {
    if (!engine) return invalid("engine is NULL");
    if (capacity_bytes < 0) return invalid("capacity_bytes is negative");
    return guard([&] { engine->engine->setIndexedTarget(pixels, static_cast<size_t>(capacity_bytes), stride_bytes); });
}

StrataStatus strata_set_triangle_output(StrataEngine* engine, StrataTriangleOutput output, void* user) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setTriangleOutput(output, user); });
}

StrataStatus strata_set_scene_output(StrataEngine* engine, const StrataSceneOutput* output) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setSceneOutput(output); });
}

StrataStatus strata_set_scene_placement(StrataEngine* engine, int32_t enabled) {
    if (!engine) return invalid("engine is NULL");
    return guard([&] { engine->engine->setScenePlacement(enabled != 0); });
}

void strata_set_parallel(StrataParallelRun run, void* user) {
    strata::render::simple::parallelHost() = {run, user};
}

StrataStatus strata_get_indexed_picture(StrataEngine* engine, const uint8_t** out_pixels, int32_t* out_width,
                                        int32_t* out_height, int32_t* out_stride_bytes) {
    if (!engine || !out_pixels || !out_width || !out_height || !out_stride_bytes) {
        return invalid("engine, out_pixels, out_width, out_height and out_stride_bytes must not be NULL");
    }
    return guard([&] { engine->engine->indexedPicture(out_pixels, out_width, out_height, out_stride_bytes); });
}

StrataStatus strata_get_indexed_palette(StrataEngine* engine, uint8_t* dst, int32_t capacity_bytes) {
    if (!engine || !dst) return invalid("engine and dst must not be NULL");
    if (capacity_bytes < 768) return invalid("the palette needs 768 bytes");
    return guard([&] { engine->engine->indexedPalette(dst); });
}

StrataStatus strata_get_raster_counts(const StrataEngine* engine, uint32_t out_counts[4]) {
    if (!engine || !out_counts) return invalid("engine and out_counts must not be NULL");
    return guard([&] { engine->engine->rasterCounts(out_counts); });
}

}  // extern "C"
