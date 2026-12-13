using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using Strata.Interop;
using Xunit;

namespace Strata.Interop.Tests {

    public class NativeLibraryFixture {
        // One instance is made per test class, but a resolver can be set only
        // once per assembly.
        private static readonly object Gate = new object();
        private static bool resolverSet;

        public NativeLibraryFixture() {
            string dir = Environment.GetEnvironmentVariable("STRATA_NATIVE_DIR");
            if (string.IsNullOrEmpty(dir)) throw new InvalidOperationException("set STRATA_NATIVE_DIR to the directory holding libstrata");
            lock (Gate) {
                if (resolverSet) return;
                StrataNative.UseLibraryDirectory(dir);
                resolverSet = true;
            }
        }
    }

    public class AbiLayoutTests : IClassFixture<NativeLibraryFixture> {
        public AbiLayoutTests(NativeLibraryFixture fixture) { }

        private static void AssertLayout<T>(int structId, params string[] fields) where T : unmanaged {
            Assert.Equal(StrataNative.strata_struct_size(structId), Unsafe.SizeOf<T>());
            for (int i = 0; i < fields.Length; i++) {
                Assert.Equal(StrataNative.strata_struct_field_offset(structId, i), (int) Marshal.OffsetOf<T>(fields[i]));
            }
            Assert.Equal(-1, StrataNative.strata_struct_field_offset(structId, fields.Length));
        }

        [Fact]
        public void AbiVersionMatches() {
            Assert.Equal(StrataAbi.Version, StrataNative.strata_abi_version());
        }

        [Fact]
        public void AbiMinorIsAtLeastTheOneTheseDeclarationsCover() {
            Assert.True(StrataNative.strata_abi_minor() >= StrataAbi.Minor);
        }

        [Fact]
        public void PointLightIs36BytesAndMatchesNative() {
            Assert.Equal(36, Unsafe.SizeOf<StrataPointLight>());
            AssertLayout<StrataPointLight>(StrataAbi.StructPointLight, "position", "range", "color", "intensity", "flags");
        }

        [Fact]
        public void TerrainTileMatchesNative() {
            AssertLayout<StrataTerrainTile>(StrataAbi.StructTerrainTile, "origin", "cell_size", "samples_x", "samples_z",
                "heights", "colors", "color");
        }

        [Fact]
        public void MeshMatchesNative() {
            AssertLayout<StrataMesh>(StrataAbi.StructMesh, "positions", "normals", "colors", "indices",
                "vertex_count", "index_count", "color");
        }

        [Fact]
        public unsafe void MeshCallsRejectANullEngine() {
            var mesh = new StrataMesh();
            uint id = 0;
            Assert.Equal(1, StrataNative.strata_add_mesh(IntPtr.Zero, &mesh, &id));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_remove_mesh(IntPtr.Zero, 1));
            Assert.Equal(1, StrataNative.strata_clear_meshes(IntPtr.Zero));
        }

        [Fact]
        public void OverlayStructsMatchNative() {
            Assert.Equal(28, Unsafe.SizeOf<StrataLineVertex>());
            AssertLayout<StrataLineVertex>(StrataAbi.StructLineVertex, "position", "color");
            Assert.Equal(40, Unsafe.SizeOf<StrataPoint>());
            AssertLayout<StrataPoint>(StrataAbi.StructPoint, "position", "size_pixels", "world_diameter", "color", "flags");
            AssertLayout<StrataText>(StrataAbi.StructText, "x", "y", "pixel_size", "flags", "color", "utf8");
        }

        [Fact]
        public unsafe void SolarPositionMatchesNative() {
            Assert.Equal(32, Unsafe.SizeOf<StrataSolarPosition>());
            AssertLayout<StrataSolarPosition>(StrataAbi.StructSolarPosition, "to_sun", "elevation_degrees", "azimuth_degrees",
                "declination_degrees", "hour_angle_degrees", "equation_of_time_minutes");
            // 2026-06-21 12:00 UTC on the prime meridian at 40 N: the June solstice noon sun stands about 73.4 degrees high.
            StrataSolarPosition p;
            Assert.Equal(0, StrataNative.strata_solar_position(1782043200.0, 40.0, 0.0, &p));
            Assert.InRange(p.elevation_degrees, 73.0f, 73.8f);
            Assert.Equal(1, StrataNative.strata_set_sun_direction(IntPtr.Zero, null));  // STRATA_ERROR_INVALID_ARGUMENT
        }

        [Fact]
        public unsafe void LightLevelsAreExported() {
            // ABI 1.16: both resolve, and a null engine is STRATA_ERROR_INVALID_ARGUMENT.
            Assert.Equal(1, StrataNative.strata_set_ambient(IntPtr.Zero, null, null));
            Assert.Equal(1, StrataNative.strata_set_sun_intensity(IntPtr.Zero, 1.0f, null));
        }

        [Fact]
        public unsafe void TexturedMeshMatchesNative() {
            if (IntPtr.Size == 8) Assert.Equal(72, Unsafe.SizeOf<StrataTexturedMesh>());
            AssertLayout<StrataTexturedMesh>(StrataAbi.StructTexturedMesh, "mesh", "uvs", "texture", "flags");
            byte* texel = stackalloc byte[4];
            uint id = 0;
            Assert.Equal(1, StrataNative.strata_create_texture_rgba8(IntPtr.Zero, 1, 1, texel, 0, &id));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_destroy_texture(IntPtr.Zero, 1));
            var mesh = new StrataTexturedMesh();
            Assert.Equal(1, StrataNative.strata_add_textured_mesh(IntPtr.Zero, &mesh, &id));
            Assert.Equal(1, StrataNative.strata_set_mesh_transform(IntPtr.Zero, 1, null));
            Assert.Equal(1, StrataNative.strata_set_mesh_visible(IntPtr.Zero, 1, 0));
        }

        [Fact]
        public unsafe void RayHitMatchesNative() {
            Assert.Equal(36, Unsafe.SizeOf<StrataRayHit>());
            AssertLayout<StrataRayHit>(StrataAbi.StructRayHit, "mesh_id", "triangle", "distance", "point", "normal");
            Assert.Equal(0, (int) Marshal.OffsetOf<StrataRayHit>("mesh_id"));
            Assert.Equal(4, (int) Marshal.OffsetOf<StrataRayHit>("triangle"));
            Assert.Equal(8, (int) Marshal.OffsetOf<StrataRayHit>("distance"));
            Assert.Equal(12, (int) Marshal.OffsetOf<StrataRayHit>("point"));
            Assert.Equal(24, (int) Marshal.OffsetOf<StrataRayHit>("normal"));
            float* origin = stackalloc float[3];
            float* direction = stackalloc float[3];
            direction[2] = -1;
            StrataRayHit hit;
            Assert.Equal(1, StrataNative.strata_raycast_meshes(IntPtr.Zero, origin, direction, 10, &hit));  // STRATA_ERROR_INVALID_ARGUMENT
            byte* texel = stackalloc byte[4];
            Assert.Equal(1, StrataNative.strata_update_texture_rgba8(IntPtr.Zero, 1, 0, 0, 1, 1, texel));
            Assert.Equal(1, StrataNative.strata_set_relative_mouse_mode(IntPtr.Zero, 1));
            Assert.Equal(1, StrataNative.strata_set_fullscreen(IntPtr.Zero, 1));
            Assert.Equal(0, StrataNative.strata_is_fullscreen(IntPtr.Zero));
        }

        [Fact]
        public unsafe void RectMatchesNativeAndAbi111CallsRejectANullEngine() {
            Assert.Equal(32, Unsafe.SizeOf<StrataRect>());
            AssertLayout<StrataRect>(StrataAbi.StructRect, "x", "y", "width", "height", "color");
            var rect = new StrataRect { width = 10, height = 10 };
            Assert.Equal(1, StrataNative.strata_submit_rects(IntPtr.Zero, &rect, 1));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_submit_lines_ex(IntPtr.Zero, null, 0, StrataAbi.LinesOnTop));
        }

        [Fact]
        public unsafe void Abi127PostFxMatchesNativeAndRejectsANullEngine() {
            Assert.Equal(32, Unsafe.SizeOf<StrataPostFx>());
            AssertLayout<StrataPostFx>(StrataAbi.StructPostFx, "flags", "bloom_threshold", "bloom_intensity",
                                       "bloom_radius", "ssao_radius", "ssao_strength", "vignette_strength",
                                       "vignette_radius");
            var fx = new StrataPostFx { flags = StrataAbi.PostFxBloom };
            Assert.Equal(1, StrataNative.strata_set_post_fx(IntPtr.Zero, &fx));  // STRATA_ERROR_INVALID_ARGUMENT
        }

        [Fact]
        public unsafe void Abi121LightStatsMatchNativeAndCallsRejectANullEngine() {
            Assert.Equal(40, Unsafe.SizeOf<StrataLightStats>());
            AssertLayout<StrataLightStats>(StrataAbi.StructLightStats, "mode", "point_lights", "spot_lights",
                                           "lights_in_view", "clusters", "clusters_lit", "light_references",
                                           "max_lights_per_cluster", "clusters_overflowed", "cpu_ms_culling");
            var stats = new StrataLightStats();
            Assert.Equal(1, StrataNative.strata_set_overlay_order(IntPtr.Zero, StrataAbi.OverlayOrderSubmission));  // ABI 1.24
            Assert.Equal(1, StrataNative.strata_set_light_culling(IntPtr.Zero, StrataAbi.LightCullingClustered));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_get_light_stats(IntPtr.Zero, &stats));
        }

        [Fact]
        public unsafe void Abi120StructsMatchNativeAndCallsRejectANullEngine() {
            Assert.Equal(36, Unsafe.SizeOf<StrataMaterial>());
            AssertLayout<StrataMaterial>(StrataAbi.StructMaterial, "alpha_cutoff", "emissive", "emissive_strength",
                                         "emissive_texture", "normal_texture", "normal_scale", "flags");
            Assert.Equal(56, Unsafe.SizeOf<StrataSpotLight>());
            AssertLayout<StrataSpotLight>(StrataAbi.StructSpotLight, "position", "range", "direction", "intensity",
                                          "color", "inner_cone_degrees", "outer_cone_degrees", "flags");
            var material = new StrataMaterial();
            var spot = new StrataSpotLight();
            Assert.Equal(1, StrataNative.strata_set_mesh_material(IntPtr.Zero, 1, &material));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_set_spot_lights(IntPtr.Zero, &spot, 1));
            Assert.Equal(1, StrataNative.strata_set_color_output(IntPtr.Zero, StrataAbi.OutputSrgb, 1.0f));
            float* eye = stackalloc float[3] { 0, 0, 5 };
            float* target = stackalloc float[3] { 0, 0, 0 };
            float* up = stackalloc float[3] { 0, 1, 0 };
            var camera = new StrataCamera();
            Assert.Equal(0, StrataNative.strata_camera_ortho(eye, target, up, 4.0f, 2.0f, 1.0f, 20.0f, &camera));
            Assert.Equal(1.0f / 8.0f, camera.projection[0], 6);
            Assert.Equal(0.0f, camera.projection[11]);
            Assert.Equal(1.0f, camera.projection[15]);
        }

        [Fact]
        public unsafe void WideLineVertexMatchesNativeAndAbi113CallRejectsANullEngine() {
            Assert.Equal(36, Unsafe.SizeOf<StrataWideLineVertex>());
            AssertLayout<StrataWideLineVertex>(StrataAbi.StructWideLineVertex, "position", "color", "width_pixels", "world_width");
            var v = stackalloc StrataWideLineVertex[2];
            Assert.Equal(1, StrataNative.strata_submit_wide_lines(IntPtr.Zero, v, 2, StrataAbi.LinesRoundCaps));  // STRATA_ERROR_INVALID_ARGUMENT
        }

        [Fact]
        public unsafe void MeshInstanceMatchesNativeAndAbi122CallsRejectANullEngine() {
            Assert.Equal(80, Unsafe.SizeOf<StrataMeshInstance>());
            AssertLayout<StrataMeshInstance>(StrataAbi.StructMeshInstance, "model", "tint");
            var mesh = new StrataTexturedMesh();
            uint id = 0;
            Assert.Equal(1, StrataNative.strata_add_instanced_mesh(IntPtr.Zero, &mesh, 1, &id));  // STRATA_ERROR_INVALID_ARGUMENT
            var instance = new StrataMeshInstance();
            Assert.Equal(1, StrataNative.strata_set_mesh_instances(IntPtr.Zero, 1, &instance, 1));
        }

        [Fact]
        public unsafe void Abi112CallsRejectANullEngine() {
            var evt = new StrataEvent { type = 2 };
            double seconds = -1;
            Assert.Equal(1, StrataNative.strata_push_event(IntPtr.Zero, &evt));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_frame_seconds(IntPtr.Zero, &seconds));
            Assert.Equal(0, StrataNative.strata_is_driven(IntPtr.Zero));
        }

        [Fact]
        public unsafe void Abi114CallsRejectANullEngine() {
            float* world = stackalloc float[3];
            float* pixels = stackalloc float[2];
            var text = new StrataText { pixel_size = 8 };
            Assert.Equal(1, StrataNative.strata_project_point(IntPtr.Zero, world, pixels, null, null));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_submit_world_text(IntPtr.Zero, &text, world, 1));
        }

        [Fact]
        public unsafe void OverlaySubmitsRejectANullEngine() {
            var point = new StrataPoint { size_pixels = 2 };
            Assert.Equal(1, StrataNative.strata_submit_points(IntPtr.Zero, &point, 1));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.Equal(1, StrataNative.strata_submit_lines(IntPtr.Zero, null, 0));
            Assert.Equal(1, StrataNative.strata_submit_text(IntPtr.Zero, null, 0));
        }

        [Fact]
        public unsafe void SetTerrainRejectsANullEngine() {
            Assert.Equal(1, StrataNative.strata_set_terrain(IntPtr.Zero, null));  // STRATA_ERROR_INVALID_ARGUMENT
        }

        [Fact]
        public unsafe void SetPointLightsRejectsANullEngine() {
            var light = new StrataPointLight { range = 5, intensity = 1 };
            Assert.Equal(1, StrataNative.strata_set_point_lights(IntPtr.Zero, &light, 1));  // STRATA_ERROR_INVALID_ARGUMENT
        }

        [Fact]
        public void RenderItemIs44BytesAndMatchesNative() {
            Assert.Equal(44, Unsafe.SizeOf<StrataRenderItem>());
            AssertLayout<StrataRenderItem>(StrataAbi.StructRenderItem, "kind", "position", "scale", "color");
        }

        [Fact]
        public void EngineDescMatchesNative() {
            AssertLayout<StrataEngineDesc>(StrataAbi.StructEngineDesc, "struct_size", "abi_version", "surface", "width",
                "height", "flags", "title", "get_proc_address", "get_proc_address_user");
        }

        [Fact]
        public void CameraMatchesNative() {
            AssertLayout<StrataCamera>(StrataAbi.StructCamera, "view", "projection", "eye", "near_plane", "far_plane");
        }

        [Fact]
        public void LightingMatchesNative() {
            AssertLayout<StrataLighting>(StrataAbi.StructLighting, "mode", "legacy_direction", "legacy_ambient",
                "time_of_day", "latitude_degrees", "cascade_count", "shadow_map_size", "shadow_distance",
                "split_lambda", "fog");
        }

        [Fact]
        public void FrameDescAndStatsMatchNative() {
            AssertLayout<StrataFrameDesc>(StrataAbi.StructFrameDesc, "clear_flags", "clear_color");
            AssertLayout<StrataFrameStats>(StrataAbi.StructFrameStats, "draw_calls", "instances", "instances_per_kind",
                "items_rejected", "shadow_cascades", "cpu_ms_shadow", "cpu_ms_opaque", "cpu_ms_sky", "cpu_ms_frame",
                "gpu_finish_ms");
        }

        [Fact]
        public void EventMatchesNative() {
            AssertLayout<StrataEvent>(StrataAbi.StructEvent, "type", "scancode", "modifiers", "repeat", "button",
                "width", "height", "x", "y", "dx", "dy", "text");
        }

        [Fact]
        public unsafe void BadArgumentsReturnStatusInsteadOfCrashing() {
            IntPtr engine;
            Assert.Equal(1, StrataNative.strata_create(null, &engine));  // STRATA_ERROR_INVALID_ARGUMENT
            Assert.NotEqual("", StrataNative.LastError());
            var desc = new StrataEngineDesc { struct_size = (uint) sizeof(StrataEngineDesc), abi_version = 999 };
            Assert.Equal(2, StrataNative.strata_create(&desc, &engine));  // STRATA_ERROR_ABI_MISMATCH
        }
    }
}
