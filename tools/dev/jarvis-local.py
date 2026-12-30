#!/usr/bin/env python3
"""Jarvis on a model of this computer, clicked through on the real KWin, shell, Settings and daemon of a nested session, with fake_ollama.py in Ollama's place:
System Settings > Jarvis > Run Jarvis > On this computer, every state with its next step (not installed, not running, no model, ready), Make Room, another
model, then Spotlight, a confirmation sheet, Write with Jarvis and the daemon's words once Ollama is gone. Start it through jarvis-local.sh."""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / "agent/tests")]
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402
from fake_ollama import FakeOllama  # noqa: E402
from test_local import Recorder  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
CONFIG, HOME, RUN = Path(os.environ["XDG_CONFIG_HOME"]), Path(os.environ["HOME"]), Path(os.environ["XDG_RUNTIME_DIR"])
assert ".cache" in str(CONFIG) and ".cache" in str(HOME), "only in the harness's throwaway home"
PREFIX = RUN.parent / "prefix"
BIN = RUN / "fake-bin"       # on the daemon's PATH and on Settings' own
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{BIN}:{PREFIX}/bin:" + os.environ["PATH"])
PORT = int(os.environ["JARVIS_OLLAMA_PORT"])
CONF = CONFIG / "shelf/agent.json"


def conf():
    return json.loads(CONF.read_text())


def texts():
    a = a11y.app("ettings", 1)
    return [(n, box) for _, _, n, _, box in a11y.walk(a)] if a else []


def find(text, wait=12):
    """The box of a control in Settings, once it stands still: its whole name, or its own text after the row's label"""
    end, last = time.time() + wait, None
    while time.time() < end:
        hit = next((b for n, b in texts() if (n == text or n.endswith(", " + text) or (text.endswith("*") and n.startswith(text[:-1]))) and b[0] > 100 and b[2] > 0), None)
        if hit and hit == last:
            return hit
        last = hit
        time.sleep(0.3)
    return None


def shows(app, text, wait):
    """In what the app's windows show (tools/dev/uitree)."""
    def shown():
        r = subprocess.run(["busctl", "--user", "--json=short", "call", f"org.shelf.UiTree.{app}", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
        return r.returncode == 0 and any(text in t for w in json.loads(json.loads(r.stdout)["data"][0]) for t in w["texts"])
    return ui.wait_for(shown, wait)


def says(text, wait=12):
    return shows("shelf_settings", text, wait)


def press(text, settle=0.8):
    box = find(text)
    ui.check(f"there is {text!r}", box is not None)
    if box:
        g = ui.window("org.shelf.settings", 2)
        ui.click(g[0] + box[0] + box[2] - min(18, box[2] / 2), g[1] + box[1] + box[3] / 2, settle)


def pick(down, settle=1.0):
    """Another row of the open pop-up menu, which starts at its current one"""
    for _ in range(abs(down)):
        ui.key(108 if down > 0 else 103, 0.15)
    ui.key(28, settle)


def shell_says(text, wait=20):
    return shows("shelf_shell", text, wait)


def log():
    return (RUN / "jarvis-agent.log").read_text()


anthropic = Recorder(int(os.environ["JARVIS_MOCK_PORT"]))
tree = dict(os.environ, QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{os.environ['UIDRIVE_BUILD']}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""))
app = subprocess.Popen(["shelf-settings", "--pane", "jarvis"], env=tree, stdout=open(f"{ui.OUT}/settings-{MODE}.log", "w"), stderr=subprocess.STDOUT)
assert ui.window("org.shelf.settings", 20), "Settings has no window"
time.sleep(2)

# ---- choosing it
press("Run Jarvis*")
ui.capture(f"local-choice-{MODE}")
pick(2)
ui.check("agent.json says local", conf().get("authMode") == "local")
ui.check("not installed: said, with Install…", says("Ollama isn't installed") and find("Install…") is not None)
ui.check("Claude's rows are gone", not any("Claude Code" in n for n, _ in texts()))
ui.capture(f"local-1-not-installed-{MODE}")
press("Install…")
ui.check("the sheet shows the command", says("sudo pacman -Syu --needed ollama"))
ui.capture(f"local-1-install-sheet-{MODE}")
press("Cancel")

BIN.mkdir(exist_ok=True)
(BIN / "ollama").write_text("#!/bin/sh\nexit 1\n")
(BIN / "ollama").chmod(0o755)
press("Check Again")
ui.check("installed, not running: said, with Start…", says("Ollama isn't running") and find("Start…") is not None)
ui.capture(f"local-2-not-running-{MODE}")

o = FakeOllama(models=[], demo=True, delay=0.03, load=1.0, port=PORT).start()
press("Check Again")
ui.check("no model: said, with Get a Model…", says("Ollama has no model yet") and find("Get a Model…") is not None)
ui.capture(f"local-3-no-model-{MODE}")
press("Get a Model…")
ui.check("the sheet suggests one", says("Terminal downloads it with Ollama"))
ui.capture(f"local-3-model-sheet-{MODE}")
press("Cancel")

full = FakeOllama()
o.models = full.models
full.server.server_close()
press("Check Again")
ui.check("ready, and the first model that can use tools is chosen", says("What it can do") and conf().get("localModel") == "qwen3:4b")
ui.check("what is left out is said", says("Left out, because the model has too little room") and says("No web search."))
ui.capture(f"local-4-ready-{MODE}")
press("Make Room")
ui.check("Make Room chooses the larger copy", says("jarvis-qwen3:4b") and conf().get("localModel") == "jarvis-qwen3:4b")
ui.check("nothing is left out any more", not says("Left out, because", 1.5) and not says("Little room to think", 0.5))
ui.capture(f"local-5-room-{MODE}")
press("Model*")
ui.capture(f"local-6-models-{MODE}")
pick(-2)
ui.check("a model that only talks: said", says("Can only talk") and conf().get("localModel") == "tiny:1b")
ui.capture(f"local-7-only-talks-{MODE}")
press("Model*")
pick(2)
ui.check("back to the one with tools", says("Can use Jarvis' tools."))
ui.quit_apps("shelf-settings")
time.sleep(1)

# ---- Spotlight, the sheet, Write with Jarvis
ui.shell("ShowJarvis", "What's a good warm-up before a 5K?")
ui.check("Spotlight: the local model's answer", shell_says("Easy jog"))
time.sleep(1)
ui.capture(f"local-8-answer-{MODE}")
ui.shell("CloseAll")
time.sleep(0.6)
ui.shell("ShowJarvis", "Clean up the old screenshots on my Desktop")
ui.check("the sheet with the exact command", shell_says("find ~/Desktop -maxdepth 1"))
time.sleep(1)
ui.capture(f"local-9-sheet-{MODE}")
ui.check("nothing ran without Allow", "would run" not in log())
ui.shell("CloseAll")
time.sleep(0.6)
ui.check("every question went to the stand-in", sum(r["path"] == "/v1/messages" for r in o.requests) >= 2)
ui.check("nothing of it would have reached Ollama's cloud", o.leaks == [])

# ---- Ollama ends
o.stop()
ui.shell("ShowJarvis", "And how long should the run take?")
ui.check("without Ollama: words with the next step", shell_says("Ollama isn't running on this computer"))
time.sleep(1)
ui.capture(f"local-10-gone-{MODE}")
ui.shell("CloseAll")
ui.check(f"nobody connected to Anthropic's address {anthropic.calls}", anthropic.calls == [])
bad = [x for x in Path(f"{ui.OUT}/settings-{MODE}.log").read_text().splitlines() if any(w in x for w in ("TypeError", "ReferenceError", "Unable to assign", "Binding loop"))]
ui.check(f"no QML errors in Settings {bad[:3]}", not bad)
ui.finish()
