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
        (bin_ / "gsettings").write_text(f'#!/bin/sh\ncase $1 in get) echo "\'$(cat {t}/gtk-theme)\'";; set) echo "$4" > {t}/gtk-theme;; esac\n')
        for f in ("flatpak", "gsettings"):
            (bin_ / f).chmod(0o755)
        self.gtk_theme = t / "gtk-theme"
        self.gtk_theme.write_text("Adwaita\n")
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

    def test_failure_rolls_back(self):
        self.put(".config/kdeglobals", "[KDE]\nSingleClick=true\n")
        (self.config / "Kvantum").mkdir()
        self.put(".config/gtk-3.0", "a file where the folder should be")
        before = self.tree()
        self.run_("enable", ok=False)
        self.assertEqual(self.tree(), before)


if __name__ == "__main__":
    unittest.main()
