#!/usr/bin/env python3
"""Every Shelf program comes up, is ended (its window closed, or SIGTERM where it has none) and ends cleanly: exit code 0, soon,
and nothing in the crash list. Inside the nested KWin:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/clean-exit.py [light|dark]' SHOT_APP_WAIT=400 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-exit
UITREE=1: with the test plugin that lists an app's controls loaded, as click-round.py and screenshot-e2e.py do."""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
home = Path(os.environ["HOME"])
assert "/home/" in str(home) and str(home).endswith("/home"), "only in the harness's throwaway home"
os.environ["PATH"] = f"{PREFIX}/bin:" + os.environ["PATH"]
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE")
if os.environ.get("UITREE") == "1":
    subprocess.run(["bash", f"{ui.HERE}/uitree/build.sh", f"{ui.BUILD}/uitree"], check=True, stdout=subprocess.DEVNULL)
    os.environ.update(QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""))
text, pic = home / "exit.txt", home / "exit.png"
text.write_text("text\n")
Image.new("RGB", (300, 200), "#48a").save(pic)
# program and arguments, app id (None: it has no window of its own, or closing it doesn't end it)
APPS = [("shelf-finder", [str(home)], "org.shelf.finder"), ("shelf-settings", ["--pane", "appearance"], "org.shelf.settings"),
        ("shelf-textedit", [str(text)], "exit.txt"), ("shelf-preview", [str(pic)], "exit.png"), ("shelf-calculator", [], "org.shelf.calculator"),
        ("shelf-activity-monitor", [], "org.shelf.activitymonitor"), ("shelf-terminal", ["-e", "sleep", "600"], "org.shelf.terminal"),
        ("shelf-appstore", ["--standalone", "--demo", "--offline"], "org.shelf.appstore"), ("shelf-jarvis", [], "org.shelf.jarvis"),
        ("shelf-quicklook", [str(text)], "exit.txt"), ("shelf-archive-utility", [], None), ("shelf-screenshot", [], None),
        ("shelf-setup-assistant", [], None), ("shelf-net-agent", [], None), ("shelf-phone", [], "org.shelf.phone"), ("shelf-phone", ["--messages"], "org.shelf.messages"), ("shelf-polkit-agent", [], None), ("shelf-not-responding", ["--help"], None),
        ("xdg-desktop-portal-shelf", [], None), ("shelf-quicklook", ["--service"], None)]
SHUT = "for (const w of workspace.windowList()) if (!w.deleted && (w.resourceClass + ' ' + w.caption).includes('%s')) w.closeWindow()"
time.sleep(3)
for name, args, match in APPS:
    exe = next((p for d in ("bin", "lib", "libexec") if (p := PREFIX / d / name).exists()), None)
    label = f"{name} {' '.join(a for a in args if a.startswith('--'))}".strip()
    if not exe:
        print(f"missing {label}: not in this build", flush=True)
        continue
    for way in (["close"] if match else []) + ["SIGTERM"]:
        log = open(f"{ui.OUT}/exit-{name}.log", "ab")
        p = subprocess.Popen([exe, *args], stdout=log, stderr=log)
        if match:
            up = ui.window(match, 25)
            if not up:
                ui.check(f"{label}: window", False)
        time.sleep(2.5)
        gone = p.poll()
        t = time.time()
        if gone is None:
            ui.kwin_js(SHUT % match) if way == "close" else p.terminate()
        try:
            p.wait(12)
        except subprocess.TimeoutExpired:
            p.kill()
        # the nested session has no polkit to register with: the agent says so and ends with 1
        # a program without a handler of its own ends by the signal: that is clean too
        ui.check(f"{label}: {'ends by itself' if gone is not None else way}", p.returncode == 0 or (name == "shelf-polkit-agent" and p.returncode == 1) or (way == "SIGTERM" and p.returncode == -15), f"exit {p.returncode} after {time.time() - t:.1f} s")
ui.finish()
