// SDL3 window with its own OpenGL 4.5 core context, or an OpenGL ES 3.0 one
// (under Emscripten: a WebGL 2 context on the page's canvas).
#include <SDL3/SDL.h>

#include <cmath>
#include <cstring>

#if defined(__EMSCRIPTEN__)
#include <emscripten/html5.h>
#endif

#include "core/error.hpp"
#include "core/log.hpp"
#include "platform/surface.hpp"

namespace strata::platform {
namespace {

class SdlSurface final : public Surface {
public:
    SdlSurface() = default;

    // Separate from the constructor so that a failure part-way still runs the
    // destructor and releases whatever was created.
    void init(const StrataEngineDesc& desc, GlApi api) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            fail(STRATA_ERROR_PLATFORM, "SDL_InitSubSystem(VIDEO) failed: %s", SDL_GetError());
        }
        videoInitialised_ = true;
        // A hidden window standing in for a headless surface (where the build
        // has no EGL: Windows, macOS) has no cursor to capture, and it behaves
        // as the EGL one does: it draws into an offscreen target of exactly
        // the requested size, reports no platform events, and present does
        // nothing. Its own framebuffer is never drawn to or read, since a
        // hidden window's pixels are not guaranteed to exist (and on some
        // platforms its size changes asynchronously or with display scaling).
        // In a browser the stand-in stays a hidden canvas drawn directly, as
        // before (docs/WEB.md).
        windowSurface_ = desc.surface == STRATA_SURFACE_WINDOW;
#if defined(__EMSCRIPTEN__)
        standIn_ = false;
#else
        standIn_ = !windowSurface_;
#endif
        width_ = desc.width;
        height_ = desc.height;

        const bool gles = api == GlApi::Gles3;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, gles ? 3 : 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gles ? 0 : 5);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                            gles ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
#if defined(__EMSCRIPTEN__)
        // An opaque canvas: with alpha the page would show through wherever
        // blending left destination alpha below one. No multisampling, so the
        // browser draws the same pixels as the golden images.
        SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
#else
        SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
#endif
        if (desc.flags & STRATA_FLAG_DEBUG_CONTEXT) {
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
        }

        SDL_WindowFlags windowFlags = SDL_WINDOW_OPENGL;
        if (!standIn_) {
            windowFlags |= SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        }
        if ((desc.flags & STRATA_FLAG_HIDDEN_WINDOW) || standIn_) {
            windowFlags |= SDL_WINDOW_HIDDEN;
        }
        const char* title = desc.title ? desc.title : "Strata";
        window_ = SDL_CreateWindow(title, desc.width, desc.height, windowFlags);
        if (!window_) {
            fail(STRATA_ERROR_PLATFORM, "SDL_CreateWindow failed: %s", SDL_GetError());
        }
        context_ = SDL_GL_CreateContext(window_);
        if (!context_) {
            fail(STRATA_ERROR_PLATFORM, "could not create an %s context: %s",
                 gles ? "OpenGL ES 3.0 (WebGL 2)" : "OpenGL 4.5 core", SDL_GetError());
        }
        if (!SDL_GL_MakeCurrent(window_, context_)) {
            fail(STRATA_ERROR_PLATFORM, "SDL_GL_MakeCurrent failed: %s", SDL_GetError());
        }
#if !defined(__EMSCRIPTEN__)
        // In a browser the page's main loop paces frames (requestAnimationFrame).
        SDL_GL_SetSwapInterval((desc.flags & STRATA_FLAG_VSYNC) ? 1 : 0);
#endif
        // Text entry (names, console commands) arrives as TEXT_INPUT events.
        // Not on the stand-in: it has no platform input to report.
        if (!standIn_) SDL_StartTextInput(window_);
        logf(LogLevel::Info, "%s: SDL %d.%d.%d, video driver %s",
             standIn_ ? "headless surface (hidden window, offscreen target)" : "window surface",
             SDL_VERSIONNUM_MAJOR(SDL_GetVersion()), SDL_VERSIONNUM_MINOR(SDL_GetVersion()),
             SDL_VERSIONNUM_MICRO(SDL_GetVersion()), SDL_GetCurrentVideoDriver());
    }

    ~SdlSurface() override {
#if defined(__EMSCRIPTEN__)
        if (resizeFrame_) emscripten_cancel_animation_frame(resizeFrame_);
#endif
        if (context_) SDL_GL_DestroyContext(context_);
        if (window_) SDL_DestroyWindow(window_);
        if (videoInitialised_) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    void* procAddress(const char* name) override { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); }
    bool needsOffscreenTarget() const override { return standIn_; }

    bool pollEvent(StrataEvent& out) override {
        if (standIn_) {
            // Keep the hidden window's queue drained, but report nothing: a
            // headless surface has no platform events, only injected ones.
            SDL_PumpEvents();
            SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
            return false;
        }
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            std::memset(&out, 0, sizeof out);
            if (translate(event, out)) {
                return true;
            }
        }
        return false;
    }

    void drawableSize(int& width, int& height) const override {
        if (standIn_) {
            width = width_;
            height = height_;
            return;
        }
#if defined(__EMSCRIPTEN__)
        if (resizePending_) {
            // What SDL will make the canvas when the resize is applied (the
            // window has SDL_WINDOW_HIGH_PIXEL_DENSITY: CSS size times the
            // device pixel ratio).
            const float ratio = static_cast<float>(emscripten_get_device_pixel_ratio());
            width = static_cast<int>(std::lround(static_cast<float>(pendingWidth_) * ratio));
            height = static_cast<int>(std::lround(static_cast<float>(pendingHeight_) * ratio));
            return;
        }
#endif
        if (!SDL_GetWindowSizeInPixels(window_, &width, &height)) {
            width = height = 0;
        }
    }

    void setRelativeMouseMode(bool enabled) override {
        if (!windowSurface_) {
            fail(STRATA_ERROR_UNSUPPORTED,
                 "relative mouse mode needs a window surface; this is a headless one (a hidden window)");
        }
        if (!SDL_SetWindowRelativeMouseMode(window_, enabled)) {
            fail(STRATA_ERROR_PLATFORM, "SDL_SetWindowRelativeMouseMode failed: %s", SDL_GetError());
        }
        relativeMouse_ = enabled;
    }

    void setFullscreen(bool enabled) override {
        if (!windowSurface_) {
            fail(STRATA_ERROR_UNSUPPORTED, "fullscreen needs a window surface; this is a headless one (a hidden window)");
        }
        if (enabled == isFullscreen()) return;
#if defined(__EMSCRIPTEN__)
        applyPendingResize();  // in the order they were asked for
#endif
        // No mode is set first (SDL_SetWindowFullscreenMode), so SDL uses
        // borderless fullscreen at the desktop's resolution: no video mode
        // change, and the window comes back at its old size afterwards.
        if (!SDL_SetWindowFullscreen(window_, enabled)) {
            fail(STRATA_ERROR_PLATFORM, "SDL_SetWindowFullscreen failed: %s", SDL_GetError());
        }
        // SDL may apply the change asynchronously (X11, Wayland, browsers);
        // wait for it so strata_drawable_size is right when this returns.
        // The resize still reaches the host as STRATA_EVENT_RESIZED.
        SDL_SyncWindow(window_);
    }

    bool isFullscreen() const override {
        return windowSurface_ && (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
    }

    void resize(int width, int height) override {
        if (standIn_) {
            width_ = width;
            height_ = height;
            return;
        }
#if defined(__EMSCRIPTEN__)
        // Setting a canvas's size clears it, and pages call this from a
        // ResizeObserver, which runs after the frame's requestAnimationFrame
        // callbacks: the browser would then paint the cleared canvas for a
        // frame (asn1-viz#20). So the canvas takes its new size just before
        // the next frame draws (frameStarting), in the requestAnimationFrame
        // callback that draws it; until then the browser shows the last
        // frame, scaled. If no frame comes (a paused main loop), the next
        // animation frame applies it. strata_get_drawable_size reports the
        // new size at once. SDL_SetWindowSize refuses a size under 1.
        if (windowSurface_) {
            if (width < 1 || height < 1) return;
            pendingWidth_ = width;
            pendingHeight_ = height;
            resizePending_ = true;
            if (!resizeFrame_) resizeFrame_ = emscripten_request_animation_frame(&SdlSurface::onAnimationFrame, this);
            return;
        }
#endif
        SDL_SetWindowSize(window_, width, height);
    }
    void frameStarting() override {
#if defined(__EMSCRIPTEN__)
        applyPendingResize();
#endif
    }
    void present() override {
        if (!standIn_) SDL_GL_SwapWindow(window_);
    }
    const char* kind() const override { return standIn_ ? "headless" : "window"; }

private:
#if defined(__EMSCRIPTEN__)
    void applyPendingResize() {
        if (!resizePending_) return;
        resizePending_ = false;
        SDL_SetWindowSize(window_, pendingWidth_, pendingHeight_);
    }
    static bool onAnimationFrame(double, void* user) {
        auto* self = static_cast<SdlSurface*>(user);
        self->resizeFrame_ = 0;
        self->applyPendingResize();
        return false;
    }
#endif
    bool translate(const SDL_Event& event, StrataEvent& out) const {
        switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                out.type = STRATA_EVENT_QUIT;
                return true;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                out.type = event.type == SDL_EVENT_KEY_DOWN ? STRATA_EVENT_KEY_DOWN : STRATA_EVENT_KEY_UP;
                out.scancode = static_cast<int32_t>(event.key.scancode);
                out.modifiers = static_cast<int32_t>(event.key.mod);
                out.repeat = event.key.repeat ? 1 : 0;
                return true;
            case SDL_EVENT_MOUSE_MOTION:
                out.type = STRATA_EVENT_MOUSE_MOTION;
                // In relative mode the cursor is hidden and held still, so
                // only the movement means anything (x and y stay 0).
                if (!relativeMouse_) {
                    out.x = event.motion.x;
                    out.y = event.motion.y;
                }
                out.dx = event.motion.xrel;
                out.dy = event.motion.yrel;
                return true;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                out.type = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? STRATA_EVENT_MOUSE_BUTTON_DOWN
                                                                     : STRATA_EVENT_MOUSE_BUTTON_UP;
                out.button = event.button.button;
                out.x = event.button.x;
                out.y = event.button.y;
                return true;
            case SDL_EVENT_MOUSE_WHEEL:
                out.type = STRATA_EVENT_MOUSE_WHEEL;
                out.x = event.wheel.x;
                out.y = event.wheel.y;
                return true;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                out.type = STRATA_EVENT_RESIZED;
                out.width = event.window.data1;
                out.height = event.window.data2;
                return true;
            case SDL_EVENT_TEXT_INPUT:
                out.type = STRATA_EVENT_TEXT_INPUT;
                if (event.text.text) {
                    std::strncpy(out.text, event.text.text, sizeof out.text - 1);
                }
                return true;
            default:
                return false;
        }
    }

    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    bool videoInitialised_ = false;
    bool windowSurface_ = false;
    bool relativeMouse_ = false;
    bool standIn_ = false;
#if defined(__EMSCRIPTEN__)
    // A resize waiting for the next frame (see resize).
    bool resizePending_ = false;
    int pendingWidth_ = 0;
    int pendingHeight_ = 0;
    int resizeFrame_ = 0;   // the fallback animation frame's id, 0 when none
#endif  // a native hidden window standing in for headless
    int width_ = 0;  // the stand-in's offscreen size (window surfaces ask SDL)
    int height_ = 0;
};

}  // namespace

std::unique_ptr<Surface> createSdlSurface(const StrataEngineDesc& desc, GlApi api) {
    auto surface = std::make_unique<SdlSurface>();
    surface->init(desc, api);
    return surface;
}

}  // namespace strata::platform
