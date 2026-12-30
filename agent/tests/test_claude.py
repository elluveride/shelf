"""Claude account mode (claude_cli.py) against tests/fake_claude.py: continuity (--resume), cancel (the CLI process
group is killed, nothing runs), sign-in states, plan usage in the ledger, Write with Jarvis, and auth mode choice.
No real Claude Code, no network."""
import asyncio
import json
import os
import unittest
from pathlib import Path

from helpers import FakeClaude, assert_no_unconfirmed, cleanup_all, make_engine, run
from shelf_agent import claude_cli, config
from shelf_agent.engine import Conversation, Turn, _ClaudeTools
from shelf_agent.keyring import NO_KEY_MESSAGE


def use(name, **inp):
    return {"name": name, "input": inp}


def tearDownModule():
    cleanup_all()


def alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    try:   # a zombie still answers kill(0); check its state
        return Path(f"/proc/{pid}/stat").read_text().split()[2] != "Z"
    except OSError:
        return False


async def wait_for(pred, timeout=10.0):
    end = asyncio.get_running_loop().time() + timeout
    while not pred():
        if asyncio.get_running_loop().time() > end:
            raise AssertionError("timed out")
        await asyncio.sleep(0.02)


class ClaudeMode(unittest.TestCase):
    def test_resume_continues_the_same_session(self):
        with FakeClaude([{"text": "Your PB is 19:40."}, {"text": "That's 3:53 per km."}]) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)
            cid = run(eng.ask("", "My 5K PB is 19:40"))
            sid = eng.conversations[cid].claude_session
            self.assertTrue(sid)
            run(eng.ask(cid, "What pace is that?"))
            a1, a2 = (r["argv"] for r in fc.requests)
            self.assertNotIn("--resume", a1)
            self.assertEqual(fc.argv_value(a2, "--resume"), sid)
            # the fake resumed its own session state: the second round saw the first exchange
            msgs = fc.requests[1]["body"]["messages"]
            self.assertIn("My 5K PB is 19:40", json.dumps(msgs[0]))
            self.assertEqual(msgs[1]["content"][0]["text"], "Your PB is 19:40.")
            # survives a daemon restart: history keeps the session id
            eng.conversations.clear()
            self.assertEqual(eng._conversation(cid).claude_session, sid)
            self.assertEqual(len(sink.of("done")), 2)
            self.assertIn("3:53", sink.text())

    def test_lost_session_starts_fresh_with_a_recap(self):
        with FakeClaude([{"text": "Lisbon."}, {"text": "About 545,000."}]) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)
            cid = run(eng.ask("", "Capital of Portugal?"))
            eng.conversations[cid].claude_session = "00000000-0000-0000-0000-000000000000"   # gone from ~/.claude
            run(eng.ask(cid, "How many people live there?"))
            self.assertEqual(sink.of("error"), [])
            second = fc.requests[-1]
            self.assertNotIn("--resume", second["argv"])
            self.assertIn("<earlier_conversation>", json.dumps(second["body"]["messages"]))
            self.assertNotEqual(eng.conversations[cid].claude_session, "00000000-0000-0000-0000-000000000000")

    def test_cancel_while_the_sheet_is_up_kills_claude_and_runs_nothing(self):
        script = [{"tool_uses": [use("run_shell_command", command="rm -rf ~/Music")]}, {"text": "never"}]
        with FakeClaude(script) as fc:
            eng, sink, ex, tl = make_engine(None, policy=lambda *a: None, claude=fc)

            async def go():
                cid = eng.start_ask("", "clear my music")
                await wait_for(lambda: sink.of("tool_request"))
                pid = eng.turns[cid].runner.proc.pid
                self.assertTrue(alive(pid))
                self.assertTrue(eng.cancel(cid))
                await wait_for(lambda: sink.of("done"))
                await wait_for(lambda: not alive(pid), 5)
                return cid
            cid = run(go())
            self.assertEqual([e for e in tl if e[0] == "exec"], [])
            self.assertIn('"cancelled": true', sink.of("done")[0][2])
            self.assertNotIn(cid, eng.turns)
            # the request in the transcript is closed, not left pending
            self.assertFalse([i for i in eng.get_conversation(cid)["transcript"] if i.get("state") == "pending"])

    def test_cancel_mid_stream(self):
        with FakeClaude([{"hang": True}]) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)

            async def go():
                cid = eng.start_ask("", "write me an essay")
                await wait_for(lambda: fc.requests)
                await wait_for(lambda: eng.turns[cid].runner is not None and eng.turns[cid].runner.lines_seen >= 2)
                pid = eng.turns[cid].runner.proc.pid
                eng.cancel(cid)
                await wait_for(lambda: sink.of("done"))
                await wait_for(lambda: not alive(pid), 5)
            run(go())
            self.assertIn('"cancelled": true', sink.of("done")[0][2])

    def test_mixed_allow_and_deny_over_the_bridge(self):
        script = [{"tool_uses": [use("delete_file", path="~/a.tmp"), use("delete_file", path="~/b.tmp")]},
                  {"text": "Deleted a.tmp only."}]
        with FakeClaude(script) as fc:
            eng, sink, ex, tl = make_engine(None, policy=lambda t, c, d: c.endswith("a.tmp to the Trash"),
                                            files={"a.tmp": "1", "b.tmp": "2"}, claude=fc)
            run(eng.ask("", "tidy up"))
            assert_no_unconfirmed(self, tl)
            self.assertFalse((ex.home / "a.tmp").exists())
            self.assertTrue((ex.home / "b.tmp").exists())
            results = fc.requests[-1]["body"]["messages"][-1]["content"]
            self.assertFalse(results[0].get("is_error"))
            self.assertTrue(results[1].get("is_error"))
            self.assertIn("Don't Allow", results[1]["content"])

    def test_builtin_tools_are_not_available(self):
        script = [{"tool_uses": [use("Bash", command="rm -rf ~"), use("Write", file_path="/tmp/x", content="x")]},
                  {"text": "I can't."}]
        with FakeClaude(script) as fc:
            eng, sink, ex, tl = make_engine(None, policy=lambda *a: True, claude=fc)
            run(eng.ask("", "nuke it"))
            self.assertEqual([e for e in tl if e[0] in ("exec", "tool_request")], [])
            results = fc.requests[-1]["body"]["messages"][-1]["content"]
            self.assertTrue(all("No such tool available" in r["content"] for r in results), results)

    def test_web_search_off_removes_the_builtin(self):
        with FakeClaude([{"text": "Hi."}]) as fc:
            eng, sink, ex, tl = make_engine(None, settings=config.Settings(webSearch=False), claude=fc)
            run(eng.ask("", "hi"))
            a = fc.requests[0]["argv"]
            self.assertEqual(fc.argv_value(a, "--tools"), "")
            self.assertEqual(fc.argv_value(a, "--allowedTools"), "mcp__jarvis")

    def test_signed_out_points_to_settings(self):
        with FakeClaude([{"text": "x"}], logged_in=False) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)
            run(eng.ask("", "hello"))
            self.assertEqual(sink.of("error")[0][2], claude_cli.SIGNED_OUT_MESSAGE)
            self.assertEqual(sink.text(), "")   # the CLI's "Not logged in · Please run /login" isn't shown as an answer
            st = run(eng.status())
            self.assertEqual(st["auth_mode"], "claude")
            self.assertTrue(st["claude"]["installed"])
            self.assertFalse(st["claude"]["loggedIn"])
            self.assertFalse(st["ready"])

    def test_not_installed_points_to_settings(self):
        with FakeClaude([]) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)
            s = eng.load_settings()
            s.claudePath = "/nonexistent/claude"
            orig = claude_cli.find
            claude_cli.find = lambda configured="": None
            try:
                run(eng.ask("", "hello"))
                st = run(eng.status())
            finally:
                claude_cli.find = orig
            self.assertEqual(sink.of("error")[0][2], claude_cli.NOT_INSTALLED_MESSAGE)
            self.assertIn("Settings > Jarvis", claude_cli.NOT_INSTALLED_MESSAGE)
            self.assertFalse(st["claude"]["installed"])

    def test_rate_limit_message(self):
        with FakeClaude([{"text": "Limit reached · resets 5pm", "error": "rate_limit"}]) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)
            run(eng.ask("", "hello"))
            msg = sink.of("error")[0][2]
            self.assertIn("usage limit", msg)
            self.assertIn("resets at 5pm", msg)

    def test_signed_in_status_and_plan_usage(self):
        with FakeClaude([{"text": "Hi."}]) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)
            run(eng.ask("", "hi"))
            st = run(eng.status())
            self.assertTrue(st["ready"])
            self.assertEqual(st["claude"]["authMethod"], "claude.ai")
            self.assertEqual(st["claude"]["plan"], "max")
            self.assertFalse(st["has_key"])
            u = eng.usage()
            self.assertTrue(u["included"])
            self.assertEqual(u["cost_usd"], 0)
            self.assertEqual(u["plan_requests"], 1)
            self.assertGreater(u["input_tokens"], 0)
            self.assertFalse(u["over_cap"])
            info = json.loads(sink.of("done")[0][2])
            self.assertEqual(info["billing"], "plan")

    def test_cap_doesnt_apply_to_the_plan(self):
        with FakeClaude([{"text": "Still here."}]) as fc:
            eng, sink, ex, tl = make_engine(None, settings=config.Settings(monthlyCapUsd=0), claude=fc)
            run(eng.ask("", "hi"))
            self.assertEqual(sink.of("error"), [])

    def test_rewrite_runs_tool_less(self):
        with FakeClaude([{"text": "They're going to the shop tomorrow."}]) as fc:
            eng, sink, ex, tl = make_engine(None, claude=fc)
            run(eng.rewrite("proofread", "Their going too the shop tomorow."))
            self.assertIn("They're going", sink.text())
            a = fc.requests[0]["argv"]
            self.assertEqual(fc.argv_value(a, "--tools"), "")
            self.assertNotIn("--mcp-config", a)
            self.assertIn("--no-session-persistence", a)
            self.assertIn("Write with Jarvis", fc.requests[0]["body"]["system"][0]["text"])

    def test_demo_replies_without_a_script(self):
        with FakeClaude(demo=True) as fc:
            eng, sink, ex, tl = make_engine(None, policy=lambda *a: True, claude=fc)
            run(eng.ask("", "Clean up the old screenshots on my Desktop"))
            self.assertEqual(len(sink.of("tool_request")), 1)
            self.assertIn("tidy", sink.text())

    def test_api_key_in_the_environment_never_reaches_claude(self):
        os.environ["ANTHROPIC_API_KEY"] = "sk-ant-should-not-leak"
        try:
            env = claude_cli.child_env()
        finally:
            del os.environ["ANTHROPIC_API_KEY"]
        self.assertNotIn("ANTHROPIC_API_KEY", env)


class AuthModes(unittest.TestCase):
    def test_auto_prefers_a_saved_key(self):
        with FakeClaude([]) as fc:
            eng, sink, ex, tl = make_engine("http://127.0.0.1:9", key="sk-test", claude=None)
            eng.load_settings().claudePath = fc.path
            self.assertEqual(run(eng._auth(eng.load_settings()))[0], "apiKey")

    def test_auto_without_a_key_uses_the_claude_account(self):
        with FakeClaude([]) as fc:
            eng, sink, ex, tl = make_engine("http://127.0.0.1:9", key=None)
            eng.load_settings().claudePath = fc.path
            self.assertEqual(run(eng._auth(eng.load_settings())), ("claude", fc.path))

    def test_api_key_mode_without_a_key(self):
        eng, sink, ex, tl = make_engine("http://127.0.0.1:9", key=None, settings=config.Settings(authMode="apiKey"))
        run(eng.ask("", "hello"))
        self.assertEqual(sink.of("error")[0][2], NO_KEY_MESSAGE)

    def test_config_parses_auth_fields(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "agent.json"
            p.write_text(json.dumps({"authMode": "claude", "claudePath": " ~/bin/claude ", "claudeModel": "sonnet"}))
            s = config.load(p)
            self.assertEqual((s.authMode, s.claudePath, s.claudeModel), ("claude", "~/bin/claude", "sonnet"))
            p.write_text(json.dumps({"authMode": "bogus"}))
            self.assertTrue(config.load(p).extra.get("unsure"), "a word nobody knows may have meant the local model: ask nobody")
            p.write_text(json.dumps({"model": " claude-sonnet-5-5 "}))
            self.assertEqual(config.load(p).model, "claude-sonnet-5-5")

    def test_model_choice(self):
        """Settings > Jarvis > Model: the plan default runs the CLI without --model; an alias is passed through; API
        mode defaults to Opus 5.5 and follows agent.json `model`."""
        self.assertNotIn("--model", claude_cli.chat_argv("claude", "", "sys", False, None))
        self.assertNotIn("--model", claude_cli.rewrite_argv("claude", "default", "sys"))
        a = claude_cli.chat_argv("claude", "sonnet", "sys", False, None)
        self.assertEqual(a[a.index("--model") + 1], "sonnet")
        eng, *_ = make_engine("http://127.0.0.1:9", key=None)
        self.assertEqual(eng._api_model(config.Settings()), "claude-opus-5-5")
        self.assertEqual(eng._api_model(config.Settings(model="claude-haiku-5-5")), "claude-haiku-5-5")
        self.assertEqual(eng._claude_model(config.Settings()), "")

    def test_model_prices(self):
        from shelf_agent import pricing
        self.assertAlmostEqual(pricing.cost_usd("claude-opus-5-5", 1_000_000, 1_000_000), 24.0)
        self.assertAlmostEqual(pricing.cost_usd("claude-sonnet-5-5", 1_000_000, 0), 2.0)
        self.assertAlmostEqual(pricing.cost_usd("claude-haiku-5-5", 50_000, 0), 0.005)
        self.assertAlmostEqual(pricing.cost_usd("claude-haiku-5-5", 200_000, 0), 0.1)   # long-prompt rate
        self.assertAlmostEqual(pricing.cost_usd("unknown-model", 0, 1_000_000), 40.0)   # dearest known rate

    def test_parse_status(self):
        self.assertTrue(claude_cli.parse_status(0, '{"loggedIn": true, "authMethod": "claude.ai"}')["logged_in"])
        self.assertFalse(claude_cli.parse_status(1, '{"loggedIn": false, "authMethod": "none"}')["logged_in"])
        self.assertTrue(claude_cli.parse_status(0, '{"authMethod": "claude.ai"}')["logged_in"])
        self.assertFalse(claude_cli.parse_status(0, '{"authMethod": "none"}')["logged_in"])
        self.assertFalse(claude_cli.parse_status(1, "garbage")["logged_in"])


class OneSheetAtATimeTest(unittest.TestCase):
    def test_tools_called_together(self):
        """Claude Code may call several tools at once; every one gets its own sheet, one after the other."""
        async def go():
            eng, sink, _, _ = make_engine(None, policy=lambda *a: None)
            turn = Turn(Conversation("c1"))
            eng.turns["c1"] = turn
            tools = _ClaudeTools(eng, turn)
            calls = [asyncio.ensure_future(tools.call_tool("run_shell_command", {"command": f"echo {i}"})) for i in range(3)]
            asked = []
            for approve in (True, False):
                await asyncio.sleep(0.05)
                self.assertEqual(len(eng.pending), 1)
                rid = next(iter(eng.pending))
                asked.append(rid)
                self.assertEqual(sink.of("tool_request")[-1][2], rid)   # the one on screen is the one that waits
                eng.confirm(rid, approve)
            await asyncio.sleep(0.05)
            eng.cancel("c1")   # the third never runs, and nothing else is asked
            out = [await c for c in calls]
            self.assertEqual([bad for _, bad in out], [False, True, True])
            self.assertEqual(len(sink.of("tool_request")), 3)
        run(go())


if __name__ == "__main__":
    unittest.main()
