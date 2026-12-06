// web/kit/smoke adapter: PlaywrightLoaderProbe, the LoaderProbe port
// (ports/loader-probe.cjs) on Playwright pages. It opens its fresh page
// through the SmokeBrowser port, so it works with any SmokeBrowser whose
// contexts are Playwright's.
'use strict';

/** @param {SmokeBrowser} browser @returns {LoaderProbe} */
function PlaywrightLoaderProbe(browser) {
  return {
    async shellState(page) {
      await page.waitForFunction(() => { const r = document.querySelector('.sk-loader'); return r && r.hidden; }, null, { timeout: 10000 }).catch(() => {});
      return page.evaluate(() => {
        const r = document.querySelector('.sk-loader');
        return { hidden: !!(r && r.hidden), state: window.StrataLoader && StrataLoader.state };
      });
    },

    async withoutWebgl2(o) {
      const bare = await browser.newContext(() => {
        const get = HTMLCanvasElement.prototype.getContext;
        HTMLCanvasElement.prototype.getContext = function (t, opts) { return t === 'webgl2' ? null : get.call(this, t, opts); };
      });
      const page = await bare.newPage();
      const name = o.engine.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
      const js = new RegExp(name + '\\.js$'), wasm = new RegExp(name + '\\.wasm$');
      const events = [], wasmIds = new Map();
      let next = 0, started = 0, ended = 0;
      page.on('request', (r) => {
        const kind = js.test(r.url()) ? 'js' : wasm.test(r.url()) ? 'wasm' : null;
        if (!kind) return;
        const id = ++next;
        if (kind === 'wasm') { wasmIds.set(r, id); started++; }
        events.push({ type: 'request', kind, id, url: r.url() });
      });
      const end = (type) => (r) => {
        if (!wasmIds.has(r)) return;
        ended++;
        events.push({ type, id: wasmIds.get(r), url: r.url() });
      };
      page.on('requestfailed', end('failed'));
      page.on('requestfinished', end('finished'));
      await page.goto(o.url, { waitUntil: 'commit' });
      await page.waitForFunction(() => window.StrataLoader && StrataLoader.state === 'fallback', null, { timeout: 30000 });
      const fallback = await page.evaluate(() => {
        const r = document.querySelector('.sk-loader');
        return { text: r.innerText, media: !!r.querySelector('video, img'), wide: document.documentElement.scrollWidth > innerWidth };
      });
      await page.screenshot({ path: o.shotPath });
      // A cancelled request is reported a moment after the fallback shows.
      if (o.settle) for (let i = 0; i < 50 && ended < started; i++) await page.waitForTimeout(100);
      await bare.close();
      return { fallback, events: events.slice() };
    },
  };
}

module.exports = PlaywrightLoaderProbe;
