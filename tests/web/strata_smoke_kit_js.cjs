#!/usr/bin/env node
// web/kit/smoke/ (the games' browser smoke harness) in plain Node: no browser.
//
//   - core/png.cjs on PNG fixtures (tests/web/smoke-kit/): each of the five
//     row filters, RGB, RGBA and greyscale, a flat colour, an interlaced PNG
//     (refused) and a real Chromium screenshot;
//   - core/args.cjs and core/poll.cjs (with a fake clock);
//   - checks/loader.cjs, word for word what the games print;
//   - the composition root (service.cjs) against fakes of its three ports:
//     fail(), open() in each reload mode, until(), the loader checks in each
//     mode, finish(), the usage error;
//   - each production adapter against its port's contract (a fake Playwright
//     module, a temporary directory);
//   - the layering: core/ and checks/ use no adapter, the service or the
//     process; ports hold a type and no code; one adapter per file. The
//     layer check is also run on planted violations, to show it can fail.
//
//   node tests/web/strata_smoke_kit_js.cjs [--url <page> --engine <name>]
//
// With --url (and Playwright on NODE_PATH), the real adapters also run in
// Chromium against a page behind Strata's loading shell: the shell finishes,
// and without WebGL 2 it says why and the engine does not download.
// Exit code 0 when every check passed.
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');

let failures = 0;
const check = (ok, what) => {
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`);
  if (!ok) failures++;
};
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

const KIT = path.join(__dirname, '..', '..', 'web', 'kit', 'smoke');
const FIX = path.join(__dirname, 'smoke-kit');
const { decodePng, colourCount } = require(path.join(KIT, 'core', 'png.cjs'));
const { parseArgs, USAGE } = require(path.join(KIT, 'core', 'args.cjs'));
const poll = require(path.join(KIT, 'core', 'poll.cjs'));
const loader = require(path.join(KIT, 'checks', 'loader.cjs'));
const { startSmoke, BOTH_GLOBALS } = require(path.join(KIT, 'service.cjs'));
const PlaywrightBrowser = require(path.join(KIT, 'adapters', 'playwright-browser.cjs'));
const FsArtifacts = require(path.join(KIT, 'adapters', 'fs-artifacts.cjs'));
const PlaywrightLoaderProbe = require(path.join(KIT, 'adapters', 'playwright-loader-probe.cjs'));

const throws = (f, re) => { try { f(); return false; } catch (e) { return re.test(String(e.message)); } };

// ---- core/png.cjs -------------------------------------------------------------

{
  // The value make_fixtures.cjs wrote at (x, y), channel c.
  const pixel = (x, y, c) => (x * 37 + y * 91 + c * 53 + x * y * 7) & 255;
  const expect = (w, h, ch) => {
    const out = [];
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) for (let c = 0; c < ch; c++) out.push(pixel(x, y, c));
    return out;
  };
  const read = (f) => fs.readFileSync(path.join(FIX, f));
  for (const [f, w, h, ch] of [['filters-rgba.png', 9, 5, 4], ['filters-rgb.png', 9, 5, 3], ['filters-grey.png', 7, 5, 1]]) {
    const img = decodePng(read(f));
    check(img.width === w && img.height === h && img.channels === ch && same([...img.pixels], expect(w, h, ch)),
      `png: ${f} decodes to the pixels it holds (filters None, Sub, Up, Average and Paeth)`);
  }
  const quant = (w, h, grey) => {
    const s = new Set();
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const r = pixel(x, y, 0), g = grey ? r : pixel(x, y, 1), b = grey ? r : pixel(x, y, 2);
      s.add(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
    }
    return s.size;
  };
  check(colourCount(read('filters-rgb.png')) === quant(9, 5, false), 'png: colourCount counts colours at 4 bits a channel (RGB)');
  check(colourCount(read('filters-rgba.png')) === quant(9, 5, false), 'png: colourCount ignores alpha (RGBA)');
  check(colourCount(read('filters-grey.png')) === quant(7, 5, true), 'png: colourCount counts the greys of a greyscale PNG');
  check(colourCount(read('flat.png')) === 1, 'png: a flat colour is one colour');
  // A real Chromium screenshot (64x48, RGB: a gradient, a block and 64 hues),
  // taken with the Playwright the games pin. 85 is what every game's own
  // copy of colourCount said for it.
  const shot = read('chromium.png'), img = decodePng(shot);
  check(img.width === 64 && img.height === 48 && img.channels === 3 && colourCount(shot) === 85,
    'png: a Chromium screenshot decodes, with the colour count the games\' copies gave');
  check(throws(() => decodePng(read('interlaced.png')), /unsupported PNG/), 'png: an interlaced PNG is refused');
  check(throws(() => decodePng(Buffer.from('GIF89a and then some')), /not a PNG/), 'png: a file that is not a PNG is refused');
}

// ---- core/args.cjs ------------------------------------------------------------

{
  const a = parseArgs(['http://x/', 'out', '--phone', '--public']);
  check(a.url === 'http://x/' && a.outDir === 'out' && a.phone === true && a.has('--public') && !a.has('--nope'),
    'args: the url and out-dir are the first two words; flags anywhere');
  check(parseArgs(['http://x/', 'out']).phone === false, 'args: no --phone is a desktop run');
  check(same(parseArgs(['http://x/']), { error: USAGE }) && USAGE === 'usage: smoke.cjs <url> <out-dir> [--phone]',
    'args: a missing out-dir is the usage line');
  check(same(parseArgs([], 'usage: mine'), { error: 'usage: mine' }), 'args: a game\'s own usage line');
  // The games read the first two words as they are, flags or not.
  check(parseArgs(['--phone', 'u', 'o']).url === '--phone', 'args: the first two words are positional, as in every game');
}

// ---- core/poll.cjs ------------------------------------------------------------

async function pollChecks() {
  const clock = (t0) => {
    const c = { t: t0, sleeps: [] };
    c.now = () => c.t;
    c.sleep = async (ms) => { c.sleeps.push(ms); c.t += ms; };
    return c;
  };
  let c = clock(1000), reads = 0;
  let st = await poll.until(async () => ++reads, (n) => n >= 3, { ms: 20000, pollMs: 200, now: c.now, sleep: c.sleep });
  check(st === 3 && reads === 3 && same(c.sleeps, [200, 200]), 'poll: reads until the predicate holds, sleeping pollMs between');
  c = clock(0); reads = 0;
  st = await poll.until(async () => ++reads, () => false, { ms: 1000, pollMs: 250, now: c.now, sleep: c.sleep });
  check(st === 5 && c.t === 1000, 'poll: gives up after ms, returning the last status read');
  c = clock(0); reads = 0;
  st = await poll.until(async () => ++reads, () => true, { ms: 0, pollMs: 250, now: c.now, sleep: c.sleep });
  check(st === 1 && c.sleeps.length === 0, 'poll: reads once even with no time, and does not sleep when it holds');
}

// ---- checks/loader.cjs ----------------------------------------------------------

function loaderVerdictChecks() {
  check(same(loader.shellFinished({ hidden: true, state: 'done' }), { ok: true, message: 'ok: the loading shell showed and is gone' }),
    'loader: a hidden shell in state done has finished');
  check(same(loader.shellFinished({ hidden: false, state: 'loading' }),
    { ok: false, message: 'the loading shell did not finish: {"hidden":false,"state":"loading"}' }), 'loader: a shell still showing has not');
  check(loader.saysWhy({ text: 'This game needs WebGL 2', media: true, wide: false }).ok, 'loader: the fallback names WebGL 2');
  check(same(loader.saysWhy({ text: 'Something went wrong', media: false, wide: false }),
    { ok: false, message: 'without WebGL 2 the shell did not say why: {"text":"Something went wrong","media":false,"wide":false}' }),
  'loader: a fallback that does not say why fails, with what it showed');
  check(!loader.saysWhy({ text: 'needs WebGL 2', media: false, wide: true }).ok, 'loader: a fallback wider than the page fails');

  const req = (id, kind, url) => ({ type: 'request', kind, id, url });
  const fb = (media) => ({ text: 'needs WebGL 2', media, wide: false });
  const said = 'ok: without WebGL 2 the shell shows the trailer and says why, and nothing of the engine downloads';
  check(same(loader.nothingDownloads({ fallback: fb(true), events: [] }, 'cancel-aware'), { ok: true, message: said }),
    'loader (cancel-aware): no engine request passes');
  check(same(loader.nothingDownloads({ fallback: fb(true), events: [req(1, 'wasm', 'g.wasm'), { type: 'failed', id: 1, url: 'g.wasm' }] }, 'cancel-aware'),
    { ok: true, message: said + ' (the started .wasm request was cancelled)' }), 'loader (cancel-aware): a cancelled .wasm request passes, and says so');
  check(same(loader.nothingDownloads({ fallback: fb(false), events: [req(1, 'wasm', 'g.wasm')] }, 'cancel-aware'),
    { ok: false, message: 'without WebGL 2 the engine still downloaded: 1 .wasm request(s) not cancelled' }),
  'loader (cancel-aware): a .wasm request still open fails');
  check(same(loader.nothingDownloads({ fallback: fb(false), events: [req(1, 'wasm', 'http://h/g.wasm'), { type: 'finished', id: 1, url: 'http://h/g.wasm' }] }, 'cancel-aware'),
    { ok: false, message: 'without WebGL 2 the engine still downloaded: http://h/g.wasm (finished)' }),
  'loader (cancel-aware): a finished .wasm download fails');
  check(same(loader.nothingDownloads({ fallback: fb(false), events: [req(1, 'js', 'http://h/g.js')] }, 'cancel-aware'),
    { ok: false, message: 'without WebGL 2 the engine still downloaded: http://h/g.js' }), 'loader (cancel-aware): asking for the glue fails');
  check(same(loader.nothingDownloads({ fallback: fb(false), events: [] }, 'legacy'),
    { ok: true, message: 'ok: without WebGL 2 the shell says why, and nothing of the engine downloads' }), 'loader (legacy): no engine request passes');
  check(same(loader.nothingDownloads({ fallback: fb(false), events: [req(1, 'wasm', 'a.wasm'), { type: 'failed', id: 1, url: 'a.wasm' }, req(2, 'js', 'a.js')] }, 'legacy'),
    { ok: false, message: 'without WebGL 2 the engine still downloaded: a.wasm, a.js' }), 'loader (legacy): any engine request fails, even a cancelled one');
  check(throws(() => loader.nothingDownloads({ fallback: fb(false), events: [] }, 'newest'), /unknown loader check mode/), 'loader: an unknown mode is refused');
}

// ---- fakes of the three ports, and of the page ---------------------------------

function FakePage(script = {}) {
  const p = {
    calls: [], waitedFor: [],
    async goto(url, o) { p.calls.push(['goto', url, o]); if (script.goto) return script.goto(url, o); },
    async reload(o) { p.calls.push(['reload', o]); if (script.reload) return script.reload(o); },
    async waitForFunction(fn, arg, o) { p.calls.push(['waitForFunction', arg, o]); p.waitedFor.push(fn); if (script.ready) return script.ready(); },
    async evaluate(fn, arg) { p.calls.push(['evaluate', arg]); return script.status ? script.status() : '{}'; },
    async screenshot(o) { p.calls.push(['screenshot', o]); if (script.screenshot) return script.screenshot(o); },
    async waitForTimeout(ms) { p.calls.push(['waitForTimeout', ms]); },
  };
  return p;
}
function FakeBrowser(page) {
  const b = { started: null, closed: 0, errors: [] };
  b.start = async (spec) => { b.started = spec; return { page, context: { fake: true }, errors: b.errors }; };
  b.newContext = async () => { throw new Error('not used'); };
  b.close = async () => { b.closed++; };
  return b;
}
function FakeArtifacts() { return { pathFor: (n) => 'out/' + n }; }
function FakeLoaderProbe(shell, seen) {
  const f = { asked: null };
  f.shellState = async () => shell;
  f.withoutWebgl2 = async (o) => { f.asked = o; return seen; };
  return f;
}
class Exit extends Error { constructor(code) { super('exit ' + code); this.code = code; } }
function harness(script, extra = {}) {
  const page = FakePage(script), browser = FakeBrowser(page), lines = [];
  const deps = Object.assign({
    browser, artifacts: FakeArtifacts(), probe: FakeLoaderProbe({ hidden: true, state: 'done' }, { fallback: { text: 'WebGL 2', media: false, wide: false }, events: [] }),
    log: { log: (s) => lines.push(['log', s]), error: (s) => lines.push(['error', s]) },
    exit: (code) => { throw new Exit(code); },
  }, extra);
  return { page, browser, lines, deps };
}
const exitOf = async (f) => { try { await f(); return null; } catch (e) { if (e instanceof Exit) return e.code; throw e; } };

// ---- service.cjs ----------------------------------------------------------------

async function serviceChecks() {
  const argv = ['http://g/', 'out'];
  let h = harness({});
  let s = await startSmoke({ game: 'kindling', argv }, h.deps);
  check(same(h.browser.started, { phone: false, userAgentTag: 'kindling-smoke headless' }) && s.url === 'http://g/' && s.outDir === 'out' && !s.phone,
    'service: starts a desktop page tagged "<game>-smoke headless"');
  await s.open();
  check(same(h.page.calls, [['goto', 'http://g/', { waitUntil: 'commit' }], ['waitForFunction', ['kindling', 'kindlingStatus'], { timeout: 90000 }]]),
    'service: open() goes to the url (waiting for commit only) and waits 90 s for window.<game> and <game>Status');

  // statusGlobal: a page whose second global is not <game>Status (ghost-lights: ghostStatus).
  h = harness({});
  s = await startSmoke({ game: 'ghostLights', statusGlobal: 'ghostStatus', argv }, h.deps);
  await s.open();
  const wf = h.page.calls.find((c) => c[0] === 'waitForFunction');
  check(same(wf[1], ['ghostLights', 'ghostStatus']), 'service: statusGlobal names the second global open() waits for');
  {
    // The wait's own predicate, run against stand-in windows.
    check(h.page.waitedFor[0] === BOTH_GLOBALS, 'service: open() waits on the default ready predicate');
    const pred = (win) => new Function('window', 'return ' + BOTH_GLOBALS.toString())(win);
    check(!!pred({ ghostLights: {}, ghostStatus: {} })(['ghostLights', 'ghostStatus']), 'service: ready when both globals exist');
    check(!pred({ ghostLights: {} })(['ghostLights', 'ghostStatus']), 'service: not ready without the status global');
    check(!pred({ ghostLights: {}, ghostLightsStatus: {} })(['ghostLights', 'ghostStatus']), 'service: statusGlobal replaces <game>Status');
  }

  // readyPredicate: a page with a ready flag of its own (orrery: window.orreryReady).
  {
    const ready = () => window.orreryReady === true;
    h = harness({});
    s = await startSmoke({ game: 'orrery', readyPredicate: ready, readyTimeoutMs: 120000, argv }, h.deps);
    await s.open();
    check(h.page.waitedFor[0] === ready && same(h.page.calls[1], ['waitForFunction', ['orrery', 'orreryStatus'], { timeout: 120000 }]),
      'service: readyPredicate replaces what open() waits for (with the same [game, statusGlobal] argument)');
  }

  // userAgentTag and consoleErrorPrefix reach the browser as given; null means no tag.
  h = harness({});
  await startSmoke({ game: 'g', userAgentTag: '', argv }, h.deps);
  check(same(h.browser.started, { phone: false, userAgentTag: 'g-smoke headless' }), 'service: an empty userAgentTag still means the default tag');
  h = harness({});
  await startSmoke({ game: 'g', userAgentTag: 'mine', argv }, h.deps);
  check(same(h.browser.started, { phone: false, userAgentTag: 'mine' }), 'service: userAgentTag replaces the tag');
  h = harness({});
  await startSmoke({ game: 'g', userAgentTag: null, consoleErrorPrefix: '', argv }, h.deps);
  check(h.browser.started.userAgentTag === null && h.browser.started.consoleErrorPrefix === '',
    'service: userAgentTag null asks for no tag; consoleErrorPrefix is passed on');

  // statusParse: JSON.parse by default; a page whose status() is an object passes its own.
  h = harness({ status: () => ({ frames: 6 }) });
  s = await startSmoke({ game: 'orrery', statusParse: (x) => x, argv }, h.deps);
  check(same(await s.status().catch((e) => String(e)), { frames: 6 }), 'service: statusParse replaces JSON.parse (an object status, as is)');
  h = harness({ status: () => ({ frames: 6 }) });
  s = await startSmoke({ game: 'orrery', argv }, h.deps);
  check(await s.status().then(() => false, (e) => e instanceof SyntaxError), 'service: by default status() is parsed as JSON (an object fails)');

  h = harness({});
  s = await startSmoke({ game: 'g', argv }, h.deps);
  h.browser.errors.push('boom');
  let code = await exitOf(() => s.fail('it broke'));
  check(code === 1 && same(h.lines, [['error', 'FAIL: it broke']]) && same(h.page.calls, [['screenshot', { path: 'out/failure.png' }]]) && h.browser.closed === 1,
    'service: fail() prints FAIL, screenshots failure.png (Playwright\'s own timeout), closes the browser, exits 1');
  h = harness({ screenshot: () => Promise.reject(new Error('hung')) });
  s = await startSmoke({ game: 'g', argv, failShotTimeoutMs: 60000, failIncludesErrors: true }, h.deps);
  h.browser.errors.push('boom');
  code = await exitOf(() => s.fail('it broke'));
  check(code === 1 && same(h.lines, [['error', 'FAIL: it broke | errors: boom']]) && same(h.page.calls, [['screenshot', { path: 'out/failure.png', timeout: 60000 }]]),
    'service: failShotTimeoutMs and failIncludesErrors; a failing failure screenshot is not an error');

  h = harness({ ready: () => Promise.reject(new Error('timeout')) });
  s = await startSmoke({ game: 'g', argv }, h.deps);
  h.browser.errors.push('e1', 'e2');
  code = await exitOf(() => s.open());
  check(code === 1 && same(h.lines[0], ['error', 'FAIL: the game never became ready: e1 | e2']), 'service: a game that never gets ready fails with the page errors');
  h = harness({ ready: () => Promise.reject(new Error('timeout')) });
  s = await startSmoke({ game: 'g', argv, readyFailSaysReload: true, reload: 'reload' }, h.deps);
  code = await exitOf(() => s.open({ reload: true }));
  check(code === 1 && same(h.lines[0], ['error', 'FAIL: the game never became ready after a reload: ']), 'service: readyFailSaysReload names the reload');

  h = harness({});
  s = await startSmoke({ game: 'g', argv }, h.deps);
  await s.open({ reload: true });
  check(same(h.page.calls[0], ['goto', 'http://g/', { waitUntil: 'commit' }]), "service: reload 'goto' (the default) opens the url again");
  h = harness({});
  s = await startSmoke({ game: 'g', argv, reload: 'reload' }, h.deps);
  await s.open({ reload: true });
  await s.open();
  check(same(h.page.calls[0], ['reload', { waitUntil: 'commit', timeout: 120000 }]) && same(h.page.calls[2], ['goto', 'http://g/', { waitUntil: 'commit' }]),
    "service: reload 'reload' reloads with 120 s; a first open still goes to the url");
  h = harness({ reload: () => Promise.reject(new Error('Timeout 120000ms exceeded.\nmore')) });
  s = await startSmoke({ game: 'g', argv, reload: 'reload-then-goto', reloadRetryNote: true }, h.deps);
  await s.open({ reload: true });
  check(same(h.page.calls.slice(0, 2), [['reload', { waitUntil: 'commit', timeout: 120000 }], ['goto', 'http://g/', { waitUntil: 'commit', timeout: 120000 }]])
    && same(h.lines, [['log', '(the reload did not commit: Timeout 120000ms exceeded.; opening the page again)']]),
  "service: reload 'reload-then-goto' opens the url again when the reload does not commit, with the note when asked");
  h = harness({ reload: () => Promise.reject(new Error('t')) });
  s = await startSmoke({ game: 'g', argv, reload: 'reload-then-goto' }, h.deps);
  await s.open({ reload: true });
  check(h.lines.length === 0, "service: 'reload-then-goto' retries silently by default");

  let n = 0;
  h = harness({ status: () => JSON.stringify({ n: ++n }) });
  let t = 0;
  s = await startSmoke({ game: 'g', argv }, Object.assign(h.deps, { now: () => t }));
  h.page.waitForTimeout = async (ms) => { h.page.calls.push(['waitForTimeout', ms]); t += ms; };
  let st = await s.until((x) => x.n === 3);
  check(st.n === 3 && same(h.page.calls.filter((c) => c[0] === 'waitForTimeout').map((c) => c[1]), [200, 200]) && same(h.page.calls[0], ['evaluate', 'g']),
    'service: until() polls window.<game>.status() every 200 ms');
  n = 0; t = 0;
  st = await s.until(() => false);
  check(t === 20000 && st.n === 101, 'service: until() gives up after 20 s by default');
  h = harness({ status: () => '{}' });
  t = 0;
  s = await startSmoke({ game: 'g', argv, untilMs: 30000, untilPollMs: 250 }, Object.assign(h.deps, { now: () => t }));
  h.page.waitForTimeout = async (ms) => { t += ms; };
  await s.until(() => false);
  const t1 = t; t = 0;
  await s.until(() => false, 1000);
  check(t1 === 30000 && t === 1000, 'service: untilMs, untilPollMs and a per-call time limit');

  const engineSeen = (events, media = true) => ({ fallback: { text: 'needs WebGL 2', media, wide: false }, events });
  let probe = FakeLoaderProbe({ hidden: true, state: 'done' }, engineSeen([{ type: 'request', kind: 'wasm', id: 1, url: 'k.wasm' }, { type: 'failed', id: 1, url: 'k.wasm' }]));
  h = harness({}, { probe });
  s = await startSmoke({ game: 'kindling', argv }, h.deps);
  await s.loaderChecks();
  check(same(h.lines, [['log', 'ok: the loading shell showed and is gone'],
    ['log', 'ok: without WebGL 2 the shell shows the trailer and says why, and nothing of the engine downloads (the started .wasm request was cancelled)']])
    && same(probe.asked, { url: 'http://g/', engine: 'kindling', shotPath: 'out/no-webgl2.png', settle: true }),
  'service: loaderChecks() (cancel-aware) prints the games\' two lines, and asks for <game>.js/.wasm with the cancellations settled');
  probe = FakeLoaderProbe({ hidden: true, state: 'done' }, engineSeen([], false));
  h = harness({}, { probe });
  s = await startSmoke({ game: 'viron', engine: 'viron-strata', argv, loaderCheck: 'legacy' }, h.deps);
  await s.loaderChecks();
  check(same(h.lines[1], ['log', 'ok: without WebGL 2 the shell says why, and nothing of the engine downloads']) && probe.asked.settle === false && probe.asked.engine === 'viron-strata',
    'service: legacy mode, and an engine name of its own');
  probe = FakeLoaderProbe({ hidden: false, state: 'loading' }, null);
  h = harness({}, { probe });
  s = await startSmoke({ game: 'g', argv }, h.deps);
  code = await exitOf(() => s.loaderChecks());
  check(code === 1 && /loading shell did not finish/.test(h.lines[0][1]) && probe.asked === null, 'service: a shell that never finishes fails before the WebGL 2 check');
  probe = FakeLoaderProbe({ hidden: true, state: 'done' }, { fallback: { text: 'oops', media: false, wide: false }, events: [{ type: 'request', kind: 'js', id: 1, url: 'g.js' }] });
  h = harness({}, { probe });
  s = await startSmoke({ game: 'g', argv }, h.deps);
  code = await exitOf(() => s.loaderChecks());
  check(code === 1 && /did not say why/.test(h.lines[1][1]), 'service: a fallback that does not say why fails first');
  probe = FakeLoaderProbe({ hidden: true, state: 'done' }, engineSeen([{ type: 'request', kind: 'js', id: 1, url: 'g.js' }]));
  h = harness({}, { probe });
  s = await startSmoke({ game: 'g', argv }, h.deps);
  code = await exitOf(() => s.loaderChecks());
  check(code === 1 && same(h.lines[1], ['error', 'FAIL: without WebGL 2 the engine still downloaded: g.js']), 'service: an engine download fails');
  probe = FakeLoaderProbe(null, null);
  h = harness({}, { probe });
  s = await startSmoke({ game: 'g', argv, loaderCheck: 'none' }, h.deps);
  await s.loaderChecks();
  check(h.lines.length === 0 && probe.asked === null, "service: loaderCheck 'none' checks nothing");

  h = harness({});
  s = await startSmoke({ game: 'g', argv: ['http://g/', 'out', '--phone'] }, h.deps);
  await s.finish();
  check(same(h.lines, [['log', 'OK (phone)']]) && h.browser.closed === 1 && h.browser.started.phone, 'service: finish() prints OK (phone) and closes');
  h = harness({});
  s = await startSmoke({ game: 'g', argv }, h.deps);
  h.browser.errors.push('TypeError: x');
  code = await exitOf(() => s.finish());
  check(code === 1 && same(h.lines, [['error', 'FAIL: page errors: TypeError: x']]), 'service: finish() fails on page errors');

  h = harness({});
  code = await exitOf(() => startSmoke({ game: 'g', argv: ['http://g/'] }, h.deps));
  check(code === 2 && same(h.lines, [['error', USAGE]]) && h.browser.started === null, 'service: a missing out-dir prints the usage and exits 2 before the browser starts');
  check(await startSmoke({ argv }, harness({}).deps).then(() => false, (e) => /give the game/.test(e.message)), 'service: the game is required');
  check(await startSmoke({ game: 'g', argv, reload: 'twice' }, harness({}).deps).then(() => false, (e) => /reload must be/.test(e.message)), 'service: an unknown reload mode is refused');
  check(await startSmoke({ game: 'g', argv, loaderCheck: 'new' }, harness({}).deps).then(() => false, (e) => /loaderCheck must be/.test(e.message)), 'service: an unknown loader check is refused');
  h = harness({ status: () => '{"a":1}' });
  s = await startSmoke({ game: 'g', argv }, h.deps);
  check(s.colourCount === colourCount && s.pathFor('x.png') === 'out/x.png' && (await s.status()).a === 1, 'service: colourCount, pathFor and status() for the game\'s own checks');
}

// ---- the adapters against their ports' contracts ---------------------------------

function Emitter() {
  const on = {};
  return { on: (ev, f) => { (on[ev] = on[ev] || []).push(f); }, emit: (ev, x) => (on[ev] || []).forEach((f) => f(x)) };
}

async function adapterChecks() {
  // FsArtifacts: the directory exists once the adapter is made.
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'smoke-kit-'));
  const dir = path.join(tmp, 'a', 'b');
  const art = FsArtifacts(dir);
  check(fs.statSync(dir).isDirectory() && art.pathFor('failure.png') === path.join(dir, 'failure.png'), 'FsArtifacts: makes the directory and its parents; pathFor is inside it');
  fs.rmSync(tmp, { recursive: true, force: true });

  // PlaywrightBrowser against a fake Playwright module.
  const made = { launches: [], contexts: [], inits: [] };
  let page;
  const fakePw = {
    devices: { 'iPhone 13': { viewport: { width: 390, height: 664 }, userAgent: 'iPhone UA', isMobile: true, hasTouch: true } },
    chromium: {
      launch: async (o) => {
        made.launches.push(o);
        return {
          newContext: async (d) => {
            made.contexts.push(d);
            return { newPage: async () => (page = Object.assign(Emitter(), { isPage: true })), addInitScript: async (f) => made.inits.push(f) };
          },
          close: async () => { made.closed = (made.closed || 0) + 1; throw new Error('already closed'); },
        };
      },
    },
  };
  const b = PlaywrightBrowser(fakePw);
  const sess = await b.start({ phone: false, userAgentTag: 'g-smoke headless' });
  check(same(made.launches, [{ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] }])
    && same(made.contexts[0], { viewport: { width: 1280, height: 800 }, userAgent: 'Mozilla/5.0 g-smoke headless' }) && sess.page.isPage,
  'PlaywrightBrowser: Chromium with SwiftShader, a 1280x800 desktop tagged in the user agent');
  page.emit('pageerror', new Error('bad'));
  page.emit('console', { type: () => 'error', text: () => 'oops' });
  page.emit('console', { type: () => 'log', text: () => 'fine' });
  check(same(sess.errors, ['Error: bad', 'console: oops']), 'PlaywrightBrowser: page errors and console errors are collected, other console lines not');
  const init = () => {};
  await b.newContext(init);
  check(same(made.contexts[1], made.contexts[0]) && made.inits[0] === init, 'PlaywrightBrowser: newContext is the same device, with the init script');
  await b.close();
  await b.close();
  check(made.closed === 2, 'PlaywrightBrowser: close never rejects, and twice is harmless');
  const phone = PlaywrightBrowser(fakePw, { chromiumArgs: ['--x'] });
  await phone.start({ phone: true, userAgentTag: 't' });
  check(same(made.launches[1], { args: ['--x'] }) && same(made.contexts[2], { viewport: { width: 390, height: 664 }, userAgent: 'iPhone UA t', isMobile: true, hasTouch: true }),
    'PlaywrightBrowser: a phone is the iPhone 13 profile; chromiumArgs replace the flags');
  check(await PlaywrightBrowser(null).close().then(() => true), 'PlaywrightBrowser: closing before start is harmless');
  // userAgentTag null: the device's user agent untouched; consoleErrorPrefix.
  const bare = PlaywrightBrowser(fakePw);
  const bs = await bare.start({ phone: false, userAgentTag: null, consoleErrorPrefix: '' });
  check(same(made.contexts[3], { viewport: { width: 1280, height: 800 } }) && !('userAgent' in made.contexts[3]),
    'PlaywrightBrowser: userAgentTag null sets no user agent (Playwright\'s own)');
  page.emit('console', { type: () => 'error', text: () => 'oops' });
  page.emit('pageerror', new Error('bad'));
  check(same(bs.errors, ['oops', 'Error: bad']), 'PlaywrightBrowser: consoleErrorPrefix replaces "console: " (page errors unchanged)');
  await bare.newContext();
  check(same(made.contexts[4], made.contexts[3]), 'PlaywrightBrowser: newContext keeps the untagged device');
  await PlaywrightBrowser(fakePw).start({ phone: true, userAgentTag: null });
  check(same(made.contexts[5], { viewport: { width: 390, height: 664 }, userAgent: 'iPhone UA', isMobile: true, hasTouch: true }),
    'PlaywrightBrowser: an untagged phone keeps the iPhone 13 user agent');

  // PlaywrightLoaderProbe against a fake SmokeBrowser whose page emits requests.
  const run = async (script, o) => {
    const log = [];
    const p2 = Object.assign(Emitter(), {
      goto: async (url, opt) => { log.push(['goto', url, opt]); script(p2); },
      waitForFunction: async (fn, arg, opt) => log.push(['waitForFunction', opt]),
      evaluate: async () => ({ text: 'needs WebGL 2', media: true, wide: false }),
      screenshot: async (opt) => log.push(['screenshot', opt]),
      waitForTimeout: async (ms) => { log.push(['wait', ms]); if (p2.later) { p2.later(); p2.later = null; } },
    });
    const ctx = { newPage: async () => p2, close: async () => log.push(['close']) };
    let init = null;
    const probe = PlaywrightLoaderProbe({ newContext: async (f) => { init = f; return ctx; } });
    const seen = await probe.withoutWebgl2(Object.assign({ url: 'http://g/', engine: 'kin.ling', shotPath: 'out/no-webgl2.png', settle: true }, o));
    return { seen, log, init };
  };
  const r = (url) => ({ url: () => url });
  const wasm = r('http://g/kin.ling.wasm');
  let got = await run((p) => {
    p.emit('request', r('http://g/strata-kit/strata-loader.js'));
    p.emit('request', r('http://g/kinXling.js'));
    p.emit('request', wasm);
    p.later = () => p.emit('requestfailed', wasm);
  });
  check(same(got.seen.events, [{ type: 'request', kind: 'wasm', id: 1, url: 'http://g/kin.ling.wasm' }, { type: 'failed', id: 1, url: 'http://g/kin.ling.wasm' }])
    && same(got.seen.fallback, { text: 'needs WebGL 2', media: true, wide: false }),
  'PlaywrightLoaderProbe: records only <engine>.js/.wasm requests (the name taken literally) and how the .wasm ended');
  check(same(got.log, [['goto', 'http://g/', { waitUntil: 'commit' }], ['waitForFunction', { timeout: 30000 }], ['screenshot', { path: 'out/no-webgl2.png' }], ['wait', 100], ['close']])
    && typeof got.init === 'function', 'PlaywrightLoaderProbe: waits 30 s for the fallback, screenshots it, settles the .wasm request, closes its context');
  got = await run((p) => { p.emit('request', wasm); }, { settle: false });
  check(!got.log.some((l) => l[0] === 'wait') && got.seen.events.length === 1, 'PlaywrightLoaderProbe: without settle it does not wait');
  got = await run((p) => { p.emit('request', wasm); });
  check(got.log.filter((l) => l[0] === 'wait').length === 50, 'PlaywrightLoaderProbe: settling gives up after 5 s');
  // shellState
  const sp = { waitForFunction: async () => { throw new Error('timeout'); }, evaluate: async () => ({ hidden: false, state: 'loading' }) };
  check(same(await PlaywrightLoaderProbe({}).shellState(sp), { hidden: false, state: 'loading' }), 'PlaywrightLoaderProbe: shellState reads the shell even when it never hides');
}

// ---- the layering ---------------------------------------------------------------

// Returns the violations in a smoke kit tree. Layers: core/ and checks/ (pure),
// ports/ (types only), adapters/ (one each), service.cjs (the root).
function layerProblems(root) {
  const bad = [];
  const files = [];
  const walk = (d) => fs.readdirSync(path.join(root, d), { withFileTypes: true }).forEach((e) => {
    const rel = path.posix.join(d, e.name);
    if (e.isDirectory()) walk(rel); else files.push(rel);
  });
  walk('.');
  const layerOf = (f) => {
    const top = f.replace(/^\.\//, '').split('/')[0];
    return { core: 'core', checks: 'core', ports: 'port', adapters: 'adapter', 'service.cjs': 'service' }[top] || 'unknown';
  };
  const strip = (src) => src.replace(/\/\*[\s\S]*?\*\//g, '').replace(/(^|[^:'"\\])\/\/.*$/gm, '$1');
  for (const f of files) {
    const rel = f.replace(/^\.\//, '');
    const layer = layerOf(rel);
    if (!rel.endsWith('.cjs')) { bad.push(`${rel}: not a .cjs file`); continue; }
    if (layer === 'unknown') { bad.push(`${rel}: not in core/, checks/, ports/, adapters/ or service.cjs`); continue; }
    const code = strip(fs.readFileSync(path.join(root, rel), 'utf8'));
    const requires = [...code.matchAll(/require\(\s*['"]([^'"]+)['"]\s*\)/g)].map((m) => m[1]);
    for (const r of requires) {
      if (r.startsWith('.')) {
        const to = layerOf(path.posix.normalize(path.posix.join(path.posix.dirname(rel), r)));
        if ((layer === 'core' || layer === 'port') && to !== 'core' && to !== 'port') bad.push(`${rel}: the ${layer} requires ${r} (dependencies point inward)`);
        if (layer === 'adapter' && (to === 'adapter' || to === 'service')) bad.push(`${rel}: an adapter requires ${r}`);
      } else if (layer === 'core' && r !== 'zlib') bad.push(`${rel}: the core requires ${r}`);
    }
    if (layer === 'core' && /\b(process|console|document|window|setTimeout|setInterval)\b|Date\.now/.test(code)) {
      bad.push(`${rel}: the core touches the process, the console, a page or the clock`);
    }
    if (layer === 'port') {
      if (code.replace(/['"]use strict['"];?/, '').trim()) bad.push(`${rel}: a port holds code`);
      const src = fs.readFileSync(path.join(root, rel), 'utf8');
      const ifaces = src.split('@typedef').slice(1).filter((t) => /@property \{function/.test(t.split('@typedef')[0]));
      if (ifaces.length !== 1) bad.push(`${rel}: a port declares ${ifaces.length} interfaces, not one`);
    }
    if (layer === 'adapter') {
      const tops = [...code.matchAll(/^(?:async\s+)?function\s+(\w+)|^class\s+(\w+)/gm)];
      const exp = code.match(/^module\.exports\s*=\s*(\w+);\s*$/m);
      if (tops.length !== 1 || !exp || exp[1] !== (tops[0][1] || tops[0][2])) bad.push(`${rel}: an adapter file defines and exports exactly one adapter (found ${tops.length})`);
    }
  }
  return bad;
}

function layerChecks() {
  const bad = layerProblems(KIT);
  check(bad.length === 0, `layers: dependencies point inward, one port or adapter per file${bad.length ? ': ' + bad.join('; ') : ''}`);
  const plant = (edit) => {
    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'smoke-kit-layers-'));
    fs.cpSync(KIT, tmp, { recursive: true });
    edit(tmp);
    const found = layerProblems(tmp);
    fs.rmSync(tmp, { recursive: true, force: true });
    return found;
  };
  const append = (f, text) => (d) => fs.appendFileSync(path.join(d, f), text);
  check(plant(append('core/poll.cjs', "\nconst A = require('../adapters/fs-artifacts.cjs');\n")).some((b) => /core\/poll\.cjs: the core requires/.test(b)),
    'layers: a core that requires an adapter fails the check');
  check(plant(append('checks/loader.cjs', '\nconst exit = () => process.exit(1);\n')).some((b) => /checks\/loader\.cjs: the core touches/.test(b)),
    'layers: a check that touches the process fails the check');
  check(plant(append('core/args.cjs', "\nconst fs = require('fs');\n")).some((b) => /core\/args\.cjs: the core requires fs/.test(b)),
    'layers: a core that requires fs fails the check');
  check(plant(append('adapters/fs-artifacts.cjs', '\nfunction Another() {}\n')).some((b) => /fs-artifacts\.cjs: an adapter file defines/.test(b)),
    'layers: a second adapter in one file fails the check');
  check(plant(append('adapters/playwright-loader-probe.cjs', "\nconst s = require('../service.cjs');\n")).some((b) => /an adapter requires \.\.\/service\.cjs/.test(b)),
    'layers: an adapter that requires the service fails the check');
  check(plant(append('ports/artifacts.cjs', '\nmodule.exports = { x: 1 };\n')).some((b) => /ports\/artifacts\.cjs: a port holds code/.test(b)),
    'layers: a port with code fails the check');
  check(plant(append('ports/artifacts.cjs', '\n/* @typedef {Object} Other\n   @property {function(): void} go */\n')).some((b) => /declares 2 interfaces/.test(b)),
    'layers: a second interface in one port file fails the check');
  check(plant((d) => fs.writeFileSync(path.join(d, 'helpers.cjs'), "'use strict';\n")).some((b) => /helpers\.cjs: not in core/.test(b)),
    'layers: a file outside the layers fails the check');
}

// ---- optional: the real adapters in Chromium --------------------------------------

async function browserChecks(url, engine) {
  const playwright = require('playwright');
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'smoke-kit-browser-'));
  const browser = PlaywrightBrowser(playwright);
  try {
    const { page, errors } = await browser.start({ phone: false, userAgentTag: 'smoke-kit headless' });
    await page.goto(url, { waitUntil: 'commit' });
    const probe = PlaywrightLoaderProbe(browser);
    const shell = loader.shellFinished(await probe.shellState(page));
    check(shell.ok, `browser: ${shell.message}`);
    const seen = await probe.withoutWebgl2({ url, engine, shotPath: path.join(tmp, 'no-webgl2.png'), settle: true });
    const why = loader.saysWhy(seen.fallback);
    check(why.ok, `browser: without WebGL 2 the shell says why${why.ok ? '' : ': ' + why.message}`);
    const none = loader.nothingDownloads(seen, 'cancel-aware');
    check(none.ok, `browser: ${none.message}`);
    check(colourCount(fs.readFileSync(path.join(tmp, 'no-webgl2.png'))) > 1, 'browser: the fallback screenshot decodes and is not one flat colour');
    check(errors.length === 0, `browser: no page errors${errors.length ? ': ' + errors.join(' | ') : ''}`);
  } finally {
    await browser.close();
    fs.rmSync(tmp, { recursive: true, force: true });
  }
}

(async () => {
  await pollChecks();
  loaderVerdictChecks();
  await serviceChecks();
  await adapterChecks();
  layerChecks();
  const at = process.argv.indexOf('--url');
  if (at > 0) {
    const e = process.argv.indexOf('--engine');
    await browserChecks(process.argv[at + 1], e > 0 ? process.argv[e + 1] : 'example');
  }
  console.log(failures ? `\n${failures} check(s) failed` : '\nall checks passed');
  process.exit(failures ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(1); });
