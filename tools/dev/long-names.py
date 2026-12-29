#!/usr/bin/env python3
"""Very long, Arabic and Hebrew names in Finder, the menu bar, notifications and Settings: no letters cut off without an ellipsis, none
over each other. tools/dev/uitree's TextTrouble() measures every text on screen; the captures are for the eye.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir> NETMOCK_LONG=1 NETMOCK_VPN=1
  SHELL_WRAP="python3 $PWD/tools/dev/long-names.py seed" SHOT_APP_EXITS=1 SHOT_APP_WAIT=400 \\
  SHOT_APP_CMD="python3 $PWD/tools/dev/long-names.py light" tools/dev/netmock/shots.sh build <out> light-run-names
LONGNAMES_FONT=<family>: with that font chosen in Settings > Appearance.
Other parts, named after the mode: textedit preview appstore activity, jarvis (SHELL_WRAP="... seed bash tools/dev/jarvis-wrap.sh") and lock
(the lock screen in its test mode; for a long user name bind a made-up /etc/passwd in bwrap)."""
import atexit
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
ARABIC = "\u062a\u0642\u0631\u064a\u0631 \u0627\u0644\u0645\u0648\u0633\u0645 \u0627\u0644\u0646\u0647\u0627\u0626\u064a \u0644\u0641\u0631\u064a\u0642 \u0627\u0644\u062c\u0631\u064a"
HEBREW = "\u05d3\u05d5\u05d7 \u05e1\u05d9\u05db\u05d5\u05dd \u05e2\u05d5\u05e0\u05ea \u05d4\u05e8\u05d9\u05e6\u05d4"
LONG = "Notes from the regional cross country championship and everything the coach said about hills, spikes, water and sleep before it"
NOSPACE = "Quarterly_Report_Final_Final_v27_reviewed_by_everyone_and_signed_by_nobody_2026-12-28_copy_of_the_copy"
os.environ.update(QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{os.environ['UIDRIVE_BUILD']}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""))
APPS = Path(os.environ["XDG_DATA_DIRS"].split(":")[0]) / "applications"

if MODE == "seed":      # before the shell starts, then on to it
    subprocess.run(["bash", str(HERE / "uitree/build.sh"), f"{os.environ['UIDRIVE_BUILD']}/uitree"], check=True, stdout=subprocess.DEVNULL)
    APPS.mkdir(parents=True, exist_ok=True)
    (APPS / "qml.desktop").write_text(f"[Desktop Entry]\nType=Application\nName={LONG[:70]}\nExec=/usr/lib/qt6/bin/qml\nIcon=org.shelf.textedit\n")
    (APPS / "org.example.arabic.desktop").write_text(f"[Desktop Entry]\nType=Application\nName={ARABIC}\nExec=true\nIcon=org.shelf.textedit\n")
    conf = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/shell.conf"
    conf.parent.mkdir(parents=True, exist_ok=True)
    with conf.open("a") as f:
        f.write(f"\n[NotificationApps]\nlong\\name={NOSPACE}\nlong\\style=alerts\narabic\\name=\"{ARABIC}\"\n")
        if os.environ.get("LONGNAMES_FONT_FILE"):   # one that isn't installed
            (home / ".fonts").mkdir(exist_ok=True)
            shutil.copy(os.environ["LONGNAMES_FONT_FILE"], home / ".fonts")
        if os.environ.get("LONGNAMES_FONT"):   # Settings > Appearance > Font
            f.write(f"\n[Appearance]\nfont={os.environ['LONGNAMES_FONT']}\n")
    os.execvp(sys.argv[2], sys.argv[2:])

sys.path.insert(0, str(HERE))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
CTRL, SHIFT, ALT = 29, 42, 56


def chord(key, *mods, settle=0.9):
    ui.pointer(*[v for m in mods for v in ("keydown", m)], "wait", 30, "key", key, "wait", 30, *[v for m in mods for v in ("keyup", m)])
    time.sleep(settle)


def start(*cmd, log):
    p = subprocess.Popen(list(map(str, cmd)), stdout=open(f"{ui.OUT}/{log}-{MODE}.log", "w"), stderr=subprocess.STDOUT)
    atexit.register(lambda: p.poll() is None and p.terminate())
    return p


def trouble(program, title="", but=()):
    r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree." + program.replace("-", "_"), "/UiTree", "org.shelf.UiTree", "TextTrouble"],
                       capture_output=True, text=True)
    if r.returncode:
        return ["uitree doesn't answer: " + r.stderr.strip()]
    return [t for t in json.loads(json.loads(r.stdout)["data"][0]) if title in t["window"] and not any(b in (t["text"], t.get("other")) for b in but)]


def look(what, program, title="", but=()):
    ui.capture(f"names-{what}-{MODE}")
    bad = trouble(program, title, but)
    ui.check(what, not bad, "; ".join(str(b) for b in bad[:6]) if bad else "")


def notify(app, summary, body, actions=()):
    acts = "[" + ", ".join(json.dumps(a, ensure_ascii=False) for a in actions) + "]"
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications", "--method",
                    "org.freedesktop.Notifications.Notify", app, "0", "org.shelf.textedit", summary, body, acts if actions else "@as []", "{}", "0"], check=True, stdout=subprocess.DEVNULL)


ui.hold_pointer()
names = home / "Documents" / "Names"
names.mkdir(parents=True)
for n in (LONG + ".txt", NOSPACE + ".txt", ARABIC + ".txt", HEBREW + " 2026.txt", ARABIC + " final v2 " + HEBREW + ".txt", "Plan.txt"):
    (names / n).write_text("x\n")
(names / LONG[:90]).mkdir()
(names / ARABIC).mkdir()
deep = names
for part in (LONG[:80], ARABIC, NOSPACE[:70], HEBREW, "The last one of them all, and it has a name as well"):
    deep = deep / part
deep.mkdir(parents=True)
(deep / (NOSPACE + ".txt")).write_text("x\n")

# ---- the measure itself: it has to find what is wrong on purpose
bad = home / "bad.qml"
bad.write_text("""import QtQuick
Window { visible: true; width: 300; height: 160; title: "bad"
    Text { y: 10; text: "this line runs out of the window on its right side and nobody says so" }
    Text { y: 40; width: 80; text: "three lines are needed for this, two are there"; wrapMode: Text.Wrap; maximumLineCount: 2 }
    Text { y: 100; text: "under" } Text { y: 100; x: 10; text: "over" }
    Text { y: 130; width: 80; elide: Text.ElideRight; text: "this one has its ellipsis" } }""")
p = start("/usr/lib/qt6/bin/qml", bad, log="bad")
ui.window("bad", 10)
time.sleep(1)
found = trouble("qml")
ui.check("the measure finds cut lines and texts over each other", sorted((t["kind"], t["text"][:5]) for t in found) == [("cut", "this "), ("cut", "three"), ("overlap", "under")], found)
p.terminate()
p.wait()

def leave(p):
    p.terminate()
    p.wait()


def appstore():
    """A catalogue whose apps have such names, summaries and developers; the demo backend, no network"""
    root = home / "appstream.xml"
    xml = (HERE.parents[1] / "apps/appstore/tests/fixtures/appstream.xml").read_text()
    for old, name, summary, by in (("Paint", LONG, LONG + " " + LONG, LONG[:90]), ("GNU Image Manipulation Program", ARABIC + " " + HEBREW, ARABIC * 3, HEBREW)):
        xml = re.sub(r"<name>%s</name>" % old, f"<name>{name}</name>", xml, count=1)
    for old, new in (("Draw &amp; paint pictures", LONG + " " + LONG), ("Example Developers", LONG + " Incorporated"), ("Faster brushes.", NOSPACE * 2)):
        xml = xml.replace(old, new)
    root.write_text(xml)
    os.environ["SHELF_APPSTORE_APPSTREAM"] = str(root)
    for page in ("discover", "category:Graphics", "updates", "search:notes", "app:org.example.Paint", "app:org.gimp.GIMP"):
        p = start("shelf-appstore", "--standalone", "--demo", "--offline", "--page", page, log="appstore")
        ui.window("org.shelf.appstore", 15)
        time.sleep(2.5)
        look("appstore-" + re.sub(r"\W+", "-", page), "shelf-appstore")
        leave(p)


def jarvis():
    """Needs jarvis-wrap.sh around the shell: the mock API"""
    def agent(method, *args):
        return subprocess.run(["gdbus", "call", "--session", "--dest", "org.shelf.Agent1", "--object-path", "/org/shelf/Agent1", "--method", "org.shelf.Agent1." + method, *args],
                              check=True, capture_output=True, text=True).stdout
    ids = []
    for question in (LONG, ARABIC + " " + HEBREW + "?", NOSPACE):
        ids.append(agent("Ask", "", question).split("'")[1])
        time.sleep(2.5)
        agent("RenameConversation", ids[-1], question)
    agent("PinConversation", ids[0], "true")
    for n, c in zip(("long", "rtl", "nospace"), ids):
        p = start("shelf-jarvis", "--open", c, log="jarvis")
        ui.window("org.shelf.jarvis", 15)
        time.sleep(3)
        look("jarvis-" + n, "shelf-jarvis")
        leave(p)


def textedit():
    for n, name in enumerate((LONG, NOSPACE, ARABIC + " " + HEBREW)):
        p = start("shelf-textedit", names / f"{name}.txt" if (names / f"{name}.txt").exists() else names / (ARABIC + ".txt"), log="textedit")
        ui.window("org.shelf.textedit", 15)
        time.sleep(1.5)
        look(f"textedit-{n}", "shelf-textedit")
        chord(33, CTRL)                    # Find
        look(f"textedit-{n}-find", "shelf-textedit")
        leave(p)
    p = start("shelf-textedit", *(names / f"{x}.txt" for x in (LONG, NOSPACE, ARABIC)), log="textedit-tabs")
    ui.window("org.shelf.textedit", 15)
    time.sleep(2)
    look("textedit-tabs", "shelf-textedit")
    p.kill()
    p.wait()


def preview():
    pics = home / "Pictures"
    pics.mkdir(exist_ok=True)
    for name, colour in ((LONG, "#c0392b"), (NOSPACE, "#2980b9"), (ARABIC, "#27ae60"), (HEBREW, "#8e44ad")):
        Image.new("RGB", (900, 600), colour).save(pics / f"{name}.png")
    for n, name in enumerate((LONG, NOSPACE, ARABIC)):
        p = start("shelf-preview", pics / f"{name}.png", log="preview")
        ui.window("org.shelf.preview", 15)
        time.sleep(1.5)
        look(f"preview-{n}", "shelf-preview")
        chord(23, CTRL, settle=1.2)        # the inspector
        look(f"preview-{n}-inspector", "shelf-preview")
        leave(p)
    broken = pics / (LONG + ".pdf")
    broken.write_bytes(b"not a PDF")
    p = start("shelf-preview", broken, log="preview-broken")
    time.sleep(3)
    look("preview-alert", "shelf-preview")
    p.kill()
    p.wait()
    p = start("shelf-preview", *(pics / f"{x}.png" for x in (LONG, NOSPACE, ARABIC, HEBREW)), log="preview-list")
    ui.window("org.shelf.preview", 15)
    time.sleep(2)
    look("preview-list", "shelf-preview")
    leave(p)


def activity():
    """Processes that are called so; the kernel keeps 15 bytes of a name, in the middle of a letter if need be"""
    long = []
    for name in (LONG[:80], ARABIC, HEBREW, NOSPACE):
        exe = home / name
        shutil.copy("/usr/bin/sleep", exe)
        long.append(start(exe, 300, log="sleep"))
    p = start("shelf-activity-monitor", log="activity")
    ui.window("org.shelf.activitymonitor", 15)
    time.sleep(3)
    look("activity", "shelf-activity-monitor")
    chord(33, CTRL)                        # the search field
    ui.type_text("notes")
    time.sleep(2.5)
    look("activity-found", "shelf-activity-monitor")
    chord(30, CTRL)
    ui.type_text("sleep")                  # nothing is called so: the names are the files'
    time.sleep(2.5)
    ui.capture(f"names-activity-none-{MODE}")
    chord(30, CTRL)
    ui.key(ui.BACKSPACE)
    ui.click(*[a + b for a, b in zip(ui.window("org.shelf.activitymonitor")[:2], (90, 38 + 20))], 1.5)   # by name, twice: Arabic last, so first
    ui.click(*[a + b for a, b in zip(ui.window("org.shelf.activitymonitor")[:2], (90, 38 + 20))], 2.5)
    look("activity-rtl", "shelf-activity-monitor")
    g = ui.window("org.shelf.activitymonitor")
    ui.click(g[0] + 200, g[1] + 120)
    chord(23, CTRL, settle=2)              # Get Info
    look("activity-info", "shelf-activity-monitor")
    leave(p)
    for q in long:
        leave(q)


def lock():
    """The real lock screen in its test mode, a window of the nested session: nothing is locked, no password is ever typed or sent"""
    run = Path(os.environ["XDG_RUNTIME_DIR"]) / "shelf-lock"
    prefix = next(d for d in os.environ["XDG_DATA_DIRS"].split(":") if d.endswith("/prefix/share"))
    fake = subprocess.Popen([sys.executable, "-c", re.search(r'FAKE = """(.*?)"""', (HERE / "lock-feed.py").read_text(), re.S)[1]])
    atexit.register(fake.kill)
    for n, (title, artist, who, message) in enumerate(((LONG, LONG, LONG[:80], LONG + " " + LONG), (ARABIC * 3, HEBREW * 2, ARABIC, ARABIC + " " + HEBREW), (NOSPACE * 2, NOSPACE, NOSPACE[:60], NOSPACE * 2))):
        conf = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/shell.conf"
        text = re.sub(r"\n\[LockScreen\][^\[]*", "\n", conf.read_text())
        new = conf.with_suffix(".new")
        new.write_text(text + f'\n[LockScreen]\nmessageEnabled=true\nmessage="{message}"\n')
        new.rename(conf)
        player = subprocess.Popen([sys.executable, str(HERE.parents[1] / "shell/tests/fake-mpris.py"), "--name", "firefox.instance_1_12", "--identity", "Mozilla zen", "--profile",
                                   "/x/shelf-music", "--zen-trackid", "--track", f"{title}|{artist}|Album"], stdin=subprocess.PIPE)
        atexit.register(player.kill)
        time.sleep(2.5)
        fake.send_signal(signal.SIGUSR1)
        time.sleep(0.8)
        ui.check("the shell writes the feed", (run / "feed.ini").exists())
        notify(who, title, artist + " " + title)
        greeter = subprocess.Popen(["/usr/lib/kscreenlocker_greet", "--testing", "--shell", "org.shelf.lockscreen"], stdout=open(f"{ui.OUT}/greeter-{MODE}.log", "w"), stderr=subprocess.STDOUT,
                                   env=os.environ | {"XDG_DATA_DIRS": prefix + ":" + os.environ["XDG_DATA_DIRS"], "QT_QUICK_BACKEND": "software", "KSCREENLOCKER_USER": ""})
        time.sleep(5)
        ui.check("the lock screen runs in its test mode", greeter.poll() is None)
        look(f"lock-{n}", "kscreenlocker_greet")
        ui.move(700, 300)                  # the pointer brings the name and the password field
        ui.move(720, 320, 1.5)
        look(f"lock-{n}-field", "kscreenlocker_greet")
        greeter.kill()
        greeter.wait()
        player.kill()
        fake.send_signal(signal.SIGUSR2)
        time.sleep(0.5)
        subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications", "--method",
                        "org.freedesktop.Notifications.CloseNotification", str(n + 1)], stdout=subprocess.DEVNULL)


if len(sys.argv) > 2:
    for part in sys.argv[2:]:
        {"appstore": appstore, "jarvis": jarvis, "textedit": textedit, "preview": preview, "activity": activity, "lock": lock}[part]()
    ui.finish()
    sys.exit()

# ---- Finder
finder = start("shelf-finder", names, log="finder")
ui.window("org.shelf.finder", 20)
time.sleep(2)
chord(25, CTRL, ALT)                       # the path bar
chord(53, CTRL)                            # the status bar
for key, view in ((2, "icons"), (3, "list"), (4, "columns"), (5, "gallery")):
    chord(key, CTRL, settle=1.5)
    look(f"finder-{view}", "shelf-finder")
chord(3, CTRL)
ui.type_text("quarter")
chord(23, CTRL, settle=1.5)                # Get Info
look("finder-info", "shelf-finder")
chord(17, CTRL)
chord(34, CTRL, SHIFT)                     # Go to Folder
ui.type_text("not")
look("finder-goto", "shelf-finder")
ui.key(ui.ESC)
finder.terminate()
finder.wait()
finder = start("shelf-finder", deep, log="finder-deep")
ui.window("org.shelf.finder", 20)
time.sleep(2)
look("finder-deep", "shelf-finder")
chord(4, CTRL, settle=1.5)
look("finder-deep-columns", "shelf-finder")
finder.terminate()
finder.wait()

# ---- menu bar and menus: an app with a long name, windows with long titles
win = home / "win.qml"
win.write_text("import QtQuick\nWindow { visible: true; width: 420; height: 200; x: 300; y: 300; title: %s }" % json.dumps(LONG + " " + LONG, ensure_ascii=False))
rtl = home / "rtl.qml"
rtl.write_text("import QtQuick\nWindow { visible: true; width: 420; height: 200; title: %s }" % json.dumps(ARABIC + " " + HEBREW, ensure_ascii=False))
one, two = start("/usr/lib/qt6/bin/qml", win, log="win"), start("/usr/lib/qt6/bin/qml", rtl, log="rtl")
ui.window(LONG[:20], 10)
time.sleep(2)
look("menubar", "shelf-shell")
ui.shell("OpenMenu", "app")
time.sleep(1.2)
look("menu-app", "shelf-shell")
ui.shell("CloseAll")
ui.shell("DockMenu", "qml")
time.sleep(1.2)
look("menu-dock", "shelf-shell")
ui.shell("CloseAll")
ui.shell("ShowSpotlight", "notes")
time.sleep(1.5)
ui.capture(f"names-spotlight-{MODE}")
ui.shell("CloseAll")
one.terminate()
two.terminate()

# ---- notifications
notify(LONG[:70], LONG, LONG + " " + LONG, ("reply-later", "Remind me again tomorrow in the morning before practice", "archive", "Move it to the archive of the season"))
time.sleep(1.5)
ui.move(1440 - 180, 28 + 60, 0.8)          # the pointer on the banner shows its buttons
look("banner-long", "shelf-shell")
notify(ARABIC, ARABIC, HEBREW + " " + ARABIC + " " + HEBREW)
time.sleep(1.5)
look("banner-rtl", "shelf-shell")
notify(NOSPACE, NOSPACE, NOSPACE * 2)
time.sleep(1)
ui.move(600, 500)
ui.shell("ToggleNotificationCenter")
time.sleep(1.8)
look("notification-center", "shelf-shell")
ui.shell("CloseAll")

# ---- Settings
TMP = os.environ["NETMOCK_TMP"]
start(sys.executable, HERE / "netmock/mock-accounts.py", "--ready", f"{TMP}/a.ready", "--homes", f"{TMP}/homes", log="mock-accounts")
ui.wait_for(lambda: os.path.exists(f"{TMP}/a.ready"), 10)
for pane in ("users", "wifi", "network/vpn", "notifications", "notifications/app/long", "general/about", "sound", "appearance", "desktop-dock", "general/login-items", "keyboard", "displays"):
    s = start("shelf-settings", "--pane", pane, log="settings-" + pane.replace("/", "-"))
    ui.window("org.shelf.settings", 15)
    time.sleep(2)
    look("settings-" + pane.replace("/", "-"), "shelf-settings", but=("Search",))   # the sidebar scrolls behind its search field
    s.terminate()
    s.wait()
ui.finish()
