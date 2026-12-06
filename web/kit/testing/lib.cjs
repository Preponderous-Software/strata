// Shared pieces of the web kit's browser tools (smoke.cjs, capture.cjs).
//
// Headless Chromium draws WebGL 2 with SwiftShader, on the CPU: about one
// frame a second for a real scene. Two traps follow, and both are handled
// here once:
//   - page.goto must use waitUntil: 'commit'. A page whose frame loop starts
//     before the load event can keep 'load' from arriving in time.
//   - page.screenshot waits for the page to be stable across animation
//     frames, which a slow WebGL page may never be. Frames are taken with the
//     DevTools protocol's Page.captureScreenshot instead, which reads what is
//     on screen now (the kit's contexts keep preserveDrawingBuffer on).
// Playwright is the only dependency (NODE_PATH or a local node_modules); its
// version pins Chromium, and so SwiftShader.
'use strict';

const CHROMIUM_ARGS = ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'];

function playwright() {
  try {
    return require('playwright');
  } catch (e) {
    console.error('The web kit tools need Playwright: npm install playwright (or set NODE_PATH).');
    throw e;
  }
}

async function launch(opts = {}) {
  const { chromium } = playwright();
  return chromium.launch({ args: CHROMIUM_ARGS, headless: opts.headless !== false });
}

// A browser context for one device pixel ratio. 1 is a desktop with a mouse;
// 2 and 3 are touch screens (a tablet and a phone), unless a viewport is given.
function deviceFor(dpr, viewport) {
  const touch = dpr > 1;
  const size = viewport || (dpr >= 3 ? { width: 390, height: 844 } : dpr >= 2 ? { width: 820, height: 1180 } : { width: 1280, height: 800 });
  return { viewport: size, deviceScaleFactor: dpr, hasTouch: touch, isMobile: dpr >= 3 };
}

function withQuery(url, extra) {
  const u = new URL(url);
  for (const [k, v] of Object.entries(extra)) if (v != null) u.searchParams.set(k, String(v));
  return u.toString();
}

async function waitReady(page, timeout = 180000) {
  await page.waitForFunction(() => window.__strataKit && window.__strataKit.ready === true, null, { timeout });
}

async function capture(page, cdp) {
  const session = cdp || (await page.context().newCDPSession(page));
  const { data } = await session.send('Page.captureScreenshot', { format: 'png' });
  return Buffer.from(data, 'base64');
}

// The PNG decoder (8-bit greyscale, RGB or RGBA, not interlaced: what Chromium
// writes) is the smoke kit's: ../smoke/core/png.cjs.
const { decodePng } = require('../smoke/core/png.cjs');

// How far a frame is from one flat colour: the count of distinct colours
// (quantised to 4 bits a channel) and the luma standard deviation.
function variety(png) {
  const img = decodePng(png), seen = new Set();
  let n = 0, sum = 0, sum2 = 0;
  for (let i = 0; i < img.pixels.length; i += img.channels * 7) {  // every 7th pixel is plenty
    const grey = img.channels < 3;
    const r = img.pixels[i], g = grey ? r : img.pixels[i + 1], b = grey ? r : img.pixels[i + 2];
    seen.add(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
    const l = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    sum += l; sum2 += l * l; n++;
  }
  const mean = sum / n;
  return { colours: seen.size, lumaStd: Math.sqrt(Math.max(0, sum2 / n - mean * mean)), width: img.width, height: img.height };
}

module.exports = { CHROMIUM_ARGS, launch, deviceFor, withQuery, waitReady, capture, decodePng, variety, playwright };
