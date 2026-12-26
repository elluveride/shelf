/* Test only (tools/dev/music_probe.py): runs the code in <profile>/probe/in.json, in a page or in the browser, and writes the
 * answer beside it. Never part of the app: music-real.sh puts it into its own throwaway profile. */
"use strict";
/* globals ExtensionAPI, Services, Cu, ChromeUtils, IOUtils, PathUtils */
this.musicProbe = (() => {
  const { setInterval, clearInterval } = ChromeUtils.importESModule("resource://gre/modules/Timer.sys.mjs");
  const dir = PathUtils.join(PathUtils.profileDir, "probe");
  let timer = 0, busy = false;

  /* the page whose address contains `where`, in any window */
  function browserFor(where) {
    for (const win of Services.wm.getEnumerator("navigator:browser")) {
      const b = win.gBrowser?.selectedBrowser;
      if (b?.currentURI?.spec.includes(where)) {
        return b;
      }
    }
    throw new Error("no page " + where);
  }

  function inPage(id, where, code) {
    const mm = browserFor(where).messageManager;
    const script = `(async () => {
      const window = content, document = content.document, location = content.location;
      const getComputedStyle = content.getComputedStyle.bind(content), matchMedia = content.matchMedia.bind(content);
      ${code}
    })().then(v => sendAsyncMessage("probe-${id}", { v }), e => sendAsyncMessage("probe-${id}", { e: e + " " + e.stack }));`;
    return new Promise((resolve, reject) => {
      mm.addMessageListener("probe-" + id, function done({ data }) {
        mm.removeMessageListener("probe-" + id, done);
        data.e ? reject(new Error(data.e)) : resolve(data.v);
      });
      mm.loadFrameScript("data:application/javascript;charset=utf-8," + encodeURIComponent(script), false);
    });
  }

  function inBrowser(code) {
    const box = Cu.Sandbox(Services.scriptSecurityManager.getSystemPrincipal(), { wantComponents: true });
    Object.assign(box, { Services, ChromeUtils, IOUtils, PathUtils });
    return Cu.evalInSandbox(`(async () => { ${code} })()`, box);
  }

  async function poll() {
    const file = PathUtils.join(dir, "in.json");
    if (busy || !(await IOUtils.exists(file))) {
      return;
    }
    busy = true;
    let id = "x", out;
    try {
      const q = await IOUtils.readJSON(file);
      id = q.id;
      await IOUtils.remove(file);
      out = { v: (await (q.where ? inPage(id, q.where, q.code) : inBrowser(q.code))) ?? null };
    } catch (e) {
      out = { e: String(e) };
    }
    busy = false;
    await IOUtils.writeJSON(PathUtils.join(dir, `out-${id}.json`), out, { tmpPath: PathUtils.join(dir, "out.tmp") });
  }

  return class extends ExtensionAPI {
    onStartup() {
      timer = setInterval(poll, 60);
    }
    onShutdown() {
      clearInterval(timer);
    }
    getAPI() {
      return { musicProbe: {} };
    }
  };
})();
