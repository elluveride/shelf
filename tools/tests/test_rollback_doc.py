"""docs/rollback.md is read when nothing else works: every Shelf command, option, unit and file in it has to exist."""
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DOC = (REPO / "docs/rollback.md").read_text(encoding="utf-8")
CODE = "\n".join(re.findall(r"```sh\n(.*?)```", DOC, re.S))
PKGBUILD = (REPO / "packaging/arch/shelf/PKGBUILD").read_text(encoding="utf-8")
SOURCES = {"shelf-update": "tools/shelf-update", "shelf-uninstall": "tools/shelf-uninstall", "shelf-sleep-check": "tools/shelf-sleep-check", "shelf-record": "tools/shelf-record", "shelf-app-theme": "tools/shelf-app-theme",
           "shelf-zen": "tools/shelf_zen.py", "shelf-gpu-switch": "tools/gpu/shelf-gpu-switch",
           "shelf-firstrun": "session/shelf-firstrun", "startshelf": "session/startshelf"}


class RollbackDoc(unittest.TestCase):
    def test_commands_and_options_exist(self):
        used = set(re.findall(r"(?<![\w/.-])(shelf-(?:update|uninstall|record|sleep-check|app-theme|zen|gpu-switch|firstrun)|startshelf)\b", DOC))
        self.assertEqual(used, set(SOURCES))
        for name in used:
            self.assertTrue((REPO / SOURCES[name]).exists(), name)
            self.assertRegex(PKGBUILD, rf"/usr/bin/{name}\b")
        checked = 0
        for name, args in re.findall(r"^\s*(?:sudo )?(shelf-[a-z-]+) ([^#\n]*)", CODE, re.M):
            for option in re.findall(r"--[a-z]+|^[a-z]+", args):
                self.assertIn(option.lstrip("-"), (REPO / SOURCES[name]).read_text(encoding="utf-8"), f"{name} {option}")
                checked += 1
        self.assertGreater(checked, 8)

    def test_units_and_files_exist(self):
        units = set(re.findall(r"systemctl --user \S+ (shelf-\S+)", CODE))
        self.assertTrue(units)
        for unit in units:
            self.assertTrue((REPO / f"session/systemd/{unit}.service").exists(), unit)
        self.assertIn("/usr/share/shelf/keyd/base.conf", PKGBUILD)
        self.assertIn("StartLimitBurst=5", (REPO / "session/systemd/shelf-shell.service").read_text())

    def test_no_recursive_removal(self):
        self.assertNotRegex(CODE, r"pacman -Rn?s")   # would take KWin and the login screen along

    def test_text_console_chords_reach_the_console(self):
        """Physical Alt is Cmd, so Ctrl+Alt+Fn has to be sent as Ctrl+Alt explicitly; Ctrl+Super+Fn comes from the opt layer."""
        conf = (REPO / "keyd/base.conf").read_text()
        layer = re.search(r"^\[cmd\+control\]\n(.*?)^\[", conf, re.S | re.M)[1]
        for n in range(1, 8):
            self.assertRegex(layer, rf"(?m)^f{n} = C-A-f{n}$")
        self.assertIn("[opt:A]", conf)

    def test_links(self):
        slug = lambda h: re.sub(r"[^\w\- ]", "", h.lower()).replace(" ", "-")  # noqa: E731
        heads = {slug(h) for h in re.findall(r"^## (.*)$", DOC, re.M)}
        links = set(re.findall(r"\]\(#([^)]+)\)", DOC))
        self.assertEqual(len(links), 10)
        self.assertLessEqual(links, heads)


if __name__ == "__main__":
    unittest.main()
