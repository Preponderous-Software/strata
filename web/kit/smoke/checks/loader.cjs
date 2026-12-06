// web/kit/smoke checks: the loading shell's verdicts (docs/WEB.md, "The web
// kit"). Pure: each takes what a LoaderProbe saw (ports/loader-probe.cjs) and
// returns {ok, message}, the message being the games' own words: the line a
// smoke script prints when the check passes, or the reason it fails with.
//
// They live beside the loader (web/kit/strata-loader.js) because they change
// with it: from Strata v0.10.0 the loader starts the .wasm download before
// its WebGL 2 probe and cancels it when the probe fails, so a page without
// WebGL 2 may start a .wasm request, but must cancel it ('cancel-aware').
// Before v0.10.0 no engine file was asked for at all ('legacy').
'use strict';

const MODES = ['cancel-aware', 'legacy'];

/** The loading shell finished on a page that can run the game.
    @param {{hidden: boolean, state: *}} shell */
function shellFinished(shell) {
  if (!shell.hidden || shell.state !== 'done') return { ok: false, message: 'the loading shell did not finish: ' + JSON.stringify(shell) };
  return { ok: true, message: 'ok: the loading shell showed and is gone' };
}

/** Without WebGL 2 the shell says why, and fits the page.
    @param {{text: string, media: boolean, wide: boolean}} fallback */
function saysWhy(fallback) {
  if (!/WebGL 2/.test(fallback.text) || fallback.wide) {
    return { ok: false, message: 'without WebGL 2 the shell did not say why: ' + JSON.stringify(fallback) };
  }
  return { ok: true, message: '' };
}

/** Without WebGL 2 nothing of the engine downloads.
    @param {{fallback: {media: boolean}, events: Array<{type: string, kind?: string, id: number, url: string}>}} seen
      every engine request ('request', kind 'js' or 'wasm') and how each
      .wasm request ended ('finished' or 'failed'), in the order they happened
    @param {string} mode 'cancel-aware' or 'legacy' (see the top of this file) */
function nothingDownloads(seen, mode) {
  if (!MODES.includes(mode)) throw new Error(`unknown loader check mode '${mode}' (${MODES.join(', ')})`);
  const said = 'ok: without WebGL 2 the shell ' + (seen.fallback.media ? 'shows the trailer and ' : '') + 'says why, and nothing of the engine downloads';
  if (mode === 'legacy') {
    const engine = seen.events.filter((e) => e.type === 'request').map((e) => e.url);
    if (engine.length) return { ok: false, message: 'without WebGL 2 the engine still downloaded: ' + engine.join(', ') };
    return { ok: true, message: said };
  }
  const engine = [], started = new Set(), cancelled = new Set();
  for (const e of seen.events) {
    if (e.type === 'request' && e.kind === 'js') engine.push(e.url);
    else if (e.type === 'request' && e.kind === 'wasm') started.add(e.id);
    else if (e.type === 'failed' && started.has(e.id)) cancelled.add(e.id);
    else if (e.type === 'finished' && started.has(e.id)) engine.push(e.url + ' (finished)');
  }
  if (engine.length || cancelled.size !== started.size) {
    return {
      ok: false,
      message: 'without WebGL 2 the engine still downloaded: ' + (engine.join(', ') || `${started.size - cancelled.size} .wasm request(s) not cancelled`),
    };
  }
  return { ok: true, message: said + (started.size ? ' (the started .wasm request was cancelled)' : '') };
}

module.exports = { MODES, shellFinished, saysWhy, nothingDownloads };
