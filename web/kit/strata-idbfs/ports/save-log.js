/* strata-idbfs port: SaveLog (web/kit/strata-idbfs, docs/WEB.md).

   Declares a type only; no code runs from this file.

   @typedef {Object} SaveLog
   @property {function(*): void} flushFailed
     Records that one flush failed, with its error. Called for every failed
     flush, also one whose note is then given by a flush queued behind it
     (SaveNote is not), and before that flush starts. Synchronous; does not
     throw. Adapter: adapters/console-save-log.js (console.warn).
*/
