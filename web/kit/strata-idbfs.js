/* strata-idbfs.js: flushes a game's IndexedDB saves (Emscripten IDBFS) one
   flush at a time, and says in the page whether the latest save is stored.

   Part of the Strata web kit (docs/WEB.md, "The web kit"). A classic script
   with no dependencies, written in ES5 so it can also go into Emscripten's
   glue with --pre-js (the game's own page code then makes the flusher on
   its first save, once the glue has run). It defines window.StrataIdbfs and
   nothing else; tests/web/strata_idbfs_js.cjs checks it in Node.

     var saves = StrataIdbfs.flusher(FS, 'mygame', function (text, err) {
       document.getElementById('saveNote').textContent = text;
     });
     saves.flush();             // after each save the game writes to IDBFS

   - FS.syncfs(false, ...) writes the whole mounted tree to IndexedDB. A
     flush asked for while one runs is not started beside it: one more flush
     is queued, and it runs when the first ends. Any number of saves during
     a flush cost exactly one more flush.
   - The note speaks only for a flush with no save queued behind it, so it
     never says "Saved" for a flush that may not hold the latest save.
     note(text, err) gets StrataIdbfs.SAVED or StrataIdbfs.FAILED, and the
     error (or null).
   - A failed flush is logged as "<label>: could not store the save: <err>".
     It is not retried by itself; the next save flushes again.
*/
(function (root) {
  'use strict';

  var SAVED = 'Saved in this browser';
  var FAILED = 'Could not store the save in this browser';

  function flusher(fs, label, note) {
    var syncing = false, again = false;
    function flush() {
      if (syncing) { again = true; return; }
      syncing = true;
      fs.syncfs(false, function (err) {
        syncing = false;
        if (err) console.warn(label + ': could not store the save: ' + err);
        // A save made while this flush ran may not be in it: flush again, and
        // let the note speak only for a flush that holds the latest save.
        if (again) { again = false; flush(); return; }
        if (note) note(err ? FAILED : SAVED, err || null);
      });
    }
    return { 'flush': flush };
  }

  var api = { 'flusher': flusher, 'SAVED': SAVED, 'FAILED': FAILED, 'version': 1 };
  root['StrataIdbfs'] = api;
})(typeof globalThis !== 'undefined' ? globalThis : typeof window !== 'undefined' ? window : this);
