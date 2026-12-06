// web/kit/smoke core: waiting for the game to show a change (docs/WEB.md,
// "The web kit"). Input reaches a Strata game on its next frame, and a
// SwiftShader frame is slow, so a smoke script polls the game's status until
// a predicate holds or the time is up. Pure policy: the clock, the sleep and
// the status read are passed in.
'use strict';

/**
 * Reads the status, then reads again every pollMs until pred holds or ms
 * have passed; returns the last status read (whether or not pred holds: the
 * caller says what failed). Always reads at least once.
 *
 * @param {function(): Promise<*>} read the game's status
 * @param {function(*): boolean} pred
 * @param {{ms: number, pollMs: number, now: function(): number,
 *          sleep: function(number): Promise<void>}} o
 */
async function until(read, pred, o) {
  const end = o.now() + o.ms;
  let st = await read();
  while (!pred(st) && o.now() < end) {
    await o.sleep(o.pollMs);
    st = await read();
  }
  return st;
}

module.exports = { until };
