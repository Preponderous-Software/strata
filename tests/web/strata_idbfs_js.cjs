#!/usr/bin/env node
// web/kit/strata-idbfs.js in plain Node, with a fake FS.syncfs whose
// callbacks the test calls itself: no browser, no IndexedDB, no build.
// Checks the order of events a browser only shows with timing luck:
//
//   - one save: one flush (syncfs(false)), and the note after it;
//   - saves while a flush runs: exactly one more flush, however many saves;
//   - the note is written only after the last flush, never for a flush that
//     had a save queued behind it;
//   - an error is logged with the game's label and the note says so; an
//     error in a flush that had a save queued behind it is logged but the
//     note speaks for the flush after it;
//   - no flush ever starts while another runs (a long random sequence).
//
//   node tests/web/strata_idbfs_js.cjs
//
// Exit code 0 when every check passed.
const fs = require('fs');
const path = require('path');
const vm = require('vm');

let failures = 0;
const check = (ok, what) => {
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`);
  if (!ok) failures++;
};
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

const source = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'kit', 'strata-idbfs.js'), 'utf8');

// Loads the script as a page would (a classic script in a fresh global), with
// console.warn recorded, and returns its StrataIdbfs and the warnings.
function load() {
  const warnings = [];
  const sandbox = { console: { warn: (t) => warnings.push(String(t)), log() {} } };
  vm.createContext(sandbox);
  vm.runInContext(source, sandbox, { filename: 'strata-idbfs.js' });
  return { S: sandbox.StrataIdbfs, warnings };
}

// A fake FS: syncfs records each call and keeps its callback until the test
// ends that flush with done(err).
function fakeFs() {
  const f = {
    calls: [], pending: [], running: 0, maxRunning: 0,
    syncfs(populate, cb) {
      f.calls.push(populate);
      f.running++;
      f.maxRunning = Math.max(f.maxRunning, f.running);
      f.pending.push(cb);
    },
    done(err) {
      const cb = f.pending.shift();
      if (!cb) throw new Error('no flush is running');
      f.running--;
      cb(err || null);
    },
  };
  return f;
}

function setup(label) {
  const { S, warnings } = load();
  const fsx = fakeFs();
  const notes = [];
  const saves = S.flusher(fsx, label || 'game', (text, err) => notes.push([text, err ? String(err) : null]));
  return { S, warnings, fsx, notes, saves };
}

// The script defines exactly window.StrataIdbfs, with the two note texts the
// games showed before it.
{
  const { S } = load();
  check(S && typeof S.flusher === 'function', 'defines StrataIdbfs.flusher');
  check(S.SAVED === 'Saved in this browser', 'SAVED is "Saved in this browser"');
  check(S.FAILED === 'Could not store the save in this browser', 'FAILED is "Could not store the save in this browser"');
  check(S.version === 1, 'version is 1');
  const ctx = vm.createContext({ console });
  vm.runInContext(source, ctx);
  const added = Object.keys(ctx).filter((k) => k !== 'console');
  check(same(added, ['StrataIdbfs']), `adds one global, StrataIdbfs (got ${added.join(', ')})`);
}

// One save: one flush that writes (populate false); no note until it ends.
{
  const { fsx, notes, saves, warnings } = setup();
  saves.flush();
  check(same(fsx.calls, [false]), 'one save: syncfs(false) once');
  check(notes.length === 0, 'one save: no note while the flush runs');
  fsx.done();
  check(same(notes, [['Saved in this browser', null]]), 'one save: "Saved in this browser" after the flush');
  check(warnings.length === 0, 'one save: nothing logged');
}

// Saves while a flush runs: one more flush, the note only after it.
{
  const { fsx, notes, saves } = setup();
  saves.flush();
  saves.flush();
  saves.flush();
  saves.flush();
  check(fsx.calls.length === 1, 'three saves during a flush start no flush beside it');
  fsx.done();
  check(fsx.calls.length === 2, 'three saves during a flush cost exactly one more flush');
  check(notes.length === 0, 'no note for a flush that had a save queued behind it');
  fsx.done();
  check(same(notes, [['Saved in this browser', null]]), 'the note is written once, after the last flush');
  check(fsx.calls.length === 2 && fsx.pending.length === 0, 'nothing more is flushed after that');
  saves.flush();
  check(fsx.calls.length === 3, 'a later save flushes again');
  fsx.done();
  check(notes.length === 2, 'and writes the note again');
}

// A save during the extra flush queues one more again.
{
  const { fsx, notes, saves } = setup();
  saves.flush();
  saves.flush();
  fsx.done();
  saves.flush();
  fsx.done();
  check(fsx.calls.length === 3 && notes.length === 0, 'a save during the queued flush queues one more, no note yet');
  fsx.done();
  check(notes.length === 1 && fsx.maxRunning === 1, 'one note after the third flush, never two flushes at once');
}

// An error: logged with the label, and the note says so.
{
  const { fsx, notes, saves, warnings } = setup('kindling');
  saves.flush();
  fsx.done(new Error('QuotaExceededError'));
  check(same(warnings, ['kindling: could not store the save: Error: QuotaExceededError']),
    'an error is logged as "<label>: could not store the save: <err>"');
  check(same(notes, [['Could not store the save in this browser', 'Error: QuotaExceededError']]),
    'an error: the note is "Could not store the save in this browser", with the error');
  check(fsx.calls.length === 1, 'an error is not retried by itself');
  saves.flush();
  fsx.done();
  check(same(notes[1], ['Saved in this browser', null]), 'the next save after an error flushes and says "Saved"');
}

// An error in a flush with a save queued behind it: logged, then the queued
// flush runs and the note speaks for it.
{
  const { fsx, notes, saves, warnings } = setup('atman');
  saves.flush();
  saves.flush();
  fsx.done('boom');
  check(same(warnings, ['atman: could not store the save: boom']), 'an error in a superseded flush is still logged');
  check(notes.length === 0 && fsx.calls.length === 2, 'and the queued flush runs, with no note yet');
  fsx.done();
  check(same(notes, [['Saved in this browser', null]]), 'the note speaks for the last flush');
  const b = setup('familiar');
  b.saves.flush();
  b.saves.flush();
  b.fsx.done();
  b.fsx.done('gone');
  check(same(b.notes, [['Could not store the save in this browser', 'gone']]),
    'an error in the last flush is the note, though the one before it succeeded');
}

// No note function: flushes all the same.
{
  const { S } = load();
  const fsx = fakeFs();
  const saves = S.flusher(fsx, 'game');
  saves.flush();
  let threw = false;
  try { fsx.done(); } catch (e) { threw = true; }
  check(!threw && fsx.calls.length === 1, 'a flusher with no note function flushes and does not throw');
}

// A long random run of saves and flush ends: never two flushes at once,
// at most one flush after the last save, and the last note follows the last
// flush, which started after the last save.
{
  let seed = 12345;
  const rand = () => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed / 0x7fffffff; };
  const { fsx, notes, saves } = setup();
  let lastSaveAt = -1, ok = true;
  const starts = [];
  const orig = fsx.syncfs;
  fsx.syncfs = (p, cb) => { starts.push(fsx.calls.length); orig(p, cb); };
  let notesAtLastSave = 0;
  for (let i = 0; i < 5000; i++) {
    if (rand() < 0.55) {
      saves.flush(); lastSaveAt = fsx.calls.length; notesAtLastSave = notes.length;
    } else if (fsx.pending.length) {
      const before = fsx.calls.length;
      const noteCount = notes.length;
      fsx.done(rand() < 0.1 ? 'err' : null);
      // A note was written only if no flush was started by this end.
      if (notes.length > noteCount && fsx.calls.length !== before) ok = false;
    }
    if (fsx.running > 1) ok = false;
  }
  while (fsx.pending.length) fsx.done();
  check(fsx.maxRunning === 1, 'random run: never two flushes at once');
  check(ok, 'random run: a note is never written by a flush that starts another');
  check(notes.length > notesAtLastSave, 'random run: a note follows the last save');
  check(fsx.calls.length - lastSaveAt <= 1, 'random run: at most one flush after the last save started one');
}

if (failures) {
  console.log(`${failures} check(s) failed`);
  process.exit(1);
}
console.log('strata-idbfs.js: all checks passed');
