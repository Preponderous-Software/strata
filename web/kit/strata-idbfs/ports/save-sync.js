/* strata-idbfs port: SaveSync (web/kit/strata-idbfs, docs/WEB.md).

   Declares a type only; no code runs from this file.

   @typedef {Object} SaveSync
   @property {function(function((*|null)): void): void} flush
     Starts writing every save the game has made to lasting storage, and
     calls done(err) once when that write ends: err is null when it was
     stored, anything else when it was not. It never calls done before it
     returns (the write is asynchronous), never calls it twice, and does not
     throw. The core never starts a second flush before done is called.
     Adapter: adapters/emscripten-idbfs-sync.js (FS.syncfs(false, done)).
*/
