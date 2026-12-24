"""Pictures attached to a question: they go along as pictures (through the helper process), only with the question itself,
and never into the history file."""
import base64
import json
import os
import sqlite3
import stat
import tempfile
import unittest
from pathlib import Path

from helpers import FakeClaude, cleanup_all, make_engine, run
from mock_api import MockApi
from shelf_agent import pictures

PNG = b"\x89PNG\r\n\x1a\n" + b"\0\0\0\rIHDR original with a place in it"
SMALL = b"\x89PNG\r\n\x1a\nsmall"


def tearDownModule():
    cleanup_all()


def images(messages):
    return [b for m in messages for b in m["content"] if isinstance(b, dict) and b.get("type") == "image"]


class PictureTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.log = Path(self.dir.name) / "calls"
        self.helper(f"printf '\\211PNG\\r\\n\\032\\nsmall'")

    def helper(self, body):
        exe = Path(self.dir.name) / "helper"
        exe.write_text(f"#!/bin/sh\necho \"$@\" >> '{self.log}'\n{body}\n")
        exe.chmod(exe.stat().st_mode | stat.S_IXUSR)
        os.environ["SHELF_JARVIS_PICTURE_HELPER"] = str(exe)
        self.addCleanup(os.environ.pop, "SHELF_JARVIS_PICTURE_HELPER", None)

    def picture(self, ex, name="Shot.png", data=PNG):
        p = ex.home / name
        p.write_bytes(data)
        return p

    def test_goes_along_as_a_picture_and_is_not_kept(self):
        with FakeClaude([{"text": "A cat."}]) as fc:
            eng, sink, ex, _ = make_engine(None, claude=fc)
            p = self.picture(ex)
            self.assertEqual(fc.requests, [])
            self.assertFalse(self.log.exists())          # nothing even looks at it before the question
            cid = run(eng.ask("", "What is this?", files=[str(p)]))
            self.assertEqual(sink.text(), "A cat.")
            sent = images(fc.requests[0]["body"]["messages"])
            self.assertEqual(len(sent), 1)
            self.assertEqual(base64.b64decode(sent[0]["source"]["data"]), SMALL)   # the new picture, not the file
            self.assertEqual(sent[0]["source"]["media_type"], "image/png")
            self.assertEqual(self.log.read_text(), f"--picture {p}\n")
            self.assertTrue(eng.conversations[cid].tainted)
            db = sqlite3.connect(eng.history.path)
            saved = db.execute("SELECT messages, transcript FROM conversations").fetchone()
            db.close()
            self.assertEqual(images(json.loads(saved[0])), [])
            self.assertIn("isn't kept", saved[0])
            self.assertNotIn(base64.b64encode(SMALL).decode(), saved[0] + saved[1])

    def test_follow_up_still_sees_it(self):
        with MockApi([{"text": "A cat."}, {"text": "Black."}]) as api:
            eng, sink, ex, _ = make_engine(api.base_url)
            cid = run(eng.ask("", "What is this?", files=[str(self.picture(ex))]))
            run(eng.ask(cid, "What colour?"))
            self.assertEqual(len(images(api.requests[1]["body"]["messages"])), 1)

    def test_claude_account_keeps_no_copy(self):
        """Claude Code writes its sessions to ~/.claude, pictures included: not these. Follow-ups bring them along again."""
        shot = base64.b64encode(SMALL).decode()
        with FakeClaude([{"text": "Hello."}, {"text": "A cat."}, {"text": "Black."}]) as fc:
            eng, _, ex, _ = make_engine(None, claude=fc)
            cid = run(eng.ask("", "Hi"))
            run(eng.ask(cid, "What is this?", files=[str(self.picture(ex))]))
            run(eng.ask(cid, "What colour?"))
            for r in fc.requests[1:]:
                self.assertIn("--no-session-persistence", r["argv"])
                self.assertNotIn("--resume", r["argv"])
                self.assertEqual(len(images(r["body"]["messages"])), 1)
            self.assertIn("A cat.", json.dumps(fc.requests[2]["body"]["messages"]))
            kept = [p for p in fc.home.rglob("*") if p.is_file() and shot in p.read_text(errors="replace")]
            self.assertEqual(kept, [])

    def test_when_it_cannot_be_read(self):
        for body in ("exit 1", "echo not a picture", "head -c 4000000 /dev/zero"):
            self.helper(body)
            with FakeClaude([{"text": "I can't see it."}]) as fc:
                eng, _, ex, _ = make_engine(None, claude=fc)
                run(eng.ask("", "What is this?", files=[str(self.picture(ex))]))
                messages = fc.requests[0]["body"]["messages"]
                self.assertEqual(images(messages), [], body)
                self.assertIn("couldn't be read", json.dumps(messages))
        os.environ["SHELF_JARVIS_PICTURE_HELPER"] = "/nonexistent/helper"
        self.assertIsNone(pictures.load(Path(self.dir.name) / "helper"))

    def test_kinds(self):
        for head in (PNG, b"\xff\xd8\xff\xe0", b"GIF89a", b"RIFF\0\0\0\0WEBPVP8 ", b"\0\0\0\x20ftypheic"):
            self.assertTrue(pictures.looks_like_picture(head), head)
        for head in (b"", b"BMW is a car", b"RIFF\0\0\0\0WAVE", b"%PDF-1.7", b"<svg xmlns", b"\0\0\0\x18ftypmp42"):
            self.assertFalse(pictures.looks_like_picture(head), head)

    def test_a_question_without_files_sends_none(self):
        with FakeClaude([{"text": "Hi."}]) as fc:
            eng, _, ex, _ = make_engine(None, claude=fc)
            p = self.picture(ex)
            run(eng.ask("", f"What do you think of {p}?"))
            self.assertEqual(images(fc.requests[0]["body"]["messages"]), [])
            self.assertFalse(self.log.exists())


if __name__ == "__main__":
    unittest.main()
