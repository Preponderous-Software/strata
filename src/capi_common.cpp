// The C ABI's functions that need no engine, and the last error's text. No
// exceptions and, under STRATA_SIMPLE_ONLY, no threads.
#include "capi_common.hpp"

#include <cmath>
#include <cstdio>

#include "strata/strata.hpp"

#ifndef STRATA_VERSION_STRING
#define STRATA_VERSION_STRING "0.0.0"
#endif

namespace {

#if defined(STRATA_SIMPLE_ONLY)
char g_lastError[256];
#else
thread_local char g_lastError[1280];
#endif

}  // namespace

namespace strata::capi {

void setError(const char* message) { std::snprintf(g_lastError, sizeof g_lastError, "%s", message); }

StrataStatus invalid(const char* message) {
    setError(message);
    return STRATA_ERROR_INVALID_ARGUMENT;
}

}  // namespace strata::capi

using strata::capi::invalid;

extern "C" {

uint32_t strata_abi_version(void) { return STRATA_ABI_VERSION; }

uint32_t strata_abi_minor(void) { return STRATA_ABI_MINOR; }

const char* strata_version_string(void) { return STRATA_VERSION_STRING; }

int32_t strata_struct_size(int32_t struct_id) {
    const strata::layout::FieldTable* table = strata::layout::fieldTable(struct_id);
    return table ? table->size : -1;
}

int32_t strata_struct_field_offset(int32_t struct_id, int32_t field_id) {
    const strata::layout::FieldTable* table = strata::layout::fieldTable(struct_id);
    if (!table || field_id < 0 || field_id >= table->count) return -1;
    return table->offsets[field_id];
}

const char* strata_status_string(StrataStatus status) {
    switch (status) {
        case STRATA_OK: return "ok";
        case STRATA_ERROR_INVALID_ARGUMENT: return "invalid argument";
        case STRATA_ERROR_ABI_MISMATCH: return "ABI mismatch";
        case STRATA_ERROR_PLATFORM: return "platform error";
        case STRATA_ERROR_GPU: return "GPU error";
        case STRATA_ERROR_IO: return "I/O error";
        case STRATA_ERROR_INVALID_STATE: return "invalid state";
        case STRATA_ERROR_UNSUPPORTED: return "unsupported";
        case STRATA_ERROR_INTERNAL: return "internal error";
        default: return "unknown status";
    }
}

StrataStatus strata_camera_look_at(const float eye[3], const float target[3], const float up[3], float fov_y_degrees,
                                   float aspect, float near_plane, float far_plane, StrataCamera* out) {
    if (!eye || !target || !up || !out) return invalid("eye, target, up and out must not be NULL");
    if (!(fov_y_degrees > 0.0f && fov_y_degrees < 180.0f) || !(aspect > 0.0f) || !(near_plane > 0.0f) ||
        !(far_plane > near_plane)) {
        return invalid("need 0 < fov < 180, aspect > 0 and 0 < near < far");
    }
    *out = strata::cameraLookAt(eye, target, up, fov_y_degrees, aspect, near_plane, far_plane);
    return STRATA_OK;
}

StrataStatus strata_camera_ortho(const float eye[3], const float target[3], const float up[3], float half_height,
                                 float aspect, float near_plane, float far_plane, StrataCamera* out) {
    if (!eye || !target || !up || !out) return invalid("eye, target, up and out must not be NULL");
    if (!(half_height > 0.0f) || !std::isfinite(half_height) || !(aspect > 0.0f) || !std::isfinite(aspect) ||
        !(near_plane > 0.0f) || !(far_plane > near_plane) || !std::isfinite(far_plane)) {
        return invalid("need half_height > 0, aspect > 0 and 0 < near < far, all finite");
    }
    *out = strata::cameraOrtho(eye, target, up, half_height, aspect, near_plane, far_plane);
    return STRATA_OK;
}

StrataStatus strata_lighting_defaults(int32_t mode, StrataLighting* out) {
    if (!out) return invalid("out is NULL");
    if (mode != STRATA_LIGHTING_LEGACY && mode != STRATA_LIGHTING_SUN && mode != STRATA_LIGHTING_SPACE) {
        return invalid("unknown lighting mode");
    }
    *out = strata::lightingDefaults(mode);
    return STRATA_OK;
}

const char* strata_last_error(void) { return g_lastError; }

}  // extern "C"
