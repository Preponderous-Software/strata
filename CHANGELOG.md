# Changelog

## 0.15.0
A renderer that needs no graphics card (ABI 1.28 to 1.31), screen-space bloom,
ambient occlusion and vignette (ABI 1.27), drawing inside another engine's
frame (ABI 1.26) and frustum culling (no ABI change). The ABI additions are
compatible: `STRATA_ABI_VERSION` stays 1.

Placing and lighting on the host's chip, and a second core (ABI 1.31, compatible).

- `strata_set_scene_placement`, off by default: for a chip that also places
  objects and lights their faces. Primitives that move and mesh parts then lie
  once in the scene memory in their own space, and a frame writes only where
  each is, its tint and the lamps (the layout is in `strata.h`). Night discs
  are then made anew half as often, all but the strongest lamp's pool.
- `strata_set_parallel`, unset by default: the simple renderer's host scene
  shares work with a second thread the host provides. The results are the same.

Meshes, terrain, points and lines in the simple renderer (ABI 1.30, compatible).

- `strata_add_mesh`, `strata_add_textured_mesh` (no texture), the mesh
  transform, visibility and removal calls and `strata_set_terrain` work: flat
  faces of one colour, large meshes cut by place and terrain drawn coarser;
  unlit meshes unlit, translucent ones solid and paler. No mesh casts a shadow.
- `strata_submit_points` and `strata_submit_lines` work: small faces over
  everything, soft points as rings of dots, faint ones left out.
- `STRATA_FLAG_SIMPLE_NIGHT`: a palette with far more dark shades, and lamps as
  round patches of light on the terrain. Off unless asked for.
- `strata_solar_position` works in a `STRATA_SIMPLE_ONLY` build.
- A `STRATA_SIMPLE_ONLY` build has the `strata::Engine` of `strata.hpp` too,
  without exceptions.
- Items and lamps that change frame after frame no longer cost a whole scene:
  the painter's order catches up over a few frames, and moving lamps light
  meshes and terrain a few parts a frame.

A scene kept by the host's chip (ABI 1.29, compatible).

- `strata_set_point_lights` works in the simple renderer: faces near a light are
  lit by it, what it is inside of glows, and the ground gets a pool of light.
  Shadow flags are taken and draw no shadows.
- `strata_set_scene_output`: the simple renderer writes the items into the
  host's memory once, as world-space points and faces in the layout of the P32
  graphics chip's scene command, and each frame only the eye, the lights, the
  sky, the painter's order and a few shadows. The order is worked out again,
  a piece a frame, when the eye has moved; shadows follow the sun a few objects
  a frame; the sky and the light are redone when the day has moved on by a few
  minutes. A picture may differ a little from the immediate one while they
  move.
- The simple renderer keeps the items from frame to frame and takes again only
  those that differ.
- `examples/village-day-simple` on the P32 uses the output where the machine
  can, and brings its own single-precision `sinf`, `cosf` and `tanf`.

A shader-free renderer (ABI 1.28, compatible; `STRATA_ABI_VERSION` stays 1).

- `STRATA_FLAG_SIMPLE_RENDERER` draws the primitives, camera, sun, sky, fog
  and ground shadows on the processor into a one-byte-a-dot picture, with no
  GL context. `strata_supports`, `strata_set_indexed_target`,
  `strata_get_indexed_picture`, `strata_get_indexed_palette` and
  `strata_get_raster_counts` (C#, Python).
- `-DSTRATA_SIMPLE_ONLY=ON` builds only that renderer: no OpenGL, glad, SDL,
  EGL or stb, no exceptions, RTTI or threads.
- `examples/village-day-simple`: the village through a day, drawn with it.
- OpenGL behaviour is unchanged: the engine now reaches its renderer through
  `render::IRenderer`.

Frustum culling (no ABI change).

- The opaque pass skips terrain and static meshes (instanced meshes by their
  overall instance bounds) wholly outside the camera's four side planes, and
  each shadow cascade skips those wholly outside its light volume (plus four
  texels of margin). Near and far planes are not used, so every depth
  convention and every shadow caster between the light and a cascade is kept;
  images of scenes in view are unchanged. `STRATA_FRUSTUM_CULL=0` turns it
  off. Primitives, point shadows and translucent meshes are not culled yet,
  and there is no per-instance culling inside one instanced mesh.
- Test: `test_frustum` (plane extraction, side tests, margin, orthographic
  and reversed-Z, degenerate matrix).

Hosting Strata inside another renderer (ABI 1.26, compatible;
`STRATA_ABI_VERSION` stays 1).

- `strata_set_host_target(engine, framebuffer, width, height, depth_convention)`
  (C#, Python) points a `STRATA_SURFACE_HOST_CONTEXT` engine at the host's own
  framebuffer object and size, and names the host's depth convention
  (`STRATA_DEPTH_GL`, `STRATA_DEPTH_ZERO_ONE`, `STRATA_DEPTH_REVERSED_Z`).
  Framebuffer 0 with a size of 0 keeps the old behaviour. With
  `clear_flags` 0 a frame draws over the host's colour and depth, so terrain
  appears only where the host's depth is still the far value. Reversed-Z
  does not support `STRATA_CLEAR_SKY`. Other surfaces return
  `STRATA_ERROR_UNSUPPORTED`.
- `strata_set_near_clip_ring(engine, radius)` (C#, Python) stops terrain being
  drawn within `radius` world units of the eye on the ground plane (0 turns
  it off), so a host can keep its own near terrain. Shadow passes keep it.
- Docs: a host-context surface drew into framebuffer 0, never "the bound
  framebuffer" as ARCHITECTURE.md and the header claimed. Fixed.
- An externally supplied camera needed no new API: `strata_set_camera`
  already takes any view and projection.
- Not done: reading depth back on host surfaces (`strata_read_depth` samples
  an engine-owned depth texture).
- Test: `test_host_target` composites over a host FBO in all three depth
  conventions and checks the ring, headless through EGL.

Screen-space post effects (ABI 1.27, compatible; `STRATA_ABI_VERSION` stays 1).

- `strata_set_post_fx` / `StrataPostFx` (ABI 1.27; C#, Python; compatible):
  bloom (threshold, intensity, radius; a soft-threshold prefilter, a
  downsample chain of up to 5 levels and an additive upsample chain), SSAO
  (radius, strength; view position rebuilt from the depth buffer, 12
  hemisphere samples, a depth-aware 5x5 blur) and a vignette, each with its
  own `STRATA_POSTFX_*` flag. Off by default and a zero-cost no-op while no
  flag is set: no offscreen colour target, no pass, no pipeline is created,
  so every existing golden is unchanged. Runs on the GL 4.5 and GLES 3 (web)
  devices. The effects work on the finished 8-bit frame, after the overlays
  and text, so lines and text are blurred or darkened too; SSAO skips sky
  pixels. New goldens `postfx_{bloom,ssao,vignette}_{on,off}`, the
  `postfx` scene line, unit tests.

- Tests: scene-file unit tests for `label ... depth_test` (alone, with
  `shadow`, in either order), `output reinhard`, `output srgb`, the option
  order and exposure on its own, and the errors for a missing or
  non-numeric exposure and for `depth_test` on screen text. No behaviour
  change.

## 0.14.0
Instanced meshes (ABI 1.22), a shadow distance that fits the view (ABI 1.23),
an overlay draw order (ABI 1.24), world text hidden behind terrain and meshes
(ABI 1.25) and headless animation output from the Python binding (no ABI
change). The ABI additions are compatible: `STRATA_ABI_VERSION` stays 1.

- `StrataLighting.shadow_distance` 0 (`STRATA_SHADOW_DISTANCE_FIT`; ABI 1.23;
  C#, Python; compatible) fits the sun shadows to the view each frame. The
  engine takes the deepest view-space corner of the bounding boxes of the
  terrain tile, the visible lit meshes (instanced ones through every
  instance) and the frame's primitives, rounds it up to a 2^(1/4) step (so
  the cascades change size in jumps, not continuously, which would shimmer)
  and keeps it within twice the near plane and the far plane. A map seen
  whole from 470 units up keeps the shadows of its far mountains with no
  per-shot retuning. A library older than 1.23 rejects 0, so hosts check
  `strata_abi_minor() >= 23` first. The new golden `shadow_fit_map` is a
  384-unit map with five mountains seen from 470 units; at the default 150
  the far mountains' shadows are missing. docs/LARGE_SCENES.md describes the
  limits (Closes #100).

- Python: `strata.write_gif(frames, path, fps, width=None, colors=128)` writes
  the `(rgba, width, height)` frames `Engine.read_pixels()` returns as an
  animated GIF with the standard library alone: one median-cut palette taken
  from frames spread over the whole animation, applied to every frame without
  dithering (so colours do not flicker), and each later frame stored as the
  rectangle that changed. `strata.FramePipe(path, fps)` feeds raw frames to
  an ffmpeg process for `.mp4`, `.webm` and the like, and raises
  `FileNotFoundError` when ffmpeg is missing. `examples/python/orbit_gif.py`
  renders an orbit and writes it; `tests/python/test_animation.py` decodes
  the GIF with an independent decoder and checks it (Closes #101).
- `strata-golden check` with a missing or unreadable scenes directory now
  reports `no scenes found in <dir>` and exits 1; it used to abort with an
  uncaught `std::filesystem_error`. No ABI change.
- Tests: unit tests for `lightRotation`, `clusterSliceScale` and
  `computeBounds`, which had none of their own, and for the engine's two
  start-up environment switches (`STRATA_GL_API`, `STRATA_DRIVE_SURFACE`),
  now pure functions in `src/platform/surface.cpp` (`parseGlApi`,
  `chooseDriveSurface`) that `Engine::create` calls. No behaviour change.

- Instanced meshes (ABI 1.22; C#, Python; compatible, `STRATA_ABI_VERSION`
  stays 1):
  - `strata_add_instanced_mesh(engine, mesh, max_instances, &id)` uploads one
    mesh (a `StrataTexturedMesh`: textures, `STRATA_MESH_UNLIT`,
    `STRATA_MESH_COLORS_RGBA` and `STRATA_MESH_FLAT_NORMALS` work;
    `STRATA_MESH_TRANSLUCENT` is refused) with room for up to
    `STRATA_MAX_MESH_INSTANCES` (1,048,576) copies, and
    `strata_set_mesh_instances(engine, id, instances, count)` replaces them.
    A `StrataMeshInstance` is a column-major 4 x 4 (applied before the mesh's
    own `strata_set_mesh_transform` matrix) and a tint multiplying the vertex
    colours, 80 bytes, uploaded as is. Each pass draws all of a mesh's copies
    in one instanced draw call: the opaque pass, every shadow cascade and
    every point-light cube face. A forest of 91,340 trees of 83 vertices
    needs about 7 MB of instances and one small mesh instead of about 300 MB
    of baked vertices;
  - an instanced mesh takes `strata_set_mesh_material` like any other (alpha
    cutout in the opaque and shadow passes, emission, normal maps,
    two-sided faces);
  - `strata_set_mesh_visible`, `strata_set_mesh_transform` and
    `strata_remove_mesh` act on an instanced mesh as a whole, and it counts
    as one of the `STRATA_MAX_MESHES`; `strata_raycast_meshes` skips
    instanced meshes (it reports no instance);
  - scene files gain `mesh_instances <max>` and `instance <transform> <tint>`,
    and the new golden `mesh_instanced` draws twenty tinted trees from one
    mesh, casting shadows. Closes #120.
- Overlays: `strata_set_overlay_order` (ABI 1.24) with
  `STRATA_OVERLAY_ORDER_SUBMISSION` draws a frame's screen rectangles and
  screen text in the order they were submitted, so a swatch, highlight bar or
  progress fill can sit on top of text. The default,
  `STRATA_OVERLAY_ORDER_RECTS_FIRST`, is the old behaviour, so no existing
  golden changes. New golden `overlay_order_submission`; C# and Python
  bindings. (#97)

- World text: `STRATA_TEXT_DEPTH_TEST` (ABI 1.25, a flag for
  `strata_submit_world_text`) skips a label whose anchor is hidden behind the
  terrain tile or an opaque static mesh, so the names of places behind a
  mountain range no longer show through it. One CPU ray per flagged label per
  frame from the eye to the anchor (the maths of `strata_raycast_meshes`, plus
  a heightfield march for the terrain tile), the same on every surface; the
  anchor is tested, not each glyph. Off by default, so no existing golden
  changes. New golden `world_labels_depth_test`; C# and Python bindings. (#96)

## 0.13.3

A browser canvas is no longer painted black for a frame when it is resized:
the engine's window surface (`strata_resize`) and the web kit's `strata-kit.js`
both size it in the frame that draws it. The web kit also takes over the
vendoring script (`update.sh`) and its check that each game copied, and its
smoke harness gains options for pages that differ from the first games.
`tools/release.sh` runs the release steps. No ABI change (the C ABI stays 1.21).

- Web kit: `strata-kit.js` no longer shows a cleared (black) canvas for a
  frame when the canvas's size changes after the kit's frame has drawn
  (from a page's later `requestAnimationFrame` callback or its own
  `ResizeObserver`). Its `ResizeObserver` set the drawing buffer's size,
  which clears it, after the frame had drawn; while the loop runs, the
  buffer is now sized only at the start of the frame that draws it, and
  with no loop (before `start()`, `?drive=1`, a lost context) the observer
  still sizes it at once. A game takes it by re-pinning `web/strata-kit/`
  (`update.sh`); no page change. `tests/web/run_kit_resize_frame.cjs`
  checks it in headless Chromium at a device pixel ratio of 1 and 2.
- Browser: a window surface resized from a `ResizeObserver` is no longer
  painted black for a frame. Setting a canvas's size clears it, and a
  `ResizeObserver` runs after the frame's `requestAnimationFrame` callbacks,
  so the games that pass their stage's size to `strata_resize` from one
  (kindling, atman, orrery) showed a cleared canvas for a frame on every
  resize, a phone turned included (asn1-viz#20 found it). `strata_resize`
  now sets the canvas's size when the engine's next frame starts, in the
  callback that draws it; `strata_get_drawable_size` still reports the new
  size at once and `STRATA_EVENT_RESIZED` arrives on the same frame as
  before. A paused main loop still resizes on the next animation frame. No
  game change is needed beyond the Strata pin; no ABI change.
  `tests/web/run_resize_frame.cjs` checks it in headless Chromium.
- `web/kit/smoke/`: three options and one value for a page that differs
  from the games the harness was cut from (orrery): `readyPredicate`
  replaces what `open()` waits for (a function run in the page with
  `[game, statusGlobal]`), `statusParse` replaces `JSON.parse` for a
  `status()` that returns an object, `consoleErrorPrefix` replaces the
  `console: ` before each kept console error, and `userAgentTag: null`
  leaves the device's user agent untouched. Every default is unchanged.
  Web kit only; no library change.
- `web/kit/smoke/`: a `statusGlobal` option names the second global `open()`
  waits for, for a page whose status global is not `<game>Status`
  (ghost-lights: `ghostStatus`). The default is unchanged. Web kit only; no
  library change.
- `tools/release.sh prep|pin|tag`, the CONTRIBUTING release steps as
  commands: `prep` moves the version, `pin` pins a green CI run's libraries in
  `KNOWN_RELEASES`, and `tag` checks `main` and prints the tag commands (the
  owner tags). Tooling only; no library change.
- Web kit: `web/kit/update.sh` and `web/kit/check-strata-web.sh`, the
  vendoring script and its CI check that each game kept an identical copy
  of, now live here; a game vendors them through its `SOURCES` like any
  other kit file. Moving the pin also re-pins a
  `Preponderous-Software/strata@<sha>:<path>` line to `strata:<path>` when
  the file is unchanged at the new pin (in its history, same bytes), and
  lists the lines it leaves (`KEPT-PIN ... changed|not-ancestor|gone`) for
  the bump's pull request. A changed vendored file is now replaced by a
  rename, so the script can replace its own vendored copy while running.
  `tests/web/kit_update_sh.sh` covers both. No engine or ABI change.

## 0.13.2

Lit shaders compile again on Windows browsers (ANGLE's Direct3D 11 backend),
and the web kit gains `web/kit/smoke/`, the browser smoke harness each game
copied. No ABI change (the C ABI stays 1.21).

- Lit shaders compile on Windows browsers again. ANGLE's Direct3D 11 backend
  (what Chromium and Firefox use there) writes a helper for each run-time
  index into a vector, and with two in one shader (`uCascadeSplits[cascade]`
  in the sun shadows, `four[c]` in the clustered lights, both since 0.12.0)
  it wrote the helper twice: `error X3003: redefinition of
  'dyn_index_vec4_float4_int'`. Chromium lost the WebGL context on the first
  lit draw and Firefox drew lit meshes black. The clustered-light list now
  picks its component explicitly. No ABI change.
- Web kit: `web/kit/smoke/`, the boilerplate of a game's browser smoke test
  that each Strata game kept a copy of (Playwright passed in): the command
  line, Chromium with SwiftShader and a `<game>-smoke headless` user agent,
  page-error capture, `fail()` with a failure screenshot, `open()`,
  `status()`, `until()`, `colourCount()`, the loading shell's checks
  (`loaderChecks()`: without WebGL 2 the shell says why and a started
  `.wasm` request is cancelled; `legacy` for pins before v0.10.0) and
  `finish()`. Where the copies differed is an option, defaulting to what
  most did. A pure core behind three ports (browser, artifacts, loader
  probe), one adapter per port, `startSmoke()` to wire them.
  `tests/web/strata_smoke_kit_js.cjs` checks it in Node (PNG fixtures,
  fakes, the layering) and runs the real adapters against the kit example
  in Chromium; the wasm tarball carries it as `kit/smoke/`.
  `web/kit/testing/lib.cjs` takes its PNG decoder from `smoke/core/png.cjs`
  (the same code, moved).

## 0.13.1

The web kit gains `web/kit/strata-idbfs/`, the IndexedDB save flush that
Kindling, Atman, Familiar and Sisyphus each kept a copy of in their page. No
engine or ABI change (the C ABI stays 1.21).

- Web kit: `web/kit/strata-idbfs/` (`window.StrataIdbfs`), the IndexedDB
  save flush Kindling, Atman, Familiar and Sisyphus each kept a copy of in
  their page: one `FS.syncfs(false)` at a time, saves during a flush cost
  exactly one more, and the page's note ("Saved in this browser" / "Could
  not store the save in this browser") speaks only for a flush with no save
  queued behind it. A pure core behind three ports (sync, note, log), one
  adapter per port and `StrataIdbfs.saveFlusher(FS, label, noteId)` to wire
  them. `tests/web/strata_idbfs_js.cjs` checks the core with fakes, the
  adapters against their contracts and the layering, in Node; the wasm
  tarball carries it as `kit/strata-idbfs/`.
## 0.13.0

A new module, `modules/blobsave`, carries the binary save container that
Kindling, Atman, Familiar and Sisyphus each kept a copy of, builds alone
without the renderer, and flushes a save to the disk before it replaces the
previous one. The web kit moves to 1.4: the orbit camera's screen
basis and camera-facing glyph planes, a pan that follows the pointer sideways,
and label placement that keeps clear of page UI. No ABI change (the C ABI
stays 1.21).

- `modules/blobsave` (`strata::blobsave`, C++ only, no dependencies, built by
  default): the binary save container Kindling, Atman, Familiar and Sisyphus
  each carried a copy of (8-byte magic, u32 version, u64 length, payload,
  SHA-256 over the payload or over header and payload), bounds-checked
  little-endian field readers and writers, and the save slot (temporary file
  and rename, the replaced save kept as `.prev` and loaded when the current
  one is refused). A game can build it alone, without the renderer, by
  fetching Strata with `SOURCE_SUBDIR modules/blobsave`. Tests re-seal real
  saves from the four games byte for byte, and refuse every truncation and
  bit flip. `modules/save` now uses its SHA-256 instead of a copy.

- `modules/blobsave`: a save slot write now reaches the disk before it
  replaces anything (`WritePolicy::syncToDisk`, on by default). The
  temporary file is flushed (`fsync` on POSIX, `FlushFileBuffers` on
  Windows) before it is renamed into place, and the renames are made durable
  after (`fsync` of the directory on POSIX; `MoveFileEx` with
  `MOVEFILE_WRITE_THROUGH` on Windows). Under Emscripten both are no-ops: the
  browser builds persist through the page's `FS.syncfs`. A temporary file
  that cannot be flushed fails the write and leaves the slot as it was. The
  bytes written and the file names are unchanged. `syncFile()` and
  `syncDirectory()` are public.

- The web kit moves to 1.4: the orbit camera's screen basis and
  camera-facing glyph planes (docs/WEB.md, "Facing the camera"), and label
  placement that keeps clear of page UI:
  - `strata_kit::cameraBasis(yaw, pitch, right, up, forward)` and
    `strata_kit::orbitEye(...)`, and `Host::camRight`, `camUp` and
    `camForward`, set each frame before `strata_kit_build`. Right runs to the
    right of the screen. At the default yaw that is towards +x, and +z runs
    left, so a glyph laid out along +z, or along the vector kit 1.3's pan
    called screen-right (`(-sin yaw, cos yaw)`, which is screen-left), read
    mirrored; a family of kit consumers each wrote its own fix for this;
  - `Host::billboard(x, y, z, size, upright)` returns a `Billboard`, a small
    camera-facing plane whose u runs screen-right and v up, with
    `Billboard::at(u, v, out)` and `Host::line` and `Host::wideLine`
    overloads that draw on it. The example scene marks its selected pillar
    with a chevron drawn this way;
  - `kit.cameraBasis()` and `StrataKit.cameraBasis(cam)` give the page the
    same vectors;
  - a pan (right button, Shift or two fingers) now moves the ground with the
    pointer sideways as it already did up and down: kit 1.3 panned along its
    screen-left vector, so a sideways drag moved the scene against the
    pointer;
  - unit tests check the basis against the matrices `strata_camera_look_at`
    makes, and the smoke test checks `cameraBasis()` and the pan direction
    against the frame the engine drew;
  - `StrataKit.placeLabels` takes `topInset`, a band along the canvas's top
    that labels keep out of (a page's top bar or chips), and `avoid`, more
    rectangles to keep clear (a side panel, a bottom sheet), both in canvas
    CSS pixels. They count as labels already placed, so a label that would
    cover them steps up or hides as on any collision, and a never-hidden label
    (rank 0 or less) is moved down to just under the band. Without them
    placement is unchanged. A family of kit consumers had each wrapped
    `placeLabels` to stop labels sliding under their top bars on phones. The
    smoke test checks both options on plain divs.

## 0.12.1

A headless engine now behaves the same where the build has no EGL (Windows,
macOS) as where it has: it draws offscreen at exactly the requested size,
reads back pixels and depth after any resize, and reports only injected
events. A new example, `examples/embed-offscreen`, shows a host drawing
Strata into its own buffer. No ABI change (the C ABI stays 1.21).

- A headless engine where the build has no EGL (Windows, macOS) now behaves
  as the EGL one does (no ABI change): the hidden SDL3 window standing in for
  it only holds the GL context, and the engine draws into its offscreen
  target at exactly the requested size. Before, it drew into the hidden
  window's own framebuffer, whose pixels a platform need not keep, whose size
  followed display scaling and changed asynchronously after `strata_resize`
  (so a readback after a resize could come back black), and whose window
  events (`STRATA_EVENT_RESIZED`) leaked out of a surface documented to have
  none. Now `strata_read_pixels_rgba8` is defined there after any resize,
  `strata_read_depth_f32` works there too, `strata_poll_event` returns only
  injected events, and `strata_present` does nothing. Browsers are unchanged.
- `examples/embed-offscreen`: a plain-C host that draws Strata into its own
  buffer with injected input (headless create, `strata_push_event`, frame,
  `strata_read_pixels_rgba8` / `strata_read_depth_f32`, `strata_resize`).
  It runs as the `strata-embed-offscreen` test (`--check`), which passes on
  EGL and on the hidden-window stand-in (checked with SDL's offscreen video
  driver).

## 0.12.0

Meshes get materials (alpha cutout that shadows honour, emission, normal maps
without mesh tangents, two-sided faces), lights get cones, the camera gets an
orthographic projection with fitted cascades, and the lit scene can be
tonemapped and sRGB-encoded (ABI 1.20). Clustered light culling lets a scene
hold thousands of point and spot lights, each fragment evaluating only the
lights that reach it, on the desktop and in WebGL 2 alike (ABI 1.21). A new
optional module loads glTF 2.0 scenes through the C ABI, with
`strata-gltf-view` and `libstrata_gltf` for bindings. Every addition is
compatible (`STRATA_ABI_VERSION` stays 1), and with the defaults every
earlier golden is drawn bit for bit.

- Mesh materials, spot lights, an orthographic camera and an optional
  tonemapped sRGB output (ABI 1.20; C#, Python; compatible,
  `STRATA_ABI_VERSION` stays 1; the defaults draw the same pixels as 1.19):
  - `StrataMaterial` and `strata_set_mesh_material(engine, id, material)`
    give any static mesh an alpha cutout (`alpha_cutoff`: texels below it are
    discarded in the opaque, translucent and every shadow pass, so foliage,
    fences and signs let light and shadow through their holes), an emission
    (`emissive` × `emissive_strength`, optionally × an emissive texture,
    added before fog: lit windows and signs at night, unlit meshes too), a
    tangent-space normal map (`normal_texture`, `normal_scale`; the tangent
    frame comes from screen-space derivatives, so meshes need no tangents and
    mirrored uvs work) and two-sided faces (`STRATA_MATERIAL_DOUBLE_SIDED`:
    no back-face culling, back faces lit with their normal turned to the
    viewer). NULL restores the default;
  - `STRATA_TEXTURE_SRGB` uploads a texture as sRGB, decoded to linear on
    sampling;
  - `StrataSpotLight` and `strata_set_spot_lights`: up to
    `STRATA_MAX_SPOT_LIGHTS` (32) cone lights beside the 32 point lights,
    with the point lights' falloff, a smooth inner-to-outer cone edge and,
    with `STRATA_SPOT_LIGHT_CAST_SHADOWS`, cube shadow maps from the same pool
    of four shadowed lights;
  - `strata_camera_ortho` builds an orthographic camera, and
    `strata_set_camera` now fits the shadow cascades of any orthographic
    projection to the box it sees (before, cascades assumed a perspective
    frustum and missed most of an orthographic view);
  - `strata_set_color_output(engine, flags, exposure)`: exposure, a Reinhard
    or ACES filmic tonemap and an sRGB encode for the lit scene and the sky
    (sky and fog colours decoded first so the sky keeps its look); overlays
    are never changed;
  - mesh pipelines are now made per variant (pass, shading, two-sided,
    cutout) on first use; texture units 8 and 9 hold a mesh's emissive and
    normal textures, so the GLES device saves and restores two more units for
    a host context and needs 11 fragment texture units instead of 9;
  - scene files gain `camera_ortho`, `light spot`, `output`, `mesh_cutoff`,
    `mesh_emissive`, `mesh_normal_map`, `mesh_double_sided`, the `srgb`
    texture option and two synthetic test textures (`discs`, `bumps`); new
    goldens `mat_cutout_shadows`, `mat_emissive_night`, `mat_normal_map`,
    `light_spot_cones`, `cam_ortho_shadows` and `output_srgb_aces`;
  - pictures of each, and a before/after of the tonemap, in
    [docs/MATERIALS.md](docs/MATERIALS.md) (`tools/make_materials_media.py`
    builds them from the goldens).
- A glTF 2.0 loader, `modules/gltf` (`STRATA_WITH_GLTF`, on by default on
  desktop; no ABI change, libstrata is unchanged). See
  [docs/GLTF.md](docs/GLTF.md):
  - reads `.gltf` (embedded or external buffers and images) and `.glb`, with
    node transforms, mirrored nodes, several meshes and primitives, triangle
    lists, strips and fans, any index type, normals (flat when missing),
    `TEXCOORD_n`, `COLOR_0`, base colour texture and factor, samplers,
    `alphaMode` and `alphaCutoff`, `doubleSided`, `emissiveFactor`,
    `KHR_materials_unlit`, `KHR_materials_emissive_strength` and
    `KHR_texture_transform`; the parser is the vendored cgltf 1.15 (MIT);
  - fits a scene into 256 meshes and 256 textures: one mesh per primitive,
    else merged by material, else textures atlased (a white texel lets
    untextured primitives join), with a report of every step;
  - `strata-gltf-view` renders a file headless to a PNG, framed by a camera
    preset on a percentile box (so a huge ground or water plane does not
    shrink the scene) or placed from a JSON cameras file;
  - `libstrata_gltf` (C API `strata_gltf.h`) for bindings: Python
    `strata.gltf`, C# `StrataGltfNative`;
  - seven golden images in `modules/gltf/tests/golden` from synthetic assets
    (`make_fixtures.py`), checked in CI.
- Clustered light culling for scenes with many lights (ABI 1.21; C#, Python;
  compatible, `STRATA_ABI_VERSION` stays 1; off by default, and then every
  earlier golden is drawn bit for bit):
  - `strata_set_light_culling(engine, STRATA_LIGHT_CULLING_CLUSTERED)` lets
    `strata_set_point_lights` and `strata_set_spot_lights` take up to
    `STRATA_MAX_CLUSTERED_LIGHTS` (4096) each instead of 32. Every lit frame
    the engine cuts the view frustum into 16 × 9 tiles × 24 depth slices,
    lists on the CPU the lights whose range reaches each cluster (at most
    `STRATA_MAX_LIGHTS_PER_CLUSTER`, 256, keeping the brightest there), and
    each lit fragment evaluates only its cluster's list. The lists travel in
    an RGBA32F texture on unit 10 read with `texelFetch`, so the same path
    runs on WebGL 2. With the same lights the picture matches evaluating
    every light (at most one 8-bit step apart in the tests tried). Shadowed
    lights still share the four cube maps. Switching back to
    `STRATA_LIGHT_CULLING_NONE` while more than 32 lights of a kind are set
    is `STRATA_ERROR_INVALID_STATE`;
  - `StrataLightStats` and `strata_get_light_stats`: lights in view, lit
    clusters, list entries, the longest list, overflowed clusters and the
    CPU time of the culling, for the last frame;
  - the GLES device saves and restores unit 10 for a host context and so
    needs 12 fragment texture units instead of 11;
  - scene files gain `light_culling none|clustered`, and strata-golden prints
    the light stats for a clustered scene; new golden
    `light_clustered_street_night` (a synthetic town at midnight with 240
    street lamps and 16 spot lights, written by
    `tools/gen_street_lights_scene.py`);
  - design, limits and llvmpipe frame times in
    [docs/LIGHTING.md](docs/LIGHTING.md).

## 0.11.0

A host can now hide a mesh without freeing it and shade a mesh flat, so a
terrain that changes with the seasons no longer parks its spares under the
scene and a host no longer filters sliver triangles out before upload (ABI
1.19). The drive channel and `strata-golden` are each split into a core and
ports, which a host or harness cannot see but which puts both under unit
tests without a GPU. Every addition is compatible (`STRATA_ABI_VERSION`
stays 1); the web kit and the grid relay's wire format are unchanged.

- Meshes can be hidden and shaded flat (ABI 1.19; C#, Python; compatible,
  `STRATA_ABI_VERSION` stays 1):
  - `strata_set_mesh_visible(engine, id, visible)` hides a mesh without
    freeing it: no pass draws it, it casts no shadow and
    `strata_raycast_meshes` does not hit it; showing it again re-uploads
    nothing. A host switching between large versions of one mesh (a terrain
    per season) no longer parks the spares far below the scene (#94);
  - `STRATA_MESH_FLAT_NORMALS` (with `strata_add_textured_mesh` and no
    normals) shades each triangle with its own face normal, splitting shared
    vertices, and accepts degenerate triangles instead of refusing the mesh,
    so a host no longer filters slivers out before upload (#95);
  - a host-made zero-length normal is now reported with the first triangle
    that uses its vertex: `mesh: normal of vertex 3 (triangle 1, indices 3 4
    5) has zero length` (#95);
  - scene files gain `mesh_flat` and `mesh_hidden`, and the new golden
    `mesh_flat_hidden` shows both.
- The drive channel is split into a core and two ports, `HarnessLink` and
  `MonotonicClock`, under `src/core/drive/` (see its README). Nothing a host
  or harness sees changes: the same replies, log lines and C ABI. The protocol
  is now unit-tested on every platform through fakes.
- `strata-golden` is split the same way: a core that decides what a check
  does and reports, with five ports (scenes, rendering, goldens, artifacts,
  console) and their adapters under `tools/strata-golden/` (see its README).
  The command line, its output, exit codes and written files are unchanged;
  the check and bless policy is now unit-tested without a GPU.

## 0.10.0

The browser grid view is much lighter on a phone's main thread. ABI 1.18 adds
`STRATA_FLAG_NO_HOST_STATE`, which the web kit sets so a host-context engine no
longer saves and restores the page's GL state around every call (some sixty
synchronous queries a frame); the grid relay's main-thread time per frame drops
from about 100 ms to about 1 ms in headless Chromium. The kit's adaptive quality
now steps back up after a run of fast frames, the loader compiles the `.wasm`
while it downloads, and the relay's glue is minified (206 KB to 82 KB). Every
addition is compatible (`STRATA_ABI_VERSION` stays 1); the wire format stays 1.0.

- The web kit is lighter on phones:
  - `STRATA_FLAG_NO_HOST_STATE` (ABI 1.18; C#, Python): a host-context
    engine whose host keeps no GL state of its own skips saving and
    restoring that state around each call. That was some sixty
    `getParameter`/`isEnabled` queries a frame, and in a browser each one is
    a synchronous round trip to the GPU process; `strata_kit.h` passes the
    flag (under `#if STRATA_ABI_MINOR >= 18`). In headless Chromium the grid
    relay's main-thread time per frame went from about 290 ms to under 1 ms
    (SwiftShader, where those round trips wait for the drawing), which under
    pygbag is time CPython gets back. Other hosts are unchanged;
  - `strata-kit.js` takes quality back: after 8 s (`upMs`) of frames at or
    under 0.6 × `slowMs` (`fastMs`) it undoes the last step down (the tier,
    then the pixel density), with the same settle window. A step back up
    that is lowered again soon doubles the wait, and after three tries
    (`maxUpFailures`) that step stays down, so the view never flips between
    two levels. Before, any stall (a game booting in the page, a tab coming
    back) cost the view its pixel density and shadows for the rest of the
    visit;
  - `strata-loader.js` compiles the `.wasm` while it downloads
    (`WebAssembly.compileStreaming` on a copy of the same response, so the
    browser may also cache the compiled code) when it is served as
    `application/wasm`, and starts the download before its WebGL 2 probe,
    whose first context can take a phone a while, so the two overlap. With
    no WebGL 2 the download is cancelled; behind `gate` it still waits for
    the tap. Otherwise the bytes are handed over as before;
  - `build-kit.sh` minifies the glue with the Closure Compiler
    (`KIT_CLOSURE=0` turns it off): the grid relay's `.js` goes from 206 KB
    to 82 KB (46 KB to 27 KB gzipped). The `.wasm` is unchanged;
  - the grid relay's context drops `preserveDrawingBuffer` (nothing reads
    its frames back; tools capture the screen), which spares a phone's tiled
    GPU a copy or a tile load each frame. The kit's default is unchanged.

## 0.9.1

The grid relay is hardened and holds up better on phones, with no change to
the C ABI (1.17), the web kit's version (1.3) or the wire format (1.0): a
game built against 0.9.0 keeps working. The relay now refuses at `send` what
the engine would refuse every frame, keeps a `close()` that arrives while it
loads, keeps at most one queued message of each kind, starts drawing with the
first message instead of at `ready` (so a game booting in the same page no
longer costs the view its pixel density and shadows), keeps its WebGL context
across app switches on iOS, and takes `keys: false` for a page with its own
keyboard UI. Games that take the relay from a release tarball pick these up by
moving their pin to 0.9.1.

- The grid relay is hardened (wire format still 1.0; every message a 1.0
  encoder that keeps to the engine's own rules wrote before is still taken).
  It now refuses, with status -5 from `send`, the lights and HUD colours the
  engine itself would refuse (a light radius of 0 or less, a negative
  intensity or colour; a negative panel or label colour, alpha over 1), any
  coordinate, size or radius beyond ±10⁶, and a view whose eye is on its
  target; and, with -6, more than four shadow-casting lights in one message.
  Before, such a message was taken and the engine then dropped every light,
  panel or label of every frame, with one console line. A frame keeps to
  four shadow casters across the board's and the pieces' lights together
  (the rest shine without shadows), a HUD item scaled past a float's range
  is left out, and a short header says how far it got (-3 after the magic,
  -2 for another major) instead of -1.
- `grid-relay.js`: a `close()` while the module loads is kept (it finishes
  loading hidden and idle, and the next `request()` shows it); before, it
  finished drawing on a hidden canvas that a later `request()` never showed.
  A `close()` and then a `request()` while it loads shows it once loaded.
  Messages sent before the module are kept as the latest of each kind, not
  all of them.
- Web kit: a `strata_set_point_lights` the engine refuses is reported once on
  the console, as rejected points, panels and text already were.
- Tests: the relay's reader is fuzzed (every truncation, byte flips, wild
  counts, noise) under the Sanitizers job, every frame it builds is held to
  the engine's own checks, and it reads golden messages encoded by graphik's
  grid3d (`tests/unit/grid_relay_wire_1_0.inc`). `tests/web/grid_relay_js.cjs`
  checks `grid-relay.js` in Node with the module stubbed. CI checks the wasm
  tarball carries the prebuilt relay (`kit/grid-relay/dist/`).
- The web kit holds up better on phones (page scripts only: the `.wasm` and
  goldens are unchanged, and the kit stays 1.3):
  - a WebGL context lost while the page is hidden (iOS Safari takes it when
    the player switches apps or locks the screen) is no longer given up on:
    such a loss is not counted as a repeat, and the 5 seconds the kit waits
    for the restore (now `restoreMs`) start when the page is visible again.
    Before, coming back to the tab could find the 3D view replaced by its
    fallback;
  - `kit.start()` begins a fresh settle window, so a page that starts the
    loop later than it creates the kit measures frames from then;
  - the grid relay starts its frame loop with the first message the module
    accepts instead of at `ready`. Under pygbag the relay used to draw empty
    frames while CPython was still booting on the same thread, and those
    stalls (hundreds of ms to seconds a frame) lowered the pixel density to
    1 and the shadows to tier 0 for good on every phone;
  - the grid relay counts frames as slow over 40 ms (25 fps; `slowMs`), not
    the kit's 28, so a page held to 30 fps by iOS Low Power Mode or a
    battery saver keeps its quality;
  - the grid relay asks for its two files' sizes at once (the size gate),
    saving a round trip before the download starts.

- The grid relay and the web kit take `keys: false`, for a page with its own
  keyboard UI (a React or DOM board whose buttons are used with Tab, Space
  and Enter): `StrataGridRelay.request('{"keys": false}')` (or
  `StrataGridRelay.open({keys: false})`) forwards no key and prevents no
  key's browser default, and `StrataKit.create({keys: false})` adds no
  camera keys. Before, the relay kept Tab, Space, the arrows and the
  page-scrolling keys from the whole page while it showed, so such a page
  needed a workaround. The default is unchanged. The relay's demo page takes
  `?keys=0`.
- README.md and ARCHITECTURE.md catch up with ABI 1.17: the README's status
  text names the C ABI as 1.17 (it still said 1.16) and its status table gains
  a window-fullscreen row, and ARCHITECTURE.md's list of minors gains
  "1.17: window fullscreen". Docs only: no ABI change, and no golden changes.

## 0.9.0

The grid relay: a ready-made web-kit scene (`web/kit/grid-relay`) that draws
a grid scene described by page messages in a versioned binary wire format,
so Python games running under pygbag can show the same 3D grid view they
draw on the desktop. It ships in the release's `wasm32-emscripten` tarball
under `kit/grid-relay`, both as sources and prebuilt (`kit/grid-relay/dist/`:
the scene's `.js` and `.wasm`, the kit scripts and the page), so a host needs
no Emscripten of its own to serve it. The web kit moves to 1.3 (screen panels and text, a
flat clear colour). The engine and its C ABI are unchanged from 0.8.0 (ABI
1.17).

- The grid relay (`web/kit/grid-relay`, kit 1.3): a ready-made web-kit
  scene for games whose code runs in the page but cannot call Strata, such
  as Python under pygbag. The page hands it a grid scene as versioned binary
  messages (wire format 1.0, documented in its `WIRE.md`): the board once,
  pieces once per game tick as anchors plus shapes measured from them, the
  HUD's screen panels and labels when they change, and the view (camera,
  clear colour, sun). The relay slides pieces between ticks (not under
  reduced motion), refuses another major version of the format with a
  console error, and draws what desktop Strata draws for the same scene:
  four 2048 cascades, shadows to 40 units, no fog, no MSAA, a flat clear
  colour. `grid-relay.js` loads it only on request and under a size gate,
  and forwards keys (desktop Strata's scancodes and SDL3 modifier bits),
  text, mouse buttons, motion, the wheel, touch and pen (as mouse events and
  `FINGER_*` events) and resizes as `StrataEvent`-shaped records. The kit
  gains screen panels and text (`Host::rect`, `Host::text`) and a
  configurable clear (`Host::clearFlags`, `Host::clearColor`; the sky stays
  the default). `tests/unit` checks the reader natively, the ABI-floor target
  compiles the relay against the 0.7.0 `strata.h`, and CI draws two recorded
  scenes in Chromium and compares them with desktop stills of the same scene
  (`tests/web/run_grid_relay.cjs`). No ABI change, and no golden changes.

## 0.8.0

Wide lines, world-anchored labels, RGBA mesh colours, ambient and sun
levels, and window fullscreen: `STRATA_ABI_MINOR` moves from 12 to 17, and
every addition is compatible (`STRATA_ABI_VERSION` stays 1). The web kit
moves to 1.2 (`Host::wideLine`, `Host::label`, the light levels, a loader
that can cover one section of a page). The Python binding knows the v0.7.0
and v0.8.0 libraries' SHA-256s and gains `Engine.set_fullscreen()` and
`Engine.fullscreen()`.

- ABI 1.17: window fullscreen. `strata_set_fullscreen(engine, enabled)` makes
  the window cover its display, borderless at the desktop's resolution (no
  video mode change), or puts it back as a window at its earlier size;
  `strata_is_fullscreen(engine)` reports the state. The switch is synced
  before the call returns, so `strata_get_drawable_size` is already right,
  and a `STRATA_EVENT_RESIZED` follows as for any resize. Window surface
  only: headless and host-context engines return `STRATA_ERROR_UNSUPPORTED`
  and change nothing. In a browser it's the Fullscreen API, granted only from
  a user gesture. Python: `Engine.set_fullscreen()`, `Engine.fullscreen()`;
  C#: `StrataNative.strata_set_fullscreen`, `strata_is_fullscreen`. No
  golden changes.

- ARCHITECTURE.md, `STRATA_LIGHTING_SUN` (#99): why a sun a few degrees above
  the horizon draws a dark frame with the default levels. A table gives the
  key light, `n·l`, ambient and the fraction of a flat surface's colour
  received at 2°, 5° and 30°, evaluated from `src/render/sun.cpp` and the sun
  shader. The section also covers how to raise and then reset the ABI 1.16
  light levels for low-sun stills. Docs only: no ABI change, and no golden
  changes.

- `docs/LARGE_SCENES.md` (#102): a guide to map-sized scenes. It covers
  choosing the near and far planes (depth precision, and fog, which runs from
  0.35 × the far plane to the far plane), camera height compared with terrain
  relief, exaggerating heights in the terrain tile rather than the camera,
  `shadow_distance` and marker size. Docs only: no ABI change, and no golden
  changes.

- Value noise and fractal Brownian motion in `modules/sim`
  (`strata/sim/noise.hpp`). `valueNoise(x, y, seed)` is smoothstep-blended
  lattice value noise from an integer hash; `fbm(x, y, FbmParams)` sums
  `octaves` layers (each with its own seed and lattice offset) with `gain`
  and `lacunarity`, normalised to [-1, 1]. No global state; the same seed
  gives the same values on every compiler. Games built on Strata that drew
  terrain or patches from one or two octaves got smooth, round edges: the
  header carries a table, measured on this implementation with the new
  `strata-sim-fbm-dimension` tool, of the box-counting dimension of a level
  set's edge (about 1.0 for 1-4 octaves; 1.01 to 1.31 for gain 0.5 to 0.75
  at 9 octaves; natural coastlines are about 1.1-1.3). Unit tests pin the
  values for fixed seeds and check that more gain gives a rougher edge. C++
  only: no ABI change, and no golden changes.

- Wide lines (ABI 1.13, #46). `strata_submit_lines` draws `GL_LINES`, which
  are one pixel wide, and WebGL 2 draws no wider, so at DPR 2 or 3 a road,
  river or route nearly vanished. `strata_submit_wide_lines(engine,
  vertices, count, flags)` takes pairs of the new `StrataWideLineVertex` (36
  bytes: position, colour, `width_pixels`, `world_width`;
  `STRATA_STRUCT_WIDE_LINE_VERTEX` = 17) and draws each segment as a
  camera-facing quad with a one-pixel antialiased edge, in the browser as on
  the desktop. The width at each end is the larger of `width_pixels` and
  `world_width` as projected there, and varies along the segment, so a
  ribbon can taper; the colour varies too. Flags: `STRATA_LINES_ON_TOP` (as
  for `strata_submit_lines_ex`) and the new `STRATA_LINES_ROUND_CAPS`, round
  ends so a polyline's segments join without notches
  (`strata_submit_lines_ex` still rejects it). A segment that crosses behind
  the eye is cut there. `StrataLineVertex`, `strata_submit_lines` and
  `strata_submit_lines_ex` are unchanged and draw exactly what they drew:
  every existing golden passes as it was. `STRATA_ABI_MINOR` is 13. The C#
  (`StrataWideLineVertex`, `strata_submit_wide_lines`, `LinesRoundCaps`)
  and Python (`WideLineVertex`, `Engine.submit_wide_lines`,
  `LINES_ROUND_CAPS`) bindings have it, and the web kit's host has
  `Host::wideLine(...)` (round caps by default), submitted with the frame
  and counted in `sk_stats` line segments; the kit's version stays 1.1, as
  its page/wasm contract did not change. The scene format has `wide_line`;
  new golden `w1_wide_lines`, unit tests for validation and the layout,
  layout tests in C# and Python, and a Python test that a 10-pixel line
  covers 10 pixels.

- ABI 1.14, world-anchored labels (#47). Both additions are compatible;
  every ABI 1.x host keeps working and no existing image changes.
  - `strata_project_point` projects a world point with the camera last set
    onto the drawable as it is now: pixels from the top-left (the
    coordinates `StrataText` and `StrataRect` use), the distance along the
    view axis (as `strata_read_depth_f32` measures it) and whether the
    point is in front of the camera. Hosts in C, C++, C# and Python no
    longer re-derive the engine's view-projection to place a label.
  - `strata_submit_world_text` takes `StrataText`s plus one world anchor
    each; a text's `x` and `y` become a pixel offset from where its anchor
    lands. Anchors are projected at `end_frame` with the frame's camera and
    size, labels behind the camera are skipped, and labels are drawn after
    the frame's rectangles and before its screen text. They are not
    depth-tested. GL-free `projectPoint` in `src/render/overlay.cpp`, with
    unit tests; `Engine::projectPoint`, `Engine::submitWorldText`.
  - Python: `Engine.project_point` (`(x, y, depth)` or `None` behind the
    camera) and `Engine.submit_world_text`. C#: the two P/Invokes.
  - Web kit 1.2: `Host::label(x, y, z, text)` centres an engine-drawn label
    just above a world point, so it shows in stills rendered with
    `sk_save_png` as well as in the page. It compiles out against an older
    `strata.h`, so a vendored kit still links with the 0.7.0 library. The
    example scene labels its lamp.
  - New golden `o3_world_labels` and a `label` scene directive.
  - Text is still Strata's 8 x 8 printable-ASCII font: a non-ASCII
    character (an accented place name) shows as one `?`. A wider glyph set
    is left for a separate change.


- ABI 1.16: ambient and sun levels (#49). In `STRATA_LIGHTING_SUN` the ambient
  and the sun's strength were fixed functions of time of day, so a host could
  not lift a scene's shadow side or dim the sun for weather without moving
  it. `strata_set_ambient(engine, tint, lift)` makes the hemisphere ambient
  (and SPACE's flat `legacy_ambient`) `ambient * tint + lift`;
  `strata_set_sun_intensity(engine, intensity, tint)` scales the key light
  (the sun, or the moon at night) and keeps its direction, shadows and the
  sky. Both stay across `strata_set_lighting`, are ignored by LEGACY, and
  are validated (tint and intensity 0..16, lift 0..1; NULL is the default).
  New functions only: `StrataLighting` is unchanged, `STRATA_ABI_VERSION`
  stays 1 and `STRATA_ABI_MINOR` is 16. The defaults draw exactly what 1.15
  drew (`x * 1 + 0` is `x`): every existing golden passes unchanged, a unit
  test checks the sky bit for bit over a whole day, and the Python test
  draws the same bytes with and without explicit default calls. In the C#
  and Python bindings (`set_ambient`, `set_sun_intensity`). Scene files gain
  `ambient` and `sun_intensity`; new golden `sun_levels_overcast`
  (before and after: `docs/media/light-levels.png`).
- Web kit 1.2 (the same unreleased kit minor as `Host::label`, #47):
  `Host::ambientTint`, `ambientLift`, `sunIntensity` and
  `sunTint` (applied every frame; the defaults draw what 1.1 drew), and
  `Host::fill(light, lift, priority)`: a fill light whose `lift` is added to
  the ambient when the tier's light budget drops it, so a scene that stands
  in fill lights for ambient no longer goes dark at tier 0 (4 lights). The
  tiers' budgets are unchanged, and a light added with `light()` adds
  nothing when dropped, so no tier changes for an existing host. Unit tests
  in `test_kit_lights.cpp`.
- Web kit: a vendored kit builds against the 0.7.0 library again (#68).
  `Host::wideLine` (ABI 1.13) and the light levels (ABI 1.16) called the
  newer functions with no `STRATA_ABI_MINOR` guard, so docs/WEB.md's
  promise that the newer parts compile out held only for `Host::label`.
  They are now guarded like it; against an older `strata.h` they are absent
  and a dropped `fill` light adds no ambient. A new compile-only target,
  `strata-kit-abi-floor`, builds the kit's example scene with
  `STRATA_ABI_MINOR` lowered to 12 and every newer name poisoned (GCC and
  Clang), so an unguarded call fails the build. No ABI or pixel change.
- Web kit: the slow bar (`StrataLoader.slow()`) wraps its buttons under its
  text when the row is too narrow, and its width is no longer capped at half
  the viewport (an auto width beside `left:50%`). On a 390 px phone it used
  to squeeze the text and the button onto several lines each, side by side.
  The smoke test's loader checks now include the bar at 390 px. The kit
  version stays 1.1.
- Web kit: a canvas with no CSS size no longer grows on every frame at a
  device pixel ratio over 1 (#89). Such a canvas is shown at its `width` and
  `height` attributes, which the kit sets to its displayed size times the
  DPR, so it doubled until the browser's canvas limit; docs/WEB.md's page
  example had one. `StrataKit.create` now finds a canvas sized only by its
  attributes, pins its CSS size once at what it showed (`kit.cssPinned`)
  and warns in the console; a canvas with a CSS width or height is left as
  it is. The WEB.md example gives its canvas a CSS size, and the smoke test
  checks, with a stub module, that an unstyled canvas at DPR 2 keeps its
  size over 12 frames of the real loop. Part of the unreleased kit 1.2.
- Web kit: multi-touch no longer makes taps nobody made (#90). Every
  pointer-down reset the shared drag distance and every pointer-up under
  6 px tapped, so a second finger touched during an orbit selected
  something, a two-finger tap or small pinch tapped twice (the second
  usually clearing the first's selection), and a right click tapped. A
  gesture now runs from the first pointer down to the last pointer up and
  taps once, on that last pointer-up, only if exactly one pointer was down
  in it, it moved under 6 CSS pixels in all, and it was not a right or
  middle mouse button. The smoke test's stub-module checks drive two
  synthetic touch pointers and real right, middle and left clicks. Part of
  the unreleased kit 1.2.
- Docs: `shadow_distance` should be scaled to the scene. The shadow bias is
  measured in cascade texels, and a cascade's size follows `shadow_distance`
  (capped at the far plane), so a scene a few units across under the
  default 150, with one 1024² cascade, loses its small objects' shadows.
  `strata.h`, ARCHITECTURE.md and docs/WEB.md now say so, along with the
  web kit's `shadowDistanceMin`. No ABI, code or pixel change. (#53)
- Docs: what colour space Strata outputs. Colours are documented as linear,
  but nothing encodes them on the way out: the shaders write the lit value
  unencoded and Strata does not touch `GL_FRAMEBUFFER_SRGB`, so the screen,
  `strata_read_pixels_rgba8` and the golden PNGs show those bytes as sRGB.
  Hosts have guessed differently at what to pass. `strata.h` and a new
  "Colour space" section in ARCHITECTURE.md now say what reaches the screen.
  Opaque, untextured unlit draws show a colour exactly as passed (soft
  points are added to what is beneath instead). Lit surfaces come out darker
  in the mid-tones, and decoding sRGB to linear first only darkens
  everything further. None of this holds when a host context enables
  `GL_FRAMEBUFFER_SRGB` itself. An opt-in output encode is still open. No ABI, code
  or pixel change. (#48)
- Docs: caught up with what has landed since 0.7.0. README.md's status table
  gains wide lines (ABI 1.13) and RGBA mesh colours (ABI 1.15), and no longer
  lists the OpenUSD modules as still to come. ARCHITECTURE.md gains the light
  levels (ABI 1.16), RGBA vertex colours, and `src/core/` and `web/kit/` in its
  layer table. No ABI, code or pixel change.
- Docs: docs/DRIVE.md now gives the two replies it left out: a line that is
  not a JSON object answers with no `op`, and a step cut short by the engine
  going away replies with `ended: true`. It also says that a blank line gets
  no reply, and that more than 1 MiB waiting to be read with no newline closes
  the connection. docs/WEB.md no
  longer says CI holds browser goldens to 0 pixels over ΔE 4 (both browser
  checks use the default tolerance), no longer gives 22 as the current number
  of golden scenes, lists the native `sk_shutdown`, and puts the web kit's row
  back in the Testing table. No ABI, code or pixel change.

- Web kit: the loader can cover one section of a page instead of the
  viewport. `StrataLoader.load()` and `show()` take `contain: true` with
  `mount`: the overlay and the slow bar are then `position:absolute` inside
  `mount` and scroll with it (a `static` mount is made `position:relative`).
  Without `contain` nothing changes. The smoke test (`testing/smoke.cjs`)
  scrolls a canvas that is not wholly on screen into view before it captures
  and taps, so a scene below the fold no longer reports "0 target(s) on
  screen"; a full-screen canvas is not moved. The example page has an
  `?embed=1` layout (the scene below the fold, the loader contained), and CI
  runs the smoke test against it. The kit version stays 1.1. (#53)

- ABI 1.15: `STRATA_MESH_COLORS_RGBA` (`StrataTexturedMesh.flags`) reads
  `mesh.colors` as RGBA quadruples per vertex instead of RGB triples; the
  alpha is validated and ignored (a mesh's alpha is still `color[3]`).
  `StrataMesh.colors` is RGB while `StrataMesh.color` is RGBA, and a host
  that passed RGBA per vertex got every vertex after the first coloured
  wrongly with no error; the header now says so, and such a host can pass
  the flag through `strata_add_textured_mesh` with texture 0. Older
  libraries reject the flag as unknown. The Python binding's `add_mesh`
  raises `ValueError` when `colors` is too short for the vertices (the
  library would read past it) and warns when it is RGBA without the flag.
  `STRATA_ABI_VERSION` stays 1; no layout or pixel change. The drive
  channel's hello reports `"abi":"1.15"`. (#53)

- Scene files read by `tools/common/scene_file.cpp` (`strata-golden`)
  refuse a few malformed lines they used to load (#75); the C# primitives
  harness parses scenes itself and is unchanged. An `expect_ray` distance or an
  `item` alpha that is present but does not parse is an error instead of
  being dropped, so a typo can no longer turn off a distance check. Numbers
  in `expect_ray`'s mesh index and `expect_depth`'s distance must parse
  whole (`5x` is no longer read as `5`). A `sun date` day is checked against
  its month, leap years included. Anything after a directive's last field
  is refused as `unexpected '<word>' at the end of the line`. Every scene in
  `tests/scenes` still loads; no library or pixel change.
- Sim module: `Registry::clear()` no longer brings old handles back to life
  (#80). It threw the slot generations away, so the first entity created
  after it was `{0, 0}` again and a handle kept from before the clear read as
  alive and pointed at the new entity. Slots are now kept and freed, and each
  living slot's generation is bumped as `destroy()` bumps it; new entities
  still take the lowest slot first. `capacity()` no longer drops to 0 on
  `clear()`. No library, ABI or pixel change.
- Sim module: `Rng::range(lo, hi)` works for spans wider than `INT32_MAX`
  (#81). It computed `hi - lo` in `int32_t`, which overflows (undefined
  behaviour) for such spans; with the usual wrapping
  `range(INT32_MIN, INT32_MAX)` always returned `lo`. The span and the result
  are now computed in 64 bits, and the full int32 range takes one
  `nextU32()`. Every span that did not overflow gives the same numbers as
  before, bit for bit (a pinned-sequence test checks it), so seeded runs and
  their state hashes are unchanged. No library, ABI or pixel change.
- CI: the Linux save-benchmark gate fails when `strata-save-bench` does
  (#82). The step ran under `bash -e` without `pipefail`, so `tee`'s exit
  status hid a failed or crashed benchmark, and `modules/save/bench/gate.py`
  passed whatever lines it was given, an empty file included. The step now
  runs with `shell: bash` (which adds `pipefail`), the benchmark's stderr is
  no longer discarded (on Windows either), and the gate fails with an
  `::error::` for every budgeted size (1000 and 10000 agents) that has no
  result. New Python tests (`tests/python/test_save_bench_gate.py`) check
  that an empty or partial results file fails. No library change.
- Docs: two comments in `strata.h` are corrected (#84). The ABI 1.7
  textures paragraph said texel alpha is ignored because meshes are opaque;
  since ABI 1.11 a `STRATA_MESH_TRANSLUCENT` mesh's alpha is `mesh.color[3]`
  times the texel's alpha, as the translucent flag's own comment says.
  `STRATA_MESH_COLORS_RGBA` said a 1.7 to 1.12 library rejects it; 1.13 and
  1.14 libraries do too, so the range reads 1.7 to 1.14. No code change.
- Python binding: `Engine.add_mesh` raises `ValueError` when `normals` has
  fewer than 3 floats a vertex or `uvs` fewer than 2, as it already did for
  `colors`, and `create_texture_rgba8` / `update_texture_rgba8` raise it when
  `rgba` is shorter than `width * height * 4` bytes (#79). The C ABI takes no
  lengths for these, so a short sequence was read past its end in native
  code. Tests in `tests/python/test_argument_checks.py` need no library.
- C# binding: `StrataNative` declares `strata_status_string`,
  `strata_set_log_callback` and `strata_camera_look_at`, which it was
  missing, and `StrataAbi` has `MaxTextures` and `MaxTextureSize` (#83). The
  log callback is a `StrataNative.StrataLogFn` delegate that the binding
  keeps referenced while it is installed, so the GC cannot collect it under
  the library. A new test checks that every `STRATA_API` function in
  `strata.h` has a matching `DllImport` entry point, so the binding cannot
  fall behind the header again.
- Save module: loading past a damaged `HEAD` no longer costs the older saves
  (#85). The next save hard-linked the damaged `HEAD` over the valid
  `HEAD.prev`, and its history held only the loaded save, so prune deleted
  every older intact save; a migration after a fallback pruned the original
  save it had just promised to keep. `HEAD.prev` is now replaced only when
  the current `HEAD` parses, and after a fallback the slot's history lists
  every save whose bytes still match the hash in its name, loaded save
  first, so the next save prunes by the usual `keep` limit instead. A
  migration keeps the original save in the history right after the migrated
  one. No ABI change; saves written before are read as they were.
- USD module: a variant selection cleared since the baseline is saved (#86).
  `writeDelta` skipped empty selections, and `SetVariantSelection(set, "")`
  erases the opinion rather than authoring one, so the baseline's selection
  came back on load. A cleared selection is now written as an explicit empty
  selection (`BlockVariantSelection`), which blocks the weaker layers.
  Unchanged selections still write nothing, so existing save bytes do not
  change.
- Save module: a never-saved slot whose `HEAD` is damaged loads its base
  (#87). It failed with `no save in slot`, although the base was intact. Now
  the newest base whose bytes match the hash in its name loads as a
  never-saved slot, with `usedFallback` and a warning; the next save rewrites
  `HEAD`. A missing `HEAD` behaves as before, a damaged base is still
  refused, and the `no save in slot` error now lists why each file was
  rejected.
- USD module: `hydrate` no longer sizes an allocation from the grid header
  alone (#88). It allocated the whole grid before reading any chunk, so a
  header claiming a huge grid over few chunks could throw `bad_alloc`, which
  the never-saved load path did not catch. Every chunk is now counted, found
  and size-checked before the grid is allocated, and that path catches
  exceptions as the save candidates' path does.

## 0.7.0

The web kit: the shell around a Strata scene embedded in a web page, shipped
in the release's `strata-0.7.0-wasm32-emscripten.tar.gz` as `kit/`, so hosts
stop copying it from one another. The engine and its C ABI are unchanged:
`STRATA_ABI_VERSION` stays 1 and `STRATA_ABI_MINOR` stays 12, and the
libraries draw what 0.6.0 drew. The kit carries its own version (1.1). The
Python binding knows the v0.6.0 libraries' SHA-256s and, for the first time,
this release's own (`strata.load_release("0.7.0")` needs no hash).

- A release's Python binding can `load_release` its own version with no
  hash. Until now `KNOWN_RELEASES` gained a version's SHA-256s only after
  that release was published, so the binding at tag v0.6.0 stopped at 0.5.0.
  The libraries are now reproducible on every platform (MSVC builds with
  `/Brepro`; the Linux build already was), so the release-prep pull request
  pins its own hashes with the new `tools/known_releases.py pin`, and the
  `package` job checks them: on a tag, a missing or different entry fails
  the workflow before the release job; on other runs of an untagged version
  it warns with the lines to pin. Tests in `tests/python/test_known_releases.py`
  cover the tool, check that every earlier release (0.4.0 on) is pinned and
  that the binding's version is the project's. CONTRIBUTING.md has the
  release steps. No ABI or pixel change.
- `strata_set_lighting` errors now include the rejected value for
  `legacy_ambient` (legacy and space modes), `time_of_day` and
  `latitude_degrees`, `shadow_distance` and `split_lambda`, the same way the
  cascade, shadow-map-size, camera, point-light and terrain checks already
  do. No ABI or pixel change.
- The headless surface no longer crashes on WSL2 with a GPU. There, Mesa
  picks its d3d12 driver, and with Mesa 21.2 and the NVIDIA WSL driver
  `eglInitialize` segfaulted inside it, so `strata_create` killed the host
  instead of returning an error. Where `/dev/dxg` exists and none of
  `GALLIUM_DRIVER`, `LIBGL_ALWAYS_SOFTWARE` or `MESA_LOADER_DRIVER_OVERRIDE`
  is set, the headless surface now sets `GALLIUM_DRIVER=llvmpipe` before
  loading EGL and logs that it did; `GALLIUM_DRIVER=d3d12` opts back in.
  Elsewhere nothing changes. No ABI or pixel change. A unit test covers the
  choice (`test_headless_driver.cpp`).
- Web kit 1.1 (`web/kit/`; docs/WEB.md, "The web kit"). No ABI or pixel
  change.
  - `StrataLoader.show(options)` and `StrataLoader.progress(fraction,
    label)`: a host whose own loader knows its progress (a .NET
    `browser-wasm` or Unity-style boot) shows the loading shell and drives
    its bar without `load()`'s fetch. The fraction is clamped to 0..1 and
    the bar never moves back; the label, or the percentage, replaces the size
    line.
  - `StrataLoader.slow()` is idempotent: a second call while its bar is
    showing no longer adds another.
  - `sk_stats` / `kit.stats()` count meshes (`meshes`, as the host sets
    `Host::meshes`), and `?fps=1` shows them. A 1.0 wasm reports 0.
  - The gate's reduced-motion message now reads "This device asks for
    reduced motion. The live view is a 3.4 MB download and is animated."
  - `testing/smoke.cjs` checks the loading shell on a blank page first:
    `progress()` clamps, stays monotonic and shows its label, and `slow()`
    twice shows one bar.
- The web kit no longer downloads the scene's `.wasm` twice.
  `strata-loader.js` streams the file for its progress bar and hands the
  bytes over as `Module.wasmBinary`, but emsdk 6.0.11's default
  `INCOMING_MODULE_JS_API` leaves `wasmBinary` out, so the glue that
  `build-kit.sh` built ignored them and fetched the file again.
  `build-kit.sh` now passes that list with `wasmBinary` added (the example's
  `.wasm` is unchanged; its `.js` reads `Module.wasmBinary`), and
  `testing/smoke.cjs` fails when any `.wasm` is requested more than once.
- The web kit (`web/kit/`, shipped in the wasm32-emscripten tarball as
  `kit/`; docs/WEB.md, "The web kit"): the shell around a Strata scene
  embedded in a page's own WebGL 2 context, so hosts stop copying it. No ABI
  change; the kit uses only the C ABI and carries its own version (1.0).
  - `strata_kit.h`: header-only host shell. Context and engine creation
    (`preserveDrawingBuffer` on), resize, three quality tiers, an orbit
    camera and its view-projection export, the sun, per-frame batches with
    the point-alpha clamp and prioritised point lights, frame stats, and
    rebuilding the engine after a lost context (`sk_restore`). Natively the
    same header opens a headless engine and saves PNGs.
  - `strata-kit.js`: dependency-free page shell. DPR-capped sizing, adaptive
    quality (pixel density first, then shadows; reset on a hidden tab),
    orbit/pan/pinch/keyboard camera, project and pick in CSS pixels,
    `webglcontextlost`/`restored`, `?quality=`, `?fps=1`, `?drive=1` with
    `drive(t)`, and label placement with hysteresis.
  - `strata-loader.js`: the loading shell. Poster backdrop, byte-accurate
    progress with the size, and a fallback to the trailer or poster when
    WebGL 2 is missing, the engine fails, the context is gone or the device
    is too slow.
  - `build-kit.sh` (parameterised, SHA-checked, byte-reproducible),
    `ci-snippet.yml`, and `testing/` (`smoke.cjs`: tap == pick at DPR 1/2/3,
    context loss; `capture.cjs`: frames from `drive(t)`).
  - CI builds `web/kit/example` with the kit against its own `libstrata.a`,
    runs the smoke test on it in Chromium, and checks the tarball carries
    the kit.
- Python binding: `KNOWN_RELEASES` gains v0.6.0 (`linux-x64` and `win-x64`),
  so `strata.load_release("0.6.0")` needs no hash.

## 0.6.0

What a playtesting harness needs to play a Strata game without a person at
the window: injected events, a shared frame clock and the drive channel
(`STRATA_DRIVE`, with `STRATA_DRIVE_SURFACE`, `STRATA_DRIVE_CLOCK` and
`STRATA_DRIVE_STEP`). The ABI addition is compatible: `STRATA_ABI_VERSION`
stays 1 and `STRATA_ABI_MINOR` is 12. The Python binding also knows the
v0.5.0 libraries' SHA-256s.

- ABI 1.12, for playtesting harnesses (Preponderous RFC 0027): a Strata game
  can be played by something other than a person at a window. All compatible
  additions; every ABI 1.x host keeps working. See `docs/DRIVE.md`.
  - `strata_push_event` / `Engine::pushEvent`: queue an event that
    `strata_poll_event` returns after the platform's own, on any surface
    (bounded at 4096).
  - `strata_frame_seconds` / `Engine::frameSeconds`: the seconds to advance
    this frame, from a monotonic clock, or the step a stepped driver granted.
  - `strata_is_driven` / `Engine::driven`: whether a harness drove this
    engine, so a game can keep a driven run away from the player's saves.
  - The drive channel: with `STRATA_DRIVE` naming a Unix socket, the engine
    connects (it never listens) and takes JSON lines that inject events, step
    a stepped clock (`STRATA_DRIVE_CLOCK`, `STRATA_DRIVE_STEP`) and take
    screenshots. `STRATA_DRIVE_SURFACE=headless` turns a driven game's window
    into a headless surface. A failed or dropped connection runs undriven.
  - `strata_set_relative_mouse_mode` returns `STRATA_OK` on a headless or
    host-context surface when the engine is driven; injected motion is then
    relative. Undriven, nothing changes.
  - Tests: `test_drive.cpp` (the protocol over a socket pair, no GL) and
    `strata-drive-e2e` (a real headless engine, two stepped runs drawing
    identical frames; skipped where there is no EGL). C# P/Invokes and Python
    declarations (`Engine.push_event`, `frame_seconds`, `driven`), with tests.
- Python binding: `KNOWN_RELEASES` gains v0.5.0 (`linux-x64` and `win-x64`),
  so `strata.load_release("0.5.0")` needs no hash.

## 0.5.0

What the Strata-adoption RFCs asked for: depth readback, nearest filtering,
translucency and on-top overlays, a Python binding, machine-readable image
comparison, and executable tools in the release tarball. Every ABI addition
is compatible: `STRATA_ABI_VERSION` stays 1 and `STRATA_ABI_MINOR` is 11.

- ABI 1.11: translucency and on-top overlays, asked for by a faction-map
  viewer proposal (translucent border fences; relation arcs that show through
  hills) and RFC 0031 (a backing panel for text). All are compatible
  additions.
  - `STRATA_MESH_TRANSLUCENT` (`StrataTexturedMesh.flags`): alpha blended
    with alpha `color[3]` times the texel's alpha, drawn in a new
    `translucent` pass after the sky, back to front by bounding-box centre,
    depth-tested without writing depth, both faces drawn, casting no shadows.
    Lit or unlit (with `STRATA_MESH_UNLIT`).
  - `strata_submit_lines_ex(engine, vertices, count, flags)` with
    `STRATA_LINES_ON_TOP`, and `STRATA_POINT_ON_TOP` for points: drawn after
    the depth-tested overlays with no depth test.
  - `StrataRect` (`STRATA_STRUCT_RECT`, 32 bytes) and `strata_submit_rects`:
    filled, alpha-blended screen rectangles, drawn before the frame's text.
  - C# and Python declarations, with layout tests. New golden
    `o2_translucent_on_top`; the scene format gains `mesh_translucent
    <alpha>`, `rect`, and an `on_top` option for `line` and `point`.
- `strata-imgcmp --json` prints the comparison as one JSON object (pass,
  sizes, pixel counts, fraction over, max and mean ΔE, threshold, limit, diff
  path, or an `error` member on an I/O error) with the same exit status, and
  `--always-diff` writes the `--diff` image on a pass too. Asked for by
  RFC 0028 (visual diffs for
  [usd-asset-gate](https://github.com/Preponderous-Software/usd-asset-gate),
  ask A2). A diff image that cannot be written is now exit 2 instead of being
  ignored. A CTest test, `strata-imgcmp-cli`, checks the exit codes and both
  flags.
- A Python binding, `bindings/python/strata` (`pip install` from the
  repository's `bindings/python`): ctypes declarations of the whole C ABI,
  with no compiled code. Every struct is checked against the library's layout
  tables at load time, and a library whose layouts differ is refused. It has
  a small `Engine` wrapper, `lib.raw.strata_*` for direct calls, and
  per-function ABI minors, so a call newer than the loaded library raises
  `StrataError` naming the minor it needs. The library is loaded from a path,
  `STRATA_LIBRARY`, `STRATA_NATIVE_DIR`, or a release fetched by
  `strata.load_release(version, sha256)`, which is verified against a pinned
  SHA-256 and deleted on a mismatch. Desktop Linux and Windows only; Pyodide
  is out of scope. `tests/python` (unittest) checks the layouts, the release
  fetch (offline) and headless drawing, including `bn_primitives_legacy`
  drawn from Python against its golden. CI runs it on llvmpipe, and the
  layout tests also run against the Windows DLL. Shared by RFCs 0022, 0026,
  0028 and 0031, and by a plugin-tooling RFC (headless previews).
- ABI 1.9: `strata_read_depth_f32` reads the last frame's depth as float32,
  top row first: the planar distance along the view axis in world units, or
  +infinity where nothing was drawn. Headless surfaces only; a window, a host
  context, and a headless request that fell back to a hidden window return
  `STRATA_ERROR_UNSUPPORTED`. Asked for by RFC 0026 (headless rendering for
  [usd-synth-data](https://github.com/Preponderous-Software/usd-synth-data)).
  A `depth_pack` draw copies the depth attachment's float bits into RGBA8,
  so it is exact on the GL 4.5 and GLES 3.0 devices alike, and
  `src/render/depth_readback.cpp` linearises it with the frame's projection
  (either depth convention, or orthographic), with unit tests.
  `Engine::readDepth`; C# P/Invoke. New golden `depth_readback_planes` and a
  scene directive, `expect_depth <x> <y> <distance|inf>`, that checks the
  readback after the captured frame (skipped where unsupported).
- ABI 1.10: `STRATA_TEXTURE_NEAREST` (`0x8`), a `strata_create_texture_rgba8`
  flag for nearest-texel filtering, so a magnified texture keeps hard texel
  edges (cell fields, pixel art). Both devices already supported it
  internally for the overlay font; the flag exposes it. Asked for by RFC 0025
  (a shared replay player, ask S1), whose fields are hard-edged cells. C#
  `StrataAbi.TextureNearest`. New golden `tex_nearest_field` (the same
  checker linear and nearest side by side) and a `nearest` texture option in
  the scene format.
- The Linux release tarball keeps the executable bit on `bin/strata-golden`
  and `bin/strata-imgcmp`. In 0.4.0 they were mode 0644 (artifact uploads drop
  Unix file modes), so they ran only after a `chmod +x`. A new CI job,
  `Package release assets`, builds every release asset on every run, not
  only on tags, sets the modes, and fails unless the tarball's tools are
  executable and `strata-imgcmp` runs straight from it. The `Release` job
  publishes that job's assets.
- `strata.h` comments for `StrataPointLight`, `StrataTerrainTile` and
  `StrataMesh` now cover `STRATA_LIGHTING_SPACE` (ABI 1.5): point lights shade
  it, and the terrain and meshes are drawn under every lighting mode and take
  point-light shadows in it. The mesh comment no longer says meshes share the
  terrain's vertex format, which gained a uv in ABI 1.7. Comments only; no
  layout or signature changes.

## 0.4.0

The browser (WebGL 2 through Emscripten), a seasonal sun, textures, picking
and texture updates. Every ABI addition is compatible: `STRATA_ABI_VERSION`
stays 1 and `STRATA_ABI_MINOR` is 8.

- ABI 1.8, for [Kindling](https://github.com/Preponderous-Software/kindling)
  (a first-person cozy restoration game): grime cleaned patch by patch,
  knowing what is under the crosshair, and mouse-look. All three are
  compatible additions; every ABI 1.x host keeps working.
  - `strata_update_texture_rgba8` replaces a rectangle of an existing
    texture (same texel conventions as creation; the mip chain is rebuilt for
    `STRATA_TEXTURE_MIPMAPS` textures). New `GpuDevice::updateTexture` in the
    GL 4.5 and GLES 3.0 / WebGL 2 devices; `Engine::updateTextureRgba8`.
  - `StrataRayHit` (`STRATA_STRUCT_RAY_HIT`, 36 bytes) and
    `strata_raycast_meshes`: the nearest static-mesh triangle along a ray,
    through each mesh's model matrix, both faces counting. Meshes now keep a
    CPU copy of their positions and indices for this (12 bytes per vertex
    plus 4 per index). GL-free maths in `src/render/ray_pick.cpp`, with unit
    tests; `Engine::raycastMeshes`.
  - `strata_set_relative_mouse_mode`: on the SDL3 window, hides and captures
    the cursor and reports motion as `dx`/`dy` only (pointer lock in a
    browser); `STRATA_ERROR_UNSUPPORTED` on headless and host-context
    surfaces. `Engine::setRelativeMouseMode`.
  - C# mirror and P/Invokes in `Strata.Interop`, with layout tests.
  - New golden `tex_update_grime`, and two scene directives:
    `texture_update` (applied between the two frames `strata-golden` draws)
    and `expect_ray` (fails the scene unless the raycast hits the named mesh).

- The WebGL 2 / GLES device starts on contexts with fewer than 16 fragment
  texture units. Its scratch unit (where textures are bound while created)
  was fixed at 15, so a phone browser reporting 13 failed with "the GLES
  device needs 16 fragment texture units". The scratch unit is now the
  device's last unit, and 9 units (Strata's 8 plus scratch) are required.
- The USD and save modules build and pass their tests on Windows (MSVC).
  `modules/save` gains `fs_win32.cpp` (MoveFileExW with write-through,
  FlushFileBuffers, LockFileEx; UTF-8 paths converted to UTF-16), selected
  instead of `fs_posix.cpp` on Windows. The `--crash` suite (fork, setrlimit,
  SIGKILL) stays POSIX-only and reports itself skipped on Windows. CI builds a
  Windows OpenUSD prebuilt once (`key.sh windows`,
  `build-openusd-windows.sh`) and publishes it as a release asset beside the
  Linux one.
- Strata runs in the browser (WebGL 2). A second `GpuDevice` backend,
  OpenGL ES 3.0 (`src/rhi/gles3_device.cpp`), draws every pass: the GL 4.5
  shaders are rewritten to GLSL ES 3.00 when pipelines are created, cube map
  arrays become one cube map per shadowed light, base vertex/instance fold
  into attribute offsets, and depth clamp uses `EXT_depth_clamp` or a shader
  fallback. The C ABI is unchanged (no new functions; ABI stays 1.7). Desktop
  builds still default to OpenGL 4.5 and its goldens are unchanged.
- Emscripten builds (`emcmake cmake ...`, emsdk 6.0.11 in CI): SDL3's
  Emscripten driver for the canvas and input, `libstrata.a` (engine + SDL3 in
  one archive), C++ exceptions compiled as `-fwasm-exceptions` by default
  (`STRATA_WASM_EXCEPTIONS`), and `strata-golden` as a web page. See
  [docs/WEB.md](docs/WEB.md), including notes for .NET `browser-wasm` hosts.
- `examples/village-day`: the L2 village through a day, from the C ABI only;
  an SDL3 window natively, a canvas in the browser. README animation of it
  running in headless Chromium (`tools/make_web_media.py`).
- The desktop library can run the GLES device too: `STRATA_GL_API=gles3`
  selects it on an OpenGL ES 3.0 context (EGL or SDL3), and
  `STRATA_GLES_NO_DEPTH_CLAMP=1` forces the depth clamp fallback. CI draws
  the desktop goldens through it on llvmpipe (0 pixels over ΔE 4 on all 22).
- CI job `build-web`: builds with Emscripten, runs the unit tests under Node,
  checks `libstrata.a` defines the C ABI, and draws every golden scene in
  headless Chromium (Playwright 1.61.1, SwiftShader) against new
  `web-swiftshader.png` goldens, with and without `EXT_depth_clamp`, and
  against the desktop goldens at the default tolerance. Releases gain a
  `strata-<version>-wasm32-emscripten.tar.gz` asset.
- glad is regenerated with OpenGL ES 3.0 merged into `glad/gl.h`.
  `GpuDevice` gains `createIndexBuffer` (WebGL fixes a buffer's kind at its
  first binding).

- Seasonal sun (ABI 1.6): `StrataSolarPosition`, `strata_solar_position`
  (the sun's direction, elevation, azimuth, declination, hour angle and
  equation of time for a UTC moment, latitude and longitude, from NOAA's solar
  position equations) and `strata_set_sun_direction`, which places the
  `STRATA_LIGHTING_SUN` sun directly instead of by `time_of_day` and latitude.
  The existing time-of-day sun is unchanged and stays the default.
- Scene files take `sun date <YYYY-MM-DD> <HH:MM> <utc_offset> <lat> <lon>`.
  New goldens `sun_june_noon`, `sun_december_noon` and
  `sun_december_afternoon`.
- Textures and textured, transformable meshes (ABI 1.7):
  `strata_create_texture_rgba8` (RGBA8, optional mip chain with trilinear
  filtering, wrap or clamp per axis) and `strata_destroy_texture`;
  `StrataTexturedMesh` and `strata_add_textured_mesh` (a static mesh with
  uvs, a texture that multiplies its colour, and `STRATA_MESH_UNLIT` for
  emissive surfaces that ignore lights and fog and cast no shadow); and
  `strata_set_mesh_transform`, a per-mesh model matrix (normals through its
  inverse transpose) applied in the opaque and shadow passes, so a planet
  spins about a tilted axis with one call a frame and no re-upload.
- `GpuDevice` textures gain mip chains and repeat wrapping. Static meshes
  now have their own pipelines (a uv per vertex, a model matrix in uniform
  binding 3, the texture on unit 4); untextured meshes sample a white texel
  and draw exactly as before.
- Scene files take `texture`, `sphere_mesh`, `uvs`, `mesh_texture`,
  `mesh_unlit` and `mesh_transform`. New goldens `tex_globe_sun` and
  `tex_space_planets`.

## 0.3.0

Static meshes, overlays and space lighting, and the simulation module. Every
ABI addition is compatible: `STRATA_ABI_VERSION` stays 1 and
`STRATA_ABI_MINOR` is 5.

- Static meshes (ABI 1.4): `StrataMesh`, `strata_add_mesh`,
  `strata_remove_mesh` and `strata_clear_meshes`. Up to 256 indexed triangle
  meshes, already in world space, with a linear RGB colour per vertex or per
  mesh and host or engine-computed (area-weighted) normals. They share the
  terrain's vertex format and pipelines, so they are drawn under both lighting
  modes and cast and receive sun and point-light shadows. For geometry the
  primitives and the terrain tile cannot express, such as extruded footprints
  and ribbons; a narrow precursor to RFC 0020 §9's cooked meshes and
  materials, not milestone M1.
- Scene files take `mesh`, `vertices`, `vcolors` and `triangles` lines.
  `tools/gen_mesh_scene.py` writes the static-mesh goldens' world.
- Overlays (ABI 1.5): `StrataLineVertex`, `StrataPoint` and `StrataText`
  with `strata_submit_lines`, `strata_submit_points` and
  `strata_submit_text`. Unlit, alpha-blended lines and round points
  (fixed pixel size, true world size, or both; solid or a soft additive
  glow), depth-tested against the scene, and screen-space text in the
  public-domain font8x8 bitmap font, drawn in new `overlay` and `text`
  passes after the sky.
- `STRATA_LIGHTING_SPACE` (ABI 1.5): point lights over a flat ambient, with
  no sun, moon, fog or sky, for scenes lit by a light inside them.
- `GpuDevice`: line topology, alpha and additive blending, `drawArrays`, and
  `R8` textures with initial data.
- Scene files take `lighting space`, `line`, `circle`, `point` and `text`
  lines. New goldens `o1_space_system` and `o1_overlays_sun`.
- `modules/sim` (`strata::sim`, C++ only, `STRATA_WITH_SIM`, on by default;
  not in the C ABI and no GL): a seeded PCG32 `Rng`, a `Registry` with a fixed
  iteration order, `Field2D`/`Mask2D` with mass-conserving diffusion and
  decay, a `FixedStep` clock, a `StateHasher` fingerprint and colormaps.
- Optional OpenUSD modules behind `STRATA_WITH_USD` (off by default):
  `modules/usd` (the flat world and USD sync points) and `modules/save`
  (content-addressed, integrity-checked saves). CI fetches a prebuilt OpenUSD
  keyed by its pin.
- A simulation module, `modules/sim` (`strata::sim`, C++ only, on by default
  with `STRATA_WITH_SIM`): a seeded PCG32 `Rng`, a `Registry<Components...>`
  with a deterministic iteration order, `Field2D`/`Mask2D` scalar fields with
  mass-conserving diffusion and decay, a `FixedStep` clock, a `StateHasher`
  fingerprint and field colormaps for terrain-tile heatmaps. No GL, no new
  dependencies, no C ABI change. Tested by `strata-sim-tests`.

## 0.2.0

Lighting milestones L3–L4 and terrain milestone T1 from RFC 0020. Every ABI
addition is compatible: `STRATA_ABI_VERSION` stays 1 and the new
`STRATA_ABI_MINOR` is 3.

- Point lights (milestone L3, ABI 1.1): `StrataPointLight` and
  `strata_set_point_lights`, up to 32 unshadowed lights with a range-windowed
  falloff in sun lighting. `strata_abi_minor()` and `STRATA_ABI_MINOR`
  report compatible additions; `STRATA_ABI_VERSION` stays 1.
- Shadowed point lights (milestone L4, ABI 1.2):
  `STRATA_POINT_LIGHT_CAST_SHADOWS` gives up to four point lights cube shadow
  maps (one cube-map array, 512² faces, distance/range depth, nine-tap
  filtering), drawn in a new `point_shadow` pass.
- A terrain tile (milestone T1, ABI 1.3): `StrataTerrainTile` and
  `strata_set_terrain`, one static heightmapped tile with per-sample colour,
  drawn under both lighting modes and casting and receiving sun and
  point-light shadows.
- Scene files take `light point` lines, with an optional `shadow`, and
  `terrain`, `heights` and `colors` lines. `tools/gen_terrain_scene.py`
  writes the terrain goldens' world.

## 0.1.0

The skeleton milestone and lighting milestones L1–L2 from RFC 0020.

- A versioned C ABI (`strata.h`, ABI 1) with run-time struct layout queries,
  and a C++ API (`strata.hpp`).
- Surfaces: an SDL3 window, an EGL surfaceless headless surface, and the host's
  current GL context.
- `GpuDevice`, a thin interface with an OpenGL 4.5 core (DSA) backend.
- Beyond Nations' four primitives, instanced, with BN's exact legacy lighting.
- A sun and moon driven by time of day, four stabilised cascaded shadow maps,
  hemisphere ambient, fog and an analytic sky.
- `strata-golden` and `strata-imgcmp`, with ΔE-based golden-image comparison.
- A C# P/Invoke binding, ABI layout tests, and a C# harness that draws BN-shaped
  structs.
