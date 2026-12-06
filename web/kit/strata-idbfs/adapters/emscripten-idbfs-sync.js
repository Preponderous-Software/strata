/* strata-idbfs adapter: EmscriptenIdbfsSync, the SaveSync port
   (ports/save-sync.js) over Emscripten's IDBFS: FS.syncfs(false, done)
   writes the whole mounted tree to IndexedDB. */
(function (root) {
  'use strict';
  var ns = root['StrataIdbfs'] = root['StrataIdbfs'] || {};

  /** @param {{syncfs: function(boolean, function(*)): void}} fs Emscripten's FS */
  ns['EmscriptenIdbfsSync'] = function EmscriptenIdbfsSync(fs) {
    return { 'flush': function (done) { fs.syncfs(false, done); } };
  };
})(typeof globalThis !== 'undefined' ? globalThis : typeof window !== 'undefined' ? window : this);
