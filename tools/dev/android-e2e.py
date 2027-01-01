#!/usr/bin/env python3
"""The Android app in an emulator against a PC made of Python (fakepc.py), from pairing to unpairing. Takes about ten minutes.

  ANDROID_ADB_SERVER_PORT=... tools/dev/android-e2e.py [CASE...]       cases: see CASES at the end; all without one

Env: SHELF_ADB (adb, or a wrapper), SHELF_EMULATOR (emulator-5584; anything that isn't an emulator is refused), SHELF_APK (another build of the app, the release for example), UIDRIVE_OUT (pictures).
Install first: android/gradlew :app:assembleDebug :stage:assembleDebug. The PC listens on the loopback, adb carries it into the emulator: no open port.
Every name, number and text is invented. The emulator loses the app's data and gets a contact and a few texts."""
import base64
import hashlib
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/dev"))
import fakepc  # noqa: E402
import fakephone as f  # noqa: E402

ADB, SERIAL = os.environ.get("SHELF_ADB", "adb"), os.environ.get("SHELF_EMULATOR", "emulator-5584")
OUT = Path(os.environ.get("UIDRIVE_OUT", Path.home() / ".cache/shelf-dev/android/shots/e2e"))
APK = Path(os.environ.get("SHELF_APK", ROOT / "android/app/build/outputs/apk/debug/app-debug.apk"))
STAGE = ROOT / "android/stage/build/outputs/apk/debug/stage-debug.apk"
ME = "org.shelf.phone"
failures, checks = [], 0
if not SERIAL.startswith("emulator-"):
    sys.exit("only ever an emulator")


# ---------------------------------------------------------------- the emulator
def adb(*a, raw=False, t=120):
    r = subprocess.run([ADB, "-s", SERIAL, *map(str, a)], capture_output=True, timeout=t)
    return r.stdout if raw else (r.stdout + r.stderr).decode(errors="replace").strip()


def shell(command, t=60):
    return adb("shell", command, t=t)


def nodes():
    for _ in range(5):
        x = adb("exec-out", "uiautomator dump /dev/tty 2>/dev/null", raw=True).decode(errors="replace")
        if "<hierarchy" in x:
            try:
                return [n.attrib for n in ET.fromstring(x[x.index("<hierarchy"):x.rfind(">") + 1]).iter("node")]
            except ET.ParseError:
                pass
        time.sleep(0.4)
    return []


def words():
    return [n["text"] or n["content-desc"] for n in nodes() if n["text"] or n["content-desc"]]


def find(*labels):
    return next((n for n in nodes() if n["text"] in labels or n["content-desc"] in labels), None)


def middle(n):
    a = list(map(int, re.findall(r"\d+", n["bounds"])))
    return (a[0] + a[2]) // 2, (a[1] + a[3]) // 2


def tap(*labels, wait=10):
    n = until(lambda: find(*labels), wait)
    if n:
        shell("input tap %d %d" % middle(n))
        time.sleep(0.6)
    else:
        print("   no", labels, "in", words()[:30])
    return bool(n)


def until(test, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        if got := test():
            return got
        time.sleep(0.05)


def shot(name):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / (name + ".png")).write_bytes(adb("exec-out", "screencap", "-p", raw=True))


def both(name):
    for mode, yes in (("light", "no"), ("dark", "yes")):
        shell("cmd uimode night " + yes)
        time.sleep(1.6)
        shot(f"{name}-{mode}")
    shell("cmd uimode night no")
    time.sleep(1)


def home(tab=None):
    shell(f"am start -n {ME}/.MainActivity")
    time.sleep(1)
    if tab:
        tap(tab)


def stage(what, text=None):
    shell(f"am start -n org.shelf.stage/.Stage --es do {what}" + (f" --es text '{text}'" if text else ""))
    time.sleep(1.5)


def check(name, ok, seen=""):
    global checks
    checks += 1
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else f"   {str(seen)[:600]}"), flush=True)
    if not ok:
        failures.append(name)
    return ok


def kept():
    """What the app has on the disk; as root of the emulator, because a release build lets nobody in"""
    return shell(f"su 0 cat /data/data/{ME}/shared_prefs/shelf.xml")


def notification(title):
    shell("cmd statusbar expand-notifications")
    time.sleep(1.2)
    return tap(title)


# ---------------------------------------------------------------- the cases; each leaves the phone connected
def pair(p):
    shell(f"pm clear {ME}")
    shell("input keyevent 224; wm dismiss-keyguard")
    home()
    check("asks for nothing at the start", find("Pair with your PC"), words())
    both("pair")
    tap("Compare six digits instead")
    tap("Address of the PC")
    shell("input text 127.0.0.1")
    tap("Connect")
    check("a PC that isn't waiting says no", until(lambda: find("Not paired"), 10), words())
    tap("OK")
    p.pairing = True
    tap("Compare six digits instead")
    tap("Connect")
    check("both show the same digits", until(lambda: p.code and find(f"{p.code[:3]} {p.code[3:]}"), 10), (p.code, words()))
    both("digits")
    tap("They match")
    check("paired and connected", p.wait("(arrived)", 15), p.ends)
    state = p.wait("state", 5)
    check("nothing is shared at first", state and state["can"] == [], state)
    time.sleep(1)
    both("home-first")
    p.clear()
    shell("dumpsys battery unplug; dumpsys battery set level 42")
    check("battery", p.wait(lambda m: m["t"] == "state" and m["battery"] == 42 and not m["charging"]), p.heard)
    shell("dumpsys battery reset")
    p.sock.close()
    check("comes back by itself", until(lambda: p.sock, 20), p.ends)


def turn_on(p):
    home("Features")
    time.sleep(1)
    both("features-off")
    tap("Files")
    check("says why before Android asks", find("Shelf asks you with a notification before anything is received."), words())
    both("why")
    tap("Continue")
    check("then Android asks", until(lambda: find("ALLOW", "Allow"), 8), words())
    tap("ALLOW", "Allow")
    time.sleep(1)
    check("files are on", p.wait(lambda m: m["t"] == "state" and "files" in m["can"], 8), p.heard)
    for x in "READ_SMS SEND_SMS READ_CONTACTS CAMERA READ_PHONE_STATE READ_CALL_LOG ANSWER_PHONE_CALLS".split():
        shell(f"pm grant {ME} android.permission.{x}")
    shell(f"cmd notification allow_listener {ME}/{ME}.NoteListener; cmd notification allow_dnd {ME}")
    shell(f"settings put secure enabled_accessibility_services {ME}/{ME}.ControlService; settings put secure accessibility_enabled 1")
    time.sleep(2)
    todo = ["Notifications", "Messages", "Calls", "Clipboard", "Web pages", "Now Playing", "Focus", "Find this phone", "Screen", "Control from the PC", "Camera"]
    while todo:
        here = {n["text"]: middle(n) for n in nodes()}
        w, h = map(int, re.findall(r"(\d+)x(\d+)", shell("wm size"))[-1])
        name = next((x for x in todo if x in here and here[x][1] < h * 0.8), None)
        if name:                # one at a time: a row may appear and push the others down
            shell("input tap %d %d" % here[name])
            time.sleep(0.5)
            todo.remove(name)
        else:
            shell(f"input swipe {w // 2} {h * 7 // 10} {w // 2} {h * 4 // 10} 400")
            time.sleep(1)
    check("everything is on", p.wait(lambda m: m["t"] == "state" and set(m["can"]) == set(f.SPEC["can"]["phone"]), 8), [m for m in p.heard if m["t"] == "state"][-1:])
    both("features-on")


def notes(p):
    stage("chat")
    n = p.wait("note")
    if not check("a notification arrives", n and n["title"] == "Mara Lindholm" and n["text"] == "Did you see the photos?" and n["reply"], n):
        return
    check("with the app's icon", p.wait(lambda m: m["t"] == "icon" and m["pkg"] == n["pkg"] and base64.b64decode(m["png"]).startswith(b"\x89PNG"), 5))
    shell("logcat -c")
    a = p.ask("note.reply", key=n["key"], text="Yes! Lovely ünï 🥖")
    check("reply", a and a["ok"] and until(lambda: "reply=Yes! Lovely ünï 🥖" in shell("logcat -d -s Stage:I"), 5), a)
    p.say("note.dismiss", key=n["key"])
    check("dismiss", until(lambda: "pkg=org.shelf.stage" not in shell("dumpsys notification | grep NotificationRecord"), 8))
    a = p.ask("note.reply", key=n["key"], text="x")
    check("a reply to what is gone fails", a and not a["ok"], a)
    shell("cmd notification post -t Parcel tag 'Your parcel is here'")
    n = p.wait(lambda m: m["t"] == "note" and m["title"] == "Parcel")
    shell(f"cmd notification snooze --for 600000 '{n['key']}'" if n else "true")
    check("gone on the phone, gone on the PC", n and p.wait(lambda m: m["t"] == "note.gone" and m["key"] == n["key"], 8), p.heard[-4:])


def texts(p):
    if "Mara" not in shell("content query --uri content://com.android.contacts/contacts --projection display_name"):
        shell("content insert --uri content://com.android.contacts/raw_contacts --bind account_type:n: --bind account_name:n:")
        who = re.findall(r"_id=(\d+)", shell("content query --uri content://com.android.contacts/raw_contacts --projection _id"))[-1]
        for kind, value in (("name", "Mara Lindholm"), ("phone_v2", "5550100")):
            shell(f"content insert --uri content://com.android.contacts/data --bind raw_contact_id:i:{who} --bind mimetype:s:vnd.android.cursor.item/{kind} --bind data1:s:'{value}'")
    stamp = str(int(time.time()))[-5:]
    adb("emu", "sms", "send", "5550100", f"Are we still on for Saturday? {stamp}")
    new = p.wait("sms.new", 20)
    rows = p.ask("sms.threads.get", count=20)["threads"]
    top = rows[0]
    check("a text arrives", new and top["id"] == new["thread"] and top["text"].endswith(stamp) and top["unread"] >= 1 and not top["out"], rows[:1])
    check("with the name from the contacts", top["who"][0].get("name") == "Mara Lindholm", top)
    text = f"Sent from the PC, ünïcode 🥖 {stamp} " + "x" * 100
    a = p.ask("sms.send", 70, id="a" + stamp, to="5550100", text=text)
    check("sending", a and a["ok"], a)
    time.sleep(1)
    m = p.ask("sms.messages.get", thread=top["id"], before=2**53, count=5)["messages"]
    check("what was sent is in the conversation, once", [x["text"] for x in m if x["out"]].count(text) == 1 and m[-1]["text"] == text, m)
    there = kept()
    check("and on the disk only encrypted", 'name="sealed"' in there and "Sent from" not in there and "ünïcode" not in there, there[:300])
    a = p.ask("sms.send", 70, id="a" + stamp, to="5550100", text="twice")
    m = p.ask("sms.messages.get", thread=top["id"], before=2**53, count=5)["messages"]
    check("the same number isn't sent twice", a and a["ok"] and m[-1]["text"] == text, m)
    for to in ("555;556", "", "abc", "555,556"):
        check(f"no text to {to!r}", not p.ask("sms.send", id="b" + to, to=to, text="x")["ok"])


def files(p):
    data = os.urandom(5_300_000)
    i = p.send_files([("Holiday ü.jpg", data), ("../../evil/.hidden", b"abc"), ("empty.txt", b"")])
    home()
    check("asks before anything is received", until(lambda: find("Desk wants to send 3 files"), 10) and not p.out.open[i]["run"], words())
    both("files-question")
    tap("Accept")
    check("received", until(lambda: p.out.ended.get(i), 40) == "done", p.out.ended)
    there = shell("ls /sdcard/Download/Shelf")
    newest = shell("ls -t /sdcard/Download/Shelf/Holiday* | head -1")
    check("into Downloads, whole, with a harmless name", hashlib.sha256(data).hexdigest() in shell(f"sha256sum '{newest}'") and "hidden" in there and ".hidden" not in there.split(), there)
    i = p.send_files([("no.txt", b"x")])
    tap("Decline")
    check("declined", until(lambda: p.out.ended.get(i), 8) == "declined", p.out.ended)
    p.files.done.clear()
    stage("share", "one.jpg pipe.bin big2.bin")
    until(lambda: find("3 files"), 8)
    both("share")
    tap("Send")
    until(lambda: any(len(o["data"]) > 3_000_000 for o in p.files.open.values()), 20)
    took = time.time()
    p.ask("sms.threads.get", count=3)
    took = time.time() - took
    check(f"a question is answered while a big file comes ({took * 1000:.0f} ms)", took < 2)
    if p.files.open and p.sock:
        p.sock.close()
        check("goes on after the connection broke", p.wait("file.resume", 20), p.ends)
    until(lambda: not p.files.open and p.files.done, 60)
    mine = {n: shell(f"run-as org.shelf.stage sha256sum cache/{n}").split()[0] for n in ("one.jpg", "pipe.bin", "big2.bin")}
    check("three files from the share sheet, whole", {n: hashlib.sha256(d).hexdigest() for n, d in p.files.done} == mine, [(n, len(d)) for n, d in p.files.done])
    home("PC")
    time.sleep(1)
    both("files-done")


def clipboard(p):
    p.say("clip", text="Text from the PC")
    time.sleep(0.5)
    stage("type")
    tap("Field")
    shell("input keyevent 279")
    check("from the PC to the phone", until(lambda: find("Text from the PC"), 5), words())
    def copy(*what):
        stage(*what)
        until(lambda: not find("DONE"), 15)          # Android shows what was copied, over everything

    copy("copy", "Text from the phone")
    home("PC")
    p.clear()
    time.sleep(1)
    tap("Send the clipboard")
    check("from the phone by a press", p.wait(lambda m: m["t"] == "clip" and m["text"] == "Text from the phone", 5), p.heard)
    copy("secret", "hunter2")
    p.clear()
    home("PC")
    time.sleep(1)
    tap("Send the clipboard", wait=3)
    shell(f"cmd statusbar add-tile {ME}/.ClipTile")
    time.sleep(1)
    shell(f"cmd statusbar click-tile {ME}/.ClipTile")
    check("a password stays on the phone", not p.wait("clip", 3), p.heard)
    copy("copy", "By the tile")
    shell(f"cmd statusbar click-tile {ME}/.ClipTile")
    check("with the tile in Quick Settings", p.wait(lambda m: m["t"] == "clip" and m["text"] == "By the tile", 8), p.heard)
    shell(f"cmd statusbar remove-tile {ME}/.ClipTile")


def pages(p):
    home("PC")
    p.say("page", url="https://example.com/a?b=1", title="Example")
    check("a page is offered, not opened", until(lambda: find("Open"), 8) and ME in shell("dumpsys activity activities | grep -m1 topResumed"), words())
    both("page")
    tap("Not now")
    p.say("page", url="javascript:alert(1)")
    p.say("page", url="intent://x#Intent;end")
    time.sleep(1.2)
    check("nothing but web pages", not find("Open"), words())
    shell(f"am start -n {ME}/.ShareActivity -a android.intent.action.SEND -t text/plain --es android.intent.extra.TEXT 'Look: https://example.org/x'")
    time.sleep(1.5)
    both("share-link")
    tap("Open there")
    check("a page from the phone", p.wait(lambda m: m["t"] == "page" and m["url"] == "https://example.org/x", 5), p.heard)


def ring(p):
    home("PC")
    p.say("ring", on=True)
    check("rings", p.wait(lambda m: m["t"] == "ringing" and m["on"], 8))
    time.sleep(1)
    both("ring")
    tap("Stop", "STOP")
    check("until somebody finds it", p.wait(lambda m: m["t"] == "ringing" and not m["on"], 5))
    p.clear()
    p.say("ring", on=True)
    p.wait("ringing", 8)
    p.say("ring", on=False)
    check("or the PC stops it", p.wait(lambda m: m["t"] == "ringing" and not m["on"], 5))


def media(p):
    stage("play")
    m = p.wait(lambda m: m["t"] == "media" and m["app"] == "Stage", 10)
    if not check("what plays on the phone", m and m["playing"] and m["title"].startswith("Track"), m):
        return
    check("with its picture", p.wait("media.art", 5))
    for what, test, more in (("pause", lambda x: not x["playing"], {}), ("play", lambda x: x["playing"], {}), ("next", lambda x: x["title"] != m["title"], {}), ("seek", lambda x: 89000 < x["at"] < 95000, {"at": 90000})):
        p.clear()
        p.say("media.do", id=m["id"], what=what, **more)
        check(f"{what} from the PC", p.wait(lambda x: x["t"] == "media" and test(x), 5), p.heard)
    stage("stop")
    check("gone", p.wait("media.gone", 5))
    p.say("media", id="pc1", app="Music", title="Paper Boats", artist="The Invented", album="Nothing Real", playing=True, at=61000, length=200000, can=["play", "pause", "next", "previous", "seek"])
    p.say("media.art", id="pc1", png=base64.b64encode(f.png((230, 90, 70), 96)).decode())
    home("PC")
    time.sleep(1)
    both("media")
    p.clear()
    tap("Pause")
    check("the PC's player from the phone", p.wait(lambda x: x["t"] == "media.do" and x["what"] == "pause", 5), p.heard)
    shell("cmd statusbar expand-settings")
    time.sleep(2)
    shot("media-controls")
    shell("cmd statusbar collapse")
    p.say("media.gone", id="pc1")


def calls(p):
    for number, name in (("5550100", "Mara Lindholm"), ("5550177", None)):
        p.clear()
        adb("emu", "gsm", "call", number)
        c = p.wait(lambda m: m["t"] == "call" and m["state"] == "ringing", 15)
        if not check(f"who is calling: {name or number}", c and c.get("number") == number and c.get("name") == name and "answer" in c["can"], p.heard):
            return
        if name:
            check("silence", p.ask("call.do", id=c["id"], what="silence")["ok"] and "Muted: true" in shell('dumpsys audio | grep -A3 "STREAM_RING:"'))
        else:
            check("answer", p.ask("call.do", id=c["id"], what="answer")["ok"] and p.wait(lambda m: m["t"] == "call" and m["state"] == "active", 8), p.heard)
        check("decline or hang up", p.ask("call.do", id=c["id"], what="decline")["ok"] and p.wait(lambda m: m["t"] == "call" and m["state"] == "ended", 8), p.heard)
        time.sleep(1.5)
        check("the ring is as loud as before", "Muted: false" in shell('dumpsys audio | grep -A3 "STREAM_RING:"'))
        check("nothing for a call that is over", not p.ask("call.do", id=c["id"], what="answer")["ok"])


def focus(p):
    p.say("focus", on=True)
    check("from the PC", until(lambda: shell("settings get global zen_mode") == "1", 5))
    p.say("focus", on=False)
    until(lambda: shell("settings get global zen_mode") == "0", 5)
    time.sleep(1)
    check("no echo", not p.wait("focus", 1), p.heard)
    shell("cmd notification set_dnd priority")
    check("from the phone", p.wait(lambda m: m["t"] == "focus" and m["on"], 5), p.heard)
    shell("cmd notification set_dnd off")
    p.wait(lambda m: m["t"] == "focus" and not m["on"], 5)


def begin(p, what, title, **more):
    got = {}

    def ask():
        got["id"], got["done"] = p.start_video(what, **more)

    t = threading.Thread(target=ask)
    t.start()
    time.sleep(1)
    notification(title)
    return t, got


def screen(p):
    t, got = begin(p, "screen", "Desk wants to show this phone's screen")
    until(lambda: find("CANCEL", "Cancel"), 8)
    tap("CANCEL", "Cancel")
    t.join()
    check("Android asks, and no means no", got["done"] and not got["done"]["ok"], got)
    stage("test")
    p.clear()
    t, got = begin(p, "screen", "Desk wants to show this phone's screen")
    until(lambda: find("SHARE SCREEN", "Share screen", "Start"), 8)
    shot("screen-question")
    tap("SHARE SCREEN", "Share screen", "Start")
    t.join()
    on = p.wait("video.on", 8)
    time.sleep(4)
    film = list(p.pictures)
    if not check("the screen arrives", on and len(film) > 10 and film[0][2] == 3, (got, on, len(film))):
        return
    print(f"     {on['width']} x {on['height']}, {len(film) / (film[-1][0] - film[0][0]):.0f} pictures a second (the emulator draws in software)")
    with tempfile.NamedTemporaryFile(suffix=".h264") as h:
        h.write(b"".join(x[4] for x in film))
        h.flush()
        r = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", h.name, "-update", "1", str(OUT / "screen-on-the-pc.png")], capture_output=True, text=True)
        check("ffmpeg decodes it without a complaint", r.returncode == 0 and not r.stderr, r.stderr)
    p.shows = False
    time.sleep(1.5)
    n = len(p.pictures)
    time.sleep(2.5)
    check("waits for a PC that is behind", len(p.pictures) == n, len(p.pictures) - n)
    p.shows = True
    p.say("video.shown", id=got["id"], picture=p.pictures[-1][1])
    check("and goes on with a whole picture", until(lambda: len(p.pictures) > n + 2, 8) and p.pictures[n][2] & 1, [x[2] for x in p.pictures[n:n + 3]])
    # control
    stage("type")
    w, h = map(int, re.findall(r"(\d+)x(\d+)", shell("wm size"))[-1])
    x, y = middle(until(lambda: find("Field"), 10))
    time.sleep(2)               # uiautomator puts other accessibility services to sleep for a moment
    p.say("input.stroke", id=got["id"], stroke=1, points=[{"x": x * 65535 // w, "y": y * 65535 // h, "at": 0}], last=True)
    time.sleep(1)
    for text in ("Hallo 🥖x", "\b!", "\b\b?", "\nzwei"):
        p.say("input.text", id=got["id"], text=text)
    time.sleep(1)
    check("touch and type from the PC", find("Hallo ?\nzwei"), words())
    time.sleep(2)
    p.say("input.key", id=got["id"] + 50, what="home")
    time.sleep(1)
    check("not for another picture's number", "org.shelf.stage" in shell("dumpsys activity activities | grep -m1 topResumed"))
    p.say("input.key", id=got["id"], what="home")
    check("home", until(lambda: "org.shelf.stage" not in shell("dumpsys activity activities | grep -m1 topResumed"), 5))
    stage("test")                       # the app first: while the home screen is in front, Android sets user_rotation back to 0, and nothing turns
    shell("settings put system accelerometer_rotation 0")
    for way in (1, 0) * 3:
        p.clear()
        shell(f"settings put system user_rotation {way}")
        turned = p.wait("video.on", 8)
        check("turned with the phone" if way else "and back", turned and (turned["width"] > turned["height"]) == bool(way), turned)
        time.sleep(1)
    p.say("video.stop", id=got["id"], why="stopped")
    check("stops for Android as well", until(lambda: "ScreenService" not in shell(f"dumpsys activity services {ME}"), 8))
    n = len(p.pictures)
    p.say("input.key", id=got["id"], what="recents")
    time.sleep(1)
    check("no control after that", "org.shelf.stage" in shell("dumpsys activity activities | grep -m1 topResumed") and len(p.pictures) - n < 3)


def camera(p):
    t, got = begin(p, "screen", "Desk wants to show this phone's screen")
    until(lambda: find("SHARE SCREEN", "Share screen", "Start"), 8)
    tap("SHARE SCREEN", "Share screen", "Start")
    t.join()
    p.clear()
    t, got = begin(p, "camera", "Desk wants to use this camera", side="back")
    t.join()
    on = p.wait(lambda m: m["t"] == "video.on" and m["what"] == "camera", 15)
    time.sleep(4)
    film = list(p.pictures)
    if not check("the camera arrives, in place of the screen", on and len(film) > 20, (got, on, len(film))):
        return
    print(f"     {on['width']} x {on['height']}, turn {on['turn']}, {len(film) / (film[-1][0] - film[0][0]):.0f} pictures a second")
    with tempfile.NamedTemporaryFile(suffix=".h264") as h:
        h.write(b"".join(x[4] for x in film))
        h.flush()
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", h.name, *(["-vf", ",".join(["transpose=1"] * on["turn"])] if on["turn"] else []), "-update", "1", str(OUT / "camera-on-the-pc.png")])
    both("camera")
    shell("input keyevent 3")
    n = len(p.pictures)
    time.sleep(2)
    check("goes on behind another app", len(p.pictures) > n + 5)
    p.say("video.stop", id=got["id"], why="stopped")
    check("stops", until(lambda: "CameraService" not in shell(f"dumpsys activity services {ME}"), 8))


def scan(p):
    p.files.done.clear()
    check("the PC asks for a scan", p.ask("scan.start")["ok"])
    notification("Desk wants a scanned document")
    until(lambda: find("Take the page"), 10)
    time.sleep(2)
    shot("scan")
    tap("Take the page")
    until(lambda: find("Another page"), 20)
    shot("scan-corners")
    tap("Another page")
    until(lambda: find("Take the page"), 8)
    time.sleep(2)
    tap("Take the page")
    until(lambda: find("Another page"), 20)
    tap("Send")
    until(lambda: p.files.done, 20)
    name, data = p.files.done[0] if p.files.done else ("", b"")
    with tempfile.NamedTemporaryFile(suffix=".pdf") as h:
        h.write(data)
        h.flush()
        r = subprocess.run(["pdfinfo", h.name], capture_output=True, text=True)
    check("a PDF with two pages arrives", name.endswith(".pdf") and re.search(r"Pages: +2", r.stdout), r.stdout + r.stderr)


def hostile(p):
    """A paired PC gone bad: the app hangs up, comes back, and never falls over"""
    pid = shell(f"pidof {ME}")
    big = f.frame(b'{"t":"ping"}')
    cases = [("a frame longer than allowed", b"\x7f\xff\xff\xff\x01"), ("no length", b"\0\0\0\0\0"), ("a kind nobody knows", f.frame(b"x", 9)), ("video from the PC", f.video_frame(1, 1, 7, 0, b"x")), ("not JSON", f.frame(b"{")),
             ("a clipboard too long", f.frame(b'{"t":"clip","text":"' + b"a" * 65537 + b'"}')), ("a tower of brackets", f.frame(b'{"t":"ping","a":' + b"[" * 90000 + b"]" * 90000 + b"}")), ("a file nobody offered", f.file_frame(1, 0, 0, b"x" * 9)[:0] + b"".join(f.file_frame(1, 0, 0, b"x" * 32768) for _ in range(34))),
             ("an offer with the phone's number", f.frame(b'{"t":"file.offer","id":2,"for":"files","files":[{"name":"a","size":1}]}')), ("data before the answer", f.frame(b'{"t":"file.offer","id":777,"for":"files","files":[{"name":"a","size":5}]}') + f.file_frame(777, 0, 0, b"12345")),
             ("a flood", big * 400)]
    for name, data in cases:
        until(lambda: p.sock, 30)
        time.sleep(0.3)
        n, s = p.connections, p.sock
        try:
            p.raw(data)
        except OSError:
            pass
        check(f"hangs up: {name}", until(lambda: p.sock is not s, 10), p.ends[-2:])
        check("   and comes back", until(lambda: p.connections > n and p.sock, 40), p.ends[-2:])
    for m in ({"t": "media.art", "id": "x", "png": "!!!"}, {"t": "media.art", "id": "x", "png": base64.b64encode(b"\x89PNG\r\n\x1a\n" + b"\xff" * 400).decode()}, {"t": "media.do", "id": "none", "what": "play"}, {"t": "note.reply", "re": 9, "key": "k", "text": ""},
              {"t": "call.do", "re": 8, "id": "x", "what": "answer"}, {"t": "video.key", "id": 5}, {"t": "input.key", "id": 5, "what": "home"}, {"t": "file.got", "id": 4, "file": 0, "at": 1}, {"t": "sms.messages.get", "re": 7, "thread": "1 OR 1=1", "before": 2**53, "count": 50},
              {"t": "something.new", "a": 1}, {"t": "page", "url": "https://example.com/" + "a" * 2028}):
        p.say(**m)
    time.sleep(1)
    check("odd but allowed messages are taken calmly", p.ask("sms.threads.get", count=1), p.ends[-2:])
    check("the app never fell over", shell(f"pidof {ME}") == pid and "FATAL" not in shell("logcat -d -t 2000 -s AndroidRuntime:E"), (pid, shell(f"pidof {ME}")))
    # somebody else's PC under the same address
    other = fakepc.Pc(tempfile.mkdtemp(), name="Stranger")
    other.pairing = True
    adb("reverse", "tcp:47321", f"tcp:{other.port}")
    p.sock.close()
    home()
    time.sleep(6)
    check("another PC at the same address hears nothing", not other.connections and not other.heard and other.ends, (other.ends, other.heard))
    adb("reverse", "tcp:47321", f"tcp:{p.port}")
    check("and the right one is found again", until(lambda: p.sock, 90), p.ends[-2:])


def unpair(p):
    home("About")
    time.sleep(1)
    both("about")
    w, h = map(int, re.findall(r"(\d+)x(\d+)", shell("wm size"))[-1])
    shell(f"input swipe {w // 2} {h * 7 // 10} {w // 2} {h * 4 // 10} 400")
    time.sleep(1)
    tap("Unpair")
    time.sleep(1.2)
    shot("unpair")
    shell("input tap %d %d" % middle([n for n in nodes() if n["text"] == "Unpair"][-1]))
    check("the PC hears it", p.wait("unpair", 8) and p.phone is None, p.heard[-2:])
    check("the phone forgets", until(lambda: find("Pair with your PC"), 8) and "hash" not in kept(), words())


def unpair_midway(p):
    """A file that broke off with the old PC isn't offered to the next one"""
    home()
    p.files.done.clear()
    p.say("page", url="https://example.com/old", title="From the old PC")
    until(lambda: find("Not now"), 8)
    stage("share", "big2.bin")
    tap("Send")
    until(lambda: any(o["data"] for o in p.files.open.values()), 20)
    tell, p.phone = p.phone, None             # the PC has forgotten the phone: not-paired at the next attempt
    p.sock.close()
    home()
    check("a PC that has forgotten it makes the phone forget as well", tell and until(lambda: find("Pair with your PC"), 30), words())
    p.files.open.clear()
    p.forget()
    p.pairing = True
    p.clear()
    tap("Compare six digits instead")
    tap("Address of the PC")
    shell("input text 127.0.0.1")
    tap("Connect")
    until(lambda: find("They match"), 10)
    tap("They match")
    check("paired anew, and no old question in the way", p.wait("(arrived)", 15), p.ends[-2:])
    check("nothing of the old transfer", not p.wait(lambda m: m["t"].startswith("file."), 3) and not find("big2.bin"), (p.heard, words()))


CASES = {c.__name__: c for c in (pair, turn_on, notes, texts, files, clipboard, pages, ring, media, calls, focus, screen, camera, scan, hostile, unpair_midway, unpair)}


def main():
    chosen = sys.argv[1:] or list(CASES)
    for apk in (APK, STAGE):
        said = adb("install", "-r", apk, t=300)
        if "UPDATE_INCOMPATIBLE" in said:      # signed with another key
            adb("uninstall", ME)
            said = adb("install", apk, t=300)
        print(apk.name, said.splitlines()[-1])
    shell("settings put global hide_error_dialogs 1")      # a slow emulator's "System UI isn't responding" would cover everything
    shell("pm grant org.shelf.stage android.permission.POST_NOTIFICATIONS; locksettings set-disabled true; settings put secure immersive_mode_confirmations confirmed; cmd media_session volume --stream 4 --set 1")
    p = fakepc.Pc(Path(tempfile.gettempdir()) / "shelf-e2e-pc")
    if "pair" in chosen:
        p.forget()
    adb("reverse", "tcp:47321", f"tcp:{p.port}")
    if "pair" not in chosen:
        home()
        if not p.wait("(arrived)", 60):
            sys.exit("not paired with this PC: run pair first")
    for name in chosen:
        print(f"--- {name}", flush=True)
        p.clear()
        try:
            CASES[name](p)
        except Exception as e:  # noqa: BLE001      one broken case must not hide the others
            check(f"{name} ran to its end", False, f"{type(e).__name__}: {e}")
        shell("cmd statusbar collapse")
        until(lambda: p.sock or p.phone is None, 60)
    print(f"RESULT {'FAIL' if failures else 'ok'}: {checks - len(failures)} of {checks}" + "".join("\n  " + x for x in failures))
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
