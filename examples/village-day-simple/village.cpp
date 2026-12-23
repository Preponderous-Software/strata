#include "village.hpp"

#include <cmath>
#include <cstring>

namespace village {
namespace {

constexpr float kDaySeconds = 40.0f;

// A decimal number such as -12.5 (no exponent: the scene files have none).
// strtof works in 128-bit floats in some C libraries, which takes seconds here.
bool readNumber(const char*& p, float& value) {
    const char* s = p;
    while (*s == ' ' || *s == '\t' || *s == '\r') ++s;
    const bool negative = *s == '-';
    if (*s == '-' || *s == '+') ++s;
    uint32_t digits = 0;
    float scale = 1.0f;
    bool any = false, fraction = false;
    for (;; ++s) {
        if (*s >= '0' && *s <= '9') {
            any = true;
            if (digits < 100000000u) {
                digits = digits * 10u + static_cast<uint32_t>(*s - '0');
                if (fraction) scale *= 10.0f;
            } else if (!fraction) {
                scale /= 10.0f;
            }
        } else if (*s == '.' && !fraction) {
            fraction = true;
        } else {
            break;
        }
    }
    if (!any) return false;
    value = static_cast<float>(digits) / scale;
    if (negative) value = -value;
    p = s;
    return true;
}

// Reads "item <kind> x y z  sx sy sz  r g b [a]" lines; everything else is
// skipped. No iostreams and no exceptions.
void parseItems(const char* text, size_t length, std::vector<StrataRenderItem>& items) {
    const char* const names[STRATA_PRIMITIVE_KIND_COUNT] = {"cube", "capsule", "cylinder", "sphere"};
    char line[256];
    for (size_t at = 0; at < length;) {
        size_t n = 0;
        for (; at < length && text[at] != '\n'; ++at) {
            if (n + 1 < sizeof line) line[n++] = text[at];
        }
        ++at;
        line[n] = '\0';
        if (char* comment = std::strchr(line, '#')) *comment = '\0';
        if (std::strncmp(line, "item ", 5) != 0) continue;
        const char* p = line + 5;
        while (*p == ' ') ++p;
        StrataRenderItem item{};
        item.kind = -1;
        for (int k = 0; k < STRATA_PRIMITIVE_KIND_COUNT; ++k) {
            const size_t len = std::strlen(names[k]);
            if (std::strncmp(p, names[k], len) == 0 && p[len] == ' ') {
                item.kind = k;
                p += len;
                break;
            }
        }
        float v[10] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1};  // position, scale, colour
        int fields = 0;
        for (; fields < 10; ++fields) {
            if (!readNumber(p, v[fields])) break;
        }
        if (item.kind < 0 || fields < 9) continue;
        std::memcpy(item.position, v, sizeof item.position);
        std::memcpy(item.scale, v + 3, sizeof item.scale);
        std::memcpy(item.color, v + 6, sizeof item.color);
        items.push_back(item);
    }
}

}  // namespace

Village::~Village() { strata_destroy(engine_); }

bool Village::start(const char* sceneText, size_t length, int width, int height) {
    parseItems(sceneText, length, items_);
    StrataEngineDesc desc{};
    desc.struct_size = sizeof desc;
    desc.abi_version = STRATA_ABI_VERSION;
    desc.surface = STRATA_SURFACE_HEADLESS;
    desc.flags = STRATA_FLAG_SIMPLE_RENDERER;
    desc.width = width;
    desc.height = height;
    width_ = width;
    height_ = height;
    return !items_.empty() && strata_abi_minor() >= 28 && strata_create(&desc, &engine_) == STRATA_OK;
}

void Village::step(float seconds) {
    if (paused_) return;
    time_ += seconds / kDaySeconds;
    time_ -= std::floor(time_);
    drift_ += seconds * 0.05f;
}

void Village::setTimeOfDay(float timeOfDay) { time_ = timeOfDay - std::floor(timeOfDay); }

void Village::zoom(float factor) {
    if (!(factor > 0.0f)) return;
    distance_ = std::fmin(std::fmax(distance_ / factor, 12.0f), 120.0f);
}

bool Village::resize(int width, int height) {
    if (strata_resize(engine_, width, height) != STRATA_OK) return false;
    width_ = width;
    height_ = height;
    return true;
}

bool Village::draw(uint8_t* pixels, int32_t capacity, int32_t stride) {
    if (width_ <= 0 || height_ <= 0) return true;
    handed_ = false;
    return strata_set_scene_output(engine_, nullptr) == STRATA_OK &&
           strata_set_triangle_output(engine_, nullptr, nullptr) == STRATA_OK &&
           strata_set_indexed_target(engine_, pixels, capacity, stride) == STRATA_OK && frame();
}

bool Village::drawTriangles(StrataTriangleOutput output, void* user) {
    if (width_ <= 0 || height_ <= 0) return true;
    handed_ = false;
    return strata_set_scene_output(engine_, nullptr) == STRATA_OK &&
           strata_set_triangle_output(engine_, output, user) == STRATA_OK && frame();
}

bool Village::drawScene(const StrataSceneOutput& output) {
    if (width_ <= 0 || height_ <= 0) return true;
    // The items never change: handed over once, the engine keeps them.
    StrataSceneOutput keeping = output;
    keeping.keep_items = 1;
    if (strata_set_scene_output(engine_, &keeping) != STRATA_OK) return false;
    const bool handed = handed_;
    handed_ = true;
    return frame(!handed);
}

bool Village::frame(bool submit) {
    // The orbit of examples/village-day.
    const float angle = 2.356f + 0.35f * std::sin(drift_) + turned_;
    const float height = distance_ * (19.0f / 50.0f);
    const float eye[3] = {distance_ * std::cos(angle), height, distance_ * std::sin(angle) - 4.0f};
    const float target[3] = {0.0f, 0.0f, -4.0f};
    const float up[3] = {0.0f, 1.0f, 0.0f};
    StrataCamera camera{};
    StrataLighting lighting{};
    StrataFrameDesc desc{};
    desc.clear_flags = STRATA_CLEAR_COLOR | STRATA_CLEAR_DEPTH | STRATA_CLEAR_SKY;
    desc.clear_color[3] = 1.0f;
    if (strata_camera_look_at(eye, target, up, 60.0f, static_cast<float>(width_) / static_cast<float>(height_), 0.3f,
                              400.0f, &camera) != STRATA_OK ||
        strata_lighting_defaults(STRATA_LIGHTING_SUN, &lighting) != STRATA_OK) {
        return false;
    }
    lighting.time_of_day = time_;
    // The campfire and two lamps of examples/village-day, softer and warmer (a
    // colour here is cut off at full), up and down in steps:
    // each step is worked out for every face they reach.
    const float night = std::fmin(std::fmax(std::fmax((time_ - 0.72f) / 0.08f, (0.28f - time_) / 0.08f), 0.0f), 1.0f);
    const float n = std::floor(night * 6.0f + 0.5f) / 6.0f;
    const StrataPointLight lamps[3] = {
        {{-2.0f, 1.6f, 4.5f}, 16.0f, {1.0f, 0.36f, 0.1f}, 3.4f * n, 0u},
        {{-11.0f, 2.8f, -4.0f}, 10.0f, {1.0f, 0.52f, 0.22f}, 2.4f * n, 0u},
        {{7.5f, 2.8f, -4.5f}, 10.0f, {1.0f, 0.52f, 0.22f}, 2.4f * n, 0u},
    };
    if (strata_set_point_lights(engine_, lamps, 3) != STRATA_OK) return false;
    // Moonlight for the eye: a night drawn as dark as it is shows nothing.
    const float dark = std::fmin(std::fmax(0.3f + 2.0f * std::cos(6.2832f * time_), 0.0f), 1.0f);
    const float moon[3] = {0.13f * dark, 0.16f * dark, 0.30f * dark};
    return strata_set_ambient(engine_, nullptr, moon) == STRATA_OK && strata_set_camera(engine_, &camera) == STRATA_OK && strata_set_lighting(engine_, &lighting) == STRATA_OK &&
           strata_begin_frame(engine_, &desc) == STRATA_OK &&
           (!submit ||
            strata_submit_primitives(engine_, items_.data(), static_cast<int32_t>(items_.size())) == STRATA_OK) &&
           strata_end_frame(engine_) == STRATA_OK;
}

bool Village::palette(uint8_t rgb[768]) { return strata_get_indexed_palette(engine_, rgb, 768) == STRATA_OK; }

bool Village::counts(uint32_t out[4]) { return strata_get_raster_counts(engine_, out) == STRATA_OK; }

}  // namespace village
