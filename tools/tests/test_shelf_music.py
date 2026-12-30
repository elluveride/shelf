"""Tests for tools/shelf-music (the Music app's launcher) and session/music (what it puts into the app's Zen profile).

Run: python3 -m unittest discover -s tools/tests
Every test has a home of its own, a fake `flatpak`, `gdbus` and Zen, and a fake addons.mozilla.org: nothing here reaches
the network, a real Zen or the running desktop.
"""
import configparser
import contextlib
import hashlib
import importlib.machinery
import importlib.util
import io
import json
import os
import re
import shutil
import sqlite3
import stat
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.error
import zipfile
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent.parent
REPO = TOOLS.parent
SRC = REPO / "session" / "music"
ZEN = "app.zen_browser.zen"

# `flatpak info` answers with $FAKE_ZEN; `flatpak run` is Zen: the first one locks the profile and stays until "quit",
# one started on a locked profile hands its command over and ends, as the real one does.
FAKE_FLATPAK = r'''
import fcntl, json, os, sys, time
log = os.environ["FAKE_LOG"]
with open(log, "a") as f: f.write(json.dumps(["flatpak", *sys.argv[1:]]) + "\n")
if sys.argv[1] == "info": sys.exit(0 if os.environ.get("FAKE_ZEN" if "zen" in sys.argv[2] else "FAKE_SPOTIFY", "1") == "1" else 1)
if sys.argv[2] == "com.spotify.Client": sys.exit()
if os.environ.get("FAKE_CRASH"): sys.exit(3)
args = sys.argv[sys.argv.index("-c") + 2:]
profile, rest = args[0], args[1:]
lock = open(profile + "/.parentlock", "a+b")
try: fcntl.lockf(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
except OSError:
    if rest == ["--shelf-music", "quit"]: open(profile + "/quit", "w").close()
    sys.exit(0)
end = time.time() + 20
while time.time() < end and not os.path.exists(profile + "/quit"): time.sleep(0.02)
'''
FAKE_GDBUS = r'''
import json, os, sys
with open(os.environ["FAKE_LOG"], "a") as f: f.write(json.dumps(["gdbus", *sys.argv[1:]]) + "\n")
if "org.freedesktop.DBus.NameHasOwner" in sys.argv:   # the name is there while a fake Zen holds the lock
    import base64, fcntl
    if os.environ.get("FAKE_DEAF"): print("(false,)"); sys.exit()
    if "spotify" in sys.argv[-1]: print("(true,)" if os.environ.get("FAKE_PLAYER") else "(false,)"); sys.exit()
    profile = base64.b64decode(sys.argv[-1].split(".")[-1].replace("_", "=")).decode()
    try:
        with open(profile + "/.parentlock", "r+b") as f: fcntl.lockf(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        print("(false,)")
    except FileNotFoundError: print("(false,)")
    except OSError: print("(true,)")
if "org.shelf.Shell.ActivateApp" in sys.argv:   # no shell unless a test says so
    if not os.environ.get("FAKE_SHELL"): sys.exit(1)
    print("(true,)" if sys.argv[-1] == os.environ["FAKE_SHELL"] else "(false,)")
if "org.kde.kwin.Scripting.loadScript" in sys.argv:
    with open(os.environ["FAKE_LOG"] + ".js", "w") as f: f.write(open(sys.argv[-2]).read())
    if os.environ.get("FAKE_NO_KWIN"): sys.exit(1)
    print(os.environ.get("FAKE_SCRIPT_ID", "(7,)"))
'''


def load():
    loader = importlib.machinery.SourceFileLoader("shelf_music", str(TOOLS / "shelf-music"))
    spec = importlib.util.spec_from_loader("shelf_music", loader)
    mod = importlib.util.module_from_spec(spec)
    dont, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        loader.exec_module(mod)
    finally:
        sys.dont_write_bytecode = dont
    return mod


class FakeAddons:
    """addons.mozilla.org: the API's answer and the file."""

    def __init__(self, **changes):
        self.xpi = b"PK better lyrics"
        self.api = {"guid": "betterlyrics@boidu.dev", "current_version": {"version": "3.0.2", "file": {
            "url": "https://addons.mozilla.org/firefox/downloads/file/1/better_lyrics-3.0.2.xpi",
            "hash": "sha256:" + hashlib.sha256(self.xpi).hexdigest()}}}
        self.api["current_version"]["file"].update({k: v for k, v in changes.items() if k in ("url", "hash")})
        self.api.update({k: v for k, v in changes.items() if k == "guid"})
        self.asked = []

    def __call__(self, req, timeout=None):
        assert timeout, "a request without a timeout can hang the start"
        self.asked.append(req.full_url)
        return io.BytesIO(json.dumps(self.api).encode() if "/api/" in req.full_url else self.xpi)


def offline(req, timeout=None):
    raise urllib.error.URLError("no internet")


class Case(unittest.TestCase):
    def setUp(self):
        td = tempfile.TemporaryDirectory()
        self.addCleanup(td.cleanup)
        self.home = Path(td.name)
        self.bin = self.home / "bin"
        self.bin.mkdir()
        self.log = self.home / "log"
        self.fake("flatpak", FAKE_FLATPAK)
        self.fake("gdbus", FAKE_GDBUS)
        env = {"HOME": str(self.home), "PATH": str(self.bin), "FAKE_LOG": str(self.log), "TMPDIR": str(self.home)}
        p = mock.patch.dict(os.environ, env, clear=True)
        p.start()
        self.addCleanup(p.stop)
        self.m = load()
        self.net = FakeAddons()
        self.profile = self.home / ".var/app" / ZEN / "shelf-music"
        self.addCleanup(self.stop_zen)

    def fake(self, name, code):
        f = self.bin / name
        f.write_text(f"#!{sys.executable}\n{code}")
        f.chmod(0o755)

    def stop_zen(self):
        if self.profile.is_dir():
            (self.profile / "quit").touch()
            self.m.wait_for(lambda: not self.m.running(self.profile), 5)

    def run_main(self, *argv, net=None):
        err = io.StringIO()
        with mock.patch.object(self.m.urllib.request, "urlopen", net or self.net), contextlib.redirect_stderr(err):
            rc = self.m.main(list(argv))
        return rc, err.getvalue()

    def calls(self, prog=None):
        rows = [json.loads(l) for l in self.log.read_text().splitlines()] if self.log.exists() else []
        return [r for r in rows if prog is None or r[0] == prog]

    def starts(self):
        return [r for r in self.calls("flatpak") if r[1] == "run"]


class Start(Case):
    def test_opens_zen_with_its_own_profile_and_window_id(self):
        rc, _ = self.run_main()
        self.assertEqual(rc, 0)
        (run,) = self.starts()
        self.assertEqual(run[-1], str(self.profile))   # and no web address: that opens Zen's "Little Zen" window
        script = run[run.index("-c") + 1]
        # KWin gives a sandboxed app only ids that begin with its own
        self.assertIn(f"MOZ_DESKTOP_FILE_NAME={ZEN}.org.shelf.music", script)
        self.assertIn('TMPDIR="$XDG_CACHE_HOME/tmp"', script)
        self.assertIn('XDG_DATA_HOME="$0/data"', script)        # album art: not in one folder with the normal Zen's
        self.assertIn('--profile "$0"', script)
        self.assertNotIn("--no-remote", script)                 # a second start couldn't reach the first
        self.assertTrue(self.m.running(self.profile))

    def test_never_touches_the_normal_profiles(self):
        normal = self.home / ".var/app" / ZEN / ".zen/abc.Default"
        normal.mkdir(parents=True)
        (normal / "cookies.sqlite").write_text("his")
        self.run_main()
        self.assertEqual([p.name for p in normal.iterdir()], ["cookies.sqlite"])
        self.assertEqual((normal / "cookies.sqlite").read_text(), "his")
        self.assertEqual(stat.S_IMODE(self.profile.stat().st_mode) & 0o077, 0)

    def test_second_start_raises_the_window(self):
        self.run_main()
        rc, _ = self.run_main()
        self.assertEqual(rc, 0)
        self.assertEqual(len(self.starts()), 1)
        js = Path(str(self.log) + ".js").read_text()
        self.assertIn("workspace.activeWindow = w", js)
        self.assertIn("w.minimized = false", js)
        self.assertIn(f'"{ZEN}.org.shelf.music"', js)

    def test_the_shell_brings_a_closed_window_back(self):
        """KWin alone would pour it out of the Dock, where a closed window has no tile."""
        self.run_main()
        for app in (f"{ZEN}.org.shelf.music", "org.shelf.music"):
            os.environ["FAKE_SHELL"] = app
            self.assertEqual(self.run_main()[0], 0)
        self.assertFalse(Path(str(self.log) + ".js").exists())
        self.assertEqual(len(self.starts()), 1)
        os.environ["FAKE_SHELL"] = "none"   # a shell that knows no window of it
        self.assertEqual(self.run_main()[0], 0)
        self.assertTrue(Path(str(self.log) + ".js").exists())

    def test_the_companion_learns_how_cmd_and_an_arrow_arrive(self):
        (self.home / "keyd").touch()
        for there in (True, False):
            with mock.patch.object(self.m, "KEYD", str(self.home / ("keyd" if there else "none"))):
                self.run_main()
            self.assertEqual("--env=SHELF_MUSIC_CMD_ARROWS=1" in self.starts()[-1], there)
            self.stop_zen()
            (self.profile / "quit").unlink()

    def test_without_kwin_the_running_app_is_asked(self):
        self.run_main()
        os.environ["FAKE_NO_KWIN"] = "1"
        self.assertEqual(self.run_main()[0], 0)
        self.assertEqual(self.starts()[-1][-2:], ["--shelf-music", "show"])

    def test_a_script_kwin_refuses_is_not_script_one(self):
        self.run_main()
        os.environ["FAKE_SCRIPT_ID"] = "(-1,)"
        self.run_main()
        self.assertFalse([c for c in self.calls("gdbus") if "/Scripting/Script1" in c])
        self.assertEqual(self.starts()[-1][-2:], ["--shelf-music", "show"])

    def test_a_linked_home_or_profile(self):
        """Zen names itself on the bus after the real path."""
        real = self.home / "disk/music"
        real.mkdir(parents=True)
        self.profile.parent.mkdir(parents=True)
        self.profile.symlink_to(real)
        self.assertEqual(self.run_main()[0], 0)
        self.assertEqual(self.starts()[0][-1], str(real.resolve()))
        self.assertEqual(self.run_main("--lyrics")[0], 0)

    def test_a_link_to_nowhere_is_told(self):
        self.profile.parent.mkdir(parents=True)
        self.profile.symlink_to(self.home / "gone")
        (self.home / "gone").write_text("a file")
        self.assertEqual(self.run_main()[0], 1)
        self.assertTrue(any("Music couldn’t open" in c for c in self.calls("gdbus")))

    def test_a_full_disk(self):
        def full(*a, **k):
            raise OSError(28, "No space left on device")
        with mock.patch.object(self.m, "write", full):
            self.assertEqual(self.run_main()[0], 1)   # nothing to start with yet: said, not a silent end
            self.assertTrue(any("No space left" in str(c) for c in self.calls("gdbus")))
            self.assertEqual(self.starts(), [])
        self.assertEqual(self.run_main()[0], 0)
        self.stop_zen()
        (self.profile / "quit").unlink()
        with mock.patch.object(self.m, "write", full):
            self.assertEqual(self.run_main()[0], 0)   # the files of the last start are there
        self.assertEqual(len(self.starts()), 2)

    def test_a_zen_that_hangs_without_a_window_is_told(self):
        self.run_main()
        os.environ["FAKE_DEAF"] = "1"
        with mock.patch.multiple(self.m, REACH_TIMEOUT=0.2, QUIT_TIMEOUT=0.2, LINGER=0.1):
            self.assertEqual(self.run_main()[0], 1)
        self.assertTrue(any("Music isn’t responding" in c for c in self.calls("gdbus")))

    def test_two_quick_starts_make_one_app(self):
        os.environ["SHELF_MUSIC_DIR"] = str(SRC)
        (self.profile / "extensions").mkdir(parents=True)
        (self.profile / "extensions/betterlyrics@boidu.dev.xpi").write_bytes(b"x")   # so nobody asks the network
        procs = [subprocess.Popen([sys.executable, str(TOOLS / "shelf-music")], stderr=subprocess.DEVNULL) for _ in range(3)]
        self.assertEqual([p.wait(30) for p in procs], [0, 0, 0])
        self.assertEqual(len(self.starts()), 1)

    def test_commands(self):
        self.run_main("--lyrics")   # not running yet: opens, and the companion finds the command in the environment
        self.assertIn("--env=SHELF_MUSIC_OPEN=lyrics", self.starts()[0])
        self.run_main("--lyrics")
        self.assertEqual(self.starts()[-1][-2:], ["--shelf-music", "lyrics"])
        self.run_main("--home")
        self.assertEqual(self.starts()[-1][-2:], ["--shelf-music", "home"])
        self.assertEqual(self.run_main("--quit")[0], 0)
        self.assertFalse(self.m.running(self.profile))
        n = len(self.starts())
        self.assertEqual(self.run_main("--quit")[0], 0)   # nothing to quit: starts nothing
        self.assertEqual(len(self.starts()), n)

    def test_a_zen_that_does_not_answer(self):
        self.run_main()
        os.environ["FAKE_DEAF"] = "1"
        n = len(self.starts())
        with mock.patch.object(self.m, "REACH_TIMEOUT", 0.2), mock.patch.object(self.m, "QUIT_TIMEOUT", 0.2):
            self.assertEqual(self.run_main("--lyrics")[0], 1)
            self.assertTrue(any("Music isn’t responding" in c for c in self.calls("gdbus")))
            self.run_main("--quit")   # closes the window instead
        self.assertIn("w.closeWindow()", Path(str(self.log) + ".js").read_text())
        self.assertEqual(len(self.starts()), n)   # no second Zen, which would show an alert of its own

    def test_a_start_right_after_quitting_waits_for_the_old_one(self):
        answers = iter([True, True, False])
        self.profile.mkdir(parents=True)
        with mock.patch.object(self.m, "reachable", lambda p: next(answers)):
            self.assertEqual(self.run_main()[0], 0)
        self.assertRaises(StopIteration, next, answers)

    def test_a_click_while_it_quits_opens_it_again(self):
        self.run_main()
        def quits(action, ids=()):
            self.stop_zen()
            (self.profile / "quit").unlink()
            return True
        with mock.patch.object(self.m, "windows", quits):
            self.assertEqual(self.run_main()[0], 0)
        self.assertEqual(len(self.starts()), 2)
        self.assertTrue(self.m.running(self.profile))

    def test_message_without_zen(self):
        os.environ["FAKE_ZEN"] = "0"
        rc, _ = self.run_main()
        self.assertEqual(rc, 1)
        (note,) = [c for c in self.calls("gdbus") if "org.freedesktop.Notifications.Notify" in c]
        self.assertIn("Music needs Zen Browser", note)
        self.assertEqual(self.starts(), [])
        self.assertFalse(self.profile.exists())

    def test_message_when_zen_stops_at_once(self):
        os.environ["FAKE_CRASH"] = "1"
        rc, _ = self.run_main()
        self.assertEqual(rc, 1)
        self.assertTrue(any("Music couldn’t open" in c for c in self.calls("gdbus")))

    def test_native_zen(self):
        os.environ["FAKE_ZEN"] = "0"
        self.fake("zen-browser", "")
        zen = self.m.find_zen()
        self.assertEqual(zen.profile, self.home / ".local/share/shelf/music")
        self.assertEqual(zen.command()[:3], [str(self.bin / "zen-browser"), "--name", "org.shelf.music"])

    def test_leftover_lock_file_is_not_a_running_zen(self):
        self.profile.mkdir(parents=True)
        (self.profile / ".parentlock").touch()
        self.assertFalse(self.m.running(self.profile))


class Service(Case):
    """[Music] service in shell.conf decides what Music is."""

    def choose(self, line):
        conf = self.home / ".config/shelf/shell.conf"
        conf.parent.mkdir(parents=True, exist_ok=True)
        conf.write_text(f"[Dock]\nservice=none\n\n[Music]\nsongBanners=true\n{line}\n")

    def soon(self, prog):
        self.m.wait_for(lambda: self.calls(prog), 5)
        return self.calls(prog)

    def test_which(self):
        self.assertEqual(self.m.service(), "youtube")   # who had Shelf before has no key
        for line, want in (("", "youtube"), ("service=ask", "youtube"), ("service=nonsense", "youtube"), ("service=youtube", "youtube"),
                           ("service=spotify", "spotify"), ('service = "apple"', "apple"), ("service=none", "none")):
            self.choose(line)
            self.assertEqual(self.m.service(), want, line)

    def test_spotify_is_only_started(self):
        self.choose("service=spotify")
        self.run_main()
        self.m.wait_for(lambda: ["flatpak", "run", "com.spotify.Client"] in self.calls("flatpak"), 5)
        self.assertEqual([c[1:] for c in self.calls("flatpak")], [["info", "com.spotify.Client"], ["run", "com.spotify.Client"]])
        self.assertEqual(self.net.asked, [])          # no lyrics
        self.assertFalse((self.home / ".var").exists())   # nothing is written for it

    def test_spotify_that_was_there_already(self):
        self.choose("service=spotify")
        os.environ["FAKE_SPOTIFY"] = "0"
        self.fake("spotify-launcher", 'import json, os, sys\nopen(os.environ["FAKE_LOG"], "a").write(json.dumps(["spotify-launcher", *sys.argv[1:]]) + "\\n")')
        self.run_main()
        self.assertEqual(self.soon("spotify-launcher"), [["spotify-launcher"]])

    def test_spotify_is_not_started_twice(self):
        self.choose("service=spotify")
        os.environ["FAKE_PLAYER"] = "1"
        self.run_main()
        self.assertEqual(self.calls("flatpak"), [])
        self.assertTrue(any("org.mpris.MediaPlayer2.Raise" in c for c in self.calls("gdbus")))
        os.environ["FAKE_SHELL"] = "spotify"
        self.run_main()
        self.assertEqual(self.calls("flatpak"), [])

    def test_spotify_missing(self):
        self.choose("service=spotify")
        os.environ["FAKE_SPOTIFY"] = "0"
        self.fake("shelf-settings", 'import json, os, sys\nopen(os.environ["FAKE_LOG"], "a").write(json.dumps(["shelf-settings", *sys.argv[1:]]) + "\\n")')
        self.run_main()
        self.assertEqual(self.soon("shelf-settings"), [["shelf-settings", "--pane", "desktop-dock"]])
        self.assertIn("Spotify isn’t installed", str(self.calls("gdbus")))

    def test_none(self):
        self.choose("service=none")
        self.run_main()
        self.run_main("--quit")
        self.assertEqual(self.calls("flatpak"), [])

    def test_apple_has_a_profile_and_window_of_its_own(self):
        self.choose("service=apple")
        self.profile = self.home / ".var/app" / ZEN / "shelf-music-apple"
        self.run_main()
        run = next(c for c in self.calls("flatpak") if c[1] == "run")
        self.assertIn(str(self.profile), run)
        self.assertIn(f"--name {ZEN}.org.shelf.applemusic ", run[run.index("-c") + 1])
        self.assertFalse((self.home / ".var/app" / ZEN / "shelf-music").exists())   # YouTube Music's stays as it is
        self.assertEqual(self.net.asked, [])   # Better Lyrics is YouTube Music's

    def test_apple_profile(self):
        self.profile = self.home / "p"
        self.m.prepare(self.profile, SRC, True)
        js = (self.profile / "user.js").read_text()
        for pref in ('"shelf.music.service", "apple"', '"browser.startup.homepage", "https://music.apple.com/"', '"media.eme.enabled", true'):
            self.assertIn(pref, js)
        self.assertLess(js.index("https://music.youtube.com/"), js.index("https://music.apple.com/"))   # the last one counts
        sheets = self.profile / "chrome/shelf-music"
        self.assertEqual((sheets / "userContent.css").read_bytes(), (SRC / "apple/userContent.css").read_bytes())
        self.assertIn("shelf-music/appleChrome.css", (self.profile / "chrome/userChrome.css").read_text())
        self.assertTrue((sheets / "userChrome.css").is_file() and (sheets / "shelf-zen.css").is_file())
        with zipfile.ZipFile(self.profile / "extensions/music@shelf.invalid.xpi") as z:
            self.assertEqual(sorted(z.namelist()), sorted(f.name for f in (SRC / "companion").iterdir()))
            manifest = z.read("manifest.json").decode()
            self.assertEqual(z.read("api.js"), (SRC / "companion/api.js").read_bytes())
        self.assertNotIn("youtube", manifest)

    def test_youtube_profile_has_nothing_of_apple(self):
        self.m.prepare(self.home / "p", SRC)
        for f in (self.home / "p").rglob("*"):
            self.assertFalse(f.name.startswith("apple"), f)
        self.assertNotIn("shelf.music.service", (self.home / "p/user.js").read_text())


class Lyrics(Case):
    @property
    def xpi(self):
        return self.profile / "extensions/betterlyrics@boidu.dev.xpi"

    def test_first_start_installs_it(self):
        self.run_main()
        self.assertEqual(self.xpi.read_bytes(), self.net.xpi)
        self.assertEqual(json.loads((self.profile / "shelf-music.json").read_text())["betterLyrics"], "3.0.2")

    def test_zen_updates_it_afterwards(self):
        self.run_main()
        self.stop_zen()
        (self.profile / "quit").unlink()
        self.xpi.write_bytes(b"newer, from Zen's own update")
        asked = len(self.net.asked)
        self.run_main()
        self.assertEqual(self.xpi.read_bytes(), b"newer, from Zen's own update")
        self.assertEqual(len(self.net.asked), asked)

    def test_removed_stays_removed(self):
        self.run_main()
        self.stop_zen()
        (self.profile / "quit").unlink()
        self.xpi.unlink()
        self.run_main()
        self.assertFalse(self.xpi.exists())

    def test_without_internet_music_opens_and_the_next_start_tries_again(self):
        rc, err = self.run_main(net=offline)
        self.assertEqual(rc, 0)
        self.assertIn("next start tries again", err)
        self.assertEqual(len(self.starts()), 1)
        self.assertFalse(self.xpi.exists())
        self.stop_zen()
        (self.profile / "quit").unlink()
        self.run_main()
        self.assertTrue(self.xpi.exists())

    def test_a_dead_network_does_not_hold_up_the_start(self):
        def dead(req, timeout=None):
            time.sleep(2)
            raise urllib.error.URLError("timed out")
        opened = []
        real = self.m.Zen.command
        def command(zen, *a, **k):
            opened.append(time.monotonic())
            return real(zen, *a, **k)
        self.profile.mkdir(parents=True)
        (self.profile / "zen.log").touch()   # not the first start
        with mock.patch.object(self.m, "LYRICS_WAIT_AGAIN", 0.2), mock.patch.object(self.m.Zen, "command", command):
            t = time.monotonic()
            self.assertEqual(self.run_main(net=dead)[0], 0)
        self.assertLess(opened[0] - t, 1.5)

    def test_a_slow_download_is_there_for_the_next_start(self):
        def slow(req, timeout=None):
            time.sleep(0.4)
            return self.net(req, timeout)
        with mock.patch.object(self.m, "LYRICS_WAIT", 0.1):
            self.run_main(net=slow)
        self.assertEqual(self.xpi.read_bytes(), self.net.xpi)

    def test_a_download_that_trickles_ends(self):
        class Trickle(io.BytesIO):
            def read1(self, n=-1):
                time.sleep(0.05)
                return b"x"
        with mock.patch.object(self.m.urllib.request, "urlopen", lambda *a, **k: Trickle()):
            t = time.monotonic()
            self.assertRaises(OSError, self.m.fetch, "https://addons.mozilla.org/", 10 ** 6, time.monotonic() + 0.3)
            self.assertLess(time.monotonic() - t, 2)

    def test_refuses_what_it_cannot_trust(self):
        for name, net in {"wrong hash": FakeAddons(hash="sha256:" + "0" * 64), "no hash": FakeAddons(hash=""),
                          "weak hash": FakeAddons(hash="md5:abc"), "other host": FakeAddons(url="https://example.com/x.xpi"),
                          "look-alike host": FakeAddons(url="https://addons.mozilla.org.example.com/x.xpi"),
                          "other add-on": FakeAddons(guid="someone@else")}.items():
            with self.subTest(name), mock.patch.object(self.m.urllib.request, "urlopen", net), \
                    contextlib.redirect_stderr(io.StringIO()):
                self.profile.mkdir(parents=True, exist_ok=True)
                self.assertFalse(self.m.install_lyrics(self.profile))
                self.assertFalse(self.xpi.exists())
                self.assertFalse((self.profile / "shelf-music.json").exists())


class LyricsTheme(Case):
    """Shelf's lyrics theme is there at the very first start, and his own is never replaced."""

    def stored(self):
        with contextlib.closing(sqlite3.connect(self.profile / "storage-sync-v2.sqlite")) as db:
            return json.loads(db.execute("SELECT data FROM storage_sync_data WHERE ext_id = 'betterlyrics@boidu.dev'").fetchone()[0])

    def again(self):
        self.stop_zen()
        (self.profile / "quit").unlink()
        self.run_main()

    def test_first_start(self):
        self.run_main()
        self.assertEqual(self.stored()["customCSS"], (SRC / "lyrics-theme.css").read_text(encoding="utf-8"))

    def test_his_theme_stays(self):
        self.run_main()
        with contextlib.closing(sqlite3.connect(self.profile / "storage-sync-v2.sqlite")) as db, db:
            db.execute("UPDATE storage_sync_data SET data = ?", (json.dumps({"customCSS": "his"}),))
        self.again()
        self.assertEqual(self.stored(), {"customCSS": "his"})

    def test_a_profile_that_was_used_gets_none(self):
        self.profile.mkdir(parents=True)
        (self.profile / "prefs.js").write_text("")
        self.run_main()
        self.assertFalse((self.profile / "storage-sync-v2.sqlite").exists())

    def test_music_opens_when_it_fails(self):
        src = self.home / "music"
        shutil.copytree(SRC, src)
        (src / "first-theme.py").write_text("raise SystemExit('broken')")
        with mock.patch.dict(os.environ, SHELF_MUSIC_DIR=str(src)):
            rc, err = self.run_main()
        self.assertEqual((rc, len(self.starts())), (0, 1))
        self.assertIn("no lyrics theme: broken", err)


class Profile(Case):
    def prepare(self, src=SRC):
        self.m.prepare(self.profile, src)

    def test_his_own_changes_stay(self):
        chrome = self.profile / "chrome"
        chrome.mkdir(parents=True)
        (self.profile / "user.js").write_text('user_pref("his.own", 1);\n')
        (chrome / "userChrome.css").write_text('@charset "utf-8";\n#his { color: red; }\n')
        self.prepare()
        with open(self.profile / "user.js", "a") as f:
            f.write('user_pref("his.later", 2);\n')
        self.prepare()
        js = (self.profile / "user.js").read_text()
        self.assertIn('user_pref("his.own", 1);', js)
        self.assertIn('user_pref("his.later", 2);', js)
        self.assertEqual(js.count(self.m.BEGIN), 1)
        css = (chrome / "userChrome.css").read_text()
        self.assertTrue(css.startswith('@charset "utf-8";\n@import "shelf-music/userChrome.css";'))
        self.assertIn("#his { color: red; }", css)
        self.assertEqual(css.count("@import"), 1)

    def test_his_linked_files_stay_links(self):
        dotfile = self.home / "dotfiles/userChrome.css"
        dotfile.parent.mkdir()
        dotfile.write_text("#his {}\n")
        (self.profile / "chrome").mkdir(parents=True)
        (self.profile / "chrome/userChrome.css").symlink_to(dotfile)
        self.prepare()
        self.assertTrue((self.profile / "chrome/userChrome.css").is_symlink())
        self.assertIn("#his {}", dotfile.read_text())
        self.assertIn("@import", dotfile.read_text())

    def test_a_write_that_fails_leaves_nothing(self):
        f = self.home / "x/f"
        f.parent.mkdir()
        f.write_bytes(b"old")
        with mock.patch.object(self.m.os, "replace", side_effect=OSError(28, "full")):
            self.assertRaises(OSError, self.m.write, f, b"new")
        self.assertEqual([(p.name, p.read_bytes()) for p in f.parent.iterdir()], [("f", b"old")])

    def test_a_block_without_an_end_loses_nothing(self):
        text = f'{self.m.BEGIN}\nuser_pref("a", 1);\nuser_pref("his.own", 1);\n'
        self.assertIn('user_pref("his.own", 1);', self.m.with_block(text, "x"))

    def test_second_time_writes_nothing(self):
        self.prepare()
        files = {p: p.stat().st_mtime_ns for p in self.profile.rglob("*") if p.is_file()}
        time.sleep(0.02)
        self.prepare()
        self.assertEqual({p: p.stat().st_mtime_ns for p in self.profile.rglob("*") if p.is_file()}, files)

    def test_page_look_is_installed_when_there_is_one(self):
        src = self.home / "share/music"
        shutil.copytree(SRC, src)
        shutil.copytree(REPO / "session/zen", src.parent / "zen")
        for f in src.glob("userContent.css"):
            f.unlink()
        self.prepare(src)
        self.assertFalse((self.profile / "chrome/userContent.css").exists())
        (src / "userContent.css").write_text("/* look */")
        (src / "lyrics-theme.css").write_text("/* theme */")
        self.prepare(src)
        self.assertIn('@import "shelf-music/userContent.css";', (self.profile / "chrome/userContent.css").read_text())
        self.assertEqual((self.profile / "chrome/shelf-music/userContent.css").read_text(), "/* look */")
        self.assertEqual((self.profile / "chrome/shelf-music/lyrics-theme.css").read_text(), "/* theme */")

    def test_traffic_lights_are_zens(self):
        self.prepare()
        self.assertEqual((self.profile / "chrome/shelf-music/shelf-zen.css").read_bytes(),
                         (REPO / "session/zen/userChrome.css").read_bytes())
        self.assertIn('@import "shelf-zen.css";', (SRC / "userChrome.css").read_text())

    def test_companion_is_a_valid_extension(self):
        self.prepare()
        with zipfile.ZipFile(self.profile / "extensions/music@shelf.invalid.xpi") as z:
            manifest = json.loads(z.read("manifest.json"))
            self.assertEqual(manifest["browser_specific_settings"]["gecko"]["id"], "music@shelf.invalid")
            names = set(z.namelist())
            self.assertLessEqual({"api.js", "schema.json", "background.js"}, names)
            api = manifest["experiment_apis"]["shelfMusic"]
            self.assertLessEqual({api["schema"], api["parent"]["script"], *manifest["background"]["scripts"]}, names)
            schema = json.loads(z.read("schema.json"))[0]
            background = z.read("background.js").decode()
            for name in [x["name"] for x in schema["functions"] + schema["events"]]:
                self.assertIn("browser.shelfMusic." + name, background)
            (inside,) = manifest["content_scripts"]   # in YouTube Music's page and nowhere else
            self.assertEqual((inside["matches"], inside["js"], inside["all_frames"]), (["https://music.youtube.com/*"], ["page.js"], False))
            self.assertEqual(manifest["permissions"], ["https://music.youtube.com/*"])


class Preferences(unittest.TestCase):
    def setUp(self):
        text = (SRC / "user.js").read_text(encoding="utf-8")
        rows = re.findall(r'^user_pref\("([^"]+)", (.+)\);$', text, re.M)
        self.assertEqual(len(rows), text.count("user_pref("))   # every line parses
        self.assertEqual(len(rows), len({k for k, _ in rows}))
        self.p = {k: json.loads(v) for k, v in rows}

    def test_one_quiet_window(self):
        for key, value in {"browser.startup.homepage": "https://music.youtube.com/", "browser.startup.page": 1,
                           "browser.sessionstore.resume_from_crash": False, "zen.welcome-screen.seen": True,
                           "browser.shell.checkDefaultBrowser": False, "browser.newtab.preload": False,
                           "datareporting.policy.dataSubmissionEnabled": False,
                           "datareporting.healthreport.uploadEnabled": False,
                           "zen.updates.show-update-notification": False}.items():
            self.assertEqual(self.p.get(key), value, key)

    def test_extensions_start_and_better_lyrics_may_read_the_page(self):
        self.assertEqual(self.p["extensions.autoDisableScopes"], 0)
        self.assertIs(self.p["extensions.originControls.grantByDefault"], True)
        self.assertIs(self.p["extensions.update.autoUpdateDefault"], True)

    def test_only_the_companion_goes_without_a_signature(self):
        self.assertIs(self.p["xpinstall.enabled"], False)            # no website can offer an extension
        self.assertIn("onlySigned()", (SRC / "companion/api.js").read_text(encoding="utf-8"))
        for key in self.p:                                           # Zen's own protection stays as it is
            self.assertNotRegex(key, r"blocklist|safebrowsing|remote_settings|services\.settings|security\.|extensions\.update\.url|whitelist")

    def test_nothing_holds_up_quitting_or_lands_in_downloads(self):
        self.assertIs(self.p["dom.disable_beforeunload"], True)
        self.assertIs(self.p["browser.download.useDownloadDir"], False)

    def test_no_test_settings(self):
        text = "".join(f.read_text(encoding="utf-8") for f in [SRC / "user.js", TOOLS / "shelf-music"])
        for word in ("marionette", "volume_scale", "REMOTE_ALLOW_SYSTEM_ACCESS", "remote-debugging"):
            self.assertNotIn(word, text)


@unittest.skipUnless(shutil.which("node"), "needs Node.js")
class Links(unittest.TestCase):
    """Which pages stay in the Music window; the rest opens in the default browser."""

    def ask(self, *cases):
        return self.run_rules("JSON.parse(process.argv[1]).map(a => staysHere(...a))", json.dumps(cases))

    def run_rules(self, code, arg="0"):
        src = (SRC / "companion/api.js").read_text(encoding="utf-8")
        rules = re.search(r"/\* ---- rules.*?\*/\n(.*?)/\* ---- end of rules \*/", src, re.S).group(1)
        out = subprocess.run(["node", "-e", f"{rules}\nconsole.log(JSON.stringify({code}))", arg], capture_output=True, text=True, check=True)
        return json.loads(out.stdout)

    def test_stays(self):
        urls = ["https://music.youtube.com/", "https://music.youtube.com/watch?v=x", "https://accounts.google.com/ServiceLogin?a=b",
                "https://consent.google.com/x", "https://gds.google.com/x", "https://accounts.youtube.com/accounts/SetSID",
                "https://consent.youtube.com/m?continue=x", "https://www.youtube.com/signin?next=x", "about:blank",
                "moz-extension://abc/options/index.html"]
        self.assertEqual(dict(zip(urls, self.ask(*[[u, False] for u in urls]))), {u: True for u in urls})

    def test_goes_out(self):
        urls = ["https://example.com/", "https://www.youtube.com/watch?v=x", "https://www.youtube.com/signinfoo", "https://www.google.com/",
                "http://music.youtube.com/", "https://music.youtube.com.example.com/", "https://accounts.google.com.example.com/",
                "https://accounts.google.example/", "https://accounts.google.nf/x", "https://accounts.google.co.uk/x",
                "https://accounts.google.com@example.com/", "https://accounts-google.com/", "https://example.com/?u=https://music.youtube.com/"]
        self.assertEqual(dict(zip(urls, self.ask(*[[u, False] for u in urls]))), {u: False for u in urls})

    def test_a_school_account_signs_in_on_its_own_server(self):
        self.assertEqual(self.ask(["https://login.school.example/saml", True], ["https://login.school.example/saml", False],
                                  ["https://support.google.com/accounts", True]), [True, False, False])
        self.assertEqual(self.ask(["https://accounts.google.co.uk/accounts/SetSID", True], ["http://login.school.example/saml", True],
                                  ["https://www.youtube.com/watch?v=x", True], ["https://www.youtube.com/signin?next=x", True]), [True, False, False, True])

    def test_apple_music(self):
        def ask(*cases):
            apple = 'globalThis.Services = { prefs: { getStringPref: () => "apple" } };'
            src = (SRC / "companion/api.js").read_text(encoding="utf-8")
            rules = re.search(r"/\* ---- rules.*?\*/\n(.*?)/\* ---- end of rules \*/", src, re.S).group(1)
            code = f"{apple}\n{rules}\nconsole.log(JSON.stringify(JSON.parse(process.argv[1]).map(a => staysHere(...a))))"
            return json.loads(subprocess.run(["node", "-e", code, json.dumps(cases)], capture_output=True, text=True, check=True).stdout)

        for url in ("https://music.apple.com/us/new", "https://idmsa.apple.com/appleauth/x", "https://appleid.apple.com/x",
                    "https://account.apple.com/x", "https://authorize.music.apple.com/x"):
            self.assertEqual(ask([url, False]), [True], url)
        for url in ("http://music.apple.com/", "https://music.apple.com.example.com/", "https://evilmusic.apple.com/", "https://www.apple.com/",
                    "https://music.youtube.com/", "https://accounts.google.com/", "https://idmsa.apple.com.example.com/", "https://example.com/"):
            self.assertEqual(ask([url, False]), [False], url)
        self.assertEqual(ask(["https://www.apple.com/legal/", True], ["https://login.school.example/saml", True], ["http://login.school.example/", True]),
                         [False, True, False])
        self.assertEqual(self.ask(["https://music.apple.com/us/new", False]), [False])   # in YouTube Music's window

    def test_what_the_page_says_is_checked(self):
        good = {"signedIn": True, "page": "library", "shuffle": False, "repeat": "one", "liked": None, "lyrics": True, "upNext": False,
                "volume": 41.6, "fullPlayer": False}
        clean = lambda v: self.run_rules("cleanState(JSON.parse(process.argv[1]))", json.dumps(v))  # noqa: E731
        self.assertEqual(clean(good), {**good, "volume": 42})
        bad = {"signedIn": "true", "page": "https://evil.example/", "shuffle": 1, "repeat": "<b>", "liked": {}, "lyrics": [], "volume": 101,
               "upNext": "x", "fullPlayer": 0, "title": "text", "do": "close"}
        self.assertEqual(clean(bad), dict.fromkeys(good))
        for v in (None, [], "x", 5):
            self.assertIsNone(clean(v))

    def test_shortcuts(self):
        def key(code, *mods, arrows=False):
            return self.run_rules("shortcut(...JSON.parse(process.argv[1]))",
                                  json.dumps([{"code": code, **{m: m in mods for m in ("ctrl", "meta", "alt", "shift")}}, arrows]))
        for cmd in ("ctrl", "meta"):
            self.assertEqual([key(k, cmd) for k in ("ArrowRight", "ArrowLeft", "ArrowUp", "ArrowDown", "KeyL", "KeyF", "KeyU")],
                             ["next", "previous", "volume-up", "volume-down", "current-song", "search", "up-next"])
            self.assertEqual((key("KeyM", cmd, "alt"), key("KeyF", cmd, "shift")), ("mini", "full-player"))
        self.assertEqual(key("Space"), "playpause")
        for args in (("Space", "ctrl"), ("Space", "shift"), ("KeyL",), ("KeyL", "ctrl", "meta"), ("KeyM", "ctrl"), ("ArrowRight",), ("ArrowRight", "alt"),
                     ("Home",), ("End",), ("Home", "ctrl"), ("KeyZ", "ctrl"), ("constructor", "ctrl")):
            self.assertEqual(key(*args), "", args)
        # keyd/base.conf: Cmd+Left, Right, Up, Down
        base = (REPO / "keyd/base.conf").read_text()
        for line in ("left = home", "right = end", "up = C-home", "down = C-end"):
            self.assertIn("\n" + line + "\n", base)
        self.assertEqual([key("Home", arrows=True), key("End", arrows=True), key("Home", "ctrl", arrows=True), key("End", "ctrl", arrows=True)],
                         ["previous", "next", "volume-up", "volume-down"])
        self.assertEqual(key("Home", "shift", arrows=True), "")

    def test_the_bar_shows_whose_page_it_is(self):
        self.assertEqual(self.run_rules("[shortHost('accounts.google.com'), shortHost('accounts.google.com.' + 'a'.repeat(200) + '.evil.example')]"),
                         ["accounts.google.com", "\u2026" + "a" * 22 + ".evil.example"])


class Packaged(unittest.TestCase):
    def test_desktop_file(self):
        cp = configparser.RawConfigParser(strict=True)
        cp.optionxform = str
        cp.read(SRC / "org.shelf.music.desktop", encoding="utf-8")
        d = cp["Desktop Entry"]
        self.assertEqual((d["Name"], d["Exec"], d["Icon"]), ("Music", "shelf-music", "org.shelf.music"))
        self.assertEqual(d["StartupWMClass"], load().FLATPAK_APP_ID)

    def test_icon_is_the_real_one(self):
        names = json.loads((REPO / "shelfkit/icons/icon-map.json").read_text())["names"]
        self.assertEqual(names["org.shelf.music"], "music")
        self.assertEqual(names[load().FLATPAK_APP_ID.lower()], "music")

    def test_in_a_package(self):
        pkg = (REPO / "packaging/arch/shelf/PKGBUILD").read_text()
        self.assertRegex(pkg, r"(?m)^pkgname=\(.*\bshelf-music\b")
        self.assertIn("_take /usr/bin/shelf-music /usr/share/shelf/music /usr/share/applications/org.shelf.music.desktop", pkg)
        self.assertRegex(pkg[pkg.index("package_shelf-desktop()"):], r"\bshelf-music\b")
        self.assertTrue(os.access(TOOLS / "shelf-music", os.X_OK))


if __name__ == "__main__":
    unittest.main()
