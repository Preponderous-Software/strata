/* web/kit/smoke port: LoaderProbe (docs/WEB.md, "The web kit").

   Declares a type only; no code runs from this file. Its observations are
   judged by checks/loader.cjs.

   @typedef {Object} LoaderProbe
   @property {function(*): Promise<{hidden: boolean, state: *}>} shellState
     The game page's loading shell (.sk-loader) once it is hidden, or after 10
     seconds if it never hides: whether it is hidden, and StrataLoader.state.
   @property {function({url: string, engine: string, shotPath: string, settle: boolean}): Promise<{
       fallback: {text: string, media: boolean, wide: boolean},
       events: Array<{type: string, kind: (string|undefined), id: number, url: string}>}>} withoutWebgl2
     Opens url in a fresh context where canvas.getContext('webgl2') returns
     null, waits (up to 30 s) for StrataLoader.state to be 'fallback', reads
     the shell (its text, whether it shows a video or an image, and whether
     the page is wider than the window), and writes a screenshot to shotPath.
     Records, in order, every request for <engine>.js or <engine>.wasm
     ('request', kind 'js' or 'wasm') and how each .wasm request ended
     ('finished', 'failed'); with settle, it first waits up to 5 s for every
     started .wasm request to end. Closes its context before it resolves.
     Rejects if the fallback never shows (the context is then left to the
     browser's close).
   Adapter: adapters/playwright-loader-probe.cjs.
*/
'use strict';
