/* strata-idbfs adapter: ConsoleSaveLog, the SaveLog port (ports/save-log.js)
   as one console warning per failed flush: "<label>: could not store the
   save: <err>", the four games' own wording. */
(function (root) {
  'use strict';
  var ns = root['StrataIdbfs'] = root['StrataIdbfs'] || {};

  /** @param {{warn: function(string): void}} out @param {string} label */
  ns['ConsoleSaveLog'] = function ConsoleSaveLog(out, label) {
    return { 'flushFailed': function (err) { out.warn(label + ': could not store the save: ' + err); } };
  };
})(typeof globalThis !== 'undefined' ? globalThis : typeof window !== 'undefined' ? window : this);
