#!/usr/bin/env node
// A canvas resized from a ResizeObserver is never shown cleared.
//
//   node tests/web/run_resize_frame.cjs <build-dir>
//
// <build-dir> holds strata-resize-frame.html/.js/.wasm from an Emscripten
// build (tests/web/resize-frame/). Its page passes the stage's size to
// strata_resize from a ResizeObserver, as the Strata games do, and a second
// observer records what the canvas holds just before the browser paints.
// Setting a canvas's size clears it, and a ResizeObserver runs after the
// frame's requestAnimationFrame callbacks, so a canvas resized there and not
// drawn again is painted blank for a frame (asn1-viz#20). On the web,
// strata_resize sets the canvas's size when the engine's next frame starts,
// in the requestAnimationFrame callback that draws it. Checks:
//
//   - no painted frame is a cleared canvas;
//   - after every resize, the second observer sees the last frame drawn,
//     not a cleared canvas (the first observation included: a resize to the
//     size the canvas already has, which clears it too);
//   - strata_get_drawable_size reports the new size at once;
//   - after the next frame the canvas has the new size, and the frame's
//     strata_poll_event returned STRATA_EVENT_RESIZED with it;
//   - with the main loop paused, the canvas still takes the new size by the
//     next animation frame.
//
// Needs Playwright (npm install playwright@1.61.1; npx playwright install chromium).
// Exit code 0 when every check passed.
'use strict';
const fs = require('fs');
const http = require('http');
const path = require('path');
const { chromium } = require('playwright');

const buildArg = process.argv[2];
if (!buildArg) {
  console.error('usage: run_resize_frame.cjs <build-dir>');
  process.exit(2);
}
const buildDir = path.resolve(buildArg);
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = http.createServer((req, res) => {
  const file = path.join(buildDir, decodeURIComponent(new URL(req.url, 'http://x').pathname));
  if (!file.startsWith(buildDir + path.sep) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) {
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
const CLEAR = [51, 153, 230, 255];  // the page's clear colour, 0.2 0.6 0.9 1
const drawn = (p) => p.pixel.every((v, i) => Math.abs(v - CLEAR[i]) <= 2);

(async () => {
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
  const browser = await chromium.launch({
    args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'],
  });
  try {
    for (const dpr of [1, 2]) await run(browser, dpr);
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

// One page at a device pixel ratio: SDL makes the canvas the CSS size times it.
async function run(browser, dpr) {
  console.log(`-- device pixel ratio ${dpr}`);
  const page = await browser.newPage({ viewport: { width: 800, height: 600 }, deviceScaleFactor: dpr });
  try {
    const errors = [];
    page.on('pageerror', (e) => errors.push(String(e)));
    page.on('console', (m) => console.log('page: ' + m.text()));
    await page.goto(`http://127.0.0.1:${server.address().port}/strata-resize-frame.html`, { waitUntil: 'commit' });
    await page.waitForFunction(() => window.rfReady || window.rfAbort, null, { timeout: 60000 });
    check(!(await page.evaluate(() => window.rfAbort)), 'the page started');
    const frames = () => page.evaluate(() => Module._rf_frames());
    const afterFrames = async (n) => {
      const f0 = await frames();
      await page.waitForFunction((t) => Module._rf_frames() >= t, f0 + n, { timeout: 30000 });
    };
    // n animation frames of the page, whatever the main loop does.
    const animationFrames = (n) => page.evaluate((k) => new Promise((done) => {
      const step = () => (--k <= 0 ? done() : requestAnimationFrame(step));
      requestAnimationFrame(step);
    }), n);
    await afterFrames(3);
    // The first observation (the size the canvas already has) came with the
    // observers; it is a resize to the same size.
    await page.waitForFunction(() => rf.probes.length >= 1);

    const sizes = [[400, 240], [260, 300], [500, 180], [320, 200]];
    for (const [w, h] of sizes) {
      const before = await page.evaluate(() => rf.probes.length);
      await page.evaluate(([a, b]) => {
        const s = document.getElementById('stage');
        s.style.width = a + 'px'; s.style.height = b + 'px';
      }, [w, h]);
      await page.waitForFunction((n) => rf.probes.length > n, before, { timeout: 30000 });
      await afterFrames(2);
      const st = await page.evaluate(() => ({ canvas: [canvas.width, canvas.height], event: Module._rf_event() }));
      check(st.canvas[0] === w * dpr && st.canvas[1] === h * dpr, `${w}x${h}: after the next frame the canvas is ${st.canvas.join('x')}`);
      check(st.event === w * dpr * 65536 + h * dpr, `${w}x${h}: and that frame polled STRATA_EVENT_RESIZED with the new drawable size`);
    }
    const rf = await page.evaluate(() => window.rf);
    const blank = rf.probes.filter((p) => !drawn(p));
    check(rf.probes.length >= sizes.length + 1 && blank.length === 0,
      `none of ${rf.probes.length} resizes shows a cleared canvas` + (blank.length ? `: ${blank.length} did: ${JSON.stringify(blank)}` : ''));
    check(rf.painted > 10 && rf.blankPainted.length === 0,
      `in none of ${rf.painted} frames is the canvas cleared when the browser paints` + (rf.blankPainted.length ? `: ${rf.blankPainted.length} were: ${JSON.stringify(rf.blankPainted.slice(0, 3))}` : ''));
    check(rf.resizes.every((r) => r.status === 0 && r.drawable[0] === r.w * dpr && r.drawable[1] === r.h * dpr),
      'strata_get_drawable_size reports each new size at once: ' + rf.resizes.map((r) => `${r.w}x${r.h}->${r.drawable.join('x')}`).join(' '));

    await page.evaluate(() => { rf.stopped = true; });
    // Paused: no frame comes, and the canvas still follows by the next animation frame.
    await page.evaluate(() => Module._rf_pause(1));
    await animationFrames(2);
    await page.evaluate(() => { const s = document.getElementById('stage'); s.style.width = '360px'; s.style.height = '220px'; });
    await animationFrames(3);
    const paused = await page.evaluate(() => [canvas.width, canvas.height]);
    check(paused[0] === 360 * dpr && paused[1] === 220 * dpr, `main loop paused: the canvas still takes the new size (${paused.join('x')})`);
    await page.evaluate(() => Module._rf_pause(0));
    await afterFrames(2);
    check(await page.evaluate(() => Module._rf_event()) === 360 * dpr * 65536 + 220 * dpr, 'resumed, the next frame polls STRATA_EVENT_RESIZED');
    check(errors.length === 0, 'no page errors' + (errors.length ? ': ' + errors.join(' | ') : ''));
  } finally {
    await page.close();
  }
}
