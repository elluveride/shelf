"""The input method prototype (docs/input-method.md) sees every key and can block typing: no package may build, ship or start it."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class InputMethodOff(unittest.TestCase):
    def test_not_built_by_default_and_never_installed(self):
        self.assertRegex((ROOT / "CMakeLists.txt").read_text(), r"option\(SHELF_BUILD_INPUT_METHOD [^)]*\)\" OFF\)|option\(SHELF_BUILD_INPUT_METHOD .* OFF\)")
        self.assertNotRegex((ROOT / "tools/input-method/CMakeLists.txt").read_text(), r"(?m)^\s*install\s*\(")

    def test_nothing_shipped_turns_it_on(self):
        files = [ROOT / "install.sh", *(p for d in ("packaging", "session") for p in (ROOT / d).rglob("*") if p.is_file()
                                              and not re.search(r"^packaging/arch/[^/]+/(src|pkg)/", str(p.relative_to(ROOT))))]   # makepkg builds in there
        for f in files:
            text = f.read_text(errors="ignore")
            self.assertNotRegex(text, r"SHELF_BUILD_INPUT_METHOD|shelf-input-method", str(f))
            self.assertIsNone(re.search(r"(?m)^\s*InputMethod\s*=", text), str(f))


if __name__ == "__main__":
    unittest.main()
