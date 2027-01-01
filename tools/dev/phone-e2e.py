#!/usr/bin/env python3
"""Phone, Messages and Phone Mirroring on the real shell and KWin of a nested session, against the made-up phone (fakephone.py), on loopback
only: pairing with six digits, notifications with reply, texts, files both ways, clipboard, a call, media, battery, the screen and its control.
Run it through tools/dev/phone-e2e.sh <build> <out> <light|dark>, which keeps the graphics card and the network out."""
import json
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODE = sys.argv[1]
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
assert os.environ["SHELF_PHONE_LISTEN"].startswith("127."), "never in the real network"
PORT = int(os.environ["SHELF_PHONE_PORT"])
PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
os.environ["PATH"] = f"{PREFIX}/bin:" + os.environ["PATH"]
sys.path[:0] = [str(HERE), str(HERE.parents[1] / "apps/phone/tests")]
import a11y  # noqa: E402
import fakephone as f  # noqa: E402
import uidrive as ui  # noqa: E402

LOG = open(f"{ui.OUT}/{MODE}-apps.log", "w")
DOWN = home / "Downloads"      # the harness's user-dirs.dirs names none: that is where Qt puts it
DOWN.mkdir(exist_ok=True)
CTRL, SHIFT = 29, 42


def start(*args):
    return subprocess.Popen(list(args), stdout=LOG, stderr=LOG, env={**os.environ, "QT_FORCE_STDERR_LOGGING": "1"})


def spot(app, name, window, role=None, wait=8):
    """The middle of a control on the screen"""
    box = a11y.find(app, name, role, wait)
    g = ui.window(window, 5)
    return (g[0] + box[0] + box[2] / 2, g[1] + box[1] + box[3] / 2) if box and g else None


def press(app, name, window, role=None, settle=0.8, wait=8):
    at = spot(app, name, window, role, wait)
    ui.check(f"there is “{name}”", at is not None)
    if at:
        ui.click(*at, settle)
    return at


def words(app):
    return " | ".join(n for _, _, n, _, _ in a11y.walk(a11y.app(app, 5)) if n)


def chord(mod, code, settle=0.5):
    ui.pointer("keydown", mod, "wait", 40, "key", code, "wait", 40, "keyup", mod)
    time.sleep(settle)


def shell_spot(name, wait=6, role=None):
    """A control of the shell; its surfaces cover the screen from the left or stand at the right edge, so ask for the widest first"""
    end = time.time() + wait
    while True:
        for _, r, n, _, b in a11y.walk(a11y.app("shelf-shell", 5)):
            if name in n and (role is None or r == role) and b[2] > 0:
                return b
        if time.time() > end:
            return None
        time.sleep(0.3)


ui.hold_pointer()
phone = f.Phone(home / "fakephone")
phone.can = [*dict.fromkeys([*phone.can, "screen", "screen.control", "scan", "clipboard"])]

# ---- 1. off, on, six digits
app = start("shelf-phone")
ui.check("the window opens", ui.window("org.shelf.phone", 20) is not None)
time.sleep(1)
ui.capture(f"{MODE}-1-off")
ui.check("no service while it is off", subprocess.run(["busctl", "--user", "status", "org.shelf.Phone1"], capture_output=True).returncode != 0)
press("shelf-phone", "Turn On Phone", "org.shelf.phone", settle=2.5)
ui.check("the QR code", a11y.find("shelf-phone", "QR code for connecting your phone") is not None)
ui.capture(f"{MODE}-2-qr")
seen = []
t = threading.Thread(target=lambda: phone.pair_by_code(PORT, lambda code: seen.append(code) or True), daemon=True)
t.start()
ui.check("the phone has a number", ui.wait_for(lambda: bool(seen), 8))
time.sleep(1.2)
ui.check("and it is the one here", seen and " ".join(seen[0]) in words("shelf-phone"), seen)
ui.capture(f"{MODE}-3-code")
press("shelf-phone", "The Same Number", "org.shelf.phone", settle=1)
t.join(8)
phone.start()
ui.check("connected, with battery and system", ui.wait_for(lambda: "82 %" in words("shelf-phone") and "Android 16" in words("shelf-phone"), 8), words("shelf-phone")[:300])
time.sleep(5.5)      # the banner "Phone Connected" goes
ui.capture(f"{MODE}-4-phone")
press("shelf-phone", "Shared Clipboard", "org.shelf.phone", "check box")
ui.check("the phone hears that the clipboard is on", ui.wait_for(lambda: "clipboard" in phone.pc_can, 5), phone.pc_can)

# ---- 2. notifications
phone.note("n1", "com.whatsapp", "Mara Lindholm", "Are you <b>there</b>?", reply=True)
b = shell_spot("From Galaxy S23")
ui.check("a banner, marked as the phone's", b is not None, b)
time.sleep(0.7)
ui.move(1250, 75, 0.6)
ui.capture(f"{MODE}-5-banner")
texts = words("shelf-shell")
ui.check("its text is text", "Are you <b>there</b>?" in texts or "Are you &lt;b&gt;there" in texts, texts[-300:] if "there" not in texts else "")
phone.note("n2", "com.example.weather", "Rain at noon", "Take an umbrella.")
time.sleep(1)
ui.shell("ToggleNotificationCenter")
time.sleep(2)
ui.capture(f"{MODE}-6-center")
ui.shell("CloseAll")
phone.wire.say("note.gone", key="n1")
phone.wire.say("note.gone", key="n2")
time.sleep(1)

# ---- 3. Messages
press("shelf-phone", "Messages", "org.shelf.phone", "button", 2.5)
g = ui.window("org.shelf.messages", 15)
ui.check("Messages opens", g is not None, g)
time.sleep(1.5)


def messages_app():
    """Both windows are called shelf-phone: the one with the search field"""
    a11y._pump()
    d = a11y.Atspi.get_desktop(0)
    for i in range(d.get_child_count()):
        a = d.get_child_at_index(i)
        if a and "shelf-phone" in (a.get_name() or "") or a and a.get_name() in ("Messages", "Phone Mirroring"):
            if any(n in ("New Message", "Text Message") for _, _, n, _, _ in a11y.walk(a)):
                return a
    return None


def in_messages(name, wait=6):
    end = time.time() + wait
    g = ui.window("org.shelf.messages", 5)
    while time.time() < end:
        for _, r, n, _, b in a11y.walk(messages_app()):
            if n.startswith(name) and b[2] > 0:
                return g[0] + b[0] + b[2] / 2, g[1] + b[1] + b[3] / 2
        time.sleep(0.3)
    return None


at = in_messages("Mara Lindholm")
ui.check("Mara's conversation is in the list", at is not None)
if at:
    ui.click(*at, 1.5)
all_words = " | ".join(n for _, _, n, _, _ in a11y.walk(messages_app()) if n)
ui.check("it shows the texts", "small boat" in all_words, all_words[:200])
ui.check("and says what is missing", "RCS" in all_words)
ui.type_text("on my way")
ui.capture(f"{MODE}-7-messages")
ui.key(ui.RETURN, 1.5)
ui.check("the phone sends it, once", [m for _, m in phone.sent] == ["on my way"], phone.sent)
ui.check("it is in the conversation", "on my way" in " | ".join(n for _, _, n, _, _ in a11y.walk(messages_app()) if n))

# ---- 4. clipboard, with Messages' field
ui.type_text("from the pc")
chord(CTRL, 30)
chord(CTRL, 45, 1)
ui.check("what is cut here is on the phone", phone.clips == ["from the pc"], phone.clips)
phone.wire.say("clip", text="from the phone")
time.sleep(1)
chord(CTRL, 47, 1)
field = [a11y.Atspi.Text.get_text(n, 0, -1) if n.get_text_iface() else "" for n, _, name, _, _ in a11y.walk(messages_app()) if name == "Text Message"]
ui.check("what is copied there can be pasted here", any("from the phone" in x for x in field), field)
ui.check("and doesn't go back", phone.clips == ["from the pc"], phone.clips)
chord(CTRL, 30)
ui.key(ui.BACKSPACE)
ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.messages')) w.closeWindow()")
time.sleep(1)

# ---- 5. files
import io  # noqa: E402
from PIL import Image  # noqa: E402


def photo(seed):
    """A real picture of nearly a megabyte: the Dock's stack shows it, and one that isn't whole yet would be an error in the shell's log"""
    out = io.BytesIO()
    Image.frombytes("RGB", (900, 600), os.urandom(900 * 600 * 3)).save(out, "JPEG", quality=70 + seed)
    return out.getvalue()


mine, theirs = photo(0), photo(5)
(DOWN / "Beach.jpg").write_bytes(mine)
phone.out.offer([("Beach.jpg", theirs)])
time.sleep(1.5)
ui.move(1250, 75, 0.8)
ui.capture(f"{MODE}-8-file-question")
b = shell_spot("Accept", 3)
ui.check("nothing before yes", sorted(x.name for x in DOWN.iterdir()) == ["Beach.jpg"])
press("shelf-phone", "Accept", "org.shelf.phone", settle=2)
ui.check("the file is there beside the other", ui.wait_for(lambda: (DOWN / "Beach 2.jpg").exists(), 8) and (DOWN / "Beach.jpg").read_bytes() == mine and (DOWN / "Beach 2.jpg").read_bytes() == theirs, [x.name for x in DOWN.iterdir()])

out = home / "Documents"
out.mkdir(exist_ok=True)
(out / "trip.txt").write_text("to the lake")
finder = start("shelf-finder", str(out))
g = ui.window("org.shelf.finder", 20)
time.sleep(2.5)
box = a11y.find("shelf-finder", "trip.txt*", wait=8)
ui.check("the file in Finder", box is not None)
if box:
    fx, fy = g[0] + box[0] + box[2] / 2, g[1] + box[1] + min(30, box[3] / 2)
    ui.pointer("move", fx, fy, "wait", 200, "click", "right")
    time.sleep(1.2)
    ui.capture(f"{MODE}-9-finder-menu")
    at = None
    for _, r, n, _, b in a11y.walk(a11y.app("shelf-finder", 5)):
        if n.startswith("Send to “Galaxy S23”") and b[2] > 0:
            at = (b, r)
    ui.check("Send to Phone in its menu", at is not None, at)
    if at:
        ui.click(fx + at[0][0] + at[0][2] / 2, fy + at[0][1] + at[0][3] / 2, 1)      # a window of its own, with its corner at the pointer
    ui.check("chosen there, it reaches the phone", ui.wait_for(lambda: phone.files.done == [("trip.txt", b"to the lake")], 8), phone.files.done)
    phone.files.done.clear()
    for app_id, x in (("org.shelf.phone", 940), ("org.shelf.finder", 10)):
        ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('%s')) { w.frameGeometry = Object.assign({}, w.frameGeometry, {x: %d, y: 60}); workspace.raiseWindow(w) }" % (app_id, x))
    time.sleep(1)
    g, box = ui.window("org.shelf.finder", 5), a11y.find("shelf-finder", "trip.txt*", wait=5)
    fx, fy = g[0] + box[0] + box[2] / 2, g[1] + box[1] + min(box[3] / 2, 40)
    steps = [v for i in range(1, 31) for v in ("move", fx + (1150 - fx) * i / 30, fy + (420 - fy) * i / 30, "wait", 14)]
    dragging = threading.Thread(target=lambda: ui.pointer("move", fx - 2, fy - 2, "wait", 60, "move", fx, fy, "wait", 120, "down", "wait", 160, *steps, "wait", 2500, "move", 1152, 421, "wait", 200, "up"))
    dragging.start()
    time.sleep(2)
    ui.capture(f"{MODE}-10-drop")
    dragging.join()
    ui.check("dropped on Phone, it reaches the phone", ui.wait_for(lambda: phone.files.done == [("trip.txt", b"to the lake")], 8), phone.files.done)
    phone.files.done.clear()

# ---- 6. media, battery, a call
phone.play()
time.sleep(2)
ui.shell("ToggleControlCenter")
time.sleep(2)
ui.check("the phone's song is a player here", "shelfphone" in subprocess.run(["busctl", "--user", "list"], capture_output=True, text=True).stdout)
ui.capture(f"{MODE}-11-controlcenter")
ui.shell("CloseAll")
phone.wire.say("media.gone", id="player-1")
phone.call()
time.sleep(1.5)
ui.move(1250, 75, 0.8)
ui.capture(f"{MODE}-12-call")
box = shell_spot("Mara Lindholm", 3)
phone.wire.say("call", id="call-1", state="ended", when=1, can=[])

# ---- 7. the screen
import importlib.util  # noqa: E402
spec = importlib.util.spec_from_file_location("decode", HERE.parents[1] / "apps/phone/tests/test_decode.py")
args, sys.argv = sys.argv, ["x", "x"]
decode = importlib.util.module_from_spec(spec)
spec.loader.exec_module(decode)
sys.argv = args
phone.movie = (720, 1560, [(f.KEY if i % 6 == 0 else 0, p) for i, p in enumerate(decode.film(720, 1560, 12, "teal"))])
ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.finder')) w.closeWindow()")
time.sleep(1)
press("shelf-phone", "Show Screen", "org.shelf.phone", settle=4)
g = ui.window("org.shelf.phonemirroring", 15)
ui.check("the phone's screen opens", g is not None, g)
if g:
    time.sleep(2)
    ui.check("pictures are confirmed", ui.wait_for(lambda: max(phone.shown, default=0) > 30, 15), max(phone.shown, default=0))
    shot = ui.capture(f"{MODE}-13-screen")
    from PIL import Image
    im = Image.open(shot).convert("RGB")
    r, gr, bl = im.getpixel((int((g[0] + g[2] * 0.8) * im.width / 1440), int((g[1] + g[3] * 0.8) * im.width / 1440)))
    ui.check("they are the phone's", r < 40 and 90 < gr < 170 and 90 < bl < 170, (r, gr, bl))
    phone.inputs.clear()
    cx, cy = g[0] + g[2] / 2, g[1] + 38 + (g[3] - 46) / 2
    ui.click(cx, cy, 0.8)
    strokes = [m for m in phone.inputs if m["t"] == "input.stroke"]
    points = [p for m in strokes for p in m["points"]]
    ui.check("a click is a finger there", points and abs(points[-1]["x"] - 32768) < 700 and abs(points[-1]["y"] - 32768) < 700 and strokes[-1]["last"], strokes)
    ui.type_text("hi")
    ui.key(ui.ESC)
    time.sleep(0.5)
    ui.check("keys and Back", [m.get("text") or m.get("what") for m in phone.inputs if m["t"] != "input.stroke"] == ["h", "i", "back"], phone.inputs[-3:])
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.phonemirroring')) w.closeWindow()")
    ui.check("closing it ends it on the phone", ui.wait_for(lambda: phone.video is None, 5))

# ---- 8. away, and off
at = None
a = a11y.find("shelf-phone", "Disconnect This Phone…", wait=3)
ui.move(1150, 500)
ui.pointer("wheel", 15, 40, 15)
time.sleep(1)
press("shelf-phone", "Disconnect This Phone…", "org.shelf.phone", settle=1.5)
ui.capture(f"{MODE}-14-disconnect")
press("shelf-phone", "Disconnect", "org.shelf.phone", settle=2)
ui.check("both forget", ui.wait_for(lambda: phone.ended, 5) and not phone.known.exists(), phone.ended)
ui.pointer("wheel", 15, 40, 15)
time.sleep(0.5)
press("shelf-phone", "Phone", "org.shelf.phone", "check box", settle=2)
ui.check("off: no service", subprocess.run(["busctl", "--user", "status", "org.shelf.Phone1"], capture_output=True).returncode != 0)
LOG.flush()
bad = [x for x in Path(LOG.name).read_text().splitlines() if re.search(r"TypeError|ReferenceError|Unable to assign|Binding loop|is not a type", x)]
ui.check("no QML warnings", not bad, bad[:5])
ui.finish()
