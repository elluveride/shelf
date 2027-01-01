#!/usr/bin/env python3
"""The Android app in an emulator against the real shelf-phone-link (and shelf-phone-decode), with Python in the place of Shelf's apps and of the
notification center. Everything else is as on a real phone, so this is for the release build too. About six minutes.

  env as for android-e2e.py, all XDG folders and HOME thrown away, a private bus:
  dbus-run-session --config-file=tools/dev/bare-bus.conf -- tools/dev/android-real.py <build>/bin/shelf-phone-link

The app calls 10.0.2.2, which the emulator turns into this PC's loopback: a private address, unlike 127.0.0.1, which a release build refuses."""
import hashlib
import importlib.util
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LINK = sys.argv[1]
d = Path(os.environ["HOME"])
assert ".cache" in str(d) and str(d) in os.environ["XDG_DATA_HOME"], "only in a throwaway home"


def load(name, path, *args):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    m = importlib.util.module_from_spec(spec)
    sys.argv = ["x", *args]
    spec.loader.exec_module(m)
    return m


T = load("link", "apps/phone/tests/test_link.py", LINK)
D = load("decode", "apps/phone/tests/test_decode.py", str(Path(LINK).with_name("shelf-phone-decode")))
e = load("e2e", "tools/dev/android-e2e.py")
P, X, SHELL, F, CENTER = T.PHONE, T.TEXTS, T.SHELL, T.FINDER, T.CENTER
check, shell, tap, find, until, home, stage, shot, words = e.check, e.shell, e.tap, e.find, e.until, e.home, e.stage, e.shot, e.words
DOWN = d / "Downloads"


def pair(first=False):
    home()
    P.StartPairing()
    until(lambda: find("Pair with your PC"), 15)
    tap("Compare six digits instead")
    tap("Address of the PC")
    shell("input text 10.0.2.2")
    tap("Connect")
    until(lambda: P.Pairing().get("code"), 10)
    c = P.Pairing().get("code", "")
    if first:
        check("the same six digits", c and until(lambda: find(c[:3] + " " + c[3:]), 5), (c, words()))
    until(lambda: find("They match"), 5)
    tap("They match")
    P.AnswerCode(c, True)
    ok = until(lambda: P.State().get("connected"), 15)
    if first or not ok:
        check("paired and connected", ok, (P.State(), words()))


def turn_on(todo):
    for x in "POST_NOTIFICATIONS READ_SMS SEND_SMS READ_CONTACTS CAMERA READ_PHONE_STATE READ_CALL_LOG ANSWER_PHONE_CALLS".split():
        shell(f"pm grant {e.ME} android.permission.{x}")
    shell(f"cmd notification allow_listener {e.ME}/{e.ME}.NoteListener; cmd notification allow_dnd {e.ME}")
    shell(f"settings put secure enabled_accessibility_services {e.ME}/{e.ME}.ControlService; settings put secure accessibility_enabled 1")
    time.sleep(1)
    home("Features")
    time.sleep(1)
    todo = list(todo)
    for _ in range(40):
        here = {n["text"]: e.middle(n) for n in e.nodes()}
        name = next((x for x in todo if x in here and here[x][1] < 1900), None)
        if name:
            shell("input tap %d %d" % here[name])
            time.sleep(0.5)
            todo.remove(name)
        elif todo:
            shell("input swipe 540 1700 540 900 400")
            time.sleep(1)
        else:
            break
    check("switched on" if not todo else f"no switch for {todo}", not todo)


BUSES = {}


def window(what, side=""):
    """StartVideo as Phone Mirroring and Phone Camera call it: the socket the pictures come through"""
    name = "org.shelf.PhoneCamera" if what == "camera" else "org.shelf.PhoneScreen"
    con = BUSES.get(name) or BUSES.setdefault(name, T.bus(name))
    out, fds = con.call_with_unix_fd_list_sync("org.shelf.Phone1", "/Phone", "org.shelf.Phone1", "StartVideo", T.GLib.Variant("(ssi)", (what, side, 1280)), None, 0, 5000, None, None)
    s = T.socket.socket(fileno=fds.steal_fds()[out.unpack()[0]])
    s.settimeout(20)
    return s


get = lambda s: T.Screen.get(None, s)  # noqa: E731
say = lambda s, name, **f: T.Screen.say(None, s, name, **f)  # noqa: E731


NOW = {}      # the size and the decoder of each socket


def film(s, seconds, name):
    """Shows pictures through the real decoder for a while: (size, how many were seen, the last one as a file)"""
    (size, decoder), seen = NOW.get(s, (None, None)), 0
    end = time.time() + seconds
    while time.time() < end:
        m = get(s)
        if isinstance(m, dict):
            if m["t"] != "on":
                return size, seen, m
            size = (m["width"], m["height"], m["turn"])
            decoder, seen = D.Decoder(*size[:2]), 0
            NOW[s] = size, decoder
            continue
        seen += decoder.give(m[2]) == 1
        say(s, "video.shown", picture=m[0])
    w, h, turn = size
    raw = subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr0", "-s", f"{w}x{h}", "-i", "-", *(["-vf", ",".join(["transpose=1"] * turn)] if turn else []), str(e.OUT / f"{name}.png")], input=decoder.memory[:w * h * 4])
    return size, seen, raw.returncode


def share_screen():
    e.notification(f"{PC} wants to show this phone's screen")
    time.sleep(1.5)
    if find("Show"):                    # folded with others: that opened the app, which asks the same
        tap("Show")
    return until(lambda: find("SHARE SCREEN", "Share screen", "Start"), 10)


def things():
    stage("chat")
    n = until(lambda: CENTER.find(title="Mara Lindholm"), 10)
    if check("a notification in the center", n, CENTER.all[-2:]):
        shell("logcat -c")
        CENTER.reply(n["id"], "From the real PC")
        check("reply", until(lambda: "reply=From the real PC" in shell("logcat -d -s Stage:I"), 8))
    stamp = str(int(time.time()))[-5:]
    e.adb("emu", "sms", "send", "5550100", f"For the real one {stamp}")
    check("a text", until(lambda: stamp in json.dumps(X.Threads(20)), 15), X.Threads(2))
    try:
        X.SendText("real-" + stamp, "5550100", "Sent by the real service")
        check("sending", "Sent by the real service" in json.dumps(X.Messages(X.Threads(1)["threads"][0]["id"], 2**50, 5)))
    except T.Refused as x:
        check("sending", False, x)
    there = e.kept()
    check("on the phone's disk only encrypted", 'name="sealed"' in there and "Sent by" not in there, there[:200])
    f = d / "Holiday.bin"
    f.write_bytes(os.urandom(9_000_000))
    home()
    F.SendFiles([str(f)])
    until(lambda: find("Accept"), 12)
    tap("Accept")
    want = hashlib.sha256(f.read_bytes()).hexdigest()
    check("a file to the phone", until(lambda: want in shell("sha256sum \"$(ls -t /sdcard/Download/Shelf/Holiday*.bin | head -1)\""), 20), P.Transfers())
    stage("share", "one.jpg pipe.bin")
    until(lambda: find("Send"), 8)
    tap("Send")
    n = until(lambda: CENTER.find(title=f"“{P.State()['name']}” would like to share 2 files"), 10)
    if check("the question for two files", n, CENTER.all[-2:]):
        CENTER.press(n["id"], "accept")
        mine = {shell(f"run-as org.shelf.stage sha256sum cache/{x}").split()[0] for x in ("one.jpg", "pipe.bin")}
        check("both are here, whole", until(lambda: mine == {hashlib.sha256(x.read_bytes()).hexdigest() for x in DOWN.iterdir() if x.name[0] != "."}, 20), list(DOWN.iterdir()))
    SHELL.Copied("From the real clipboard")
    time.sleep(0.7)
    stage("type")
    tap("Field")
    shell("input keyevent 279")
    check("clipboard to the phone", until(lambda: find("From the real clipboard"), 5), words())
    home()
    P.SendPage("https://example.com/real", "Real page")
    check("a page", until(lambda: find("Real page"), 8), words())
    tap("Not now")
    P.Ring(True)
    check("ring", until(lambda: P.State()["ringing"], 8))
    P.Ring(False)
    e.adb("emu", "gsm", "call", "5550177")
    n = until(lambda: next((x for x in CENTER.now.values() if "5550177" in x["title"]), None), 15)
    if check("who is calling", n and "decline" in n["actions"], CENTER.all[-2:]):
        CENTER.press(n["id"], "decline")
        check("declined there", until(lambda: "ringing" not in shell("dumpsys telephony.registry | grep mCallState=1") and "mCallState=1" not in shell("dumpsys telephony.registry"), 8))


def player(prop):
    return T.call(T.LISTEN, "org.mpris.MediaPlayer2.shelfphone", "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get", "(ss)", ("org.mpris.MediaPlayer2.Player", prop))


def music():
    stage("play")
    if not check("Now Playing: a player on the PC's bus", until(lambda: T.has("org.mpris.MediaPlayer2.shelfphone"), 10)):
        return
    time.sleep(1)
    m = player("Metadata")
    check("title and picture", m["xesam:title"].startswith("Track") and until(lambda: Path(str(player("Metadata").get("mpris:artUrl", ""))[7:]).is_file(), 5), m)
    for method, test in (("Pause", lambda: player("PlaybackStatus") == "Paused"), ("Play", lambda: player("PlaybackStatus") == "Playing"), ("Next", lambda: player("Metadata")["xesam:title"] != m["xesam:title"])):
        T.call(T.LISTEN, "org.mpris.MediaPlayer2.shelfphone", "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", method)
        check(f"{method} from the PC", until(test, 6))
    stage("stop")
    check("gone when it ends", until(lambda: not T.has("org.mpris.MediaPlayer2.shelfphone"), 6))


def pictures():
    shell("settings put system accelerometer_rotation 0")
    stage("test")
    s = window("screen")
    if not check("Android asks for the screen", share_screen(), words()):
        return
    tap("SHARE SCREEN", "Share screen", "Start")
    size, n, png = film(s, 5, "real-screen")
    check("the screen through the real service and decoder", size and size[1] > size[0] and n > 20 and png == 0, (size, n, png))
    for way in (1, 0, 1, 0, 1, 0):
        shell(f"settings put system user_rotation {way}")
        size, n, png = film(s, 3, "real-screen-turned" if way else "real-screen")
        check("turned" if way else "and back", size and (size[0] > size[1]) == bool(way) and n > 3, (size, n, png))
    say(s, "input.key", what="home")
    check("Home from the PC", until(lambda: "org.shelf.stage" not in shell("dumpsys activity activities | grep -m1 topResumed"), 6))
    s.close()
    check("the window closes, the phone stops", until(lambda: "ScreenService" not in shell(f"dumpsys activity services {e.ME}"), 8))
    home("PC")
    s = window("camera", "back")
    check("the app asks as well", until(lambda: find(f"{PC} wants to use this camera"), 8), words())
    shot("real-question")
    tap("Show")
    size, n, png = film(s, 6, "real-camera")
    check("the camera through the real service and decoder", size and n > 20 and png == 0, (size, n, png))
    s.close()
    check("and stops", until(lambda: "CameraService" not in shell(f"dumpsys activity services {e.ME}"), 8))
    for x in DOWN.iterdir():
        x.unlink()
    home("PC")
    P.Scan()
    tap("Scan")
    until(lambda: find("Take the page"), 10)
    time.sleep(2)
    tap("Take the page")
    until(lambda: find("Another page"), 20)
    tap("Send")
    got = until(lambda: [x for x in DOWN.iterdir() if x.suffix == ".pdf"], 20)
    check("a scan, without another question", got and re.search(r"Pages: +1", subprocess.run(["pdfinfo", str(got[0])], capture_output=True, text=True).stdout), list(DOWN.iterdir()))


def unpaired_midway():
    """Unpaired on the PC while the phone asks something: the question goes, and a late yes gives nothing away"""
    f = d / "late.txt"
    f.write_text("late")
    home()
    F.SendFiles([str(f)])
    until(lambda: find("Accept"), 12)
    P.Unpair()
    check("file: its question goes", until(lambda: find("Pair with your PC"), 10) and not find("Accept") and "late" not in shell("dumpsys notification | grep -A30 org.shelf.phone; ls /sdcard/Download/Shelf"), words())
    pair()
    turn_on(["Screen", "Camera"])
    until(lambda: "screen" in P.State()["can"], 8)
    s = window("screen")
    share_screen()
    P.Unpair()
    check("screen: the window ends", get(s) == {"t": "end", "why": "gone"})
    time.sleep(1.5)
    tap("SHARE SCREEN", "Share screen", "Start")           # Android's own question is still there
    time.sleep(2)
    check("screen: a late yes shows nothing", "ScreenService" not in shell(f"dumpsys activity services {e.ME}") and "org.shelf.phone" not in shell("dumpsys media_projection"), shell("dumpsys media_projection"))
    pair()
    turn_on(["Camera"])
    until(lambda: "camera" in P.State()["can"], 8)
    s = window("camera", "back")
    shell("cmd statusbar expand-notifications")
    until(lambda: find(f"{PC} wants to use this camera"), 8)
    P.Unpair()
    check("camera: the window ends", get(s) == {"t": "end", "why": "gone"})
    check("camera: its question goes", until(lambda: not find(f"{PC} wants to use this camera"), 8) and "CameraService" not in shell(f"dumpsys activity services {e.ME}"))
    shell("cmd statusbar collapse")


for x in (DOWN, d / "config/shelf"):
    x.mkdir(parents=True, exist_ok=True)
(d / "config/user-dirs.dirs").write_text(f'XDG_DOWNLOAD_DIR="{DOWN}"\n')
(d / "config/shelf/phone-on").touch()
e.OUT.mkdir(parents=True, exist_ok=True)
for apk in (e.APK, e.STAGE):
    said = e.adb("install", "-r", apk, t=300)
    if "UPDATE_INCOMPATIBLE" in said:
        e.adb("uninstall", e.ME)
        said = e.adb("install", apk, t=300)
    print(apk.name, said.splitlines()[-1])
log = open(e.OUT / "service.log", "w")
service = subprocess.Popen([T.LINK], env={**os.environ, "SHELF_PHONE_LISTEN": "127.0.0.1", "SHELF_PHONE_PORT": "47321"}, stdout=log, stderr=log)
try:
    check("the service is there", until(lambda: T.has("org.shelf.Phone1"), 10) and not P.State()["trouble"])
    shell("settings put global hide_error_dialogs 1; am broadcast -a android.intent.action.CLOSE_SYSTEM_DIALOGS")      # a slow emulator's "System UI isn't responding" would cover everything
    shell(f"pm grant org.shelf.stage android.permission.POST_NOTIFICATIONS; locksettings set-disabled true; settings put system user_rotation 0; cmd uimode night no; pm clear {e.ME}")
    PC = T.socket.gethostname()[:64]
    pair(first=True)
    if e.failures:
        raise SystemExit("not paired: nothing else can be tried")
    P.SetFeature("clipboard", True)
    turn_on(["Notifications", "Messages", "Calls", "Files", "Clipboard", "Web pages", "Now Playing", "Find this phone", "Screen", "Control from the PC", "Camera"])
    check("the service hears what the phone can do", until(lambda: {"sms.send", "files", "media", "screen.control", "camera", "scan"} <= set(P.State()["can"]), 8), P.State())
    shell("input swipe 540 900 540 1500 400")
    time.sleep(1)
    check("Focus says that this PC can't", find("Shelf on this PC can't do this yet"), words())
    shot("real-features")
    for case in (things, music, pictures, unpaired_midway):
        print("---", case.__name__, flush=True)
        try:
            case()
        except Exception as x:  # noqa: BLE001      one broken case must not hide the others
            check(f"{case.__name__} ran to its end", False, f"{type(x).__name__}: {x}")
        shell("cmd statusbar collapse")
    check("the app never fell over", "FATAL" not in shell("logcat -d -s AndroidRuntime:E"), shell("logcat -d -t 40 -s AndroidRuntime:E"))
    check("the service still runs", service.poll() is None)
finally:
    service.terminate()
    check("and ends cleanly", service.wait(10) == 0, service.returncode)
print(f"RESULT {'FAIL' if e.failures else 'ok'}: {e.checks - len(e.failures)} of {e.checks}" + "".join("\n  " + x for x in e.failures))
sys.exit(bool(e.failures))
