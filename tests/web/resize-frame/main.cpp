// strata-resize-frame: a window-surface engine on a canvas whose page resizes
// it from a ResizeObserver, as the Strata games do (tests/web/run_resize_frame.cjs
// drives it in headless Chromium; see shell.html).
//
// Every frame polls events (keeping the last STRATA_EVENT_RESIZED), clears
// the canvas to one opaque colour and presents. The page calls rf_resize from
// its ResizeObserver, which runs after the frame's requestAnimationFrame
// callbacks; a second observer then looks at what the browser is about to
// show. Setting a canvas's size clears it, so the engine must not change the
// canvas there but just before its next frame draws.
#include <emscripten/emscripten.h>

#include <cstdio>

#include "strata/strata.h"

namespace {
StrataEngine* gEngine = nullptr;
int gFrames = 0;
int gEventW = 0, gEventH = 0;

void frame() {
    StrataEvent ev;
    while (strata_poll_event(gEngine, &ev)) {
        if (ev.type == STRATA_EVENT_RESIZED) {
            gEventW = ev.width;
            gEventH = ev.height;
        }
    }
    StrataFrameDesc desc{};
    desc.clear_flags = STRATA_CLEAR_COLOR | STRATA_CLEAR_DEPTH;
    desc.clear_color[0] = 0.2f;
    desc.clear_color[1] = 0.6f;
    desc.clear_color[2] = 0.9f;
    desc.clear_color[3] = 1.0f;
    if (strata_begin_frame(gEngine, &desc) != STRATA_OK || strata_end_frame(gEngine) != STRATA_OK) {
        std::fprintf(stderr, "strata-resize-frame: frame failed: %s\n", strata_last_error());
        emscripten_cancel_main_loop();
        return;
    }
    strata_present(gEngine);
    ++gFrames;
}
}  // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE int rf_frames() { return gFrames; }
EMSCRIPTEN_KEEPALIVE int rf_resize(int w, int h) { return strata_resize(gEngine, w, h); }
// strata_get_drawable_size, packed as width * 65536 + height.
EMSCRIPTEN_KEEPALIVE int rf_drawable() {
    int32_t w = 0, h = 0;
    strata_get_drawable_size(gEngine, &w, &h);
    return w * 65536 + h;
}
EMSCRIPTEN_KEEPALIVE int rf_event() { return gEventW * 65536 + gEventH; }
EMSCRIPTEN_KEEPALIVE void rf_pause(int paused) {
    if (paused) emscripten_pause_main_loop();
    else emscripten_resume_main_loop();
}
}

int main() {
    StrataEngineDesc desc{};
    desc.struct_size = sizeof desc;
    desc.abi_version = STRATA_ABI_VERSION;
    desc.surface = STRATA_SURFACE_WINDOW;
    desc.width = 320;
    desc.height = 200;
    desc.title = "strata-resize-frame";
    if (strata_create(&desc, &gEngine) != STRATA_OK) {
        std::fprintf(stderr, "strata-resize-frame: strata_create failed\n");
        return 1;
    }
    emscripten_set_main_loop(frame, 0, false);
    return 0;
}
