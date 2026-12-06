/* web/kit/smoke port: SmokeBrowser (docs/WEB.md, "The web kit").

   Declares a type only; no code runs from this file.

   @typedef {Object} SmokeSession
   @property {*} page       the page the game runs in (a Playwright Page: a
                            game's own checks drive it directly)
   @property {*} context    its browser context (for a CDP session, say)
   @property {string[]} errors  filled as they happen: String(error) for each
                            uncaught page error, 'console: ' + text for each
                            console.error (the prefix: consoleErrorPrefix)

   @typedef {Object} SmokeBrowser
   @property {function({phone: boolean, userAgentTag: ?string, consoleErrorPrefix?: string}): Promise<SmokeSession>} start
     Starts the browser and opens one page: a phone (touch, small screen) or
     a 1280x800 desktop, its user agent ending in ' ' + userAgentTag (null:
     the device's user agent, untouched). Called once. Rejects if the
     browser cannot start.
   @property {function(function(): void=): Promise<*>} newContext
     Another context like the first one (same device, same user agent), with
     an optional init script run in every page before the page's own. For
     checks that need a fresh page beside the game's. Only after start.
   @property {function(): Promise<void>} close
     Closes the browser and everything in it. Never rejects; closing twice is
     harmless.
   Adapter: adapters/playwright-browser.cjs (Chromium, WebGL 2 by SwiftShader).
*/
'use strict';
