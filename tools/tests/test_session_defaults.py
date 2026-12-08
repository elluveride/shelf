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
