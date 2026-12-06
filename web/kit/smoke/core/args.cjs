// web/kit/smoke core: the smoke script's command line (docs/WEB.md, "The web
// kit"). Pure: it reads only the array it is given, and prints and exits
// nothing (the composition root, service.cjs, does that).
//
//   node web/smoke/smoke.cjs <url> <out-dir> [--phone] [--other-flag ...]
//
// The url and the out-dir are the first two words, as every game's smoke
// script has read them (`const [url, outDir] = process.argv.slice(2)`), and a
// flag is any word that equals it.
'use strict';

const USAGE = 'usage: smoke.cjs <url> <out-dir> [--phone]';

/**
 * @param {string[]} argv the words after the script (process.argv.slice(2))
 * @param {string} [usage] the line to show when the url or out-dir is missing
 * @returns {{url: string, outDir: string, phone: boolean, has: function(string): boolean}
 *          | {error: string}}
 */
function parseArgs(argv, usage) {
  const [url, outDir] = argv;
  if (!url || !outDir) return { error: usage || USAGE };
  return { url, outDir, phone: argv.includes('--phone'), has: (flag) => argv.includes(flag) };
}

module.exports = { parseArgs, USAGE };
