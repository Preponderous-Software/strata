// kit_abi_floor.h: force-included (-include) into a build of the web kit's
// example scene, so the kit is compiled as it would be against the 0.7.0
// library's strata.h (ABI 1.12). docs/WEB.md promises that a vendored kit
// compiles its newer-ABI parts out; this keeps the promise checked.
//
// The current strata.h is included first (its include guard then skips the
// kit's own #include), STRATA_ABI_MINOR is lowered to 12, and every name added
// after ABI 1.12 is poisoned: any use outside an `#if STRATA_ABI_MINOR >= n`
// guard is a compile error. A name added to strata.h in a later minor belongs
// in the list below.
#ifndef STRATA_KIT_ABI_FLOOR_H
#define STRATA_KIT_ABI_FLOOR_H

#include "strata/strata.h"

#undef STRATA_ABI_MINOR
#define STRATA_ABI_MINOR 12u

// Macros are undefined first: poisoning a defined macro is itself a warning.
#undef STRATA_LINES_ROUND_CAPS
#undef STRATA_MESH_COLORS_RGBA
#undef STRATA_MESH_FLAT_NORMALS
#undef STRATA_TEXTURE_SRGB
#undef STRATA_MATERIAL_DOUBLE_SIDED
#undef STRATA_MAX_SPOT_LIGHTS
#undef STRATA_SPOT_LIGHT_CAST_SHADOWS
#undef STRATA_OUTPUT_SRGB
#undef STRATA_OUTPUT_TONEMAP_REINHARD
#undef STRATA_OUTPUT_TONEMAP_ACES
#undef STRATA_MAX_CLUSTERED_LIGHTS
#undef STRATA_TEXT_DEPTH_TEST
#undef STRATA_MAX_LIGHTS_PER_CLUSTER
#undef STRATA_MAX_MESH_INSTANCES
#undef STRATA_SHADOW_DISTANCE_FIT
// ABI 1.13
#pragma GCC poison StrataWideLineVertex strata_submit_wide_lines STRATA_LINES_ROUND_CAPS
#pragma GCC poison STRATA_STRUCT_WIDE_LINE_VERTEX
// ABI 1.14
#pragma GCC poison strata_project_point strata_submit_world_text
// ABI 1.15
#pragma GCC poison STRATA_MESH_COLORS_RGBA
// ABI 1.16
#pragma GCC poison strata_set_ambient strata_set_sun_intensity
// ABI 1.18
#pragma GCC poison STRATA_FLAG_NO_HOST_STATE
// ABI 1.19
#pragma GCC poison strata_set_mesh_visible STRATA_MESH_FLAT_NORMALS
// ABI 1.20
#pragma GCC poison StrataMaterial strata_set_mesh_material STRATA_MATERIAL_DOUBLE_SIDED STRATA_TEXTURE_SRGB
#pragma GCC poison StrataSpotLight strata_set_spot_lights STRATA_MAX_SPOT_LIGHTS STRATA_SPOT_LIGHT_CAST_SHADOWS
#pragma GCC poison strata_camera_ortho strata_set_color_output STRATA_OUTPUT_SRGB STRATA_OUTPUT_TONEMAP_REINHARD
#pragma GCC poison STRATA_OUTPUT_TONEMAP_ACES STRATA_STRUCT_MATERIAL STRATA_STRUCT_SPOT_LIGHT
// ABI 1.21
#pragma GCC poison strata_set_light_culling strata_get_light_stats StrataLightStats STRATA_STRUCT_LIGHT_STATS
// ABI 1.26
#pragma GCC poison strata_set_host_target strata_set_near_clip_ring STRATA_DEPTH_GL STRATA_DEPTH_ZERO_ONE
#pragma GCC poison STRATA_DEPTH_REVERSED_Z
// ABI 1.27
#pragma GCC poison StrataPostFx strata_set_post_fx
// ABI 1.28
#pragma GCC poison STRATA_FLAG_SIMPLE_NIGHT STRATA_FLAG_SIMPLE_RENDERER strata_supports strata_set_indexed_target strata_get_indexed_picture
#pragma GCC poison strata_get_indexed_palette strata_get_raster_counts strata_set_triangle_output
#pragma GCC poison STRATA_STRUCT_POST_FX
// ABI 1.25
#pragma GCC poison STRATA_TEXT_DEPTH_TEST
#pragma GCC poison STRATA_LIGHT_CULLING_NONE STRATA_LIGHT_CULLING_CLUSTERED STRATA_MAX_CLUSTERED_LIGHTS
#pragma GCC poison STRATA_MAX_LIGHTS_PER_CLUSTER
// ABI 1.22
#pragma GCC poison StrataMeshInstance strata_add_instanced_mesh strata_set_mesh_instances
#pragma GCC poison STRATA_MAX_MESH_INSTANCES STRATA_STRUCT_MESH_INSTANCE
// ABI 1.23
#pragma GCC poison STRATA_SHADOW_DISTANCE_FIT
// ABI 1.24
#pragma GCC poison strata_set_overlay_order STRATA_OVERLAY_ORDER_RECTS_FIRST STRATA_OVERLAY_ORDER_SUBMISSION

#endif  // STRATA_KIT_ABI_FLOOR_H
// ABI 1.31
#pragma GCC poison strata_set_parallel strata_set_scene_placement StrataRangeJob StrataParallelRun
