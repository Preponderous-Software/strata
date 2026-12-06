// web/kit/smoke adapter: PlaywrightBrowser, a SmokeBrowser (ports/browser.cjs)
// in headless Chromium, which draws WebGL 2 with SwiftShader on the CPU.
//
// Playwright is passed in (the game's require('playwright')), so this file
// needs no node_modules of its own: the games keep Playwright in web/smoke/.
'use strict';

// The flags every game's smoke script launched Chromium with.
const CHROMIUM_ARGS = ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'];

/**
 * @param {*} playwright the playwright module
 * @param {{chromiumArgs?: string[], phoneDevice?: string}} [o]
 *   chromiumArgs: the launch flags (default CHROMIUM_ARGS); phoneDevice: the
 *   Playwright device a phone run uses (default 'iPhone 13')
 * @returns {SmokeBrowser}
 */
function PlaywrightBrowser(playwright, o = {}) {
  const args = o.chromiumArgs || CHROMIUM_ARGS;
  let browser = null, device = null;
  return {
    async start(spec) {
      browser = await playwright.chromium.launch({ args });
      const base = spec.phone ? playwright.devices[o.phoneDevice || 'iPhone 13'] : { viewport: { width: 1280, height: 800 } };
      // "headless" in the tag keeps arcade from counting a smoke run as a play.
      // No tag (null): the device's own user agent, Playwright's when it has none.
      device = spec.userAgentTag === null ? { ...base } : { ...base, userAgent: (base.userAgent || 'Mozilla/5.0') + ' ' + spec.userAgentTag };
      const prefix = spec.consoleErrorPrefix === undefined ? 'console: ' : spec.consoleErrorPrefix;
      const context = await browser.newContext(device);
      const page = await context.newPage();
      const errors = [];
      page.on('pageerror', (e) => errors.push(String(e)));
      page.on('console', (m) => { if (m.type() === 'error') errors.push(prefix + m.text()); });
      return { page, context, errors };
    },
    async newContext(init) {
      const context = await browser.newContext(device);
      if (init) await context.addInitScript(init);
      return context;
    },
    async close() {
      if (browser) await browser.close().catch(() => {});
    },
  };
}
PlaywrightBrowser.CHROMIUM_ARGS = CHROMIUM_ARGS;

module.exports = PlaywrightBrowser;
