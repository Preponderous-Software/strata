# Architecture

Strata follows RFC 0020 (*Shared C++ 3D Engine*). This document describes what
is built now. Where the RFC plans more, that is called out as **later**.

```text
  C++ game ──> strata.hpp (strata::Engine)         C# game ──> strata.h (C ABI, versioned)
                     │                                             │  (capi.cpp: a thin shim)
                     └──────────────────────┬──────────────────────┘
                                            v
  platform/            rhi/                 render/                     image/
  Surface: SDL3        GpuDevice: GL 4.5    Renderer + fixed pass list  PNG I/O, Delta E
  window, EGL          DSA, or GLES 3.0     primitives, sun, cascades   comparison
  headless, host ctx   (WebGL 2)
```

## Layers

| Directory | What it owns | Touches GL? |
|---|---|---|
| `include/strata/` | The public C ABI (`strata.h`) and C++ API (`strata.hpp`) | no |
| `src/capi.cpp` | The C shim: argument checks, exception to status, thread-local error text, the struct layout tables | no |
| `src/engine.cpp` | `strata::Engine`: creates the surface, loads GL with glad, owns the device and the renderer | only to load it |
| `src/platform/` | `Surface` and its three implementations: `SdlSurface`, `EglSurface`, `HostSurface` | context creation only |
| `src/rhi/` | `GpuDevice`, the interface the passes draw through; its GL 4.5 DSA backend and its GLES 3.0 / WebGL 2 backend, with the GLSL 4.50 to GLSL ES 3.00 rewrite (see [docs/WEB.md](docs/WEB.md)) | **yes, only here** |
| `src/render/` | Primitive meshes, sun and sky model, cascade maths, point and spot lights and their clusters, terrain and static meshes, ray picking, depth readback, overlays, pass list, `Renderer` | no: draws through `GpuDevice` |
| `src/image/` | PNG reading and writing (stb), golden-image comparison | no |
| `src/core/` | Errors, the log sink, the JSON lines the drive channel speaks, and `drive/`: the event queue, frame clock and drive channel as a core (`Drive`) with two ports, `HarnessLink` (Unix socket) and `MonotonicClock` (steady clock), and a composition root that connects from `STRATA_DRIVE` (see [src/core/drive/README.md](src/core/drive/README.md) and [docs/DRIVE.md](docs/DRIVE.md)) | no |
| `tools/` | `strata-golden` (a core that checks and blesses scenes, with ports for scenes, rendering, goldens, artifacts and the report; see [tools/strata-golden/README.md](tools/strata-golden/README.md)), `strata-imgcmp`, the scene-file parser | no |
| `bindings/` | `csharp/Strata.Interop` (P/Invoke) and `python/strata` (ctypes): declarations of the C ABI, each checked against the library's layout tables | no |
| `web/kit/` | The shell around a scene embedded in a web page: a header-only C++ host, page and loading scripts, a build script and smoke tests (see [docs/WEB.md](docs/WEB.md#the-web-kit)). It draws through the C ABI | context creation only |
| `modules/blobsave/` | The small games' binary save container (magic, version, length, payload, SHA-256) with an atomic save slot. C++ only (`strata::blobsave`), no dependencies | no |
| `modules/gltf/` | A glTF 2.0 loader that feeds an engine through the C ABI, plus `strata-gltf-view` (see [docs/GLTF.md](docs/GLTF.md)) | no |
| `modules/usd/`, `modules/save/` | The optional OpenUSD scene and save modules, built only with `STRATA_WITH_USD` | no |
| `modules/sim/` | Deterministic simulation building blocks: seeded RNG, entity-component registry, 2D fields with diffusion, fixed-step clock, state hash, colormaps, value noise and fbm. C++ only (`strata::sim`), not in the C ABI | no |

`render/` never calls GL directly. Everything goes through `GpuDevice`, which
is how the GLES 3.0 backend (WebGL 2 in a browser) draws the same passes as the
GL 4.5 one. The desktop uses GL 4.5 unless `STRATA_GL_API=gles3` is set;
Emscripten builds always use GLES 3.0.

## The C ABI

- **Versioned.** `STRATA_ABI_VERSION` (the major version) is 1. A host passes
  the version it was built against in `StrataEngineDesc.abi_version`, and also
  passes `struct_size`. `strata_create` refuses a mismatch with
  `STRATA_ERROR_ABI_MISMATCH`. Compatible additions (a new function, a new
  struct with its own id, a new enum or flag value) bump `STRATA_ABI_MINOR`
  instead, so every ABI 1 host keeps working. A host that uses an addition
  checks `strata_abi_minor()` at run time; `strata.h` names the minor each
  addition arrived in (1.1: point lights; 1.2: point-light shadows; 1.3: a
  terrain tile; 1.4: static meshes; 1.5: unlit overlays and space lighting;
  1.6: a sun placed by date, time and place; 1.7: textures and textured,
  transformable meshes; 1.8: texture sub-region updates, mesh ray picking and
  relative mouse mode; 1.9: depth readback; 1.10: nearest-texel texture
  filtering; 1.11: translucent meshes, overlays on top of the scene and
  filled screen rectangles; 1.12: injected events, a shared frame clock and
  the drive channel, see [docs/DRIVE.md](docs/DRIVE.md); 1.13: wide lines;
  1.14: world-to-screen projection and world-anchored text; 1.15: per-vertex
  RGBA mesh colours; 1.16: ambient and sun levels; 1.17: window fullscreen;
  1.18: a host context whose GL state is not kept, `STRATA_FLAG_NO_HOST_STATE`;
  1.19: hidden meshes and engine-made flat normals; 1.20: mesh materials,
  spot lights, an orthographic camera and a tonemapped sRGB output; 1.21:
  clustered light culling; 1.22: instanced meshes; 1.23: `shadow_distance` 0
  fits the shadows to the view; 1.24: the overlay draw order; 1.25: world
  text that terrain and meshes hide, `STRATA_TEXT_DEPTH_TEST`; 1.26: a host's
  framebuffer and depth convention; 1.27: screen-space post effects; 1.28: the
  renderer without shaders; 1.29 to 1.31: its scene kept, lit and placed by the
  host's chip).
- **Layouts are checkable.** `strata_struct_size(id)` and
  `strata_struct_field_offset(id, field)` report every boundary struct. The C++
  unit tests `static_assert` the layouts. The C# tests
  (`tests/csharp/Strata.Interop.Tests`) assert `Unsafe.SizeOf` and
  `Marshal.OffsetOf` against them, and the Python binding compares every
  ctypes struct with them each time it loads a library. A field added on one
  side therefore fails a test; it cannot silently corrupt the other side.
- **`StrataRenderItem` is Beyond Nations' `RenderItem`.** It is 44 bytes: an
  `int32` kind, a `float[3]` position, a `float[3]` scale and a `float[4]`
  colour. The primitive kind values match BN's `PrimitiveKind`. A BN snapshot
  list crosses as a raw pointer, with zero copies on the C# side.
- **No exceptions cross the boundary.** Every entry point returns a
  `StrataStatus`. `strata_last_error()` gives thread-local text for the last
  failure.
- **Main thread only.** The engine never calls the host back, apart from the
  optional log sink.
- **Coarse calls.** A frame is `begin_frame`, one or more
  `submit_primitives`, `end_frame` and `present`. The cost of crossing is per
  call, not per item.

## Surfaces

| Surface | Context from | Draws into | Used by |
|---|---|---|---|
| `STRATA_SURFACE_WINDOW` | SDL3 (`SDL_GL_CreateContext`, 4.5 core; GLES 3.0 / WebGL 2 under Emscripten) | the window's back buffer (the canvas in a browser) | games; CI's Xvfb check; the browser demo |
| `STRATA_SURFACE_HEADLESS` | EGL. Display: `EGL_MESA_platform_surfaceless`, else `EGL_EXT_platform_device`, else default; no surface | an offscreen RGBA8 + depth target | golden images, CI |
| `STRATA_SURFACE_HOST_CONTEXT` | whatever is current; GL loaded through the host's `get_proc_address` | framebuffer 0, or the host framebuffer object given to `strata_set_host_target` (ABI 1.26) | Beyond Nations phase B1 (inside Silk.NET's window) |

On platforms without EGL (Windows, macOS, browsers), a headless request falls
back to a hidden SDL3 window. Natively that window only carries the GL
context: the engine still draws into the same offscreen RGBA8 + depth target
at exactly the requested size, `strata_resize` sets that size, no platform
events are reported (only injected ones), and `strata_present` does nothing,
so a headless engine behaves the same with or without EGL. In a browser the
hidden window's canvas is drawn directly, as before.

A host-context engine records the GL state it is about to change: program,
VAO, framebuffers, viewport, depth/cull/blend/scissor/offset/clamp enables,
masks, texture bindings on units 0–4 (2D, 2D array and cube-map array; on
GLES, units 0–7 and cube maps) and uniform-buffer bindings on slots 0–3. It
restores them
after each frame and readback, so the host's own renderers (ImGui, labels)
keep working.

## The frame

A **fixed, ordered pass list**, not a frame graph (`src/render/pass_list.cpp`).
Each pass declares what it reads and writes. `validatePassOrder` checks at
start-up that every read has an earlier writer. With `STRATA_LOG_DEBUG=1` set,
the list is logged:

```text
shadow:   instances, terrain, meshes, camera, lighting -> shadow_map
point_shadow: instances, terrain, meshes, point_lights -> point_shadow_maps
opaque:   instances, terrain, meshes, camera, lighting, point_lights, shadow_map, point_shadow_maps -> color, depth
sky:      camera, lighting, depth -> color
translucent: meshes, camera, lighting, point_lights, shadow_map, point_shadow_maps, depth -> color
overlay:  lines, points, camera, depth -> color
text:     rects, text -> color
readback: color -> pixels
```

`strata_read_depth_f32` (ABI 1.9) is not a frame pass: it runs on demand
after a frame, like `readback`, and is described under
[Depth readback](#depth-readback-abi-19).

**Later** passes slot into this list: depth pre-pass and UI. The tonemap is
not a pass: it runs at the end of each lit colour pass's shader (see
[Colour space](#colour-space)).

**Instances.** `submit_primitives` partitions items by kind as they arrive. At
`end_frame` the four ranges go into one instance buffer, back to back. The
vertex shader reads `StrataRenderItem` fields in place (offsets 4, 16 and 28),
so the engine never builds model matrices. Each kind is then one
`glDrawElementsInstancedBaseVertexBaseInstance` from a shared vertex and index
buffer. A frame of primitives is at most four draws per pass. Items with an
out-of-range kind are skipped and counted in `items_rejected`.

**Primitives.** `src/render/primitive_mesh.cpp` is a line-for-line port of BN's
`PrimitiveMesh.cs`. It keeps BN's tessellation (sphere and capsule 16 × 24,
cylinder 24), its vertex order and winding, and Unity's dimensions (cylinder
and capsule 2 units tall).

## Colour space

The lighting maths treats every colour a host passes in as linear: render
items, terrain, meshes, lights, overlays and text. Texels are used as stored,
with no sRGB decode. No pass encodes its output either. Every fragment shader
writes its result into the colour target unencoded, and Strata neither
enables nor disables `GL_FRAMEBUFFER_SRGB` (on a host context the host's own
setting applies). A display, a browser canvas, `strata_read_pixels_rgba8`
and a golden PNG all hold those bytes, and they are viewed as sRGB.

What a host sees:

- **Unlit draws** (lines, solid points, text, rects, untextured
  `STRATA_MESH_UNLIT` meshes) reach the screen exactly as passed when opaque.
  An sRGB colour from a design tool, passed in unchanged, looks as picked.
  Partial alpha and antialiased edges blend with what is beneath in the same
  unencoded values, `STRATA_POINT_SOFT` glows are added to it (additive
  blending), and a texture multiplies the colour by its texels.
- **Lit surfaces** multiply that value by the light. Their mid-tones come out
  darker and more saturated than a linear pipeline with an sRGB output encode
  would show them.
- **Decoding an sRGB colour to linear** before passing it in makes every colour
  darker still, because nothing encodes it again.
- **A host context with `GL_FRAMEBUFFER_SRGB` enabled** on an sRGB-capable
  framebuffer gets the GL encode on top of all this, so none of the points
  above hold for it.

An output encode would change every golden image, so it cannot be the
default. **Opt-in output (ABI 1.20).** `strata_set_color_output` adds, at the
end of every lit colour pass (primitives, terrain, meshes lit, unlit and
translucent, and the sky), exposure, then a Reinhard or ACES filmic tonemap,
then an sRGB encode. WebGL 2 has no `FRAMEBUFFER_SRGB` toggle, so it is done
in the shaders (`strataOutput`, after the Frame block, reading `uOutput`).
With the defaults (flags 0, exposure 1) the function returns its input
before doing anything, so every 1.19 golden is drawn bit for bit. Under the
encode the sky and fog colours, tuned for unencoded output, are decoded
first, so the sky keeps its look. Overlays are never touched: their colours
are UI colours a host passes as it wants them seen. Translucent meshes blend
in output space, which is an approximation once a tonemap is on.
`STRATA_TEXTURE_SRGB` (`GL_SRGB8_ALPHA8`) lets a linear pipeline sample sRGB
images.

## Lighting

### `STRATA_LIGHTING_LEGACY`

This is BN's `PrimitiveRenderer` model, term for term: `light = ambient + (1 −
ambient) · max(n · −dir, 0)`, with no shadows and no fog. The vertex maths is
also BN's (normal divided by the squared scale; `projection · view · world`).
It exists so the native renderer can be compared image-for-image with BN's own
renderer. The C# harness reproduces the C++ golden with zero differing pixels.

### `STRATA_LIGHTING_SUN` (L1–L2)

- **The game owns time.** The host passes `time_of_day` ∈ [0,1) and a latitude,
  and Strata only evaluates them (`src/render/sun.cpp`). World axes are +Y up,
  +X east and +Z south. The sun follows an equinox path: it rises due east at
  0.25, is highest at 0.5 and sets due west at 0.75.
- **Seasonal sun (ABI 1.6).** `strata_solar_position` turns a moment (Unix
  seconds, UTC) and a latitude and longitude into the sun's direction,
  elevation, azimuth, declination, hour angle and equation of time with NOAA's
  solar position equations (after Meeus; geometric, no refraction). It needs no
  engine and agrees with pyephem to about a minute of arc. The host passes the
  direction to `strata_set_sun_direction`, which replaces `time_of_day` and
  latitude for the sun, moon, sky, ambient and shadows until it is cleared with
  NULL. The engine keeps no calendar or clock of its own: the game still owns
  time, and a host whose map is turned rotates the vector about +Y itself.
- **Key light.** By day it is the sun: warm when low, white when high. At night
  it is a dim, bluish **moon** that casts **no shadows**. Shadow strength fades
  in from a sun elevation of about 2° to 7°, so the sun casts no long,
  flickering shadows at the horizon.
- **Cascaded shadow maps** (`src/render/cascades.cpp`):
  - 1–4 cascades in one `GL_TEXTURE_2D_ARRAY` of `DEPTH_COMPONENT32F`, with
    2048² per cascade by default.
  - Practical split scheme: λ = 0.6, from the near plane to `shadow_distance`.
    `shadow_distance` 0 (ABI 1.23) is replaced each frame by the deepest
    view-space corner of the terrain, visible lit mesh (through its instances)
    and primitive bounding boxes, rounded up to a 2^(1/4) step, within
    [2 × near, far] (`fitShadowDistance`, `Renderer::sceneBounds`).
  - Each cascade fits a **bounding sphere** of its frustum slice, so its size
    is constant as the camera turns. The radius is quantised to 1/16 unit.
  - The centre is snapped to whole shadow texels in a light space that rotates
    only with the light, so shadows do not shimmer as the camera moves.
  - Slope-scaled depth bias (`glPolygonOffset`), a normal offset of 1.5 texels,
    depth clamp in the shadow pass, and 3×3 hardware PCF
    (`sampler2DArrayShadow`).
  - Each cascade blends into the next across its last 10%. The last cascade
    fades out to unshadowed.
  - The bias is in shadow texels, so it grows with the cascade. A texel is
    `2 × radius / shadow_map_size`, and a cascade's radius follows
    `shadow_distance` (capped at the far plane), not the scene. With one
    1024² cascade out to the default 150, a texel is about a third of a unit
    and the 1.5-texel normal offset is about half a unit: objects smaller
    than that cast no visible shadow. A scene a few units across should set
    `shadow_distance` to a few times its size (the web kit's
    `shadowDistanceMin`, default 40, is the floor it applies), which brings
    the texel down to a centimetre or so. There is no separate bias control.
- **Ambient and sky.** Hemisphere ambient (sky colour above, ground colour
  below), distance fog to the horizon colour, and an analytic sky gradient with
  a sun disc and glow (`STRATA_CLEAR_SKY`). Sky, ambient, fog and light colour
  all come from the same time-of-day curve.
- **Light levels (ABI 1.16).** `strata_set_ambient` and
  `strata_set_sun_intensity` adjust the evaluated curve for hosts
  (`applyLightLevels` in `src/render/sun.cpp`): the hemisphere ambient becomes
  `ambient · tint + lift`, and the key light, sun or moon, is multiplied by
  the intensity and tint. Its direction, its shadows, the sky, the fog and
  point lights stay as they were. Both settings stay across
  `strata_set_lighting`, and the defaults draw exactly what they drew without
  them. `STRATA_LIGHTING_LEGACY` ignores both.
- **Low sun (golden hour).** With the default levels, a sun a few degrees
  above the horizon draws a dark frame. The curve in `evaluateSkyForSun` and
  the sun fragment shader (`colour · (ambient + light · n·l · shadow)`) give
  these values for flat, unshadowed, upward-facing ground, before fog:

  | Sun elevation | Key light (RGB) | n·l | Sky ambient (RGB) | Ground receives |
  |---|---|---|---|---|
  | 2° | 0.48, 0.24, 0.13 | 0.03 | 0.22, 0.21, 0.26 | about 0.23 × its colour |
  | 5° | 1.06, 0.58, 0.33 | 0.09 | 0.25, 0.27, 0.33 | about 0.35 × its colour |
  | 30° | 1.10, 1.06, 0.99 | 0.50 | 0.34, 0.40, 0.50 | about 0.9 × its colour |

  The key light is near full strength by 5°, but it reaches flat ground at a
  grazing angle, so `n·l` is only the sine of the elevation. The ambient is
  still in its twilight blend. A camera looking toward the sun mostly sees
  slopes that face away from it, which get the ambient alone. No pass encodes
  its output (see Colour space; issue #48), so these low values are written
  as they are and look darker still. To brighten low-sun stills, raise the
  levels while the sun is low. Then put them back as it climbs
  (`strata_set_sun_intensity(engine, 1, NULL)`,
  `strata_set_ambient(engine, NULL, NULL)`), because both settings stay
  across `strata_set_lighting`. Issue #99 reports these values, found by
  trial in a map viewer for dawn and dusk: sun intensity 2.3 with tint
  (1.0, 0.8, 0.6), and ambient tint (1.5, 1.3, 1.3) with lift
  (0.035, 0.03, 0.045). They are a starting point, not values Strata has
  tuned or tested. Issue #99 also tracks whether to change the defaults near
  the horizon or add a helper that picks levels from the elevation.
- **L1** is the same path with `cascade_count = 1`.

### `STRATA_LIGHTING_SPACE` (ABI 1.5)

The sun fragment shader with the key light switched off: no sun or moon, no
cascades, no fog and no sky, and a flat ambient term from `legacy_ambient`.
Only point lights light the scene. It is for scenes whose light source sits
in them, such as a star at the centre of a planetary system: a point light at
the star with a range far beyond the scene gives near-constant intensity and
the correct per-fragment direction to every body. Point-light shadows still
work. `strata_set_ambient` (ABI 1.16) applies to the flat ambient too;
`strata_set_sun_intensity` has no key light to scale here and is ignored.

### Point lights (L3)

- `strata_set_point_lights` replaces the scene's point lights with a copy of
  up to 32 `StrataPointLight`s (position, range, linear colour, intensity).
  They persist until the next call. Every light is validated before any is
  replaced.
- They shade `STRATA_LIGHTING_SUN` and `STRATA_LIGHTING_SPACE` scenes, in the
  opaque pass: Lambert diffuse, added to the key light and ambient, before
  fog. Legacy lighting is untouched, so it stays pixel-identical with Beyond
  Nations' renderer.
- Falloff, with x = distance / range: `intensity · w² / (1 + 16x²)`, where
  `w = clamp(1 − x⁴, 0, 1)` (`src/render/lights.cpp`, mirrored in the shader).
  The shape depends only on x, so a pool of light looks the same at any world
  scale; it reaches exactly zero at the range.
- The lights live in a 1 KiB uniform block (binding 2), so a frame with lights
  costs no extra draws.

### Shadowed point lights (L4)

- A light with `STRATA_POINT_LIGHT_CAST_SHADOWS` in its flags renders the
  scene into a cube shadow map every frame. At most four lights may carry the
  flag; `strata_set_point_lights` rejects a fifth.
- All cubes live in one `GL_TEXTURE_CUBE_MAP_ARRAY` of `DEPTH_COMPONENT32F`,
  512² per face. Face i of light slot s is layer `6s + i`. The faces use GL's
  cube conventions (`cubeFaceViewProjections` in `src/render/lights.cpp`): a
  90° perspective from the light out to its range.
- The `point_shadow` pass writes **distance / range** from the fragment shader
  rather than projected depth, so a lookup is one direction and one distance
  compare (`samplerCubeArrayShadow`). Polygon offset does not apply to written
  depth, so the bias is in the lookup instead. The world position is pushed
  along the normal by one texel, growing to four as the light grazes the
  surface, and the compared distance is pulled in by 1.5 texels.
- Nine taps around the lookup direction, about 1.5 texels apart, with hardware
  depth comparison, soften the edge.
- Shadow-casting lights cost six extra passes each, every frame, and each pass
  draws every primitive.

### Spot lights (ABI 1.20)

- `strata_set_spot_lights` keeps a second list (at most 32) beside the point
  lights, in the same uniform block (binding 2): position and range, colour
  times intensity with the shadow slot in `w`, direction with cos(outer) in
  `w`, and cos(inner). The shader adds each spot light after the point
  lights with the same falloff times the cone factor t², t running linearly
  in the cosine from the outer edge to the inner one (`spotConeFactor` in
  `src/render/lights.cpp` is the same formula for the unit tests).
- A shadowed spot light takes a cube slot after the point lights' and is
  rendered exactly like a shadowed point light (all six faces; a cone fits
  in fewer, which is a possible saving). The four-slot cap counts both lists.
- Cost: every lit fragment loops over every point and spot light set, so 64
  lights cost about twice what 32 did. A host with more lamps than that keeps
  the nearest ones (the web kit's tiers already pick point lights by
  priority), or turns on clustered culling (below).

### Clustered light culling (ABI 1.21)

`strata_set_light_culling(engine, STRATA_LIGHT_CULLING_CLUSTERED)` lifts both
lists to `STRATA_MAX_CLUSTERED_LIGHTS` (4096) each. Each lit frame,
`src/render/clusters.cpp` cuts the view frustum into 16 × 9 screen tiles ×
24 depth slices (exponential in perspective, even for an orthographic
camera), lists in every cluster the lights whose sphere of range touches its
bounding box (at most `STRATA_MAX_LIGHTS_PER_CLUSTER`, 256), and packs lights,
per-cluster headers and lists into one RGBA32F texture on unit 10 (a ring of
three, so the upload never waits on a frame in flight). `pointLights()` in
the lit shader branches on `uClusterGrid.w`: off, it runs the 1.20 loops
untouched; on, it finds its cluster from `gl_FragCoord` and `vViewDepth` and
evaluates only that list. Point lights are encoded as spot lights whose cone
covers every direction, so one loop serves both. Culling off is the default
and draws every earlier golden bit for bit. See
[docs/LIGHTING.md](docs/LIGHTING.md) for the design, limits and timings.

### Orthographic cameras (ABI 1.20)

`strata_camera_ortho` builds one, and any projection with column-major
elements 3, 7 and 11 zero and 15 one is treated as orthographic
(`orthographicExtents` in `src/render/cascades.cpp`). Its cascade slices are
boxes the view volume's width and height, so each cascade's bounding sphere
is the box's half-diagonal around the slice's middle (`orthoSliceBoundingSphere`),
centred on the view volume's own centre. Splits still run from the near
plane to the shadow distance along the view axis. The sky shader derives a
view direction per pixel from the inverse view-projection; under an
orthographic camera that direction is the same everywhere, so the sky is one
colour.

## The shader-free renderer (ABI 1.28)

The engine talks to `render::IRenderer`, above `GpuDevice`: `Renderer` is the
OpenGL one and `render/simple/` draws on the processor, for machines with no
shaders (the first is a 10 MHz computer with 256 colours). The simple renderer
is split so that it also builds alone:

- `fill.*`: the indexed picture, the 5x5x5 cube with a 4x4 dot pattern, and
  convex spans filled a 32-bit word at a time;
- `core.*`, `shapes.cpp`, `shadows.cpp`: the frame, with no exceptions, RTTI,
  doubles or per-frame heap use;
- `adapter.*`: the core as an `IRenderer` (full build);
- `capi.cpp`: the whole C ABI over the core (`STRATA_SIMPLE_ONLY` build).

It has no depth buffer. It draws the sky (one colour a row), the low flat boxes
(the ground) by top then distance, the sun's shadows projected onto them, then
everything else in a topological order found from the primitives' boxes. What
is buried below the ground is cut off. Boxes that run through each other can be
ordered imperfectly. Its goldens are `tests/golden/<scene>/simple.png`,
checked by the unit tests.

A `STRATA_SIMPLE_ONLY` build compiles `capi_common.cpp`, `struct_layout.cpp`,
`render/sun.cpp`, `render/frustum.cpp`, `render/scene_math.cpp` and
`render/simple/{fill,core,shapes,shadows,capi}.cpp` with `include/`, `src/`
and glm.

## Terrain (T1)

- `strata_set_terrain` takes one `StrataTerrainTile`: an origin, a cell size,
  a `samples_x` × `samples_z` grid of heights (2..1025 per side, x fastest)
  and either a linear RGB colour per sample or one colour for the tile. The
  engine validates it, builds a mesh (`src/render/terrain_mesh.cpp`) and
  copies it into GPU buffers. The host's arrays are not kept. NULL removes
  the tile. On an invalid tile the old one stays.
- Mesh: one vertex per sample (position, normal and colour, 36 bytes) and two
  counter-clockwise triangles per cell. Normals come from central differences,
  one-sided at the edges.
- The tile is part of the `terrain` frame input. It is drawn after the
  primitives in the opaque pass, with its own vertex shader feeding the same
  legacy or sun fragment shader. It is also drawn into every sun cascade and
  every point-light cube face, so it casts shadows and receives them, both
  from itself and from primitives.
- **Later (T2–T4):** several tiles, streaming, LOD and texture splatting.

## Static meshes (ABI 1.4)

- `strata_add_mesh` takes one `StrataMesh`: world-space positions, optional
  normals, optional linear RGB colour per vertex (else one colour for the
  mesh) and 32-bit triangle indices. The engine validates it, builds the
  mesh vertex format (the terrain's position, normal and colour plus a uv
  since ABI 1.7; `src/render/static_mesh.cpp`) and copies it into
  GPU buffers; the host's arrays are not kept. It returns an id (never 0, not
  reused); `strata_remove_mesh(id)` and `strata_clear_meshes` free them. At
  most `STRATA_MAX_MESHES` (256) at once, each up to 2^24 vertices.
- Without host normals the engine sums each triangle's unnormalised face
  normal into its three vertices (area weighting) and normalises. Flat
  shading is had by not sharing vertices between faces, or (ABI 1.19) with
  `STRATA_MESH_FLAT_NORMALS` and no normals: the engine then gives every
  triangle three vertices of its own carrying its face normal, so the GPU
  copy holds one vertex per index, and a degenerate triangle gets "up" and
  draws nothing instead of being refused. The CPU picking copy keeps the
  mesh as given. A host-made zero-length normal is refused with the first
  triangle that uses its vertex named in the message.
- **Hiding (ABI 1.19).** `strata_set_mesh_visible(id, 0)` keeps a mesh's
  buffers, model matrix and id but leaves it out of the opaque, translucent,
  cascade and cube-shadow passes and out of `strata_raycast_meshes`; showing
  it again uploads nothing. A host swapping between several large versions of
  one mesh (seasons of a terrain) hides all but one.
- **Instancing (ABI 1.22).** `strata_add_instanced_mesh` uploads one mesh
  (as `strata_add_textured_mesh` takes it, translucency refused) and a
  per-instance vertex buffer with room for `max_instances`
  `StrataMeshInstance` (a column-major 4 x 4 and an RGBA tint, 80 bytes, the
  GPU layout, so `strata_set_mesh_instances` is one validated `memcpy`-style
  upload). Its pipelines read the matrix as four `vec4` attributes (locations
  7-10, divisor 1) and the tint at 11, in the opaque, cascade and cube-shadow
  passes: one `drawElementsInstanced` per pass per instanced mesh, which
  WebGL 2 and GLES 3.0 have natively (no base instance is needed). A copy is
  placed at the mesh's model matrix times its own; normals go through the
  cofactor of the instance's 3 x 3 (the inverse transpose up to a positive
  scale, signed for mirrored copies) and then the mesh's normal matrix, and
  the fragment shaders normalise. The tint multiplies the vertex colour.
  Visibility, transform and removal act on the whole mesh; it counts as one
  of the 256 meshes. `strata_raycast_meshes` skips instanced meshes (there is
  no instance field in `StrataRayHit`), and there is no per-instance culling.
- Meshes are the `meshes` frame input. They are drawn right after the terrain
  with their own pipelines, one draw call each: in the opaque pass (back
  faces culled, so triangles wind counter-clockwise seen from outside), and
  into every sun cascade and point-light cube face with culling off, so open
  surfaces such as ribbons still cast.
- **Textures and transforms (ABI 1.7).** `strata_create_texture_rgba8`
  uploads an RGBA8 image (optionally with a mip chain, wrapping or clamping
  per axis); `strata_add_textured_mesh` adds a mesh with uvs and a texture id.
  The mesh fragment shaders are the terrain's lit shaders with `vColor`
  replaced by the vertex colour times the texture (unit 4); untextured meshes
  sample a 1 x 1 white texel, so they draw exactly as in 1.4. Texels are used
  as stored, like every other Strata colour (there is no sRGB decode and no
  output transform; see [Colour space](#colour-space)). Every mesh has a
  model matrix (identity until `strata_set_mesh_transform`), sent with the
  inverse transpose of its 3 x 3 in a per-mesh range of uniform binding 3
  and applied in the opaque, cascade and cube-shadow passes. `STRATA_MESH_UNLIT` meshes are drawn last in the
  opaque pass as colour times texture, with no lights or fog, and are left
  out of every shadow pass, so a star's surface can sit around a point light.
- **Nearest filtering (ABI 1.10).** `STRATA_TEXTURE_NEAREST` sets
  `TextureDesc::nearest`, which both devices already had for the overlay
  font: `GL_NEAREST` magnification, and `GL_NEAREST` (or, with mip maps,
  `GL_NEAREST_MIPMAP_LINEAR`) minification. A field of cells drawn as one
  small texture then keeps hard cell edges at any size, with no CPU upscale.
- **Texture updates (ABI 1.8).** `strata_update_texture_rgba8` replaces a
  rectangle of an existing texture through `GpuDevice::updateTexture`
  (`glTextureSubImage2D` on GL 4.5, `glTexSubImage2D` on the GLES device's
  scratch unit) and rebuilds the mip chain of a mipmapped texture, so a game
  can clean grime patch by patch without re-creating the texture.
- **Picking (ABI 1.8).** `strata_raycast_meshes` returns the nearest
  triangle of any static mesh along a world-space ray. GPU buffers cannot be
  read back cheaply, so each mesh also keeps a CPU copy of its model-space
  positions and indices (12 bytes per vertex and 4 per index, beside the
  GPU's 44 and 4) and a model-space bounding box. The ray is taken into
  model space with the inverse of the affine model matrix (which keeps the
  ray parameter, so distances stay world distances), tested against the box,
  then against every triangle with Möller–Trumbore, both faces counting. The
  normal goes back through the inverse transpose and is turned to face the
  ray's origin. The maths is GL-free (`src/render/ray_pick.cpp`) and
  unit-tested; it is a linear scan, with no BVH yet.
- **Translucent meshes (ABI 1.11).** `STRATA_MESH_TRANSLUCENT` meshes are
  left out of the opaque and shadow passes and drawn in a `translucent` pass
  after the sky: alpha blended, depth-tested against the opaque scene without
  writing depth, both faces drawn, back to front by the distance from the eye
  to each mesh's world-space bounding-box centre (exact for separate
  objects, approximate where they interpenetrate; there is no per-fragment
  order-independent transparency). Their alpha is `color[3]` times the
  texel's alpha, carried in a `vec4` added to the per-mesh uniform range. Lit
  ones use the opaque pass's fragment shaders, so they receive sun and
  point-light shadows; unlit ones are colour times texture. They cast no
  shadows and are absent from `strata_read_depth_f32`.
- **RGBA vertex colours (ABI 1.15).** `STRATA_MESH_COLORS_RGBA`, a
  `StrataTexturedMesh` flag, makes the build read `mesh.colors` as RGBA
  quadruples instead of RGB triples. The alpha is validated and dropped: a
  mesh's alpha is still `color[3]`, and the vertex format stays the same.
- **Materials (ABI 1.20).** `strata_set_mesh_material` stores a
  `StrataMaterial` per mesh; its numbers go into two more `vec4`s of the
  per-mesh uniform range (cutoff, normal scale, two-sided, normal map bound;
  emission times strength, emissive texture bound), and its textures are
  bound to units 8 and 9 (white when absent). Mesh pipelines became variants
  made on first use and cached by (pass, shading, two-sided, cutout). The
  lit variants are the terrain's fragment shaders with the albedo, the
  material normal (`strataMeshNormal`: back faces of two-sided meshes turn
  their normal to the viewer, then the normal map in a cotangent frame from
  `dFdx`/`dFdy` of the world position and uv) and the emission (added before
  fog) spliced in by `withAlbedo`. Only the cutout variants contain
  `discard`, so ordinary meshes keep early depth testing. Cutout meshes have
  their own shadow pipelines that carry uvs and discard the same texels, in
  both the cascades and the cube maps. With the default material every
  existing golden is drawn bit for bit.
- Still to come from RFC 0020 §9: cooked meshes, instancing, LOD and skinning.

## Overlays (ABI 1.5)

Unlit lines, points and screen text, for orbits, markers, labels and debug
drawing. They are frame inputs like primitives (submitted between
`begin_frame` and `end_frame`, copied, never retained) and are drawn by
`src/render/overlay.cpp` in two passes after the sky:

- **overlay** draws lines (`GL_LINES`, one pixel wide) and then points, alpha
  blended, depth-tested (`LEQUAL`) against the opaque scene without writing
  depth, with depth clamp on so nothing is cut by the far plane. A point is a
  camera-facing quad built in the vertex shader from `gl_VertexID` (six
  vertices per instance, no vertex buffer). Its diameter is
  `max(size_pixels, world_diameter · P₁₁ · height / 2w)`, so it can be a fixed
  marker, a true-size disc, or a true-size disc with a minimum size. Solid
  points get a one-pixel antialiased edge; `STRATA_POINT_SOFT` points are a
  quadratic glow blended additively after them.
- **On top (ABI 1.11).** Lines submitted with `strata_submit_lines_ex` and
  `STRATA_LINES_ON_TOP`, and points with `STRATA_POINT_ON_TOP`, go into
  separate lists drawn after the depth-tested ones in the same pass, with the
  depth test off, so an arc behind a hill still shows.
- **Wide lines (ABI 1.13).** `strata_submit_wide_lines` takes
  `StrataWideLineVertex` pairs (a line vertex with `width_pixels` and
  `world_width`). `GL_LINES` stays one pixel wide, and WebGL 2 caps
  `lineWidth` at 1, so each segment is an instanced, camera-facing quad built
  in the vertex shader from `gl_VertexID`, two vertex records per instance.
  An end behind the eye (clip `w` below 10⁻³) is first moved along the
  segment to just in front of it. The width at each end is
  `max(width_pixels, world_width · P₁₁ · height / 2w)`, as for a point, and
  is interpolated along the segment. The quad is one pixel wider all round
  (and half its width longer for a round cap); the fragment shader measures
  `gl_FragCoord` against the two window-space ends, passed `flat`, so the
  edge is antialiased over one pixel, `STRATA_LINES_ROUND_CAPS` gives a
  capsule, and the colour is mixed by the same parameter. They go into four
  lists (square or round, depth-tested or on top), drawn after the one-pixel
  lines of the same kind. One-pixel lines are untouched: the same pipeline,
  the same draw.
- **Rectangles (ABI 1.11).** `strata_submit_rects` adds filled, alpha-blended
  screen rectangles, drawn in the text pass as one instanced draw before the
  glyphs, so a panel backs the text drawn over it.
- **Overlay order (ABI 1.24).** `strata_set_overlay_order` with
  `STRATA_OVERLAY_ORDER_SUBMISSION` records each submission as a run (a
  range of rectangles or of glyphs) and draws the runs in submission order
  instead, so a rectangle submitted after text covers it. World labels stay
  underneath both. The default draws exactly the two draws of before.
- **World labels (ABI 1.14).** `strata_submit_world_text` keeps a copy of
  each text and its world anchor. In the text pass, after the rectangles,
  each anchor is projected with the frame's camera and drawable size
  (`projectPoint`, the same function behind `strata_project_point`); a label
  whose anchor is behind the camera is dropped, and the rest are laid out at
  the anchor's pixel plus the text's offset and drawn before the frame's
  screen text, so a HUD stays on top. No depth test, as for screen text,
  unless the label has `STRATA_TEXT_DEPTH_TEST` (ABI 1.25): then `Renderer::
  anchorOccluded` casts one ray from the eye (or, for an orthographic camera,
  from the eye plane along the view axis) to the anchor, stopping 0.5% short
  of it, against the terrain tile (`terrainBlocksSegment`: a march over the
  kept heights, a half cell a step) and every visible, non-translucent mesh
  (`raycastMesh`), and drops the label if anything is hit. It is a CPU test of
  the anchor, so it needs no depth read-back (a window or host framebuffer has
  no depth texture to sample, and WebGL 2 cannot sample the bound one), and a
  label is drawn whole or not at all. Primitives do not occlude.
- **text** draws every glyph as an instanced quad with no depth test. The font
  is font8x8 (public domain, `third_party/font8x8`): printable ASCII in an
  8-pixel cell, uploaded once as a 760 × 8 `R8` texture and read with
  `texelFetch`, so whole-number scales stay sharp. Layout is monospaced and
  happens on the CPU (`layoutText`): a UTF-8 sequence shows as one `?`, `\n`
  starts a new line, and `STRATA_TEXT_SHADOW` adds a black copy one font pixel
  down and right.

`GpuDevice` gained what this needed: a pipeline topology (triangles or lines),
blend modes (alpha, additive), non-indexed instanced draws, and `R8` textures
with initial data and nearest filtering. A host context gets its blend state
and texture unit 3 back after each frame.

## Depth readback (ABI 1.9)

`strata_read_depth_f32` returns the last frame's depth as one float per
pixel: the distance along the camera's view axis in world units, or +infinity
where nothing was drawn. It exists for hosts that render labelled data, such
as depth maps for a synthetic dataset.

- **Headless only.** It reads the offscreen target's `DEPTH_COMPONENT32F`
  attachment, which headless surfaces have (EGL, and natively the hidden SDL
  window that stands in where there is no EGL). A window, a host context, and
  a browser's headless request (a hidden canvas) return
  `STRATA_ERROR_UNSUPPORTED`.
- **Same path on both devices.** GLES 3.0 and WebGL 2 cannot `glReadPixels`
  a depth attachment, so a fullscreen `depth_pack` draw samples the depth
  texture with `texelFetch` (the attachment is created with nearest filtering,
  which GLES needs for a float texture to be complete) and writes each
  float's 32 bits into an RGBA8 texel, low byte in red. The RGBA8 target is
  read back as usual and the bits reassembled, so the depth is exact.
- **Linearised on the CPU** (`src/render/depth_readback.cpp`, GL-free and
  unit-tested) with the projection the frame was drawn with: NDC z = 2d - 1,
  taken back through the projection's z and w rows. That inverts whatever
  the GPU did, so it is correct for either depth convention and for
  orthographic projections. The cleared value (d = 1) reads as +infinity.
- **What writes depth.** Primitives, the terrain tile and static meshes,
  unlit ones included. The sky and overlays never write depth, so they read
  as whatever is behind them.

## Optional modules

Engine modules live under `modules/<name>/` and link `strata_static`. The
light ones (`modules/sim`, `modules/blobsave` and, on desktop, `modules/gltf`)
are built by default and have `STRATA_WITH_SIM`, `STRATA_WITH_BLOBSAVE` and
`STRATA_WITH_GLTF` options to turn them off. The one that pulls in a heavy
dependency is **off by default**: `STRATA_WITH_USD` builds `modules/usd` and
`modules/save` when they exist, and jobs that leave it off never fetch or
build OpenUSD.

## Threading and errors

The API is main-thread only, and the GL context lives on that thread.
Internally, C++ code throws `strata::Error(status, message)`. The C shim
catches it and returns the status. The C++ API lets it propagate.
