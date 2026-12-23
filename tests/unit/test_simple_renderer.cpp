// The shader-free renderer (ABI 1.28): the fill, the dot pattern, the C ABI
// behaviour and the four L2 village scenes against goldens of its own
// (tests/golden/<scene>/simple.png). It needs no GPU. After a change that is
// meant to move pixels, rewrite the goldens with STRATA_UPDATE_SIMPLE_GOLDENS=1.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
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
    CHECK(strata_supports(engine, STRATA_FEATURE_MESHES) == 0);
    CHECK(strata_supports(engine, STRATA_FEATURE_COUNT) == 0);
    CHECK(strata_supports(nullptr, STRATA_FEATURE_PRIMITIVES) == 0);
    // Asking for nothing is fine; asking for something it lacks is a status.
    CHECK(strata_set_point_lights(engine, nullptr, 0) == STRATA_OK);
    CHECK(strata_set_terrain(engine, nullptr) == STRATA_OK);
    const StrataPointLight light{{0, 1, 0}, 5.0f, {1, 1, 1}, 1.0f, 0};
    CHECK(strata_set_point_lights(engine, &light, 1) == STRATA_ERROR_UNSUPPORTED);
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
