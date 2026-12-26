"""Questions to the page in the Music window of a test (tools/dev/music-real.sh): the other end of tools/dev/music-probe/.

The page isn't remote-controlled by this (Marionette tells every site so, and the lyrics servers then don't answer): clicks and
keys come from tools/dev/fakeinput, like everybody's."""
import itertools
import json
import os
import subprocess
import sys
import time
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ID = "music-probe@shelf.invalid"


def install(profile):
    """Before Music's first start."""
    ext = Path(profile) / "extensions"
    ext.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(ext / f"{ID}.xpi", "w") as z:
        for f in sorted((HERE / "music-probe").iterdir()):
            z.writestr(f.name, f.read_bytes())
    (Path(profile) / "probe").mkdir(exist_ok=True)


class Probe:
    def __init__(self, profile):
        self.dir = Path(profile) / "probe"
        self.ids = itertools.count(time.time_ns() // 1000000)

    def ask(self, code, where="music.youtube.com", timeout=60):
        """`code`: the body of an async function, run in the page whose address contains `where` ("" = in the browser itself).
        What it returns must be plain data."""
        i = next(self.ids)
        tmp, out = self.dir / "in.tmp", self.dir / f"out-{i}.json"
        tmp.write_text(json.dumps({"id": i, "where": where, "code": code}))
        os.replace(tmp, self.dir / "in.json")
        end = time.time() + timeout
        while not out.exists():
            if time.time() > end:
                raise TimeoutError(code[:200])
            time.sleep(0.03)
        r = json.loads(out.read_text())
        out.unlink()
        if "e" in r:
            raise RuntimeError(r["e"])
        return r["v"]

    def place(self, selector, text=None):
        """The middle of the first visible element, in the window; None if there is none."""
        return self.ask("""const e = [...document.querySelectorAll(%s)].find(e => e.getBoundingClientRect().width &&
            (%s === null || e.textContent.trim() === %s)); if (!e) return null;
            const r = e.getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2];"""
                        % (json.dumps(selector), json.dumps(text), json.dumps(text)))


if __name__ == "__main__":
    install(sys.argv[1])
