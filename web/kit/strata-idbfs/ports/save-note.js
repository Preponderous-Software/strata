/* strata-idbfs port: SaveNote (web/kit/strata-idbfs, docs/WEB.md).

   Declares a type only; no code runs from this file.

   @typedef {Object} SaveNote
   @property {function((*|null)): void} show
     Tells the player whether the latest save is stored: err is null when it
     is, the error otherwise. Called only for a flush with no save queued
     behind it, so it always speaks for the latest save. Synchronous; does
     not throw. Adapter: adapters/dom-save-note.js (an element's text).
*/
