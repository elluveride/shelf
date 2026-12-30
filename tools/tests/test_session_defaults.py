"""Shelf session defaults reach KWin and Qt apps (found on a fresh VM install: KWin used Breeze title bars).

startplasma puts ~/.config/kdedefaults FIRST in XDG_CONFIG_DIRS and fills it from the active Look-and-Feel package's
contents/defaults. With Breeze's package active, its kwinrc/kdeglobals beat /etc/xdg/shelf. Shelf therefore ships a
Look-and-Feel package and selects it only inside the Shelf session (/etc/xdg/shelf/kdeglobals); a later Plasma login
reads Breeze's package again and startplasma rewrites kdedefaults back.
"""
import configparser
import json
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
LNF = REPO / "themes" / "lookandfeel" / "org.shelf.desktop"


def graphics(root: Path, *cards) -> str:
    """a /sys/class/drm: (driver, draws, has a connector) for each card"""
    for i, (driver, draws, shows) in enumerate(cards or [("nouveau", True, True)]):
        for node in [f"card{i}", *([f"renderD{128 + i}"] if draws else []), *([f"card{i}-DP-1"] if shows else [])]:
            (root / node / "device").mkdir(parents=True, exist_ok=True)
            if "-" not in node:
                (root / node / "device/driver").symlink_to(f"../../../bus/pci/drivers/{driver}")
    root.mkdir(exist_ok=True)
    return str(root)


def lnf_defaults() -> dict[tuple[str, str], dict[str, str]]:
    """Parse contents/defaults: '[file][group]' headers -> {(file, group): {key: value}}."""
    out: dict[tuple[str, str], dict[str, str]] = {}
    cur = None
    for line in (LNF / "contents" / "defaults").read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        m = re.fullmatch(r"\[([^\]]+)\]\[([^\]]+)\]", line)
        if m:
            cur = out.setdefault((m.group(1), m.group(2)), {})
            continue
        assert cur is not None, f"key outside a [file][group] section: {line}"
        k, _, v = line.partition("=")
        cur[k.strip()] = v.strip()
    return out


class SessionDefaultsTest(unittest.TestCase):
    def test_package_metadata(self):
        meta = json.loads((LNF / "metadata.json").read_text(encoding="utf-8"))
        self.assertEqual(meta["KPackageStructure"], "Plasma/LookAndFeel")
        self.assertEqual(meta["KPlugin"]["Id"], "org.shelf.desktop")

    def test_defaults_pick_shelf_decoration_and_colours(self):
        d = lnf_defaults()
        self.assertEqual(d[("kwinrc", "org.kde.kdecoration2")]["library"], "org.shelf.decoration")
        self.assertEqual(d[("kdeglobals", "General")]["ColorScheme"], "ShelfDark")
        self.assertEqual(d[("kcminputrc", "Mouse")]["cursorTheme"], "Shelf")

    def test_login_units_have_no_ordering_cycle(self):
        # plasma-workspace.target is ordered before graphical-session.target: a unit it wants must not wait for the
        # latter, or systemd drops the unit's start job at login (Jarvis' daemon never started, "Found ordering cycle")
        for unit in (REPO / "session" / "systemd").glob("*.service"):
            text = unit.read_text(encoding="utf-8")
            if "WantedBy=plasma-workspace.target" in text:
                after = " ".join(re.findall(r"^After=(.*)$", text, re.M))
                self.assertNotIn("graphical-session.target", after, unit.name)

    def test_restarting_the_shell_keeps_apps(self):
        # the default KillMode=control-group killed every app opened from the Dock with the shell
        text = (REPO / "session" / "systemd" / "shelf-shell.service").read_text(encoding="utf-8")
        self.assertRegex(text, r"(?m)^KillMode=process$")

    def test_a_crash_loop_doesnt_end_without_a_shell(self):
        shell = (REPO / "session/systemd/shelf-shell.service").read_text(encoding="utf-8")
        self.assertRegex(shell, r"(?m)^OnFailure=shelf-shell-again\.service$")
        self.assertRegex(shell, r"(?m)^RestartMode=direct$")   # else it is started at every restart
        again = (REPO / "session/systemd/shelf-shell-again.service").read_text(encoding="utf-8")
        self.assertRegex(again, r"(?m)^PartOf=graphical-session\.target$")   # never after the logout: the shell pulls KWin in
        self.assertIn("is-active plasma-kwin_wayland.service", again)
        for f in ("session/CMakeLists.txt", "packaging/arch/shelf/PKGBUILD"):
            self.assertIn("shelf-shell-again.service", (REPO / f).read_text(encoding="utf-8"), f)

    def test_the_sessions_own_shell_wins(self):
        # a shell left over from before the login kept the name: this one stepped aside (exit 0), no menu bar or Dock
        text = (REPO / "session" / "systemd" / "shelf-shell.service").read_text(encoding="utf-8")
        self.assertRegex(text, r"(?m)^ExecStart=/usr/bin/shelf-shell --replace$")

    def test_splash_is_shelfs_own(self):
        # Plasma's LnF manager always writes Engine=KSplashQML; Theme must name a package that has a splash, or
        # ksplashqml falls back to Breeze's KDE splash (seen on the owner's first real login).
        d = lnf_defaults()[("ksplashrc", "KSplash")]
        self.assertEqual(d["Engine"], "KSplashQML")
        self.assertEqual(d["Theme"], "org.shelf.desktop")
        splash = LNF / "contents" / "splash" / "Splash.qml"
        self.assertTrue(splash.is_file())
        self.assertIn("lock-wallpaper", splash.read_text(encoding="utf-8"))
        # Shelf's own logins have none (Plasma's Look-and-Feel manager can't be told so)
        drop = (REPO / "session/systemd/plasma-ksplash.service.d/shelf.conf").read_text(encoding="utf-8")
        self.assertRegex(drop, r"(?m)^ConditionEnvironment=!SHELF_SESSION=1$")
        for f in ("session/CMakeLists.txt", "packaging/arch/shelf/PKGBUILD"):
            self.assertIn("plasma-ksplash.service.d", (REPO / f).read_text(encoding="utf-8"), f)
        # and should one be there, the shell ends it: ksplash quits on its 6th stage, which plasmashell would send
        main = (REPO / "shell" / "main.cpp").read_text(encoding="utf-8")
        self.assertIn('u"org.kde.KSplash"_s', main)
        self.assertIn('u"desktop"_s', main)

    def test_the_pointer_is_the_one_set_in_settings(self):
        import subprocess, tempfile  # noqa: E401
        with tempfile.TemporaryDirectory() as d:
            t = Path(d)
            (t / "bin").mkdir()
            for n in ("systemctl", "dbus-update-activation-environment"):
                (t / "bin" / n).write_text("#!/bin/sh\n")
                (t / "bin" / n).chmod(0o755)
            (t / "plasma").write_text('#!/bin/sh\necho "$XCURSOR_THEME $XCURSOR_SIZE" > "$HOME/pointer"\n')
            (t / "plasma").chmod(0o755)
            env = {"HOME": d, "PATH": f"{d}/bin:/usr/bin", "SHELF_FIRSTRUN": "/nonexistent", "SHELF_STARTPLASMA": f"{d}/plasma", "SHELF_DRM": graphics(t / "drm"), "SHELF_START_DIR": d}

            def pointer(conf):
                (t / ".config").mkdir(exist_ok=True)
                (t / ".config/kcminputrc").write_text(conf)
                subprocess.run(["sh", str(REPO / "session/startshelf")], env=env, check=True, stdout=subprocess.DEVNULL)
                return (t / "pointer").read_text().strip()
            self.assertEqual(pointer("[Keyboard]\nNumLock=0\n"), "Shelf 24")
            self.assertEqual(pointer("[Mouse]\ncursorSize=48\n\n[Other]\ncursorSize=99\n"), "Shelf 48")
            mine = "[Mouse]\ncursorTheme=ShelfPointer-ff0000-ffffff\n"
            self.assertEqual(pointer(mine), "Shelf 24")   # it has gone: KWin would show another theme's pointer
            (t / ".local/share/icons/ShelfPointer-ff0000-ffffff/cursors").mkdir(parents=True)
            self.assertEqual(pointer(mine), "ShelfPointer-ff0000-ffffff 24")
            for bad in ("0", "-1", "4x", "99999", "$(touch x)"):
                self.assertEqual(pointer(f"[Mouse]\ncursorSize={bad}\ncursorTheme=breeze_cursors\n"), "Shelf 24", bad)

    def test_login_waits_for_the_checks_only_when_it_has_to(self):
        """a slow shelf-firstrun holds up startplasma the first time and after an update of the look, and not otherwise"""
        import os, subprocess, tempfile, time  # noqa: E401
        with tempfile.TemporaryDirectory() as d:
            t = Path(d)
            for name, body in (("firstrun", "for i in 1 2 3 4 5 6 7 8 9 10; do grep -qs plasma \"$HOME/log\" && break; sleep 0.1; done; echo checks >> \"$HOME/log\""), ("plasma", "echo plasma >> \"$HOME/log\""),
                               ("bin/systemctl", ""), ("bin/dbus-update-activation-environment", "")):
                (t / name).parent.mkdir(exist_ok=True)
                (t / name).write_text(f"#!/bin/sh\n{body}\n")
                (t / name).chmod(0o755)
            env = {"HOME": d, "PATH": f"{d}/bin:/usr/bin", "SHELF_FIRSTRUN": f"{d}/firstrun", "SHELF_STARTPLASMA": f"{d}/plasma", "SHELF_DRM": graphics(t / "drm"), "SHELF_START_DIR": d}

            def login():
                (t / "log").unlink(missing_ok=True)
                subprocess.run(["sh", str(REPO / "session/startshelf")], env=env, check=True, stdout=subprocess.DEVNULL)
                end = time.monotonic() + 20
                while len(said := (t / "log").read_text().split() if (t / "log").exists() else []) < 2 and time.monotonic() < end:
                    time.sleep(0.05)
                return said
            self.assertEqual(login(), ["checks", "plasma"])
            (t / ".local/share/shelf").mkdir(parents=True)
            (t / ".local/share/shelf/firstrun.done").touch()
            (t / ".config/kdedefaults").mkdir(parents=True)
            (t / ".config/kdedefaults/package").touch()   # newer than any installed look
            self.assertEqual(login(), ["plasma", "checks"])
            # a look installed since the last login, whatever time its files carry (a rollback brings older ones)
            look = t / "look/contents/defaults"
            look.parent.mkdir(parents=True)
            look.touch()
            os.utime(look, (1, 1))
            env["SHELF_LOOK"] = str(t / "look")
            later = time.time() + 100
            os.utime(t / ".config/kdedefaults/package", (later, later))
            self.assertEqual(login(), ["plasma", "checks"])
            os.utime(t / ".config/kdedefaults/package", (later - 1000, later - 1000))
            self.assertEqual(login(), ["checks", "plasma"])
            # nothing can be written, no checks, checks that crash: Plasma starts all the same
            (t / "firstrun").write_text("#!/bin/sh\nexit 9\n")
            subprocess.run(["sh", str(REPO / "session/startshelf")], env=env, check=True)
            (t / "firstrun").unlink()
            subprocess.run(["sh", str(REPO / "session/startshelf")], env=env, check=True)
            self.assertEqual((t / "log").read_text().split()[-2:], ["plasma", "plasma"])

    def test_kwin_starts_before_plasma(self):
        """startshelf starts KWin and the shell itself, hands KWin's display on to startplasma, leaves everything out of the ordinary to Plasma, and
        clears up. (With real programs: tools/dev/login-session.py <out> cases <prefix>)"""
        import subprocess, tempfile  # noqa: E401
        systemctl = """echo "systemctl $*" >> "$HOME/log"
case "$*" in
  *ActiveState*) echo ${KWIN_STATE:-inactive} ;;
  *show-environment*) printf 'WAYLAND_DISPLAY=wayland-0\\nDISPLAY=:1\\nXAUTHORITY=/x\\n' ;;
  "--user start"*) exit ${KWIN_RC:-0} ;;
esac"""
        stubs = {"systemctl": systemctl, "busctl": "[ -z \"$NO_LOCALE\" ] || exit 1; printf 's \"de\"\\ns \"pc105+inet\"\\ns \"\"\\ns \"a,b c\"\\n'",
                 "dbus-update-activation-environment": "[ \"$2\" != --all ] || echo \"environment $XKB_DEFAULT_LAYOUT|$XKB_DEFAULT_OPTIONS|$KDE_FULL_SESSION|${XDG_CONFIG_DIRS%%:*}|${XKB_DEFAULT_VARIANT-unset}|${KWIN_DISABLE_VULKAN:-vulkan}\" >> \"$HOME/log\"",
                 "plasma": "echo \"plasma ${WAYLAND_DISPLAY:-none} ${DISPLAY:-none} $*\" >> \"$HOME/log\"; exit ${PLASMA_RC:-0}"}

        def login(files=None, settled=True, cards=(), **env):
            with tempfile.TemporaryDirectory() as d:
                t = Path(d)
                for name, body in stubs.items():
                    (t / "bin").mkdir(exist_ok=True)
                    (t / "bin" / name).write_text(f"#!/bin/sh\n{body}\n")
                    (t / "bin" / name).chmod(0o755)
                files = {".local/share/shelf/firstrun.done": "", ".config/kdedefaults/package": "org.shelf.desktop", **(files or {})} if settled else {}
                for name, text in files.items():
                    (t / name).parent.mkdir(parents=True, exist_ok=True)
                    (t / name).write_text(text)
                p = subprocess.run(["sh", str(REPO / "session/startshelf"), "arg"], capture_output=True, text=True, timeout=30,
                                   env={"HOME": d, "PATH": f"{d}/bin:/usr/bin", "XDG_RUNTIME_DIR": d, "SHELF_ETC_XDG": f"{d}/etc-xdg", "LANG": "C.UTF-8", "SHELF_FIRSTRUN": "/nonexistent", "SHELF_LOOK": "/nonexistent", "SHELF_START_DIR": d, "SHELF_DRM": graphics(t / "drm", *cards),
                                        "SHELF_STARTPLASMA": f"{d}/bin/plasma", **env})
                return p.returncode, [line.replace(d, "~") for line in (t / "log").read_text().splitlines()]
        kwin, shell = "systemctl --user start plasma-kwin_wayland.service", "systemctl --user --no-block start shelf-shell.service"
        code, log = login(PLASMA_RC="7")
        self.assertEqual(code, 7)
        plasma = log.index("plasma wayland-0 :1 arg")
        self.assertLess(log.index("environment de|a,b c|true|~/.config/kdedefaults|unset|1"), log.index(kwin))
        self.assertLess(log.index(kwin), log.index(shell))
        self.assertLess(log.index(shell), plasma)
        self.assertIn("systemctl --user stop plasma-kwin_wayland.service", log[plasma:])
        self.assertRegex(log[-1], r"unset-environment .*SHELF_SESSION.* WAYLAND_DISPLAY")   # or a later Plasma session has no desktop
        # KWin copies between cards with Vulkan; NVIDIA's own driver was never tried without it
        for cards in ([("i915", True, True), ("nouveau", True, False)], [("amdgpu", True, True), ("evdi", False, True)], [("nvidia", True, True)], [("simple-framebuffer", False, True)]):
            self.assertIn("environment de|a,b c|true|~/.config/kdedefaults|unset|vulkan", login(cards=cards)[1], cards)
        for card in ("amdgpu", "i915", "xe", "virtio_gpu"):
            self.assertIn("environment de|a,b c|true|~/.config/kdedefaults|unset|1", login(cards=[(card, True, True)])[1], card)
        for name, k in {"turned off": {"SHELF_EARLY_KWIN": "0"}, "first login": {"settled": False}, "no layout": {"NO_LOCALE": "1"}, "a KWin runs": {"KWIN_STATE": "active"},
                        "other look": {"files": {".config/kdeglobals": "[KDE]\nLookAndFeelPackage=org.kde.breeze.desktop\n"}},
                        "look copied from another": {"files": {".config/kdedefaults/package": "org.kde.breeze.desktop"}},
                        "look by time": {"files": {".config/kdeglobals": "[KDE]\nAutomaticLookAndFeel=true\n"}}, "formats": {"files": {".config/plasma-localerc": "[Formats]\nLC_TIME=de_DE.UTF-8\n"}},
                        "own scripts": {"files": {".config/plasma-workspace/env/a.sh": ""}}, "CachyOS' scripts": {"files": {"etc-xdg/plasma-workspace/env/a.sh": ""}}}.items():
            code, log = login(**k)
            self.assertEqual(code, 0, name)
            self.assertIn("plasma none none arg", log, name)
            self.assertNotIn(kwin, log, name)
        # KWin doesn't come up: it is taken back, and Plasma tries again its own way
        code, log = login(KWIN_RC="1")
        self.assertLess(log.index("systemctl --user stop plasma-kwin_wayland.service"), log.index("plasma none none arg"))

    def test_no_test_marks_a_real_start(self):
        """On a computer with Shelf, startshelf without SHELF_START_DIR notes a failed start for whoever runs the tests, and the next
        real login would come up in Safe Mode"""
        text = Path(__file__).read_text(encoding="utf-8")
        # each start names Plasma's stand-in in its environment; the marker's folder has to stand in the same dictionary
        starts = [text[text.rindex('"HOME": d', 0, m.start()):text.index("}\n", m.start())] for m in re.finditer(r'"SHELF_STARTPLASMA": f', text)]
        self.assertGreaterEqual(len(starts), 4)
        for env in starts:
            self.assertIn('"SHELF_START_DIR"', env)
        self.assertIn('"SHELF_START_DIR": str(out', (REPO / "tools/dev/login-session.py").read_text(encoding="utf-8"))

    def test_a_shelf_that_doesnt_start(self):
        """the file that tells of it, simpler starts after it, no login loop, and a report in the next desktop"""
        import subprocess, tempfile, time  # noqa: E401
        with tempfile.TemporaryDirectory() as d:
            t = Path(d)
            (t / "bin").mkdir()
            (t / "marks").mkdir()
            shown = "Notify"
            for name, body in {"systemctl": 'case "$*" in *ActiveState*) echo inactive;; *"-P Result"*) echo ${RESULT:-success};; *show-environment*) echo WAYLAND_DISPLAY=wayland-0;; esac',
                               "dbus-update-activation-environment": "", "busctl": "printf 's \"us\"\\ns \"\"\\ns \"\"\\ns \"\"\\n'", "journalctl": "echo kwin says no", "id": 'case $1 in -un) echo tanner;; *) exec /usr/bin/id "$@";; esac',
                               "sync": 'echo "$*" >> "$HOME/synced"',
                               "gdbus": f'[ "$1" = wait ] || echo "$*" >> "$HOME/{shown}"',
                               "plasma": 'echo "early=$([ -n "$WAYLAND_DISPLAY" ] && echo yes || echo no) safe=${SHELF_SAFE_MODE:-no} vulkan=${KWIN_DISABLE_VULKAN:-on}" >> "$HOME/log"; [ -z "$DESKTOP" ] || rm "$SHELF_START_MARK"'}.items():
                (t / "bin" / name).write_text(f"#!/bin/sh\n{body}\n")
                (t / "bin" / name).chmod(0o755)
            for name, text in {".local/share/shelf/firstrun.done": "", ".config/kdedefaults/package": "org.shelf.desktop"}.items():
                (t / name).parent.mkdir(parents=True, exist_ok=True)
                (t / name).write_text(text)
            env = {"HOME": d, "PATH": f"{d}/bin:/usr/bin", "XDG_RUNTIME_DIR": d, "SHELF_ETC_XDG": f"{d}/etc-xdg", "SHELF_FIRSTRUN": "/nonexistent", "SHELF_LOOK": "/nonexistent", "SHELF_STARTPLASMA": f"{d}/bin/plasma",
                   "SHELF_DRM": graphics(t / "drm"), "SHELF_START_DIR": f"{d}/marks", "SHELF_DRM_WAIT": "2"}
            mark, report = t / "marks/tanner", t / ".local/state/shelf/last-failed-start.txt"

            def login(*args, **more):
                (t / "log").unlink(missing_ok=True)
                p = subprocess.run(["sh", str(REPO / "session/startshelf"), *args], env={**env, **more}, capture_output=True, text=True, timeout=30)
                return (t / "log").read_text().strip() if (t / "log").exists() else p.returncode

            def told(**more):
                (t / shown).unlink(missing_ok=True)
                subprocess.run(["sh", str(REPO / "session/shelf-start-report")], env={**env, **more}, check=True)
                return (t / shown).read_text() if (t / shown).exists() else ""
            usual = "early=yes safe=no vulkan=1"
            self.assertEqual(login(DESKTOP="1"), usual)
            for _ in range(50):
                if (t / "synced").exists():
                    break
                time.sleep(0.1)
            self.assertEqual((t / "synced").read_text().split(), [str(mark)])   # a power button right after the login loses nothing
            self.assertFalse(mark.exists() or report.exists())
            self.assertEqual(told(), "")
            self.assertEqual(login(RESULT="exit-code"), usual)          # fails
            self.assertIn("ended with an error (exit-code)", report.read_text())
            self.assertIn("kwin says no", report.read_text())
            self.assertIn("card0: nouveau", report.read_text())
            self.assertIn("Shelf couldn’t start", told())
            self.assertEqual(told(), "")                                # once
            self.assertEqual(login(), "early=no safe=no vulkan=on")     # fails again
            self.assertEqual(login(), "early=no safe=1 vulkan=on")
            self.assertEqual(login(DESKTOP="1"), "early=no safe=1 vulkan=on")
            self.assertFalse(mark.exists())
            self.assertIn("Safe Mode", told(SHELF_SAFE_MODE="1"))
            self.assertEqual(login(DESKTOP="1"), usual)                 # and the one after that tries it all again
            self.assertEqual(login("--safe", DESKTOP="1"), "early=no safe=1 vulkan=on")
            # the power button on a black screen, and nonsense in the file
            mark.write_text("tries=1\n")
            self.assertEqual(login(DESKTOP="1"), "early=no safe=no vulkan=on")
            mark.write_text("tries=$(reboot)\n")
            self.assertEqual(login(DESKTOP="1"), usual)
            # a logout after hours of a desktop that couldn't say it was there
            self.assertEqual(login(SHELF_LOGIN_AT="1"), usual)
            mark.unlink(missing_ok=True)
            # no graphics driver: KWin would wait for one on a black screen. (NVIDIA's without modeset: a card without connectors)
            env["SHELF_DRM"] = graphics(t / "none", ("nvidia", True, False))
            self.assertEqual(login(), 1)
            self.assertTrue((t / "marks/tanner.no-driver").exists() and mark.exists())
            self.assertIn("nvidia_drm needs modeset=1", report.read_text())
            env["SHELF_DRM"] = str(t / "drm")
            self.assertEqual(login(DESKTOP="1"), "early=no safe=no vulkan=on")
            self.assertEqual(list((t / "marks").iterdir()), [])
            # nowhere to write: it starts all the same
            self.assertEqual(login(DESKTOP="", SHELF_START_DIR="/nonexistent", XDG_STATE_HOME="/proc/nowhere"), usual)

    def test_firstrun_ends_whatever_happens(self):
        """a generator that hangs with children holding its output, a full disk, a home that can't be written to"""
        import importlib.machinery, importlib.util, os, subprocess, sys, tempfile, time  # noqa: E401
        script = REPO / "session" / "shelf-firstrun"
        spec = importlib.util.spec_from_loader("shelf_firstrun", importlib.machinery.SourceFileLoader("shelf_firstrun", str(script)))
        fr = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(fr)
        start = time.monotonic()
        self.assertEqual(fr.generate(["sh", "-c", "sleep 60 & sleep 60"], 0.3), "failed: took too long")
        self.assertLess(time.monotonic() - start, 10)
        self.assertEqual(fr.generate(["sh", "-c", "echo no space >&2; exit 1"]), "failed: no space")
        self.assertIn("failed", fr.generate(["/nowhere/at/all"]))
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            (t / "bin").mkdir()
            (t / "bin/shelf-placeholders").write_text("#!/bin/sh\nexit 1\n")
            (t / "bin/shelf-placeholders").chmod(0o755)
            home = t / "home"
            (home / ".config/kdedefaults").mkdir(parents=True)
            (home / ".config/kdedefaults/package").write_text("org.shelf.desktop")
            (home / ".config/kwinrc").write_bytes(b"\xff\xfe[broken\n=\n")
            (home / ".config/kglobalshortcutsrc").write_bytes(b"\xff")
            (t / "share/plasma/look-and-feel/org.shelf.desktop/contents").mkdir(parents=True)
            (t / "share/plasma/look-and-feel/org.shelf.desktop/contents/defaults").touch()
            os.utime(home / ".config/kdedefaults/package", (1, 1))
            env = {"HOME": str(home), "PATH": f"{t}/bin:/usr/bin", "XDG_DATA_DIRS": str(t / "share")}
            for d in (home / ".config/kdedefaults", home):
                d.chmod(0o500)
            try:
                r = subprocess.run([sys.executable, script, "--session-start"], env=env, capture_output=True, text=True)
            finally:
                for d in (home, home / ".config/kdedefaults"):
                    d.chmod(0o700)
            self.assertEqual((r.returncode, r.stderr), (0, ""))
            self.assertIn("couldn't write", r.stdout)
            subprocess.run([sys.executable, script, "--session-start"], env=env, check=True, capture_output=True)
            self.assertFalse((home / ".config/kdedefaults/package").exists())
            self.assertTrue((home / ".local/share/shelf/firstrun.done").exists())
        # what a full disk left behind of the pictures is drawn again
        with tempfile.TemporaryDirectory() as tmp:
            os.environ["SHELF_PLACEHOLDERS"], os.environ["SHELF_ASSETS"] = tmp, tmp + "/none"
            try:
                (Path(tmp) / "wallpapers").mkdir()
                self.assertTrue(fr.placeholders_needed())
                subprocess.run([sys.executable, REPO / "tools/placeholders.py", "--out", tmp, "--only", "wallpapers", "--size", "64x36"], check=True, capture_output=True)
                self.assertFalse(fr.placeholders_needed())
                self.assertEqual(len(list((Path(tmp) / "wallpapers").iterdir())), 2)   # no .part left
            finally:
                del os.environ["SHELF_PLACEHOLDERS"], os.environ["SHELF_ASSETS"]

    def test_only_new_accounts_leave_out_missing_hardware(self):
        import importlib.machinery
        import importlib.util
        import tempfile
        loader = importlib.machinery.SourceFileLoader("shelf_firstrun", str(REPO / "session" / "shelf-firstrun"))
        fr = importlib.util.module_from_spec(importlib.util.spec_from_loader("shelf_firstrun", loader))
        loader.exec_module(fr)
        with tempfile.TemporaryDirectory() as d:
            t = Path(d)
            conf, stamp = t / "c/shelf/shell.conf", t / "stamp"
            stamp.touch()
            self.assertFalse(fr.only_present(t / "c", stamp))   # Shelf ran here before
            self.assertFalse(conf.exists())
            stamp.unlink()
            self.assertTrue(fr.only_present(t / "c", stamp))
            self.assertIn("onlyPresent=true", conf.read_text())
            self.assertIn("[Music]\nservice=ask\n", conf.read_text())
            conf.write_text("[Dock]\nsize=48\n")
            self.assertFalse(fr.only_present(t / "c", stamp))
            self.assertEqual(conf.read_text(), "[Dock]\nsize=48\n")

    def test_a_macs_touchpad_for_new_accounts_only(self):
        """KWin's defaults for touchpads (its libinput/connection.cpp, applyDeviceConfig); nothing that a mouse reads"""
        import importlib.machinery
        import importlib.util
        import shutil
        import subprocess
        import tempfile
        loader = importlib.machinery.SourceFileLoader("shelf_firstrun", str(REPO / "session" / "shelf-firstrun"))
        fr = importlib.util.module_from_spec(importlib.util.spec_from_loader("shelf_firstrun", loader))
        loader.exec_module(fr)
        with tempfile.TemporaryDirectory() as d:
            c = Path(d) / "c"
            rc = c / "kcminputrc"
            self.assertFalse(fr.mac_touchpad(False, c))       # Shelf ran here before
            self.assertFalse(rc.exists())
            self.assertTrue(fr.mac_touchpad(True, c))
            self.assertEqual(rc.read_text(), fr.TOUCHPAD)
            self.assertEqual([x for x in rc.read_text().splitlines() if x.startswith("[")], ["[Libinput][Defaults][Touchpad]"])
            self.assertFalse(fr.mac_touchpad(True, c))        # once
            self.assertEqual(rc.read_text(), fr.TOUCHPAD)
            if shutil.which("kreadconfig6"):
                for key, want in (("NaturalScroll", "true"), ("TapToClick", "true"), ("ClickMethod", "2")):
                    got = subprocess.run(["kreadconfig6", "--file", str(rc), "--group", "Libinput", "--group", "Defaults", "--group", "Touchpad", "--key", key],
                                         env={"HOME": d, "PATH": "/usr/bin", "QT_QPA_PLATFORM": "offscreen"}, capture_output=True, text=True).stdout.strip()
                    self.assertEqual(got, want, key)
            rc.write_text("[Keyboard]\nNumLock=0")            # something else is in there: it stays
            self.assertTrue(fr.mac_touchpad(True, c))
            self.assertEqual(rc.read_text(), "[Keyboard]\nNumLock=0\n\n" + fr.TOUCHPAD)
            own = "[Libinput][1133][49291][Logitech G502]\nPointerAcceleration=0.2\n"
            rc.write_text(own)                                # devices somebody has set up
            self.assertFalse(fr.mac_touchpad(True, c))
            self.assertEqual(rc.read_text(), own)
            rc.unlink()
            (c / "plasma-org.kde.plasma.desktop-appletsrc").touch()    # an account that has used Plasma
            self.assertFalse(fr.mac_touchpad(True, c))
            self.assertFalse(rc.exists())
            (c / "plasma-org.kde.plasma.desktop-appletsrc").unlink()
            rc.write_bytes(b"\xff\xfe")
            self.assertFalse(fr.mac_touchpad(True, c))

    def test_firstrun_refreshes_stale_kdedefaults(self):
        import importlib.machinery, importlib.util, os, tempfile, time
        loader = importlib.machinery.SourceFileLoader("shelf_firstrun", str(REPO / "session" / "shelf-firstrun"))
        spec = importlib.util.spec_from_loader("shelf_firstrun", loader)
        fr = importlib.util.module_from_spec(spec)
        loader.exec_module(fr)
        with tempfile.TemporaryDirectory() as tmp:
            cfg, lnf = Path(tmp) / "config", Path(tmp) / "lnf"
            (cfg / "kdedefaults").mkdir(parents=True)
            (lnf / "contents").mkdir(parents=True)
            marker = cfg / "kdedefaults" / "package"
            src = lnf / "contents" / "defaults"
            marker.write_text("org.shelf.desktop")
            src.write_text("[ksplashrc][KSplash]\n")
            old = time.time() - 100
            os.utime(marker, (old, old))
            self.assertEqual(fr.refresh_kdedefaults(cfg, [lnf]), "refreshed")
            self.assertFalse(marker.exists())
            marker.write_text("org.shelf.desktop")          # regenerated by startplasma: newer than the package
            os.utime(marker, (old + 200, old + 200))
            self.assertEqual(fr.refresh_kdedefaults(cfg, [lnf]), "current")
            os.utime(marker, (old + 50, old + 50))          # a rollback after that login: built before it, installed after it
            os.utime(src, (old, old))
            self.assertEqual(fr.refresh_kdedefaults(cfg, [lnf]), "refreshed")
            marker.write_text("org.kde.breeze.desktop")      # a Plasma login's copy is never touched
            os.utime(marker, (old, old))
            self.assertEqual(fr.refresh_kdedefaults(cfg, [lnf]), "not shelf")
            self.assertTrue(marker.exists())

    def test_num_lock_on_at_login_screen_and_desktop(self):
        self.assertEqual(lnf_defaults()[("kcminputrc", "Keyboard")]["NumLock"], "0")   # KWin: 0 = on
        cp = configparser.RawConfigParser(interpolation=None)
        cp.optionxform = str
        cp.read(REPO / "session" / "sddm" / "shelf.conf", encoding="utf-8")
        self.assertEqual(cp.get("General", "Numlock"), "on")
        self.assertEqual(cp.get("Theme", "Current"), "shelf")

    def test_root_keyd_service_is_opt_in(self):
        # Installing must not start a root service: D-Bus activation goes through an alias only `systemctl enable` creates
        appd = REPO / "keyd" / "appd"
        alias = "dbus-org.shelf.KeydApps1.service"
        self.assertIn(f"SystemdService={alias}\n", (appd / "org.shelf.KeydApps1.service").read_text(encoding="utf-8"))
        self.assertIn(f"[Install]\nAlias={alias}\n", (appd / "shelf-keyd-appd.service.in").read_text(encoding="utf-8"))
        self.assertNotIn("systemctl enable", (REPO / "packaging/arch/shelf/PKGBUILD").read_text(encoding="utf-8"))

    def test_session_selects_the_package(self):
        # session/xdg/kdeglobals-lnf is appended to the generated /etc/xdg/shelf/kdeglobals at build time
        cp = configparser.RawConfigParser(strict=False, interpolation=None)
        cp.optionxform = str
        cp.read(REPO / "session" / "xdg" / "kdeglobals-lnf", encoding="utf-8")
        self.assertEqual(cp.get("KDE", "LookAndFeelPackage"), "org.shelf.desktop")
        cmake = (REPO / "session" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("kdeglobals-lnf", cmake)
        themes = (REPO / "themes" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("look-and-feel", themes)


if __name__ == "__main__":
    unittest.main()
