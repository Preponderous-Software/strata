// The platform layer: where a GL context comes from (GL 4.5 core, or GLES 3.0
// for WebGL 2), where input comes from, and where finished frames go.
//
// Three implementations sit behind one interface:
//   SdlSurface   an SDL3 window with its own context (games, Xvfb fallback)
//   EglSurface   an EGL surfaceless context with no window (CI, golden images)
//   HostSurface  the context the host already made current (BN phase B1,
//                where Silk.NET still owns the window)
#pragma once

#include <memory>
#include <string>

#include "strata/strata.h"

namespace strata::platform {

// Which GL a surface creates (or, for a host context, which GL the host made).
enum class GlApi {
    Gl45,   // desktop OpenGL 4.5 core: the default
    Gles3,  // OpenGL ES 3.0: always under Emscripten (WebGL 2); natively when
            // the environment sets STRATA_GL_API=gles3 (tests, and GLES-only
            // devices)
};

// The API this process asks for. Throws strata::Error on an unknown
// STRATA_GL_API value.
GlApi requestedGlApi();

// The API a STRATA_GL_API value names: nullptr, "" and "gl45" are Gl45, "gles3"
// is Gles3. Throws strata::Error on anything else. requestedGlApi() is this
// applied to the environment.
GlApi parseGlApi(const char* value);

// What STRATA_DRIVE_SURFACE does to the surface of a driven game that asked
// for a window: "headless" turns it into a headless surface (and drops the
// flags only a window has), "window", nullptr and "" keep it, anything else
// keeps it too but is reported as invalid.
struct DriveSurfaceChoice {
    enum class Outcome { Unchanged, Headless, Invalid };
    Outcome outcome = Outcome::Unchanged;
    int32_t surface = STRATA_SURFACE_WINDOW;
    uint32_t flags = 0;
};
DriveSurfaceChoice chooseDriveSurface(int32_t surface, uint32_t flags, const char* override);

class Surface {
public:
    virtual ~Surface() = default;

    // GL entry point lookup for glad. Valid while the context is current.
    virtual void* procAddress(const char* name) = 0;

    // True when there is no default framebuffer worth drawing to, so the
    // renderer must draw into an offscreen target of drawableSize().
    virtual bool needsOffscreenTarget() const = 0;

    // True when the GL context belongs to someone else, whose state the
    // renderer must leave as it found it (a host context, unless the host
    // passed STRATA_FLAG_NO_HOST_STATE).
    virtual bool isHostOwned() const { return false; }

    virtual bool pollEvent(StrataEvent& out) {
        (void)out;
        return false;
    }

    // ABI 1.8. Hides and captures the cursor, reporting mouse motion as
    // relative movement only. Only a window surface can; the default throws
    // STRATA_ERROR_UNSUPPORTED.
    virtual void setRelativeMouseMode(bool enabled);

    // ABI 1.17. Borderless desktop fullscreen, or back to a window. Only a
    // window surface can; the default throws STRATA_ERROR_UNSUPPORTED and
    // reports false.
    virtual void setFullscreen(bool enabled);
    virtual bool isFullscreen() const { return false; }

    virtual void drawableSize(int& width, int& height) const = 0;
    virtual void resize(int width, int height) = 0;
    // Called as a frame starts (the first strata_poll_event or
    // strata_begin_frame of it): a browser window surface applies a resize it
    // put off until now. The others do nothing.
    virtual void frameStarting() {}
    virtual void present() {}

    virtual const char* kind() const = 0;
};

// The Mesa driver the headless (EGL) surface asks for before it initialises
// EGL, or nullptr to leave Mesa's own choice alone. On WSL2 with a GPU
// (has_dxg: /dev/dxg exists), Mesa picks its d3d12 driver, and with Mesa
// 21.2 and the NVIDIA WSL driver eglInitialize segfaults inside it, taking
// the host with it. So there Strata asks for llvmpipe, unless the host has
// already chosen a driver: any of GALLIUM_DRIVER, LIBGL_ALWAYS_SOFTWARE or
// MESA_LOADER_DRIVER_OVERRIDE set (even to an empty string) is left as it is.
// GALLIUM_DRIVER=d3d12 therefore opts back in to the GPU. env is getenv, or a
// stand-in for tests.
const char* headlessMesaDriverOverride(bool has_dxg, const char* (*env)(const char* name));

// Picks the implementation for desc->surface. Throws strata::Error.
std::unique_ptr<Surface> createSurface(const StrataEngineDesc& desc, GlApi api);

std::unique_ptr<Surface> createHostSurface(const StrataEngineDesc& desc);
#if defined(STRATA_HAVE_SDL)
std::unique_ptr<Surface> createSdlSurface(const StrataEngineDesc& desc, GlApi api);
#endif
#if defined(STRATA_HAVE_EGL)
std::unique_ptr<Surface> createEglSurface(const StrataEngineDesc& desc, GlApi api);
#endif

}  // namespace strata::platform
