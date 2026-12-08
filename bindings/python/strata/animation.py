"""Animated output from a headless engine: a GIF writer and an ffmpeg pipe.

Both take the frames `Engine.read_pixels()` returns, `(rgba_bytes, width,
height)`, and need nothing beyond the Python standard library (ffmpeg is used
only by FramePipe, and only when it is installed):

    frames = []
    for angle in range(0, 360, 10):
        ...                       # set the camera, begin_frame, end_frame
        frames.append(engine.read_pixels())
    strata.write_gif(frames, "orbit.gif", fps=24, colors=128)

    with strata.FramePipe("orbit.mp4", fps=30) as pipe:
        pipe.write(engine.read_pixels())

write_gif builds one palette (median cut) from frames sampled across the
whole animation and uses it for every frame, with no dithering, so colours
do not flicker between frames and flat areas compress well. Each frame after
the first is stored as the smallest rectangle that changed, with unchanged
pixels transparent. Render at the size the GIF will have: `width` only
shrinks by picking nearest pixels.
"""

from __future__ import annotations

import shutil
import struct
import subprocess
from typing import Iterable, List, Optional, Sequence, Tuple

__all__ = ["FramePipe", "write_gif"]

Frame = Tuple[bytes, int, int]  # what Engine.read_pixels() returns


def _check_frame(frame: Frame) -> Frame:
    rgba, width, height = frame
    if width < 1 or height < 1 or len(rgba) != width * height * 4:
        raise ValueError("a frame is (rgba bytes, width, height) with width * height * 4 bytes")
    return rgba, width, height


def _shrink(rgba: bytes, width: int, height: int, new_width: int) -> Frame:
    """Nearest-pixel shrink to new_width, keeping the aspect ratio."""
    new_height = max(1, round(height * new_width / width))
    columns = [min(width - 1, (x * width) // new_width) * 4 for x in range(new_width)]
    out = bytearray()
    for y in range(new_height):
        row = min(height - 1, (y * height) // new_height) * width * 4
        for c in columns:
            out += rgba[row + c : row + c + 4]
    return bytes(out), new_width, new_height


# --------------------------------------------------------------- the palette


def _widest(box: List[Tuple[int, int, int]]) -> Tuple[int, int]:
    """(spread, channel) of the channel with the widest range in a box."""
    best = (0, 0)
    for channel in range(3):
        values = [p[channel] for p in box]
        spread = max(values) - min(values)
        if spread > best[0]:
            best = (spread, channel)
    return best


def _median_cut(pixels: List[Tuple[int, int, int]], colors: int) -> List[Tuple[int, int, int]]:
    """A palette of at most `colors` entries from (r, g, b) samples, by
    repeatedly splitting the box with the widest channel range at its median."""
    boxes = [(pixels, _widest(pixels))]
    while len(boxes) < colors:
        index = max(range(len(boxes)), key=lambda i: boxes[i][1][0] if len(boxes[i][0]) > 1 else -1)
        box, (spread, channel) = boxes[index]
        if len(box) < 2 or spread == 0:
            break
        boxes.pop(index)
        box = sorted(box, key=lambda p: p[channel])
        middle = len(box) // 2
        for half in (box[:middle], box[middle:]):
            boxes.append((half, _widest(half)))
    palette = []
    for box, _ in boxes:
        count = len(box)
        palette.append(tuple((sum(p[c] for p in box) + count // 2) // count for c in range(3)))
    return palette


class _Lookup(dict):
    """(r, g, b) -> palette index. A palette colour maps to itself; any other
    colour to the nearest entry, worked out once for each 5-bit-a-channel cell
    (so a gradient of thousands of colours costs thousands of searches, not
    one per pixel)."""

    def __init__(self, palette: Sequence[Tuple[int, int, int]]):
        super().__init__()
        self.palette = palette
        self.cells = {}
        for index in reversed(range(len(palette))):
            self[palette[index]] = index

    def __missing__(self, rgb: Tuple[int, int, int]) -> int:
        r, g, b = rgb
        cell = (r >> 3, g >> 3, b >> 3)
        index = self.cells.get(cell)
        if index is None:
            best, best_distance = 0, 1 << 30
            for candidate, (pr, pg, pb) in enumerate(self.palette):
                distance = (r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
                if distance < best_distance:
                    best, best_distance = candidate, distance
            index = self.cells[cell] = best
        self[rgb] = index
        return index


def _rgb_triples(rgba: bytes):
    return zip(rgba[0::4], rgba[1::4], rgba[2::4])


def _make_palette(frames: Sequence[Frame], colors: int) -> List[Tuple[int, int, int]]:
    """One palette for the whole animation: up to ~16k pixels from each of up
    to five frames spread over it, de-duplicated so rare colours count."""
    picks = sorted({round(i * (len(frames) - 1) / 4) for i in range(5)}) if len(frames) > 1 else [0]
    seen = {}
    for pick in picks:
        rgba = frames[pick][0]
        stride = max(1, (len(rgba) // 4) // 16384)
        for rgb in list(_rgb_triples(rgba))[::stride]:
            seen[rgb] = seen.get(rgb, 0) + 1
    # Weight by (damped) frequency: repeat a colour up to a few times.
    samples = []
    for rgb, count in seen.items():
        samples.extend([rgb] * min(4, 1 + count // 64))
    return _median_cut(samples, colors)


# ------------------------------------------------------------------ the LZW


def _lzw(indices: bytes, min_code_size: int) -> bytes:
    """GIF's variable-width LZW of palette indices, as data sub-blocks' payload."""
    clear = 1 << min_code_size
    end = clear + 1
    out = bytearray()
    bit_buffer = 0
    bit_count = 0

    def emit(code: int, width: int) -> None:
        nonlocal bit_buffer, bit_count
        bit_buffer |= code << bit_count
        bit_count += width
        while bit_count >= 8:
            out.append(bit_buffer & 0xFF)
            bit_buffer >>= 8
            bit_count -= 8

    width = min_code_size + 1
    next_code = end + 1
    table = {}
    emit(clear, width)
    prefix = -1
    for value in indices:
        if prefix < 0:
            prefix = value
            continue
        key = (prefix << 8) | value
        code = table.get(key)
        if code is not None:
            prefix = code
            continue
        emit(prefix, width)
        if next_code < 4096:
            table[key] = next_code
            if next_code == (1 << width) and width < 12:
                width += 1
            next_code += 1
        else:
            emit(clear, width)
            table.clear()
            width = min_code_size + 1
            next_code = end + 1
        prefix = value
    if prefix >= 0:
        emit(prefix, width)
    emit(end, width)
    if bit_count:
        out.append(bit_buffer & 0xFF)
    return bytes(out)


def _sub_blocks(data: bytes) -> bytes:
    out = bytearray()
    for start in range(0, len(data), 255):
        chunk = data[start : start + 255]
        out.append(len(chunk))
        out += chunk
    out.append(0)
    return bytes(out)


# ------------------------------------------------------------------ the GIF


def write_gif(
    frames: Iterable[Frame],
    path: str,
    fps: float = 24.0,
    width: Optional[int] = None,
    colors: int = 128,
    loop: int = 0,
) -> int:
    """Writes `frames` (each `(rgba bytes, width, height)`, as
    Engine.read_pixels returns, all the same size) to a GIF at `path`, played
    at `fps`. `width` shrinks every frame to that width (nearest pixels; it
    never enlarges); `colors` is the palette size, 2 to 255 (one entry is kept
    for the transparent pixels of changed-rectangle frames); `loop` is how
    many times it repeats, 0 for always. Returns the file's size in bytes.
    Alpha is ignored. Smaller `colors` and `width` make smaller files."""
    frames = [_check_frame(f) for f in frames]
    if not frames:
        raise ValueError("write_gif needs at least one frame")
    if not 2 <= colors <= 255:
        raise ValueError("colors must be 2 to 255")
    if not fps > 0:
        raise ValueError("fps must be positive")
    if not 0 <= loop <= 65535:
        raise ValueError("loop must be 0 to 65535")
    size = frames[0][1:]
    if any(f[1:] != size for f in frames):
        raise ValueError("every frame must have the same size")
    if width is not None:
        if width < 1:
            raise ValueError("width must be positive")
        if width < size[0]:
            frames = [_shrink(*f, width) for f in frames]
    out_width, out_height = frames[0][1], frames[0][2]
    if out_width > 65535 or out_height > 65535:
        raise ValueError("a GIF is at most 65535 pixels across")

    palette = _make_palette(frames, colors)
    transparent = len(palette)  # one past the real entries
    table_bits = max(1, transparent.bit_length())  # room for the transparent entry too
    table_size = 1 << table_bits
    lookup = _Lookup(palette)

    delay = max(2, round(100.0 / fps))  # viewers treat 0 and 1 as ~10 fps
    out = bytearray(b"GIF89a")
    out += struct.pack("<HHBBB", out_width, out_height, 0x80 | 0x70 | (table_bits - 1), 0, 0)
    flat = [c for rgb in palette for c in rgb] + [0, 0, 0]
    flat += [0] * (table_size * 3 - len(flat))
    out += bytes(flat)
    out += b"\x21\xFF\x0BNETSCAPE2.0\x03\x01" + struct.pack("<H", loop) + b"\x00"

    previous: Optional[bytes] = None  # the last frame's palette indices
    for rgba, _, _ in frames:
        indices = bytes(map(lookup.__getitem__, _rgb_triples(rgba)))
        left, top, right, bottom = 0, 0, out_width, out_height
        data = indices
        use_transparent = False
        if previous is not None:
            changed_rows = [y for y in range(out_height)
                            if indices[y * out_width : (y + 1) * out_width] != previous[y * out_width : (y + 1) * out_width]]
            if not changed_rows:
                left, top, right, bottom = 0, 0, 1, 1
                data = bytes([transparent])
                use_transparent = True
            else:
                top, bottom = changed_rows[0], changed_rows[-1] + 1
                columns = [x for x in range(out_width)
                           if any(indices[y * out_width + x] != previous[y * out_width + x] for y in changed_rows)]
                left, right = columns[0], columns[-1] + 1
                rows = bytearray()
                for y in range(top, bottom):
                    for x in range(left, right):
                        i = y * out_width + x
                        rows.append(transparent if indices[i] == previous[i] else indices[i])
                data = bytes(rows)
                use_transparent = True
        out += b"\x21\xF9\x04" + bytes([(1 if use_transparent else 0) | (1 << 2)])  # keep: do not dispose
        out += struct.pack("<HBB", delay, transparent if use_transparent else 0, 0)
        out += b"\x2C" + struct.pack("<HHHHB", left, top, right - left, bottom - top, 0)
        min_code_size = max(2, table_bits)
        out += bytes([min_code_size]) + _sub_blocks(_lzw(data, min_code_size))
        previous = indices
    out += b"\x3B"
    with open(path, "wb") as handle:
        handle.write(out)
    return len(out)


# ------------------------------------------------------------------- ffmpeg


class FramePipe:
    """Feeds raw frames to an ffmpeg process that writes a video (or any file
    ffmpeg can make from the extension: .mp4, .webm, .gif). ffmpeg must be on
    the PATH, or named by `ffmpeg`; a missing one raises FileNotFoundError at
    construction. Frames are `(rgba bytes, width, height)` like Engine.read_pixels
    returns, all the same size; the first fixes it. `extra_args` go before the
    output path (for example `["-crf", "20"]`). The output is yuv420p, so both
    sides of an mp4 are made even.

        with strata.FramePipe("orbit.mp4", fps=30) as pipe:
            for ...: pipe.write(engine.read_pixels())
    """

    def __init__(self, path: str, fps: float = 30.0, ffmpeg: str = "ffmpeg",
                 extra_args: Sequence[str] = ()):
        if not fps > 0:
            raise ValueError("fps must be positive")
        self._executable = shutil.which(ffmpeg)
        if self._executable is None:
            raise FileNotFoundError("ffmpeg was not found on the PATH; write_gif needs no ffmpeg")
        self._path = path
        self._fps = fps
        self._extra = list(extra_args)
        self._process: Optional["subprocess.Popen[bytes]"] = None
        self._size: Optional[Tuple[int, int]] = None
        self.frames_written = 0

    def write(self, frame: Frame) -> None:
        rgba, width, height = _check_frame(frame)
        if self._process is None:
            self._size = (width, height)
            command = [self._executable, "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgba",
                       "-s", "%dx%d" % (width, height), "-r", repr(float(self._fps)), "-i", "-",
                       "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2,format=yuv420p"
                       if self._path.lower().endswith((".mp4", ".mov", ".m4v")) else "null",
                       *self._extra, self._path]
            self._process = subprocess.Popen(command, stdin=subprocess.PIPE)
        elif (width, height) != self._size:
            raise ValueError("every frame must have the size of the first")
        assert self._process.stdin is not None
        self._process.stdin.write(rgba)
        self.frames_written += 1

    def close(self) -> None:
        """Ends the stream and waits for ffmpeg; raises RuntimeError if it failed."""
        process, self._process = self._process, None
        if process is None:
            return
        assert process.stdin is not None
        process.stdin.close()
        code = process.wait()
        if code != 0:
            raise RuntimeError("ffmpeg exited with status %d" % code)

    def __enter__(self) -> "FramePipe":
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        if exc_type is None:
            self.close()
        else:  # do not hide the error that is already propagating
            try:
                self.close()
            except Exception:
                pass
