#!/usr/bin/env python3
"""Driver for fallback-menus.sh, run inside the nested session: opens each fallback menu, clicks each item, reads the
stand-in window's log. Row positions come from the same tokens the menu is drawn with; the x of each menu from a capture."""
import json
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
KIND, BUILD, OUT = (os.environ[k] for k in ("FBM_KIND", "FBM_BUILD", "FBM_OUT"))
APP_ID = {"firefox": "zen", "chromium": "chromium", "electron": "standin"}[KIND]
MENU = json.load(open(f"{ROOT}/design/tokens.json"))["metrics"]["menu"]
LOG = f"{OUT}/catcher.log"

JS = """
const fs = require('fs');
const src = fs.readFileSync(process.argv[1], 'utf8').replace('.pragma library', '');
const m = new Function(src + '; return { titlesFor, items }')();
const kind = process.argv[2], out = [];
for (const t of m.titlesFor('X', kind)) out.push({ title: t, items: m.items(t, 'X', '', null, kind) });
console.log(JSON.stringify(out));
"""
KEYS = {"comma": ",", "equal": "=", "minus": "-", "left": "Left", "right": "Right"}


def shell(method, *args):
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.shelf.Shell", "--object-path", "/Shell",
                    "--method", "org.shelf.Shell." + method, *map(str, args)], check=True, stdout=subprocess.DEVNULL)


def pointer(*cmd):
    subprocess.run([f"{BUILD}/bin/shelf-fakeinput", *map(str, cmd)], check=True)


def lines():
    with open(LOG, encoding="utf-8") as f:
        return f.read().splitlines()


def expected(action):
    """What the stand-in must log for an item, as a set of accepted lines (None = nothing to check here)."""
    if action.startswith("key:"):
        mods, key = action[4:].split("+")[:-1], action[4:].split("+")[-1]
        key = KEYS.get(key, key.upper())
        want = {"key " + "+".join([m.capitalize() for m in mods] + [key])}
        if action == "key:ctrl+shift+equal":   # Shift+= types "+"
            want = {"key Ctrl++", "key Ctrl+Shift++"}
        return want
    return {"close-window": {"close"}, "fullscreen": {"state fullscreen"}, "zoom": {"state maximized"}}.get(action)


def panel_x(index):
    """Open menu `index` and find where its panel starts: the first column that changed below the menu bar."""
    from PIL import Image, ImageChops
    shell("CloseAll")
    time.sleep(0.5)
    pointer("move", 1200, 860)
    cap = lambda n: subprocess.run([sys.executable, f"{HERE}/kwin-capture.py", f"{OUT}/{n}.png"], check=True,
                                   stdout=subprocess.DEVNULL)
    cap("closed")
    shell("OpenMenuAt", index)
    time.sleep(0.7)
    cap(f"menu-{index}")
    a, b = (Image.open(f"{OUT}/{n}.png").convert("RGB").crop((0, 40, 1440, 60)) for n in ("closed", f"menu-{index}"))
    box = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 12 else 0).getbbox()
    shell("CloseAll")
    time.sleep(0.4)
    return box[0] if box else None


def main():
    menus = json.loads(subprocess.run(["node", "-e", JS, f"{ROOT}/shell/menubar/Menus.js", KIND], check=True,
                                      capture_output=True, text=True).stdout)
    catcher = subprocess.Popen([f"{BUILD}/bin/shelf-keycatcher", "--app-id", APP_ID, "--title", "Stand-in",
                                *(["app.asar"] if KIND == "electron" else [])], stdout=open(LOG, "w"))
    time.sleep(2.5)
    bad = checked = 0
    app = {"title": "app", "items": [{"text": "About"}, {"separator": True},
                                     {"text": "Settings…", "action": "key:ctrl+comma"}]}
    for index, menu in enumerate([app] + menus, start=1):
        x0 = panel_x(index)
        y = MENU["top"] + MENU["padding"]
        for item in menu["items"]:
            h = MENU["separatorHeight"] if item.get("separator") else 30 if item.get("search") else MENU["itemHeight"]
            mid, y = y + h / 2, y + h
            want = expected(item.get("action", "")) if not item.get("disabled") else None
            if item.get("separator") or want is None:
                continue
            checked += 1
            got = []
            if x0 is not None:
                before = len(lines())
                shell("OpenMenuAt", index)
                time.sleep(0.35)
                pointer("move", x0 + 28, mid - 3, "wait", 60, "move", x0 + 30, mid, "wait", 80, "click")
                time.sleep(0.75)
                got = [l for l in lines()[before:] if not l.startswith("focus")]
            ok = len(got) == 1 and got[0] in want
            bad += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {KIND:9} {menu['title']:10} {item['text']:26} {item['action']:22} got: {'; '.join(got) or 'nothing'}",
                  flush=True)
            if got and got[0].startswith("state") and item["action"] in ("fullscreen", "zoom"):   # and back
                shell("OpenMenuAt", index)
                time.sleep(0.6)
                pointer("move", x0 + 28, mid - 3, "wait", 60, "move", x0 + 30, mid, "wait", 80, "click")
                time.sleep(0.9)
    print(f"RESULT {'ok' if not bad and checked else 'FAILED'}: {checked - bad}/{checked}", flush=True)
    catcher.terminate()


if __name__ == "__main__":
    main()
