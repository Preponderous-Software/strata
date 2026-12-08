"""Drawing through the Python binding on a headless surface.

Needs a libstrata (STRATA_LIBRARY or STRATA_NATIVE_DIR) and a GL 4.5 headless
context (EGL; llvmpipe in CI). Set STRATA_PY_NO_RENDER=1 to skip these where
there is no GL, as the Windows CI job does. With STRATA_IMGCMP pointing at
strata-imgcmp, the Beyond Nations scene drawn from Python is compared with
the same golden image the C++ and C# paths must match.
"""

import ctypes
import math
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "bindings" / "python"))

import strata  # noqa: E402

HAVE_LIBRARY = bool(os.environ.get("STRATA_LIBRARY") or os.environ.get("STRATA_NATIVE_DIR"))
RENDER = HAVE_LIBRARY and os.environ.get("STRATA_PY_NO_RENDER") != "1"

KINDS = {
    "cube": strata.PRIMITIVE_CUBE,
    "capsule": strata.PRIMITIVE_CAPSULE,
    "cylinder": strata.PRIMITIVE_CYLINDER,
    "sphere": strata.PRIMITIVE_SPHERE,
}


def load_primitives_scene(path):
    """The subset of the scene format bn_primitives_legacy uses."""
    scene = {"size": (640, 360), "items": []}
    for raw in Path(path).read_text(encoding="utf-8").splitlines():
        words = raw.split("#", 1)[0].split()
        if not words:
            continue
        word, args = words[0], words[1:]
        if word == "size":
            scene["size"] = (int(args[0]), int(args[1]))
        elif word == "camera":
            v = [float(a) for a in args]
            scene["camera"] = (v[0:3], v[3:6], v[6], v[7], v[8])
        elif word == "lighting" and args[0] == "legacy":
            v = [float(a) for a in args[1:]]
            scene["lighting"] = (v[0:3], v[3])
        elif word == "clear":
            scene["clear"] = [float(a) for a in args[:4]]
        elif word == "item":
            v = [float(a) for a in args[1:]]
            color = v[6:10] if len(v) >= 10 else v[6:9] + [1.0]
            scene["items"].append(strata.RenderItem(KINDS[args[0]], tuple(v[0:3]), tuple(v[3:6]), tuple(color)))
        else:
            raise ValueError("%s: unsupported directive %r" % (path, word))
    return scene


@unittest.skipUnless(RENDER, "needs a libstrata and a headless GL context")
class Render(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lib = strata.load()

    def test_beyond_nations_scene_matches_the_golden(self):
        scene = load_primitives_scene(ROOT / "tests" / "scenes" / "bn_primitives_legacy.scene")
        width, height = scene["size"]
        with strata.Engine(self.lib, width, height) as engine:
            eye, target, fov, near, far = scene["camera"]
            engine.set_camera(self.lib.look_at(eye, target, (0, 1, 0), fov, width / height, near, far))
            lighting = self.lib.lighting_defaults(strata.LIGHTING_LEGACY)
            direction, ambient = scene["lighting"]
            lighting.legacy_direction = (ctypes.c_float * 3)(*direction)
            lighting.legacy_ambient = ambient
            engine.set_lighting(lighting)
            items = (strata.RenderItem * len(scene["items"]))(*scene["items"])
            for _ in range(2):  # as strata-golden does: the second frame is captured
                engine.begin_frame(clear_color=scene["clear"])
                engine.submit_primitives(items)  # a ctypes array crosses as a pointer, no copy
                engine.end_frame()
            stats = engine.frame_stats()
            self.assertEqual(stats.instances, len(scene["items"]))
            self.assertEqual(stats.items_rejected, 0)
            rgba, w, h = engine.read_pixels()
            self.assertEqual((w, h), (width, height))
            self.assertEqual(len(rgba), width * height * 4)
            with tempfile.TemporaryDirectory() as tmp:
                out = Path(tmp) / "bn_primitives_legacy.python.png"
                engine.save_screenshot_png(out)
                self.assertTrue(out.stat().st_size > 1000)
                imgcmp = os.environ.get("STRATA_IMGCMP")
                if imgcmp:
                    golden = ROOT / "tests" / "golden" / "bn_primitives_legacy" / "linux-llvmpipe.png"
                    result = subprocess.run([imgcmp, str(golden), str(out)], capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_meshes_textures_picking_overlays_and_depth(self):
        with strata.Engine(self.lib, 160, 90) as engine:
            self.assertIn("|", engine.gpu_description())
            self.assertEqual(engine.drawable_size(), (160, 90))
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=160 / 90, far_plane=50))
            engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
            # A quad 15 units away, wider than the view, so every pixel reads 15.
            wall = engine.add_mesh(
                positions=[-30, -20, -5, 30, -20, -5, 30, 20, -5, -30, 20, -5],
                indices=[0, 1, 2, 0, 2, 3],
                color=(0.6, 0.6, 0.6, 1),
            )
            texture = engine.create_texture_rgba8(2, 2, bytes([255, 0, 0, 255] * 4))
            engine.update_texture_rgba8(texture, 0, 0, 1, 1, bytes([0, 255, 0, 255]))
            card = engine.add_mesh(
                positions=[-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0],
                indices=[0, 1, 2, 0, 2, 3],
                uvs=[0, 1, 1, 1, 1, 0, 0, 0],
                texture=texture,
                flags=strata.MESH_UNLIT,
            )
            self.assertNotEqual(wall, card)
            engine.set_mesh_transform(card, [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 2, 1])  # moved to z = 2

            hit = engine.raycast_meshes((0, 0, 10), (0, 0, -1))
            self.assertEqual(hit.mesh_id, card)
            self.assertAlmostEqual(hit.distance, 8.0, places=4)
            miss = engine.raycast_meshes((100, 0, 10), (0, 0, -1))
            self.assertEqual(miss.mesh_id, 0)

            engine.begin_frame(clear_color=(0, 0, 0, 1))
            engine.submit_lines(
                [strata.LineVertex((-3, -3, 1), (1, 1, 0, 1)), strata.LineVertex((3, 3, 1), (1, 1, 0, 1))]
            )
            engine.submit_points([strata.Point((2, 2, 1), 6.0, 0.0, (1, 1, 1, 1), 0)])
            engine.submit_lines(
                [strata.LineVertex((-3, 3, -9), (1, 0, 1, 1)), strata.LineVertex((3, 3, -9), (1, 0, 1, 1))],
                flags=strata.LINES_ON_TOP,
            )
            engine.submit_rects([strata.Rect(2, 2, 40, 12, (0, 0, 0, 0.5))])
            engine.submit_text([strata.Text(4, 4, 8, strata.TEXT_SHADOW, (1, 1, 1, 1), b"py")])
            engine.end_frame()

            depth, w, h = engine.read_depth()
            self.assertEqual((w, h), (160, 90))
            self.assertAlmostEqual(depth[0], 15.0, delta=0.015)  # top-left: the wall
            self.assertAlmostEqual(depth[45 * 160 + 80], 8.0, delta=0.008)  # centre: the card
            self.assertTrue(all(math.isfinite(d) for d in depth))

            rgba, w, h = engine.read_pixels()
            centre = (45 * 160 + 80) * 4
            r, g, b = rgba[centre : centre + 3]
            self.assertGreater(r + g, 200)  # the unlit red / green card, not the grey wall
            self.assertLess(b, 40)

            engine.remove_mesh(card)
            engine.destroy_texture(texture)
            engine.clear_meshes()
            self.assertIsNone(engine.poll_event())

    def test_wide_lines_are_as_wide_as_asked(self):  # ABI 1.13
        with strata.Engine(self.lib, 160, 90) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=160 / 90, far_plane=50))
            engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
            white = (1, 1, 1, 1)
            engine.begin_frame(clear_color=(0, 0, 0, 1))
            # A horizontal line 10 pixels wide across the middle of the frame.
            engine.submit_wide_lines(
                [strata.WideLineVertex((-20, 0, 0), white, 10.0, 0.0), strata.WideLineVertex((20, 0, 0), white, 10.0, 0.0)],
                flags=strata.LINES_ROUND_CAPS,
            )
            engine.end_frame()
            rgba, w, h = engine.read_pixels()
            column = [rgba[(y * w + 80) * 4] for y in range(h)]
            lit = [y for y, red in enumerate(column) if red > 127]
            self.assertEqual(len(lit), 10, column)
            self.assertLessEqual(abs((lit[0] + lit[-1]) / 2 - (h - 1) / 2), 1.0)
            with self.assertRaises(strata.StrataError) as caught:
                engine.begin_frame()
                engine.submit_wide_lines([strata.WideLineVertex((0, 0, 0), white, -1.0, 0.0)] * 2)
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)
            self.assertIn("width_pixels", str(caught.exception))
            engine.end_frame()

    def test_project_point_and_world_labels(self):
        """ABI 1.14: the projection matches where a label is drawn, and a label
        anchored behind the camera draws nothing."""
        with strata.Engine(self.lib, 160, 90) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=160 / 90))
            x, y, depth = engine.project_point((0, 0, 0))
            self.assertAlmostEqual(x, 80.0, places=3)
            self.assertAlmostEqual(y, 45.0, places=3)
            self.assertAlmostEqual(depth, 10.0, places=4)
            up = engine.project_point((0, 1, 0))
            self.assertLess(up[1], 45.0)  # up in the world is up on screen: a smaller y
            self.assertIsNone(engine.project_point((0, 0, 20)))  # behind the eye

            def draw(anchor):
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.submit_world_text([strata.Text(-8, -8, 16, 0, (1, 1, 1, 1), b"#")], [anchor])
                engine.end_frame()
                rgba, w, _h = engine.read_pixels()
                return [(i // 4 % w, i // 4 // w) for i in range(0, len(rgba), 4) if rgba[i] > 128]

            lit = draw((2, 1, 0))
            ax, ay, _ = engine.project_point((2, 1, 0))
            self.assertTrue(lit)
            # Pixel centres (px + 0.5) of the glyph all fall inside its 16 x 16 cell at the anchor.
            self.assertTrue(all(ax - 8 <= px + 0.5 <= ax + 8 and ay - 8 <= py + 0.5 <= ay + 8 for px, py in lit))
            self.assertEqual(draw((0, 0, 20)), [])

            with self.assertRaises(ValueError):
                engine.submit_world_text([strata.Text(0, 0, 8, 0, (1, 1, 1, 1), b"x")], [])

    def test_rgba_vertex_colours_with_the_flag_draw_as_rgb(self):
        # ABI 1.15: the same quad, coloured per vertex as RGB triples and as
        # RGBA quadruples with MESH_COLORS_RGBA, draws the same pixels.
        quad = dict(positions=[-30, -20, -5, 30, -20, -5, 30, 20, -5, -30, 20, -5], indices=[0, 1, 2, 0, 2, 3])
        rgb = [0.9, 0.1, 0.1, 0.1, 0.9, 0.1, 0.1, 0.1, 0.9, 0.9, 0.9, 0.1]
        rgba = [c for v in range(4) for c in rgb[v * 3 : v * 3 + 3] + [0.5]]
        frames = []
        for colors, flags in ((rgb, 0), (rgba, strata.MESH_COLORS_RGBA)):
            with strata.Engine(self.lib, 64, 36) as engine:
                engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=64 / 36, far_plane=50))
                engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
                engine.add_mesh(colors=colors, flags=flags, **quad)
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.end_frame()
                frames.append(engine.read_pixels()[0])
        self.assertEqual(frames[0], frames[1])
        corners = {frames[0][i * 4 : i * 4 + 3] for i in (0, 63, 35 * 64, 35 * 64 + 63)}
        self.assertEqual(len(corners), 4)  # four different corner colours: the colours are per vertex
        with strata.Engine(self.lib, 16, 16) as engine:
            with self.assertWarns(RuntimeWarning):
                engine.add_mesh(colors=rgba, **quad)  # RGBA without the flag: read as RGB
            with self.assertRaises(ValueError):
                engine.add_mesh(colors=rgb[:-3], **quad)  # one vertex short

    def test_abi_1_25_depth_tested_world_text_hides_behind_meshes(self):
        if self.lib.abi_minor < 23:
            self.skipTest("library older than ABI 1.23")
        with strata.Engine(self.lib, 160, 90) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=160 / 90, far_plane=50))
            engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
            wall = engine.add_mesh(
                positions=[-2, -2, 0, 2, -2, 0, 2, 2, 0, -2, 2, 0],
                indices=[0, 1, 2, 0, 2, 3],
                color=(0, 0, 0, 1),
            )

            def lit(flags, anchor):
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.submit_world_text([strata.Text(-8, -8, 16, flags, (1, 1, 1, 1), b"#")], [anchor])
                engine.end_frame()
                rgba = engine.read_pixels()[0]
                return sum(1 for i in range(0, len(rgba), 4) if rgba[i] > 128)

            behind = (0, 0, -3)  # the wall is between the eye and this point
            self.assertGreater(lit(0, behind), 0)  # no flag: drawn over the wall, as before
            self.assertEqual(lit(strata.TEXT_DEPTH_TEST, behind), 0)
            self.assertGreater(lit(strata.TEXT_DEPTH_TEST, (0, 0, 3)), 0)  # in front of the wall
            self.assertGreater(lit(strata.TEXT_DEPTH_TEST, (0, 0, 0)), 0)  # on the wall: its own surface does not hide it
            self.assertGreater(lit(strata.TEXT_DEPTH_TEST, (6, 0, -3)), 0)  # behind, but not behind the wall
            engine.set_mesh_visible(wall, False)
            self.assertGreater(lit(strata.TEXT_DEPTH_TEST, behind), 0)  # a hidden mesh hides nothing
            with self.assertRaises(strata.StrataError):
                engine.begin_frame()
                engine.submit_text([strata.Text(0, 0, 8, strata.TEXT_DEPTH_TEST, (1, 1, 1, 1), b"x")])
            engine.end_frame()

    def test_hidden_meshes_draw_nothing_and_are_not_picked(self):
        """ABI 1.19 (#94): a hidden mesh keeps its id and buffers but draws
        nothing, casts no shadow and is not hit; showing it brings it back."""
        if not self.lib.has("strata_set_mesh_visible"):
            self.skipTest("library older than ABI 1.19")
        quad = dict(positions=[-30, -20, -5, 30, -20, -5, 30, 20, -5, -30, 20, -5], indices=[0, 1, 2, 0, 2, 3])
        with strata.Engine(self.lib, 32, 18) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=32 / 18, far_plane=50))
            engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
            mesh = engine.add_mesh(color=(0.9, 0.2, 0.1, 1), **quad)

            def frame():
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.end_frame()
                return engine.read_pixels()[0]

            shown = frame()
            self.assertEqual(engine.raycast_meshes((0, 0, 10), (0, 0, -1)).mesh_id, mesh)
            engine.set_mesh_visible(mesh, False)
            self.assertEqual(set(frame()[i] for i in range(0, 32 * 18 * 4, 4)), {0})  # only the clear colour
            self.assertEqual(engine.raycast_meshes((0, 0, 10), (0, 0, -1)).mesh_id, 0)
            engine.set_mesh_visible(mesh, True)
            self.assertEqual(frame(), shown)
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_mesh_visible(mesh + 1, False)  # no such mesh
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)

    def test_flat_normals_flag_matches_host_made_flat_normals(self):
        """ABI 1.19 (#95): MESH_FLAT_NORMALS on shared vertices draws what
        unshared vertices with host-made face normals draw, and a degenerate
        triangle is accepted instead of refused."""
        if not self.lib.has("strata_set_mesh_visible"):
            self.skipTest("library older than ABI 1.19")
        # A tent seen from above-front: two faces sharing a ridge, plus a degenerate triangle.
        shared = [-3, 0, 0, 0, 2, 2, 0, 2, -2, 3, 0, 0]
        indices = [0, 1, 2, 3, 2, 1, 3, 3, 2]

        def cross(a, b, c):
            u = [b[i] - a[i] for i in range(3)]
            v = [c[i] - a[i] for i in range(3)]
            n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            length = sum(x * x for x in n) ** 0.5
            return [x / length for x in n] if length > 0 else [0, 1, 0]

        corner = [shared[i * 3 : i * 3 + 3] for i in range(4)]
        unshared, normals = [], []
        for t in range(0, len(indices), 3):
            a, b, c = (corner[i] for i in indices[t : t + 3])
            for p in (a, b, c):
                unshared += p
                normals += cross(a, b, c)
        frames = []
        for kwargs in (dict(positions=unshared, indices=list(range(9)), normals=normals),
                       dict(positions=shared, indices=indices, flags=strata.MESH_FLAT_NORMALS)):
            with strata.Engine(self.lib, 48, 32) as engine:
                engine.set_camera(self.lib.look_at((0, 6, 8), (0, 1, 0), fov_y_degrees=50, aspect=48 / 32, far_plane=50))
                engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
                engine.add_mesh(color=(0.7, 0.7, 0.7, 1), **kwargs)
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.end_frame()
                frames.append(engine.read_pixels()[0])
        self.assertEqual(frames[0], frames[1])
        with strata.Engine(self.lib, 16, 16) as engine:
            with self.assertRaises(strata.StrataError) as caught:
                engine.add_mesh(positions=unshared, indices=list(range(9)), normals=normals[:-9] + [0] * 9)
            self.assertIn("(triangle 2, indices 6 7 8) has zero length", str(caught.exception))

    def test_abi_1_20_materials_spot_lights_output_and_ortho(self):
        """ABI 1.20: a quad's emission shows with no light, its alpha cutout
        drops the texels below the cutoff, NULL restores the default, a spot
        light lights inside its cone only, the default colour output changes
        nothing, and an orthographic camera draws the same quad the same
        size wherever it sits along the view axis."""
        if not self.lib.has("strata_set_mesh_material"):
            self.skipTest("library older than ABI 1.20")
        quad = dict(positions=[-4, -4, 0, 4, -4, 0, 4, 4, 0, -4, 4, 0], indices=[0, 1, 2, 0, 2, 3],
                    uvs=[0, 1, 1, 1, 1, 0, 0, 0])
        # Left half opaque, right half transparent.
        rgba = bytes([255, 255, 255, 255, 255, 255, 255, 0] * 2)
        with strata.Engine(self.lib, 16, 16) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=1, far_plane=50))
            space = self.lib.lighting_defaults(strata.LIGHTING_SPACE)
            space.legacy_ambient = 0.0
            engine.set_lighting(space)
            texture = engine.create_texture_rgba8(2, 2, rgba, strata.TEXTURE_NEAREST)
            mesh = engine.add_mesh(color=(1, 1, 1, 1), texture=texture, **quad)

            def frame():
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.end_frame()
                return engine.read_pixels()[0]

            def pixel(pixels, x, y):
                return tuple(pixels[(y * 16 + x) * 4 : (y * 16 + x) * 4 + 3])

            dark = frame()
            self.assertEqual(pixel(dark, 4, 8), (0, 0, 0))  # no light, no ambient
            material = strata.Material()
            material.emissive = (0.0, 1.0, 0.0)
            material.emissive_strength = 0.5
            engine.set_mesh_material(mesh, material)
            glow = frame()
            self.assertEqual(pixel(glow, 4, 8)[0], 0)
            self.assertAlmostEqual(pixel(glow, 4, 8)[1], 128, delta=1)
            self.assertEqual(pixel(glow, 11, 8), pixel(glow, 4, 8))  # no cutout yet: both halves glow
            material.alpha_cutoff = 0.5
            engine.set_mesh_material(mesh, material)
            cut = frame()
            self.assertEqual(pixel(cut, 4, 8), pixel(glow, 4, 8))
            self.assertEqual(pixel(cut, 11, 8), (0, 0, 0))  # the transparent half is discarded
            engine.set_mesh_material(mesh, None)
            self.assertEqual(frame(), dark)
            engine.set_color_output(0, 1.0)
            self.assertEqual(frame(), dark)
            with self.assertRaises(strata.StrataError) as caught:
                bad = strata.Material()
                bad.normal_texture = texture + 1  # no such texture
                engine.set_mesh_material(mesh, bad)
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)
            with self.assertRaises(strata.StrataError):
                engine.set_color_output(strata.OUTPUT_TONEMAP_ACES | strata.OUTPUT_TONEMAP_REINHARD, 1.0)

            spot = strata.SpotLight()
            spot.position = (-2.0, 0.0, 3.0)
            spot.direction = (0.0, 0.0, -1.0)  # straight at the quad: a disc around x = -2
            spot.range = 10.0
            spot.color = (1.0, 1.0, 1.0)
            spot.intensity = 2.0
            spot.inner_cone_degrees = 10.0
            spot.outer_cone_degrees = 20.0
            engine.set_spot_lights([spot])
            lit = frame()
            self.assertGreater(pixel(lit, 5, 8)[0], 50)  # in the cone
            self.assertEqual(pixel(lit, 13, 8), (0, 0, 0))  # outside it
            engine.set_spot_lights([])
            self.assertEqual(frame(), dark)

        sizes = []
        for z in (0.0, -20.0):
            with strata.Engine(self.lib, 32, 32) as engine:
                engine.set_camera(self.lib.ortho((0, 0, 10), (0, 0, 0), half_height=8, aspect=1, far_plane=50))
                engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
                mesh = engine.add_mesh(color=(1, 1, 1, 1), positions=[-4, -4, z, 4, -4, z, 4, 4, z, -4, 4, z],
                                       indices=[0, 1, 2, 0, 2, 3])
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.end_frame()
                pixels = engine.read_pixels()[0]
                sizes.append(sum(1 for i in range(0, len(pixels), 4) if pixels[i] > 0))
        self.assertEqual(sizes[0], sizes[1])
        self.assertAlmostEqual(sizes[0], 16 * 16, delta=16)  # half the frame across: a quarter of the pixels

    def test_abi_1_21_clustered_culling_matches_and_lifts_the_light_cap(self):
        """ABI 1.21: with the most lights the default allows (32 point, 32
        spot, two of them shadowed), clustered culling draws the same bytes
        as evaluating every light, in perspective and orthographically; it
        accepts far more lights, refuses to switch back while they are set,
        and reports what it culled."""
        if not self.lib.has("strata_set_light_culling"):
            self.skipTest("library older than ABI 1.21")
        items = [strata.RenderItem(strata.PRIMITIVE_CUBE, (0, -0.5, 0), (40, 1, 40), (0.7, 0.7, 0.7, 1))]
        for i in range(16):
            items.append(strata.RenderItem(strata.PRIMITIVE_CUBE, ((i % 4) * 8 - 12, 1, (i // 4) * 8 - 12),
                                           (2, 2, 2), (0.8, 0.6, 0.5, 1)))
        items = (strata.RenderItem * len(items))(*items)

        def point(i, count):
            l = strata.PointLight()
            l.position = ((i % 8) * 4.5 - 15.75, 1.5 + (i % 3) * 0.5, (i // 8) * 30.0 / max(count // 8, 1) - 15)
            l.range = 3.0 + (i % 5)
            l.color = (1.0, 0.5 + 0.1 * (i % 5), 0.3 + 0.15 * (i % 4))
            l.intensity = 2.0
            l.flags = strata.POINT_LIGHT_CAST_SHADOWS if i == 3 else 0
            return l

        def spot(i):
            l = strata.SpotLight()
            l.position = ((i % 8) * 4.5 - 15.75, 5.0, (i // 8) * 8.0 - 12)
            l.direction = (0.2 * ((i % 3) - 1), -1.0, 0.1)
            l.range = 9.0
            l.color = (0.6, 0.8, 1.0)
            l.intensity = 3.0
            l.inner_cone_degrees = 10.0 + i % 10
            l.outer_cone_degrees = 25.0 + i % 20
            l.flags = strata.SPOT_LIGHT_CAST_SHADOWS if i == 5 else 0
            return l

        points = [point(i, 32) for i in range(32)]
        spots = [spot(i) for i in range(32)]
        cameras = (
            self.lib.look_at((0, 18, 26), (0, 0, 0), fov_y_degrees=55, aspect=2, near_plane=0.5, far_plane=120),
            self.lib.ortho((10, 30, 20), (0, 0, 0), half_height=16, aspect=2, near_plane=1, far_plane=100),
        )
        with strata.Engine(self.lib, 128, 64) as engine:
            night = self.lib.lighting_defaults(strata.LIGHTING_SUN)
            night.time_of_day = 0.0
            night.fog = 0
            engine.set_lighting(night)

            def frame():
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.submit_primitives(items)
                engine.end_frame()
                return engine.read_pixels()[0]

            engine.set_point_lights(points)
            engine.set_spot_lights(spots)
            self.assertEqual(engine.light_stats().mode, strata.LIGHT_CULLING_NONE)
            for camera in cameras:
                engine.set_camera(camera)
                engine.set_light_culling(strata.LIGHT_CULLING_NONE)
                every = frame()
                engine.set_light_culling(strata.LIGHT_CULLING_CLUSTERED)
                culled = frame()
                self.assertGreater(sum(every), 0)
                worst = max(abs(a - b) for a, b in zip(every, culled))
                self.assertLessEqual(worst, 1)  # the same sum, maybe rounded apart by one step
                stats = engine.light_stats()
                self.assertEqual(stats.mode, strata.LIGHT_CULLING_CLUSTERED)
                self.assertEqual((stats.point_lights, stats.spot_lights), (32, 32))
                self.assertGreater(stats.lights_in_view, 0)
                self.assertGreater(stats.clusters_lit, 0)
                self.assertEqual(stats.clusters_overflowed, 0)

            many = [point(i, 1000) for i in range(1000)]
            engine.set_point_lights(many)
            frame()
            self.assertEqual(engine.light_stats().point_lights, 1000)
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_light_culling(strata.LIGHT_CULLING_NONE)
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_STATE)
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_light_culling(7)
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_point_lights([many[0]] * (strata.MAX_CLUSTERED_LIGHTS + 1))
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)
            engine.set_point_lights(points)
            engine.set_light_culling(strata.LIGHT_CULLING_NONE)
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_point_lights(many[:33])
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)
    def test_abi_1_23_shadow_distance_zero_fits_the_view(self):
        """ABI 1.23: shadow_distance 0 fits the shadows to the scene, so a
        tower 400 units away casts its shadow where the default 150 loses it;
        a negative distance is still refused."""
        if self.lib.abi_minor < 23:
            self.skipTest("library older than ABI 1.23")
        items = (strata.RenderItem * 2)(
            strata.RenderItem(strata.PRIMITIVE_CUBE, (0, -0.5, -200), (900, 1, 900), (0.6, 0.6, 0.6, 1)),
            strata.RenderItem(strata.PRIMITIVE_CUBE, (0, 30, -380), (40, 60, 40), (0.7, 0.6, 0.5, 1)))

        def brightness(distance):
            with strata.Engine(self.lib, 96, 54) as engine:
                engine.set_camera(self.lib.look_at((0, 60, 60), (0, 0, -300), fov_y_degrees=50, aspect=96 / 54,
                                                   far_plane=1200))
                sun = self.lib.lighting_defaults(strata.LIGHTING_SUN)
                sun.time_of_day = 0.32
                sun.fog = 0
                sun.shadow_distance = distance
                engine.set_lighting(sun)
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.submit_primitives(items)
                engine.end_frame()
                pixels = engine.read_pixels()[0]
                return sum(pixels[i] for i in range(0, len(pixels), 4))

        default, fitted = brightness(150.0), brightness(strata.SHADOW_DISTANCE_FIT)
        self.assertLess(fitted, default)  # the far tower's shadow is there
        with self.assertRaises(strata.StrataError) as caught:
            with strata.Engine(self.lib, 16, 16) as engine:
                bad = self.lib.lighting_defaults(strata.LIGHTING_SUN)
                bad.shadow_distance = -1.0
                engine.set_lighting(bad)
        self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)

    def test_instanced_mesh_draws_what_one_mesh_per_copy_draws(self):
        """ABI 1.22: one instanced mesh with N (model, tint) copies draws the
        pixels N ordinary meshes with those model matrices and colours draw,
        lit by the sun with shadows, in one draw call a pass."""
        if not self.lib.has("strata_add_instanced_mesh"):
            self.skipTest("library older than ABI 1.22")
        # A unit tetrahedron-ish spike, wound counter-clockwise from outside.
        spike = dict(positions=[-0.5, 0, -0.5, 0.5, 0, -0.5, 0.5, 0, 0.5, -0.5, 0, 0.5, 0, 1.5, 0],
                     indices=[0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4, 0, 3, 2, 0, 2, 1])

        def model(x, z, spin, scale):
            c, s = math.cos(math.radians(spin)) * scale, math.sin(math.radians(spin)) * scale
            return [c, 0, -s, 0, 0, scale, 0, 0, s, 0, c, 0, x, 0, z, 1]

        copies = [(model(x * 2.0 - 3, z * 2.0 - 2, 37 * (x + 3 * z), 0.8 + 0.1 * x),
                   (0.4 + 0.15 * x, 0.9 - 0.1 * z, 0.5 + 0.1 * z)) for x in range(4) for z in range(3)]
        ground = strata.RenderItem(strata.PRIMITIVE_CUBE, (0, -0.5, 0), (20, 1, 20), (0.6, 0.6, 0.6, 1))
        base = (0.8, 0.7, 0.6)

        def draw(build):
            with strata.Engine(self.lib, 96, 64) as engine:
                engine.set_camera(self.lib.look_at((0, 6, 9), (0, 0, 0), fov_y_degrees=50, aspect=96 / 64,
                                                   far_plane=60))
                engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_SUN))
                build(engine)
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.submit_primitives([ground])
                engine.end_frame()
                return engine.read_pixels()[0], engine.frame_stats().draw_calls

        def baked(engine):
            for m, tint in copies:
                mesh = engine.add_mesh(color=tuple(base[i] * tint[i] for i in range(3)) + (1,), **spike)
                engine.set_mesh_transform(mesh, m)

        def instanced(engine):
            mesh = engine.add_instanced_mesh(len(copies) + 4, color=base + (1,), **spike)
            engine.set_mesh_instances(mesh, copies)

        (want, baked_draws), (got, instanced_draws) = draw(baked), draw(instanced)
        # The normal goes through a cofactor matrix on the GPU rather than an
        # inverse transpose on the CPU, so allow a step of rounding.
        worst = max(abs(a - b) for a, b in zip(want, got))
        self.assertLessEqual(worst, 2)
        self.assertGreater(len(set(got[i] for i in range(0, len(got), 4))), 8)  # the copies are there
        self.assertLess(instanced_draws, baked_draws)

    def test_instanced_mesh_takes_a_material_with_alpha_cutout(self):
        """ABI 1.22 with 1.20: an instanced mesh honours its material, so an
        alpha cutout drops the transparent half of its texture, as for an
        ordinary mesh (the opaque and shadow passes use instanced variants)."""
        if not (self.lib.has("strata_add_instanced_mesh") and self.lib.has("strata_set_mesh_material")):
            self.skipTest("library older than ABI 1.22")
        quad = dict(positions=[-4, -4, 0, 4, -4, 0, 4, 4, 0, -4, 4, 0], indices=[0, 1, 2, 0, 2, 3],
                    uvs=[0, 1, 1, 1, 1, 0, 0, 0])
        rgba = bytes([255, 255, 255, 255, 255, 255, 255, 0] * 2)  # left opaque, right transparent
        identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
        with strata.Engine(self.lib, 16, 16) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=1, far_plane=50))
            engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
            texture = engine.create_texture_rgba8(2, 2, rgba, strata.TEXTURE_NEAREST)
            mesh = engine.add_instanced_mesh(1, color=(1, 1, 1, 1), texture=texture, **quad)
            engine.set_mesh_instances(mesh, [(identity, (1, 1, 1))])

            def pixel(x, y):
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.end_frame()
                pixels = engine.read_pixels()[0]
                return tuple(pixels[(y * 16 + x) * 4 : (y * 16 + x) * 4 + 3])

            self.assertNotEqual(pixel(11, 8), (0, 0, 0))  # no cutout: both halves drawn
            material = strata.Material()
            material.alpha_cutoff = 0.5
            engine.set_mesh_material(mesh, material)
            self.assertNotEqual(pixel(4, 8), (0, 0, 0))
            self.assertEqual(pixel(11, 8), (0, 0, 0))  # the transparent half is discarded

    def test_instanced_mesh_arguments_hiding_and_picking(self):
        """ABI 1.22: capacity, validation and the mesh-wide calls on an instanced mesh."""
        if not self.lib.has("strata_add_instanced_mesh"):
            self.skipTest("library older than ABI 1.22")
        quad = dict(positions=[-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0], indices=[0, 1, 2, 0, 2, 3])
        identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
        big = [20, 0, 0, 0, 0, 20, 0, 0, 0, 0, 1, 0, 0, 0, -5, 1]
        with strata.Engine(self.lib, 16, 16) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=1, far_plane=50))
            engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))

            def frame():
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.end_frame()
                return set(engine.read_pixels()[0][i] for i in range(0, 16 * 16 * 4, 4))

            def status(call):
                with self.assertRaises(strata.StrataError) as caught:
                    call()
                return caught.exception.status

            mesh = engine.add_instanced_mesh(2, color=(0.9, 0.2, 0.1, 1), **quad)
            self.assertEqual(frame(), {0})  # no instances yet: nothing drawn
            engine.set_mesh_instances(mesh, [(big, (1, 1, 1))])
            self.assertNotIn(0, frame())  # the quad fills the view
            # Instanced meshes are not picked.
            self.assertEqual(engine.raycast_meshes((0, 0, 10), (0, 0, -1)).mesh_id, 0)
            engine.set_mesh_visible(mesh, False)
            self.assertEqual(frame(), {0})
            engine.set_mesh_visible(mesh, True)
            self.assertNotIn(0, frame())
            bad = strata.ERROR_INVALID_ARGUMENT
            self.assertEqual(status(lambda: engine.set_mesh_instances(mesh, [(identity, (1, 1, 1))] * 3)), bad)
            singular = list(identity)
            singular[0] = 0
            self.assertEqual(status(lambda: engine.set_mesh_instances(mesh, [(identity, (1, 1, 1)),
                                                                             (singular, (1, 1, 1))])), bad)
            self.assertEqual(status(lambda: engine.set_mesh_instances(mesh, [(identity, (-1, 1, 1))])), bad)
            self.assertNotIn(0, frame())  # a refused call keeps the old instances
            plain = engine.add_mesh(**quad)
            self.assertEqual(status(lambda: engine.set_mesh_instances(plain, [])), bad)
            with self.assertRaises(ValueError):
                engine.add_instanced_mesh(0, **quad)
            self.assertEqual(status(lambda: engine.add_instanced_mesh(1, flags=strata.MESH_TRANSLUCENT, **quad)), bad)
            self.assertEqual(status(lambda: engine.add_mesh(max_instances=strata.MAX_MESH_INSTANCES + 1, **quad)),
                             bad)
            engine.remove_mesh(plain)
            engine.set_mesh_instances(mesh, [])
            self.assertEqual(frame(), {0})
            engine.remove_mesh(mesh)

    def test_abi_1_24_overlay_order_layers_rects_and_text_as_submitted(self):
        if not self.lib.has("strata_set_overlay_order"):
            self.skipTest("library older than ABI 1.24")

        def draw(engine, order=None):
            if order is not None:
                engine.set_overlay_order(order)
            engine.begin_frame(clear_color=(0, 0, 0, 1))
            engine.submit_text([strata.Text(0, 0, 32, 0, (1, 1, 1, 1), b"#")])  # a solid-ish white block glyph
            engine.submit_rects([strata.Rect(0, 0, 64, 64, (1, 0, 0, 1))])  # after the text
            engine.end_frame()
            rgba, w, _h = engine.read_pixels()
            return [tuple(rgba[(y * w + x) * 4:(y * w + x) * 4 + 3]) for y in range(0, 32, 4) for x in range(0, 32, 4)]

        with strata.Engine(self.lib, 96, 64) as engine:
            engine.set_camera(self.lib.look_at((0, 0, 10), (0, 0, 0), fov_y_degrees=60, aspect=96 / 64))
            engine.set_lighting(self.lib.lighting_defaults(strata.LIGHTING_LEGACY))
            default = draw(engine)
            self.assertTrue(any(px != (255, 0, 0) for px in default), "text sits over the rectangle by default")
            self.assertEqual(draw(engine, strata.OVERLAY_ORDER_RECTS_FIRST), default)
            layered = draw(engine, strata.OVERLAY_ORDER_SUBMISSION)
            self.assertEqual(set(layered), {(255, 0, 0)}, "the later rectangle covers the text")
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_overlay_order(7)
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)
            self.assertEqual(draw(engine), layered)  # the bad call changed nothing

    def test_ambient_and_sun_levels(self):
        """ABI 1.16: the defaults draw the same bytes; a lift and a dim sun change them."""
        ground = strata.RenderItem(strata.PRIMITIVE_CUBE, (0, -0.5, 0), (20, 1, 20), (0.6, 0.6, 0.6, 1))
        block = strata.RenderItem(strata.PRIMITIVE_CUBE, (0, 1, 0), (2, 2, 2), (0.8, 0.5, 0.3, 1))
        items = (strata.RenderItem * 2)(ground, block)

        def draw(engine, levels=None):
            if levels:
                levels(engine)
            for _ in range(2):
                engine.begin_frame(clear_color=(0, 0, 0, 1))
                engine.submit_primitives(items)
                engine.end_frame()
            return engine.read_pixels()[0]

        def mean(rgba):
            return sum(rgba[i] + rgba[i + 1] + rgba[i + 2] for i in range(0, len(rgba), 4)) / len(rgba)

        with strata.Engine(self.lib, 96, 64) as engine:
            engine.set_camera(self.lib.look_at((6, 5, 8), (0, 0.5, 0), fov_y_degrees=50, aspect=96 / 64))
            lighting = self.lib.lighting_defaults(strata.LIGHTING_SUN)
            lighting.time_of_day = 0.35
            lighting.cascade_count = 0
            engine.set_lighting(lighting)
            before = draw(engine)
            same = draw(engine, lambda e: (e.set_ambient((1, 1, 1), (0, 0, 0)), e.set_sun_intensity(1, (1, 1, 1))))
            self.assertEqual(bytes(before), bytes(same))
            lifted = draw(engine, lambda e: e.set_ambient(lift=(0.3, 0.3, 0.3)))
            self.assertGreater(mean(lifted), mean(before) + 5)
            dimmed = draw(engine, lambda e: (e.set_ambient(), e.set_sun_intensity(0.2)))
            self.assertLess(mean(dimmed), mean(before) - 5)
            engine.set_lighting(lighting)  # the levels stay across set_lighting
            self.assertEqual(bytes(draw(engine)), bytes(dimmed))
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_ambient(tint=(1, 1, -1))
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_ARGUMENT)
            with self.assertRaises(strata.StrataError):
                engine.set_sun_intensity(float("nan"))
            engine.set_sun_intensity()
            self.assertEqual(bytes(draw(engine)), bytes(before))  # nothing else had changed

    def test_errors_carry_status_and_text(self):
        with strata.Engine(self.lib, 32, 32) as engine:
            with self.assertRaises(strata.StrataError) as caught:
                engine.end_frame()  # no begin_frame
            self.assertEqual(caught.exception.status, strata.ERROR_INVALID_STATE)
            self.assertIn("begin_frame", str(caught.exception))
            with self.assertRaises(strata.StrataError) as caught:
                engine.set_relative_mouse_mode(True)  # headless: a window-only call
            self.assertEqual(caught.exception.status, strata.ERROR_UNSUPPORTED)
            if self.lib.has("strata_set_fullscreen"):  # ABI 1.17
                with self.assertRaises(strata.StrataError) as caught:
                    engine.set_fullscreen(True)  # headless: a window-only call
                self.assertEqual(caught.exception.status, strata.ERROR_UNSUPPORTED)
                self.assertFalse(engine.fullscreen())
                self.assertEqual(engine.drawable_size(), (32, 32))  # nothing changed
        with self.assertRaises(strata.StrataError):
            engine.end_frame()  # closed


if __name__ == "__main__":
    unittest.main()
