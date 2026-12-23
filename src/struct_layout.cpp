// The size and field offsets of every struct that crosses the C ABI, behind
// strata_struct_size and strata_struct_field_offset.
#include "struct_layout.hpp"

#include <cstddef>

#include "strata/strata.h"

namespace strata::layout {
namespace {

// One table drives both strata_struct_size and strata_struct_field_offset.
#define STRATA_OFFSET(type, field) static_cast<int32_t>(offsetof(type, field))

const int32_t kRenderItemFields[] = {
    STRATA_OFFSET(StrataRenderItem, kind), STRATA_OFFSET(StrataRenderItem, position),
    STRATA_OFFSET(StrataRenderItem, scale), STRATA_OFFSET(StrataRenderItem, color)};
const int32_t kEngineDescFields[] = {
    STRATA_OFFSET(StrataEngineDesc, struct_size), STRATA_OFFSET(StrataEngineDesc, abi_version),
    STRATA_OFFSET(StrataEngineDesc, surface),     STRATA_OFFSET(StrataEngineDesc, width),
    STRATA_OFFSET(StrataEngineDesc, height),      STRATA_OFFSET(StrataEngineDesc, flags),
    STRATA_OFFSET(StrataEngineDesc, title),       STRATA_OFFSET(StrataEngineDesc, get_proc_address),
    STRATA_OFFSET(StrataEngineDesc, get_proc_address_user)};
const int32_t kCameraFields[] = {STRATA_OFFSET(StrataCamera, view), STRATA_OFFSET(StrataCamera, projection),
                                 STRATA_OFFSET(StrataCamera, eye), STRATA_OFFSET(StrataCamera, near_plane),
                                 STRATA_OFFSET(StrataCamera, far_plane)};
const int32_t kLightingFields[] = {
    STRATA_OFFSET(StrataLighting, mode),           STRATA_OFFSET(StrataLighting, legacy_direction),
    STRATA_OFFSET(StrataLighting, legacy_ambient), STRATA_OFFSET(StrataLighting, time_of_day),
    STRATA_OFFSET(StrataLighting, latitude_degrees), STRATA_OFFSET(StrataLighting, cascade_count),
    STRATA_OFFSET(StrataLighting, shadow_map_size), STRATA_OFFSET(StrataLighting, shadow_distance),
    STRATA_OFFSET(StrataLighting, split_lambda),   STRATA_OFFSET(StrataLighting, fog)};
const int32_t kFrameDescFields[] = {STRATA_OFFSET(StrataFrameDesc, clear_flags),
                                    STRATA_OFFSET(StrataFrameDesc, clear_color)};
const int32_t kFrameStatsFields[] = {
    STRATA_OFFSET(StrataFrameStats, draw_calls),      STRATA_OFFSET(StrataFrameStats, instances),
    STRATA_OFFSET(StrataFrameStats, instances_per_kind), STRATA_OFFSET(StrataFrameStats, items_rejected),
    STRATA_OFFSET(StrataFrameStats, shadow_cascades), STRATA_OFFSET(StrataFrameStats, cpu_ms_shadow),
    STRATA_OFFSET(StrataFrameStats, cpu_ms_opaque),   STRATA_OFFSET(StrataFrameStats, cpu_ms_sky),
    STRATA_OFFSET(StrataFrameStats, cpu_ms_frame),    STRATA_OFFSET(StrataFrameStats, gpu_finish_ms)};
const int32_t kEventFields[] = {
    STRATA_OFFSET(StrataEvent, type),   STRATA_OFFSET(StrataEvent, scancode), STRATA_OFFSET(StrataEvent, modifiers),
    STRATA_OFFSET(StrataEvent, repeat), STRATA_OFFSET(StrataEvent, button),   STRATA_OFFSET(StrataEvent, width),
    STRATA_OFFSET(StrataEvent, height), STRATA_OFFSET(StrataEvent, x),        STRATA_OFFSET(StrataEvent, y),
    STRATA_OFFSET(StrataEvent, dx),     STRATA_OFFSET(StrataEvent, dy),       STRATA_OFFSET(StrataEvent, text)};
const int32_t kPointLightFields[] = {
    STRATA_OFFSET(StrataPointLight, position), STRATA_OFFSET(StrataPointLight, range),
    STRATA_OFFSET(StrataPointLight, color),    STRATA_OFFSET(StrataPointLight, intensity),
    STRATA_OFFSET(StrataPointLight, flags)};
const int32_t kTerrainTileFields[] = {
    STRATA_OFFSET(StrataTerrainTile, origin),    STRATA_OFFSET(StrataTerrainTile, cell_size),
    STRATA_OFFSET(StrataTerrainTile, samples_x), STRATA_OFFSET(StrataTerrainTile, samples_z),
    STRATA_OFFSET(StrataTerrainTile, heights),   STRATA_OFFSET(StrataTerrainTile, colors),
    STRATA_OFFSET(StrataTerrainTile, color)};
const int32_t kMeshFields[] = {
    STRATA_OFFSET(StrataMesh, positions),    STRATA_OFFSET(StrataMesh, normals),
    STRATA_OFFSET(StrataMesh, colors),       STRATA_OFFSET(StrataMesh, indices),
    STRATA_OFFSET(StrataMesh, vertex_count), STRATA_OFFSET(StrataMesh, index_count),
    STRATA_OFFSET(StrataMesh, color)};
const int32_t kLineVertexFields[] = {STRATA_OFFSET(StrataLineVertex, position), STRATA_OFFSET(StrataLineVertex, color)};
const int32_t kPointFields[] = {STRATA_OFFSET(StrataPoint, position), STRATA_OFFSET(StrataPoint, size_pixels),
                                STRATA_OFFSET(StrataPoint, world_diameter), STRATA_OFFSET(StrataPoint, color),
                                STRATA_OFFSET(StrataPoint, flags)};
const int32_t kTextFields[] = {STRATA_OFFSET(StrataText, x),     STRATA_OFFSET(StrataText, y),
                               STRATA_OFFSET(StrataText, pixel_size), STRATA_OFFSET(StrataText, flags),
                               STRATA_OFFSET(StrataText, color), STRATA_OFFSET(StrataText, utf8)};

const int32_t kSolarPositionFields[] = {
    STRATA_OFFSET(StrataSolarPosition, to_sun),           STRATA_OFFSET(StrataSolarPosition, elevation_degrees),
    STRATA_OFFSET(StrataSolarPosition, azimuth_degrees),  STRATA_OFFSET(StrataSolarPosition, declination_degrees),
    STRATA_OFFSET(StrataSolarPosition, hour_angle_degrees),
    STRATA_OFFSET(StrataSolarPosition, equation_of_time_minutes)};

const int32_t kRayHitFields[] = {STRATA_OFFSET(StrataRayHit, mesh_id), STRATA_OFFSET(StrataRayHit, triangle),
                                 STRATA_OFFSET(StrataRayHit, distance), STRATA_OFFSET(StrataRayHit, point),
                                 STRATA_OFFSET(StrataRayHit, normal)};

const int32_t kTexturedMeshFields[] = {STRATA_OFFSET(StrataTexturedMesh, mesh), STRATA_OFFSET(StrataTexturedMesh, uvs),
                                       STRATA_OFFSET(StrataTexturedMesh, texture),
                                       STRATA_OFFSET(StrataTexturedMesh, flags)};

const int32_t kRectFields[] = {STRATA_OFFSET(StrataRect, x),     STRATA_OFFSET(StrataRect, y),
                               STRATA_OFFSET(StrataRect, width), STRATA_OFFSET(StrataRect, height),
                               STRATA_OFFSET(StrataRect, color)};

const int32_t kWideLineVertexFields[] = {
    STRATA_OFFSET(StrataWideLineVertex, position), STRATA_OFFSET(StrataWideLineVertex, color),
    STRATA_OFFSET(StrataWideLineVertex, width_pixels), STRATA_OFFSET(StrataWideLineVertex, world_width)};

const int32_t kMaterialFields[] = {
    STRATA_OFFSET(StrataMaterial, alpha_cutoff),     STRATA_OFFSET(StrataMaterial, emissive),
    STRATA_OFFSET(StrataMaterial, emissive_strength), STRATA_OFFSET(StrataMaterial, emissive_texture),
    STRATA_OFFSET(StrataMaterial, normal_texture),   STRATA_OFFSET(StrataMaterial, normal_scale),
    STRATA_OFFSET(StrataMaterial, flags)};

const int32_t kSpotLightFields[] = {
    STRATA_OFFSET(StrataSpotLight, position),           STRATA_OFFSET(StrataSpotLight, range),
    STRATA_OFFSET(StrataSpotLight, direction),          STRATA_OFFSET(StrataSpotLight, intensity),
    STRATA_OFFSET(StrataSpotLight, color),              STRATA_OFFSET(StrataSpotLight, inner_cone_degrees),
    STRATA_OFFSET(StrataSpotLight, outer_cone_degrees), STRATA_OFFSET(StrataSpotLight, flags)};

const int32_t kLightStatsFields[] = {
    STRATA_OFFSET(StrataLightStats, mode),           STRATA_OFFSET(StrataLightStats, point_lights),
    STRATA_OFFSET(StrataLightStats, spot_lights),    STRATA_OFFSET(StrataLightStats, lights_in_view),
    STRATA_OFFSET(StrataLightStats, clusters),       STRATA_OFFSET(StrataLightStats, clusters_lit),
    STRATA_OFFSET(StrataLightStats, light_references), STRATA_OFFSET(StrataLightStats, max_lights_per_cluster),
    STRATA_OFFSET(StrataLightStats, clusters_overflowed), STRATA_OFFSET(StrataLightStats, cpu_ms_culling)};
const int32_t kPostFxFields[] = {
    STRATA_OFFSET(StrataPostFx, flags),         STRATA_OFFSET(StrataPostFx, bloom_threshold),
    STRATA_OFFSET(StrataPostFx, bloom_intensity), STRATA_OFFSET(StrataPostFx, bloom_radius),
    STRATA_OFFSET(StrataPostFx, ssao_radius),   STRATA_OFFSET(StrataPostFx, ssao_strength),
    STRATA_OFFSET(StrataPostFx, vignette_strength), STRATA_OFFSET(StrataPostFx, vignette_radius)};
const int32_t kMeshInstanceFields[] = {STRATA_OFFSET(StrataMeshInstance, model),
                                       STRATA_OFFSET(StrataMeshInstance, tint)};

#define STRATA_TABLE(type, fields) \
    FieldTable { static_cast<int32_t>(sizeof(type)), fields, static_cast<int32_t>(sizeof(fields) / sizeof(fields[0])) }

}  // namespace

const FieldTable* fieldTable(int32_t structId) {
    static const FieldTable tables[] = {
        STRATA_TABLE(StrataRenderItem, kRenderItemFields), STRATA_TABLE(StrataEngineDesc, kEngineDescFields),
        STRATA_TABLE(StrataCamera, kCameraFields),         STRATA_TABLE(StrataLighting, kLightingFields),
        STRATA_TABLE(StrataFrameDesc, kFrameDescFields),   STRATA_TABLE(StrataFrameStats, kFrameStatsFields),
        STRATA_TABLE(StrataEvent, kEventFields),           STRATA_TABLE(StrataPointLight, kPointLightFields),
        STRATA_TABLE(StrataTerrainTile, kTerrainTileFields), STRATA_TABLE(StrataMesh, kMeshFields),
        STRATA_TABLE(StrataLineVertex, kLineVertexFields), STRATA_TABLE(StrataPoint, kPointFields),
        STRATA_TABLE(StrataText, kTextFields),             STRATA_TABLE(StrataSolarPosition, kSolarPositionFields),
        STRATA_TABLE(StrataTexturedMesh, kTexturedMeshFields), STRATA_TABLE(StrataRayHit, kRayHitFields),
        STRATA_TABLE(StrataRect, kRectFields),             STRATA_TABLE(StrataWideLineVertex, kWideLineVertexFields),
        STRATA_TABLE(StrataMaterial, kMaterialFields),     STRATA_TABLE(StrataSpotLight, kSpotLightFields),
        STRATA_TABLE(StrataLightStats, kLightStatsFields),
        STRATA_TABLE(StrataMeshInstance, kMeshInstanceFields), STRATA_TABLE(StrataPostFx, kPostFxFields)};
    if (structId < 0 || structId >= static_cast<int32_t>(sizeof tables / sizeof tables[0])) return nullptr;
    return &tables[structId];
}

}  // namespace strata::layout
