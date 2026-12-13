// ABI 1.26: a host-context engine drawing into the host's own framebuffer
// object (strata_set_host_target), in three depth conventions, composited
// over host content with clear_flags 0, plus the terrain near clip ring. The
// "host" is a surfaceless EGL context made here with libEGL loaded at run
// time; with no EGL (or no GL 4.5) the tests report a skip and pass. This is
// the headless reproduction of the depth-merge spike: host pixels whose
// depth is nearer than Strata's terrain stay untouched, and terrain shows
// only where the host depth is still the far value. Windows (no dlfcn) and
// the web build (no libEGL, and no headless engine under Node) run only the
// null-argument checks.
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <dlfcn.h>
#include <unistd.h>
#define STRATA_TEST_EGL 1
#endif

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "strata/strata.h"
#include "test.hpp"

#ifdef STRATA_TEST_EGL
namespace {

using EglGetProc = void* (*)(const char*);
using EglDisplayT = void*;

constexpr unsigned kGlDepthComponent32F = 0x8CAC, kGlDepthAttachment = 0x8D00, kGlColorAttachment0 = 0x8CE0;
constexpr unsigned kGlFramebuffer = 0x8D40, kGlTexture2D = 0x0DE1, kGlRgba8 = 0x8058, kGlRgba = 0x1908;
constexpr unsigned kGlUnsignedByte = 0x1401, kGlDepthComponent = 0x1902, kGlFloat = 0x1406;
constexpr unsigned kGlColorBufferBit = 0x4000, kGlDepthBufferBit = 0x100, kGlScissorTest = 0x0C11;
constexpr unsigned kGlFramebufferComplete = 0x8CD5;

struct Gl {
    void (*genFramebuffers)(int, unsigned*);
    void (*bindFramebuffer)(unsigned, unsigned);
    void (*genTextures)(int, unsigned*);
    void (*bindTexture)(unsigned, unsigned);
    void (*texImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void*);
    void (*framebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
    unsigned (*checkFramebufferStatus)(unsigned);
    void (*clearColor)(float, float, float, float);
    void (*clearDepth)(double);
    void (*clear)(unsigned);
    void (*enable)(unsigned);
    void (*disable)(unsigned);
    void (*scissor)(int, int, int, int);
    void (*readPixels)(int, int, int, int, unsigned, unsigned, void*);
    void (*viewport)(int, int, int, int);
    void (*depthMask)(unsigned char);
    void (*colorMask)(unsigned char, unsigned char, unsigned char, unsigned char);
};

constexpr int kSize = 64;

// A current GL 4.5 context from libEGL, with no surface.
class HostContext {
public:
    HostContext() {
        setenv("EGL_PLATFORM", "surfaceless", 0);
        // As the headless surface does: on WSL2 Mesa's d3d12 driver can crash in eglInitialize.
        if (access("/dev/dxg", F_OK) == 0) setenv("GALLIUM_DRIVER", "llvmpipe", 0);
        lib_ = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
        if (!lib_) return;
        auto sym = [&](const char* n) { return dlsym(lib_, n); };
        auto getDisplay = reinterpret_cast<EglDisplayT (*)(void*)>(sym("eglGetDisplay"));
        auto init = reinterpret_cast<unsigned (*)(EglDisplayT, int*, int*)>(sym("eglInitialize"));
        auto bind = reinterpret_cast<unsigned (*)(unsigned)>(sym("eglBindAPI"));
        auto choose = reinterpret_cast<unsigned (*)(EglDisplayT, const int*, void**, int, int*)>(sym("eglChooseConfig"));
        auto create = reinterpret_cast<void* (*)(EglDisplayT, void*, void*, const int*)>(sym("eglCreateContext"));
        auto make = reinterpret_cast<unsigned (*)(EglDisplayT, void*, void*, void*)>(sym("eglMakeCurrent"));
        getProc_ = reinterpret_cast<EglGetProc>(sym("eglGetProcAddress"));
        if (!getDisplay || !init || !bind || !choose || !create || !make || !getProc_) return;
        display_ = getDisplay(nullptr);
        int major = 0, minor = 0;
        if (!display_ || !init(display_, &major, &minor) || !bind(0x30A2)) return;
        const int configAttribs[] = {0x3033, 1, 0x3040, 8, 0x3038};  // pbuffer, OPENGL_BIT, NONE
        void* config = nullptr;
        int count = 0;
        if (!choose(display_, configAttribs, &config, 1, &count) || count < 1) return;
        const int ctxAttribs[] = {0x3098, 4, 0x30FB, 5, 0x30FD, 1, 0x3038};
        void* ctx = create(display_, config, nullptr, ctxAttribs);
        if (!ctx || !make(display_, nullptr, nullptr, ctx)) return;
        auto load = [&](auto& fn, const char* name) { fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(getProc_(name)); };
        load(gl.genFramebuffers, "glGenFramebuffers");
        load(gl.bindFramebuffer, "glBindFramebuffer");
        load(gl.genTextures, "glGenTextures");
        load(gl.bindTexture, "glBindTexture");
        load(gl.texImage2D, "glTexImage2D");
        load(gl.framebufferTexture2D, "glFramebufferTexture2D");
        load(gl.checkFramebufferStatus, "glCheckFramebufferStatus");
        load(gl.clearColor, "glClearColor");
        load(gl.clearDepth, "glClearDepth");
        load(gl.clear, "glClear");
        load(gl.enable, "glEnable");
        load(gl.disable, "glDisable");
        load(gl.scissor, "glScissor");
        load(gl.readPixels, "glReadPixels");
        load(gl.viewport, "glViewport");
        load(gl.depthMask, "glDepthMask");
        load(gl.colorMask, "glColorMask");
        ok_ = gl.genFramebuffers && gl.clearDepth && gl.readPixels && gl.framebufferTexture2D;
    }
    bool ok() const { return ok_; }
    EglGetProc getProc() const { return getProc_; }
    Gl gl{};

private:
    void* lib_ = nullptr;
    EglDisplayT display_ = nullptr;
    EglGetProc getProc_ = nullptr;
    bool ok_ = false;
};

void* getProcThunk(const char* name, void* user) { return reinterpret_cast<EglGetProc>(user)(name); }

// The projection's depth-buffer value for a point `distance` in front of the camera.
float depthValue(const StrataCamera& camera, int convention, float distance) {
    const float a = camera.projection[10], b = camera.projection[14];
    const float ndc = (a * -distance + b) / distance;
    return convention == STRATA_DEPTH_GL ? ndc * 0.5f + 0.5f : ndc;
}

struct Frame {
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    const uint8_t* at(int x, int yFromTop) const { return &px[(static_cast<size_t>(yFromTop) * w + x) * 4]; }
};

// One composite: the host fills its FBO (red colour; left half has a near
// object's depth, the right half the far value, blue sky above y == 20), then
// Strata draws a green ground plane over it.
bool compose(const HostContext& host, int convention, float ring, Frame& out, bool& sawUnsupported) {
    const Gl& gl = host.gl;
    unsigned fbo = 0, colorTex = 0, depthTex = 0;
    gl.genFramebuffers(1, &fbo);
    gl.genTextures(1, &colorTex);
    gl.bindTexture(kGlTexture2D, colorTex);
    gl.texImage2D(kGlTexture2D, 0, static_cast<int>(kGlRgba8), kSize, kSize, 0, kGlRgba, kGlUnsignedByte, nullptr);
    gl.genTextures(1, &depthTex);
    gl.bindTexture(kGlTexture2D, depthTex);
    gl.texImage2D(kGlTexture2D, 0, static_cast<int>(kGlDepthComponent32F), kSize, kSize, 0, kGlDepthComponent, kGlFloat,
                  nullptr);
    gl.bindFramebuffer(kGlFramebuffer, fbo);
    gl.framebufferTexture2D(kGlFramebuffer, kGlColorAttachment0, kGlTexture2D, colorTex, 0);
    gl.framebufferTexture2D(kGlFramebuffer, kGlDepthAttachment, kGlTexture2D, depthTex, 0);
    if (gl.checkFramebufferStatus(kGlFramebuffer) != kGlFramebufferComplete) return false;

    StrataEngineDesc desc{};
    desc.struct_size = sizeof desc;
    desc.abi_version = STRATA_ABI_VERSION;
    desc.surface = STRATA_SURFACE_HOST_CONTEXT;
    desc.width = kSize;
    desc.height = kSize;
    desc.get_proc_address = getProcThunk;
    desc.get_proc_address_user = reinterpret_cast<void*>(host.getProc());
    StrataEngine* engine = nullptr;
    if (strata_create(&desc, &engine) != STRATA_OK) return false;

    const float eye[3] = {0, 10, 20}, target[3] = {0, 0, 0}, up[3] = {0, 1, 0};
    StrataCamera camera{};
    strata_camera_look_at(eye, target, up, 60.0f, 1.0f, 0.1f, 500.0f, &camera);
    const float n = 0.1f, f = 500.0f;
    if (convention == STRATA_DEPTH_ZERO_ONE) {
        camera.projection[10] = f / (n - f);
        camera.projection[14] = f * n / (n - f);
    } else if (convention == STRATA_DEPTH_REVERSED_Z) {
        camera.projection[10] = n / (f - n);
        camera.projection[14] = n * f / (f - n);
    }
    CHECK(strata_set_camera(engine, &camera) == STRATA_OK);

    // The host's frame. Its depth for the "near object" is 1 unit from the eye.
    gl.bindFramebuffer(kGlFramebuffer, fbo);
    gl.viewport(0, 0, kSize, kSize);
    gl.disable(kGlScissorTest);
    gl.depthMask(1);
    gl.colorMask(1, 1, 1, 1);
    const double far = convention == STRATA_DEPTH_REVERSED_Z ? 0.0 : 1.0;
    gl.clearColor(0, 0, 1, 1);  // blue "sky"
    gl.clearDepth(far);
    gl.clear(kGlColorBufferBit | kGlDepthBufferBit);
    gl.enable(kGlScissorTest);
    gl.scissor(0, 0, kSize / 2, kSize);  // left half: a near host object
    gl.clearColor(1, 0, 0, 1);
    gl.clearDepth(depthValue(camera, convention, 1.0f));
    gl.clear(kGlColorBufferBit | kGlDepthBufferBit);
    gl.disable(kGlScissorTest);
    gl.bindFramebuffer(kGlFramebuffer, 0);  // the host leaves something else bound

    StrataStatus status = strata_set_host_target(engine, fbo, kSize, kSize, convention);
    CHECK(status == STRATA_OK);
    StrataLighting lighting{};
    lighting.mode = STRATA_LIGHTING_LEGACY;
    lighting.legacy_direction[1] = -1.0f;
    lighting.legacy_ambient = 1.0f;
    CHECK(strata_set_lighting(engine, &lighting) == STRATA_OK);
    const float heights[4] = {0, 0, 0, 0};
    StrataTerrainTile tile{};
    tile.origin[0] = -50;
    tile.origin[2] = -50;
    tile.cell_size = 100.0f;
    tile.samples_x = 2;
    tile.samples_z = 2;
    tile.heights = heights;
    tile.color[1] = 1.0f;
    tile.color[3] = 1.0f;
    CHECK(strata_set_terrain(engine, &tile) == STRATA_OK);
    CHECK(strata_set_near_clip_ring(engine, ring) == STRATA_OK);

    StrataFrameDesc frame{};  // clear_flags 0: draw over the host's colour and depth
    CHECK(strata_begin_frame(engine, &frame) == STRATA_OK);
    status = strata_end_frame(engine);
    sawUnsupported = status == STRATA_ERROR_UNSUPPORTED;
    CHECK(status == STRATA_OK);
    
    out.px.assign(static_cast<size_t>(kSize) * kSize * 4, 0);
    CHECK(strata_read_pixels_rgba8(engine, out.px.data(), static_cast<int32_t>(out.px.size()), &out.w, &out.h) ==
          STRATA_OK);
    strata_destroy(engine);
    return true;
}

bool isColor(const uint8_t* p, int r, int g, int b) {
    return std::abs(p[0] - r) <= 2 && std::abs(p[1] - g) <= 2 && std::abs(p[2] - b) <= 2;
}

}  // namespace

TEST(host_target_composites_over_host_depth_in_every_convention) {
    HostContext host;
    if (!host.ok()) {
        std::puts("  (skipped: no EGL / GL 4.5 context)");
        return;
    }
    for (int convention : {STRATA_DEPTH_GL, STRATA_DEPTH_ZERO_ONE, STRATA_DEPTH_REVERSED_Z}) {
        Frame frame;
        bool unsupported = false;
        CHECK(compose(host, convention, 0.0f, frame, unsupported));
        if (frame.px.empty()) return;
        int hostPixels = 0, hostUntouched = 0, groundPixels = 0, skyUntouched = 0, skyPixels = 0;
        for (int y = 0; y < kSize; ++y) {
            for (int x = 0; x < kSize; ++x) {
                const uint8_t* p = frame.at(x, y);
                if (x < kSize / 2) {  // host depth 1 unit from the eye: Strata's ground is further
                    ++hostPixels;
                    if (isColor(p, 255, 0, 0)) ++hostUntouched;
                } else if (isColor(p, 0, 255, 0)) {
                    ++groundPixels;
                } else {
                    ++skyPixels;
                    if (isColor(p, 0, 0, 255)) ++skyUntouched;
                }
            }
        }
        CHECK(hostUntouched == hostPixels);   // host pixels with nearer depth: untouched
        CHECK(groundPixels > 200);            // far terrain shows where host depth is the far value
        CHECK(skyUntouched == skyPixels);     // and nothing else changed
        CHECK(isColor(frame.at(48, 62), 0, 255, 0));
        CHECK(isColor(frame.at(48, 2), 0, 0, 255));
        CHECK(isColor(frame.at(16, 62), 255, 0, 0));
    }
}

TEST(host_target_near_clip_ring_removes_terrain_inside_it) {
    HostContext host;
    if (!host.ok()) {
        std::puts("  (skipped: no EGL / GL 4.5 context)");
        return;
    }
    Frame all, none;
    bool unsupported = false;
    CHECK(compose(host, STRATA_DEPTH_ZERO_ONE, 0.0f, all, unsupported));
    CHECK(compose(host, STRATA_DEPTH_ZERO_ONE, 1000.0f, none, unsupported));
    if (all.px.empty() || none.px.empty()) return;
    CHECK(isColor(all.at(48, 62), 0, 255, 0));
    CHECK(isColor(none.at(48, 62), 0, 0, 255));  // the host's clear colour: the ground was never drawn
    CHECK(isColor(none.at(16, 62), 255, 0, 0));
}

#endif  // STRATA_TEST_EGL

TEST(host_target_arguments_are_validated) {
    CHECK(strata_set_host_target(nullptr, 0, 0, 0, 0) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_set_near_clip_ring(nullptr, 1.0f) == STRATA_ERROR_INVALID_ARGUMENT);
#ifdef STRATA_TEST_EGL
    StrataEngineDesc desc{};
    desc.struct_size = sizeof desc;
    desc.abi_version = STRATA_ABI_VERSION;
    desc.surface = STRATA_SURFACE_HEADLESS;
    desc.width = 16;
    desc.height = 16;
    StrataEngine* engine = nullptr;
    if (strata_create(&desc, &engine) != STRATA_OK) return;
    CHECK(strata_set_host_target(engine, 0, 0, 0, 0) == STRATA_ERROR_UNSUPPORTED);  // not a host surface
    CHECK(strata_set_near_clip_ring(engine, -1.0f) == STRATA_ERROR_INVALID_ARGUMENT);
    CHECK(strata_set_near_clip_ring(engine, 5.0f) == STRATA_OK);
    strata_destroy(engine);
#endif
}
