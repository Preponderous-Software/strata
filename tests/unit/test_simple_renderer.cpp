// The shader-free renderer (ABI 1.28): the fill, the dot pattern, the C ABI
// behaviour and the four L2 village scenes against goldens of its own
// (tests/golden/<scene>/simple.png). It needs no GPU. After a change that is
// meant to move pixels, rewrite the goldens with STRATA_UPDATE_SIMPLE_GOLDENS=1.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "image/compare.hpp"
#include "render/simple/core.hpp"
#include "render/simple/fill.hpp"
#include "scene_file.hpp"
#include "strata/strata.h"
#include "test.hpp"

namespace {

namespace simple = strata::render::simple;

StrataEngine* createSimple(int width, int height) {
    StrataEngineDesc desc{};
    desc.struct_size = sizeof desc;
    desc.abi_version = STRATA_ABI_VERSION;
    desc.surface = STRATA_SURFACE_HEADLESS;
    desc.flags = STRATA_FLAG_SIMPLE_RENDERER;
    desc.width = width;
    desc.height = height;
    StrataEngine* engine = nullptr;
    return strata_create(&desc, &engine) == STRATA_OK ? engine : nullptr;
}

void drawScene(StrataEngine* engine, const strata::scene::Scene& scene) {
    const float up[3] = {0, 1, 0};
    StrataCamera camera{};
    CHECK(strata_camera_look_at(scene.eye, scene.target, up, scene.fovY,
                                static_cast<float>(scene.width) / static_cast<float>(scene.height), scene.nearPlane,
                                scene.farPlane, &camera) == STRATA_OK);
    CHECK(strata_set_camera(engine, &camera) == STRATA_OK);
    CHECK(strata_set_lighting(engine, &scene.lighting) == STRATA_OK);
    CHECK(strata_begin_frame(engine, &scene.frame) == STRATA_OK);
    CHECK(strata_submit_primitives(engine, scene.items.data(), static_cast<int32_t>(scene.items.size())) == STRATA_OK);
    CHECK(strata_end_frame(engine) == STRATA_OK);
}

// A frame of the scene with its last item moved up by this much.
void drawMoving(StrataEngine* engine, strata::scene::Scene scene, float up) {
    scene.items.back().position[1] += up;
    drawScene(engine, scene);
}

}  // namespace

TEST(simple_fill_shares_edges_without_gap_or_overlap) {
    std::vector<uint32_t> words(16 * 64, 0);
    auto* pixels = reinterpret_cast<uint8_t*>(words.data());
    simple::Canvas canvas;
    canvas.attach(pixels, 63, 64, 64);
    // A fan of four triangles covering the whole picture, from an off-centre
    // point, each drawn into an empty picture to count who owns each dot.
    const float corner[4][2] = {{0, 0}, {63, 0}, {63, 64}, {0, 64}};
    const simple::Pattern one{{0x01010101u, 0x01010101u, 0x01010101u, 0x01010101u}};
    std::vector<int> owners(64 * 64, 0);
    for (int i = 0; i < 4; ++i) {
        std::fill(words.begin(), words.end(), 0u);
        const float xs[3] = {corner[i][0], corner[(i + 1) % 4][0], 23.3f};
        const float ys[3] = {corner[i][1], corner[(i + 1) % 4][1], 41.7f};
        canvas.fillConvex(xs, ys, 3, one);
        for (size_t d = 0; d < owners.size(); ++d) owners[d] += pixels[d];
    }
    int wrong = 0;
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) wrong += owners[static_cast<size_t>(y * 64 + x)] != (x < 63 ? 1 : 0);
    }
    CHECK(wrong == 0);
}

TEST(simple_colors_are_the_cube_dithered) {
    const simple::ColorTables tables;
    uint8_t palette[768];
    simple::writePalette(palette);
    CHECK(palette[3 * 252] == 255 && palette[3 * 252 + 2] == 255 && palette[3 * 129 + 2] == 63);
    for (float level : {0.0f, 0.2f, 0.5f, 0.9f, 1.0f}) {
        const simple::Pattern p = tables.pattern(level, 0.0f, 1.0f);
        int sum = 0;
        for (const uint32_t word : p.row) {
            uint8_t dots[4];
            std::memcpy(dots, &word, 4);
            for (const uint8_t dot : dots) {
                CHECK(dot >= 128 && dot <= 252);
                CHECK(palette[3 * dot + 2] == 255 && palette[3 * dot + 1] == 0);
                sum += palette[3 * dot];
            }
        }
        CHECK_NEAR(sum / 16.0 / 255.0, level, 0.01);
    }
}

TEST(simple_engine_answers_what_it_supports) {
    StrataEngine* engine = createSimple(64, 32);
    REQUIRE(engine != nullptr);
    CHECK(strata_supports(engine, STRATA_FEATURE_PRIMITIVES) == 1);
    CHECK(strata_supports(engine, STRATA_FEATURE_INDEXED_PICTURE) == 1);
    CHECK(strata_supports(engine, STRATA_FEATURE_MESHES) == 1);
    CHECK(strata_supports(engine, STRATA_FEATURE_TERRAIN) == 1);
    CHECK(strata_supports(engine, STRATA_FEATURE_TEXTURES) == 0);
    CHECK(strata_supports(engine, STRATA_FEATURE_COUNT) == 0);
    CHECK(strata_supports(nullptr, STRATA_FEATURE_PRIMITIVES) == 0);
    // Asking for nothing is fine; asking for something it lacks is a status.
    CHECK(strata_set_point_lights(engine, nullptr, 0) == STRATA_OK);
    CHECK(strata_set_terrain(engine, nullptr) == STRATA_OK);
    const StrataPointLight light{{0, 1, 0}, 5.0f, {1, 1, 1}, 1.0f, 0};
    CHECK(strata_set_point_lights(engine, &light, 1) == STRATA_OK);
    const StrataPointLight dark{{0, 1, 0}, 0.0f, {1, 1, 1}, 1.0f, 0};
    CHECK(strata_set_point_lights(engine, &dark, 1) == STRATA_ERROR_INVALID_ARGUMENT);
    StrataLighting space{};
    CHECK(strata_lighting_defaults(STRATA_LIGHTING_SPACE, &space) == STRATA_OK);
    CHECK(strata_set_lighting(engine, &space) == STRATA_ERROR_UNSUPPORTED);
    CHECK(strata_end_frame(engine) == STRATA_ERROR_INVALID_STATE);

    uint8_t palette[768];
    CHECK(strata_get_indexed_palette(engine, palette, 767) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_get_indexed_palette(engine, palette, 768) == STRATA_OK);

    // A host's own memory, with a stride wider than the picture.
    std::vector<uint32_t> words(24 * 32, 0xAAAAAAAAu);
    auto* target = reinterpret_cast<uint8_t*>(words.data());
    const int32_t capacity = static_cast<int32_t>(words.size() * 4);
    CHECK(strata_set_indexed_target(engine, target + 1, capacity - 4, 96) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_set_indexed_target(engine, target, capacity, 60) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_set_indexed_target(engine, target, 96 * 31, 96) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_set_indexed_target(engine, target, capacity, 96) == STRATA_OK);
    StrataFrameDesc frame{};
    frame.clear_flags = STRATA_CLEAR_COLOR;
    frame.clear_color[0] = 1.0f;
    CHECK(strata_begin_frame(engine, &frame) == STRATA_OK);
    CHECK(strata_end_frame(engine) == STRATA_OK);
    CHECK(target[0] == 228 && target[31 * 96 + 63] == 228 && target[64] == 0xAA);
    const uint8_t* picture = nullptr;
    int32_t width = 0, height = 0, stride = 0;
    CHECK(strata_get_indexed_picture(engine, &picture, &width, &height, &stride) == STRATA_OK);
    CHECK(picture == target && width == 64 && height == 32 && stride == 96);
    std::vector<uint8_t> rgba(64 * 32 * 4);
    CHECK(strata_read_pixels_rgba8(engine, rgba.data(), static_cast<int32_t>(rgba.size()), &width, &height) ==
          STRATA_OK);
    CHECK(rgba[0] == 255 && rgba[1] == 0 && rgba[3] == 255);
    // A resize drops the host's memory.
    CHECK(strata_resize(engine, 128, 128) == STRATA_OK);
    CHECK(strata_begin_frame(engine, &frame) == STRATA_OK);
    CHECK(strata_end_frame(engine) == STRATA_OK);
    CHECK(strata_get_indexed_picture(engine, &picture, &width, &height, &stride) == STRATA_OK);
    CHECK(picture != target && width == 128 && stride == 128 && picture[127 * 128 + 127] == 228);
    strata_destroy(engine);
}

TEST(simple_engine_refuses_a_window) {
    StrataEngineDesc desc{};
    desc.struct_size = sizeof desc;
    desc.abi_version = STRATA_ABI_VERSION;
    desc.surface = STRATA_SURFACE_HOST_CONTEXT;
    desc.flags = STRATA_FLAG_SIMPLE_RENDERER;
    desc.width = desc.height = 8;
    StrataEngine* engine = nullptr;
    CHECK(strata_create(&desc, &engine) == STRATA_ERROR_UNSUPPORTED);
    CHECK(engine == nullptr);
}

// A door set into a wall is drawn after it, and a trunk before the crown it
// runs up into.
TEST(simple_draws_overlapping_boxes_in_order) {
    StrataEngine* engine = createSimple(128, 128);
    REQUIRE(engine != nullptr);
    strata::scene::Scene scene;
    CHECK(strata_lighting_defaults(STRATA_LIGHTING_LEGACY, &scene.lighting) == STRATA_OK);
    scene.width = scene.height = 128;
    scene.eye[0] = 0;
    scene.eye[1] = 6;
    scene.eye[2] = 14;
    scene.frame.clear_flags = STRATA_CLEAR_COLOR;
    scene.items = {{STRATA_PRIMITIVE_CUBE, {0, 0, 2.55f}, {2, 3, 0.2f}, {1, 0, 0, 1}},
                   {STRATA_PRIMITIVE_CUBE, {0, 0, 0}, {8, 4, 5}, {0, 1, 0, 1}}};
    drawScene(engine, scene);
    std::vector<uint8_t> rgba(128 * 128 * 4);
    int32_t width = 0, height = 0;
    auto centre = [&](int channel) {
        CHECK(strata_read_pixels_rgba8(engine, rgba.data(), static_cast<int32_t>(rgba.size()), &width, &height) ==
              STRATA_OK);
        int sum = 0;
        for (int y = 62; y < 66; ++y) {
            for (int x = 62; x < 66; ++x) sum += rgba[static_cast<size_t>((y * 128 + x) * 4 + channel)];
        }
        return sum / 16;
    };
    CHECK(centre(0) > 100 && centre(1) < 30);
    scene.eye[1] = 12;
    scene.items = {{STRATA_PRIMITIVE_CUBE, {0, 1, 0}, {4, 3, 4}, {0, 1, 0, 1}},
                   {STRATA_PRIMITIVE_CYLINDER, {0, -0.5f, 0}, {0.6f, 1.5f, 0.6f}, {1, 0, 0, 1}}};
    drawScene(engine, scene);
    CHECK(centre(1) > 60 && centre(0) < 30);
    strata_destroy(engine);
}

// Drawn from its list, the village is the same picture as the renderer's own,
// but for the dots along edges and in the sky.
// The web build runs these under Node, which gives it no files to open.
#if !defined(__EMSCRIPTEN__)
TEST(simple_triangle_output_draws_the_same_village) {
    const strata::scene::Scene scene =
        strata::scene::loadScene(std::string(STRATA_SOURCE_DIR) + "/tests/scenes/l2_csm_noon.scene");
    StrataEngine* engine = createSimple(scene.width, scene.height);
    REQUIRE(engine != nullptr);
    drawScene(engine, scene);
    const uint8_t* picture = nullptr;
    int32_t width = 0, height = 0, stride = 0;
    CHECK(strata_get_indexed_picture(engine, &picture, &width, &height, &stride) == STRATA_OK);
    const std::vector<uint8_t> own(picture, picture + stride * height);

    struct Host {
        std::vector<uint32_t> words;
        simple::Canvas canvas;
        simple::ColorTables tables;
        int triangles = 0;
        bool aligned = true;
    } host;
    host.words.assign(own.size() / 4, 0u);
    host.canvas.attach(reinterpret_cast<uint8_t*>(host.words.data()), width, height, stride);
    const StrataTriangleOutput output = [](void* user, const StrataScreenTriangle* list, int32_t count) {
        Host& to = *static_cast<Host*>(user);
        to.triangles += count;
        to.aligned = to.aligned && reinterpret_cast<uintptr_t>(list) % 64 == 0;
        for (int32_t i = 0; i < count; ++i) {
            float xs[3], ys[3], sum[3] = {};
            for (int c = 0; c < 3; ++c) {
                const StrataScreenCorner& corner = list[i].corner[c];
                xs[c] = static_cast<float>(corner.x) / 16.0f;
                ys[c] = static_cast<float>(corner.y) / 16.0f;
                for (int k = 0; k < 3; ++k) sum[k] += static_cast<float>(corner.color >> (16 - 8 * k) & 255) / 765.0f;
            }
            to.canvas.fillConvex(xs, ys, 3, to.tables.pattern(sum[0], sum[1], sum[2]));
        }
    };
    CHECK(strata_set_triangle_output(nullptr, output, &host) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_set_triangle_output(engine, output, &host) == STRATA_OK);
    drawScene(engine, scene);
    CHECK(host.triangles > 500 && host.aligned);
    const auto* drawn = reinterpret_cast<const uint8_t*>(host.words.data());
    size_t different = 0;
    for (size_t i = 0; i < own.size(); ++i) different += drawn[i] != own[i];
    CHECK(different * 100 < own.size() * 5);

    // And back to the picture.
    CHECK(strata_set_triangle_output(engine, nullptr, nullptr) == STRATA_OK);
    drawScene(engine, scene);
    CHECK(strata_get_indexed_picture(engine, &picture, &width, &height, &stride) == STRATA_OK);
    CHECK(std::equal(own.begin(), own.end(), picture));
    strata_destroy(engine);
}

namespace {

// The triangles a host is handed or a chip would make, drawn one flat colour
// each into a picture, so that the two can be compared dot by dot.
struct Drawn {
    std::vector<uint32_t> words;
    simple::Canvas canvas;
    simple::ColorTables tables;
    int width = 0, height = 0;

    Drawn(int w, int h) : words(static_cast<size_t>((w + 3) / 4 * h), 0u), width(w), height(h) {
        canvas.attach(reinterpret_cast<uint8_t*>(words.data()), w, h, (w + 3) & ~3);
    }
    void triangle(const StrataScreenTriangle& t) {
        float xs[3], ys[3], sum[3] = {};
        for (int c = 0; c < 3; ++c) {
            const StrataScreenCorner& corner = t.corner[c];
            xs[c] = static_cast<float>(corner.x) / 16.0f;
            ys[c] = static_cast<float>(corner.y) / 16.0f;
            for (int k = 0; k < 3; ++k) sum[k] += static_cast<float>(corner.color >> (16 - 8 * k) & 255) / 765.0f;
        }
        canvas.fillConvex(xs, ys, 3, tables.pattern(sum[0], sum[1], sum[2]));
    }
    static void output(void* user, const StrataScreenTriangle* list, int32_t count) {
        for (int32_t i = 0; i < count; ++i) static_cast<Drawn*>(user)->triangle(list[i]);
    }
    // Dots that differ by more than one of the cube's levels in a channel.
    size_t unlike(const Drawn& other) const {
        const auto* a = reinterpret_cast<const uint8_t*>(words.data());
        const auto* b = reinterpret_cast<const uint8_t*>(other.words.data());
        size_t n = 0;
        for (size_t i = 0; i < words.size() * 4; ++i) {
            const int p = a[i] - 128, q = b[i] - 128;
            n += std::abs(p / 25 - q / 25) > 1 || std::abs(p / 5 % 5 - q / 5 % 5) > 1 || std::abs(p % 5 - q % 5) > 1;
        }
        return n;
    }
    size_t differing(const Drawn& other) const {
        const auto* a = reinterpret_cast<const uint8_t*>(words.data());
        const auto* b = reinterpret_cast<const uint8_t*>(other.words.data());
        size_t n = 0;
        for (size_t i = 0; i < words.size() * 4; ++i) n += a[i] != b[i];
        return n;
    }
};

// What the P32's chip does with a scene, the plain way.
struct Chip {
    std::vector<uint32_t> memory = std::vector<uint32_t>(1 << 18, 0u);
    Drawn* to = nullptr;
    int placements = 0;  // entries that named a placement
    int draws = 0, waits = 0;
    bool sound = true;  // every place named was inside the memory

    uint32_t word(uint32_t at) {
        if (at % 4 != 0 || at / 4 >= memory.size()) {
            sound = false;
            return 0;
        }
        return memory[at / 4];
    }
    float real(uint32_t at) {
        const uint32_t w = word(at);
        float f;
        std::memcpy(&f, &w, 4);
        return f;
    }
    void lit(uint32_t set, uint32_t corners, const std::vector<std::array<float, 3>>& world, float* light) {
        std::vector<std::array<float, 3>> c;
        for (int i = 0; i < 4; ++i) {
            const uint32_t n = corners >> (8 * i) & 255;
            if (n < world.size()) c.push_back(world[n]);
        }
        float a[3], b[3], n[3], middle[3];
        for (int k = 0; k < 3; ++k) {
            a[k] = c.size() == 4 ? c[2][k] - c[0][k] : c[1][k] - c[0][k];
            b[k] = c.size() == 4 ? c[3][k] - c[1][k] : c[2][k] - c[0][k];
            middle[k] = (c[0][k] + c[2][k]) * 0.5f;
        }
        n[0] = a[1] * b[2] - a[2] * b[1], n[1] = a[2] * b[0] - a[0] * b[2], n[2] = a[0] * b[1] - a[1] * b[0];
        const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        for (float& v : n) v = length > 1e-10f ? v / length : 0.0f;
        if (!(length > 1e-10f)) n[1] = 1.0f;
        float facing = 0.0f, shine[3] = {}, most = 0.0f;
        for (uint32_t k = 0; k < 3; ++k) facing += n[k] * real(set + 12 + 4 * k);
        for (uint32_t l = 0; l < word(set + 4); ++l) {
            const uint32_t at = set + 64 + 32 * l;
            float d[3], d2 = 0.0f, towards = 0.0f;
            for (uint32_t k = 0; k < 3; ++k) {
                d[k] = real(at + 4 * k) - middle[k];
                d2 += d[k] * d[k];
                towards += d[k] * n[k];
            }
            const float range2 = real(at + 12) * real(at + 12);
            if (!(towards > 0.0f && d2 < range2)) continue;
            const float x = d2 / range2, w = std::max(1.0f - x * x, 0.0f);
            const float share = w * w / (1.0f + 16.0f * x) * towards / std::sqrt(d2);
            for (uint32_t k = 0; k < 3; ++k) shine[k] += real(at + 16 + 4 * k) * share;
        }
        for (float v : shine) most = std::max(most, v);
        for (uint32_t k = 0; k < 3; ++k) {
            light[k] = real(set + 36 + 4 * k) + real(set + 48 + 4 * k) * n[1] +
                       real(set + 24 + 4 * k) * std::max(facing, 0.0f) + shine[k] / (1.0f + real(set + 8) * most);
            if ((word(set) & 1) != 0) light[k] = std::sqrt(std::max(light[k], 0.0f));
        }
    }
    void draw(uint32_t block) {
        ++draws;
        float m[12];
        for (int i = 0; i < 12; ++i) m[i] = real(block + 4 * static_cast<uint32_t>(i));
        const float near = real(block + 48);
        const uint32_t lights = word(block + 52), lightCount = word(block + 56), list = word(block + 60),
                       count = word(block + 64), sky = word(block + 68), skyCount = word(block + 72);
        for (uint32_t i = 0; i < skyCount; ++i) {
            StrataScreenTriangle t{};
            for (uint32_t c = 0; c < 9; ++c) {
                const uint32_t w = word(sky + 64 * i + 4 * c);
                std::memcpy(reinterpret_cast<char*>(&t) + 4 * c, &w, 4);
            }
            to->triangle(t);
        }
        const float width = static_cast<float>(to->width), height = static_cast<float>(to->height);
        for (uint32_t e = 0; e < count; ++e) {
            uint32_t at = word(list + 8 * e);
            // a placement (strata.h, strata_set_scene_placement)
            uint32_t placed = 0, how = 0, tint = 0xFFFFFF, lightOrSet = 0;
            if ((at & 1) != 0) {
                placed = at - 1;
                ++placements;
                at = word(placed);
                how = word(placed + 4);
                tint = word(placed + 8);
                lightOrSet = word(placed + 12);
            }
            const float fog = real(list + 8 * e + 4);
            const uint32_t points = word(at) & 0xFFFF, faces = word(at) >> 16, flags = word(at + 4);
            sound = sound && points <= 256 && faces <= 1024;
            std::vector<std::array<float, 3>> turned, world;
            for (uint32_t p = 0; p < points; ++p) {
                const uint32_t a = at + 8 + 12 * p;
                float x = real(a), y = real(a + 4), z = real(a + 8);
                if (placed != 0) {
                    float w[3];
                    for (uint32_t r = 0; r < 3; ++r) {
                        const uint32_t row = placed + 16 + 16 * r;
                        w[r] = real(row) * x + real(row + 4) * y + real(row + 8) * z + real(row + 12);
                    }
                    if ((how & 2) != 0 && w[1] < real(placed + 64)) w[1] = real(placed + 64);
                    x = w[0], y = w[1], z = w[2];
                    world.push_back({x, y, z});
                }
                turned.push_back({m[0] * x + m[1] * y + m[2] * z + m[3], m[4] * x + m[5] * y + m[6] * z + m[7],
                                  m[8] * x + m[9] * y + m[10] * z + m[11]});
            }
            for (uint32_t f = 0; f < faces; ++f) {
                const uint32_t a = at + 8 + 12 * points + 12 * f;
                const uint32_t corners = word(a), color = word(a + 4), light = word(a + 8);
                const uint32_t number = (how & 1) != 0 ? 0 : light + lightOrSet;
                sound = sound && number < lightCount;
                std::vector<std::array<float, 3>> face;
                for (int c = 0; c < 4; ++c) {
                    const uint32_t n = corners >> (8 * c) & 255;
                    if (c == 3 && n == 255) break;
                    sound = sound && n < points;
                    if (sound) face.push_back(turned[n]);
                }
                auto cut = [](const std::vector<std::array<float, 3>>& from, float x, float y, float w, float over) {
                    std::vector<std::array<float, 3>> out;
                    for (size_t i = 0; i < from.size(); ++i) {
                        const auto& p = from[i];
                        const auto& q = from[(i + 1) % from.size()];
                        const float dp = x * p[0] + y * p[1] + w * p[2] + over, dq = x * q[0] + y * q[1] + w * q[2] + over;
                        if (dp >= 0.0f) out.push_back(p);
                        if ((dp >= 0.0f) != (dq >= 0.0f)) {
                            const float t = dp / (dp - dq);
                            out.push_back({p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, p[2] + (q[2] - p[2]) * t});
                        }
                    }
                    return out;
                };
                face = cut(face, 0, 0, 1, -near);
                auto dots = [&] {
                    std::vector<std::array<float, 2>> out;
                    for (const auto& p : face) out.push_back({p[0] / p[2], p[1] / p[2]});
                    return out;
                };
                if (face.size() < 3) continue;
                auto on = dots();
                if ((flags & 1) == 0) {
                    float area = 0.0f;
                    for (size_t i = 1; i + 1 < on.size(); ++i) {
                        area += (on[i][0] - on[0][0]) * (on[i + 1][1] - on[0][1]) -
                                (on[i + 1][0] - on[0][0]) * (on[i][1] - on[0][1]);
                    }
                    if (area >= 0.0f) continue;
                }
                bool wide = false;
                for (const auto& p : on) wide = wide || !(std::fabs(p[0]) < 2000.0f && std::fabs(p[1]) < 2000.0f);
                if (wide) {
                    face = cut(face, 1, 0, 1, 0);
                    face = cut(face, -1, 0, width + 1, 0);
                    face = cut(face, 0, 1, 1, 0);
                    face = cut(face, 0, -1, height + 1, 0);
                    if (face.size() < 3) continue;
                    on = dots();
                }
                float shone[3];
                for (uint32_t k = 0; k < 3; ++k) shone[k] = real(lights + 12 * number + 4 * k);
                if ((how & 1) != 0) lit(lightOrSet, corners, world, shone);
                uint32_t packed = 0;
                for (uint32_t k = 0; k < 3; ++k) {
                    float c = static_cast<float>(color >> (16 - 8 * k) & 255) / 255.0f *
                              (static_cast<float>(tint >> (16 - 8 * k) & 255) / 255.0f) * shone[k];
                    if (fog > 0.0f) c += (real(block + 76 + 4 * k) - c) * fog;
                    const float step = std::floor(std::min(std::max(c, 0.0f), 1.0f) * 64.0f + 0.5f);
                    packed = packed << 8 | (static_cast<uint32_t>(step) * 255 + 63) >> 6;
                }
                for (size_t i = 2; i < on.size(); ++i) {
                    StrataScreenTriangle t{};
                    const size_t of[3] = {0, i - 1, i};
                    for (int c = 0; c < 3; ++c) {
                        t.corner[c].x = static_cast<int16_t>(on[of[c]][0] * 16.0f);
                        t.corner[c].y = static_cast<int16_t>(on[of[c]][1] * 16.0f);
                        t.corner[c].color = packed;
                    }
                    to->triangle(t);
                }
            }
        }
    }
    StrataSceneOutput output() {
        StrataSceneOutput out{};
        out.struct_size = sizeof out;
        out.capacity = static_cast<uint32_t>(memory.size() * 4);
        out.memory = memory.data();
        out.ready = [](void* user) { ++static_cast<Chip*>(user)->waits; };
        out.draw = [](void* user, uint32_t block) { static_cast<Chip*>(user)->draw(block); };
        out.user = this;
        return out;
    }
};

// The scene's view with the eye turned about the target and moved in or out.
strata::scene::Scene seenFrom(strata::scene::Scene scene, float turn, float away) {
    const float x = scene.eye[0] - scene.target[0], z = scene.eye[2] - scene.target[2];
    const float c = std::cos(turn), s = std::sin(turn);
    scene.eye[0] = scene.target[0] + (x * c - z * s) * away;
    scene.eye[2] = scene.target[2] + (x * s + z * c) * away;
    scene.eye[1] = scene.target[1] + (scene.eye[1] - scene.target[1]) * away;
    return scene;
}

Drawn byTriangles(const strata::scene::Scene& scene) {
    Drawn drawn(scene.width, scene.height);
    StrataEngine* engine = createSimple(scene.width, scene.height);
    CHECK(strata_set_triangle_output(engine, &Drawn::output, &drawn) == STRATA_OK);
    drawScene(engine, scene);
    strata_destroy(engine);
    return drawn;
}

}  // namespace

TEST(simple_scene_output_draws_what_the_triangles_do) {
    for (const char* name : {"l2_csm_morning", "l2_csm_noon", "l2_csm_dusk", "l2_csm_night"}) {
        const strata::scene::Scene village =
            strata::scene::loadScene(std::string(STRATA_SOURCE_DIR) + "/tests/scenes/" + name + ".scene");
        for (const auto& [turn, away] : {std::pair{0.0f, 1.0f}, {1.3f, 0.5f}, {3.4f, 2.0f}}) {
            const strata::scene::Scene scene = seenFrom(village, turn, away);
            const Drawn expected = byTriangles(scene);
            Drawn drawn(scene.width, scene.height);
            Chip chip;
            chip.to = &drawn;
            StrataEngine* engine = createSimple(scene.width, scene.height);
            const StrataSceneOutput output = chip.output();
            CHECK(strata_set_scene_output(engine, &output) == STRATA_OK);
            drawScene(engine, scene);
            strata_destroy(engine);
            CHECK(chip.sound && chip.draws == 1);
            const size_t all = static_cast<size_t>(scene.width) * static_cast<size_t>(scene.height);
            std::printf("  %s turn %.1f away %.1f: %zu of %zu dots differ, %zu by more than a level\n", name,
                        static_cast<double>(turn), static_cast<double>(away), drawn.differing(expected), all,
                        drawn.unlike(expected));
            CHECK(drawn.differing(expected) * 100 < all * 6);
            CHECK(drawn.unlike(expected) * 200 < all);
        }
    }
}

// The campfire and two lamps of examples/village-day.
const StrataPointLight kLamps[3] = {{{-2.0f, 1.6f, 4.5f}, 16.0f, {1.0f, 0.55f, 0.2f}, 6.0f, 0u},
                                    {{-11.0f, 2.8f, -4.0f}, 10.0f, {1.0f, 0.8f, 0.5f}, 4.0f, 0u},
                                    {{7.5f, 2.8f, -4.5f}, 10.0f, {1.0f, 0.8f, 0.5f}, 4.0f, 0u}};

TEST(simple_lamps_light_the_same_in_every_output) {
    const strata::scene::Scene village =
        strata::scene::loadScene(std::string(STRATA_SOURCE_DIR) + "/tests/scenes/l2_csm_night.scene");
    for (const auto& [turn, away] : {std::pair{0.0f, 1.0f}, {1.3f, 0.5f}, {3.4f, 2.0f}}) {
        const strata::scene::Scene scene = seenFrom(village, turn, away);
        const Drawn dark = byTriangles(scene);
        Drawn lit(scene.width, scene.height), kept(scene.width, scene.height);
        StrataEngine* engine = createSimple(scene.width, scene.height);
        CHECK(strata_set_point_lights(engine, kLamps, 3) == STRATA_OK);
        CHECK(strata_set_triangle_output(engine, &Drawn::output, &lit) == STRATA_OK);
        drawScene(engine, scene);
        Chip chip;
        chip.to = &kept;
        const StrataSceneOutput output = chip.output();
        CHECK(strata_set_scene_output(engine, &output) == STRATA_OK);
        // unlit, then lit: the lights change where the scene stays
        StrataPointLight out[3] = {kLamps[0], kLamps[1], kLamps[2]};
        for (StrataPointLight& l : out) l.intensity = 0.0f;
        CHECK(strata_set_point_lights(engine, out, 3) == STRATA_OK);
        drawScene(engine, scene);
        CHECK(chip.sound && kept.unlike(dark) * 200 < static_cast<size_t>(scene.width * scene.height));
        CHECK(strata_set_point_lights(engine, kLamps, 3) == STRATA_OK);
        drawScene(engine, scene);
        const size_t all = static_cast<size_t>(scene.width) * static_cast<size_t>(scene.height);
        std::printf("  lamps turn %.1f: %zu of %zu dots differ, %zu by more than a level; %zu are lit\n",
                    static_cast<double>(turn), kept.differing(lit), all, kept.unlike(lit), lit.differing(dark));
        CHECK(chip.sound);
        CHECK(kept.unlike(lit) * 200 < all);
        CHECK(lit.differing(dark) > 200);
        // something walks into the light and through it
        strata::scene::Scene walked = scene;
        StrataRenderItem walker{};
        walker.kind = STRATA_PRIMITIVE_CAPSULE;
        walker.scale[0] = walker.scale[1] = walker.scale[2] = 1.0f;
        walker.color[0] = walker.color[1] = walker.color[2] = 0.9f;
        walked.items.push_back(walker);
        for (const float x : {30.0f, 3.0f, 1.0f, -5.0f}) {
            StrataRenderItem& at = walked.items.back();
            at.position[0] = x;
            at.position[1] = 1.0f;
            at.position[2] = 6.0f;
            drawScene(engine, walked);
            StrataEngine* fresh = createSimple(scene.width, scene.height);
            CHECK(strata_set_point_lights(fresh, kLamps, 3) == STRATA_OK);
            CHECK(strata_set_triangle_output(fresh, &Drawn::output, &lit) == STRATA_OK);
            drawScene(fresh, walked);
            strata_destroy(fresh);
            CHECK(chip.sound && kept.unlike(lit) * 200 < all);
        }
        CHECK(strata_set_point_lights(engine, nullptr, 0) == STRATA_OK);
        drawScene(engine, scene);
        CHECK(kept.unlike(dark) * 200 < all);
        strata_destroy(engine);
    }
}

TEST(simple_scene_output_follows_the_eye_and_the_items) {
    const strata::scene::Scene village =
        strata::scene::loadScene(std::string(STRATA_SOURCE_DIR) + "/tests/scenes/l2_csm_morning.scene");
    Drawn drawn(village.width, village.height);
    Chip chip;
    chip.to = &drawn;
    StrataEngine* engine = createSimple(village.width, village.height);
    const StrataSceneOutput output = chip.output();
    REQUIRE(strata_set_scene_output(engine, &output) == STRATA_OK);
    const size_t all = static_cast<size_t>(village.width) * static_cast<size_t>(village.height);
    // round the village a little at a time, then standing still
    strata::scene::Scene scene = village;
    for (int frame = 0; frame < 160; ++frame) {
        scene = seenFrom(village, 0.01f * static_cast<float>(std::min(frame, 100)), 1.0f);
        std::fill(drawn.words.begin(), drawn.words.end(), 0u);
        drawScene(engine, scene);
    }
    CHECK(chip.sound);
    CHECK(drawn.unlike(byTriangles(scene)) * 100 < all);

    // one item changes: the picture does too, and the chip is waited for first
    scene.items.back().color[0] = 1.0f - scene.items.back().color[0];
    scene.items.back().position[1] += 3.0f;
    const int waits = chip.waits;
    std::fill(drawn.words.begin(), drawn.words.end(), 0u);
    drawScene(engine, scene);
    CHECK(chip.sound && chip.waits == waits + 2);
    CHECK(drawn.unlike(byTriangles(scene)) * 100 < all);

    // and one fewer
    scene.items.pop_back();
    std::fill(drawn.words.begin(), drawn.words.end(), 0u);
    drawScene(engine, scene);
    CHECK(chip.sound);
    CHECK(drawn.unlike(byTriangles(scene)) * 100 < all);

    // back to the picture, which is as it was without any of this
    CHECK(strata_set_scene_output(engine, nullptr) == STRATA_OK);
    drawScene(engine, scene);
    const uint8_t* picture = nullptr;
    int32_t width = 0, height = 0, stride = 0;
    CHECK(strata_get_indexed_picture(engine, &picture, &width, &height, &stride) == STRATA_OK);
    StrataEngine* fresh = createSimple(scene.width, scene.height);
    drawScene(fresh, scene);
    const uint8_t* other = nullptr;
    CHECK(strata_get_indexed_picture(fresh, &other, &width, &height, &stride) == STRATA_OK);
    CHECK(std::equal(picture, picture + stride * height, other));
    strata_destroy(fresh);
    strata_destroy(engine);
}

TEST(simple_scene_output_says_when_memory_is_too_small) {
    const strata::scene::Scene scene =
        strata::scene::loadScene(std::string(STRATA_SOURCE_DIR) + "/tests/scenes/l2_csm_noon.scene");
    Drawn drawn(scene.width, scene.height);
    Chip chip;
    chip.to = &drawn;
    StrataEngine* engine = createSimple(scene.width, scene.height);
    StrataSceneOutput output = chip.output();
    output.capacity = 4096;
    CHECK(strata_set_scene_output(engine, &output) == STRATA_OK);
    const float up[3] = {0, 1, 0};
    StrataCamera camera{};
    CHECK(strata_camera_look_at(scene.eye, scene.target, up, scene.fovY, 2.0f, scene.nearPlane, scene.farPlane,
                                &camera) == STRATA_OK);
    CHECK(strata_set_camera(engine, &camera) == STRATA_OK);
    CHECK(strata_begin_frame(engine, &scene.frame) == STRATA_OK);
    CHECK(strata_submit_primitives(engine, scene.items.data(), static_cast<int32_t>(scene.items.size())) == STRATA_OK);
    CHECK(strata_end_frame(engine) == STRATA_ERROR_INTERNAL);
    CHECK(chip.draws == 0);
    output.struct_size = 1;
    CHECK(strata_set_scene_output(engine, &output) == STRATA_ERROR_INVALID_ARGUMENT);
    strata_destroy(engine);
}

TEST(simple_village_goldens) {
    const std::string root = STRATA_SOURCE_DIR;
    const bool update = std::getenv("STRATA_UPDATE_SIMPLE_GOLDENS") != nullptr;
    for (const char* name : {"l2_csm_morning", "l2_csm_noon", "l2_csm_dusk", "l2_csm_night"}) {
        const strata::scene::Scene scene = strata::scene::loadScene(root + "/tests/scenes/" + name + ".scene");
        StrataEngine* engine = createSimple(scene.width, scene.height);
        REQUIRE(engine != nullptr);
        drawScene(engine, scene);
        strata::image::Image actual;
        actual.rgba.resize(static_cast<size_t>(scene.width) * static_cast<size_t>(scene.height) * 4);
        int32_t width = 0, height = 0;
        CHECK(strata_read_pixels_rgba8(engine, actual.rgba.data(), static_cast<int32_t>(actual.rgba.size()), &width,
                                       &height) == STRATA_OK);
        actual.width = width;
        actual.height = height;
        strata_destroy(engine);

        const std::string path = root + "/tests/golden/" + name + "/simple.png";
        std::string error;
        if (update) {
            CHECK(strata::image::writePng(path, actual, &error));
            continue;
        }
        strata::image::Image expected;
        REQUIRE(strata::image::readPng(path, expected, &error));
        const strata::image::CompareResult result = strata::image::compare(expected, actual, {});
        CHECK(result.passed);
    }
}
#endif  // !defined(__EMSCRIPTEN__)

#if !defined(__EMSCRIPTEN__)  // Drawn and Chip are not there under Node
namespace {

// A square of ground, a box standing on it, lines and points, seen from above.
struct Land {
    static constexpr int kSide = 33, kWidth = 320, kHeight = 180;
    std::vector<float> heights = std::vector<float>(kSide * kSide, 0.0f);
    std::vector<float> colors = std::vector<float>(kSide * kSide * 3);
    float positions[24] = {-1, 0, -1, 1, 0, -1, 1, 2, -1, -1, 2, -1, -1, 0, 1, 1, 0, 1, 1, 2, 1, -1, 2, 1};
    uint32_t indices[36] = {4, 5, 6, 4, 6, 7, 1, 0, 3, 1, 3, 2, 5, 1, 2, 5, 2, 6,
                            0, 4, 7, 0, 7, 3, 7, 6, 2, 7, 2, 3, 0, 1, 5, 0, 5, 4};

    Land() {
        for (size_t i = 0; i < colors.size(); i += 3) {
            colors[i] = 0.2f;
            colors[i + 1] = 0.5f;
            colors[i + 2] = 0.25f;
        }
    }
    StrataTerrainTile tile() const {
        StrataTerrainTile t{};
        t.origin[0] = t.origin[2] = -16.0f;
        t.cell_size = 1.0f;
        t.samples_x = t.samples_z = kSide;
        t.heights = heights.data();
        t.colors = colors.data();
        return t;
    }
    StrataTexturedMesh box(uint32_t flags) const {
        StrataTexturedMesh m{};
        m.mesh.positions = positions;
        m.mesh.indices = indices;
        m.mesh.vertex_count = 8;
        m.mesh.index_count = 36;
        m.mesh.color[0] = 0.9f;
        m.mesh.color[1] = 0.2f;
        m.mesh.color[2] = 0.1f;
        m.mesh.color[3] = 1.0f;
        m.flags = flags;
        return m;
    }
    static StrataEngine* engine() {
        StrataEngine* e = createSimple(kWidth, kHeight);
        const float eye[3] = {0, 13, 10}, target[3] = {0, 0, 0}, up[3] = {0, 1, 0};
        StrataCamera camera{};
        CHECK(strata_camera_look_at(eye, target, up, 45.0f, 16.0f / 9.0f, 0.3f, 60.0f, &camera) == STRATA_OK);
        CHECK(strata_set_camera(e, &camera) == STRATA_OK);
        StrataLighting lighting{};
        CHECK(strata_lighting_defaults(STRATA_LIGHTING_SUN, &lighting) == STRATA_OK);
        CHECK(strata_set_lighting(e, &lighting) == STRATA_OK);
        return e;
    }
    static void draw(StrataEngine* e, bool extras) {
        StrataFrameDesc frame{};
        frame.clear_flags = STRATA_CLEAR_COLOR;
        CHECK(strata_begin_frame(e, &frame) == STRATA_OK);
        if (extras) {
            const StrataPoint points[2] = {{{4, 1, 0}, 12, 0, {1, 1, 1, 1}, 0},
                                           {{-4, 1, 0}, 0, 3, {1, 0.8f, 0.3f, 0.8f}, STRATA_POINT_SOFT}};
            CHECK(strata_submit_points(e, points, 2) == STRATA_OK);
            const StrataLineVertex line[2] = {{{-5, 0.1f, 3}, {1, 1, 0, 1}}, {{5, 0.1f, 3}, {1, 1, 0, 1}}};
            CHECK(strata_submit_lines(e, line, 2) == STRATA_OK);
        }
        CHECK(strata_end_frame(e) == STRATA_OK);
    }
    // Draws with both a chip that keeps the scene and a triangle unit, and
    // returns the triangles' picture.
    struct Pair {
        Drawn triangles{kWidth, kHeight}, kept{kWidth, kHeight};
        Chip chip;
        StrataEngine *byTriangle = engine(), *byScene = engine();
        Pair() {
            chip.to = &kept;
            CHECK(strata_set_triangle_output(byTriangle, &Drawn::output, &triangles) == STRATA_OK);
            const StrataSceneOutput output = chip.output();
            CHECK(strata_set_scene_output(byScene, &output) == STRATA_OK);
        }
        ~Pair() {
            strata_destroy(byTriangle);
            strata_destroy(byScene);
        }
        void frame(bool extras = false) {
            std::fill(triangles.words.begin(), triangles.words.end(), 0u);
            std::fill(kept.words.begin(), kept.words.end(), 0u);
            draw(byTriangle, extras);
            draw(byScene, extras);
            CHECK(chip.sound);
        }
        bool agree() const { return kept.unlike(triangles) * 100 < static_cast<size_t>(kWidth * kHeight); }
    };
};

}  // namespace

TEST(simple_terrain_and_meshes_draw_alike_and_follow_their_changes) {
    const Land land;
    Land::Pair pair;
    pair.frame();
    const Drawn empty = pair.triangles;
    const StrataTerrainTile tile = land.tile();
    const StrataTexturedMesh box = land.box(0);
    uint32_t ids[2] = {0, 0};
    int i = 0;
    for (StrataEngine* e : {pair.byTriangle, pair.byScene}) {
        CHECK(strata_set_terrain(e, &tile) == STRATA_OK);
        CHECK(strata_add_textured_mesh(e, &box, &ids[i++]) == STRATA_OK);
    }
    pair.frame();
    CHECK(pair.agree());
    CHECK(pair.triangles.differing(empty) > 5000);
    const Drawn standing = pair.triangles;

    float model[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 0, 2, 1};
    for (int step = 0; step < 4; ++step, model[12] -= 2.0f) {
        CHECK(strata_set_mesh_transform(pair.byTriangle, ids[0], model) == STRATA_OK);
        CHECK(strata_set_mesh_transform(pair.byScene, ids[1], model) == STRATA_OK);
        pair.frame();
        CHECK(pair.agree());
        CHECK(pair.triangles.differing(standing) > 200);
    }
    CHECK(strata_set_mesh_visible(pair.byTriangle, ids[0], 0) == STRATA_OK);
    CHECK(strata_set_mesh_visible(pair.byScene, ids[1], 0) == STRATA_OK);
    pair.frame();
    CHECK(pair.agree());
    const Drawn ground = pair.triangles;
    CHECK(strata_remove_mesh(pair.byTriangle, ids[0]) == STRATA_OK);
    CHECK(strata_remove_mesh(pair.byScene, ids[1]) == STRATA_OK);
    CHECK(strata_remove_mesh(pair.byScene, ids[1]) == STRATA_ERROR_INVALID_ARGUMENT);
    pair.frame();
    CHECK(pair.agree());
    CHECK(pair.triangles.differing(ground) == 0);
}

TEST(simple_lines_and_points_draw_alike_in_every_output) {
    Land::Pair pair;
    pair.frame();
    const Drawn empty = pair.triangles;
    pair.frame(true);
    CHECK(pair.agree());
    CHECK(pair.triangles.differing(empty) > 200);
    pair.frame();
    CHECK(pair.triangles.differing(empty) == 0);

    StrataEngine* own = Land::engine();
    Land::draw(own, true);
    const uint8_t* picture = nullptr;
    int32_t width = 0, height = 0, stride = 0;
    CHECK(strata_get_indexed_picture(own, &picture, &width, &height, &stride) == STRATA_OK);
    CHECK(std::count(picture, picture + stride * height, uint8_t{252}) > 20);  // the white point
    const StrataPoint bad{{0, 0, 0}, -1, 0, {1, 1, 1, 1}, 0};
    StrataFrameDesc frame{};
    CHECK(strata_begin_frame(own, &frame) == STRATA_OK);
    CHECK(strata_submit_points(own, &bad, 1) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_end_frame(own) == STRATA_OK);
    strata_destroy(own);
}

TEST(simple_a_carried_lamp_lights_the_terrain) {
    const Land land;
    Land::Pair pair;
    const StrataTerrainTile tile = land.tile();
    for (StrataEngine* e : {pair.byTriangle, pair.byScene}) CHECK(strata_set_terrain(e, &tile) == STRATA_OK);
    pair.frame();
    const Drawn dark = pair.triangles;
    StrataPointLight lamp{{-6.0f, 1.5f, 0.0f}, 8.0f, {1.0f, 0.6f, 0.2f}, 3.0f, 0u};
    for (int step = 0; step < 12; ++step, lamp.position[0] += 1.0f) {
        CHECK(strata_set_point_lights(pair.byTriangle, &lamp, 1) == STRATA_OK);
        CHECK(strata_set_point_lights(pair.byScene, &lamp, 1) == STRATA_OK);
        pair.frame();
        CHECK(pair.agree());
        CHECK(pair.triangles.differing(dark) > 500);
    }
}
#endif

// STRATA_FLAG_SIMPLE_NIGHT: the palette's levels are squared, and colours come
// out as before (the picture takes their square roots).
TEST(simple_night_has_squared_shades) {
    uint8_t day[768], night[768];
    strata::render::simple::writePalette(day);
    strata::render::simple::writePalette(night, true);
    const int level1 = 3 * (128 + 25), level4 = 3 * (128 + 100);
    CHECK(day[level1] == 63);
    CHECK(night[level1] == 15);
    CHECK(night[level4] == 255);
    strata::render::simple::Core core;
    CHECK(!core.night());
    core.setNight(true);
    core.resize(8, 8);
    StrataFrameDesc frame{};
    frame.clear_flags = STRATA_CLEAR_COLOR;
    frame.clear_color[0] = 0.25f;  // level 2 of the night's cube: a quarter
    CHECK(core.beginFrame(frame) == STRATA_OK);
    CHECK(core.endFrame() == STRATA_OK);
    CHECK(core.picture()[0] == 128 + 50);
}

TEST(simple_scene_placement_draws_the_village_as_the_triangles_do) {
    const strata::scene::Scene village =
        strata::scene::loadScene(std::string(STRATA_SOURCE_DIR) + "/tests/scenes/l2_csm_noon.scene");
    for (const bool placing : {false, true}) {
        const strata::scene::Scene scene = seenFrom(village, 1.3f, 0.5f);
        const Drawn expected = byTriangles(scene);
        Drawn drawn(scene.width, scene.height);
        Chip chip;
        chip.to = &drawn;
        StrataEngine* engine = createSimple(scene.width, scene.height);
        const StrataSceneOutput output = chip.output();
        CHECK(strata_set_scene_output(engine, &output) == STRATA_OK);
        CHECK(strata_set_scene_placement(engine, placing ? 1 : 0) == STRATA_OK);
        // a box that moves is placed; with it off nothing is
        for (int frame = 0; frame < 3; ++frame) drawMoving(engine, scene, 0.2f * static_cast<float>(frame));
        strata_destroy(engine);
        CHECK(chip.sound);
        CHECK((chip.placements > 0) == placing);
    }
    CHECK(strata_set_scene_placement(nullptr, 1) == STRATA_ERROR_INVALID_ARGUMENT);
}

TEST(simple_two_lanes_write_the_same_scene) {
    const strata::scene::Scene village =
        strata::scene::loadScene(std::string(STRATA_SOURCE_DIR) + "/tests/scenes/l2_csm_night.scene");
    std::vector<uint32_t> memory[2];
    static int shared = 0;
    for (int lanes = 0; lanes < 2; ++lanes) {
        strata_set_parallel(lanes == 0 ? nullptr
                                       : +[](StrataRangeJob job, void* arg, int32_t count, void*) {
                                             ++shared;
#ifdef __EMSCRIPTEN__
                                             job(arg, count / 2, count);  // no threads: the other way round
                                             job(arg, 0, count / 2);
#else
                                             std::thread other(job, arg, count / 2, count);
                                             job(arg, 0, count / 2);
                                             other.join();
#endif
                                         },
                            nullptr);
        Drawn drawn(village.width, village.height);
        Chip chip;
        chip.to = &drawn;
        StrataEngine* engine = createSimple(village.width, village.height);
        const StrataSceneOutput output = chip.output();
        CHECK(strata_set_scene_output(engine, &output) == STRATA_OK);
        CHECK(strata_set_scene_placement(engine, 1) == STRATA_OK);
        for (int frame = 0; frame < 4; ++frame) {
            drawMoving(engine, village, 0.2f * static_cast<float>(frame));
        }
        strata_destroy(engine);
        CHECK(chip.sound);
        CHECK(lanes == 0 || shared > 0);
        memory[lanes] = chip.memory;
    }
    strata_set_parallel(nullptr, nullptr);
    CHECK(memory[0] == memory[1]);
}
