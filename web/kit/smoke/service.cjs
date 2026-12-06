// web/kit/smoke: the boilerplate of a Strata game's browser smoke test
// (docs/WEB.md, "The web kit"). The composition root.
//
// Every game kept its own copy of the same harness around its own checks:
// the command line, Chromium with SwiftShader, page-error capture, fail()
// with a failure screenshot, a status poll, opening the page and waiting for
// the game, a PNG decoder to tell a drawn canvas from a flat one, and the
// loading shell's checks. A game's smoke script now keeps only its own
// checks:
//
//   const { startSmoke } = require('../strata-kit/smoke/service.cjs');
//   (async () => {
//     const smoke = await startSmoke({ playwright: require('playwright'), game: 'kindling' });
//     const { page, fail, until } = smoke;
//     await smoke.open();
//     ... the game's own checks ...
//     await smoke.loaderChecks();
//     await smoke.finish();                       // page errors, then 'OK (desktop)'
//   })().catch((e) => { console.error(e); process.exit(1); });
//
// Layout (dependencies point inward; tests/web/strata_smoke_kit_js.cjs checks):
//
//   game smoke script -> service.cjs -> core/ + checks/ (pure) -> ports/ <- adapters/
//
//   port                     adapter (production)                 fake (tests)
//   ports/browser.cjs        adapters/playwright-browser.cjs      FakeBrowser
//   ports/artifacts.cjs      adapters/fs-artifacts.cjs            FakeArtifacts
//   ports/loader-probe.cjs   adapters/playwright-loader-probe.cjs FakeLoaderProbe
//
//   core/args.cjs   the command line        core/poll.cjs  until(read, pred)
//   core/png.cjs    decodePng, colourCount  checks/loader.cjs  the loading shell's verdicts
//
// The options are the places the games' copies differed; each default is
// what most copies did, and a game passes its own value to keep what it
// does today:
//
//   game              the page's globals: window[game] (with .status(), a
//                     JSON string) and window[game + 'Status']   (required)
//   statusGlobal      the second global open() waits for, when a page names
//                     it differently (game + 'Status')
//   engine            the engine files' name, <engine>.js and .wasm (game)
//   userAgentTag      appended to the user agent (game + '-smoke headless');
//                     null leaves the device's user agent as it is
//   consoleErrorPrefix  put before each console.error kept in errors
//                     ('console: ')
//   usage             the usage line ('usage: smoke.cjs <url> <out-dir> [--phone]')
//   chromiumArgs      Chromium's flags (PlaywrightBrowser.CHROMIUM_ARGS)
//   readyTimeoutMs    how long open() waits for the game (90000)
//   readyPredicate    what open() waits for: a function run in the page with
//                     [game, statusGlobal] (both globals exist)
//   statusParse       turns what window[game].status() returned into the
//                     status() value (JSON.parse); a page whose status() is
//                     an object passes (s) => s
//   reload            what open({reload: true}) does: 'goto' opens the url
//                     again, 'reload' reloads, 'reload-then-goto' reloads
//                     and opens the url again if the reload does not commit
//                     ('goto')
//   reloadTimeoutMs   the timeout of a reload, and of the goto after one (120000)
//   reloadRetryNote   print a line when a reload is retried as a goto (false)
//   readyFailSaysReload  'the game never became ready after a reload' (false)
//   failShotTimeoutMs the failure screenshot's timeout (none: Playwright's)
//   failIncludesErrors  fail() also prints the page errors so far (false)
//   untilMs, untilPollMs  until()'s default time limit and poll (20000, 200)
//   loaderCheck       'cancel-aware' (Strata v0.10.0+), 'legacy' (before) or
//                     'none' (loaderChecks() does nothing) ('cancel-aware')
//
// deps replaces an adapter or the process (tests): browser, artifacts,
// probe, log ({log, error}), exit, now.
'use strict';
const { parseArgs } = require('./core/args.cjs');
const { colourCount } = require('./core/png.cjs');
const poll = require('./core/poll.cjs');
const loader = require('./checks/loader.cjs');
const PlaywrightBrowser = require('./adapters/playwright-browser.cjs');
const FsArtifacts = require('./adapters/fs-artifacts.cjs');
const PlaywrightLoaderProbe = require('./adapters/playwright-loader-probe.cjs');

const RELOADS = ['goto', 'reload', 'reload-then-goto'];

// open()'s default: window.<game> and its status global both exist.
const BOTH_GLOBALS = ([g, st]) => window[g] && window[st];

async function startSmoke(options, deps = {}) {
  const o = Object.assign({
    readyTimeoutMs: 90000, reload: 'goto', reloadTimeoutMs: 120000, reloadRetryNote: false,
    readyFailSaysReload: false, failIncludesErrors: false, untilMs: 20000, untilPollMs: 200,
    loaderCheck: 'cancel-aware', readyPredicate: BOTH_GLOBALS, statusParse: JSON.parse,
  }, options);
  if (!o.game) throw new Error('startSmoke: give the game (the name of its window global)');
  if (!RELOADS.includes(o.reload)) throw new Error(`startSmoke: reload must be one of ${RELOADS.join(', ')}`);
  if (o.loaderCheck !== 'none' && !loader.MODES.includes(o.loaderCheck)) {
    throw new Error(`startSmoke: loaderCheck must be none or one of ${loader.MODES.join(', ')}`);
  }
  const log = deps.log || console;
  const exit = deps.exit || ((code) => process.exit(code));
  const now = deps.now || Date.now;
  const engine = o.engine || o.game;
  const statusGlobal = o.statusGlobal || o.game + 'Status';

  const args = parseArgs(o.argv || process.argv.slice(2), o.usage);
  if (args.error) {
    log.error(args.error);
    exit(2);
    throw new Error(args.error);
  }
  const artifacts = deps.artifacts || FsArtifacts(args.outDir);
  const browser = deps.browser || PlaywrightBrowser(o.playwright, { chromiumArgs: o.chromiumArgs });
  const probe = deps.probe || PlaywrightLoaderProbe(browser);
  const userAgentTag = o.userAgentTag === null ? null : o.userAgentTag || o.game + '-smoke headless';
  const start = { phone: args.phone, userAgentTag };
  if (o.consoleErrorPrefix !== undefined) start.consoleErrorPrefix = o.consoleErrorPrefix;
  const { page, context, errors } = await browser.start(start);

  const fail = async (why) => {
    log.error('FAIL: ' + why + (o.failIncludesErrors && errors.length ? ' | errors: ' + errors.join(' | ') : ''));
    const shot = { path: artifacts.pathFor('failure.png') };
    if (o.failShotTimeoutMs) shot.timeout = o.failShotTimeoutMs;
    await page.screenshot(shot).catch(() => {});
    await browser.close();
    exit(1);
  };

  // The main loop keeps the load event from ever firing: wait for commit only.
  const open = async (opts = {}) => {
    const reload = !!opts.reload;
    if (reload && o.reload === 'reload') {
      await page.reload({ waitUntil: 'commit', timeout: o.reloadTimeoutMs });
    } else if (reload && o.reload === 'reload-then-goto') {
      // A software-drawn page can be slow to let go: one more try as a fresh navigation.
      await page.reload({ waitUntil: 'commit', timeout: o.reloadTimeoutMs }).catch(async (e) => {
        if (o.reloadRetryNote) log.log('(the reload did not commit: ' + String(e.message || e).split('\n')[0] + '; opening the page again)');
        await page.goto(args.url, { waitUntil: 'commit', timeout: o.reloadTimeoutMs });
      });
    } else {
      await page.goto(args.url, { waitUntil: 'commit' });
    }
    try {
      await page.waitForFunction(o.readyPredicate, [o.game, statusGlobal], { timeout: o.readyTimeoutMs });
    } catch (e) {
      await fail('the game never became ready' + (o.readyFailSaysReload && reload ? ' after a reload' : '') + ': ' + errors.join(' | '));
    }
  };

  const status = async (p = page) => o.statusParse(await p.evaluate((g) => window[g].status(), o.game));

  // Input is handled on the next frame, and SwiftShader frames are slow: poll.
  const until = (pred, ms = o.untilMs) =>
    poll.until(status, pred, { ms, pollMs: o.untilPollMs, now, sleep: (t) => page.waitForTimeout(t) });

  // The loading shell finished; and without WebGL 2 it says why, and the
  // engine never downloads (from Strata v0.10.0 a started .wasm request is
  // cancelled, never finished; the glue is not asked for at all).
  const loaderChecks = async () => {
    if (o.loaderCheck === 'none') return;
    const done = loader.shellFinished(await probe.shellState(page));
    if (!done.ok) return fail(done.message);
    log.log(done.message);
    const seen = await probe.withoutWebgl2({
      url: args.url, engine, shotPath: artifacts.pathFor('no-webgl2.png'), settle: o.loaderCheck === 'cancel-aware',
    });
    const why = loader.saysWhy(seen.fallback);
    if (!why.ok) return fail(why.message);
    const none = loader.nothingDownloads(seen, o.loaderCheck);
    if (!none.ok) return fail(none.message);
    log.log(none.message);
  };

  // The end of a passing run: no page errors, then 'OK (desktop)' or 'OK (phone)'.
  const finish = async () => {
    if (errors.length) await fail('page errors: ' + errors.join(' | '));
    log.log(`OK (${args.phone ? 'phone' : 'desktop'})`);
    await browser.close();
  };

  return {
    url: args.url, outDir: args.outDir, phone: args.phone, has: args.has,
    page, context, errors, browser,
    fail, open, status, until, loaderChecks, finish,
    colourCount, pathFor: artifacts.pathFor,
  };
}

module.exports = { startSmoke, RELOADS, BOTH_GLOBALS };
