/* web/kit/smoke port: Artifacts (docs/WEB.md, "The web kit").

   Declares a type only; no code runs from this file.

   @typedef {Object} Artifacts
   @property {function(string): string} pathFor
     Where a file of this name (a screenshot, 'failure.png') is written: a
     path in the run's output directory, which exists once the adapter is
     made. Never throws for a plain file name.
   Adapter: adapters/fs-artifacts.cjs (a directory on disk).
*/
'use strict';
