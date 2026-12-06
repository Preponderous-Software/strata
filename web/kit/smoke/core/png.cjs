// web/kit/smoke core: reading a screenshot (docs/WEB.md, "The web kit").
// Pure: bytes in, numbers out (zlib's inflate is the only library call).
//
// decodePng is the one PNG decoder of the web kit's browser tools;
// web/kit/testing/lib.cjs takes it from here.
'use strict';
const zlib = require('zlib');

// A minimal PNG decoder: 8-bit greyscale, RGB or RGBA, not interlaced, which
// is what Chromium writes. Returns {width, height, channels, pixels}.
function decodePng(buf) {
  if (buf.readUInt32BE(0) !== 0x89504e47) throw new Error('not a PNG');
  let off = 8, width = 0, height = 0, depth = 0, type = 0, interlace = 0;
  const idat = [];
  while (off < buf.length) {
    const len = buf.readUInt32BE(off), kind = buf.toString('latin1', off + 4, off + 8);
    const body = buf.subarray(off + 8, off + 8 + len);
    if (kind === 'IHDR') {
      width = body.readUInt32BE(0); height = body.readUInt32BE(4);
      depth = body[8]; type = body[9]; interlace = body[12];
    } else if (kind === 'IDAT') idat.push(body);
    else if (kind === 'IEND') break;
    off += 12 + len;
  }
  const channels = { 0: 1, 2: 3, 4: 2, 6: 4 }[type];
  if (depth !== 8 || !channels || interlace) throw new Error(`unsupported PNG (depth ${depth}, type ${type}, interlace ${interlace})`);
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const stride = width * channels, out = Buffer.alloc(stride * height);
  for (let y = 0; y < height; y++) {
    const f = raw[y * (stride + 1)], src = y * (stride + 1) + 1, dst = y * stride;
    for (let x = 0; x < stride; x++) {
      const a = x >= channels ? out[dst + x - channels] : 0;
      const b = y ? out[dst - stride + x] : 0;
      const c = x >= channels && y ? out[dst - stride + x - channels] : 0;
      let v = raw[src + x];
      if (f === 1) v += a;
      else if (f === 2) v += b;
      else if (f === 3) v += (a + b) >> 1;
      else if (f === 4) {
        const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
        v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      }
      out[dst + x] = v & 255;
    }
  }
  return { width, height, channels, pixels: out };
}

// How many distinct colours a screenshot holds, each channel quantised to 4
// bits and every pixel counted: the games' test that a canvas is not one flat
// colour. A greyscale PNG (with or without alpha) counts its greys.
function colourCount(png) {
  const img = decodePng(png), p = img.pixels, grey = img.channels < 3;
  const seen = new Set();
  for (let i = 0; i < p.length; i += img.channels) {
    const r = p[i], g = grey ? r : p[i + 1], b = grey ? r : p[i + 2];
    seen.add(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
  }
  return seen.size;
}

module.exports = { decodePng, colourCount };
