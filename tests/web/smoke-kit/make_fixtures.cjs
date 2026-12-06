#!/usr/bin/env node
// Writes the synthetic PNG fixtures of tests/web/strata_smoke_kit_js.cjs into
// this directory. Its own small encoder (not the decoder under test): every
// row of the filter fixtures uses the PNG filter numbered by the row, so the
// decoder's five filters are each checked. The pixel at (x, y), channel c,
// is pixel(x, y, c) below; the test computes the same values.
//
//   node tests/web/smoke-kit/make_fixtures.cjs
//
// chromium.png beside them is a real Chromium screenshot (see the test).
'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

const pixel = (x, y, c) => (x * 37 + y * 91 + c * 53 + x * y * 7) & 255;

const CRC = new Int32Array(256).map((_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c;
});
const crc32 = (buf) => {
  let c = -1;
  for (const b of buf) c = CRC[(c ^ b) & 255] ^ (c >>> 8);
  return (c ^ -1) >>> 0;
};
const chunk = (type, body) => {
  const len = Buffer.alloc(4), crc = Buffer.alloc(4), tb = Buffer.concat([Buffer.from(type, 'latin1'), body]);
  len.writeUInt32BE(body.length);
  crc.writeUInt32BE(crc32(tb));
  return Buffer.concat([len, tb, crc]);
};
const paeth = (a, b, c) => {
  const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
};

// width x height, colour type (0 grey, 2 RGB, 6 RGBA), value(x, y, c), filter(y).
function png(width, height, type, value, filter, interlace = 0) {
  const ch = { 0: 1, 2: 3, 6: 4 }[type], stride = width * ch;
  const rows = [];
  for (let y = 0; y < height; y++) {
    const f = filter(y), cur = [], prev = [];
    for (let i = 0; i < stride; i++) {
      cur.push(value(Math.floor(i / ch), y, i % ch));
      prev.push(y ? value(Math.floor(i / ch), y - 1, i % ch) : 0);
    }
    const out = [f];
    for (let i = 0; i < stride; i++) {
      const a = i >= ch ? cur[i - ch] : 0, b = prev[i], c = i >= ch ? prev[i - ch] : 0;
      const pred = [0, a, b, (a + b) >> 1, paeth(a, b, c)][f];
      out.push((cur[i] - pred) & 255);
    }
    rows.push(Buffer.from(out));
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0); ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8; ihdr[9] = type; ihdr[12] = interlace;
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]), chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(Buffer.concat(rows))), chunk('IEND', Buffer.alloc(0))]);
}

const out = (name, buf) => fs.writeFileSync(path.join(__dirname, name), buf);
out('filters-rgba.png', png(9, 5, 6, pixel, (y) => y));
out('filters-rgb.png', png(9, 5, 2, pixel, (y) => y));
out('filters-grey.png', png(7, 5, 0, pixel, (y) => 4 - y));
out('flat.png', png(16, 16, 6, (x, y, c) => [200, 120, 40, 255][c], (y) => y % 5));
out('interlaced.png', png(4, 4, 6, pixel, () => 0, 1));
