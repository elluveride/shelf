"""tools/placeholders.py runs while somebody waits for the first login, perhaps on a computer with 3 GB."""
import os, subprocess, sys, tempfile, unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


class Placeholders(unittest.TestCase):
    def test_wallpapers_last(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            (t / "bin").mkdir()
            (t / "bin/ffmpeg").write_text("#!/bin/sh\nexit 1\n")   # one part that fails must not cost the others
            (t / "bin/ffmpeg").chmod(0o755)
            r = subprocess.run([sys.executable, REPO / "tools/placeholders.py", "--out", t / "out", "--size", "64x36"], capture_output=True, text=True,
                               env={**os.environ, "PATH": f"{t}/bin:/usr/bin"})
            self.assertEqual(r.returncode, 1)   # and shelf-firstrun hears of it
            walls, icons = (sorted((t / "out" / d).glob("*.png")) for d in ("wallpapers", "icons"))
            self.assertEqual((len(walls), len(icons)), (2, 15))
            # shelf-firstrun takes the wallpapers as the sign that everything is there
            self.assertGreater(min(p.stat().st_mtime_ns for p in walls), max(p.stat().st_mtime_ns for p in icons))

    def test_letters_without_fonts(self):   # a fresh Arch has none of the fonts it looks for: the App Store's A and Terminal's >_ were missing
        code = ("import sys; sys.path.insert(0, 'tools'); import placeholders as p; p.FONT_DIR = p.Path('/nowhere'); p.Path.exists = lambda s: False; "
                "im = p.draw_icon(sys.argv[1]).convert('L').crop((300, 330, 724, 694)); print(im.getextrema()[1])")
        for icon in ("app-store", "terminal"):
            r = subprocess.run([sys.executable, "-c", code, icon], cwd=REPO, capture_output=True, text=True, check=True)
            self.assertGreater(int(r.stdout), 225, icon)

    def test_memory(self):   # all of it together took 4.9 GB on twelve processors
        code = ("import resource, sys; sys.path.insert(0, 'tools'); import placeholders as p; {}; "
                "print(resource.getrusage(resource.RUSAGE_SELF).ru_maxrss // 1024)")
        for call, most in (("p.wallpaper(2560, 1600, True)", 450), ("p.draw_icon('finder')", 300)):
            mb = int(subprocess.run([sys.executable, "-c", code.format(call)], cwd=REPO, capture_output=True, text=True, check=True).stdout)
            self.assertLess(mb, most, call)


if __name__ == "__main__":
    unittest.main()
