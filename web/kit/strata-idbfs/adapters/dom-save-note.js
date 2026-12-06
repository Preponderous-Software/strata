/* strata-idbfs adapter: DomSaveNote, the SaveNote port (ports/save-note.js)
   as the text of one element, looked up by id each time (the element may be
   replaced). The texts are the four games' own. */
(function (root) {
  'use strict';
  var ns = root['StrataIdbfs'] = root['StrataIdbfs'] || {};

  /** @param {{getElementById: function(string): *}} doc @param {string} id */
  ns['DomSaveNote'] = function DomSaveNote(doc, id) {
    return {
      'show': function (err) {
        doc.getElementById(id).textContent = err ? 'Could not store the save in this browser' : 'Saved in this browser';
      },
    };
  };
})(typeof globalThis !== 'undefined' ? globalThis : typeof window !== 'undefined' ? window : this);
