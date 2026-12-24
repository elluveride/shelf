"""Every QML file parses. The ones no test loads broke unseen: a comment that swallowed a brace in the login splash put
KDE's own splash on every login for two weeks."""
import os
import subprocess
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
QMLFORMAT = Path("/usr/lib/qt6/bin/qmlformat")
SKIP = {"build", ".git", ".venv", "src", "pkg"}   # src, pkg: makepkg's
BROKEN = "lockscreen/tests/broken"                # broken on purpose


def qml_files():
    for root, dirs, files in os.walk(REPO):
        dirs[:] = [d for d in dirs if d not in SKIP or (d == "src" and "packaging" not in root)]
        yield from (Path(root) / f for f in files if f.endswith(".qml") and BROKEN not in root)


def parses(path):
    return subprocess.run([QMLFORMAT, path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0


@unittest.skipUnless(QMLFORMAT.exists(), "no qmlformat")
class QmlSyntax(unittest.TestCase):
    def test_all_parse(self):
        files = list(qml_files())
        self.assertGreater(len(files), 200)
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            bad = [str(f.relative_to(REPO)) for f, ok in zip(files, pool.map(parses, files)) if not ok]
        self.assertEqual(bad, [])

    def test_notices_a_swallowed_brace(self):
        import tempfile
        with tempfile.NamedTemporaryFile("w", suffix=".qml") as f:
            f.write("import QtQuick\nItem {\n    Rectangle { width: 1 // note }\n}\n")
            f.flush()
            self.assertFalse(parses(f.name))


if __name__ == "__main__":
    unittest.main()
