"""tools/check-free-packages.py finds Apple's files by content, and nothing outside apple-assets/ and design/reference*/ is Apple's."""
import importlib.util
import io
import re
import struct
import subprocess
import tempfile
import unittest
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("check_free", REPO / "tools/check-free-packages.py")
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)

BLOB = "M10 10C12 4 30 4 32 10L40 22Q44 30 36 34L30 48C22 52 14 50 12 44L6 30Q2 20 10 10ZM18 18L26 18L26 28L18 28Z"


def scaled(k, dx):
    return check.NUMBER.sub(lambda m: f"{float(m[0]) * k + dx:.2f}", BLOB)


def picture(size, tone=0):
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (256, 256))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((20, 20, 236, 236), 50, fill=(40 + tone, 90, 200, 255))
    for i in range(6):
        d.ellipse((40 + 30 * i, 40 + (i * 53) % 130, 78 + 30 * i, 90 + (i * 53) % 130), fill=(255 - 30 * i, 200, 40 * i, 255))
    out = io.BytesIO()
    im.resize((size, size), Image.Resampling.LANCZOS).save(out, "PNG")
    return out.getvalue()


class Finds(unittest.TestCase):
    def setUp(self):
        self.apple = check.Apple.__new__(check.Apple)
        self.apple.files = {check.sha(b"x" * 100)}
        self.apple.shapes = {check.outline_hash(check.outline(BLOB))}
        self.apple.pictures = [check.picture_hash(picture(256))]
        self.apple.outlines = {}

    def kinds(self, name, data):
        return self.apple.kinds(name, data, set())

    def test_files_shapes_pictures(self):
        self.assertEqual(self.kinds("/a", b"x" * 100), {"file"})
        self.assertEqual(self.kinds("/a.svg", f'<svg><path d="{scaled(4, 12)}"/></svg>'.encode()), {"shape"})
        self.assertEqual(self.kinds("/a.qml", ('path: "' + scaled(1, 0) + '"').encode()), {"shape"})
        self.assertEqual(self.kinds("/a.png", picture(128)), {"picture"})
        self.assertEqual(self.kinds("/usr/share/shelf/icons/16/a.png", b"y" * 100), {"icons"})
        self.assertEqual(self.kinds("/a.oga", b"y" * 100), {"sound"})
        self.assertEqual(self.kinds("/a.otf", b"OTTO" + "SF Pro".encode("utf-16-be") + bytes(80)), {"font"})
        self.assertEqual(self.kinds("/a.svg", b'<svg><path d="M3 3h18v18H3zM5 5h14v14H5zM7 7h10v10H7zM9 9h6v6H9z"/></svg>'), set())

    def test_near_misses_with_the_files_at_hand(self):
        self.apple.shapes = set()
        o = check.outline(BLOB)
        self.apple.outlines = {len(o): [o]}
        self.assertEqual(self.kinds("/a.svg", f'<path d="{scaled(3.37, 1.1)}"/>'.encode()), {"shape"})

    def test_inside_programs(self):
        svg = f'<svg viewBox="0 0 50 50"><path d="{BLOB}"/></svg>'.encode()
        self.assertEqual(self.kinds("/lib.so", b"\x7fELF" + bytes(64) + struct.pack(">I", len(svg)) + zlib.compress(svg) + bytes(64)), {"shape inside"})
        self.assertEqual(self.kinds("/lib.so", b"\x7fELF" + bytes(64) + picture(128) + bytes(64)), {"picture inside"})
        self.assertIn("shape", self.kinds("/lib.so", b"\x7fELF" + bytes(64) + BLOB.replace("C", " C").encode("utf-16-le") + bytes(64)))   # compiled QML
        if check.zstd:
            self.assertEqual(self.kinds("/lib.so", b"\x7fELF" + bytes(64) + check.zstd.compress(svg) + bytes(64)), {"shape inside"})

    def test_names_of_the_owner(self):
        words = {"Robinson", "/home/rob"}
        for data in (b"by Robinson.", "Robinson-5G".encode("utf-16-le"), b"x" + "at robinson's".encode("utf-16-le"), b"/home/rob/x"):
            self.assertTrue(check.about_this_computer(data, words), data)
        for data in (b"Robinsons", b"/home/robert", "Robin".encode("utf-16-le")):
            self.assertFalse(check.about_this_computer(data, words), data)

    def test_paths(self):
        self.assertEqual(check.points("M1 1h2v2H1z m5 5l1 0"), [(1, 1), (3, 1), (3, 3), (1, 3), (6, 6), (7, 6)])
        self.assertEqual(check.points("M0 0a1 1 0 01 2 2A1 1 0 1 0 5 5"), [(0, 0), (2, 2), (5, 5)])
        self.assertIsNone(check.points("M1 2 3"))


class Sources(unittest.TestCase):
    def test_what_goes_out_with_the_packages(self):
        spec = importlib.util.spec_from_file_location("clean_sources", REPO / "tools/dev/vm/clean-sources.py")
        clean = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(clean)
        words = [(clean.word("Robinson"), "Home")]
        with tempfile.TemporaryDirectory() as t:
            for name in (*(n for n in clean.OUT if n != "docs/images"), "docs/images/a.png", "docs/rollback.md", "a.cpp", "data/words.txt"):
                Path(t, name).parent.mkdir(parents=True, exist_ok=True)
                Path(t, name).write_text("Robinson-5G, Robinsons\\nRobinson")
            clean.clean(Path(t), words)
            left = {str(p.relative_to(t)): p.read_text() for p in Path(t).rglob("*") if p.is_file()}
        self.assertEqual(set(left), {"docs/rollback.md", "a.cpp", "data/words.txt", "README.md"})
        self.assertEqual(left["a.cpp"], "Home-5G, Robinsons\\nHome")
        self.assertEqual(left["data/words.txt"], "Robinson-5G, Robinsons\\nRobinson")
        self.assertIn("GNU General Public License, version 3", left["README.md"])

    def test_the_readme(self):
        text = (REPO / "packaging/test-release/README.txt").read_text()
        for needed in ("GNU General Public License, version 3", "source/shelf-@VERSION@-source.tar.gz", "shelf-uninstall --apply", "shelf-report", "Ctrl + Alt + F3", "bash install.sh"):
            self.assertIn(needed, text)
        self.assertLessEqual(max(map(len, text.splitlines())), 130)


class Here(unittest.TestCase):
    @unittest.skipUnless((REPO / "apple-assets/symbols").is_dir(), "a checkout without Apple's files")
    def test_the_list_is_complete(self):
        known = check.Apple().files
        new = [str(p) for top in check.SOURCES for p in (REPO / top).rglob("*") if p.suffix.lower() in check.PICTURES | check.SOUNDS | {".svg"} and p.is_file()
               and p.stat().st_size > 64 and check.sha(p.read_bytes()) not in known]
        self.assertEqual(new, [], "run tools/check-free-packages.py --list")

    def test_nothing_of_apples_elsewhere(self):
        r = subprocess.run(["git", "-C", str(REPO), "ls-files", "-co", "--exclude-standard", "-z"], capture_output=True, text=True)
        names = r.stdout.split("\0") if r.returncode == 0 else [str(p.relative_to(REPO)) for d in ("shelfkit", "shell", "apps", "data", "session", "themes") for p in (REPO / d).rglob("*")]
        apple, bad = check.Apple(), {}
        for n in names:
            p = REPO / n
            if n and p.is_file() and not n.startswith(check.SOURCES) and p != check.LOGO and (kinds := apple.kinds("/" + n, p.read_bytes(), set())):
                bad[n] = kinds
        self.assertEqual(bad, {})


if __name__ == "__main__":
    unittest.main()
