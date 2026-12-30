"""What people read must be true without Apple's files too: no talk of placeholders, and no promise of fonts that aren't installed."""
import re
import subprocess
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TEXT = re.compile(r'\b(?:qsTr|tr|i18n)\(\s*u?"((?:[^"\\\\]|\\\\.)*)"')
WRONG = re.compile(r"placeholder|asset pack|\bSF (?:Pro|Mono)\b|\bstub\b|\bTODO\b|the owner", re.I)


class PlainWords(unittest.TestCase):
    def test_texts(self):
        seen, bad = 0, []
        for top in ("apps", "shell", "portal", "themes", "shelfkit"):
            for f in sorted((REPO / top).rglob("*")):
                if f.suffix not in (".qml", ".cpp", ".js", ".h") or "tests" in f.parts:
                    continue
                for text in TEXT.findall(f.read_text(encoding="utf-8")):
                    seen += 1
                    if WRONG.search(text):
                        bad.append(f"{f.relative_to(REPO)}: {text}")
        self.assertGreater(seen, 1000)
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
