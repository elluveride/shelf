"""What an app gets for a chord on the keyboard: keyd/base.conf with the app's own lines of keyd/apps.conf on top, read from the
files themselves. A small stand-in for keyd, for tests that ask whether the key a menu shows is the one that works.
  sends("⇧⌘Z", "org.shelf.finder") -> ({"Ctrl", "Shift"}, "z")      None: a macro, or several keys"""
import re
from pathlib import Path

KEYD = Path(__file__).resolve().parents[2] / "keyd"
GLYPHS = {"⌘": "cmd", "⌥": "opt", "⌃": "control", "⇧": "shift"}
KEYS = {"⌫": "backspace", "⌦": "delete", "↑": "up", "↓": "down", "←": "left", "→": "right", "⇥": "tab", "↩": "enter", "⎋": "esc", "space": "space",
        "-": "minus", "=": "equal", ",": "comma", ".": "dot", "/": "slash", "[": "leftbrace", "]": "rightbrace", ";": "semicolon", "'": "apostrophe",
        "`": "grave", "\\": "backslash"}
SHIFTED = dict(zip('~!@#$%^&*()_+{}|:"<>?', "`1234567890-=[]\\;',./"))
MODS = {"C": "Ctrl", "M": "Meta", "A": "Alt", "S": "Shift"}
QT = {"backspace": "backspace", "delete": "del", "esc": "esc", "enter": "return", "up": "up", "down": "down", "left": "left", "right": "right", "tab": "tab"}


def sections(path):
    out, now = {}, None
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if m := re.fullmatch(r"\[(.+)\]", line):
            now = out.setdefault(m[1], {})
        elif now is not None and " = " in line:
            k, v = line.split(" = ", 1)
            now[k] = v
    return out


def layers(app):
    base = {name.split(":")[0]: dict(v) for name, v in sections(KEYD / "base.conf").items()}
    name = re.sub(r"[^a-z0-9]", "-", app.lower())
    for apps, lines in sections(KEYD / "apps.conf").items():
        if any(re.fullmatch(a.replace("*", ".*"), name) for a in apps.split("|")):
            for k, v in lines.items():
                layer, key = k.split(".", 1)
                base.setdefault(layer, {})[key] = v
            break       # the first section that fits, as shelf-keyd-appd does
    return base


def physical(shown):
    """"⇧⌘Z" -> ({"cmd", "shift"}, "z"), the key under the finger: "?" is Shift and "/" """
    mods = set()
    while len(shown) > 1 and shown[0] in GLYPHS:
        mods.add(GLYPHS[shown[0]])
        shown = shown[1:]
    if shown in SHIFTED:
        shown = SHIFTED[shown]
        mods.add("shift")
    return mods, shown.lower()


def sends(shown, app):
    mods, char = physical(shown)
    key, conf = KEYS.get(char, char), layers(app)
    own = {"cmd": "M", "opt": "A", "control": "C", "shift": "S"}
    # the layer of all held keys first, then a single one's line with the others' modifiers on top, else every key's own modifier
    whole = [v for name, v in conf.items() if set(name.split("+")) == mods and key in v]
    if whole:
        value, extra = whole[0][key], set()
    else:
        layer = next((m for m in ("cmd", "opt", "control") if m in mods and key in conf.get(m, {})), None)
        value = conf[layer][key] if layer else key
        extra = {own[m] for m in mods if m != layer}
    parts = value.split("-")
    if "(" in value or any(p not in MODS for p in parts[:-1]):
        return None
    back = {v: k for k, v in KEYS.items()}
    k = parts[-1]
    return {MODS[p] for p in parts[:-1]} | {MODS[p] for p in extra}, QT.get(k, back.get(k, k))


def qt(portable):
    """Qt's "Ctrl+Shift+?" in the same form"""
    parts = portable.replace("++", "+plus") .split("+") if portable != "+" else ["plus"]
    mods, k = set(parts[:-1]), parts[-1].lower()
    k = {"plus": "+", "backtab": "tab", "delete": "del", "enter": "return", "ins": "insert"}.get(k, k)
    if parts[-1].lower() == "backtab":
        mods.add("Shift")
    if k in SHIFTED:
        k = SHIFTED[k]
        mods.add("Shift")
    return mods, k
