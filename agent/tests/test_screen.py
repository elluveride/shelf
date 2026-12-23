"""Screen awareness: off by default, what may go along (screen.py's table), and that nothing of it stays behind.
No real screen, bus or CLI: a dictionary plays the accessibility bus."""
import asyncio
import base64
import json
import os
import tempfile
import time
import unittest
from pathlib import Path

from helpers import FakeClaude, cleanup_all, make_engine, run
from mock_api import MockApi
from shelf_agent import screen
from shelf_agent.screen import Reading, Window, share

PICTURE = b"\x89PNG\r\n\x1a\n" + b"secret pixels " * 20
B64 = base64.b64encode(PICTURE).decode()
SHOWING, EDITABLE, HIDDEN = 1 << screen.STATE_SHOWING, 1 << screen.STATE_SHOWING | 1 << screen.STATE_EDITABLE, 0


def tearDownModule():
    cleanup_all()


def window(**kw):
    return Window(**{"app": "TextEdit", "app_id": "org.shelf.textedit", "title": "Plan.txt", "pid": os.getpid(), "image": PICTURE} | kw)


class FakeBus:
    """nodes: {name: (role, states, text or name, children)}; the children of "root" are apps (all of `pid`)."""

    def __init__(self, nodes, pid=None, slow=0.0):
        self.nodes, self.pid, self.slow = nodes, pid or os.getpid(), slow

    async def call(self, dest, path, iface, member, sig="", *body):
        await asyncio.sleep(self.slow)
        if member == "GetConnectionUnixProcessID":
            return self.pid
        key = "root" if path == screen.ROOT[1] else path
        if key not in self.nodes:
            raise LookupError("org.freedesktop.DBus.Error.UnknownObject")
        role, states, text, kids = self.nodes[key]
        return {"GetRole": role, "GetState": [states, 0], "GetText": text, "GetChildren": [["app", k] for k in kids]}[member]

    async def prop(self, dest, path, iface, name):
        await asyncio.sleep(self.slow)
        role, _, text, _ = self.nodes[path]
        return "" if role in screen.TEXT_ROLES else text


def tree(**extra):
    nodes = {"root": (0, SHOWING, "", ["app"]), "app": (75, SHOWING, "textedit", ["win"]),
             "win": (23, SHOWING, "Plan.txt", ["title", "body", "hidden"]),
             "title": (29, SHOWING, "Weekly plan", []), "body": (screen.ROLE_TEXT, EDITABLE, "Tempo run Tuesday", []),
             "hidden": (29, HIDDEN, "not on screen", [])}
    return nodes | extra


def read(nodes, w=None, **kw):
    async def go():
        bus = FakeBus(nodes, **kw)
        top = await screen.find_window(bus, w or window())
        return await screen.walk(bus, top, time.monotonic() + 1.0) if top else Reading()
    return run(go())


class WhatMayGo(unittest.TestCase):
    def test_reads_what_is_showing(self):
        r = read(tree())
        self.assertTrue(r.found and r.complete and not r.password)
        self.assertEqual(r.text(), "Weekly plan\nTempo run Tuesday")
        s = share(window(), r, False)
        self.assertTrue(s.picture and s.text)
        self.assertEqual(s.note, "Shared TextEdit: picture and text")

    def test_password_field(self):
        shown = tree(win=(23, SHOWING, "Plan.txt", ["title", "pw"]), pw=(screen.ROLE_PASSWORD, EDITABLE, "hunter2", []))
        named = tree(win=(23, SHOWING, "Plan.txt", ["title", "pw"]), pw=(29, EDITABLE, "Password hunter2", []))   # "show password" on
        for nodes in (shown, named):
            r = read(nodes)
            self.assertTrue(r.password)
            s = share(window(), r, False)
            self.assertFalse(s.picture)
            self.assertNotIn("hunter2", json.dumps(s.blocks))
            self.assertNotIn(B64[:40], json.dumps(s.blocks))
            self.assertIn("password field", s.note)
        # one that isn't on screen doesn't matter
        self.assertFalse(read(tree(win=(23, SHOWING, "Plan.txt", ["pw"]), pw=(screen.ROLE_PASSWORD, HIDDEN, "", []))).password)

    def test_unsure_means_no_picture(self):
        self.assertFalse(read(tree(), pid=1).found)                                    # another process' window
        self.assertFalse(read(tree(), window(title="Else", pid=0)).found)
        two = tree(app=(75, SHOWING, "textedit", ["win", "win2"]), win2=(23, SHOWING, "Plan.txt", []))
        self.assertFalse(read(two).found)                                              # which of the two?
        gone = read(tree(win=(23, SHOWING, "Plan.txt", ["title", "vanished"])))
        self.assertFalse(gone.complete)
        slow = read(tree(), slow=0.4)
        self.assertFalse(slow.complete)
        for r in (gone, slow):
            self.assertFalse(share(window(), r, False).picture)
        for r in (None, Reading()):
            s = share(window(), r, False)
            self.assertEqual(s.blocks, [])
            self.assertIn("can't check", s.note)

    def test_locked_and_password_apps(self):
        good = read(tree())
        self.assertEqual(share(window(), good, True).blocks, [])
        for app_id, app in (("org.keepassxc.KeePassXC", "KeePassXC"), ("com.bitwarden.desktop", "Bitwarden"), ("1password", "1Password")):
            s = share(window(app_id=app_id, app=app), good, False)
            self.assertEqual(s.blocks, [])
            self.assertIn("password apps", s.note)

    def test_lock_state(self):
        class Locker:
            def __init__(self, r):
                self.r = r

            async def call(self, *a):
                if isinstance(self.r, Exception):
                    raise self.r
                return self.r
        for r, locked in ((True, True), (False, False), (LookupError("org.freedesktop.DBus.Error.ServiceUnknown"), False),
                          (LookupError("org.freedesktop.DBus.Error.NoReply"), True), (OSError("bus gone"), True)):
            self.assertEqual(run(screen.screen_locked(Locker(r))), locked, r)

    def test_long_text_is_cut(self):
        r = Reading(True, True, False, ["word " * 10_000])
        self.assertLess(len(r.text()), screen.MAX_TEXT + 40)


class FakeReader:
    def __init__(self):
        self.asked = 0

    async def share(self, w):
        self.asked += 1
        return share(w, Reading(True, True, False, ["window words"]), False)


def left_behind(root: Path, *needles: str) -> list:
    return [str(p) for p in root.rglob("*") if p.is_file() for n in needles if n.encode() in p.read_bytes()]


class InTheEngine(unittest.TestCase):
    def engine(self, *a, on=True, **kw):
        eng, sink, ex, tl = make_engine(*a, **kw)
        eng.load_settings().screenAwareness = on
        eng.screen = FakeReader()
        return eng, sink

    def check_forgotten(self, eng, cid):
        conv = eng.conversations[cid]
        self.assertTrue(conv.tainted, "what a window shows is outside content")
        for where in (json.dumps(conv.messages), json.dumps(conv.transcript)):
            self.assertNotIn(B64[:40], where)
            self.assertNotIn("window words", where)
        self.assertIn("isn't kept", json.dumps(conv.messages))

    def test_off_ignores_whatever_is_sent(self):
        with MockApi([{"text": "hi"}]) as api:
            eng, sink = self.engine(api.base_url, on=False)
            run(eng.ask("", "What's this?", window=window()))
            self.assertEqual(eng.screen.asked, 0)
            self.assertNotIn(B64[:40], json.dumps(api.requests[-1]["body"]))
            self.assertEqual([e for e in sink.of("notice") if e[2] == "screen"], [])

    def test_api_key_mode(self):
        with MockApi([{"text": "A training plan."}, {"text": "Yes."}]) as api:
            eng, sink = self.engine(api.base_url)
            cid = run(eng.ask("", "What's this?", window=window()))
            sent = json.dumps(api.requests[0]["body"]["messages"])
            self.assertIn(B64[:40], sent)
            self.assertIn("window words", sent)
            self.assertEqual([e[3] for e in sink.of("notice")], ["Shared TextEdit: picture and text"])
            self.check_forgotten(eng, cid)
            run(eng.ask(cid, "Sure?"))   # a follow-up without a window doesn't send it again
            self.assertNotIn(B64[:40], json.dumps(api.requests[1]["body"]))

    def test_history_file(self):
        from shelf_agent.engine import Conversation
        from shelf_agent.history import HistoryStore
        with tempfile.TemporaryDirectory() as d:
            store = HistoryStore(Path(d) / "history.sqlite3")
            conv = Conversation("c1")
            conv.window, conv.window_app = share(window(), Reading(True, True, False, ["window words"]), False).blocks, "TextEdit"
            conv.messages = [{"role": "user", "content": [{"type": "text", "text": "What's this?"}, *conv.window]}]
            store.save(conv)   # in the middle of the turn, while the request still has them
            store.close()
            self.assertEqual(left_behind(Path(d), B64[:40], "window words"), [])
            self.assertIn(B64[:40], json.dumps(conv.messages))

    def test_claude_account_mode(self):
        with FakeClaude([{"text": "A training plan."}, {"text": "Yes."}, {"text": "Third."}]) as fc:
            eng, sink = self.engine(None, claude=fc)
            cid = run(eng.ask("", "What's this?", window=window()))
            first = fc.requests[0]
            self.assertIn("--no-session-persistence", first["argv"])
            self.assertIn(B64[:40], json.dumps(first["body"]["messages"]))
            self.assertEqual(eng.conversations[cid].claude_session, "")
            self.check_forgotten(eng, cid)
            self.assertEqual(left_behind(fc.home, B64[:40], "window words"), [], "the CLI keeps no transcript of it")
            run(eng.ask(cid, "Sure?"))   # not resumable, so the exchange so far comes along as text
            second = fc.requests[1]
            self.assertNotIn("--no-session-persistence", second["argv"])
            self.assertNotIn(B64[:40], json.dumps(second["body"]))
            self.assertIn("A training plan.", json.dumps(second["body"]["messages"]))
            run(eng.ask(cid, "Really?"))   # and from there it resumes as usual
            self.assertIn("--resume", fc.requests[2]["argv"])


if __name__ == "__main__":
    unittest.main()
