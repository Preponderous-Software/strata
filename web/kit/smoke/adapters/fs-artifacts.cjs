// web/kit/smoke adapter: FsArtifacts, the Artifacts port (ports/artifacts.cjs)
// as a directory on disk, made (with its parents) when the adapter is.
'use strict';
const fs = require('fs');
const path = require('path');

/** @param {string} dir the run's output directory @returns {Artifacts} */
function FsArtifacts(dir) {
  fs.mkdirSync(dir, { recursive: true });
  return { pathFor: (name) => path.join(dir, name) };
}

module.exports = FsArtifacts;
