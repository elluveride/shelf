#!/usr/bin/env python3
"""Ask Jarvis about a picture: from the screenshot thumbnail's menu and from a file, with the fake claude; nothing goes out
before the question is sent. Run with the agent beside the shell:
  export JARVIS_BACKEND=claude SHELL_WRAP="bash $PWD/tools/dev/jarvis-wrap.sh"
  PATH=$PWD/build/bin:$PATH \
  SHOT_APP_CMD='python3 tools/dev/jarvis-picture-e2e.py dark' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-picture"""
import glob
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "dark"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
LOG = Path(os.environ["XDG_RUNTIME_DIR"]) / "fake-claude-requests.jsonl"


def requests():
    return [json.loads(x) for x in LOG.read_text().splitlines()] if LOG.exists() else []


def pictures(body):
    return [b for m in body.get("messages", []) if isinstance(m.get("content"), list) for b in m["content"] if b.get("type") == "image"]


ui.hold_pointer()
time.sleep(4)
W, H = json.loads(ui.kwin_js("const g = workspace.activeScreen.geometry; print(JSON.stringify([g.width, g.height]))"))
ui.shell("Screenshot", 3)
time.sleep(2)
ui.capture(f"picture-0-thumbnail-{mode}")
shots = glob.glob(f"{home}/**/Screenshot*.png", recursive=True) + glob.glob(os.path.dirname(str(home)) + "/desktop/Screenshot*.png")
ui.check("a screenshot was taken", len(shots) == 1, shots)
layers = json.loads(ui.kwin_js("print(JSON.stringify(workspace.windowList().filter(w => w.resourceClass.includes('shelf-shell')).map(w => { const g = w.frameGeometry; return [g.x, g.y, g.width, g.height] })))"))
thumb = next((g for g in layers if g[2] == 200 and g[3] == 140), None)
ui.check("its thumbnail shows", thumb is not None, layers)
x, y = thumb[0] + 100, thumb[1] + 70
ui.pointer("move", x - 3, y, "wait", 60, "move", x, y, "wait", 80, "click", "right")
time.sleep(1)
ui.capture(f"picture-1-menu-{mode}")
time.sleep(5.5)
ui.capture(f"picture-2-menu-later-{mode}")
ui.key(103)   # Up: from the first item round to the last
ui.key(ui.RETURN, 1)
g = ui.window("jarvis", 15)
ui.check("Ask Jarvis opens the app", g is not None, g)
time.sleep(3)
ui.capture(f"picture-3-attached-{mode}")
ui.check("nothing sent yet", not requests(), len(requests()))
if g:
    ui.type_text("what is this")
    ui.key(ui.RETURN, 5)
ui.capture(f"picture-4-answer-{mode}")
reqs = requests()
sent = pictures(reqs[0]["body"]) if reqs else []
ui.check("sent with the question", len(sent) == 1 and sent[0]["source"]["type"] == "base64" and len(sent[0]["source"]["data"]) > 1000, (len(reqs), len(sent)))
ui.finish()
