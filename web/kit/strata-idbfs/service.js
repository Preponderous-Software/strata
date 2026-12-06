/* strata-idbfs: the IndexedDB save flush for a game that keeps its saves in
   Emscripten's IDBFS (docs/WEB.md, "The web kit"). The composition root.

   Classic ES5 scripts with no dependencies; together they define
   window.StrataIdbfs and nothing else. Load the runtime files in this order,
   as <script> tags or into the glue with --pre-js (then make the flusher on
   the first save, once the glue has run):

     core.js  adapters/emscripten-idbfs-sync.js  adapters/dom-save-note.js
     adapters/console-save-log.js  service.js

     var saves = StrataIdbfs.saveFlusher(FS, 'mygame', 'saveNote');
     saves.flush();             // after each save the game writes to IDBFS

   Layout (dependencies point inward; tests/web/strata_idbfs_js.cjs checks):

     game page -> service.js -> core.js (SaveFlush) -> ports <- adapters

     port                    adapter (production)                 fake (tests)
     ports/save-sync.js      adapters/emscripten-idbfs-sync.js    FakeSaveSync
     ports/save-note.js      adapters/dom-save-note.js            FakeSaveNote
     ports/save-log.js       adapters/console-save-log.js         FakeSaveLog

   A new storage backend is one new adapter file implementing SaveSync,
   passed to StrataIdbfs.SaveFlush in place of EmscriptenIdbfsSync.
*/
(function (root) {
  'use strict';
  var ns = root['StrataIdbfs'] = root['StrataIdbfs'] || {};

  /** @param {*} fs Emscripten's FS @param {string} label the game, for the log
      @param {string} noteId the id of the element that shows the note */
  ns['saveFlusher'] = function saveFlusher(fs, label, noteId) {
    return ns['SaveFlush'](ns['EmscriptenIdbfsSync'](fs), ns['DomSaveNote'](root['document'], noteId),
      ns['ConsoleSaveLog'](root['console'], label));
  };
})(typeof globalThis !== 'undefined' ? globalThis : typeof window !== 'undefined' ? window : this);
