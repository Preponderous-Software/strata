"""Renders a small scene from a headless engine and writes an orbiting GIF.

    STRATA_NATIVE_DIR=build python3 examples/python/orbit_gif.py orbit.gif

Needs only the Python standard library and a libstrata. Pass a .mp4 or .webm
name instead (with ffmpeg on the PATH) to stream the frames to ffmpeg.
"""

import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "bindings" / "python"))

import strata  # noqa: E402

WIDTH, HEIGHT, FRAMES = 320, 180, 36


def scene():
    items = [strata.RenderItem(strata.PRIMITIVE_CUBE, (0, -0.5, 0), (14, 1, 14), (0.35, 0.55, 0.3, 1))]
    for i in range(7):
        angle = i * 2 * math.pi / 7
        items.append(strata.RenderItem(strata.PRIMITIVE_CYLINDER, (4 * math.cos(angle), 1.0, 4 * math.sin(angle)),
                                       (1.0, 1.0 + 0.2 * i, 1.0), (0.8, 0.35 + 0.08 * i, 0.3, 1)))
    items.append(strata.RenderItem(strata.PRIMITIVE_SPHERE, (0, 1.5, 0), (2.5, 2.5, 2.5), (0.9, 0.85, 0.5, 1)))
    return items


def main(path):
    lib = strata.load()
    items = scene()
    frames = []
    with strata.Engine(lib, WIDTH, HEIGHT) as engine:
        engine.set_lighting(lib.lighting_defaults(strata.LIGHTING_SUN))
        for k in range(FRAMES):
            angle = k * 2 * math.pi / FRAMES
            eye = (11 * math.cos(angle), 6, 11 * math.sin(angle))
            engine.set_camera(lib.look_at(eye, (0, 1, 0), fov_y_degrees=50, aspect=WIDTH / HEIGHT, far_plane=80))
            engine.begin_frame(clear_color=(0.5, 0.7, 0.95, 1))
            engine.submit_primitives(items)
            engine.end_frame()
            frames.append(engine.read_pixels())
    if path.lower().endswith(".gif"):
        size = strata.write_gif(frames, path, fps=18, colors=96)
        print("wrote %s: %d frames, %d bytes" % (path, len(frames), size))
    else:
        with strata.FramePipe(path, fps=18) as pipe:
            for frame in frames:
                pipe.write(frame)
        print("wrote %s: %d frames" % (path, len(frames)))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "orbit.gif")
