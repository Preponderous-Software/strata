// C# view of Strata's C ABI (include/strata/strata.h, ABI version 1.16).
// Copyright (c) 2026 Daniel McCoy Stephenson. MIT licence; see LICENSE.
using System;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;

namespace Strata.Interop {

    public static class StrataAbi {
        public const uint Version = 1;
        /// <summary>The minor version these declarations cover (strata_abi_minor). 1.1 added point lights, 1.2 their shadows, 1.3 a terrain tile, 1.4 static meshes, 1.5 overlays and space lighting, 1.6 a sun placed by date, time and place, 1.7 textures and textured, transformable meshes, 1.8 texture sub-region updates, mesh ray picking and relative mouse mode, 1.9 depth readback, 1.10 nearest-texel texture filtering, 1.11 translucent meshes, overlays on top of the scene and filled screen rectangles, 1.12 injected events, a shared frame clock and the drive channel, 1.13 wide lines, 1.14 world-to-screen projection and world-anchored text, 1.15 per-vertex RGBA mesh colours, 1.16 ambient and sun levels, 1.17 window fullscreen, 1.18 a host context whose GL state is not kept, 1.19 hidden meshes and engine-made flat normals, 1.20 mesh materials (alpha cutout, emission, normal maps, two-sided faces), sRGB textures, spot lights, an orthographic camera and a tonemapped sRGB output, 1.21 clustered light culling for many lights and its stats, 1.22 instanced meshes, 1.23 shadow_distance 0 fits the shadows to the view, 1.24 the overlay draw order, 1.25 occluded world text, 1.26 a host framebuffer and depth convention and a terrain near clip ring, 1.27 screen-space post effects, 1.28 the shader-free renderer and its indexed picture.</summary>
        public const uint Minor = 30;

        public const int SurfaceWindow = 0, SurfaceHeadless = 1, SurfaceHostContext = 2;
        public const uint FlagVsync = 1u << 0, FlagDebugContext = 1u << 1, FlagHiddenWindow = 1u << 2, FlagGpuTiming = 1u << 3,
            FlagNoHostState = 1u << 4,  // ABI 1.18
            FlagSimpleRenderer = 1u << 5,  // ABI 1.28
            FlagSimpleNight = 1u << 6;  // ABI 1.30
        /// <summary>ABI 1.28: strata_supports.</summary>
        public const int FeaturePrimitives = 0, FeatureSunShadows = 1, FeatureSkyAndFog = 2, FeatureTerrain = 3, FeatureMeshes = 4,
            FeatureTextures = 5, FeatureLocalLights = 6, FeatureOverlays = 7, FeaturePostEffects = 8, FeatureDepthReadback = 9,
            FeatureIndexedPicture = 10, FeatureCount = 11;
        public const int LightingLegacy = 0, LightingSun = 1;
        public const int LightingSpace = 2;  // ABI 1.5
        public const uint ClearColor = 1u << 0, ClearDepth = 1u << 1, ClearSky = 1u << 2;

        public const int StructRenderItem = 0, StructEngineDesc = 1, StructCamera = 2, StructLighting = 3,
            StructFrameDesc = 4, StructFrameStats = 5, StructEvent = 6,
            StructPointLight = 7,  // ABI 1.1
            StructTerrainTile = 8, // ABI 1.3
            StructMesh = 9,        // ABI 1.4
            StructLineVertex = 10, StructPoint = 11, StructText = 12,  // ABI 1.5
            StructSolarPosition = 13,  // ABI 1.6
            StructTexturedMesh = 14,   // ABI 1.7
            StructRayHit = 15,         // ABI 1.8
            StructRect = 16,           // ABI 1.11
            StructWideLineVertex = 17, // ABI 1.13
            StructMaterial = 18,       // ABI 1.20
            StructSpotLight = 19,      // ABI 1.20
            StructLightStats = 20,     // ABI 1.21
            StructMeshInstance = 21,   // ABI 1.22
            StructPostFx = 22;         // ABI 1.27
        public const uint TextureMipmaps = 0x1u, TextureClampU = 0x2u, TextureClampV = 0x4u;  // ABI 1.7
        public const uint TextureNearest = 0x8u;  // ABI 1.10
        public const uint PostFxBloom = 0x1u, PostFxSsao = 0x2u, PostFxVignette = 0x4u;  // ABI 1.27
        public const uint MeshUnlit = 0x1u;  // ABI 1.7
        public const uint MeshTranslucent = 0x2u;  // ABI 1.11
        public const uint MeshColorsRgba = 0x4u;  // ABI 1.15
        public const uint MeshFlatNormals = 0x8u;  // ABI 1.19
        public const uint TextureSrgb = 0x10u;  // ABI 1.20
        public const uint MaterialDoubleSided = 0x1u;  // ABI 1.20
        public const int MaxSpotLights = 32;  // ABI 1.20
        public const uint SpotLightCastShadows = 0x1u;  // ABI 1.20
        public const uint OutputSrgb = 0x1u, OutputTonemapReinhard = 0x2u, OutputTonemapAces = 0x4u;  // ABI 1.20
        public const int LightCullingNone = 0, LightCullingClustered = 1;  // ABI 1.21
        public const int MaxClusteredLights = 4096, MaxLightsPerCluster = 256;  // ABI 1.21
        public const int OverlayOrderRectsFirst = 0, OverlayOrderSubmission = 1;  // ABI 1.24

        public const int MaxPointLights = 32;  // ABI 1.1
        public const uint PointLightCastShadows = 0x1u;  // ABI 1.2
        public const int MaxShadowedPointLights = 4;     // ABI 1.2
        public const int MaxMeshes = 256;                // ABI 1.4
        public const int MaxMeshVertices = 16777216;     // ABI 1.4
        public const int MaxMeshInstances = 1048576;     // ABI 1.22
        public const float ShadowDistanceFit = 0f;       // ABI 1.23: StrataLighting.shadow_distance 0
        public const int MaxTextures = 256;              // ABI 1.7
        public const int MaxTextureSize = 8192;          // ABI 1.7, largest width or height

        public const uint PointSoft = 0x1u;   // ABI 1.5
        public const uint PointOnTop = 0x2u;  // ABI 1.11
        public const uint LinesOnTop = 0x1u;  // ABI 1.11, strata_submit_lines_ex
        public const uint LinesRoundCaps = 0x2u;  // ABI 1.13, strata_submit_wide_lines only
        public const uint TextShadow = 0x1u;  // ABI 1.5
        public const uint TextDepthTest = 0x2u;  // ABI 1.25, world text only
        public const int DepthGl = 0, DepthZeroOne = 1, DepthReversedZ = 2;  // ABI 1.26

        public const int Ok = 0;
    }

    /// <summary>StrataRenderItem: 44 bytes, the layout of Beyond Nations' RenderItem.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataRenderItem {
        public int kind;
        public fixed float position[3];
        public fixed float scale[3];
        public fixed float color[4];
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct StrataEngineDesc {
        public uint struct_size;
        public uint abi_version;
        public int surface;
        public int width;
        public int height;
        public uint flags;
        public IntPtr title;                 // const char*, UTF-8
        public IntPtr get_proc_address;      // StrataGetProcAddressFn
        public IntPtr get_proc_address_user;
    }

    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataCamera {
        public fixed float view[16];
        public fixed float projection[16];
        public fixed float eye[3];
        public float near_plane;
        public float far_plane;
    }

    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataLighting {
        public int mode;
        public fixed float legacy_direction[3];
        public float legacy_ambient;
        public float time_of_day;
        public float latitude_degrees;
        public int cascade_count;
        public int shadow_map_size;
        public float shadow_distance;
        public float split_lambda;
        public int fog;
    }

    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataFrameDesc {
        public uint clear_flags;
        public fixed float clear_color[4];
    }

    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataFrameStats {
        public int draw_calls;
        public int instances;
        public fixed int instances_per_kind[4];
        public int items_rejected;
        public int shadow_cascades;
        public float cpu_ms_shadow;
        public float cpu_ms_opaque;
        public float cpu_ms_sky;
        public float cpu_ms_frame;
        public float gpu_finish_ms;
    }

    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataEvent {
        public int type;
        public int scancode;
        public int modifiers;
        public int repeat;
        public int button;
        public int width;
        public int height;
        public float x, y;
        public float dx, dy;
        public fixed byte text[32];
    }

    /// <summary>StrataPointLight (ABI 1.1): 36 bytes.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataPointLight {
        public fixed float position[3];
        public float range;
        public fixed float color[3];
        public float intensity;
        public uint flags;
    }

    /// <summary>StrataTerrainTile (ABI 1.3): 56 bytes on 64-bit. The arrays are copied during strata_set_terrain.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataTerrainTile {
        public fixed float origin[3];
        public float cell_size;
        public int samples_x;
        public int samples_z;
        public float* heights;   // samples_x * samples_z, x fastest
        public float* colors;    // null, or 3 floats per sample
        public fixed float color[4];
    }

    /// <summary>StrataMesh (ABI 1.4): 56 bytes on 64-bit. The arrays are copied during strata_add_mesh.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataMesh {
        public float* positions;  // vertex_count xyz, world space
        public float* normals;    // null (computed), or vertex_count xyz
        public float* colors;     // null (use color), or vertex_count linear RGB
        public uint* indices;     // index_count; counter-clockwise seen from outside
        public int vertex_count;
        public int index_count;
        public fixed float color[4];
    }

    /// <summary>StrataLineVertex (ABI 1.5): 28 bytes; pairs make segments.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataLineVertex {
        public fixed float position[3];
        public fixed float color[4];
    }

    /// <summary>StrataPoint (ABI 1.5): 40 bytes.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataPoint {
        public fixed float position[3];
        public float size_pixels;
        public float world_diameter;
        public fixed float color[4];
        public uint flags;
    }

    /// <summary>StrataText (ABI 1.5): 40 bytes on 64-bit. utf8 is copied during strata_submit_text.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataText {
        public float x, y;
        public float pixel_size;
        public uint flags;
        public fixed float color[4];
        public byte* utf8;  // NUL-terminated UTF-8
    }

    /// <summary>StrataSolarPosition (ABI 1.6): 32 bytes. to_sun is in Strata's world frame (+X east, +Y up, +Z south).</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataSolarPosition {
        public fixed float to_sun[3];
        public float elevation_degrees;
        public float azimuth_degrees;
        public float declination_degrees;
        public float hour_angle_degrees;
        public float equation_of_time_minutes;
    }

    /// <summary>StrataTexturedMesh (ABI 1.7): 72 bytes on 64-bit.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataTexturedMesh {
        public StrataMesh mesh;
        public float* uvs;  // null or vertex_count (u, v) pairs
        public uint texture;
        public uint flags;
    }

    /// <summary>StrataRayHit (ABI 1.8): 36 bytes. mesh_id 0 means nothing was hit.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataRayHit {
        public uint mesh_id;
        public int triangle;         // index in the mesh's index list / 3, or -1
        public float distance;       // along the normalised direction
        public fixed float point[3];  // world space
        public fixed float normal[3]; // unit, world space, facing the ray's origin
    }

    /// <summary>StrataRect (ABI 1.11): 32 bytes. A filled screen rectangle in pixels from the top left.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataRect {
        public float x, y;
        public float width, height;
        public fixed float color[4];
    }

    /// <summary>StrataWideLineVertex (ABI 1.13): 36 bytes. One end of a wide line segment.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataWideLineVertex {
        public fixed float position[3];
        public fixed float color[4];
        public float width_pixels;  // >= 0: smallest width on screen, pixels
        public float world_width;   // >= 0: width in world units
    }

    /// <summary>StrataMaterial (ABI 1.20): 36 bytes. All zero is the default material.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataMaterial {
        public float alpha_cutoff;        // 0 (off) or (0, 1]
        public fixed float emissive[3];   // linear RGB, >= 0
        public float emissive_strength;   // >= 0
        public uint emissive_texture;     // 0 or a texture id
        public uint normal_texture;       // 0 or a texture id (tangent-space normal map)
        public float normal_scale;        // 1 as stored
        public uint flags;                // MaterialDoubleSided
    }

    /// <summary>StrataSpotLight (ABI 1.20): 56 bytes.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataSpotLight {
        public fixed float position[3];
        public float range;
        public fixed float direction[3];
        public float intensity;
        public fixed float color[3];
        public float inner_cone_degrees;
        public float outer_cone_degrees;
        public uint flags;
    }

    /// <summary>StrataLightStats (ABI 1.21): 40 bytes, the light culling of the last frame.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public struct StrataLightStats {
        public int mode;
        public int point_lights;
        public int spot_lights;
        public int lights_in_view;
        public int clusters;
        public int clusters_lit;
        public int light_references;
        public int max_lights_per_cluster;
        public int clusters_overflowed;
        public float cpu_ms_culling;
    }

    /// <summary>StrataPostFx (ABI 1.27): 32 bytes, the screen-space post effects.</summary>
    [StructLayout(LayoutKind.Sequential)]
    public struct StrataPostFx {
        public uint flags;
        public float bloom_threshold;
        public float bloom_intensity;
        public float bloom_radius;
        public float ssao_radius;
        public float ssao_strength;
        public float vignette_strength;
        public float vignette_radius;
    }

    /// <summary>StrataMeshInstance (ABI 1.22): 80 bytes. One copy of an instanced mesh: a column-major model matrix (applied before the mesh's own) and a linear RGB tint multiplying its colours (alpha ignored).</summary>
    [StructLayout(LayoutKind.Sequential)]
    public unsafe struct StrataMeshInstance {
        public fixed float model[16];
        public fixed float tint[4];
    }

    public static unsafe class StrataNative {
        public const string Library = "strata";

        /// <summary>
        /// Loads libstrata from a directory rather than the default probing
        /// path. Call before the first P/Invoke.
        /// </summary>
        public static void UseLibraryDirectory(string directory) {
            NativeLibrary.SetDllImportResolver(typeof(StrataNative).Assembly, (name, assembly, path) => {
                // libstrata, and the glTF module's library beside it (StrataGltfNative).
                string stem = name == Library ? "strata" : name == StrataGltfNative.Library ? "strata_gltf" : null;
                if (stem == null) return IntPtr.Zero;
                string file = OperatingSystem.IsWindows() ? stem + ".dll"
                    : OperatingSystem.IsMacOS() ? "lib" + stem + ".dylib" : "lib" + stem + ".so";
                return NativeLibrary.Load(Path.Combine(directory, file));
            });
        }

        [DllImport(Library)] public static extern uint strata_abi_version();
        [DllImport(Library)] public static extern IntPtr strata_version_string();
        /// <summary>ABI 1.1. Absent from 1.0 libraries (EntryPointNotFoundException means minor 0).</summary>
        [DllImport(Library)] public static extern uint strata_abi_minor();
        [DllImport(Library)] public static extern int strata_struct_size(int structId);
        [DllImport(Library)] public static extern int strata_struct_field_offset(int structId, int fieldId);
        [DllImport(Library)] public static extern IntPtr strata_last_error();
        /// <summary>Short text for a status ("invalid argument"); never null. Read it with Marshal.PtrToStringUTF8.</summary>
        [DllImport(Library)] public static extern IntPtr strata_status_string(int status);

        /// <summary>
        /// StrataLogFn. level: 0 debug, 1 info, 2 warning, 3 error. message is
        /// UTF-8, valid only during the call (Marshal.PtrToStringUTF8).
        /// </summary>
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        public delegate void StrataLogFn(int level, IntPtr message, IntPtr user);

        // The delegate installed by strata_set_log_callback. The library holds
        // only a function pointer to it, so it must stay referenced here, or the
        // GC could collect it while native code still calls it.
        private static StrataLogFn logCallback;

        [DllImport(Library, EntryPoint = "strata_set_log_callback")]
        private static extern void strata_set_log_callback_native(StrataLogFn fn, IntPtr user);

        /// <summary>
        /// Optional log sink, process-wide; null restores the default (stderr).
        /// Called on the thread that logs, which is always the engine's thread.
        /// The delegate is kept referenced until it is replaced, so a lambda can
        /// be passed directly.
        /// </summary>
        public static void strata_set_log_callback(StrataLogFn fn, IntPtr user) {
            strata_set_log_callback_native(fn, user);
            logCallback = fn;  // after the call, so the old delegate lives until the library stops using it
        }

        /// <summary>The delegate strata_set_log_callback installed, or null.</summary>
        public static StrataLogFn InstalledLogCallback => logCallback;
        [DllImport(Library)] public static extern int strata_create(StrataEngineDesc* desc, IntPtr* engine);
        [DllImport(Library)] public static extern void strata_destroy(IntPtr engine);
        [DllImport(Library)] public static extern IntPtr strata_gpu_description(IntPtr engine);
        [DllImport(Library)] public static extern int strata_poll_event(IntPtr engine, StrataEvent* evt);
        /// <summary>ABI 1.12. Queues a copy of the event for strata_poll_event, on any surface.</summary>
        [DllImport(Library)] public static extern int strata_push_event(IntPtr engine, StrataEvent* evt);
        /// <summary>ABI 1.12. Seconds to advance this frame: measured, or the step a stepped driver granted.</summary>
        [DllImport(Library)] public static extern int strata_frame_seconds(IntPtr engine, double* seconds);
        /// <summary>ABI 1.12. 1 if a harness drove this engine (STRATA_DRIVE), else 0.</summary>
        [DllImport(Library)] public static extern int strata_is_driven(IntPtr engine);
        [DllImport(Library)] public static extern int strata_get_drawable_size(IntPtr engine, int* width, int* height);
        [DllImport(Library)] public static extern int strata_resize(IntPtr engine, int width, int height);
        [DllImport(Library)] public static extern int strata_set_camera(IntPtr engine, StrataCamera* camera);
        /// <summary>Fills *camera with a right-handed look-at view and an OpenGL (depth -1..1) perspective projection. Needs no engine.</summary>
        [DllImport(Library)] public static extern int strata_camera_look_at(float* eye, float* target, float* up, float fovYDegrees, float aspect, float nearPlane, float farPlane, StrataCamera* camera);
        /// <summary>ABI 1.20. The same view with an orthographic projection halfHeight tall above the view axis.</summary>
        [DllImport(Library)] public static extern int strata_camera_ortho(float* eye, float* target, float* up, float halfHeight, float aspect, float nearPlane, float farPlane, StrataCamera* camera);
        [DllImport(Library)] public static extern int strata_lighting_defaults(int mode, StrataLighting* lighting);
        [DllImport(Library)] public static extern int strata_set_lighting(IntPtr engine, StrataLighting* lighting);
        /// <summary>ABI 1.6. Seconds since 1970-01-01 UTC; degrees, north and east positive. Needs no engine.</summary>
        [DllImport(Library)] public static extern int strata_solar_position(double unixSecondsUtc, double latitudeDegrees, double longitudeDegrees, StrataSolarPosition* position);
        /// <summary>ABI 1.6. toSun points at three floats; null goes back to the lighting's time of day and latitude.</summary>
        [DllImport(Library)] public static extern int strata_set_sun_direction(IntPtr engine, float* toSun);
        /// <summary>ABI 1.16. tint and lift point at three floats each; null is 1, 1, 1 and 0, 0, 0.</summary>
        [DllImport(Library)] public static extern int strata_set_ambient(IntPtr engine, float* tint, float* lift);
        /// <summary>ABI 1.16. tint points at three floats; null is 1, 1, 1. (1, null) is the default.</summary>
        [DllImport(Library)] public static extern int strata_set_sun_intensity(IntPtr engine, float intensity, float* tint);
        /// <summary>ABI 1.1.</summary>
        [DllImport(Library)] public static extern int strata_set_point_lights(IntPtr engine, StrataPointLight* lights, int count);
        /// <summary>ABI 1.20. Replaces the spot lights; at most MaxSpotLights, and shadow casters of both lists together at most MaxShadowedPointLights.</summary>
        [DllImport(Library)] public static extern int strata_set_spot_lights(IntPtr engine, StrataSpotLight* lights, int count);
        /// <summary>ABI 1.20. Output* flags (at most one tonemap) and an exposure in (0, 64]; 0 and 1 are the default.</summary>
        [DllImport(Library)] public static extern int strata_set_color_output(IntPtr engine, uint flags, float exposure);
        /// <summary>ABI 1.21. LightCullingNone (the default, at most 32 lights a list) or LightCullingClustered (up to MaxClusteredLights a list); back to None with more lights set is STRATA_ERROR_INVALID_STATE.</summary>
        [DllImport(Library)] public static extern int strata_set_light_culling(IntPtr engine, int mode);
        /// <summary>ABI 1.24. OverlayOrderRectsFirst (the default: every rectangle, then the text) or OverlayOrderSubmission (rectangles and screen text in the order submitted).</summary>
        [DllImport(Library)] public static extern int strata_set_overlay_order(IntPtr engine, int order);
        /// <summary>ABI 1.26, host-context surfaces only. Draw into GL framebuffer object framebuffer (0: the default one) of width x height pixels (both 0 keeps the size); depthConvention is DepthGl (0), DepthZeroOne (1) or DepthReversedZ (2).</summary>
        [DllImport(Library)] public static extern int strata_set_host_target(IntPtr engine, uint framebuffer, int width, int height, int depthConvention);
        /// <summary>ABI 1.26. Terrain closer than radius world units to the eye (horizontally, y up) is not drawn; 0 draws it all.</summary>
        [DllImport(Library)] public static extern int strata_set_near_clip_ring(IntPtr engine, float radius);
        /// <summary>ABI 1.27. Bloom, SSAO and vignette (PostFx* flags); null or flags 0 turns them all off.</summary>
        [DllImport(Library)] public static extern int strata_set_post_fx(IntPtr engine, StrataPostFx* fx);
        /// <summary>ABI 1.28. 1 if the engine's renderer has the Feature*, else 0.</summary>
        [DllImport(Library)] public static extern int strata_supports(IntPtr engine, int feature);
        /// <summary>ABI 1.28, shader-free renderer only. Draw the indexed picture into the host's memory (4-byte aligned); null goes back to the engine's.</summary>
        [DllImport(Library)] public static extern int strata_set_indexed_target(IntPtr engine, byte* pixels, int capacityBytes, int strideBytes);
        /// <summary>ABI 1.28, shader-free renderer only. output is a cdecl void(void* user, const StrataScreenTriangle* list, int count) that draws every frame's triangles; zero goes back to the picture.</summary>
        [DllImport(Library)] public static extern int strata_set_triangle_output(IntPtr engine, IntPtr output, void* user);
        /// <summary>ABI 1.29, shader-free renderer only. output points to a StrataSceneOutput laid out as in strata.h, for a host whose chip keeps the scene; null goes back to the indexed picture.</summary>
        [DllImport(Library)] public static extern int strata_set_scene_output(IntPtr engine, IntPtr output);
        /// <summary>ABI 1.31, shader-free renderer only. Non-zero: the host's chip also places objects and lights their faces, as laid out in strata.h.</summary>
        [DllImport(Library)] public static extern int strata_set_scene_placement(IntPtr engine, int enabled);
        /// <summary>ABI 1.31. run is a cdecl void(job, void* arg, int count, void* user) that does the job for [0, count), perhaps on two threads; zero runs everything on the caller.</summary>
        [DllImport(Library)] public static extern void strata_set_parallel(IntPtr run, void* user);
        /// <summary>ABI 1.28. The last frame's one-byte-a-dot picture.</summary>
        [DllImport(Library)] public static extern int strata_get_indexed_picture(IntPtr engine, byte** pixels, int* width, int* height, int* strideBytes);
        /// <summary>ABI 1.28. 256 RGB triples; capacityBytes at least 768.</summary>
        [DllImport(Library)] public static extern int strata_get_indexed_palette(IntPtr engine, byte* rgb, int capacityBytes);
        /// <summary>ABI 1.28. Polygons, spans, word stores and byte stores of the last frame (4 values).</summary>
        [DllImport(Library)] public static extern int strata_get_raster_counts(IntPtr engine, uint* counts);
        /// <summary>ABI 1.21. The light culling's numbers for the most recent end_frame.</summary>
        [DllImport(Library)] public static extern int strata_get_light_stats(IntPtr engine, StrataLightStats* stats);
        /// <summary>ABI 1.3. tile null removes the terrain.</summary>
        [DllImport(Library)] public static extern int strata_set_terrain(IntPtr engine, StrataTerrainTile* tile);
        /// <summary>ABI 1.4. Writes the new mesh's id (never 0).</summary>
        [DllImport(Library)] public static extern int strata_add_mesh(IntPtr engine, StrataMesh* mesh, uint* id);
        /// <summary>ABI 1.4.</summary>
        [DllImport(Library)] public static extern int strata_remove_mesh(IntPtr engine, uint id);
        /// <summary>ABI 1.4.</summary>
        [DllImport(Library)] public static extern int strata_clear_meshes(IntPtr engine);
        /// <summary>ABI 1.7. rgba is width * height * 4 bytes, top row first. Writes the texture's id (never 0).</summary>
        [DllImport(Library)] public static extern int strata_create_texture_rgba8(IntPtr engine, int width, int height, byte* rgba, uint flags, uint* id);
        /// <summary>ABI 1.7.</summary>
        [DllImport(Library)] public static extern int strata_destroy_texture(IntPtr engine, uint id);
        /// <summary>ABI 1.7. Writes the new mesh's id (never 0).</summary>
        [DllImport(Library)] public static extern int strata_add_textured_mesh(IntPtr engine, StrataTexturedMesh* mesh, uint* id);
        /// <summary>ABI 1.7. model points at 16 floats, column-major; null restores the identity.</summary>
        [DllImport(Library)] public static extern int strata_set_mesh_transform(IntPtr engine, uint id, float* model);
        /// <summary>ABI 1.19. 0 hides the mesh (no pass draws it and picking skips it, its buffers kept), non-zero shows it again.</summary>
        [DllImport(Library)] public static extern int strata_set_mesh_visible(IntPtr engine, uint id, int visible);
        /// <summary>ABI 1.20. A mesh's material (copied); null restores the default.</summary>
        [DllImport(Library)] public static extern int strata_set_mesh_material(IntPtr engine, uint id, StrataMaterial* material);
        /// <summary>ABI 1.22. One mesh drawn once per instance, with room for maxInstances (1..MaxMeshInstances); starts with none. MeshTranslucent is refused.</summary>
        [DllImport(Library)] public static extern int strata_add_instanced_mesh(IntPtr engine, StrataTexturedMesh* mesh, uint maxInstances, uint* id);
        /// <summary>ABI 1.22. Replaces an instanced mesh's copies with count StrataMeshInstance (copied; null when count is 0).</summary>
        [DllImport(Library)] public static extern int strata_set_mesh_instances(IntPtr engine, uint id, StrataMeshInstance* instances, uint count);
        /// <summary>ABI 1.8. Replaces a width x height rectangle at (x, y) of a texture; rgba is width * height * 4 bytes, top row first.</summary>
        [DllImport(Library)] public static extern int strata_update_texture_rgba8(IntPtr engine, uint id, int x, int y, int width, int height, byte* rgba);
        /// <summary>ABI 1.8. origin and direction point at three floats each; writes the nearest mesh hit (mesh_id 0 for none).</summary>
        [DllImport(Library)] public static extern int strata_raycast_meshes(IntPtr engine, float* origin, float* direction, float maxDistance, StrataRayHit* hit);
        /// <summary>ABI 1.8. Window surface only; headless and host-context engines return STRATA_ERROR_UNSUPPORTED (7).</summary>
        [DllImport(Library)] public static extern int strata_set_relative_mouse_mode(IntPtr engine, int enabled);
        /// <summary>ABI 1.17. Borderless desktop fullscreen (non-zero) or back to a window (0). Window surface only; headless and host-context engines return STRATA_ERROR_UNSUPPORTED (7).</summary>
        [DllImport(Library)] public static extern int strata_set_fullscreen(IntPtr engine, int enabled);
        /// <summary>ABI 1.17. 1 while the window is fullscreen, otherwise 0 (also for a null engine).</summary>
        [DllImport(Library)] public static extern int strata_is_fullscreen(IntPtr engine);
        [DllImport(Library)] public static extern int strata_begin_frame(IntPtr engine, StrataFrameDesc* desc);
        /// <summary>items points at count 44-byte records with the StrataRenderItem layout.</summary>
        [DllImport(Library)] public static extern int strata_submit_primitives(IntPtr engine, void* items, int count);
        /// <summary>ABI 1.5. count is a number of vertices and must be even.</summary>
        [DllImport(Library)] public static extern int strata_submit_lines(IntPtr engine, StrataLineVertex* vertices, int count);
        /// <summary>ABI 1.5.</summary>
        [DllImport(Library)] public static extern int strata_submit_points(IntPtr engine, StrataPoint* points, int count);
        /// <summary>ABI 1.5.</summary>
        [DllImport(Library)] public static extern int strata_submit_text(IntPtr engine, StrataText* texts, int count);
        /// <summary>ABI 1.11. strata_submit_lines with STRATA_LINES_* flags (LinesOnTop skips the depth test).</summary>
        [DllImport(Library)] public static extern int strata_submit_lines_ex(IntPtr engine, StrataLineVertex* vertices, int count, uint flags);
        /// <summary>ABI 1.11. Filled screen rectangles, drawn before this frame's text.</summary>
        [DllImport(Library)] public static extern int strata_submit_rects(IntPtr engine, StrataRect* rects, int count);
        /// <summary>ABI 1.13. Wide lines: count is a number of vertices and must be even; flags LinesOnTop, LinesRoundCaps.</summary>
        [DllImport(Library)] public static extern int strata_submit_wide_lines(IntPtr engine, StrataWideLineVertex* vertices, int count, uint flags);
        /// <summary>ABI 1.14. Text anchored at world points (3 floats per text); each text's x and y are a pixel offset from where its anchor lands. Labels behind the camera are skipped.</summary>
        [DllImport(Library)] public static extern int strata_submit_world_text(IntPtr engine, StrataText* texts, float* anchors, int count);
        /// <summary>ABI 1.14. A world point with the camera last set: pixels from the drawable's top-left, the view-axis distance, and 1 when it is in front of the camera. Each output may be null.</summary>
        [DllImport(Library)] public static extern int strata_project_point(IntPtr engine, float* world, float* pixels, float* depth, int* inFront);
        [DllImport(Library)] public static extern int strata_end_frame(IntPtr engine);
        [DllImport(Library)] public static extern int strata_present(IntPtr engine);
        [DllImport(Library)] public static extern int strata_get_frame_stats(IntPtr engine, StrataFrameStats* stats);
        [DllImport(Library)] public static extern int strata_read_pixels_rgba8(IntPtr engine, byte* dst, int capacity, int* width, int* height);
        /// <summary>ABI 1.9. Planar view distance per pixel, top row first; +infinity where nothing was drawn. Headless only.</summary>
        [DllImport(Library)] public static extern int strata_read_depth_f32(IntPtr engine, float* dst, int capacity, int* width, int* height);
        [DllImport(Library)] public static extern int strata_save_screenshot_png(IntPtr engine, byte* utf8Path);

        public static string LastError() => Marshal.PtrToStringUTF8(strata_last_error()) ?? "";

        /// <summary>Throws with strata_last_error() text when status is not OK.</summary>
        public static void Check(int status, string what) {
            if (status != StrataAbi.Ok) throw new InvalidOperationException($"{what} failed ({status}): {LastError()}");
        }
    }
}
