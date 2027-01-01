#!/usr/bin/env python3
"""The phone's protocol (docs/phone.md): protocol.json is sound, vectors.json is up to date, and the made-up phone's halves of sending files fit together."""
import importlib.util
import json
import queue
import re
import sys
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/dev"))
import fakephone as f  # noqa: E402

BOTH = ("file.", "clip", "page", "media", "focus", "video.stop")


class Protocol(unittest.TestCase):
    def test_types(self):
        def look(fields):
            for kind in fields.values():
                kind = kind.removesuffix("?")
                inner = re.sub(r"^[0-9]+\*", "", kind)
                self.assertTrue(inner in f.SPEC["shapes"] or re.fullmatch(r"s[0-9]+|i[0-9]+-[0-9]+|t|b|[a-z-]+(\|[a-z-]+)+", inner), kind)
        for group in ("phone", "pc", "shapes"):
            for fields in f.SPEC[group].values():
                look(fields)

    def test_both_sides_say_the_same(self):
        for name in {n for side in ("phone", "pc") for n in f.SPEC[side] if n.startswith(BOTH)}:
            self.assertEqual(f.SPEC["phone"][name], f.SPEC["pc"][name], name)

    def test_abilities_fit(self):
        for side in ("phone", "pc"):
            self.assertLessEqual(len(f.SPEC["can"][side]), 32)
            self.assertTrue(all(len(word) <= 24 for word in f.SPEC["can"][side]))

    def test_vectors_are_up_to_date(self):
        spec = importlib.util.spec_from_file_location("vectors", ROOT / "apps/phone/tests/make-vectors.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        self.assertEqual(json.loads((ROOT / "apps/phone/tests/vectors.json").read_text()), json.loads(json.dumps(module.make())))


class Files(unittest.TestCase):
    """FilesOut of the PC against FilesIn of the phone, over a line that can break"""

    def setUp(self):
        self.there, self.back = queue.Queue(), queue.Queue()
        self.into = f.FilesIn("phone")
        self.out = f.FilesOut("pc", lambda t, **m: self.there.put({"t": t, **m}), self.there.put)
        self.cut_after, self.pieces = None, 0
        threading.Thread(target=self.phone, daemon=True).start()
        threading.Thread(target=self.pc, daemon=True).start()
        self.addCleanup(lambda: (self.there.put(None), self.back.put(None)))

    def phone(self):
        while (m := self.there.get()) is not None:
            if isinstance(m, bytes):
                self.pieces += 1
                if self.cut_after is not None and self.pieces > self.cut_after:
                    continue
                answers = self.into.data(*f.read_head(m[4], m[5:]))
            else:
                answers = self.into.hear(m) + (self.into.answer(m["id"], True) if m["t"] == "file.offer" else [])
            for a in answers:
                self.back.put(a)

    def pc(self):
        while (m := self.back.get()) is not None:
            self.out.hear(m)

    def wait(self, offer):
        with self.out.turn:
            self.assertTrue(self.out.turn.wait_for(lambda: offer in self.out.ended, 20))
        return self.out.ended[offer]

    def test_whole(self):
        items = [("a.bin", bytes(range(256)) * 20000), ("empty", b""), ("../c", b"x")]
        self.assertEqual(self.wait(self.out.offer(items)), "done")
        self.assertEqual(self.into.done, [("a.bin", items[0][1]), ("empty", b""), ("c", b"x")])

    def test_goes_on_after_a_break(self):
        self.cut_after = 40
        data = bytes(range(251)) * 20000
        offer = self.out.offer([("a.bin", data)])
        while self.pieces < 60:
            threading.Event().wait(0.01)
        threading.Event().wait(0.2)
        self.assertLess(self.pieces, 40 + f.LIMITS["fileWindow"] // f.LIMITS["fileChunk"] + 2, "the window holds")
        self.cut_after = None
        self.out.say("file.resume", id=offer)
        self.assertEqual(self.wait(offer), "done")
        self.assertEqual(self.into.done, [("a.bin", data)])


if __name__ == "__main__":
    unittest.main()
