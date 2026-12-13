#include "render/post_fx.hpp"
#include "test.hpp"

using namespace strata::render;

namespace {
StrataPostFx sane() {
    StrataPostFx fx{};
    fx.bloom_threshold = 0.6f;
    fx.bloom_intensity = 1.0f;
    fx.bloom_radius = 1.0f;
    fx.ssao_radius = 1.0f;
    fx.ssao_strength = 1.0f;
    fx.vignette_strength = 0.5f;
    fx.vignette_radius = 0.9f;
    return fx;
}
}  // namespace

TEST(post_fx_accepts_sane_settings_for_every_effect) {
    StrataPostFx fx = sane();
    fx.flags = STRATA_POSTFX_BLOOM | STRATA_POSTFX_SSAO | STRATA_POSTFX_VIGNETTE;
    CHECK(validatePostFx(fx).empty());
    fx.flags = 0;
    CHECK(validatePostFx(fx).empty());
}

TEST(post_fx_rejects_out_of_range_settings_only_for_enabled_effects) {
    StrataPostFx fx = sane();
    fx.bloom_intensity = 100.0f;
    fx.flags = STRATA_POSTFX_SSAO;  // bloom off: its fields are not looked at
    CHECK(validatePostFx(fx).empty());
    fx.flags = STRATA_POSTFX_BLOOM;
    CHECK(!validatePostFx(fx).empty());
    fx = sane();
    fx.flags = STRATA_POSTFX_SSAO;
    fx.ssao_radius = 0.0f;
    CHECK(!validatePostFx(fx).empty());
    fx = sane();
    fx.flags = STRATA_POSTFX_VIGNETTE;
    fx.vignette_strength = 2.0f;
    CHECK(!validatePostFx(fx).empty());
    fx = sane();
    fx.flags = 0x80;  // an unknown flag
    CHECK(!validatePostFx(fx).empty());
}

TEST(post_fx_bloom_chain_shrinks_with_the_frame) {
    CHECK(bloomLevelCount(480, 270) >= 3);
    CHECK(bloomLevelCount(4096, 4096) <= 5);
    CHECK(bloomLevelCount(8, 8) >= 1);
    CHECK(bloomLevelCount(480, 270) <= bloomLevelCount(1920, 1080));
}
