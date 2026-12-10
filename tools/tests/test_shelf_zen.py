"""Tests for tools/shelf_zen.py (opt-in Zen Browser look installer) and session/zen/userChrome.css.

Run: python3 -m unittest discover -s tools/tests
Every test works on a throwaway profile in a temp dir; nothing touches a real Zen/Firefox profile.
"""
import contextlib
import importlib.util
import io
import json
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
REPO = TOOLS.parent
SRC = REPO / "session" / "zen"


def load():
    spec = importlib.util.spec_from_file_location("shelf_zen", TOOLS / "shelf_zen.py")
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    sys.modules["shelf_zen"] = mod
    spec.loader.exec_module(mod)
    return mod


def snapshot(root: Path) -> dict:
    """path -> bytes for every file under root (to prove a dry run wrote nothing)."""
    return {str(p.relative_to(root)): p.read_bytes() for p in sorted(root.rglob("*")) if p.is_file()}


class ZenInstaller(unittest.TestCase):
    def setUp(self):
        self.z = load()
        self.td = tempfile.TemporaryDirectory()
        self.root = Path(self.td.name)
        self.prof = self.root / "abcd.Default (release)"
        self.prof.mkdir()
        os.environ["SHELF_ZEN_DIR"] = str(SRC)
        self.addCleanup(os.environ.pop, "SHELF_ZEN_DIR", None)
        self.addCleanup(self.td.cleanup)

    def run_cli(self, *argv) -> tuple[int, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            rc = self.z.main(list(argv))
        return rc, out.getvalue()

    def backups(self, name: str) -> list[Path]:
        return sorted(self.prof.rglob(f"{name}.shelf-bak-*"))

    # -- dry run is the default
    def test_dry_run_changes_nothing(self):
        (self.prof / "chrome").mkdir()
        (self.prof / "chrome" / "userChrome.css").write_text("#nav-bar { color: red; }\n")
        (self.prof / "user.js").write_text('user_pref("a.b", 1);\n')
        before = snapshot(self.prof)
        rc, out = self.run_cli("install", "--profile", str(self.prof))
        self.assertEqual(rc, 0)
        self.assertIn("Dry run", out)
        self.assertIn("Nothing was changed", out)
        self.assertIn("backup first", out)
        self.assertEqual(snapshot(self.prof), before)

    def test_dry_run_on_empty_profile_writes_nothing(self):
        rc, out = self.run_cli("install", "--profile", str(self.prof))
        self.assertEqual(rc, 0)
        self.assertEqual(snapshot(self.prof), {})
        self.assertFalse((self.prof / "chrome").exists())

    def test_uninstall_dry_run_changes_nothing(self):
        self.run_cli("install", "--profile", str(self.prof), "--apply")
        before = snapshot(self.prof)
        rc, out = self.run_cli("uninstall", "--profile", str(self.prof))
        self.assertEqual(rc, 0)
        self.assertIn("Dry run", out)
        self.assertEqual(snapshot(self.prof), before)

    def test_requires_profile(self):
        rc, _ = self.run_cli("install")
        self.assertEqual(rc, 2)

    # -- apply
    def test_fresh_install(self):
        rc, _ = self.run_cli("install", "--profile", str(self.prof), "--apply")
        self.assertEqual(rc, 0)
        chrome = self.prof / "chrome"
        self.assertEqual((chrome / "shelf-zen.css").read_text(encoding="utf-8"),
                         (SRC / "userChrome.css").read_text(encoding="utf-8"))
        self.assertIn('@import "shelf-zen.css";', (chrome / "userChrome.css").read_text())
        uj = (self.prof / "user.js").read_text()
        self.assertIn('user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);', uj)
        self.assertTrue(uj.startswith(self.z.BEGIN))
        self.assertTrue(self.z.is_installed(self.prof))
        self.assertEqual(list(self.prof.rglob("*.shelf-bak-*")), [], "nothing existed, so nothing to back up")
        self.assertEqual(list(self.prof.rglob("*.shelf-tmp")), [])

    def test_existing_userchrome_is_kept_and_backed_up(self):
        chrome = self.prof / "chrome"
        chrome.mkdir()
        mine = '@charset "UTF-8";\n#nav-bar { color: red; }\n'
        (chrome / "userChrome.css").write_text(mine)
        self.run_cli("install", "--profile", str(self.prof), "--apply")
        new = (chrome / "userChrome.css").read_text()
        lines = new.splitlines()
        self.assertEqual(lines[0], '@charset "UTF-8";', "@charset must stay first")
        self.assertTrue(lines[1].startswith('@import "shelf-zen.css";'), "@import must precede every rule")
        self.assertIn("#nav-bar { color: red; }", new)
        baks = self.backups("userChrome.css")
        self.assertEqual(len(baks), 1)
        self.assertEqual(baks[0].read_text(), mine)

    def test_existing_userjs_is_kept_and_backed_up(self):
        mine = '// my prefs\nuser_pref("browser.startup.page", 3);\n'
        (self.prof / "user.js").write_text(mine)
        self.run_cli("install", "--profile", str(self.prof), "--apply")
        uj = (self.prof / "user.js").read_text()
        self.assertTrue(uj.startswith(mine.rstrip("\n")))
        self.assertEqual(uj.count(self.z.BEGIN), 1)
        self.assertEqual(self.backups("user.js")[0].read_text(), mine)

    def test_idempotent(self):
        (self.prof / "user.js").write_text('user_pref("x", 1);\n')
        self.run_cli("install", "--profile", str(self.prof), "--apply")
        before = snapshot(self.prof)
        self.assertEqual(self.z.plan_install(self.prof, SRC), [])
        rc, out = self.run_cli("install", "--profile", str(self.prof), "--apply")
        self.assertIn("nothing to do", out)
        self.assertEqual(snapshot(self.prof), before)

    def test_update_backs_up_changed_stylesheet(self):
        self.run_cli("install", "--profile", str(self.prof), "--apply")
        css = self.prof / "chrome" / "shelf-zen.css"
        css.write_text("/* hand edited */\n")
        acts = self.z.plan_install(self.prof, SRC)
        self.assertEqual([a.path.name for a in acts], ["shelf-zen.css"])
        self.assertTrue(acts[0].backup)
        self.z.apply(acts, stamp="T")
        self.assertEqual((self.prof / "chrome" / "shelf-zen.css.shelf-bak-T").read_text(), "/* hand edited */\n")

    def test_backups_never_overwrite_each_other(self):
        f = self.prof / "user.js"
        f.write_text("1\n")
        a = self.z.Action(f, "2\n", "t", backup=True)
        self.z.apply([a], stamp="S")
        self.z.apply([self.z.Action(f, "3\n", "t", backup=True)], stamp="S")
        self.assertEqual((self.prof / "user.js.shelf-bak-S").read_text(), "1\n")
        self.assertEqual((self.prof / "user.js.shelf-bak-S-1").read_text(), "2\n")

    def test_prefs_block_replaced_not_duplicated(self):
        old = f'user_pref("mine", 1);\n\n{self.z.BEGIN}\nuser_pref("stale.pref", 1);\n{self.z.END}\nuser_pref("after", 2);\n'
        (self.prof / "user.js").write_text(old)
        self.run_cli("install", "--profile", str(self.prof), "--apply")
        uj = (self.prof / "user.js").read_text()
        self.assertNotIn("stale.pref", uj)
        self.assertIn('user_pref("mine", 1);', uj)
        self.assertIn('user_pref("after", 2);', uj)
        self.assertEqual(uj.count(self.z.BEGIN), 1)

    def test_uninstall_restores_user_content(self):
        chrome = self.prof / "chrome"
        chrome.mkdir()
        (chrome / "userChrome.css").write_text("#nav-bar { color: red; }\n")
        (self.prof / "user.js").write_text('user_pref("mine", 1);\n')
        self.run_cli("install", "--profile", str(self.prof), "--apply")
        self.run_cli("uninstall", "--profile", str(self.prof), "--apply")
        self.assertFalse((chrome / "shelf-zen.css").exists())
        self.assertEqual((chrome / "userChrome.css").read_text(), "#nav-bar { color: red; }\n")
        self.assertEqual((self.prof / "user.js").read_text(), 'user_pref("mine", 1);\n')
        self.assertFalse(self.z.is_installed(self.prof))
        self.assertTrue(self.backups("shelf-zen.css"), "uninstall backs up what it deletes")

    # -- profile discovery
    def test_profiles_ini(self):
        home = self.root / "home"
        zen = home / ".zen"
        (zen / "x1.Default (release)").mkdir(parents=True)
        abs_prof = self.root / "elsewhere"
        abs_prof.mkdir()
        (zen / "profiles.ini").write_text(
            "[Install1234]\nDefault=x1.Default (release)\n\n"
            "[Profile0]\nName=Default (release)\nIsRelative=1\nPath=x1.Default (release)\n\n"
            f"[Profile1]\nName=Work\nIsRelative=0\nPath={abs_prof}\n\n[General]\nVersion=2\n")
        os.environ.pop("XDG_CONFIG_HOME", None)
        profs = {p.name: p for p in self.z.all_profiles(home)}
        self.assertEqual(profs["Default (release)"].path, zen / "x1.Default (release)")
        self.assertTrue(profs["Default (release)"].default)
        self.assertEqual(profs["Work"].path, abs_prof)
        self.assertFalse(profs["Work"].default)
        self.assertEqual(self.z.resolve_profile("Work", home), abs_prof)
        with self.assertRaises(SystemExit):
            self.z.resolve_profile("Nope", home)

    def test_flatpak_install_default_beats_legacy_default_flag(self):
        # The layout Zen's Flatpak writes: the Install section locks "Default (release)", while an empty
        # "Default Profile" still carries the legacy Default=1. Only the Install default is the one Zen opens.
        home = self.root / "home"
        zen = home / ".var/app/app.zen_browser.zen/.zen"
        (zen / "n8n.Default (release)").mkdir(parents=True)
        (zen / "00z.Default Profile").mkdir(parents=True)
        (zen / "profiles.ini").write_text(
            "[General]\nStartWithLastProfile=1\nVersion=2\n\n"
            "[Profile0]\nName=Default (release)\nIsRelative=1\nPath=n8n.Default (release)\n\n"
            "[Profile1]\nName=Default Profile\nIsRelative=1\nPath=00z.Default Profile\nDefault=1\n\n"
            "[Install2953CB39A2589173]\nDefault=n8n.Default (release)\nLocked=1\n")
        os.environ.pop("XDG_CONFIG_HOME", None)
        profs = {p.name: p for p in self.z.all_profiles(home)}
        self.assertTrue(profs["Default (release)"].default)
        self.assertFalse(profs["Default Profile"].default)
        self.assertEqual(self.z.resolve_profile("default", home), zen / "n8n.Default (release)")

    def test_legacy_default_flag_without_install_section(self):
        home = self.root / "home"
        zen = home / ".zen"
        (zen / "a.One").mkdir(parents=True)
        (zen / "b.Two").mkdir(parents=True)
        (zen / "profiles.ini").write_text(
            "[Profile0]\nName=One\nPath=a.One\n\n[Profile1]\nName=Two\nPath=b.Two\nDefault=1\n")
        os.environ.pop("XDG_CONFIG_HOME", None)
        self.assertEqual(self.z.resolve_profile("default", home), zen / "b.Two")

    def test_stale_lock_symlink_is_not_in_use(self):
        # A crash/killed session leaves the `lock` symlink; only a held .parentlock means Zen is running.
        os.symlink("127.0.0.1:+2", self.prof / "lock")
        (self.prof / ".parentlock").write_bytes(b"")
        self.assertFalse(self.z.profile_in_use(self.prof))
        import subprocess
        holder = subprocess.Popen([sys.executable, "-c",
                                   "import fcntl,sys,time; f=open(sys.argv[1],'r+b'); fcntl.lockf(f, fcntl.LOCK_EX); "
                                   "print('held', flush=True); time.sleep(30)", str(self.prof / ".parentlock")],
                                  stdout=subprocess.PIPE, text=True)
        self.addCleanup(holder.kill)
        assert holder.stdout is not None
        self.assertEqual(holder.stdout.readline().strip(), "held")
        self.assertTrue(self.z.profile_in_use(self.prof))

    def test_xdg_config_root_listed(self):
        home = self.root / "h"
        os.environ["XDG_CONFIG_HOME"] = str(self.root / "cfg")
        self.addCleanup(os.environ.pop, "XDG_CONFIG_HOME", None)
        roots = self.z.zen_roots(home)
        self.assertIn(home / ".zen", roots)
        self.assertIn(self.root / "cfg" / "zen", roots)


class ZenStylesheet(unittest.TestCase):
    """session/zen/userChrome.css must carry the same Golden Gate chrome values as design/tokens.json."""

    @classmethod
    def setUpClass(cls):
        cls.css = (SRC / "userChrome.css").read_text(encoding="utf-8")
        cls.tokens = json.loads((REPO / "design/tokens.json").read_text(encoding="utf-8"))
        root, dark = cls.css.split("@media (prefers-color-scheme: dark)", 1)
        cls.vars = {"light": cls.parse(root), "dark": {**cls.parse(root), **cls.parse(dark.split("\n}\n", 1)[0])}}

    @staticmethod
    def parse(block: str) -> dict:
        return {m[1]: m[2].strip() for m in re.finditer(r"--shelf-([\w-]+):\s*([^;]+);", block)}

    def test_geometry(self):
        tl = self.tokens["metrics"]["trafficLight"]
        v = self.vars["light"]
        self.assertEqual(v["light-size"], f"{tl['diameter']}px")
        self.assertEqual(v["light-pitch"], f"{tl['spacing']}px")
        self.assertEqual(v["light-first-center"], f"{tl['toolbarFirstCenterX']}px")
        self.assertEqual(tl["toolbarFirstCenterX"], tl["toolbarCenterY"])
        self.assertEqual(v["toolbar-band"], f"{self.tokens['metrics']['titleBandToolbar']}px")
        self.assertEqual(v["window-radius"], f"{self.tokens['shape']['windowRadius']}px")

    def test_gradient_stops(self):
        tl = self.tokens["metrics"]["trafficLight"]
        for mode, key in (("light", "gradientLight"), ("dark", "gradientDark")):
            got = [self.vars[mode][f"stop-{s}"] for s in ("top", "mid", "bottom")]
            self.assertEqual(got, [f"{round(x * 100)}%" for x in tl[key]], mode)

    def test_colours(self):
        glass = self.tokens["color"]["trafficGlass"]
        names = {"close": "close", "minimize": "min", "zoom": "zoom", "inactive": "off"}
        for tok, css in names.items():
            for mode in ("light", "dark"):
                v = self.vars[mode]
                for part in ("top", "mid", "bottom"):
                    self.assertEqual(v[f"{css}-{part}"].upper(), glass[tok][part][mode].upper(), (tok, part, mode))
                if "glyph" in glass[tok]:
                    self.assertEqual(v[f"{css}-glyph"].upper(), glass[tok]["glyph"][mode].upper(), (tok, mode))
                    # the hover glyph SVG bakes the same colour in (context-fill doesn't work in backgrounds)
                    self.assertIn("%23" + glass[tok]["glyph"][mode].lstrip("#").upper(),
                                  v[f"{css}-glyph-img"].upper(), (tok, mode))
            dark = self.vars["dark"]
            for part, key in (("arc-top", "arcTop"), ("arc-bottom", "arcBottom")):
                self.assertEqual(dark[f"{css}-{part}"].upper(), glass[tok][key]["dark"].upper(), (tok, part))
            # light mode side rim: same hue as the token (alpha approximates the cos^2 falloff)
            rim = re.match(r"rgba\((\d+), (\d+), (\d+)", self.vars["light"][f"{css}-rim"])
            self.assertIsNotNone(rim, tok)
            want = glass[tok]["rim"]["light"].lstrip("#")
            self.assertEqual(tuple(int(x) for x in rim.groups()), tuple(int(want[i:i + 2], 16) for i in (0, 2, 4)), tok)

    def test_prefs_follow_system_scheme(self):
        uj = (SRC / "user.js").read_text(encoding="utf-8")
        self.assertIn('user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);', uj)
        self.assertIn('user_pref("zen.view.window.scheme", 2);', uj)
        self.assertIn('user_pref("browser.tabs.inTitlebar", 1);', uj)
        for line in uj.splitlines():
            self.assertTrue(not line.strip() or line.startswith("//") or line.startswith("user_pref("), line)


if __name__ == "__main__":
    unittest.main()
