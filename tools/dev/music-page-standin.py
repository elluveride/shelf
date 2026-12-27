#!/usr/bin/env python3
"""For tests of session/music/companion/page.js: prepares a COPY of session/music (music-real.sh makes it).

  music-page-standin.py <copy>

- manifest.json gets the content_scripts entry for page.js, if the companion doesn't bring it yet.
- MUSIC_BRIDGE=<port>: a second background script that passes commands on from http://127.0.0.1:<port>/next to page.js and posts what
  page.js says to /state: the test plays Music's menus (class Bridge in music_probe.py).
- MUSIC_BAR=new|old: YouTube gives a visitor one of two player bars; this asks its page for <ytmusic-miniplayer> or <ytmusic-player-bar>.
- MUSIC_SCROLL=box|window: the same for the page, which scrolls in a box of its own for some visitors."""
import json
import os
import sys
from pathlib import Path

PAGE = "https://music.youtube.com/*"
BRIDGE = """/* test only */
(async () => {
  const at = "http://127.0.0.1:%s";
  const tell = (path, data) => fetch(at + path, { method: "POST", body: JSON.stringify(data) }).catch(() => {});
  browser.runtime.onMessage.addListener(m => { tell("/state", m); });
  for (;;) {
    try {
      const { shelf } = await (await fetch(at + "/next")).json();
      if (shelf) {
        for (const tab of await browser.tabs.query({})) {
          const answer = await browser.tabs.sendMessage(tab.id, { shelf }).catch(() => null);
          if (answer) await tell("/answer", answer);
        }
      }
    } catch (e) {
      await new Promise(r => setTimeout(r, 300));
    }
  }
})();
"""
FLAGS = """(() => { let c; Object.defineProperty(window, "ytcfg", { configurable: true, get: () => c, set(v) { c = v;
  const set = v.set; v.set = function (...a) { for (const o of a) if (o?.EXPERIMENT_FLAGS) Object.assign(o.EXPERIMENT_FLAGS, %s);
    return set.apply(this, a); }; } }); })();
"""


def main():
    companion = Path(sys.argv[1]) / "companion"
    file = companion / "manifest.json"
    manifest = json.loads(file.read_text(encoding="utf-8"))
    scripts = manifest.setdefault("content_scripts", [])
    if not any("page.js" in s.get("js", []) for s in scripts):
        scripts.append({"matches": [PAGE], "js": ["page.js"], "run_at": "document_idle"})
    port = os.environ.get("MUSIC_BRIDGE")
    if port:
        (companion / "test-bridge.js").write_text(BRIDGE % int(port), encoding="utf-8")
        manifest["background"]["scripts"].append("test-bridge.js")
        manifest.setdefault("permissions", []).append("http://127.0.0.1/*")
    flags = {}
    if os.environ.get("MUSIC_BAR"):
        flags["music_web_enable_wiz_miniplayer"] = os.environ["MUSIC_BAR"] == "new"
    if os.environ.get("MUSIC_SCROLL"):
        flags["music_web_enable_contained_content_layout"] = os.environ["MUSIC_SCROLL"] == "box"
    if flags:
        (companion / "test-bar.js").write_text(FLAGS % json.dumps(flags), encoding="utf-8")
        scripts.append({"matches": [PAGE], "js": ["test-bar.js"], "run_at": "document_start", "world": "MAIN"})
    file.write_text(json.dumps(manifest, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
