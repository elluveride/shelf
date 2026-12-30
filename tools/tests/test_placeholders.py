"""tools/placeholders.py and tools/gen-cursors.py: Shelf's own wallpapers, sounds and pointers. The first runs while somebody waits for the
first login as well, perhaps on a computer with 3 GB."""
import importlib.util, os, struct, subprocess, sys, tempfile, unittest, wave
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def load(name, file):
    spec = importlib.util.spec_from_file_location(name, REPO / "tools" / file)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run(*args, own="/none"):
    return subprocess.run([sys.executable, REPO / "tools/placeholders.py", *map(str, args)], capture_output=True, text=True, env={**os.environ, "SHELF_OWN_ART": str(own)})


class Placeholders(unittest.TestCase):
    def test_wallpapers_last(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            (out / "sounds/alert.wav/x").mkdir(parents=True)   # one part that fails must not cost the others
            r = run("--out", out, "--size", "64x36")
            self.assertEqual(r.returncode, 1, r.stderr)        # and shelf-firstrun hears of it
            walls, sounds = sorted((out / "wallpapers").glob("*.png")), [p for p in (out / "sounds").glob("*.wav") if p.is_file()]
            self.assertEqual((len(walls), len(sounds)), (2, 13))
            # shelf-firstrun takes the wallpapers as the sign that everything is there
            self.assertGreater(min(p.stat().st_mtime_ns for p in walls), max(p.stat().st_mtime_ns for p in sounds))

    def test_whole_set_and_links_to_it(self):
        from PIL import Image, ImageStat
        with tempfile.TemporaryDirectory() as tmp:
            own, home = Path(tmp) / "own", Path(tmp) / "home"
            self.assertEqual(run("--own", own, "--size", "96x60").returncode, 0)
            self.assertEqual(len(list((own / "wallpapers").glob("*.jpg"))), 8)
            for light in (own / "wallpapers").glob("*-light.jpg"):
                mean = lambda p: ImageStat.Stat(Image.open(p).convert("L")).mean[0]
                self.assertGreater(mean(light), mean(light.with_name(light.name.replace("light", "dark"))) + 40, light.name)
            for f in (own / "sounds").glob("*.wav"):
                with wave.open(str(f)) as w:
                    n = w.getnframes()
                    data = struct.unpack(f"<{n}h", w.readframes(n))
                self.assertTrue(0.05 < n / w.getframerate() < 3, f.name)
                self.assertTrue(6000 < max(map(abs, data)) < 24000, f.name)     # heard, and never at full level
                self.assertLess(abs(data[-1]), 40, f.name)                      # no click at the end
            # with the packages' set a first login draws nothing
            self.assertEqual(run("--out", home, own=own).returncode, 0)
            self.assertEqual({p.resolve().name for p in (home / "wallpapers").glob("*.png")}, {"tide-light.jpg", "tide-dark.jpg"})
            self.assertFalse((home / "sounds").exists())

    def test_the_sounds_settings_offers(self):
        code = (REPO / "shell/backend/settings.cpp").read_text(encoding="utf-8").split("if (own)", 1)[1].split(";", 1)[0]
        offered = {w.split('")')[0] for w in code.split('QStringLiteral("')[1:]}
        self.assertEqual(len(offered), 8)
        self.assertEqual(offered | {"notification", "alert", "screenshot", "volume-tick", "trash", "login"}, set(load("placeholders", "placeholders.py").SOUNDS))

    def test_memory(self):   # all of it together took 4.9 GB on twelve processors
        code = ("import resource, sys; sys.path.insert(0, 'tools'); import placeholders as p; p.wallpaper(2560, 1600, True); "
                "print(resource.getrusage(resource.RUSAGE_SELF).ru_maxrss // 1024)")
        mb = int(subprocess.run([sys.executable, "-c", code], cwd=REPO, capture_output=True, text=True, check=True).stdout)
        self.assertLess(mb, 200)


class Pointers(unittest.TestCase):
    def test_theme(self):
        gen = load("gen_cursors", "gen-cursors.py")
        gen.SIZES = (24, 48)
        for name in ("default", "wait"):
            data = gen.xcursor(name)
            magic, header, _, count = struct.unpack_from("<4s3I", data)
            self.assertEqual((magic, header, count), (b"Xcur", 16, 2 * gen.frames(name)))
            end = 16 + 12 * count
            for i in range(count):
                kind, size, at = struct.unpack_from("<3I", data, 16 + 12 * i)
                self.assertEqual(at, end)
                head, kind2, size2, _, w, h, x, y, delay = struct.unpack_from("<9I", data, at)
                self.assertEqual((kind2, size2, w, h, delay), (kind, size, size, size, gen.DELAY if name == "wait" else 0))
                self.assertTrue(x < w and y < h)
                end = at + head + 4 * w * h
            self.assertEqual(end, len(data))
        # every name once, and those KWin and Qt ask for are there
        names = [n for k, v in gen.ALIASES.items() for n in (k, *v.split())]
        self.assertEqual(len(names), len(set(names)))
        self.assertLessEqual({"left_ptr", "size_ver", "size_hor", "size_bdiag", "size_fdiag", "size_all", "xterm", "pointing_hand", "openhand", "closedhand",
                              "crosshair", "wait", "progress", "not-allowed", "col-resize", "row-resize", "help", "dnd-move", "dnd-copy", "dnd-link"}, set(names))


if __name__ == "__main__":
    unittest.main()
