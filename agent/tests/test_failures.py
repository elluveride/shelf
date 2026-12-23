"""When Claude can't answer: every failure ends the turn soon, says what to do next, and leaves nothing running.
Fake claude CLI (fake_claude.py) and mock API only."""
import asyncio
import json
import os
import socket
import threading
import time
import unittest
from datetime import datetime
from pathlib import Path
from unittest import mock

from helpers import FakeClaude, cleanup_all, make_engine, run
from mock_api import MockApi
from shelf_agent import claude_cli
from shelf_agent.api import MessagesClient
from test_claude import alive, use, wait_for


def tearDownModule():
    cleanup_all()


def ask(fc, eng, text="What's a good warm-up?", limit=8.0):
    """Asks and returns (seconds, what the user sees as the error)."""
    t = time.monotonic()
    cid = run(asyncio.wait_for(eng.ask("", text), limit))
    assert cid not in eng.turns, "the panel would still be busy"
    errors = eng.raw_sink.of("error")
    return time.monotonic() - t, errors[-1][2] if errors else ""


class ClaudeFailures(unittest.TestCase):
    def failing(self, how, script=()):
        fc = FakeClaude(list(script) or [{"text": "fine"}])
        fc.__enter__()
        self.addCleanup(fc.__exit__)
        fc.fail(how)
        eng, sink, ex, tl = make_engine(None, claude=fc)
        return fc, eng, sink

    def test_each_failure_says_the_next_step(self):
        for how, words in {"old": ["too old", "Settings > Jarvis", "Update"],
                           "offline-end": ["can't reach Claude", "internet connection", "still work"],
                           "limit": ["usage limit", "resets at 3:45pm", "still work"],
                           "killed": ["closed before it finished", "Try again"],
                           "broken": ["won't start", "Settings > Jarvis"]}.items():
            with self.subTest(how):
                fc, eng, sink = self.failing(how)
                seconds, msg = ask(fc, eng)
                for w in words:
                    self.assertIn(w, msg)
                self.assertLess(len(msg), 170, "short enough for the card")
                self.assertNotIn("internal error", msg)
                fc.fail("")   # it works again without restarting anything
                ask(fc, eng)
                self.assertEqual(len(sink.of("error")), 1)
                self.assertIn("fine", sink.text())

    def test_offline_doesnt_wait_for_ten_retries(self):
        fc, eng, sink = self.failing("offline")
        ask(fc, eng)
        self.assertEqual(sink.of("error")[0][2], claude_cli.OFFLINE_MESSAGE)
        self.assertEqual([e[3] for e in sink.of("notice")], ["Trying to reach Claude"])

    def test_busy_servers_are_waited_for(self):
        fc, eng, sink = self.failing("busy")
        ask(fc, eng)
        self.assertEqual(sink.of("error"), [])
        self.assertEqual([e[3] for e in sink.of("notice")], ["Claude is busy, trying again"])   # once, not five times

    def test_a_hanging_cli_is_given_up_on_and_killed(self):
        for how in ("hang", "hang-later"):
            with self.subTest(how):
                fc, eng, sink = self.failing(how)

                async def go():
                    cid = eng.start_ask("", "hello")
                    await wait_for(lambda: eng.turns[cid].runner is not None and eng.turns[cid].runner.proc is not None)
                    pid = eng.turns[cid].runner.proc.pid
                    await wait_for(lambda: sink.of("error"))
                    await wait_for(lambda: not alive(pid), 5)
                with mock.patch.multiple(claude_cli, START_TIMEOUT=1.0, STALL_TIMEOUT=1.0):
                    run(go())
                self.assertEqual(sink.of("error")[0][2], claude_cli.STALLED_MESSAGE)

    def test_a_waiting_sheet_is_not_a_hang(self):
        script = [{"tool_uses": [use("run_shell_command", command="ls")]}, {"text": "Listed."}]
        fc, eng, sink = self.failing("", script)
        sink.policy = lambda *a: None

        async def go():
            eng.start_ask("", "list my files")
            await wait_for(lambda: sink.of("tool_request"))
            await asyncio.sleep(2.5)   # the user reads the sheet, well past the limit
            eng.confirm(sink.of("tool_request")[0][2], True)
            await wait_for(lambda: sink.of("done") or sink.of("error"))
        with mock.patch.multiple(claude_cli, START_TIMEOUT=8.0, STALL_TIMEOUT=1.0):
            run(go())
        self.assertEqual(sink.of("error"), [])
        self.assertIn("Listed.", sink.text())

    def test_killed_from_outside(self):
        fc, eng, sink = self.failing("hang-later")

        async def go():
            cid = eng.start_ask("", "hello")
            await wait_for(lambda: cid in eng.turns and eng.turns[cid].runner is not None and eng.turns[cid].runner.lines_seen)
            os.kill(eng.turns[cid].runner.proc.pid, 15)
            await wait_for(lambda: sink.of("error"))
        run(go())
        self.assertEqual(sink.of("error")[0][2], claude_cli.KILLED_MESSAGE)

    def test_not_a_program(self):
        fc, eng, sink = self.failing("")
        bad = Path(fc.tmp.name) / "claude"
        bad.write_text("not a program")
        bad.chmod(0o755)
        eng.load_settings().claudePath = str(bad)
        _, msg = ask(fc, eng)
        self.assertEqual(msg, claude_cli.BROKEN_MESSAGE)
        self.assertEqual(run(eng.status())["claude"]["error"], claude_cli.BROKEN_MESSAGE)

    def test_write_with_jarvis_fails_the_same_way(self):
        fc, eng, sink = self.failing("limit")
        run(eng.rewrite("proofread", "Their going"))
        self.assertIn("usage limit", sink.of("error")[0][2])

    def test_status(self):
        fc, eng, sink = self.failing("old")
        st = run(eng.status())["claude"]
        self.assertTrue(st["outdated"])
        fc.fail("hang-status")
        orig = claude_cli._run
        with mock.patch.object(claude_cli, "_run", lambda argv, timeout=0, env=None: orig(argv, 0.5, env)):
            t = time.monotonic()
            st = run(claude_cli.auth_status(fc.path))
        self.assertLess(time.monotonic() - t, 3)
        self.assertFalse(st.logged_in)
        self.assertEqual(st.error, claude_cli.STALLED_MESSAGE)


class Texts(unittest.TestCase):
    def test_limits(self):
        m = claude_cli.limit_message
        self.assertIn("It resets Mon 12:00am.", m("You've hit your weekly limit · resets Mon 12:00am"))
        opus = m("You've hit your Opus limit · resets 3:45pm")
        self.assertIn("for Opus", opus)
        self.assertIn("another model in Settings > Jarvis", opus)
        noon = datetime.now().replace(hour=23, minute=5, second=0, microsecond=0).timestamp()
        self.assertIn("It resets at 11:05 PM.", m("", noon))
        self.assertIn("It resets at 11:05 PM.", m(f"Claude AI usage limit reached|{int(noon)}"))
        self.assertIn("Try again later.", m(""))

    def test_known_texts(self):
        for text, kind in {"Login expired · Please run /login": "signed_out", "Invalid API key · Please run /login": "signed_out",
                           "Unable to connect to API (ECONNREFUSED)": "offline", "No internet route — check your connection or VPN": "offline",
                           "Request timed out. Check your internet connection and proxy settings": "offline",
                           "API Error: Repeated 529 Overloaded errors": "busy", "error: unknown option '--x'": "outdated",
                           "No conversation found with session ID: 1": "resume_failed"}.items():
            self.assertEqual(claude_cli.classify(text).kind, kind, text)
        self.assertIsNone(claude_cli.classify("Prompt is too long"))

    def test_minimum_version(self):
        self.assertEqual(claude_cli.version_tuple("2.1.351 (Claude Code)"), (2, 1, 351))
        self.assertLess(claude_cli.version_tuple("2.1.90 (Claude Code)"), claude_cli.MIN_VERSION)
        self.assertEqual(claude_cli.version_tuple("?"), ())


class ApiFailures(unittest.TestCase):
    def test_a_silent_server_ends_the_turn(self):
        srv = socket.create_server(("127.0.0.1", 0))   # accepts, never answers
        self.addCleanup(srv.close)
        eng, sink, ex, tl = make_engine(f"http://127.0.0.1:{srv.getsockname()[1]}")
        eng.client = MessagesClient(eng.client.base_url, timeout=0.5)
        run(asyncio.wait_for(eng.ask("", "hello there"), 5))
        self.assertIn("stopped answering", sink.of("error")[0][2])

    def test_a_dropped_answer(self):
        srv = socket.create_server(("127.0.0.1", 0))
        self.addCleanup(srv.close)

        def serve():
            c, _ = srv.accept()
            c.recv(1 << 20)
            c.sendall(b"HTTP/1.1 200 OK\r\ncontent-type: text/event-stream\r\nconnection: close\r\n\r\nevent: message_start\n"
                      b"data: " + json.dumps({"type": "message_start", "message": {"model": "m", "usage": {}}}).encode() + b"\n\n")
            time.sleep(0.2)
            c.close()
        threading.Thread(target=serve, daemon=True).start()
        eng, sink, ex, tl = make_engine(f"http://127.0.0.1:{srv.getsockname()[1]}")
        run(asyncio.wait_for(eng.ask("", "hello there"), 5))
        self.assertIn("connection dropped", sink.of("error")[0][2])

    def test_offline_and_a_bad_key(self):
        eng, sink, ex, tl = make_engine("http://127.0.0.1:9")
        run(asyncio.wait_for(eng.ask("", "hello there"), 5))
        self.assertIn("can't reach Claude", sink.of("error")[0][2])
        with MockApi([{"status": 401, "error_type": "authentication_error"}]) as api:
            eng, sink, ex, tl = make_engine(api.base_url)
            run(eng.ask("", "hello there"))
        self.assertIn("Settings > Jarvis", sink.of("error")[0][2])


if __name__ == "__main__":
    unittest.main()
