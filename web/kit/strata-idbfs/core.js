/* strata-idbfs core: SaveFlush, the flush state machine (web/kit/strata-idbfs,
   docs/WEB.md). Pure policy: it touches no FS, DOM or console, only the
   three ports it is given (ports/save-sync.js, save-note.js, save-log.js).

   - One flush at a time. A flush asked for while one runs is not started
     beside it: one more is queued, and it runs when the first ends, so any
     number of saves during a flush cost exactly one more flush.
   - Every failed flush goes to the log, before anything else happens.
   - The note speaks only for a flush with no save queued behind it, so it
     never says "stored" for a flush that may not hold the latest save.
   - A failure is not retried by itself; the next save flushes again.
*/
(function (root) {
  'use strict';
  var ns = root['StrataIdbfs'] = root['StrataIdbfs'] || {};

  /** @param {SaveSync} sync @param {SaveNote} note @param {SaveLog} log */
  ns['SaveFlush'] = function SaveFlush(sync, note, log) {
    var syncing = false, again = false;
    function flush() {
      if (syncing) { again = true; return; }
      syncing = true;
      sync.flush(function (err) {
        syncing = false;
        if (err) log.flushFailed(err);
        // A save made while this flush ran may not be in it: flush again, and
        // let the note speak only for a flush that holds the latest save.
        if (again) { again = false; flush(); return; }
        note.show(err || null);
      });
    }
    return { 'flush': flush };
  };
})(typeof globalThis !== 'undefined' ? globalThis : typeof window !== 'undefined' ? window : this);
