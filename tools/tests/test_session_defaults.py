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
        # and the shell ends it: ksplash quits on its 6th stage, which plasmashell would send
        main = (REPO / "shell" / "main.cpp").read_text(encoding="utf-8")
        self.assertIn('u"org.kde.KSplash"_s', main)
        self.assertIn('u"desktop"_s', main)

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
            env = {"HOME": d, "PATH": f"{d}/bin:/usr/bin", "SHELF_FIRSTRUN": f"{d}/firstrun", "SHELF_STARTPLASMA": f"{d}/plasma"}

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
            if Path("/usr/share/plasma/look-and-feel/org.shelf.desktop/contents/defaults").exists():
                os.utime(t / ".config/kdedefaults/package", (1, 1))
                self.assertEqual(login(), ["checks", "plasma"])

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
            self.assertEqual(fr.refresh_kdedefaults(cfg, [lnf]), "current")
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
