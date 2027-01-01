#!/usr/bin/env python3
"""shelf-phone-decode with real H.264 (made here with ffmpeg and libx264) and with broken ones. test_decode.py <shelf-phone-decode>"""
import mmap
import os
import random
import re
import select
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

BIN = sys.argv.pop(1)
W, H = 360, 780


def film(w=W, h=H, n=12, color="red", fps=30):
    """Pictures with start codes, each whole: [bytes]"""
    data = subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", f"color={color}:s={w}x{h}:r={fps}[a];color=white:s=60x60:r={fps}[b];[a][b]overlay=x=n*8:y=40", "-frames:v", str(n), "-pix_fmt", "yuv420p",
                           "-c:v", "libx264", "-profile:v", "baseline", "-tune", "zerolatency", "-g", "6", "-threads", "1", "-aud", "1", "-f", "h264", "-"], capture_output=True, check=True).stdout
    cut = [m.start() for m in re.finditer(rb"\x00\x00\x00\x01\x09", data)] + [len(data)]
    return [data[a:b] for a, b in zip(cut, cut[1:])]


class Decoder:
    def __init__(self, w=W, h=H, size=None):
        self.w, self.h = w, h
        fd = os.memfd_create("picture")
        os.ftruncate(fd, size or w * h * 4)
        self.memory = mmap.mmap(fd, size or w * h * 4)

        def three():
            os.dup2(fd, 3)
            os.set_inheritable(3, True)
        self.p = subprocess.Popen([BIN, str(w), str(h)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, close_fds=False, preexec_fn=three, env={}, bufsize=0)
        os.close(fd)

    def give(self, data, wait=10):
        """1 a new picture, 0 none, None it ended"""
        try:
            self.p.stdin.write(struct.pack(">I", len(data)) + data)
        except BrokenPipeError:
            return None
        if not select.select([self.p.stdout], [], [], wait)[0]:
            raise TimeoutError("it hangs")
        got = self.p.stdout.read(1)
        return got[0] if got else None

    def pixel(self, x, y):
        b, g, r, _ = self.memory[(y * self.w + x) * 4:][:4]
        return r, g, b

    def close(self):
        self.p.stdin.close()
        self.p.stdout.close()
        return self.p.wait(10)


@unittest.skipUnless(shutil.which("ffmpeg") and b"libx264" in subprocess.run(["ffmpeg", "-hide_banner", "-encoders"], capture_output=True).stdout, "needs ffmpeg with libx264")
class Decode(unittest.TestCase):
    def near(self, a, b):
        self.assertTrue(all(abs(x - y) < 24 for x, y in zip(a, b)), (a, b))

    def test_pictures(self):
        d = Decoder()
        for i, p in enumerate(film()):
            self.assertEqual(d.give(p), 1, i)      # one in, one out: nothing waits
            self.near(d.pixel(i * 8 + 30, 70), (255, 255, 255))
            self.near(d.pixel(300, 700), (254, 0, 0))
        status = Path(f"/proc/{d.p.pid}/status").read_text()
        self.assertIn("Seccomp:\t2", status)
        self.assertIn("NoNewPrivs:\t1", status)
        self.assertIn("Threads:\t1", status)
        with self.assertRaises(PermissionError):        # no other program of the user's looks into it
            os.listdir(f"/proc/{d.p.pid}/fd")
        self.assertEqual(d.close(), 0)

    def test_another_size_than_agreed(self):
        """The stream says 1280 x 720, the window has room for 360 x 780: it gets exactly that"""
        d = Decoder()
        guard = Decoder(size=W * H * 4 + 4096)
        for x in (d, guard):
            self.assertEqual(x.give(film(1280, 720, 1, "blue")[0]), 1)
            self.near(x.pixel(350, 770), (0, 0, 254))
        self.assertEqual(guard.memory[W * H * 4:], bytes(4096))
        d.close(), guard.close()

    def test_wrong_start(self):
        self.assertEqual(Decoder(size=100).p.wait(5), 2)
        for w, h in ((0, 0), (5000, 100), (-5, 100)):
            self.assertEqual(Decoder(w, h, size=4096).p.wait(5), 2)

    def test_wrong_records(self):
        for n in (0, 2**21 + 1, 2**32 - 1):
            d = Decoder()
            d.p.stdin.write(struct.pack(">I", n))
            self.assertEqual(d.p.wait(5), 4)
            d.close()

    def test_broken_pictures(self):
        """Thousands of damaged pictures: it answers or ends, it never hangs and never writes past its end"""
        rng, good = random.Random(27), film(n=12)
        ends = {}
        began = time.monotonic()
        while time.monotonic() - began < float(os.environ.get("FUZZ_SECONDS", 12)):
            d = Decoder(size=W * H * 4 + 4096)
            for _ in range(200):
                p = bytearray(rng.choice(good))
                how = rng.randrange(5)
                if how < 3:
                    for _ in range(rng.choice((1, 3, 20))):
                        p[rng.randrange(len(p) if how else min(64, len(p)))] = rng.randrange(256)
                elif how == 3:
                    del p[rng.randrange(1, len(p)):]
                else:
                    p = bytearray(rng.randbytes(rng.randrange(1, 3000)))
                if d.give(bytes(p), 20) is None:
                    code = d.p.wait(5)
                    ends[code] = ends.get(code, 0) + 1
                    break
            self.assertEqual(d.memory[W * H * 4:], bytes(4096))
            d.close()
        self.assertEqual(ends, {}, "it ended by itself: look whether the sandbox forbids something it needs (-31)")


if __name__ == "__main__":
    unittest.main()
