"""strata.write_gif and strata.FramePipe (bindings/python/strata/animation.py).

No library or GL is needed: the frames are made here. The GIF is decoded by a
small independent decoder below (LZW and frame compositing), and by Pillow
too when it is installed.
"""

import os
import stat
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "bindings" / "python"))

import strata  # noqa: E402


def decode_gif(data):
    """Returns (width, height, [composited RGB frames as lists of (r, g, b)], delays, loop)."""
    assert data[:6] == b"GIF89a"
    width, height, flags, _, _ = struct.unpack("<HHBBB", data[6:13])
    pos = 13
    table = []
    if flags & 0x80:
        size = 1 << ((flags & 7) + 1)
        raw = data[pos : pos + size * 3]
        table = [tuple(raw[i : i + 3]) for i in range(0, len(raw), 3)]
        pos += size * 3
    canvas = [(0, 0, 0)] * (width * height)
    frames, delays, loop = [], [], None
    transparent = None
    while True:
        marker = data[pos]
        pos += 1
        if marker == 0x3B:
            break
        if marker == 0x21:
            label = data[pos]
            pos += 1
            blocks = []
            while data[pos]:
                blocks.append(data[pos + 1 : pos + 1 + data[pos]])
                pos += 1 + data[pos]
            pos += 1
            if label == 0xF9:
                gce = blocks[0]
                delays.append(struct.unpack("<H", gce[1:3])[0])
                transparent = gce[3] if gce[0] & 1 else None
            elif label == 0xFF and blocks[0] == b"NETSCAPE2.0":
                loop = struct.unpack("<H", blocks[1][1:3])[0]
            continue
        assert marker == 0x2C
        left, top, w, h, _ = struct.unpack("<HHHHB", data[pos : pos + 9])
        pos += 9
        min_code = data[pos]
        pos += 1
        payload = bytearray()
        while data[pos]:
            payload += data[pos + 1 : pos + 1 + data[pos]]
            pos += 1 + data[pos]
        pos += 1
        indices = lzw_decode(bytes(payload), min_code, w * h)
        for i, value in enumerate(indices):
            if value != transparent:
                canvas[(top + i // w) * width + left + i % w] = table[value]
        frames.append(list(canvas))
    return width, height, frames, delays, loop


def lzw_decode(payload, min_code, count):
    clear, end = 1 << min_code, (1 << min_code) + 1
    bits = int.from_bytes(payload, "little")
    position = 0
    width = min_code + 1
    dictionary = {i: bytes([i]) for i in range(clear)}
    next_code = end + 1
    out = bytearray()
    previous = None
    while True:
        code = (bits >> position) & ((1 << width) - 1)
        position += width
        if code == clear:
            dictionary = {i: bytes([i]) for i in range(clear)}
            next_code, width, previous = end + 1, min_code + 1, None
            continue
        if code == end:
            break
        if previous is None:
            entry = dictionary[code]
        else:
            entry = dictionary[code] if code in dictionary else previous + previous[:1]
            dictionary[next_code] = previous + entry[:1]
            next_code += 1
            if next_code == (1 << width) and width < 12:
                width += 1
        out += entry
        previous = entry
    assert len(out) == count, (len(out), count)
    return out


def frame(width, height, pixel):
    out = bytearray()
    for y in range(height):
        for x in range(width):
            out += bytes(pixel(x, y)) + b"\xff"
    return bytes(out), width, height


class WriteGifTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.path = os.path.join(self.dir.name, "out.gif")

    def rgb(self, f):
        rgba = f[0]
        return list(zip(rgba[0::4], rgba[1::4], rgba[2::4]))

    def test_few_colours_round_trip_exactly_and_moving_parts_are_kept(self):
        frames = [frame(24, 16, lambda x, y, k=k: (200, 30, 30) if abs(x - 4 * k) < 3 and y > 5 else (20, 20, 200))
                  for k in range(5)]
        strata.write_gif(frames, self.path, fps=20, colors=16)
        width, height, decoded, delays, loop = decode_gif(Path(self.path).read_bytes())
        self.assertEqual((width, height, len(decoded), loop), (24, 16, 5, 0))
        self.assertEqual(delays, [5] * 5)
        for want, got in zip(frames, decoded):
            self.assertEqual(self.rgb(want), got)

    def test_a_gradient_is_close_and_every_frame_shares_one_palette(self):
        frames = [frame(64, 32, lambda x, y, k=k: ((x * 4 + k * 8) % 256, y * 8, 128)) for k in range(4)]
        size = strata.write_gif(frames, self.path, fps=10, colors=64)
        self.assertEqual(size, os.path.getsize(self.path))
        _, _, decoded, _, _ = decode_gif(Path(self.path).read_bytes())
        for want, got in zip(frames, decoded):
            worst = max(abs(a - b) for p, q in zip(self.rgb(want), got) for a, b in zip(p, q))
            self.assertLess(worst, 80)
        # No flicker: a pixel that does not change keeps its exact colour.
        still = [frame(8, 8, lambda x, y: (10 * x, 10 * y, 90))] * 3
        strata.write_gif(still, self.path, colors=32)
        _, _, decoded, _, _ = decode_gif(Path(self.path).read_bytes())
        self.assertEqual(decoded[0], decoded[1])
        self.assertEqual(decoded[1], decoded[2])

    def test_many_pixels_fill_the_lzw_table_and_still_decode(self):
        noisy = frame(200, 120, lambda x, y: ((x * 37 + y * 11) % 7 * 30, (x * 13) % 5 * 50, (y * 7) % 3 * 100))
        strata.write_gif([noisy], self.path, colors=255)
        _, _, decoded, _, _ = decode_gif(Path(self.path).read_bytes())
        self.assertEqual(decoded[0], self.rgb(noisy))

    def test_width_shrinks_and_colours_bound_the_palette(self):
        f = frame(40, 20, lambda x, y: (x * 6, y * 12, 0))
        strata.write_gif([f, f], self.path, width=10, colors=4)
        width, height, decoded, _, _ = decode_gif(Path(self.path).read_bytes())
        self.assertEqual((width, height), (10, 5))
        self.assertLessEqual(len(set(decoded[0])), 4)
        strata.write_gif([f], self.path, width=400)  # never enlarges
        self.assertEqual(decode_gif(Path(self.path).read_bytes())[:2], (40, 20))

    def test_bad_arguments(self):
        f = frame(4, 4, lambda x, y: (0, 0, 0))
        for kwargs in ({"colors": 1}, {"colors": 256}, {"fps": 0}, {"width": 0}, {"loop": -1}):
            with self.assertRaises(ValueError, msg=str(kwargs)):
                strata.write_gif([f], self.path, **kwargs)
        with self.assertRaises(ValueError):
            strata.write_gif([], self.path)
        with self.assertRaises(ValueError):
            strata.write_gif([(b"\0" * 7, 2, 2)], self.path)
        with self.assertRaises(ValueError):
            strata.write_gif([f, frame(5, 4, lambda x, y: (0, 0, 0))], self.path)

    def test_pillow_reads_it_when_installed(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("Pillow is not installed")
        frames = [frame(30, 20, lambda x, y, k=k: (x * 8, 40 * k, y * 12)) for k in range(3)]
        strata.write_gif(frames, self.path, fps=25, colors=96)
        with Image.open(self.path) as image:
            self.assertEqual((image.size, image.n_frames), ((30, 20), 3))
            image.seek(2)
            self.assertEqual(image.convert("RGB").size, (30, 20))


class FramePipeTest(unittest.TestCase):
    def test_a_missing_ffmpeg_is_reported_at_construction(self):
        with self.assertRaises(FileNotFoundError):
            strata.FramePipe("x.mp4", ffmpeg="definitely-not-ffmpeg-here")

    @unittest.skipIf(os.name == "nt", "the stand-in ffmpeg is a POSIX script")
    def test_frames_reach_the_process_and_a_failure_is_raised(self):
        with tempfile.TemporaryDirectory() as directory:
            fake = os.path.join(directory, "fake-ffmpeg")
            Path(fake).write_text(
                '#!%s\nimport sys\nopen(sys.argv[-1], "wb").write(sys.stdin.buffer.read())\n' % sys.executable)
            os.chmod(fake, os.stat(fake).st_mode | stat.S_IEXEC)
            out = os.path.join(directory, "frames.raw")
            f = frame(4, 2, lambda x, y: (x, y, 7))
            with strata.FramePipe(out, fps=12, ffmpeg=fake) as pipe:
                pipe.write(f)
                pipe.write(f)
                with self.assertRaises(ValueError):
                    pipe.write(frame(2, 2, lambda x, y: (0, 0, 0)))
            self.assertEqual(Path(out).read_bytes(), f[0] * 2)

            failing = os.path.join(directory, "failing-ffmpeg")
            Path(failing).write_text('#!%s\nimport sys\nsys.stdin.buffer.read()\nsys.exit(3)\n' % sys.executable)
            os.chmod(failing, os.stat(failing).st_mode | stat.S_IEXEC)
            pipe = strata.FramePipe(out, ffmpeg=failing)
            pipe.write(f)
            with self.assertRaises(RuntimeError):
                pipe.close()


if __name__ == "__main__":
    unittest.main()
