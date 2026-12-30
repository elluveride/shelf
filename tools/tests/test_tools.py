"""Tests for tools/gen-tokens.py and tools/shelf_assets.py. Run: python3 -m unittest discover tools/tests"""
import importlib.machinery
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
REPO = TOOLS.parent


def load(name, file):
    spec = importlib.util.spec_from_file_location(name, TOOLS / file)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


class GenTokens(unittest.TestCase):
    def setUp(self):
        self.gt = load("gen_tokens", "gen-tokens.py")
        self.tokens = json.loads((REPO / "design/tokens.json").read_text())

    def test_valid(self):
        self.assertEqual(self.gt.validate(self.tokens), [])

    def test_increase_contrast_variants(self):
        # Settings > Accessibility > Increase contrast: nodes with a `contrast` variant switch on Tokens.increaseContrast
        qml = self.gt.gen_qml(self.tokens, self.gt.collect_colors(self.tokens))
        self.assertIn("property bool increaseContrast: false", qml)
        self.assertRegex(qml, r"property color separator: increaseContrast \? \(dark \? ")
        self.assertRegex(qml, r"property color labelPrimary: dark \? ")   # no variant: unchanged
        self.assertNotIn("labelSecondaryContrast", qml)                  # the variant is not a colour of its own

    def test_rejects_bad_accent(self):
        t = json.loads(json.dumps(self.tokens))
        t["color"]["accent"]["default"] = "chartreuse"
        self.assertTrue(self.gt.validate(t))

    def test_generates_all_outputs(self):
        with tempfile.TemporaryDirectory() as td:
            self.assertEqual(self.gt.main(["--out", td]), 0)
            out = Path(td)
            for rel in ("qml/ShelfKit/Tokens.qml", "cpp/shelf_tokens.h", "kwin/shelf-glass.conf",
                        "gtk3/Shelf/gtk.css", "gtk3/Shelf-Dark/gtk.css", "gtk4/gtk.css", "gtk4/gtk-dark.css", "kvantum/Shelf/Shelf.kvconfig", "kvantum/Shelf/Shelf.svg", "kvantum/ShelfDark/ShelfDark.svg",
                        "colorschemes/ShelfLight.colors", "colorschemes/ShelfDark.colors"):
                self.assertTrue((out / rel).stat().st_size > 50, rel)
            qml = (out / "qml/ShelfKit/Tokens.qml").read_text()
            self.assertIn('"#d9000000"', qml)              # label.primary light = black @ .85
            g = json.loads((REPO / "design/tokens.json").read_text())["glass"]
            self.assertIn(f"{g['tintAlphaBase']} + {g['tintAlphaRange']} * glassOpacity", qml)
            radius = json.loads((REPO / "design" / "tokens.json").read_text(encoding="utf-8"))["shape"]["windowRadius"]
            self.assertIn(f"readonly property real windowRadius: {radius}", qml)
            self.assertIn(f"WindowRadius={radius}", (out / "kwin/shelf-glass.conf").read_text())
            # every family a font token references must be declared (else QML silently falls back to Noto Sans)
            import re as _re
            for fam in set(_re.findall(r"family: (\w+),", qml)):
                self.assertIn(f"property string {fam}:", qml, fam)

    def test_mission_control_tokens(self):
        # the KWin effect gets its own token object; Dark/Light values must both be present
        qml = self.gt.gen_mc_qml(self.tokens, self.gt.collect_colors(self.tokens))
        mc = self.tokens["metrics"]["missionControl"]
        self.assertIn(f"readonly property real thumbHeight: {mc['thumbHeight']}", qml)
        self.assertIn("property bool dark: true", qml)
        self.assertRegex(qml, r'readonly property color band: dark \? "#[0-9a-f]{2}000000" : "#[0-9a-f]{2}ffffff"')
        self.assertNotIn("$", qml)

    def test_hud_tokens(self):
        hud = self.tokens["metrics"]["hud"]
        self.assertEqual(hud["steps"], 16)
        self.assertEqual(self.tokens["glass"]["surfaces"]["shelf-hud"], hud["radius"])   # rounded rect, not capsule
        self.assertLess(hud["barX"] + hud["barRightInset"], hud["width"])

    def test_window_chrome_tokens(self):
        cpp = self.gt.gen_cpp(self.tokens, self.gt.collect_colors(self.tokens))
        sh = self.tokens["shadow"]["active"]
        self.assertIn(f"inline constexpr Shadow shadow_active{{{self.gt.cf(sh['x'])}, {self.gt.cf(sh['y'])}, "
                      f"{self.gt.cf(sh['sigma'])}, {self.gt.cf(sh['a']['light'])}, {self.gt.cf(sh['a']['dark'])}}};", cpp)
        for name in ("trafficGlass_close_top_light", "trafficGlass_zoom_glyph_dark", "trafficGlass_disabled_rim_light",
                     "titlebar_light", "titleText_active_light", "windowOutline_dark", "windowHighlight_dark"):
            self.assertIn(f"inline constexpr Rgba {name}{{", cpp)
        self.assertIn("trafficHoverScale", cpp)
        t = json.loads(json.dumps(self.tokens))
        del t["color"]["trafficGlass"]["zoom"]["arcTop"]
        self.assertTrue(self.gt.validate(t))
        t = json.loads(json.dumps(self.tokens))
        t["shadow"]["inactive"]["sigma"] = 0
        self.assertTrue(self.gt.validate(t))

    def test_kwin_motion_from_tokens(self):
        import configparser
        m = self.tokens["motion"]
        cp = configparser.RawConfigParser()
        cp.optionxform = str
        cp.read_string(self.gt.gen_kwin_motion(self.tokens))
        wm = "Effect-org.shelf.windowmotion"
        self.assertEqual(cp.get("Plugins", "org.shelf.windowmotionEnabled"), "true")
        self.assertEqual(cp.get("Plugins", "scaleEnabled"), "false")       # windowmotion replaces it
        for key, token in (("OpenDuration", "windowOpenMs"), ("OpenFadeDuration", "windowOpenFadeMs"), ("CloseDuration", "windowCloseMs"),
                           ("InScale", "windowScaleFrom"), ("OutScale", "windowCloseScale")):
            self.assertEqual(float(cp.get(wm, key)), m[token])
        self.assertEqual(cp.get("Effect-shelf-genie", "Duration"), str(m["genieMs"]))
        self.assertEqual(cp.get("Effect-shelf-genie", "ScaleDuration"), str(m["genieScaleMs"]))
        self.assertEqual(cp.get("Plugins", "shelf-genieEnabled"), "true")
        self.assertEqual(cp.get("Plugins", "squashEnabled"), "false")      # shelf-genie replaces squash
        self.assertEqual(cp.get("Plugins", "magiclampEnabled"), "false")   # ... and magiclamp

    def test_tracking_from_hig(self):
        ty = self.tokens["typography"]
        self.assertAlmostEqual(self.gt.tracking_px(ty, 13), -0.078)   # HIG: 13 pt -> -6/1000 em
        self.assertAlmostEqual(self.gt.tracking_px(ty, 11), 0.066)
        self.assertEqual(self.gt.tracking_px({}, 13), 0.0)

    def test_flatten(self):
        self.assertEqual(self.gt.flatten_over((0, 0, 0, 0.5), (255, 255, 255, 1)), (128, 128, 128))


class ShelfAssets(unittest.TestCase):
    def setUp(self):
        self.td = Path(tempfile.mkdtemp())
        env = {"SHELF_ASSETS": "pack", "SHELF_FONT_DIR": "fonts", "SHELF_ICON_DIR": "icons",
               "SHELF_SOUND_DIR": "sounds/shelf", "SHELF_FONTCONF": "fc/60-shelf.conf"}
        self._old = {k: os.environ.get(k) for k in env}
        for k, v in env.items():
            os.environ[k] = str(self.td / v)
        self.sa = load("shelf_assets", "shelf_assets.py")
        self.src = self.td / "src"
        (self.src / "symbols").mkdir(parents=True)
        (self.src / "SF-Pro-Text-Regular.otf").write_bytes(b"OTTO fake font")
        (self.src / "SFMono-Regular.otf").write_bytes(b"OTTO fake mono")
        (self.src / "symbols" / "gearshape.fill.svg").write_text("<svg/>")
        (self.src / "README.txt").write_text("ignored")

    def tearDown(self):
        for k, v in self._old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        shutil.rmtree(self.td, ignore_errors=True)

    def test_classify(self):
        c = self.sa.classify
        self.assertEqual(c(Path("x/System Settings.icns")), ("icons", "system-settings"))
        self.assertEqual(c(Path("x/AppStore.icns")), ("icons", "app-store"))
        self.assertEqual(c(Path("x/golden-gate-dynamic.heic")), ("wallpapers", "golden-gate"))
        self.assertEqual(c(Path("x/wallpapers/golden-gate-bridge-sunset.jpg")), ("wallpapers", "golden-gate-bridge-sunset"))
        self.assertIsNone(c(Path("x/wallpapers/golden-gate-light-6k.png")))   # renders of the HEIC: not wallpapers
        ww = self.src / "wallpapers" / "golden-gate"
        ww.mkdir(parents=True)
        (ww / "SOURCES.md").write_text("")
        self.assertIsNone(c(ww / "golden-gate-light.png"))                  # a SOURCES.md doesn't make it an icon set
        self.assertEqual(c(Path("x/cursors/wait-03.png")), ("cursors", "wait-03"))
        self.assertEqual(c(Path("x/SF-Pro.dmg")), ("fonts-dmg", "SF-Pro"))
        self.assertIsNone(c(Path("x/notes.txt")))

    def test_ready_made_xcursor_theme(self):
        # an extracted Xcursor theme (no extension, "Xcur" magic) is copied into the Shelf theme as is
        cur = self.src / "macOS27" / "cursors"
        cur.mkdir(parents=True)
        (cur / "default").write_bytes(b"Xcur" + bytes(12))
        (cur / "pointer").write_bytes(b"Xcur" + bytes(12))
        (cur / "notes").write_bytes(b"not a cursor")
        self.assertEqual(self.sa.classify(cur / "default"), ("xcursors", "default"))
        self.assertIsNone(self.sa.classify(cur / "notes"))
        self.assertEqual(self.sa.cmd_import(self.src, False), 0)
        theme = self.td / "icons" / "Shelf" / "cursors"
        self.assertEqual((theme / "default").read_bytes()[:4], b"Xcur")
        self.assertTrue((theme / "pointer").is_file() and not (theme / "pointer").is_symlink())

    def test_mydockfinder_pack(self):
        icons = self.src / "pack" / "icons"
        icons.mkdir(parents=True)
        (icons / "config.ini").write_text("[icons]\n")
        try:
            from PIL import Image  # noqa: F401
        except ImportError:
            self.skipTest("Pillow not installed")
        from PIL import Image
        for n in ("explorer", "winstore.app", "Trash_Full", "explorer_dark", "steam"):
            Image.new("RGBA", (256, 256), (10, 120, 255, 255)).save(icons / f"{n}.png")
        c = self.sa.classify
        self.assertEqual(c(icons / "explorer.png"), ("icons", "finder"))
        self.assertEqual(c(icons / "winstore.app.png"), ("icons", "app-store"))
        self.assertEqual(c(icons / "Trash_Full.png"), ("icons", "trash-full"))
        self.assertEqual(c(icons / "explorer_dark.png"), ("icons", "finder-dark"))
        self.assertIsNone(c(icons / "steam.png"))           # third-party Windows apps are skipped
        self.assertIsNone(c(self.src / "elsewhere" / "icons" / "explorer.png"))  # needs the pack's config.ini
        dpack = self.src / "Tahoe 26 Dark" / "icons"
        dpack.mkdir(parents=True)
        (dpack / "config.ini").write_text("")
        self.assertEqual(c(dpack / "Safari.png"), None)
        self.assertEqual(c(dpack / "Terminal.png"), ("icons", "terminal-dark"))
        self.assertEqual(self.sa.cmd_import(self.src / "pack", False), 0)
        m = self.sa.load_manifest()
        self.assertEqual(m["icons/finder"].status, "converted")
        self.assertTrue((self.td / "icons" / "Shelf" / "64x64" / "apps" / "shelf-app-store.png").exists())

    def test_duplicate_sources_in_one_pack_are_not_refusals(self):
        # A pack often has the same asset twice (collected/ and a MyDockFinder theme): the first in sorted path order
        # wins, the rest are reported as duplicates, and the import still succeeds (exit 0).
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("Pillow not installed")
        pack = self.src / "dups"
        a = pack / "a" / "icons"; b = pack / "b" / "icons"
        for d, colour in ((a, (255, 0, 0, 255)), (b, (0, 255, 0, 255))):
            d.mkdir(parents=True)
            (d / "SOURCES.md").write_text("x")
            Image.new("RGBA", (64, 64), colour).save(d / "finder.png")
        self.assertEqual(self.sa.cmd_import(pack, False), 0)
        m = self.sa.load_manifest()
        self.assertEqual(m["icons/finder"].sha256, self.sa.sha256(a / "finder.png"))
        # re-importing the same pack is still clean
        self.assertEqual(self.sa.cmd_import(pack, False), 0)

    def test_user_pictures(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("Pillow not installed")
        pics = self.src / "user-pictures" / "catalina"
        pics.mkdir(parents=True)
        Image.new("RGB", (300, 200), (200, 30, 30)).save(pics / "Red Rose.tif")
        Image.new("RGB", (64, 64), (30, 30, 200)).save(pics / "8ball.png")
        (pics.parent / "SOURCES.md").write_text("where they came from")
        self.assertEqual(self.sa.classify(pics / "Red Rose.tif"), ("user-pictures", "red-rose"))
        self.assertIsNone(self.sa.classify(pics.parent / "SOURCES.md"))
        self.assertIsNone(self.sa.classify(self.src / "elsewhere" / "Owl.tif"))
        self.assertEqual(self.sa.cmd_import(self.src, False), 0)
        m = self.sa.load_manifest()
        self.assertEqual(m["user-pictures/red-rose"].status, "converted", m["user-pictures/red-rose"].note)
        out = self.td / "pack" / "user-pictures" / "red-rose.png"
        with Image.open(out) as im:   # square PNG, the Setup Assistant / SDDM size
            self.assertEqual(im.size, (512, 512))
            self.assertEqual(im.format, "PNG")
        self.assertTrue((self.td / "pack" / "user-pictures" / "8ball.png").exists())

    def test_import_manifest_and_check(self):
        self.assertEqual(self.sa.cmd_import(self.src, False), 0)
        m = self.sa.load_manifest()
        self.assertIn("fonts/SF-Pro-Text-Regular.otf", m)
        self.assertEqual(len(m["fonts/SFMono-Regular.otf"].sha256), 64)
        self.assertTrue((self.td / "fonts" / "SF-Pro-Text-Regular.otf").exists())
        fc = (self.td / "fc/60-shelf.conf").read_text()
        self.assertIn("<family>-apple-system</family>", fc)
        self.assertIn("hintslight", fc)
        self.assertIn("<family>ui-rounded</family><prefer><family>SF Pro Rounded</family>", fc)
        r = self.sa.status_report(m)
        self.assertNotIn("font: SF Pro", r["missing_required"])
        self.assertNotIn("font: SF Mono", r["missing_required"])
        self.assertIn("cursor: default", r["missing_required"])

    def test_refuses_silent_swap(self):
        self.sa.cmd_import(self.src, False)
        (self.src / "SF-Pro-Text-Regular.otf").write_bytes(b"OTTO swapped")
        self.assertEqual(self.sa.cmd_import(self.src, False), 1)
        self.assertEqual(self.sa.cmd_import(self.src, True), 0)

    def test_detects_tamper(self):
        self.sa.cmd_import(self.src, False)
        (self.td / "pack/raw/fonts/SFMono-Regular.otf").write_bytes(b"tampered")
        r = self.sa.status_report(self.sa.load_manifest())
        self.assertTrue(any("SHA-256 changed" in a for a in r["altered"]))

    @unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg not installed")
    def test_sound_conversion(self):
        wav = self.src / "Screenshot.wav"
        subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "sine=d=0.2", str(wav)], check=True)
        self.sa.cmd_import(self.src, False)
        e = self.sa.load_manifest()["sounds/screenshot"]
        self.assertEqual(e.status, "converted", e.note)
        self.assertTrue(any(o.endswith("shelf-screenshot.oga") for o in e.outputs))


class FirstRun(unittest.TestCase):
    def setUp(self):
        spec = importlib.util.spec_from_file_location("shelf_firstrun", REPO / "session" / "shelf-firstrun",
                                                      loader=importlib.machinery.SourceFileLoader("shelf_firstrun", str(REPO / "session" / "shelf-firstrun")))
        self.fr = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.fr)

    def test_kwinrc_conflicts(self):
        with tempfile.TemporaryDirectory() as td:
            rc = Path(td) / "kwinrc"
            self.assertEqual(self.fr.kwinrc_conflicts(rc), [])            # no file: nothing to report
            rc.write_text("[Plugins]\nblurEnabled=true\nshelf-glassEnabled=true\n\n"
                          "[org.kde.kdecoration2]\nlibrary=org.kde.breeze\n[Desktops]\nNumber=4\n")
            c = self.fr.kwinrc_conflicts(rc)
            self.assertEqual(len(c), 2, c)
            self.assertTrue(any("blurEnabled=true" in x for x in c))
            self.assertTrue(any("org.kde.breeze" in x for x in c))
            before = rc.read_text()
            self.fr.kwinrc_conflicts(rc)
            self.assertEqual(rc.read_text(), before)                      # never rewrites the owner's file

    def test_lockscreen_override(self):
        with tempfile.TemporaryDirectory() as td:
            rc = Path(td) / "plasmashellrc"
            self.assertIsNone(self.fr.lockscreen_override(rc))
            rc.write_text("[PlasmaViews][Panel 2]\nfloating=1\n")
            self.assertIsNone(self.fr.lockscreen_override(rc))
            rc.write_text("[Shell]\nShellPackage=org.kde.plasma.desktop\n")
            self.assertEqual(self.fr.lockscreen_override(rc), "org.kde.plasma.desktop")

    def test_shortcut_conflicts(self):
        with tempfile.TemporaryDirectory() as d:
            rc = Path(d) / "kglobalshortcutsrc"
            self.assertEqual(len(self.fr.shortcut_conflicts(rc)), 1)          # no file: KWin default Meta+D
            rc.write_text("[kwin]\nShow Desktop=Meta+D,Meta+D,Peek at Desktop\n")
            self.assertIn("Meta+F3", self.fr.shortcut_conflicts(rc)[0])
            rc.write_text("[kwin]\nShow Desktop=Meta+F3,Meta+D,Peek at Desktop\n")
            self.assertEqual(self.fr.shortcut_conflicts(rc), [])


class TerminalLook(unittest.TestCase):
    """session/fastfetch + tools/gen-blockfont.py: the logo is exactly as tall as the stats, and every character it
    uses is drawn by Shelf's block font (otherwise SF Mono's own block glyphs stripe it)."""
    @staticmethod
    def logos():   # disc.txt: Shelf's mark, in a build without apple-assets, whose sources don't have the other either
        return [n for n in ("apple.txt", "disc.txt") if (REPO / "session/fastfetch" / n).exists()]

    def test_logo_height_matches_modules(self):
        import re
        cfg = (REPO / "session/fastfetch/config.jsonc").read_text(encoding="utf-8")
        modules = re.findall(r'"type":\s*"(\w+)"', cfg.split('"modules"', 1)[1])
        for name in self.logos():
            logo = (REPO / "session/fastfetch" / name).read_text(encoding="utf-8").rstrip("\n").split("\n")
            self.assertEqual(len(logo), len(modules), (len(logo), modules))
            self.assertEqual(len({len(l) for l in logo}), 1, "ragged logo lines")

    @unittest.skipUnless(shutil.which("fish"), "fish not installed")
    def test_the_only_graphics_are_named(self):
        with tempfile.TemporaryDirectory() as td:
            for cards, want in ((["0x030000"], "none"), (["0x030000", "0x030200"], "integrated"), ([], "none")):
                pci = Path(tempfile.mkdtemp(dir=td))
                for i, c in enumerate([*cards, "0x020000"]):
                    (pci / str(i)).mkdir()
                    (pci / str(i) / "class").write_text(c + "\n")
                r = subprocess.run(["fish", "-N", "-i", "-c", "source session/fish/shelf.fish; __shelf_ff_config session/fastfetch/config.jsonc"], cwd=REPO,
                                   capture_output=True, text=True, env={"PATH": "/usr/bin", "HOME": td, "SHELF_TERMINAL": "1", "SHELF_PCI": str(pci)})
                gpu = next(m for m in json.loads(r.stdout)["modules"] if m["type"] == "gpu")
                self.assertEqual(gpu["hideType"], want, cards)

    def test_one_greeting_beside_the_distributions(self):
        """CachyOS' own fish greeting is a plain fastfetch: it doesn't come on top of Shelf's"""
        import pty
        if not shutil.which("fish"):
            self.skipTest("fish not installed")
        with tempfile.TemporaryDirectory() as td:
            t = Path(td)
            (t / "bin").mkdir()
            (t / "bin/fastfetch").write_text(f'#!/bin/sh\necho "$# $1" >> {t}/calls\n')
            (t / "bin/fastfetch").chmod(0o755)
            shutil.copytree(REPO / "session/fastfetch", t / "share/shelf/fastfetch")
            (t / "share/fish/vendor_conf.d").mkdir(parents=True)
            shutil.copy(REPO / "session/fish/shelf.fish", t / "share/fish/vendor_conf.d")
            for own, calls in (("fastfetch", 1), ("fastfetch -c mine", 2)):
                (t / "calls").write_text("")
                script = f"set PATH {t}/bin $PATH; source {t}/share/fish/vendor_conf.d/shelf.fish; function fish_greeting; {own}; end; fish_greeting; echo ran; emit fish_prompt; type -t fastfetch"
                a, b = pty.openpty()
                r = subprocess.Popen(["fish", "-N", "-i", "-c", script], cwd=REPO, stdin=b, stdout=b, stderr=subprocess.PIPE, text=True,
                                     env={"PATH": "/usr/bin", "HOME": td, "TERM": "xterm-256color", "SHELF_TERMINAL": "1"})
                r.wait(20)
                said = os.read(a, 65536).decode()
                os.close(a), os.close(b), r.stderr.close()
                self.assertEqual(len((t / "calls").read_text().splitlines()), calls, said)
                self.assertIn("ran", said)
                self.assertRegex(said, r"file\s*$")   # typed by hand it is the program again

    def test_image_logo_height_matches_modules(self):
        """shelf.fish sizes the image logo (Shelf Terminal) to the info block: lines and --logo-height agree."""
        import re
        cfg = (REPO / "session/fastfetch/config.jsonc").read_text(encoding="utf-8")
        modules = re.findall(r'"type":\s*"(\w+)"', cfg.split('"modules"', 1)[1])
        fish = (REPO / "session/fish/shelf.fish").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r"set -l lines (\d+)", fish).group(1)), len(modules))
        self.assertEqual(int(re.search(r"--logo-height (\d+)", fish).group(1)), len(modules))
        self.assertIn("TERM_PROGRAM\" = Shelf_Terminal", fish)
        self.assertIn("--logo $__shelf_ff/apple.txt", fish)   # the block-art fallback stays the default

    def test_block_font_covers_logo(self):
        try:
            from fontTools.ttLib import TTFont
        except ImportError:
            self.skipTest("fonttools not installed")
        bf = load("gen_blockfont", "gen-blockfont.py")
        with tempfile.TemporaryDirectory() as td:
            out = Path(td) / "b.ttf"
            bf.main(str(out))
            cmap = TTFont(out).getBestCmap()
        logo = "".join((REPO / "session/fastfetch" / n).read_text(encoding="utf-8") for n in self.logos())
        missing = {hex(ord(ch)) for ch in logo if ch not in " \n" and ord(ch) not in cmap}
        self.assertEqual(missing, set())
        self.assertEqual(len([c for c in cmap if 0x1FB00 <= c <= 0x1FB3B]), 60)


if __name__ == "__main__":
    unittest.main()
