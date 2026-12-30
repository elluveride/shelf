"""shelf-app-theme in a throwaway home: what it changes, that undo leaves every byte as it was, and that a change made in
the meantime survives."""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
TOOL = ROOT / "tools/shelf-app-theme"


class AppTheme(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = pathlib.Path(self.tmp.name)
        self.home, share, styles, bin_ = t / "home", t / "share", t / "styles", t / "bin"
        for d in (self.home, styles, bin_):
            d.mkdir()
        subprocess.run([sys.executable, ROOT / "tools/gen-tokens.py", "--out", t / "gen"], check=True, stdout=subprocess.DEVNULL)
        for src, to in (("gtk3/Shelf", "themes/Shelf/gtk-3.0"), ("gtk3/Shelf-Dark", "themes/Shelf-Dark/gtk-3.0"), ("gtk4", "shelf/gtk-4.0"), ("kvantum", "Kvantum")):
            (share / to).parent.mkdir(parents=True, exist_ok=True)
            os.rename(t / "gen" / src, share / to)
        (styles / "libkvantum.so").touch()
        (bin_ / "flatpak").write_text("#!/bin/sh\nexit 1\n")
        # gsettings kept in a file: the real one would reach the session's dconf
        (bin_ / "gsettings").write_text(f'#!/bin/sh\ncase $1 in get) echo "\'$(cat {t}/$3)\'";; set) echo "$4" > {t}/$3;; esac\n')
        for f in ("flatpak", "gsettings"):
            (bin_ / f).chmod(0o755)
        self.gtk_theme = t / "gtk-theme"
        self.gtk_theme.write_text("Adwaita\n")
        self.buttons = t / "button-layout"
        self.buttons.write_text("appmenu:close\n")
        self.env = {"HOME": str(self.home), "PATH": f"{bin_}:/usr/bin:/bin", "SHELF_THEME_SHARE": str(share), "SHELF_QT_STYLES": str(styles)}
        self.config, self.data = self.home / ".config", self.home / ".local/share"
        self.put(".config/shelf/shell.conf", "[Appearance]\nmode=dark\n")

    def tearDown(self):
        self.tmp.cleanup()

    def put(self, name, text):
        p = self.home / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)
        return p

    def run_(self, *args, ok=True):
        r = subprocess.run([sys.executable, TOOL, *args], env=self.env, capture_output=True, text=True)
        self.assertEqual(r.returncode == 0, ok, r.stderr)
        return r.stdout

    def tree(self):
        return {str(p.relative_to(self.home)): p.read_text() for p in self.home.rglob("*") if p.is_file() and "shelf/backup" not in str(p)}

    def test_off_by_default(self):
        before = self.tree()
        self.assertFalse(json.loads(self.run_("status"))["enabled"])
        self.run_("sync", "light")
        self.run_("disable")
        self.assertEqual(self.tree(), before)

    def test_back_to_gnome_after_shelf(self):
        scheme, ini = pathlib.Path(self.tmp.name) / "color-scheme", self.config / "gtk-3.0/settings.ini"
        for before in (None, "[Settings]\ngtk-font-name=Cantarell 11\n", "[Settings]\ngtk-modules=colorreload-gtk-module\n"):
            with self.subTest(before):
                scheme.write_text("default\n")
                ini.unlink(missing_ok=True)
                if before:
                    self.put(".config/gtk-3.0/settings.ini", before)
                self.run_("remember")
                scheme.write_text("prefer-dark\n")   # the shell, and Plasma's kded
                self.put(".config/gtk-3.0/settings.ini", (before or "[Settings]\n").replace("gtk-modules=colorreload-gtk-module\n", "") + "gtk-modules=appmenu-gtk-module\ngtk-shell-shows-menubar=1\n")
                self.run_("remember")   # a second first login doesn't take Shelf's for his
                self.run_("enable")
                self.run_("leave")
                self.assertEqual(scheme.read_text().strip(), "default")
                self.assertEqual(ini.read_text() if ini.exists() else None, before)
                self.assertFalse((self.data / "shelf/before-shelf.json").exists())
        scheme.write_text("prefer-dark\n")
        self.run_("leave")   # nothing noted (an older Shelf): nothing guessed
        self.assertEqual(scheme.read_text().strip(), "prefer-dark")

    def test_header_bar_buttons_on_the_left(self):
        ini = self.config / "gtk-3.0/settings.ini"
        self.run_("enable")
        self.assertIn("gtk-decoration-layout=close,minimize,maximize:\n", ini.read_text())
        self.assertEqual(self.buttons.read_text().strip(), "close,minimize,maximize:")
        ini4 = self.config / "gtk-4.0/settings.ini"
        self.assertIn("gtk-decoration-layout=close,minimize,maximize:\n", ini4.read_text())
        # GTK 4's buttons are as tall as the bar: there the light is a round picture in the middle
        for css, light in ((self.data / "themes/Shelf-Dark/gtk-3.0/gtk.css", "button.titlebutton.close { background-image: linear-gradient"),
                           (self.config / "gtk-4.0/gtk.css", 'windowcontrols > button.close { background-image: url("data:image/svg+xml')):
            self.assertIn(light, css.read_text())
        self.run_("disable")
        self.assertFalse(ini.exists() or ini4.exists())
        self.assertEqual(self.buttons.read_text().strip(), "appmenu:close")

    def test_a_chosen_layout_stays(self):
        self.buttons.write_text("icon:minimize,close\n")
        self.run_("enable")
        self.run_("sync", "light")
        self.assertEqual(self.buttons.read_text().strip(), "icon:minimize,close")
        self.assertNotIn("decoration-layout", (self.config / "gtk-3.0/settings.ini").read_text())
        self.run_("disable")
        self.buttons.write_text("appmenu:close\n")
        self.put(".config/gtk-3.0/settings.ini", "[Settings]\ngtk-decoration-layout=menu:close\n")
        self.run_("enable")
        self.assertIn("gtk-decoration-layout=menu:close\n", (self.config / "gtk-3.0/settings.ini").read_text())
        self.assertEqual(self.buttons.read_text().strip(), "appmenu:close")
        self.run_("disable")
        # changed while it is on: stays, too
        (self.config / "gtk-3.0/settings.ini").unlink()
        self.run_("enable")
        self.buttons.write_text("close:\n")
        self.assertIn("GTK window buttons", self.run_("disable"))
        self.assertEqual(self.buttons.read_text().strip(), "close:")

    def test_turned_on_by_an_older_shelf(self):
        self.run_("enable")
        state = self.data / "shelf/app-theme.json"
        old = json.loads(state.read_text())
        old["changes"] = [c for c in old["changes"] if c.get("key") != "gtk-decoration-layout" and "setting" not in c]
        state.write_text(json.dumps(old))
        self.buttons.write_text("appmenu:close\n")
        ini, css = self.config / "gtk-3.0/settings.ini", self.data / "themes/Shelf-Dark/gtk-3.0/gtk.css"
        ini.write_text("".join(x for x in ini.read_text().splitlines(True) if "decoration" not in x))
        css.write_text("/* old */")
        self.run_("sync", "dark")
        self.assertIn("titlebutton", css.read_text())
        self.assertIn("gtk-decoration-layout=close", ini.read_text())
        self.run_("disable")
        self.assertEqual(self.buttons.read_text().strip(), "appmenu:close")
        self.assertFalse(css.exists() or ini.exists())

    def test_the_gtk4_file_comes_with_an_update(self):
        self.run_("enable")
        state, ini4 = self.data / "shelf/app-theme.json", self.config / "gtk-4.0/settings.ini"
        old = json.loads(state.read_text())
        old["changes"] = [c for c in old["changes"] if c.get("path") != str(ini4)]
        state.write_text(json.dumps(old))
        ini4.unlink()
        self.run_("sync", "dark")
        self.assertIn("gtk-decoration-layout=close", ini4.read_text())
        ini4.unlink()                                # taken out by hand: stays out
        self.buttons.write_text("appmenu:close\n")
        self.run_("sync", "dark")
        self.assertFalse(ini4.exists())
        self.assertEqual(self.buttons.read_text().strip(), "appmenu:close")

    def test_undo_restores_every_byte(self):
        self.put(".config/gtk-3.0/settings.ini", "[Settings]\ngtk-modules=appmenu-gtk-module\ngtk-shell-shows-menubar=1\n")
        self.put(".config/gtk-4.0/gtk.css", "@import 'mine.css';\nlabel { color: red; }\n")
        self.put(".config/kdeglobals", "[General]\nColorScheme=ShelfDark\n\n[KDE]\nwidgetStyle=Breeze\nSingleClick=false\n\n[WM]\na=1\n")
        self.put(".local/share/flatpak/overrides/global", "[Context]\nfilesystems=~/Games;xdg-config/gtk-3.0;\n\n[Environment]\nX=1\n")
        before = self.tree()
        self.run_("enable")
        self.assertTrue(json.loads(self.run_("status"))["enabled"])
        self.assertEqual(self.gtk_theme.read_text().strip(), "Shelf-Dark")
        ini = (self.config / "gtk-3.0/settings.ini").read_text()
        self.assertIn("gtk-theme-name=Shelf-Dark", ini)
        self.assertIn("gtk-modules=appmenu-gtk-module", ini)
        css = (self.config / "gtk-4.0/gtk.css").read_text()
        self.assertTrue(css.startswith("@import 'mine.css';"))   # an @import only counts at the top
        self.assertIn("window_bg_color #1e1e1e", css)
        self.assertIn("widgetStyle=kvantum", (self.config / "kdeglobals").read_text())
        self.assertIn("theme=ShelfDark", (self.config / "Kvantum/kvantum.kvconfig").read_text())
        over = (self.data / "flatpak/overrides/global").read_text()
        self.assertIn("~/Games;xdg-config/gtk-3.0;xdg-config/gtk-4.0:ro;", over)   # access he gave already isn't narrowed
        self.assertNotIn("gtk-3.0:ro", over)
        self.assertTrue((self.data / "themes/Shelf-Dark/gtk-3.0/gtk.css").exists())
        backup = pathlib.Path(json.loads(self.run_("status"))["backup"])
        self.assertEqual((backup / ".config/kdeglobals").read_text(), before[".config/kdeglobals"])
        self.run_("enable")   # again: nothing piles up
        self.run_("sync", "light")
        self.assertEqual((self.config / "gtk-4.0/gtk.css").read_text().count("shelf-app-theme */"), 2)
        self.run_("disable")
        self.assertEqual(self.tree(), before)
        self.assertEqual(self.gtk_theme.read_text().strip(), "Adwaita")

    def test_nothing_there_before(self):
        before = self.tree()
        self.run_("enable")
        self.run_("disable")
        self.assertEqual(self.tree(), before)
        self.assertEqual(sorted(p.name for p in self.config.iterdir()), ["shelf"])

    def test_follows_the_appearance(self):
        self.run_("enable")
        self.run_("sync", "light")
        self.assertEqual(self.gtk_theme.read_text().strip(), "Shelf")
        self.assertIn("gtk-theme-name=Shelf\n", (self.config / "gtk-3.0/settings.ini").read_text())
        self.assertIn("theme=Shelf\n", (self.config / "Kvantum/kvantum.kvconfig").read_text())
        self.assertIn("window_bg_color #f5f5f5", (self.config / "gtk-4.0/gtk.css").read_text())

    def test_later_changes_stay(self):
        self.put(".config/kdeglobals", "[KDE]\nwidgetStyle=Breeze\n")
        self.run_("enable")
        kde = self.config / "kdeglobals"
        kde.write_text(kde.read_text().replace("widgetStyle=kvantum", "widgetStyle=Fusion") + "\n[General]\nnew=1\n")
        self.gtk_theme.write_text("Orchis\n")
        css = self.config / "gtk-4.0/gtk.css"
        css.write_text(css.read_text() + "button { color: blue; }\n")
        self.run_("sync", "light")
        out = self.run_("disable")
        self.assertIn("widgetStyle", out)
        self.assertEqual(kde.read_text(), "[KDE]\nwidgetStyle=Fusion\n\n[General]\nnew=1\n")
        self.assertEqual(self.gtk_theme.read_text().strip(), "Orchis")
        self.assertEqual(css.read_text(), "button { color: blue; }\n")

    def test_symlinked_dotfiles_stay_links(self):
        real = self.put("dotfiles/kdeglobals", "[KDE]\nSingleClick=true\n")
        (self.config / "kdeglobals").symlink_to(real)
        self.run_("enable")
        self.assertTrue((self.config / "kdeglobals").is_symlink())
        self.assertIn("widgetStyle=kvantum", real.read_text())
        self.run_("disable")
        self.assertEqual(real.read_text(), "[KDE]\nSingleClick=true\n")

    def test_someone_elses_theme_is_never_replaced(self):
        self.put(".local/share/themes/Shelf/index.theme", "mine")
        before = self.tree()
        self.run_("enable", ok=False)
        self.assertEqual(self.tree(), before)

    def test_files_that_cant_be_read_as_text(self):
        """A gtk.css in another encoding: it must not leave the setting half on with no way to turn it off."""
        css = self.put(".config/gtk-4.0/gtk.css", "")
        css.write_bytes(b"/* caf\xe9 */\nlabel { color: red; }\n")
        ini = self.put(".config/gtk-3.0/settings.ini", "")
        ini.write_bytes(b"[Settings]\r\n# \xe9\r\ngtk-theme-name=Mine\r\n")
        self.run_("enable")
        self.assertIn(b"caf\xe9", css.read_bytes())
        self.run_("disable")
        self.assertEqual(css.read_bytes(), b"/* caf\xe9 */\nlabel { color: red; }\n")
        self.assertEqual(ini.read_bytes(), b"[Settings]\r\n# \xe9\r\ngtk-theme-name=Mine\r\n")
        self.assertFalse(json.loads(self.run_("status"))["enabled"])

    def test_locked_config(self):
        """Dotfiles that are links into a folder that can't be written (home-manager, a read-only mount)."""
        locked = self.home / "store"
        real = self.put("store/kdeglobals", "[KDE]\nSingleClick=true\n")
        (self.config / "kdeglobals").symlink_to(real)
        self.put(".config/gtk-3.0/settings.ini", "[Settings]\ngtk-theme-name=Mine\n")
        before = self.tree()
        locked.chmod(0o555)
        try:
            self.run_("enable", ok=False)
            self.assertEqual(self.tree(), before)
            self.assertFalse(json.loads(self.run_("status"))["enabled"])
        finally:
            locked.chmod(0o755)

    def test_one_file_that_fails_does_not_stop_the_undo(self):
        self.put(".config/kdeglobals", "[KDE]\nwidgetStyle=Breeze\n")
        self.put(".config/gtk-3.0/settings.ini", "[Settings]\ngtk-theme-name=Mine\n")
        before = self.tree()
        self.run_("enable")
        folder = self.config / "gtk-3.0"
        folder.chmod(0o555)
        try:
            self.run_("disable", ok=False)
            self.assertEqual((self.config / "kdeglobals").read_text(), "[KDE]\nwidgetStyle=Breeze\n")   # the others are undone
            self.assertFalse((self.config / "gtk-4.0").exists())
            self.assertFalse((self.data / "themes").exists())
            self.assertTrue(json.loads(self.run_("status"))["enabled"])   # and this one isn't forgotten
        finally:
            folder.chmod(0o755)
        self.run_("disable")
        self.assertEqual(self.tree(), before)

    def test_deleted_or_dangling_meanwhile(self):
        self.put(".config/kdeglobals", "[KDE]\nwidgetStyle=Breeze\n")
        self.run_("enable")
        (self.config / "kdeglobals").unlink()
        (self.config / "kdeglobals").symlink_to(self.home / "gone")
        (self.config / "gtk-4.0/gtk.css").unlink()
        self.run_("sync", "light")
        self.assertFalse((self.config / "gtk-4.0/gtk.css").exists())
        self.run_("disable")
        self.assertFalse((self.home / "gone").exists())

    def test_damaged_journal(self):
        self.put(".config/kdeglobals", "[KDE]\nwidgetStyle=Breeze\n")
        self.run_("enable")
        journal = self.data / "shelf/app-theme.json"
        journal.write_text("")
        r = subprocess.run([sys.executable, TOOL, "disable"], env=self.env, capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertNotIn("Traceback", r.stderr)
        self.assertIn("shelf/backup", r.stderr)   # says where the old files are

    def test_failure_rolls_back(self):
        self.put(".config/kdeglobals", "[KDE]\nSingleClick=true\n")
        (self.config / "Kvantum").mkdir()
        self.put(".config/gtk-3.0", "a file where the folder should be")
        before = self.tree()
        self.run_("enable", ok=False)
        self.assertEqual(self.tree(), before)


    # ---- Settings > Appearance > Font for other apps
    def choose(self, font="", fixed=""):
        lines = [f"{k}={v}\n" for k, v in (("font", font), ("fontFixed", fixed)) if v]
        self.put(".config/shelf/shell.conf", "[Appearance]\nmode=dark\n" + "".join(lines))
        self.run_("font")

    def fonts(self):
        t = pathlib.Path(self.tmp.name)
        for name, value in (("font-name", "Adwaita Sans 11"), ("monospace-font-name", "Adwaita Mono 11")):
            (t / name).write_text(value + "\n")
        return lambda name: (t / name).read_text().strip()

    def test_font_default_touches_nothing(self):
        before = self.tree()
        self.run_("font")
        self.assertEqual({k: v for k, v in self.tree().items() if ".app-font.lock" not in k}, before)

    def test_font_there_and_back(self):
        gnome = self.fonts()
        self.put(".config/kdeglobals", "[General]\nColorScheme=ShelfDark\nfont=Noto Sans,12,-1,5,400,0,0,0,0,0,0,0,0,0,0,1\n\n[KDE]\nSingleClick=false\n")
        self.put(".config/gtk-3.0/settings.ini", "[Settings]\ngtk-font-name=Cantarell 12\ngtk-modules=x\n")
        clean = lambda: {k: v for k, v in self.tree().items() if ".app-font.lock" not in k and "shell.conf" not in k}
        before = clean()
        self.choose("Open & Wide", "Hack")
        conf = (self.config / "fontconfig/conf.d/55-shelf-font.conf").read_text()
        import xml.etree.ElementTree as ET
        root = ET.fromstring(conf)
        got = {a.find("family").text: a.find("prefer/family").text for a in root.findall("alias")}
        self.assertEqual((got["sans-serif"], got["system-ui"], got["monospace"]), ("Open & Wide", "Open & Wide", "Hack"))
        self.assertNotIn("SF Pro", conf)
        kde = (self.config / "kdeglobals").read_text()
        self.assertIn("font=Open & Wide,12,", kde)   # the size he had
        self.assertIn("menuFont=Open & Wide,10,", kde)
        self.assertIn("fixed=Hack,10,", kde)
        self.assertIn("gtk-font-name=Open & Wide 12\n", (self.config / "gtk-3.0/settings.ini").read_text())
        self.assertEqual((gnome("font-name"), gnome("monospace-font-name")), ("Open & Wide 11", "Hack 11"))
        self.choose("Other")                          # from one to the next, and the fixed one back
        self.assertEqual((gnome("font-name"), gnome("monospace-font-name")), ("Other 11", "Adwaita Mono 11"))
        self.assertNotIn("fixed=", (self.config / "kdeglobals").read_text())
        self.choose()
        self.assertEqual(clean(), before)
        self.assertEqual(gnome("font-name"), "Adwaita Sans 11")

    def test_font_beside_the_theme(self):
        gnome = self.fonts()
        before = {k: v for k, v in self.tree().items()}
        self.run_("enable")
        self.choose("Hack")
        self.run_("disable")
        self.assertIn("gtk-font-name=Hack 11", (self.config / "gtk-3.0/settings.ini").read_text())
        self.choose()
        self.assertEqual({k: v for k, v in self.tree().items() if ".app-font.lock" not in k}, before)
        self.assertEqual(gnome("font-name"), "Adwaita Sans 11")

    def test_font_changed_elsewhere_stays(self):
        gnome = self.fonts()
        self.choose("Hack")
        (pathlib.Path(self.tmp.name) / "font-name").write_text("Mine 13\n")
        self.choose()
        self.assertEqual(gnome("font-name"), "Mine 13")

    def test_font_names_as_qt_writes_them(self):
        self.fonts()
        self.choose(r"\x5d0\x5d1 One")
        self.assertIn("<family>\u05d0\u05d1 One</family>", (self.config / "fontconfig/conf.d/55-shelf-font.conf").read_text())
        self.choose('"A, B"')                         # KDE's lists are split at commas: left alone there
        self.assertIn("<family>A, B</family>", (self.config / "fontconfig/conf.d/55-shelf-font.conf").read_text())
        self.assertFalse((self.config / "kdeglobals").exists())

    def test_font_somebody_elses_file(self):
        self.fonts()
        self.put(".config/fontconfig/conf.d/55-shelf-font.conf", "<fontconfig/>")
        self.put(".config/shelf/shell.conf", "[Appearance]\nfont=Hack\n")
        self.run_("font", ok=False)
        self.assertEqual((self.config / "fontconfig/conf.d/55-shelf-font.conf").read_text(), "<fontconfig/>")


if __name__ == "__main__":
    unittest.main()
