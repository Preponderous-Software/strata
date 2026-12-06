#!/usr/bin/env node
// web/kit/strata-idbfs/ (the IndexedDB save flush) in plain Node: no browser,
// no IndexedDB, no build. The core runs against fakes of its three ports,
// whose callbacks the test ends itself, so it checks the order of events a
// browser only shows with timing luck:
//
//   - one save: one flush, and the note after it;
//   - saves while a flush runs: exactly one more flush, however many saves;
//   - the note is shown only after the last flush, never for a flush that
//     had a save queued behind it;
//   - every failed flush is logged, and the note says whether the latest
//     save is stored;
//   - no flush ever starts while another runs (a long random sequence).
//
// Then each production adapter against its port's contract, the composition
// root with a fake FS, document and console (the games' exact texts), and
// the layering: core.js touches no FS, DOM or console and names no adapter
// or service, ports hold one typedef and no code, each other file defines
// one thing. The layer check is also run on planted violations, to show it
// can fail.
//
//   node tests/web/strata_idbfs_js.cjs
//
// Exit code 0 when every check passed.
const fs = require('fs');
const os = require('os');
const path = require('path');
const vm = require('vm');

let failures = 0;
const check = (ok, what) => {
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`);
  if (!ok) failures++;
};
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

const KIT = path.join(__dirname, '..', '..', 'web', 'kit', 'strata-idbfs');
// The runtime files, in the order a page loads them (docs/WEB.md).
const RUNTIME = ['core.js', 'adapters/emscripten-idbfs-sync.js', 'adapters/dom-save-note.js',
  'adapters/console-save-log.js', 'service.js'];
const PORTS = ['ports/save-sync.js', 'ports/save-note.js', 'ports/save-log.js'];

// Loads the files as a page would (classic scripts in one fresh global).
function load(globals, files) {
  const ctx = vm.createContext(Object.assign({}, globals));
  for (const f of files || RUNTIME.concat(PORTS)) {
    vm.runInContext(fs.readFileSync(path.join(KIT, f), 'utf8'), ctx, { filename: f });
  }
  return ctx;
}

// ---- fakes of the three ports ----------------------------------------------

// SaveSync: records each flush and keeps its done until the test calls end(err).
function FakeSaveSync() {
  const f = {
    flushes: 0, pending: [], running: 0, maxRunning: 0,
    flush(done) {
      f.flushes++; f.running++;
      f.maxRunning = Math.max(f.maxRunning, f.running);
      f.pending.push(done);
    },
    end(err) {
      const done = f.pending.shift();
      if (!done) throw new Error('no flush is running');
      f.running--;
      done(err || null);
    },
  };
  return f;
}
function FakeSaveNote() { const n = { shown: [], show(err) { n.shown.push(err === null ? null : String(err)); } }; return n; }
function FakeSaveLog() { const l = { failed: [], flushFailed(err) { l.failed.push(String(err)); } }; return l; }

function setup() {
  const S = load({}).StrataIdbfs;
  const sync = FakeSaveSync(), note = FakeSaveNote(), log = FakeSaveLog();
  return { S, sync, note, log, saves: S.SaveFlush(sync, note, log) };
}

// ---- the core ----------------------------------------------------------------

{
  const { sync, note, log, saves } = setup();
  saves.flush();
  check(sync.flushes === 1, 'one save: one flush');
  check(note.shown.length === 0, 'one save: no note while the flush runs');
  sync.end();
  check(same(note.shown, [null]), 'one save: the note says stored after the flush');
  check(log.failed.length === 0, 'one save: nothing logged');
}

{
  const { sync, note, saves } = setup();
  saves.flush(); saves.flush(); saves.flush(); saves.flush();
  check(sync.flushes === 1, 'three saves during a flush start no flush beside it');
  sync.end();
  check(sync.flushes === 2, 'three saves during a flush cost exactly one more flush');
  check(note.shown.length === 0, 'no note for a flush that had a save queued behind it');
  sync.end();
  check(same(note.shown, [null]), 'the note is shown once, after the last flush');
  check(sync.flushes === 2 && sync.pending.length === 0, 'nothing more is flushed after that');
  saves.flush();
  sync.end();
  check(sync.flushes === 3 && note.shown.length === 2, 'a later save flushes and notes again');
}

{
  const { sync, note, saves } = setup();
  saves.flush(); saves.flush();
  sync.end();
  saves.flush();
  sync.end();
  check(sync.flushes === 3 && note.shown.length === 0, 'a save during the queued flush queues one more, no note yet');
  sync.end();
  check(note.shown.length === 1 && sync.maxRunning === 1, 'one note after the third flush, never two flushes at once');
}

{
  const { sync, note, log, saves } = setup();
  saves.flush();
  sync.end('QuotaExceededError');
  check(same(log.failed, ['QuotaExceededError']), 'a failed flush is logged with its error');
  check(same(note.shown, ['QuotaExceededError']), 'a failed last flush: the note says not stored, with the error');
  check(sync.flushes === 1, 'a failure is not retried by itself');
  saves.flush();
  sync.end();
  check(same(note.shown, ['QuotaExceededError', null]), 'the next save after a failure flushes and says stored');
}

{
  const { sync, note, log, saves } = setup();
  saves.flush(); saves.flush();
  let loggedBeforeNextFlush = null;
  const orig = sync.flush;
  sync.flush = (done) => { loggedBeforeNextFlush = log.failed.length === 1; orig(done); };
  sync.end('boom');
  check(same(log.failed, ['boom']), 'a failure in a superseded flush is still logged');
  check(loggedBeforeNextFlush === true, 'and logged before the queued flush starts');
  check(note.shown.length === 0 && sync.flushes === 2, 'and the queued flush runs, with no note yet');
  sync.end();
  check(same(note.shown, [null]), 'the note speaks for the last flush');
}

{
  const { sync, note, saves } = setup();
  saves.flush(); saves.flush();
  sync.end();
  sync.end('gone');
  check(same(note.shown, ['gone']), 'a failure in the last flush is the note, though the one before it succeeded');
}

// A long random run: never two flushes at once, a note never shown by a
// flush that starts another, and the last save is covered by a later flush.
{
  let seed = 12345;
  const rand = () => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed / 0x7fffffff; };
  const { sync, note, saves } = setup();
  let ok = true, flushesAtLastSave = 0, notesAtLastSave = 0;
  for (let i = 0; i < 5000; i++) {
    if (rand() < 0.55) {
      saves.flush(); flushesAtLastSave = sync.flushes; notesAtLastSave = note.shown.length;
    } else if (sync.pending.length) {
      const before = sync.flushes, notes = note.shown.length;
      sync.end(rand() < 0.1 ? 'err' : null);
      if (note.shown.length > notes && sync.flushes !== before) ok = false;
    }
    if (sync.running > 1) ok = false;
  }
  while (sync.pending.length) sync.end();
  check(sync.maxRunning === 1, 'random run: never two flushes at once');
  check(ok, 'random run: a note is never shown by a flush that starts another');
  check(note.shown.length > notesAtLastSave, 'random run: a note follows the last save');
  check(sync.flushes - flushesAtLastSave <= 1, 'random run: at most one flush after the last save started one');
}

// ---- the adapters, against their ports' contracts ---------------------------

{
  const S = load({}).StrataIdbfs;
  const calls = [];
  let cb = null;
  const a = S.EmscriptenIdbfsSync({ syncfs(populate, done) { calls.push(populate); cb = done; } });
  const got = [];
  a.flush((err) => got.push(err));
  check(same(calls, [false]), 'EmscriptenIdbfsSync: flush is FS.syncfs(false, ...)');
  check(got.length === 0, 'EmscriptenIdbfsSync: done is not called before the write ends');
  cb(null); cb = null;
  a.flush((err) => got.push(err));
  cb('denied');
  check(same(got, [null, 'denied']), 'EmscriptenIdbfsSync: done gets null, or the error');
}

{
  const S = load({}).StrataIdbfs;
  const els = { saveNote: { textContent: 'Saves in this browser' } };
  const looked = [];
  const n = S.DomSaveNote({ getElementById(id) { looked.push(id); return els[id]; } }, 'saveNote');
  n.show(null);
  check(els.saveNote.textContent === 'Saved in this browser', 'DomSaveNote: stored is "Saved in this browser"');
  els.saveNote = { textContent: '' };
  n.show(new Error('x'));
  check(els.saveNote.textContent === 'Could not store the save in this browser',
    'DomSaveNote: not stored is "Could not store the save in this browser", in the element as it is now');
  check(same(looked, ['saveNote', 'saveNote']), 'DomSaveNote: looks the element up by its id each time');
}

{
  const S = load({}).StrataIdbfs;
  const warned = [];
  S.ConsoleSaveLog({ warn: (t) => warned.push(t) }, 'kindling').flushFailed(new Error('QuotaExceededError'));
  check(same(warned, ['kindling: could not store the save: Error: QuotaExceededError']),
    'ConsoleSaveLog: "<label>: could not store the save: <err>"');
}

// ---- the composition root, as a game's page uses it --------------------------

{
  const warned = [], calls = [], pending = [];
  const el = { textContent: 'Saves in this browser' };
  const ctx = load({
    console: { warn: (t) => warned.push(String(t)), log() {} },
    document: { getElementById: (id) => (id === 'saveNote' ? el : null) },
  }, RUNTIME);
  const FS = { syncfs(populate, done) { calls.push(populate); pending.push(done); } };
  const saves = ctx.StrataIdbfs.saveFlusher(FS, 'atman', 'saveNote');
  saves.flush(); saves.flush();
  pending.shift()('boom');
  check(same(warned, ['atman: could not store the save: boom']) && el.textContent === 'Saves in this browser',
    'saveFlusher: a superseded failure is warned in the games\' words, the note left alone');
  pending.shift()(null);
  check(same(calls, [false, false]) && el.textContent === 'Saved in this browser',
    'saveFlusher: two syncfs(false), then "Saved in this browser"');
  saves.flush();
  pending.shift()('quota');
  check(el.textContent === 'Could not store the save in this browser' && warned.length === 2,
    'saveFlusher: a failed last flush is warned and noted');
  const added = Object.keys(ctx).filter((k) => k !== 'console' && k !== 'document');
  check(same(added, ['StrataIdbfs']), `the scripts add one global, StrataIdbfs (got ${added.join(', ')})`);
  check(same(Object.keys(ctx.StrataIdbfs).sort(),
    ['ConsoleSaveLog', 'DomSaveNote', 'EmscriptenIdbfsSync', 'SaveFlush', 'saveFlusher']),
    'StrataIdbfs holds the core, the three adapters and saveFlusher');
}

// ---- the layering --------------------------------------------------------------

// Returns the violations in a strata-idbfs tree: the layer of each file comes
// from its place (core.js, ports/, adapters/, service.js).
function checkLayers(dir) {
  const bad = [];
  // Comments, and every file's last line, which finds the global object
  // (and so names window), are not code a layer depends on.
  const FOOTER = "})(typeof globalThis !== 'undefined' ? globalThis : typeof window !== 'undefined' ? window : this);";
  const strip = (src) => src.split(FOOTER).join('})();').replace(/\/\*[\s\S]*?\*\//g, '').replace(/\/\/.*$/gm, '');
  const files = [];
  const walk = (d) => {
    for (const e of fs.readdirSync(d, { withFileTypes: true })) {
      const p = path.join(d, e.name);
      if (e.isDirectory()) walk(p); else if (e.name.endsWith('.js')) files.push(path.relative(dir, p).split(path.sep).join('/'));
    }
  };
  walk(dir);
  const layerOf = (f) => (f === 'core.js' ? 'core' : f === 'service.js' ? 'service'
    : f.startsWith('ports/') ? 'port' : f.startsWith('adapters/') ? 'adapter' : 'unknown');
  const defines = {}, names = {};
  for (const f of files) {
    const code = strip(fs.readFileSync(path.join(dir, f), 'utf8'));
    defines[f] = [...code.matchAll(/ns\[\s*'([A-Za-z_$][\w$]*)'\s*\]\s*=(?!=)/g)].map((m) => m[1]);
    names[f] = [...code.matchAll(/(?:ns|StrataIdbfs)\s*(?:\[\s*'([A-Za-z_$][\w$]*)'\s*\]|\.([A-Za-z_$][\w$]*))/g)]
      .map((m) => m[1] || m[2]);
  }
  const owner = {};
  for (const f of files) for (const n of defines[f]) owner[n] = f;
  for (const f of files) {
    const layer = layerOf(f);
    const raw = fs.readFileSync(path.join(dir, f), 'utf8');
    const code = strip(raw);
    if (layer === 'unknown') bad.push(`${f}: not in core.js, ports/, adapters/ or service.js`);
    if (layer === 'port') {
      if (code.trim() !== '') bad.push(`${f}: a port declares a type and runs no code`);
      const n = (raw.match(/@typedef\b/g) || []).length;
      if (n !== 1) bad.push(`${f}: a port file declares one typedef, not ${n}`);
      continue;
    }
    if (defines[f].length !== 1) bad.push(`${f}: defines ${defines[f].length} things (${defines[f].join(', ')}), not one`);
    for (const n of names[f]) {
      const to = owner[n] ? layerOf(owner[n]) : null;
      if (!to) continue;
      if ((layer === 'core' || layer === 'adapter') && (to === 'adapter' || to === 'service') && owner[n] !== f) {
        bad.push(`${f}: the ${layer} uses ${n} from ${owner[n]} (dependencies point inward)`);
      }
    }
    if (layer === 'core' && /\b(console|document|window|FS|syncfs|getElementById|indexedDB)\b/.test(code)) {
      bad.push(`${f}: the core touches FS, the DOM or the console`);
    }
  }
  return bad;
}

{
  const bad = checkLayers(KIT);
  check(bad.length === 0, `layers: dependencies point inward, one thing per file${bad.length ? ': ' + bad.join('; ') : ''}`);

  // Planted violations in a copy: the check must see each one.
  const plant = (edit) => {
    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'strata-idbfs-'));
    fs.cpSync(KIT, tmp, { recursive: true });
    edit(tmp);
    const out = checkLayers(tmp);
    fs.rmSync(tmp, { recursive: true, force: true });
    return out;
  };
  const coreImports = plant((d) => {
    const p = path.join(d, 'core.js');
    fs.writeFileSync(p, fs.readFileSync(p, 'utf8').replace('syncing = true;', "syncing = true; ns['DomSaveNote'];"));
  });
  check(coreImports.some((b) => /core\.js: the core uses DomSaveNote/.test(b)), 'layers: a core that uses an adapter fails the check');
  const coreConsole = plant((d) => {
    const p = path.join(d, 'core.js');
    fs.writeFileSync(p, fs.readFileSync(p, 'utf8').replace('syncing = false;', 'syncing = false; console.warn(err);'));
  });
  check(coreConsole.some((b) => /core\.js: the core touches/.test(b)), 'layers: a core that touches the console fails the check');
  const twoThings = plant((d) => {
    const p = path.join(d, 'adapters', 'dom-save-note.js');
    fs.writeFileSync(p, fs.readFileSync(p, 'utf8').replace("ns['DomSaveNote'] =", "ns['Other'] = 1;\n  ns['DomSaveNote'] ="));
  });
  check(twoThings.some((b) => /dom-save-note\.js: defines 2 things/.test(b)), 'layers: an adapter file that defines two things fails the check');
  const twoPorts = plant((d) => {
    fs.appendFileSync(path.join(d, 'ports', 'save-log.js'), '/** @typedef {Object} Extra */\n');
  });
  check(twoPorts.some((b) => /save-log\.js: a port file declares one typedef, not 2/.test(b)), 'layers: a port file with two typedefs fails the check');
}

if (failures) {
  console.log(`${failures} check(s) failed`);
  process.exit(1);
}
console.log('strata-idbfs: all checks passed');
