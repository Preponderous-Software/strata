// Screen-space post-processing (ABI 1.27): bloom, SSAO and a vignette.
//
// Everything here is created on first use and destroyed when the effects are
// turned off, so a frame with none enabled costs nothing: Renderer holds no
// PostFx then. The effects run on the finished frame (after the tonemap and
// sRGB encode the lit shaders do), reading its colour and depth.
#pragma once

#include <cstdint>
#include <string>

#include "rhi/gpu_device.hpp"
#include "strata/strata.h"

namespace strata::render {

// Empty when `fx` is acceptable; otherwise what is wrong with it. Only the
// fields of an enabled effect are checked.
std::string validatePostFx(const StrataPostFx& fx);

// Number of levels of the bloom chain for a frame of this size (half size,
// quarter, ...), at least 1 and at most kBloomMaxLevels, never below 2 pixels.
constexpr int kBloomMaxLevels = 5;
int bloomLevelCount(int width, int height);

class PostFx {
public:
    PostFx(rhi::GpuDevice& device, const StrataPostFx& fx);
    ~PostFx();
    PostFx(const PostFx&) = delete;
    PostFx& operator=(const PostFx&) = delete;

    void set(const StrataPostFx& fx) { fx_ = fx; }

    // The colour+depth target the scene is drawn into instead of the
    // surface's. `depth` is the offscreen depth texture the renderer owns.
    rhi::TargetHandle sceneTarget(int width, int height, rhi::TextureHandle depth);

    // Draws the effects from the scene target's colour and `depth` into
    // `destination` (empty: the default framebuffer). `frameUniforms` is the
    // renderer's Frame block (binding 0), which SSAO reads the projection
    // from. Returns the number of draw calls.
    int run(rhi::TargetHandle destination, rhi::TextureHandle depth, int width, int height,
            rhi::BufferHandle frameUniforms, size_t frameUniformBytes);

private:
    struct Level {
        rhi::TextureHandle texture;
        rhi::TargetHandle target;
        int width = 0, height = 0;
    };
    void releaseTargets();
    void ensureTargets(int width, int height);
    void makeLevel(Level& level, int width, int height, const char* name);
    void uploadParams(float texelX, float texelY, float extra);
    void fullscreen(const char* name, rhi::TargetHandle target, int width, int height, rhi::PipelineHandle pipeline,
                    rhi::TextureHandle t0, rhi::TextureHandle t1, rhi::TextureHandle t2);

    rhi::GpuDevice& device_;
    StrataPostFx fx_;
    rhi::PipelineHandle prefilter_, down_, up_, ao_, blur_, composite_;
    rhi::BufferHandle params_;

    Level scene_;  // colour + (borrowed) depth
    rhi::TextureHandle sceneDepth_;
    Level aoRaw_, aoBlurred_;
    Level bloom_[kBloomMaxLevels];
    int bloomLevels_ = 0;
    int width_ = 0, height_ = 0;
};

}  // namespace strata::render
