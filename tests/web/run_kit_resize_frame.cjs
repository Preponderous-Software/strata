#!/usr/bin/env node
// A strata-kit.js canvas whose stage is resized is never shown cleared.
//
//   node tests/web/run_kit_resize_frame.cjs <kit-example-out>
//
// <kit-example-out> holds example.js/.wasm from web/kit/build-kit.sh
// web/kit/example/kit.conf. The page (tests/web/kit-resize-frame/) runs that
// scene through web/kit/strata-kit.js (this tree's, not the copy in the
// build) in a stage the test resizes. Setting a canvas's size clears it, and
// a ResizeObserver runs after the frame's requestAnimationFrame callbacks, so
// a kit that set the drawing buffer's size from its ResizeObserver showed a
// cleared (black) canvas for a frame whenever the stage changed size after
// the kit's frame had drawn: from a later requestAnimationFrame callback or
// from the page's own ResizeObserver. While its loop runs, the kit now sizes
// the buffer only at the start of the frame that draws it. Checks, at a
// device pixel ratio of 1 and 2 (?quality=1 pins the quality, so slow
// frames in a software renderer never lower the pixel density):
//
//   - no painted frame is a cleared canvas, and an observer that runs after
//     the kit's sees a drawn canvas at every resize, whichever way the stage
//     was resized (a later requestAnimationFrame callback, the page's
//     ResizeObserver, a task between frames);
//   - after the next frames the buffer is the stage's size times the device
//     pixel ratio, and the engine drew at that size (sk_stats);
//   - with ?drive=1 (no loop: tools draw with kit.drive), the buffer still
//     takes the new size from the kit's ResizeObserver, as before.
//
// Needs Playwright (npm install playwright@1.61.1; npx playwright install chromium).
// Exit code 0 when every check passed.
'use strict';
const fs = require('fs');
const http = require('http');
const path = require('path');
const { chromium } = require('playwright');

const outArg = process.argv[2];
if (!outArg) {
  console.error('usage: run_kit_resize_frame.cjs <kit-example-out>');
  process.exit(2);
}
const outDir = path.resolve(outArg);
const pageDir = path.join(__dirname, 'kit-resize-frame');
const kitJs = path.join(__dirname, '..', '..', 'web', 'kit', 'strata-kit.js');
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = http.createServer((req, res) => {
  const name = decodeURIComponent(new URL(req.url, 'http://x').pathname).replace(/^\/+/, '');
  const file = name === 'index.html' ? path.join(pageDir, name)
    : name === 'strata-kit.js' ? kitJs
    : ['example.js', 'example.wasm'].includes(name) ? path.join(outDir, name) : null;
  if (!file || !fs.existsSync(file)) {
    res.writeHead(404);
    res.end();
    return;
  }
  res.writeHead(200, { 'Content-Type': types[path.extname(file)] || 'application/octet-stream' });
  fs.createReadStream(file).pipe(res);
});

let failures = 0;
const check = (ok, what) => {
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`);
  if (!ok) failures++;
};

(async () => {
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
  const browser = await chromium.launch({
    args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'],
  });
  try {
    for (const dpr of [1, 2]) {
      await run(browser, dpr);
      await driven(browser, dpr);
    }
  } finally {
    await browser.close();
    server.close();
  }
  console.log(failures ? `${failures} check(s) failed` : 'all checks passed');
  process.exit(failures ? 1 : 0);
})().catch((e) => {
  console.error(e);
  process.exit(1);
});

async function open(browser, dpr, query) {
  const page = await browser.newPage({ viewport: { width: 800, height: 600 }, deviceScaleFactor: dpr });
  const errors = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  page.on('console', (m) => { if (!/^strata-kit: frames are/.test(m.text())) console.log('page: ' + m.text()); });
  await page.goto(`http://127.0.0.1:${server.address().port}/index.html${query}`, { waitUntil: 'commit' });
  await page.waitForFunction(() => window.krReady || window.krAbort, null, { timeout: 60000 });
  check(!(await page.evaluate(() => window.krAbort)), 'the page started');
  return { page, errors };
}

// n animation frames of the page.
const animationFrames = (page, n) => page.evaluate((k) => new Promise((done) => {
  const step = () => (--k <= 0 ? done() : requestAnimationFrame(step));
  requestAnimationFrame(step);
}), n);

const ways = {
  'a later requestAnimationFrame callback': (w, h) => { kr.pending = [w, h]; },
  "the page's ResizeObserver": (w, h) => {
    const o = document.getElementById('outer');
    o.style.width = w + 'px'; o.style.height = h + 'px';
  },
  'a task between frames': (w, h) => {
    const s = document.getElementById('stage');
    s.style.width = w + 'px'; s.style.height = h + 'px';
  },
};

async function run(browser, dpr) {
  console.log(`-- device pixel ratio ${dpr}`);
  const { page, errors } = await open(browser, dpr, '?quality=1');
  try {
    await animationFrames(page, 5);
    const sizes = [[400, 240], [260, 300], [500, 180]];
    for (const [way, set] of Object.entries(ways)) {
      for (const [w0, h0] of sizes) {
        const [w, h] = [w0 + Object.keys(ways).indexOf(way) * 10, h0];
        const before = await page.evaluate(() => kr.probes.length);
        await page.evaluate(`(${set})(${w}, ${h})`);
        await page.waitForFunction((n) => kr.probes.length > n, before, { timeout: 30000 });
        await animationFrames(page, 3);
        const st = await page.evaluate(() => ({ canvas: [kit.canvas.width, kit.canvas.height], stats: kit.stats(),
          probes: kr.probes.slice(-2) }));
        check(st.canvas[0] === w * dpr && st.canvas[1] === h * dpr && st.stats.width === w * dpr && st.stats.height === h * dpr,
          `${way}, ${w}x${h}: the buffer is ${st.canvas.join('x')} and the engine drew ${st.stats.width}x${st.stats.height}`);
      }
    }
    const kr = await page.evaluate(() => { kr.stopped = true; return kr; });
    const blank = kr.probes.filter((p) => !p.lit);
    check(kr.probes.length >= 9 && blank.length === 0,
      `none of ${kr.probes.length} resizes shows a cleared canvas` + (blank.length ? `: ${blank.length} did: ${JSON.stringify(blank)}` : ''));
    check(kr.painted > 20 && kr.blankPainted.length === 0,
      `in none of ${kr.painted} frames is the canvas cleared when the browser paints` +
      (kr.blankPainted.length ? `: ${kr.blankPainted.length} were: ${JSON.stringify(kr.blankPainted.slice(0, 3))}` : ''));
    check(errors.length === 0, 'no page errors' + (errors.length ? ': ' + errors.join(' | ') : ''));
  } finally {
    await page.close();
  }
}

// ?drive=1: no loop, so the kit's ResizeObserver sizes the buffer itself.
async function driven(browser, dpr) {
  console.log(`-- device pixel ratio ${dpr}, ?drive=1`);
  const { page, errors } = await open(browser, dpr, '?drive=1&quality=1');
  try {
    await page.evaluate(() => { const s = document.getElementById('stage'); s.style.width = '360px'; s.style.height = '220px'; });
    await animationFrames(page, 2);
    const c = await page.evaluate(() => [kit.canvas.width, kit.canvas.height]);
    check(c[0] === 360 * dpr && c[1] === 220 * dpr, `no loop: the kit's ResizeObserver still sizes the buffer (${c.join('x')})`);
    const st = await page.evaluate(() => window.__strataKit.drive(1));
    check(st.width === 360 * dpr && st.height === 220 * dpr, `and kit.drive draws at that size (${st.width}x${st.height})`);
    check(errors.length === 0, 'no page errors' + (errors.length ? ': ' + errors.join(' | ') : ''));
  } finally {
    await page.close();
  }
}
