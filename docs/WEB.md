# Strata in the browser (WebGL 2)

Strata builds with [Emscripten](https://emscripten.org) and draws through
WebGL 2. The C ABI (`include/strata/strata.h`) is the same in the browser as on
the desktop, so a host that already calls it recompiles without code changes.
Only who runs the frame loop differs (see [The frame loop](#the-frame-loop)).

## What runs where

| | Desktop (default) | Browser |
|---|---|---|
| GL | OpenGL 4.5 core, direct state access (`src/rhi/gl45_device.cpp`) | WebGL 2 = OpenGL ES 3.0 (`src/rhi/gles3_device.cpp`) |
| Shaders | GLSL 4.50 in `src/render/shaders.hpp` | The same shaders, rewritten to GLSL ES 3.00 when each pipeline is created (`src/rhi/glsl_es.cpp`) |
| Window and input | SDL3 (X11, Wayland, Win32) | SDL3's Emscripten driver: a canvas, DOM keyboard and mouse events |
| Headless | EGL surfaceless | a hidden SDL3 window on the canvas |
| Loader | glad | none (Emscripten's WebGL bindings) |
| Output | `libstrata.so` / `strata.dll` | static archives: `libstrata.a` |

The GLES 3 device is also built into the desktop library. Setting
`STRATA_GL_API=gles3` makes the desktop library use it on any OpenGL ES 3.0
context (Mesa's GLES through EGL in CI), which is how its pixels are tested
without a browser.

### Features and differences

Every render path works on WebGL 2: the legacy primitives, the sun with four
cascaded shadow maps, the moon, hemisphere ambient, fog and the analytic sky,
up to 32 point lights, up to 4 point-light cube shadow maps, the terrain tile,
static and textured meshes (with mip maps), and the overlays (lines, points,
text). There is no lower-quality mode.

What GLES 3.0 lacks is emulated inside the device, so the passes are the same
code on both:

| Desktop GL 4.5 feature | On WebGL 2 | Visible difference |
|---|---|---|
| Cube map arrays (`samplerCubeArrayShadow`, point-light shadows) | One cube map per shadowed light, on texture units 2 and 5–7, chosen in the shader by a branch | None: CI draws every desktop golden through the GLES device on llvmpipe at the default tolerance, and the 22 goldens measured when this was written had 0 pixels over ΔE 4 |
| `GL_DEPTH_CLAMP` (sun shadow casters, overlays past the far plane) | `EXT_depth_clamp` where the browser has it (Chromium does, SwiftShader included). Otherwise the vertex shader stops near/far clipping and the fragment shader writes the clamped depth plus the shadow pass's polygon offset to `gl_FragDepth` | None measured: both paths draw the same pixels in Chromium and on llvmpipe. Without the extension the shadow pass loses early depth testing (slower) |
| Base vertex and base instance in draws | Folded into the vertex attribute offsets at draw time | None |
| `layout(binding = N)` in GLSL | Set through the API after linking | None |
| Debug output and object labels | Not available | `STRATA_FLAG_DEBUG_CONTEXT` logs nothing extra |
| Depth readback (`strata_read_depth_f32`, ABI 1.9) | Not available: a browser's headless request is a hidden window, which has no offscreen depth target | Returns `STRATA_ERROR_UNSUPPORTED`. The `depth_pack` draw itself runs on the GLES device: natively under `STRATA_GL_API=gles3` it reads the same depths |

Browsers differ from the desktop only in rasterisation detail at polygon
edges: in headless Chromium (SwiftShader) the 22 golden scenes measured when
this was written differed from the desktop llvmpipe goldens by 0.004 % to
0.11 % of pixels, all inside the default tolerance (0.5 %). CI checks every
scene against its own browser golden (`tests/golden/*/web-swiftshader.png`)
and against the desktop golden, both at the default tolerance.

Limits that matter in a browser:

- Strata needs 12 fragment texture units (11 in ABI 1.20, 9 before): it
  binds units 1 to 10 (8 and 9 for a mesh's emissive texture and normal map,
  10 for the clustered light lists of ABI 1.21, bound even when culling is
  off) and uses the device's last unit as a scratch unit while creating
  textures. WebGL 2's minimum is 16, but some phone browsers report fewer (13
  has been seen), so the scratch unit is not fixed at 15.
- Clustered light culling (ABI 1.21) reads its lists from an RGBA32F texture
  with `texelFetch`, which WebGL 2 supports without extensions (no storage
  buffers, no float filtering, no float render targets needed). The lit
  shader's per-fragment loop has a dynamic bound, which WebGL 2 allows.
- Shadow maps are as on the desktop (cascades default to 2048², cube faces
  512²). On a weak GPU, lower `StrataLighting.shadow_map_size` and
  `cascade_count`. With fewer, smaller maps, keep `shadow_distance` close to
  the scene's size: a scene a few units across under the kit's default
  `shadowDistanceMin` of 40 (or the engine's 150) loses its small objects'
  shadows at tier 1 (one 1024² cascade). Lower `shadowDistanceMin` for such
  a scene; see ARCHITECTURE.md, "Cascaded shadow maps".
- Strata is single-threaded and needs no `SharedArrayBuffer`, so pages need no
  COOP/COEP headers on its account.

## Building

You need CMake 3.24 or newer and emsdk. CI uses **emsdk 6.0.11** (pinned in
`.github/workflows/ci.yml`).

```sh
git clone https://github.com/emscripten-core/emsdk.git && cd emsdk
./emsdk install 6.0.11 && ./emsdk activate 6.0.11 && source ./emsdk_env.sh
cd /path/to/strata
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web -j8
ctest --test-dir build-web --output-on-failure     # unit tests, under Node
```

The build produces, in `build-web/`:

- `libstrata.a`: the engine, its image code and SDL3 merged into one archive.
  It defines the whole C ABI. (`libstrata_static.a`, `libstrata_image.a` and
  SDL3's archive are also there for CMake consumers that link
  `strata::static`.)
- `strata-village-day.html` (+ `.js`, `.wasm`, `.data`): the demo below.
- `strata-golden.html`: the golden-image checker as a web page, for
  `tests/web/run_goldens.cjs`.

Options:

| CMake option | Default | Meaning |
|---|---|---|
| `STRATA_WASM_EXCEPTIONS` | `wasm` | How C++ exceptions are compiled: `wasm` (`-fwasm-exceptions`) or `js` (`-fexceptions`). Strata turns internal exceptions into status codes at the C ABI, so they must be catchable. **Everything linked into one `.wasm` must use the same mode.** |
| `STRATA_BUILD_EXAMPLES` | `ON` | the demo |
| `STRATA_WITH_SIM` | `ON` | `modules/sim` (`libstrata_sim.a`) |

## The demo

![The village-day demo page in headless Chromium at 05:25: the village before sunrise, lit by a campfire and two lamps under a dark red sky, with a clock in the corner.](media/browser-demo.png)

```sh
cd build-web && python3 -m http.server 8000
# open http://localhost:8000/strata-village-day.html
```

`examples/village-day/main.cpp` uses only the C ABI. The same file builds
natively (`./build/strata-village-day`, an SDL3 window) and for the browser.

## Linking Strata into your own page

Link `libstrata.a` and include `strata.h`. The link needs WebGL 2 and the same
exception mode:

```sh
emcc game.c build-web/libstrata.a -Iinclude \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 -fwasm-exceptions \
  -o game.html
```

From CMake, `target_link_libraries(game PRIVATE strata::static)` brings the
WebGL 2 link options with it.

### Surfaces in a browser

| Surface | In a browser |
|---|---|
| `STRATA_SURFACE_WINDOW` | SDL3 creates a WebGL 2 context on the canvas `#canvas` (change it with SDL's `SDL_HINT_EMSCRIPTEN_CANVAS_SELECTOR`) and sizes it to `width` x `height` CSS pixels times the device pixel ratio. Keyboard, mouse, wheel and text events arrive through `strata_poll_event` as on the desktop. `strata_set_relative_mouse_mode` (ABI 1.8) is the browser's pointer lock, which is granted only from a user gesture: SDL asks for it on the next click on the canvas, and Escape releases it. `strata_set_fullscreen` (ABI 1.17) is the browser's Fullscreen API, also granted only from a user gesture. |
| `STRATA_SURFACE_HEADLESS` | No EGL in a browser: a hidden SDL3 window, so it still needs a canvas. |
| `STRATA_SURFACE_HOST_CONTEXT` | Strata draws into the WebGL 2 context the host made current (`emscripten_webgl_make_context_current`). `get_proc_address` must still be non-NULL, as the ABI requires, but it is never called: Emscripten's bindings are used. `strata_create` fails with `STRATA_ERROR_PLATFORM` if no WebGL context is current. Strata saves and restores the GL state it touches, as on the desktop: some sixty `getParameter`/`isEnabled` queries a frame, each a synchronous round trip to the browser's GPU process that holds up the page's main thread. A host whose context is Strata's alone passes `STRATA_FLAG_NO_HOST_STATE` (ABI 1.18) and none are made; the web kit does. |

### The frame loop

A browser page must return to the browser between frames, so a host cannot
loop forever around `strata_begin_frame` ... `strata_present`. Run one frame
per callback instead: `emscripten_set_main_loop_arg` (as the demo does), or
`requestAnimationFrame` in JavaScript calling an exported function. Present is
a no-op in a browser: the canvas is shown when the callback returns.

Resizing a window surface (`strata_resize`) does not change the canvas at
once. Setting a canvas's size clears it, and pages resize from a
`ResizeObserver`, which runs after the frame's `requestAnimationFrame`
callbacks, so a canvas resized there is painted cleared (black) for a frame
until the next one draws. The engine therefore sets the canvas's size when its
next frame starts (the first `strata_poll_event` or `strata_begin_frame` of
it), in the callback that then draws it; meanwhile the browser shows the last
frame, scaled. `strata_get_drawable_size` reports the new size at once, and
the frame's `strata_poll_event` returns the `STRATA_EVENT_RESIZED`, as before.
If no frame comes (a paused main loop), the next animation frame sets the
size. A page needs no change: it calls `strata_resize` from wherever it did.

## The web kit

`web/kit/` is a shell for pages that embed one Strata scene in the page's own
WebGL 2 context (`STRATA_SURFACE_HOST_CONTEXT`): data views, dashboards and
viewers, where the page owns the data, the HTML around the canvas and the
input, and a small C++ file draws. It covers the shell around the scene and
leaves the scene alone: no scene graph, no data-to-3D mapping. Games that use
`STRATA_SURFACE_WINDOW` and SDL's input can still use its loading shell and
its browser tools.

Each release's `strata-<v>-wasm32-emscripten.tar.gz` carries it as `kit/`,
from `v0.7.0` on (older tarballs have no `kit/`):

| File | What it is |
|---|---|
| `strata_kit.h` | Header-only C++ host shell. Creates the WebGL 2 context (`preserveDrawingBuffer` on by default, so frames can be read back; `Options::preserveDrawingBuffer = false` for a scene nothing reads back, as the grid relay is) and the engine, with `STRATA_FLAG_NO_HOST_STATE` (Strata ABI 1.18) since nothing else draws in that context, so the engine does not query and restore its GL state around every frame; resizing; three quality tiers (sun cascades, shadow map size, point-light budget, point thinning); an orbit camera and its view-projection matrix; the sun from latitude, longitude and time; per-frame batches of primitives, points (alpha clamped), lines, prioritised point lights and, from kit 1.2, engine-drawn world labels (`Host::label`, Strata ABI 1.14) and, from kit 1.3, screen panels and screen text (`Host::rect`, `Host::text`) and the frame's clear (`Host::clearFlags`, `Host::clearColor`; the sky by default, as before); from kit 1.4, the camera's screen basis (`Host::camRight`, `camUp`, `camForward`) and camera-facing glyph planes (`Host::billboard`); frame stats (`sk_stats`: primitives, points, lines, lights, terrain samples and, from kit 1.1, the meshes the host counts in `Host::meshes`). Exports `sk_init`, `sk_restore`, `sk_resize`, `sk_set_quality`, `sk_set_camera`, `sk_set_sun`, `sk_view_proj`, `sk_stats`, `sk_frame` and `sk_kit_version`. Natively (no Emscripten) the same file opens a headless engine: `sk_init_headless`, `sk_save_png` and `sk_shutdown`, so a scene also renders stills |
| `strata-kit.js` | Dependency-free page shell (`window.StrataKit`): canvas sizing with a capped device pixel ratio; adaptive quality (pixel density first, then the tier, with settle windows, reset when the tab is hidden, and each step taken back after a sustained run of fast frames); orbit, pan, pinch, wheel and keyboard camera; `project()` and `pick()` in CSS pixels; from kit 1.4, the camera's screen basis (`kit.cameraBasis()`, `StrataKit.cameraBasis(cam)`); `webglcontextlost`/`webglcontextrestored`; `?quality=`, `?fps=1` and `?drive=1`; label placement with collision and hysteresis (`StrataKit.placeLabels`; from kit 1.4, kept clear of a top bar with `topInset` and of other page UI with `avoid`); `window.__strataKit` for tools |
| `strata-loader.js` | The loading shell (`window.StrataLoader`): the poster as a blurred backdrop, byte-accurate download progress with the size, the `.wasm` compiled while it arrives when it is served as `application/wasm` and fetched while the WebGL 2 probe runs (or, for a host that boots its own way, `StrataLoader.show()` and `StrataLoader.progress(fraction, label)`: see below), and a fallback to the trailer clip or the poster, with the reason in words, when WebGL 2 is missing, the engine fails, a lost context does not come back, or the device is too slow at the lowest tier |
| `strata-idbfs/` | The save flush for a game that keeps its saves in IndexedDB through Emscripten's IDBFS (`window.StrataIdbfs`, ES5 classic scripts, no dependencies). `StrataIdbfs.saveFlusher(FS, label, noteId)` returns `{flush}`: call `flush()` after each save. It runs one `FS.syncfs(false)` at a time; saves made while one runs cost exactly one more flush; the element `noteId` says "Saved in this browser" or "Could not store the save in this browser" only for a flush with no save queued behind it; every failed flush is logged as `<label>: could not store the save: <err>`. A pure core (`core.js`, `StrataIdbfs.SaveFlush(sync, note, log)`) behind three ports, one file each (`ports/save-sync.js`, `save-note.js`, `save-log.js`, JSDoc typedefs with their contracts), one production adapter per port (`adapters/emscripten-idbfs-sync.js`, `dom-save-note.js`, `console-save-log.js`) and the composition root (`service.js`, which has the layout and the load order). Load the five runtime files (core, the adapters, then the service) with `<script>` tags or into the glue with `--pre-js` (then make the flusher on the first save, after the glue has run). Kindling, Atman, Familiar and Sisyphus each carried a copy of this flush |
| `smoke/` | The boilerplate of a game's own browser smoke test (Node, Playwright passed in, no other dependencies), which each Strata game kept a copy of: `require('smoke/service.cjs').startSmoke({playwright: require('playwright'), game})` reads `<url> <out-dir> [--phone]`, starts headless Chromium (SwiftShader) as a 1280x800 desktop or an iPhone 13, its user agent tagged `<game>-smoke headless` so arcade does not count the run, collects page and console errors, and returns the page with `fail(why)` (prints `FAIL: why`, screenshots `failure.png`, exits 1), `open({reload})` (waits for commit, then for `window.<game>` and `<game>Status`, or the global `statusGlobal` names), `status()`, `until(pred, ms)` (polls the status), `colourCount(png)` (distinct colours at 4 bits a channel, to tell a drawn canvas from a flat one), `loaderChecks()` (the loading shell finished; without WebGL 2 it says why, fits the page, and no engine file downloads: a started `.wasm` request must be cancelled from Strata v0.10.0 on, `loaderCheck: 'legacy'` for older pins) and `finish()` (no page errors, then `OK (desktop)`). Its options are where the games' copies differed (failure screenshot timeout, reload behaviour, poll timing, the loader check, what `open()` waits for (`readyPredicate`), how `status()` is read (`statusParse`), the console error prefix (`consoleErrorPrefix`) and the user agent tag (`userAgentTag`, `null` for none)), each defaulting to what most copies did. A pure core (`core/args.cjs`, `core/png.cjs`, `core/poll.cjs`, `checks/loader.cjs`) behind three ports, one file each (`ports/browser.cjs`, `ports/artifacts.cjs`, `ports/loader-probe.cjs`, JSDoc typedefs with their contracts), one production adapter per port (`adapters/playwright-browser.cjs`, `fs-artifacts.cjs`, `playwright-loader-probe.cjs`) and the composition root (`service.cjs`, which has the layout and every option). A game vendors the files with `web/strata-kit/SOURCES` and keeps only its own checks |
| `build-kit.sh` | One parameterised build: emsdk version check, the Strata tarball's SHA-256 (or a source build's `libstrata.a`), fixed flags (`-O2 -fwasm-exceptions`, WebGL 2 only, `MODULARIZE`, the glue minified by the Closure Compiler unless `KIT_CLOSURE=0`, and `INCOMING_MODULE_JS_API` with `wasmBinary` and `instantiateWasm`, so the glue takes the module `strata-loader.js` already fetched and compiled instead of downloading the `.wasm` again) and the export list. Copies the page scripts beside the `.wasm`. A host that links its own glue with `strata-loader.js` needs `wasmBinary` in `-sINCOMING_MODULE_JS_API` too: emsdk 6.0.11's default list leaves it out |
| `ci-snippet.yml` | A GitHub Actions job for a host that commits its build: rebuild, `git diff --exit-code`, and the smoke test |
| `testing/smoke.cjs` | Playwright smoke test: at DPR 1, 2 and 3 (desktop mouse, tablet and phone touch) the frame is not one flat colour, the drawing buffer matches the capped DPR, and a real tap at each of the page's targets selects exactly what a direct pick there returns. `--context-loss` also loses and restores the context. Every `.wasm` the page loads must be requested once (cache hits count). First, on a blank page, the loading shell: `progress()` clamps, stays monotonic and shows its label, `slow()` twice shows one bar, and at 390 px the slow bar's text and buttons keep one line each |
| `testing/capture.cjs` | Steps scene time with `drive(t)` and saves frames (PNG, and GIF or MP4 through ffmpeg) |
| `example/` | The smallest host: six pickable pillars. CI builds it with `build-kit.sh` against its own `libstrata.a` and runs the smoke test on it |
| `grid-relay/` | A ready-made scene for games whose code cannot call Strata (Python under pygbag): the page hands it a grid scene (board, pieces per tick, HUD, view) as versioned binary messages, it draws what desktop Strata draws for the same scene and hands keys, mouse, touch and resizes back. Format, page API and input in its [WIRE.md](../web/kit/grid-relay/WIRE.md). CI builds it and checks it against desktop stills of the same scene |

Two more files in `web/kit/` are for the games' own repositories, not the
tarball: `update.sh` vendors a game's Strata web files at pinned versions
(`web/strata-kit/PIN`, `SOURCES`, `patches/`) and `check-strata-web.sh` is its
read-only CI step (`update.sh --check`). A game vendors both through its own
`SOURCES`, so `--check` fails when its copy is not the pinned one. Moving the
pin (`update.sh <tag or sha>`, which the scheduled Strata bump runs) also turns
a `Preponderous-Software/strata@<sha>:<path>` line into `strata:<path>` when
`<sha>` is in the new pin's history and the file is byte-identical there, and
lists every line it leaves on stdout as `KEPT-PIN <local path> <source>
changed|not-ancestor|gone` (a re-pinned one as `REPINNED ...`).
`tests/web/kit_update_sh.sh` tests it against a local fake Strata.

### A host in three parts

The C++ side includes the header once with `STRATA_KIT_MAIN` defined and
defines three hooks. Its own setters (the data it draws) are ordinary exports:

```cpp
#define STRATA_KIT_MAIN
#include "strata_kit.h"

void strata_kit_configure(strata_kit::Options& o) { o.name = "garden"; }
void strata_kit_engine_ready(strata_kit::Host& h) { /* terrain, meshes: again after a lost context */ }
void strata_kit_build(strata_kit::Host& h, double t) {
    h.add(STRATA_PRIMITIVE_CUBE, 0, 0.5f, 0, 1, 1, 1, {0.6f, 0.3f, 0.2f});
    h.light(0, 2, 0, 6.0f, {1, 0.8f, 0.5f}, 1.5f, /*priority*/ 1);
}
STRATA_KIT_EXPORT void my_set_rows(const float* rows, int n) { /* keep them */ }
```

Light levels (kit 1.2, ABI 1.16): `Host::ambientTint`, `ambientLift`,
`sunIntensity` and `sunTint` go to `strata_set_ambient` and
`strata_set_sun_intensity` every frame; the defaults change nothing. Tier 0
keeps only 4 point lights, so a fill light that stands in for ambient should
be added with `h.fill(light, lift, priority)`: when the tier drops it, its
`lift` (linear RGB) is added to the ambient instead, and the scene keeps its
level on the devices that run at the lowest tier.

Facing the camera (kit 1.4): `Host::camRight`, `camUp` and `camForward`
are this frame's camera basis in world space, set before
`strata_kit_build` (`strata_kit::cameraBasis(yaw, pitch, ...)` computes it
for any camera, and `kit.cameraBasis()` gives the same vectors to the page).
Right runs to the right of the screen and is always level. At the kit's
default yaw the eye stands on the +x, +z side, so +x runs right and +z left:
a glyph drawn in world space along +z, or along kit 1.3's pan vector
`(-sin yaw, cos yaw)`, which is screen-left, reads mirrored. A glyph made of
lines or primitives (an arrow, a letter, a badge) that must read the right
way round from every side goes on a billboard, a small camera-facing plane
whose u runs screen-right and v up, in units of its size:

```cpp
const strata_kit::Billboard b = h.billboard(x, y + 2.0f, z, 0.3f);  // upright: v stays on world +y
h.wideLine(b, -1, 1, 0, 0, {1, 1, 1}, 4.0f);   // a chevron pointing down at (x, y, z)
h.wideLine(b, 0, 0, 1, 1, {1, 1, 1}, 4.0f);
float p[3];
b.at(0.5f, 0.5f, p);                           // any other point on the plane, for h.add(...)
```

`h.billboard(x, y, z, size, false)` tilts the plane with the camera as well,
so it faces the eye squarely (a marker seen from above). The example scene
draws its selection chevron this way. A drag with the right button, Shift or
two fingers now moves the ground with the pointer both ways: kit 1.3 panned
along its screen-left vector, so a sideways drag moved the scene against the
pointer.

`build-kit.sh` builds it (settings from the environment or a sourced file;
see the script's header):

```sh
KIT_SOURCE=scene/main.cpp KIT_OUT=web KIT_NAME=scene KIT_EXPORT_NAME=createScene \
KIT_EXPORTS=_my_set_rows STRATA_VERSION=<v> STRATA_SHA256=<from SHA256SUMS> kit/build-kit.sh
```

The page loads the module through the loader and hands it to the kit:

```html
<style>
  /* The canvas needs a CSS size: the kit sizes the drawing buffer from it. */
  #view { display: block; width: 100%; height: 70vh; touch-action: none; }
</style>
<canvas id="view"></canvas>
<script src="strata-loader.js"></script>
<script src="strata-kit.js"></script>
<script>
(async () => {
  const module = await StrataLoader.load({script: "scene.js", factory: "createScene", wasm: "scene.wasm",
    title: "the scene", poster: "poster.jpg", trailer: {webm: "clip.webm", mp4: "clip.mp4"}});
  const kit = StrataKit.create({module, canvas: document.getElementById("view"),
    frame(t) { /* write this frame's rows: module._my_set_rows(...) */ },
    pick(x, y, radius) { /* nearest thing to (x, y) by kit.project(...) */ },
    onTap(hit) {}, onSlow: () => StrataLoader.slow(), onFatal: (c, m) => StrataLoader.fallback(c, m)});
  kit.start();
  StrataLoader.done();
})().catch(() => {});  // the loader already shows why
</script>
```

Labels and page UI (kit 1.4): a page with a bar or chips over the top of
the canvas passes its height as `topInset`, and other overlays (a side
panel, a bottom sheet) as `avoid` rectangles, in the canvas's CSS pixels
like the projected points. Both count as labels already placed, so a label
that would cover them steps up or hides under the usual rules, and a
never-hidden one (rank 0 or less) is moved down to just under the top band:

```js
const box = kit.canvas.getBoundingClientRect();
const rel = (el) => { const r = el.getBoundingClientRect();
  return {left: r.left - box.left, top: r.top - box.top, right: r.right - box.left, bottom: r.bottom - box.top}; };
StrataKit.placeLabels(items, {topInset: rel(bar).bottom, avoid: [rel(sheet)]});
```

A host whose own loader already knows how far it has got, such as a .NET
`browser-wasm` app (below) or a Unity-style boot that fetches its own files,
skips `load()` and drives the same overlay itself. `show()` takes `load()`'s
display options (`title`, `poster`, `trailer`, `fallback`, `mount`) and
returns false, with the fallback already showing, when WebGL 2 is missing.
`progress(fraction, label)` clamps the fraction to 0..1, never moves the bar
back (a later, lower value is ignored), and shows the label, or the
percentage, under the bar; it does nothing once `done()` or a fallback has
run. `slow()` shows its bar once: a second call while it is up does nothing.
On a narrow screen (a 390 px phone) the bar's buttons wrap under its text.

The overlay covers the viewport by default. For a scene in one section of a
longer page (a hero render, a card), pass the section as `mount` and set
`contain: true`: the overlay is then `position:absolute` inside the section
and scrolls with it, and so does the slow bar. A section whose position is
`static` is made `position:relative`. The example page shows this with
`?embed=1`, and CI runs the smoke test against it too: the smoke test
scrolls a canvas that is not wholly on screen into view before it captures
and taps.

```js
await StrataLoader.load({script: "scene.js", factory: "createScene", wasm: "scene.wasm",
  title: "the scene", mount: document.getElementById("hero"), contain: true});
```

```js
if (StrataLoader.show({title: "the game", poster: "poster.jpg", fallback: {href: "/", text: "Back"}})) {
  runtime.onProgress = (loaded, total) => StrataLoader.progress(loaded / total, `${loaded} of ${total} files`);
  await runtime.start();
  StrataLoader.done();
}
```

Rules the kit keeps, which a hand-written shell tends to lose:

- **Pointer maths stay in CSS pixels.** `project()` maps to the canvas's
  CSS size and `pick()` takes client coordinates minus the canvas's rectangle,
  so the drawing buffer's size, and so the device pixel ratio and its cap,
  never enter picking. The smoke test's tap == pick check at DPR 3 (above the
  default cap of 2) is what fails if that is broken.
- **The canvas has a CSS size.** The drawing buffer is the canvas's CSS
  size times the DPR, so a canvas sized only by its `width` and `height`
  attributes (no CSS width or height) would grow on every resize at a DPR
  over 1. `create` finds such a canvas, pins its CSS size at what it first
  showed and warns in the console (`kit.cssPinned`); give it a CSS size to
  keep it responsive. The smoke test checks that an unstyled canvas at DPR 2
  keeps its size over a run of frames.
- **The frame that draws sizes the buffer.** Setting a canvas's size clears
  it, and a `ResizeObserver` runs after the frame's `requestAnimationFrame`
  callbacks, so a buffer sized from one is painted cleared (black) for a
  frame whenever the canvas's size changes after the kit's frame has drawn
  (from a later `requestAnimationFrame` callback or the page's own
  `ResizeObserver`). While its loop runs, the kit sizes the buffer only at
  the start of each frame, before drawing; until then the browser shows the
  last frame, scaled. With no loop (before `start()`, under `?drive=1`, with
  the context lost) its `ResizeObserver` sizes it at once, as before.
  `tests/web/run_kit_resize_frame.cjs` checks it.
- **One gesture, at most one tap.** A gesture runs from the first pointer
  down to the last pointer up, and calls `onTap` once, on that last
  pointer-up, only if exactly one pointer was down in it and it moved under
  6 CSS pixels in all. A two-finger tap, a small pinch, a second finger
  during an orbit and a right or middle click never tap. The smoke test
  checks these with two synthetic touch pointers.
- **Pixel density is given up before shadows.** Frames over `slowMs`
  (default 28 ms) averaged over 1.5 s first lower the DPR cap by a quarter,
  down to 1, then the tier; each step waits 2.5 s to settle, as do the first
  frames after `kit.start()`. Only then does `onSlow` fire, once.
- **Quality comes back.** After `upMs` (default 8 s) of frames at or under
  `fastMs` (default 0.6 × `slowMs`), the last step down is taken back (the
  tier first, then the pixel density, each to exactly what it was), with
  the same settle window; frames between `fastMs` and `slowMs` change
  nothing, so one step's cost cannot flip it straight back. A step up that
  is lowered again within the settle window and two measurements doubles
  the wait before the next try, and after three (`maxUpFailures`) that step
  is left down for good while the ones under it may still come back. So a
  stall (a game booting in the same page, a busy moment, a tab coming back)
  no longer costs the view its quality for the rest of the visit. The
  measure is the frame interval, so a page held to 30 fps never looks
  fast; a page whose own start-up stalls the thread should still start the
  loop once that is done (the grid relay starts it with its first
  message). The smoke test checks both directions on a fake clock.
- **Keys are the page's when it says so.** On the focused canvas the arrow
  keys and +/- move the camera, and `onKey` returning true keeps a key from
  the page. A page with its own keyboard UI passes `keys: false`: the kit
  then adds no key handler, so no key moves the camera and none has its
  browser default (Tab's focus move, Space) prevented. The grid relay takes
  the same option (`{"keys": false}`; see its WIRE.md, "Input"). The smoke
  test checks both.
- **Animation comes from scene time.** Under `?drive=1` the frame loop does
  not run and `__strataKit.drive(t)` draws time `t` synchronously, so captures
  and tests repeat.
- **A lost context is rebuilt, not reloaded.** On `webglcontextrestored` the
  kit calls `sk_restore`, which destroys the old engine (its GL objects died
  with the context), makes a new context handle on the same canvas and a new
  engine, and runs `strata_kit_engine_ready` again. Losing it a third time in
  a minute, or no restore within 5 s (`restoreMs`), falls back. A phone
  takes a hidden page's context away (iOS Safari does on an app switch or
  a locked screen) and gives it back on return, so losses while the page is
  hidden are not counted, and the 5 s start when it is visible again.

The kit has its own version (`STRATA_KIT_VERSION_STRING`, `StrataKit.version`;
1.4 now), and `strata-kit.js` warns when the page's and the wasm's major
versions differ. A host that pins a release takes the kit from that release's tarball
(`kit/build-kit.sh`, with `STRATA_VERSION` and `STRATA_SHA256` set to the
same release) and needs no vendored copy. A host that needs a kit fix before
the next Strata release can vendor `web/kit/` at a pinned commit and link the
last release's `libstrata.a`: the kit uses only the C ABI, and its parts
that need a newer ABI than that release's `strata.h` compile out:
`Host::wideLine` (ABI 1.13), `Host::label` (ABI 1.14) and the light levels
`Host::ambientTint`, `ambientLift`, `sunIntensity` and `sunTint` (ABI 1.16;
without them a dropped `fill` light adds no ambient). A compile-only target in
`tests/unit` (`strata-kit-abi-floor`) builds the example scene as against the
0.7.0 `strata.h` (ABI 1.12), so an unguarded newer call fails the build.

## Beyond Nations (.NET `browser-wasm`)

Notes for linking Strata into a .NET WebAssembly app (`wasm-tools` workload,
`RuntimeIdentifier=browser-wasm`). These are what is known now. The .NET
side has not been built against Strata yet, so check each point on the first
attempt.

1. **Emscripten version.** The .NET wasm workload links with its own emsdk
   (the `Microsoft.NET.Runtime.Emscripten.*` packages; see the
   `EmscriptenVersion` it reports). Object files from a much newer Emscripten
   (Strata's CI uses 6.0.11) may not link with an older `wasm-ld`. Build
   Strata with the same emsdk version as the .NET workload:
   `emcmake cmake -S . -B build-web ...` with that emsdk activated. If SDL
   3.4.16 does not build with that older Emscripten, configure with
   `-DSTRATA_WITH_SDL=OFF` and use `STRATA_SURFACE_HOST_CONTEXT` (below).
2. **Exceptions.** .NET's native link uses one exception mode for the whole
   module (`WasmEnableExceptionHandling`, true by default in recent .NET:
   `-fwasm-exceptions`). Build Strata with the matching
   `-DSTRATA_WASM_EXCEPTIONS=wasm` (or `js` if exception handling is off).
3. **Native reference.** Add the archive and the WebGL link flags:

   ```xml
   <PropertyGroup>
     <WasmBuildNative>true</WasmBuildNative>
     <EmccExtraLDFlags>$(EmccExtraLDFlags) -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2</EmccExtraLDFlags>
   </PropertyGroup>
   <ItemGroup>
     <NativeFileReference Include="path/to/libstrata.a" />
   </ItemGroup>
   ```

   The .NET build generates its P/Invoke table from the `DllImport` library
   names and the native files. If Strata's `[DllImport("strata")]` does not
   resolve against `libstrata.a`, rename the archive to `strata.a` (the
   module name and file name then match) before referencing it.
4. **Surface.** .NET's browser runtime does not create a GL context. Either
   let Strata create one with `STRATA_SURFACE_WINDOW` (SDL3 then needs a
   `<canvas id="canvas">` on the page, or the hint above), or create a WebGL 2
   context on the page yourself, make it current, and use
   `STRATA_SURFACE_HOST_CONTEXT` with any non-NULL `get_proc_address`.
5. **Frame loop.** Drive frames from the browser (`requestAnimationFrame`
   through JS interop, or a `setInterval`-style timer), one
   `begin_frame`/`end_frame` per callback; a blocking `while` loop on the main
   thread freezes the page.
6. **Threads.** Strata is single-threaded and does not need .NET's threaded
   wasm build.

## Testing

| What | How | Golden set |
|---|---|---|
| The GLES 3 device, natively | `STRATA_GL_API=gles3 strata-golden check tests/scenes tests/golden out` (EGL, Mesa llvmpipe) | the desktop goldens, `linux-llvmpipe.png` |
| The same without `EXT_depth_clamp` | add `STRATA_GLES_NO_DEPTH_CLAMP=1` | the desktop goldens |
| The browser | `node tests/web/run_goldens.cjs build-web out --platform web-swiftshader` (headless Chromium, SwiftShader) | `web-swiftshader.png` |
| The browser without `EXT_depth_clamp` | `STRATA_WEB_ENV=STRATA_GLES_NO_DEPTH_CLAMP=1 node tests/web/run_goldens.cjs ...` | `web-swiftshader.png` |
| The browser against the desktop | `node tests/web/run_goldens.cjs build-web out --platform linux-llvmpipe` | the desktop goldens, default tolerance |
| The web kit | `web/kit/build-kit.sh web/kit/example/kit.conf` (with `KIT_OUT`, `STRATA_LIB`, `STRATA_INCLUDE`), then `node web/kit/testing/smoke.cjs <url> out --context-loss` | none: the checks are behavioural |
| The grid relay | `web/kit/build-kit.sh web/kit/grid-relay/kit.conf` (as above), then `node tests/web/run_grid_relay.cjs <kit-out> tests/web/grid-relay out` | `tests/web/grid-relay/*.desktop.png`: desktop stills of the recorded scenes |
| The save flush | `node tests/web/strata_idbfs_js.cjs` (Node: the core against fakes of its ports (one more flush for saves during a flush, the note only after the last one, errors, no overlap), each adapter against its port's contract, and the layering: the core touches no FS, DOM or console and uses no adapter, one thing per file, shown to fail on planted violations) | none |
| Resizing from a `ResizeObserver` | `node tests/web/run_resize_frame.cjs build-web` (headless Chromium, at a device pixel ratio of 1 and 2: `strata-resize-frame`, a window surface whose page resizes it from a `ResizeObserver` as the games do; the canvas is never cleared when the browser paints, the drawable size is new at once, the canvas and the `STRATA_EVENT_RESIZED` follow on the next frame, and a paused main loop still resizes) | none: the checks are behavioural |
| Resizing a kit page | `node tests/web/run_kit_resize_frame.cjs build-web/kit-example` (headless Chromium, at a device pixel ratio of 1 and 2: the kit example's scene through this tree's `strata-kit.js`, in a stage resized from a later `requestAnimationFrame` callback, from the page's own `ResizeObserver` and from a task; the canvas is never cleared when the browser paints, the buffer and the engine follow on the next frames, and under `?drive=1` the kit's `ResizeObserver` still sizes the buffer) | none: the checks are behavioural |
| The smoke harness | `node tests/web/strata_smoke_kit_js.cjs [--url <page> --engine <name>]` (Node: the PNG decoder on fixtures in `tests/web/smoke-kit/` (every row filter, RGB, RGBA, greyscale, a real Chromium screenshot), the core with a fake clock, the loader verdicts word for word, the composition root against fakes of its ports, each adapter against its port's contract, and the layering, which is also run on planted violations; with `--url`, the real adapters in Chromium against a page behind the loading shell, the kit example in CI) | none: the checks are behavioural |

`run_goldens.cjs` needs Playwright (`npm install --prefix tests/web
playwright@1.61.1 && npx --prefix tests/web playwright install chromium`); the
Playwright version pins Chromium and therefore SwiftShader. To bless new web
goldens, add `--bless`: they are written to `<out>/golden/`. Bless from CI's
pinned Chromium, as for the desktop goldens (see
[GOLDEN_IMAGES.md](GOLDEN_IMAGES.md)).

The README's browser images come from `tools/make_web_media.py build-web`.
