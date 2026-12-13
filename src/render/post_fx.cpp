#include "render/post_fx.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace strata::render {
namespace {

// Block of per-pass numbers, binding 5. std140: three vec4.
//   uA: x bloom threshold, y bloom intensity, z bloom spread (texels), w bloom on (0/1)
//   uB: x ssao radius, y ssao strength, z vignette strength, w vignette radius (vignette off: strength 0)
//   uC: x texel width of the source, y texel height of the source, z ssao on (0/1), w unused
struct Params {
    float a[4];
    float b[4];
    float c[4];
};

#define STRATA_POST_BLOCK                                                         \
    "layout(std140, binding = 5) uniform Post {\n"                                \
    "    vec4 uA;\n"                                                              \
    "    vec4 uB;\n"                                                              \
    "    vec4 uC;\n"                                                              \
    "};\n"

const char* kVertex =
    "#version 450 core\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0;\n"
    "    gl_Position = vec4(p, 0.0, 1.0);\n"
    "}\n";

// Bloom, step 1: the bright part of the frame at half size. A pixel's
// brightness is its largest channel; what is above the threshold is kept
// (colour scaled so the largest channel is brightness - threshold).
const char* kPrefilter =
    "#version 450 core\n"
    "layout(binding = 0) uniform sampler2D uSource;\n" STRATA_POST_BLOCK
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    vec2 uv = gl_FragCoord.xy / vec2(textureSize(uSource, 0) / 2);\n"
    "    vec2 o = uC.xy * 0.5;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    for (int i = 0; i < 4; ++i) {\n"
    "        vec2 s = vec2((i & 1) == 0 ? -1.0 : 1.0, (i & 2) == 0 ? -1.0 : 1.0);\n"
    "        vec3 c = texture(uSource, uv + s * o).rgb;\n"
    "        float br = max(c.r, max(c.g, c.b));\n"
    "        sum += c * (max(br - uA.x, 0.0) / max(br, 1e-4));\n"
    "    }\n"
    "    fragColor = vec4(sum * 0.25, 1.0);\n"
    "}\n";

// Bloom, step 2: each level is a quarter of the one before, averaged from four
// bilinear taps (each of which already averages 2x2 texels).
const char* kDown =
    "#version 450 core\n"
    "layout(binding = 0) uniform sampler2D uSource;\n" STRATA_POST_BLOCK
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    vec2 dst = vec2(textureSize(uSource, 0)) * 0.5;\n"
    "    vec2 uv = gl_FragCoord.xy / dst;\n"
    "    vec2 o = uC.xy * 0.5;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    for (int i = 0; i < 4; ++i) {\n"
    "        vec2 s = vec2((i & 1) == 0 ? -1.0 : 1.0, (i & 2) == 0 ? -1.0 : 1.0);\n"
    "        sum += texture(uSource, uv + s * o).rgb;\n"
    "    }\n"
    "    fragColor = vec4(sum * 0.25, 1.0);\n"
    "}\n";

// Bloom, step 3: from the smallest level up, each level's blurred result is
// added to the next larger one (the pipeline blends additively). The spread is
// the radius setting: the four taps sit that many texels of the small level
// from the centre, which widens the blur.
const char* kUp =
    "#version 450 core\n"
    "layout(binding = 0) uniform sampler2D uSource;\n" STRATA_POST_BLOCK
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    vec2 dstSize = vec2(textureSize(uSource, 0)) * 2.0;\n"
    "    vec2 uv = gl_FragCoord.xy / dstSize;\n"
    "    vec2 o = uC.xy * uA.z;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    for (int i = 0; i < 4; ++i) {\n"
    "        vec2 s = vec2((i & 1) == 0 ? -1.0 : 1.0, (i & 2) == 0 ? -1.0 : 1.0);\n"
    "        sum += texture(uSource, uv + s * o).rgb;\n"
    "    }\n"
    "    fragColor = vec4(sum * 0.25, 1.0);\n"
    "}\n";

// View-space reconstruction from the depth buffer and the frame's projection.
#define STRATA_POST_VIEWPOS                                                       \
    "float strataViewZ(float d) {\n"                                              \
    "    float ndc = 2.0 * d - 1.0;\n"                                            \
    "    float den = ndc * uProjection[2][3] - uProjection[2][2];\n"              \
    "    return (uProjection[3][2] - ndc * uProjection[3][3]) / den;\n"           \
    "}\n"                                                                         \
    "vec3 strataViewPos(vec2 pix, vec2 size, float d) {\n"                        \
    "    float z = strataViewZ(d);\n"                                             \
    "    vec2 ndc = pix / size * 2.0 - 1.0;\n"                                    \
    "    float w = uProjection[2][3] * z + uProjection[3][3];\n"                  \
    "    float x = (ndc.x * w - uProjection[2][0] * z - uProjection[3][0]) / uProjection[0][0];\n" \
    "    float y = (ndc.y * w - uProjection[2][1] * z - uProjection[3][1]) / uProjection[1][1];\n" \
    "    return vec3(x, y, z);\n"                                                 \
    "}\n"

// SSAO: 12 points in the hemisphere above the surface (turned a different
// amount at each pixel), within the radius; each counts as blocked when the
// depth buffer, seen from the camera through that point, is nearer than the
// point. A blocker more than the radius in front does not count (so a distant
// object does not darken what is behind it), and where the radius is under a
// few pixels on screen the effect fades out (no noise at the horizon).
// Result in red, 1 = open.
const char* kAo =
    "#version 450 core\n"
    "layout(binding = 0) uniform sampler2D uDepth;\n" STRATA_POST_BLOCK
    "layout(std140, binding = 0) uniform Frame {\n"
    "    mat4 uView;\n"
    "    mat4 uProjection;\n"
    "};\n" STRATA_POST_VIEWPOS
    "out vec4 fragColor;\n"
    "float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }\n"
    "void main() {\n"
    "    ivec2 ip = ivec2(gl_FragCoord.xy);\n"
    "    vec2 size = vec2(textureSize(uDepth, 0));\n"
    "    float d = texelFetch(uDepth, ip, 0).r;\n"
    "    if (d >= 1.0) { fragColor = vec4(1.0); return; }\n"
    "    vec3 p = strataViewPos(vec2(ip) + 0.5, size, d);\n"
    "    vec3 n = normalize(cross(dFdx(p), dFdy(p)));\n"
    "    if (dot(n, p) > 0.0) n = -n;\n"
    "    vec3 helper = abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);\n"
    "    vec3 t = normalize(cross(helper, n));\n"
    "    vec3 b = cross(n, t);\n"
    "    float turn = hash(gl_FragCoord.xy) * 6.2831853;\n"
    "    float radius = uB.x;\n"
    "    float occ = 0.0;\n"
    "    for (int i = 0; i < 12; ++i) {\n"
    "        float u = (float(i) + 0.5) / 12.0;\n"
    "        float phi = float(i) * 2.3999632 + turn;\n"
    "        float up = mix(0.12, 1.0, u);\n"
    "        float flat_ = sqrt(max(1.0 - up * up, 0.0));\n"
    "        vec3 dir = t * (cos(phi) * flat_) + b * (sin(phi) * flat_) + n * up;\n"
    "        vec3 s = p + dir * (radius * mix(0.15, 1.0, u * u));\n"
    "        vec4 clip = uProjection * vec4(s, 1.0);\n"
    "        vec2 sp = (clip.xy / clip.w * 0.5 + 0.5) * size;\n"
    "        if (sp.x < 0.0 || sp.y < 0.0 || sp.x >= size.x || sp.y >= size.y) continue;\n"
    "        float sd = texelFetch(uDepth, ivec2(sp), 0).r;\n"
    "        if (sd >= 1.0) continue;\n"
    "        float sz = strataViewZ(sd);\n"
    "        float blocked = sz > s.z + 0.03 * radius ? 1.0 : 0.0;\n"
    "        float reach = 1.0 - smoothstep(0.5 * radius, radius, abs(p.z - sz));\n"
    "        occ += blocked * reach;\n"
    "    }\n"
    "    float ao = clamp(1.0 - occ / 12.0, 0.0, 1.0);\n"
    "    float pixels = radius * uProjection[1][1] * 0.5 * size.y / max(-p.z, 1e-4);\n"
    "    ao = mix(1.0, ao, smoothstep(1.0, 3.0, pixels));\n"
    "    fragColor = vec4(vec3(pow(ao, uB.y)), 1.0);\n"
    "}\n";

// SSAO blur: 5x5 average that skips neighbours at a very different depth, so
// occlusion does not smear across an object's edge.
const char* kBlur =
    "#version 450 core\n"
    "layout(binding = 0) uniform sampler2D uAo;\n"
    "layout(binding = 1) uniform sampler2D uDepth;\n" STRATA_POST_BLOCK
    "layout(std140, binding = 0) uniform Frame {\n"
    "    mat4 uView;\n"
    "    mat4 uProjection;\n"
    "};\n" STRATA_POST_VIEWPOS
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    ivec2 ip = ivec2(gl_FragCoord.xy);\n"
    "    ivec2 hi = textureSize(uAo, 0) - 1;\n"
    "    float d0 = texelFetch(uDepth, ip, 0).r;\n"
    "    if (d0 >= 1.0) { fragColor = vec4(1.0); return; }\n"
    "    float z0 = strataViewZ(d0);\n"
    "    float sum = 0.0, weight = 0.0;\n"
    "    for (int y = -2; y <= 2; ++y) {\n"
    "        for (int x = -2; x <= 2; ++x) {\n"
    "            ivec2 q = clamp(ip + ivec2(x, y), ivec2(0), hi);\n"
    "            float dq = texelFetch(uDepth, q, 0).r;\n"
    "            if (dq >= 1.0) continue;\n"
    "            if (abs(strataViewZ(dq) - z0) > 0.05 * abs(z0)) continue;\n"
    "            sum += texelFetch(uAo, q, 0).r;\n"
    "            weight += 1.0;\n"
    "        }\n"
    "    }\n"
    "    fragColor = vec4(vec3(sum / max(weight, 1.0)), 1.0);\n"
    "}\n";

// Final: scene colour, plus the glow, times the occlusion, times the vignette.
const char* kComposite =
    "#version 450 core\n"
    "layout(binding = 0) uniform sampler2D uScene;\n"
    "layout(binding = 1) uniform sampler2D uBloom;\n"
    "layout(binding = 2) uniform sampler2D uAo;\n" STRATA_POST_BLOCK
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    ivec2 ip = ivec2(gl_FragCoord.xy);\n"
    "    vec2 uv = gl_FragCoord.xy / vec2(textureSize(uScene, 0));\n"
    "    vec3 c = texelFetch(uScene, ip, 0).rgb;\n"
    "    if (uC.z > 0.5) c *= texelFetch(uAo, ip, 0).r;\n"
    "    if (uA.w > 0.5) c += texture(uBloom, uv).rgb * uA.y;\n"
    "    if (uB.z > 0.0) {\n"
    "        float dist = length((uv - 0.5) * 2.0) * 0.70710678;\n"
    "        float t = smoothstep(uB.w, max(uB.w + 0.25, 1.0), dist);\n"
    "        c *= 1.0 - uB.z * t;\n"
    "    }\n"
    "    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

bool finite(float v) { return std::isfinite(v); }

}  // namespace

std::string validatePostFx(const StrataPostFx& fx) {
    char buffer[160];
    const uint32_t known = STRATA_POSTFX_BLOOM | STRATA_POSTFX_SSAO | STRATA_POSTFX_VIGNETTE;
    if (fx.flags & ~known) {
        std::snprintf(buffer, sizeof buffer, "post fx: unknown flags 0x%x", fx.flags & ~known);
        return buffer;
    }
    auto inRange = [](float v, float lo, float hi) { return finite(v) && v >= lo && v <= hi; };
    if ((fx.flags & STRATA_POSTFX_BLOOM) &&
        !(inRange(fx.bloom_threshold, 0.0f, 1.0f) && inRange(fx.bloom_intensity, 0.0f, 8.0f) &&
          inRange(fx.bloom_radius, 0.0f, 4.0f))) {
        return "post fx: bloom needs threshold in 0..1, intensity in 0..8 and radius in 0..4";
    }
    if ((fx.flags & STRATA_POSTFX_SSAO) &&
        !(finite(fx.ssao_radius) && fx.ssao_radius > 0.0f && fx.ssao_radius <= 1.0e6f &&
          inRange(fx.ssao_strength, 0.0f, 8.0f))) {
        return "post fx: ssao needs radius > 0 and strength in 0..8";
    }
    if ((fx.flags & STRATA_POSTFX_VIGNETTE) &&
        !(inRange(fx.vignette_strength, 0.0f, 1.0f) && inRange(fx.vignette_radius, 0.0f, 1.5f))) {
        return "post fx: vignette needs strength in 0..1 and radius in 0..1.5";
    }
    return {};
}

int bloomLevelCount(int width, int height) {
    int levels = 0;
    int w = width / 2, h = height / 2;
    while (levels < kBloomMaxLevels && w >= 2 && h >= 2) {
        ++levels;
        w /= 2;
        h /= 2;
    }
    return std::max(levels, 1);
}

PostFx::PostFx(rhi::GpuDevice& device, const StrataPostFx& fx) : device_(device), fx_(fx) {
    using namespace rhi;
    auto make = [&](const char* name, const char* fragment, BlendMode blend) {
        PipelineDesc desc;
        desc.name = name;
        desc.vertexSource = kVertex;
        desc.fragmentSource = fragment;
        desc.depthTest = DepthTest::Off;
        desc.depthWrite = false;
        desc.cull = CullMode::None;
        desc.blend = blend;
        return device_.createPipeline(desc);
    };
    composite_ = make("post_composite", kComposite, BlendMode::None);
    if (fx.flags & STRATA_POSTFX_BLOOM) {
        prefilter_ = make("post_bloom_prefilter", kPrefilter, BlendMode::None);
        down_ = make("post_bloom_down", kDown, BlendMode::None);
        up_ = make("post_bloom_up", kUp, BlendMode::Additive);
    }
    if (fx.flags & STRATA_POSTFX_SSAO) {
        ao_ = make("post_ssao", kAo, BlendMode::None);
        blur_ = make("post_ssao_blur", kBlur, BlendMode::None);
    }
    params_ = device_.createBuffer(sizeof(Params), nullptr, true, "strata.post-params");
}

PostFx::~PostFx() {
    releaseTargets();
    for (auto p : {prefilter_, down_, up_, ao_, blur_, composite_}) device_.destroy(p);
    device_.destroy(params_);
}

void PostFx::makeLevel(Level& level, int width, int height, const char* name) {
    rhi::TextureDesc color;
    color.width = width;
    color.height = height;
    color.format = rhi::TextureFormat::RGBA8;
    color.debugName = name;
    level.texture = device_.createTexture(color);
    rhi::TargetDesc target;
    target.color.texture = level.texture;
    target.debugName = name;
    level.target = device_.createTarget(target);
    level.width = width;
    level.height = height;
}

void PostFx::releaseTargets() {
    auto drop = [&](Level& level) {
        device_.destroy(level.target);
        device_.destroy(level.texture);
        level = Level{};
    };
    drop(scene_);
    drop(aoRaw_);
    drop(aoBlurred_);
    for (Level& level : bloom_) drop(level);
    sceneDepth_ = {};
    bloomLevels_ = 0;
    width_ = height_ = 0;
}

rhi::TargetHandle PostFx::sceneTarget(int width, int height, rhi::TextureHandle depth) {
    if (scene_.target && width == scene_.width && height == scene_.height && depth == sceneDepth_) return scene_.target;
    releaseTargets();
    // The scene's colour with the renderer's depth attachment, so the depth
    // readback and the overlays see the same buffer as without post-processing.
    rhi::TextureDesc color;
    color.width = width;
    color.height = height;
    color.format = rhi::TextureFormat::RGBA8;
    color.debugName = "strata.post-scene";
    scene_.texture = device_.createTexture(color);
    rhi::TargetDesc target;
    target.color.texture = scene_.texture;
    target.depth.texture = depth;
    target.debugName = "strata.post-scene";
    scene_.target = device_.createTarget(target);
    scene_.width = width;
    scene_.height = height;
    sceneDepth_ = depth;
    ensureTargets(width, height);
    return scene_.target;
}

void PostFx::ensureTargets(int width, int height) {
    width_ = width;
    height_ = height;
    if (fx_.flags & STRATA_POSTFX_SSAO) {
        makeLevel(aoRaw_, width, height, "strata.post-ao");
        makeLevel(aoBlurred_, width, height, "strata.post-ao-blur");
    }
    if (fx_.flags & STRATA_POSTFX_BLOOM) {
        bloomLevels_ = bloomLevelCount(width, height);
        int w = width, h = height;
        for (int i = 0; i < bloomLevels_; ++i) {
            w = std::max(w / 2, 1);
            h = std::max(h / 2, 1);
            makeLevel(bloom_[i], w, h, "strata.post-bloom");
        }
    }
}

void PostFx::uploadParams(float texelX, float texelY, float) {
    Params p{};
    p.a[0] = fx_.bloom_threshold;
    p.a[1] = fx_.bloom_intensity;
    p.a[2] = fx_.bloom_radius + 0.5f;
    p.a[3] = (fx_.flags & STRATA_POSTFX_BLOOM) ? 1.0f : 0.0f;
    p.b[0] = fx_.ssao_radius;
    p.b[1] = fx_.ssao_strength;
    p.b[2] = (fx_.flags & STRATA_POSTFX_VIGNETTE) ? fx_.vignette_strength : 0.0f;
    p.b[3] = fx_.vignette_radius;
    p.c[0] = texelX;
    p.c[1] = texelY;
    p.c[2] = (fx_.flags & STRATA_POSTFX_SSAO) ? 1.0f : 0.0f;
    device_.updateBuffer(params_, 0, sizeof p, &p);
}

void PostFx::fullscreen(const char* name, rhi::TargetHandle target, int width, int height,
                        rhi::PipelineHandle pipeline, rhi::TextureHandle t0, rhi::TextureHandle t1,
                        rhi::TextureHandle t2) {
    rhi::PassDesc pass;
    pass.name = name;
    pass.target = target;
    pass.width = width;
    pass.height = height;
    device_.beginPass(pass);
    device_.bindPipeline(pipeline);
    device_.bindUniformBuffer(5, params_, 0, sizeof(Params));
    if (t0) device_.bindTexture(0, t0);
    if (t1) device_.bindTexture(1, t1);
    if (t2) device_.bindTexture(2, t2);
    device_.drawFullscreenTriangle();
    device_.endPass();
}

int PostFx::run(rhi::TargetHandle destination, rhi::TextureHandle depth, int width, int height,
                rhi::BufferHandle frameUniforms, size_t frameUniformBytes) {
    int draws = 0;
    if (fx_.flags & STRATA_POSTFX_SSAO) {
        uploadParams(0, 0, 0);
        device_.bindUniformBuffer(0, frameUniforms, 0, frameUniformBytes);
        fullscreen("ssao", aoRaw_.target, width, height, ao_, depth, {}, {});
        device_.bindUniformBuffer(0, frameUniforms, 0, frameUniformBytes);
        fullscreen("ssao_blur", aoBlurred_.target, width, height, blur_, aoRaw_.texture, depth, {});
        draws += 2;
    }
    if (fx_.flags & STRATA_POSTFX_BLOOM) {
        // The prefilter reads the scene (texel size of the scene); each down
        // step reads the level above; each up step adds the smaller level into
        // the larger, with the smaller one's texel size.
        uploadParams(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height), 0);
        fullscreen("bloom_prefilter", bloom_[0].target, bloom_[0].width, bloom_[0].height, prefilter_,
                   scene_.texture, {}, {});
        ++draws;
        for (int i = 1; i < bloomLevels_; ++i) {
            uploadParams(1.0f / static_cast<float>(bloom_[i - 1].width), 1.0f / static_cast<float>(bloom_[i - 1].height), 0);
            fullscreen("bloom_down", bloom_[i].target, bloom_[i].width, bloom_[i].height, down_,
                       bloom_[i - 1].texture, {}, {});
            ++draws;
        }
        for (int i = bloomLevels_ - 1; i >= 1; --i) {
            uploadParams(1.0f / static_cast<float>(bloom_[i].width), 1.0f / static_cast<float>(bloom_[i].height), 0);
            fullscreen("bloom_up", bloom_[i - 1].target, bloom_[i - 1].width, bloom_[i - 1].height, up_,
                       bloom_[i].texture, {}, {});
            ++draws;
        }
    }
    uploadParams(0, 0, 0);
    const rhi::TextureHandle bloom = bloomLevels_ > 0 ? bloom_[0].texture : scene_.texture;
    const rhi::TextureHandle ao = (fx_.flags & STRATA_POSTFX_SSAO) ? aoBlurred_.texture : scene_.texture;
    fullscreen("post_composite", destination, width, height, composite_, scene_.texture, bloom, ao);
    return draws + 1;
}

}  // namespace strata::render
