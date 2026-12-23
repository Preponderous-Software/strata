// The C ABI of a STRATA_SIMPLE_ONLY build: the simple renderer and nothing
// else, with no exceptions, no RTTI and no threads. Every function of strata.h
// is here (or in capi_common.cpp), so a host links unchanged; what the simple
// renderer cannot do returns STRATA_ERROR_UNSUPPORTED.
#include <algorithm>
#include <cstddef>
#include <new>

#include "capi_common.hpp"
#include "render/scene_math.hpp"
#include "render/simple/core.hpp"
#include "strata/strata.hpp"

struct StrataEngine {
    strata::render::simple::Core core;
};

namespace {

using strata::capi::invalid;
using strata::capi::setError;

StrataStatus unsupported() {
    setError("this is a STRATA_SIMPLE_ONLY build: its renderer does not support that call");
    return STRATA_ERROR_UNSUPPORTED;
}

// A request for nothing succeeds, as under the full library.
StrataStatus nothing(const StrataEngine* engine, bool asked) {
    if (!engine) return invalid("engine is NULL");
    return asked ? unsupported() : STRATA_OK;
}

StrataStatus result(const StrataEngine* engine, StrataStatus status) {
    if (status != STRATA_OK) setError(engine->core.error());
    return status;
}

}  // namespace

extern "C" {

StrataStatus strata_create(const StrataEngineDesc* desc, StrataEngine** out_engine) {
    if (!out_engine) return invalid("out_engine is NULL");
    *out_engine = nullptr;
    if (!desc) return invalid("desc is NULL");
    if (desc->abi_version != STRATA_ABI_VERSION || desc->struct_size != sizeof(StrataEngineDesc)) {
        setError("the host was built against another Strata ABI");
        return STRATA_ERROR_ABI_MISMATCH;
    }
    if (desc->surface != STRATA_SURFACE_HEADLESS || !(desc->flags & STRATA_FLAG_SIMPLE_RENDERER)) {
        setError("a STRATA_SIMPLE_ONLY build needs STRATA_SURFACE_HEADLESS and STRATA_FLAG_SIMPLE_RENDERER");
        return STRATA_ERROR_UNSUPPORTED;
    }
    if (desc->width <= 0 || desc->height <= 0 || desc->width > 16384 || desc->height > 16384) {
        return invalid("drawable size must be 1..16384 on each side");
    }
    StrataEngine* engine = new (std::nothrow) StrataEngine;
    if (!engine) {
        setError("out of memory");
        return STRATA_ERROR_INTERNAL;
    }
    engine->core.resize(desc->width, desc->height);
    *out_engine = engine;
    return STRATA_OK;
}

void strata_destroy(StrataEngine* engine) { delete engine; }

const char* strata_gpu_description(const StrataEngine* engine) {
    return engine ? "Strata simple renderer (processor)" : "";
}

void strata_set_log_callback(StrataLogFn, void*) {}  // nothing is logged

StrataStatus strata_get_drawable_size(const StrataEngine* engine, int32_t* width, int32_t* height) {
    if (!engine || !width || !height) return invalid("engine, width and height must not be NULL");
    *width = engine->core.width();
    *height = engine->core.height();
    return STRATA_OK;
}

StrataStatus strata_resize(StrataEngine* engine, int32_t width, int32_t height) {
    if (!engine) return invalid("engine is NULL");
    if (width < 0 || height < 0 || width > 16384 || height > 16384) {
        return invalid("drawable size must be 0..16384 on each side");
    }
    engine->core.resize(width, height);
    return STRATA_OK;
}

StrataStatus strata_present(StrataEngine* engine) { return engine ? STRATA_OK : invalid("engine is NULL"); }

StrataStatus strata_set_camera(StrataEngine* engine, const StrataCamera* camera) {
    if (!engine || !camera) return invalid("engine and camera must not be NULL");
    return result(engine, engine->core.setCamera(*camera));
}

StrataStatus strata_project_point(const StrataEngine* engine, const float world[3], float out_pixels[2],
                                  float* out_depth, int32_t* out_in_front) {
    if (!engine || !world) return invalid("engine and world must not be NULL");
    const bool front = strata::render::projectPoint(engine->core.camera(), engine->core.width(),
                                                    engine->core.height(), world, out_pixels, out_depth);
    if (out_in_front) *out_in_front = front ? 1 : 0;
    return STRATA_OK;
}

StrataStatus strata_set_lighting(StrataEngine* engine, const StrataLighting* lighting) {
    if (!engine || !lighting) return invalid("engine and lighting must not be NULL");
    return result(engine, engine->core.setLighting(*lighting));
}

StrataStatus strata_set_sun_direction(StrataEngine* engine, const float to_sun[3]) {
    if (!engine) return invalid("engine must not be NULL");
    return result(engine, engine->core.setSunDirection(to_sun));
}

StrataStatus strata_set_ambient(StrataEngine* engine, const float tint[3], const float lift[3]) {
    if (!engine) return invalid("engine must not be NULL");
    return result(engine, engine->core.setAmbient(tint, lift));
}

StrataStatus strata_set_point_lights(StrataEngine* engine, const StrataPointLight* lights, int32_t count) {
    if (!engine) return invalid("engine must not be NULL");
    if (count < 0 || count > STRATA_MAX_POINT_LIGHTS || (count > 0 && !lights)) {
        return invalid("count must be 0..STRATA_MAX_POINT_LIGHTS, with lights when it is not 0");
    }
    return result(engine, engine->core.setLamps(lights, static_cast<size_t>(count)));
}

StrataStatus strata_set_sun_intensity(StrataEngine* engine, float intensity, const float tint[3]) {
    if (!engine) return invalid("engine must not be NULL");
    return result(engine, engine->core.setSunIntensity(intensity, tint));
}

StrataStatus strata_begin_frame(StrataEngine* engine, const StrataFrameDesc* desc) {
    if (!engine || !desc) return invalid("engine and desc must not be NULL");
    return result(engine, engine->core.beginFrame(*desc));
}

StrataStatus strata_submit_primitives(StrataEngine* engine, const StrataRenderItem* items, int32_t count) {
    if (!engine) return invalid("engine is NULL");
    if (count < 0 || (count > 0 && !items)) return invalid("items is NULL or count is negative");
    return result(engine, engine->core.submit(items, static_cast<size_t>(count)));
}

StrataStatus strata_end_frame(StrataEngine* engine) {
    if (!engine) return invalid("engine is NULL");
    return result(engine, engine->core.endFrame());
}

StrataStatus strata_get_frame_stats(const StrataEngine* engine, StrataFrameStats* out) {
    if (!engine || !out) return invalid("engine and out must not be NULL");
    *out = engine->core.stats();
    return STRATA_OK;
}

StrataStatus strata_read_pixels_rgba8(StrataEngine* engine, uint8_t* dst, int32_t capacity_bytes, int32_t* out_width,
                                      int32_t* out_height) {
    if (!engine || !dst || !out_width || !out_height) {
        return invalid("engine, dst, out_width and out_height must not be NULL");
    }
    const int width = engine->core.width(), height = engine->core.height();
    *out_width = width;
    *out_height = height;
    if (static_cast<long long>(capacity_bytes) < 4LL * width * height) return invalid("dst is too small");
    uint8_t palette[768];
    strata::render::simple::writePalette(palette);
    for (int y = 0; y < height; ++y) {
        const uint8_t* row = engine->core.picture() + static_cast<size_t>(y) * static_cast<size_t>(engine->core.stride());
        for (int x = 0; x < width; ++x, dst += 4) {
            std::copy_n(palette + 3 * row[x], 3, dst);
            dst[3] = 255;
        }
    }
    return STRATA_OK;
}

int32_t strata_supports(const StrataEngine* engine, int32_t feature) {
    if (!engine) return 0;
    return feature == STRATA_FEATURE_PRIMITIVES || feature == STRATA_FEATURE_SUN_SHADOWS ||
                   feature == STRATA_FEATURE_SKY_AND_FOG || feature == STRATA_FEATURE_INDEXED_PICTURE
               ? 1
               : 0;
}

StrataStatus strata_set_indexed_target(StrataEngine* engine, uint8_t* pixels, int32_t capacity_bytes,
                                       int32_t stride_bytes) {
    if (!engine) return invalid("engine is NULL");
    if (capacity_bytes < 0) return invalid("capacity_bytes is negative");
    return result(engine, engine->core.setTarget(pixels, static_cast<size_t>(capacity_bytes), stride_bytes));
}

StrataStatus strata_set_triangle_output(StrataEngine* engine, StrataTriangleOutput output, void* user) {
    if (!engine) return invalid("engine is NULL");
    engine->core.setTriangleOutput(output, user);
    return STRATA_OK;
}

StrataStatus strata_set_scene_output(StrataEngine* engine, const StrataSceneOutput* output) {
    if (!engine) return invalid("engine is NULL");
    return result(engine, engine->core.setSceneOutput(output));
}

StrataStatus strata_get_indexed_picture(StrataEngine* engine, const uint8_t** out_pixels, int32_t* out_width,
                                        int32_t* out_height, int32_t* out_stride_bytes) {
    if (!engine || !out_pixels || !out_width || !out_height || !out_stride_bytes) {
        return invalid("engine, out_pixels, out_width, out_height and out_stride_bytes must not be NULL");
    }
    *out_pixels = engine->core.picture();
    *out_width = engine->core.width();
    *out_height = engine->core.height();
    *out_stride_bytes = engine->core.stride();
    return STRATA_OK;
}

StrataStatus strata_get_indexed_palette(StrataEngine* engine, uint8_t* dst, int32_t capacity_bytes) {
    if (!engine || !dst) return invalid("engine and dst must not be NULL");
    if (capacity_bytes < 768) return invalid("the palette needs 768 bytes");
    strata::render::simple::writePalette(dst);
    return STRATA_OK;
}

StrataStatus strata_get_raster_counts(const StrataEngine* engine, uint32_t out_counts[4]) {
    if (!engine || !out_counts) return invalid("engine and out_counts must not be NULL");
    const strata::render::simple::FillCounts& c = engine->core.fillCounts();
    out_counts[0] = c.polygons;
    out_counts[1] = c.spans;
    out_counts[2] = c.words;
    out_counts[3] = c.bytes;
    return STRATA_OK;
}

/* ---- what the simple renderer does not do ---- */

int32_t strata_poll_event(StrataEngine*, StrataEvent*) { return 0; }
StrataStatus strata_push_event(StrataEngine*, const StrataEvent*) { return unsupported(); }
StrataStatus strata_frame_seconds(StrataEngine*, double*) { return unsupported(); }
int32_t strata_is_driven(const StrataEngine*) { return 0; }
StrataStatus strata_solar_position(double, double, double, StrataSolarPosition*) { return unsupported(); }
StrataStatus strata_set_spot_lights(StrataEngine* engine, const StrataSpotLight*, int32_t count) { return nothing(engine, count > 0); }
StrataStatus strata_set_light_culling(StrataEngine* engine, int32_t mode) { return nothing(engine, mode != STRATA_LIGHT_CULLING_NONE); }
StrataStatus strata_set_overlay_order(StrataEngine*, int32_t) { return unsupported(); }
StrataStatus strata_set_host_target(StrataEngine*, uint32_t, int32_t, int32_t, int32_t) { return unsupported(); }
StrataStatus strata_set_near_clip_ring(StrataEngine*, float) { return unsupported(); }
StrataStatus strata_get_light_stats(const StrataEngine*, StrataLightStats*) { return unsupported(); }
StrataStatus strata_set_color_output(StrataEngine* engine, uint32_t flags, float) { return nothing(engine, flags != 0); }
StrataStatus strata_set_post_fx(StrataEngine* engine, const StrataPostFx* fx) { return nothing(engine, fx != nullptr && fx->flags != 0); }
StrataStatus strata_set_terrain(StrataEngine* engine, const StrataTerrainTile* tile) { return nothing(engine, tile != nullptr); }
StrataStatus strata_add_mesh(StrataEngine*, const StrataMesh*, uint32_t*) { return unsupported(); }
StrataStatus strata_remove_mesh(StrataEngine*, uint32_t) { return unsupported(); }
StrataStatus strata_clear_meshes(StrataEngine* engine) { return nothing(engine, false); }
StrataStatus strata_create_texture_rgba8(StrataEngine*, int32_t, int32_t, const uint8_t*, uint32_t, uint32_t*) { return unsupported(); }
StrataStatus strata_update_texture_rgba8(StrataEngine*, uint32_t, int32_t, int32_t, int32_t, int32_t, const uint8_t*) { return unsupported(); }
StrataStatus strata_destroy_texture(StrataEngine*, uint32_t) { return unsupported(); }
StrataStatus strata_add_textured_mesh(StrataEngine*, const StrataTexturedMesh*, uint32_t*) { return unsupported(); }
StrataStatus strata_set_mesh_transform(StrataEngine*, uint32_t, const float[16]) { return unsupported(); }
StrataStatus strata_set_mesh_visible(StrataEngine*, uint32_t, int32_t) { return unsupported(); }
StrataStatus strata_set_mesh_material(StrataEngine*, uint32_t, const StrataMaterial*) { return unsupported(); }
StrataStatus strata_add_instanced_mesh(StrataEngine*, const StrataTexturedMesh*, uint32_t, uint32_t*) { return unsupported(); }
StrataStatus strata_set_mesh_instances(StrataEngine*, uint32_t, const StrataMeshInstance*, uint32_t) { return unsupported(); }
StrataStatus strata_raycast_meshes(StrataEngine*, const float[3], const float[3], float, StrataRayHit*) { return unsupported(); }
StrataStatus strata_set_relative_mouse_mode(StrataEngine*, int32_t) { return unsupported(); }
StrataStatus strata_set_fullscreen(StrataEngine*, int32_t) { return unsupported(); }
int32_t strata_is_fullscreen(const StrataEngine*) { return 0; }
StrataStatus strata_submit_lines(StrataEngine* engine, const StrataLineVertex*, int32_t count) { return nothing(engine, count > 0); }
StrataStatus strata_submit_points(StrataEngine* engine, const StrataPoint*, int32_t count) { return nothing(engine, count > 0); }
StrataStatus strata_submit_text(StrataEngine* engine, const StrataText*, int32_t count) { return nothing(engine, count > 0); }
StrataStatus strata_submit_lines_ex(StrataEngine* engine, const StrataLineVertex*, int32_t count, uint32_t) { return nothing(engine, count > 0); }
StrataStatus strata_submit_rects(StrataEngine* engine, const StrataRect*, int32_t count) { return nothing(engine, count > 0); }
StrataStatus strata_submit_wide_lines(StrataEngine* engine, const StrataWideLineVertex*, int32_t count, uint32_t) { return nothing(engine, count > 0); }
StrataStatus strata_submit_world_text(StrataEngine* engine, const StrataText*, const float*, int32_t count) { return nothing(engine, count > 0); }
StrataStatus strata_read_depth_f32(StrataEngine*, float*, int32_t, int32_t*, int32_t*) { return unsupported(); }
StrataStatus strata_save_screenshot_png(StrataEngine*, const char*) { return unsupported(); }

}  // extern "C"
