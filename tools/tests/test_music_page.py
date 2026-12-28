"""session/music/companion/page.js and what stands in for its other half in tests. What it does in the page: tools/dev/music-page.py."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MUSIC = ROOT / "session/music"
PAGE = (MUSIC / "companion/page.js").read_text(encoding="utf-8")
CSS = (MUSIC / "userContent.css").read_text(encoding="utf-8")
COMMANDS = {"shuffle", "repeat", "like", "lyrics", "up-next", "search", "current-song", "volume-up", "volume-down", "full-player",
            "rest", "wake"}       # these two come from api.js, never from the shell
PLACES = {"home", "new", "radio", "recently-added", "artists", "albums", "songs", "playlists"}


class Page(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "node")
    def test_parses(self):
        subprocess.run(["node", "--check", MUSIC / "companion/page.js"], check=True)

    def test_commands_of_the_contract(self):
        block = PAGE[PAGE.index("const COMMANDS = {"):]
        block = block[:block.index("\n  };")]
        self.assertEqual(set(re.findall(r'^    "?([a-z-]+)"?[:,]', block, re.M)), COMMANDS)
        places = re.search(r"for \(const place of (\[[^]]*\])\)", PAGE)[1]
        self.assertEqual(set(json.loads(places)), PLACES)

    def test_state_of_the_contract(self):
        block = PAGE[PAGE.index("  function state() {"):]
        block = block[:block.index("\n    };")]
        self.assertEqual(re.findall(r"^      (\w+):", block, re.M),
                         ["signedIn", "page", "shuffle", "repeat", "liked", "lyrics", "upNext", "volume", "fullPlayer"])
        self.assertEqual(len(re.findall(r"runtime\.sendMessage\(", PAGE)), 1)          # nothing else goes out

    def test_only_on_youtube_music_and_never_as_html(self):
        self.assertIn('location.origin !== "https://music.youtube.com"', PAGE)
        for risky in ("innerHTML =", "insertAdjacentHTML", "eval(", "new Function", "fetch(", "XMLHttpRequest", "document.write"):
            self.assertNotIn(risky, PAGE)

    def test_adverts_are_left_alone(self):
        self.assertNotRegex(PAGE, r"ad-showing|ytp-ad|skip")
        for rule in re.findall(r"[^{}]*\{[^{}]*display: none[^{}]*\}", CSS):
            self.assertNotRegex(rule.split("{")[0], r"ytp-ad|ad-showing|video-ads")


class StandIn(unittest.TestCase):
    def test_adds_the_script_once(self):
        with tempfile.TemporaryDirectory() as d:
            shutil.copytree(MUSIC, f"{d}/music")
            for _ in range(2):
                subprocess.run([sys.executable, ROOT / "tools/dev/music-page-standin.py", f"{d}/music"], check=True,
                               env={k: v for k, v in os.environ.items() if not k.startswith("MUSIC_")})
            scripts = json.loads(Path(f"{d}/music/companion/manifest.json").read_text())["content_scripts"]
            self.assertEqual([s["js"] for s in scripts], [["page.js"]])
            self.assertEqual(scripts[0]["matches"], ["https://music.youtube.com/*"])


if __name__ == "__main__":
    unittest.main()
