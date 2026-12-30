"""A local model through Ollama (ollama.py, localturn.py) against tests/fake_ollama.py: nothing leaves the computer, the sheets stay, and every
failure ends in words that never lead to Claude. No Ollama, no model, no network."""
import asyncio
import json
import os
import socket
import sys
import threading
import time
import unittest
from pathlib import Path
from unittest import mock

from fake_ollama import MODELS, FakeOllama, model
from helpers import FakeClaude, assert_no_unconfirmed, cleanup_all, make_engine, run
from mock_api import MockApi
from shelf_agent import config, localturn, ollama, tools
from shelf_agent.api import MessagesClient

ALLOW, DENY = (lambda *a: True), (lambda *a: False)
use = lambda _tool, **inp: {"name": _tool, "input": inp}  # noqa: E731
WIDE = [model("qwen3:4b", window=16384)]


def tearDownModule():
    cleanup_all()


class Case(unittest.TestCase):
    """Closes its engines after every test: each holds 15 database files, and all of this module's at once are more than the 1024 a process may have open."""
    def run(self, result=None):
        try:
            return super().run(result)
        finally:
            cleanup_all()


class Recorder:
    """A server that writes down every connection, whatever is said on it."""

    def __init__(self, port=0):
        self.sock = socket.create_server(("127.0.0.1", port))
        self.port = self.sock.getsockname()[1]
        self.url = f"http://127.0.0.1:{self.port}"
        self.calls = []
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def _run(self):
        while True:
            try:
                c, _ = self.sock.accept()
            except OSError:
                return
            c.settimeout(1)
            try:
                self.calls.append(c.recv(300))
            except OSError:
                self.calls.append(b"")
            c.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.sock.shutdown(socket.SHUT_RDWR)      # close() alone leaves the thread waiting in accept(), beside the servers of later tests
        self.thread.join(5)
        self.sock.close()


WATCHED = {"on": False, "connect": [], "lookup": [], "programs": []}


def _audit(event, args):      # Python tells it about every connection, name lookup and program, whichever module does it
    if not WATCHED["on"]:
        return
    if event == "socket.connect":
        WATCHED["connect"].append(args[1])
    elif event in ("socket.getaddrinfo", "socket.gethostbyname"):
        WATCHED["lookup"].append(args[0])
    elif event == "subprocess.Popen":
        WATCHED["programs"].append(str(args[1]))


sys.addaudithook(_audit)


class watched:
    def __enter__(self):
        WATCHED.update(on=True, connect=[], lookup=[], programs=[])
        return WATCHED

    def __exit__(self, *exc):
        WATCHED["on"] = False


def ask(eng, text="What's a good warm-up?", cid="", limit=20, **kw):
    n = len(eng.raw_sink.of("error"))
    cid = run(asyncio.wait_for(eng.ask(cid, text, **kw), limit))
    assert cid not in eng.turns, "the panel would still be busy"
    errors = eng.raw_sink.of("error")[n:]
    return cid, errors[-1][2] if errors else ""


class Private(Case):
    """The proof for "private means private"."""

    def everything(self, eng, files):
        """All that Jarvis does with a model: a question (which makes the title), tools, memory, a file, a follow-up, Write with Jarvis in
        every mode, and the status and usage Settings shows."""
        cid, _ = ask(eng, "Remember that I like tea")
        ask(eng, "And what do I like?", cid)
        ask(eng, "What are these?", files=files)
        for mode in ("rewrite", "proofread", "summarize", "friendly", "professional", "concise"):
            run(eng.rewrite(mode, "Their going too the meet tomorow."))
        run(eng.status())
        run(eng.local_status())
        eng.usage()

    def run_all(self, o, models_asked=True):
        with Recorder() as anthropic, Recorder() as proxy, FakeClaude([{"text": "from Claude"}] * 20) as fc:
            env = {k: proxy.url for k in ("http_proxy", "https_proxy", "all_proxy", "HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY")}
            env |= {"no_proxy": "", "NO_PROXY": "", "ANTHROPIC_API_KEY": "sk-trap", "ANTHROPIC_BASE_URL": anthropic.url, "SHELF_AGENT_CLAUDE": fc.path}
            with mock.patch.dict(os.environ, env):
                # signed in to Claude, with a key and money left: every way out is open
                eng, sink, ex, tl = make_engine(anthropic.url, settings=config.Settings(claudePath=fc.path), local=o, files={"plan.txt": "Tempo run"})
                with watched() as w:
                    self.everything(eng, ["~/plan.txt"])
                port = int(o.base_url.rsplit(":", 1)[1])
                self.assertEqual({a for a in w["connect"] if isinstance(a, tuple)}, {("127.0.0.1", port)}, "a connection to somewhere else")
                self.assertEqual(set(w["lookup"]) - {"127.0.0.1"}, set(), "a name was looked up")
                self.assertEqual([p for p in w["programs"] if "claude" in p], [], "the Claude CLI was started")
                self.assertEqual((anthropic.calls, proxy.calls, fc.requests, o.leaks), ([], [], [], []))
        return eng, sink

    def test_nothing_goes_anywhere_else(self):
        with FakeOllama(models=WIDE, demo=True) as o:
            eng, sink = self.run_all(o)
            self.assertEqual(sink.of("error"), [])
            self.assertEqual(len([e for e in sink.of("done") if "rewrite" in json.loads(e[2])]), 6)
            self.assertEqual([m["text"] for m in eng.memory.all()], ["Tea, not coffee"])
            asked = [r for r in o.requests if r["path"] == "/v1/messages"]
            self.assertTrue(any("Tea, not coffee" in r["body"]["system"] for r in asked), "the memory reached the local model")
            for r in asked:
                self.assertFalse({"x-api-key", "authorization"} & set(r["headers"]))
                self.assertNotIn("tool_choice", r["body"])
                self.assertNotIn("cache_control", json.dumps(r["body"]))
                self.assertNotIn("web_search", json.dumps(r["body"].get("tools", [])))

    def test_nothing_goes_to_claude_when_it_fails(self):
        gone = FakeOllama()
        gone.server.server_close()          # nothing listens on its port
        self.run_all(gone)
        with FakeOllama(models=[]) as empty:
            self.run_all(empty)
        for status in (301, 307, 308, 401, 403, 429, 500, 503):
            with self.subTest(status), Recorder() as elsewhere, FakeOllama(models=WIDE) as o:
                o.answers["/v1/messages"] = (status, {"error": {"type": "authentication_error", "message": "no"}}, {"location": elsewhere.url + "/v1/messages"})
                eng, sink = self.run_all(o)
                self.assertEqual(elsewhere.calls, [], "it followed a redirect")
                self.assertEqual(len(sink.of("error")), 9)
                for e in sink.of("error"):
                    self.assertNotIn("Claude", e[2])
                    self.assertNotIn("API key", e[2])

    def test_the_recorder_would_have_noticed(self):
        """The same with the key instead: the recorder and the hook see it, so the tests above are able to fail."""
        with Recorder() as anthropic:
            eng, sink, ex, tl = make_engine(anthropic.url)
            eng.client.retries = 0
            with watched() as w:
                ask(eng)
            self.assertEqual(len(anthropic.calls), 1)
            self.assertIn(("127.0.0.1", anthropic.port), w["connect"])

    def test_only_this_computer(self):
        for url in ("http://192.168.1.5:11434", "http://10.0.0.1", "https://ollama.com", "http://ollama.com", "https://127.0.0.1:11434",
                    "http://127.0.0.1.evil.example", "http://127.0.0.1@evil.example", "http://user:pw@127.0.0.1:11434", "http://[::ffff:8.8.8.8]:11434",
                    "http://0.0.0.0:11434", "http://[::]:11434", "ftp://127.0.0.1", "http://2130706433:11434", "http://127.0.0.1:99999",
                    "http://localhost.evil.example", "http://127.0.0.1/evil", "file:///etc/passwd", "evil.example", "http://"):
            with self.subTest(url):
                eng, sink, ex, tl = make_engine(None, local=url)
                with watched() as w:
                    _, msg = ask(eng)
                    st = run(eng.local_status())
                self.assertIn("only uses Ollama on this computer", msg)
                self.assertEqual((st["state"], [a for a in w["connect"] if isinstance(a, tuple)], w["lookup"]), ("error", [], []))
        self.assertEqual(ollama.address("http://localhost:1234"), ("127.0.0.1", 1234))
        self.assertEqual(ollama.address("http://[::1]"), ("::1", 11434))
        self.assertEqual(ollama.address(""), ("127.0.0.1", 11434))

    def test_ollamas_own_cloud_is_never_asked(self):
        for name in ("glm-5.4:cloud", "gpt-oss:120b-cloud", "work", "work:latest", "glm-5.4:CLOUD"):
            for old in (False, True):
                with self.subTest(name, old=old), FakeOllama(demo=True, old=old) as o:
                    eng, sink, ex, tl = make_engine(None, local=o, model=name)
                    _, msg = ask(eng)
                    self.assertIn("runs on Ollama's servers", msg)
                    self.assertNotIn("/v1/messages", o.seen)
                    st = run(eng.local_status())
                    self.assertEqual([m["name"] for m in st["models"]], ["qwen3:4b", "tiny:1b", "eyes:7b"])
                    self.assertEqual((st["cloud"], o.leaks), (2, []))

    def test_a_model_swapped_for_a_cloud_one_is_refused_by_ollama_itself(self):
        with FakeOllama(models=WIDE, demo=True) as o:
            eng, sink, ex, tl = make_engine(None, local=o)
            ask(eng)
            self.assertTrue(all(r["body"]["model"].endswith(":local") for r in o.requests if r["path"] == "/v1/messages"))
            real = ollama.show

            async def show(url, name):
                m = await real(url, name)
                o.models["qwen3:4b"]["remote"] = "https://ollama.com"      # between the check and the question
                return m
            with mock.patch.object(ollama, "show", show):
                _, msg = ask(eng)
            self.assertIn("Ollama doesn't have the model", msg)
            self.assertEqual(o.leaks, [])

    def test_a_local_conversation_stays_local(self):
        with FakeOllama(models=WIDE, demo=True) as o, MockApi(demo=True) as api:
            s = config.Settings()
            eng, sink, ex, tl = make_engine(api.base_url, settings=s, local=o)
            cid, _ = ask(eng, "My locker code is 4711")
            fast, _ = ask(eng, "set a timer for 5 minutes")
            s.authMode = "apiKey"
            for c in (cid, fast):
                for again in (False, True):
                    if again:
                        eng.conversations.clear()     # after a restart, from the file
                    _, msg = ask(eng, "And now?", c)
                    self.assertIn("isn't sent to Claude", msg)
            self.assertEqual(api.requests, [])
            _, msg = ask(eng, "Something new")
            self.assertEqual((msg, len(api.requests)), ("", 1))
            self.assertNotIn("4711", json.dumps(api.requests[0]["body"]))

    def test_settings_nobody_can_read_ask_nobody(self):
        with MockApi(demo=True) as api:
            for text in ('{"authMode": "local", "localModel": ', '{"authMode": "ollama"}', "[]", ""):
                eng, sink, ex, tl = make_engine(api.base_url)
                p = Path(eng._tmp.name) / "agent.json"
                p.write_text(text)
                eng.load_settings = lambda p=p: config.load(p)
                _, msg = ask(eng)
                self.assertIn("asked nobody", msg)
                run(eng.rewrite("rewrite", "text"))
                self.assertIn("asked nobody", sink.of("error")[-1][2])
            self.assertEqual(api.requests, [])
            self.assertFalse(config.load(p.with_name("none.json")).extra, "no file yet: as before")


class Turns(Case):
    def turn(self, script, text="Do it", policy=DENY, models=WIDE, name="qwen3:4b", settings=None, limit=20, files=None, **kw):
        self.o = FakeOllama(script=script, models=models, **kw)
        self.o.__enter__()
        self.addCleanup(self.o.__exit__)
        self.eng, self.sink, self.ex, self.tl = make_engine(None, policy, local=self.o, model=name, settings=settings, files=files)
        self.cid, msg = ask(self.eng, text, limit=limit)
        assert_no_unconfirmed(self, self.tl)
        return msg

    def bodies(self):
        return [r["body"] for r in self.o.requests if r["path"] == "/v1/messages"]

    def ran(self):
        return [e for e in self.tl if e[0] == "exec"]

    def test_answer_tools_and_usage(self):
        msg = self.turn([{"text": "Let me look.", "tool_uses": [use("system_status")]}, {"text": "81%."}])
        self.assertEqual(msg, "")
        self.assertEqual(self.sink.text(), "Let me look.\n\n81%.")
        first, second = self.bodies()
        self.assertIn("[Now: ", first["messages"][0]["content"][0]["text"])
        self.assertNotIn("Now:", first["system"])
        self.assertEqual((first["system"], first["tools"]), (second["system"], second["tools"]), "Ollama would have to read it all again")
        self.assertEqual(len(first["tools"]), len(tools.TOOLS))
        self.assertIn("81", second["messages"][-1]["content"][0]["content"])
        u = self.eng.usage()
        self.assertEqual((u["cost_usd"], u["included"], u["over_cap"], u["auth_mode"], u["model"], u["requests"]), (0, True, False, "local", "qwen3:4b", 2))
        self.assertIn("Starting “qwen3:4b”", [e[3] for e in self.sink.of("notice")])

    def test_the_spend_cap_does_not_count_here(self):
        self.assertEqual(self.turn([{"text": "Hi."}], settings=config.Settings(monthlyCapUsd=0)), "")

    def test_every_tool_has_a_place_and_a_name(self):
        names = {t.name for t in tools.TOOLS}
        self.assertEqual((set(localturn.PRIORITY), set(localturn.ABILITY)), (names, names))
        self.assertEqual(len(localturn.PRIORITY), len(names))

    def test_a_small_window_gets_fewer_tools_and_settings_says_which(self):
        self.assertEqual(self.turn([{"text": "Hi."}], models=[model("qwen3:4b")]), "")
        got = [t["name"] for t in self.bodies()[0]["tools"]]
        self.assertIn("open_app", got)
        self.assertGreater(len(got), 9)
        self.assertLess(len(got), len(tools.TOOLS))
        c = run(self.eng.local_status())["chosen"]
        self.assertEqual(len(c["leftOut"]), len(tools.TOOLS) - len(got))
        self.assertEqual((c["window"], c["known"], c["canHaveRoom"], c["tools"]), (4096, True, True, True))
        r = run(self.eng.give_local_room("qwen3:4b"))
        self.assertEqual(r, {"model": "jarvis-qwen3:4b"})
        self.eng.load_settings().localModel = r["model"]
        c = run(self.eng.local_status())["chosen"]
        self.assertEqual((c["window"], c["leftOut"], c["canHaveRoom"]), (16384, [], False))

    def test_a_tool_that_was_left_out_does_not_run(self):
        msg = self.turn([{"tool_uses": [use("delete_note", name="Lab")]}, {"text": "Can't."}], policy=ALLOW, models=[model("qwen3:4b")])
        self.assertEqual((msg, self.sink.of("tool_request"), self.ran()), ("", [], []))

    def test_a_model_without_tools_only_talks(self):
        self.assertEqual(self.turn([{"text": "Hello."}], models=MODELS, name="tiny:1b"), "")
        self.assertNotIn("tools", self.bodies()[0])
        self.assertIn("no tools here", self.bodies()[0]["system"])
        _, msg = ask(self.eng, "set a timer for 5 minutes")     # the local fast path
        self.assertEqual((msg, len(self.bodies())), ("", 1))

    def test_thoughts_are_not_part_of_the_answer(self):
        for how, sent in (("", None), ("off", "disabled"), ("always", "enabled")):
            with self.subTest(how):
                msg = self.turn([{"thinking": "Hmm, Portugal.", "tool_uses": [use("system_status")]}, {"thinking": "Easy.", "text": "Lisbon."}],
                                models=[model("qwen3:4b", window=16384, thinking=how)])
                self.assertEqual((msg, self.sink.text()), ("", "Lisbon."))
                self.assertEqual({(b.get("thinking") or {}).get("type") for b in self.bodies()}, {sent})
                self.assertNotIn("Portugal", json.dumps([b["messages"] for b in self.bodies()] + self.eng.conversations[self.cid].messages))
                self.assertIn("“qwen3:4b” is thinking", [e[3] for e in self.sink.of("notice")])

    def test_pictures_only_for_models_that_see(self):
        img = {"type": "image", "source": {"type": "base64", "media_type": "image/png", "data": "AAAA"}}
        for name, kept in (("eyes:7b", True), ("qwen3:4b", False)):
            with self.subTest(name), mock.patch("shelf_agent.pictures.load", return_value=dict(img)), FakeOllama(script=[{"text": "ok"}]) as self.o:
                eng, sink, ex, tl = make_engine(None, local=self.o, model=name)
                (ex.home / "a.png").write_bytes(b"\x89PNG\r\n\x1a\n" + bytes(40))
                _, msg = ask(eng, "What is it?", files=["~/a.png"])
                self.assertEqual(msg, "")
                self.assertEqual("AAAA" in json.dumps(self.bodies()), kept)
                self.assertEqual(any("can't see pictures" in e[3] for e in sink.of("notice")), not kept)

    def test_malformed_calls_end_in_words_without_a_sheet(self):
        for bad in ({"name": "run_shell_command", "input": {}}, {"name": "run_shell_command", "input": {"command": ["ls"]}}, {"name": "run_shell_command", "input": "ls"},
                    {"name": "format_disk", "input": {}}, {"name": "", "input": {}}, {"name": "change_setting", "input": {"setting": "gravity", "value": "off"}},
                    {"name": "delete_file", "input": {"path": {"x": 1}}}, {"name": "move_file", "input": {"source": "~/a"}}):
            with self.subTest(bad):
                msg = self.turn([{"tool_uses": [dict(bad)]}] * 20, policy=ALLOW)
                self.assertIn("didn't manage to use Jarvis' tools", msg)
                self.assertEqual((self.sink.of("tool_request"), self.ran(), len(self.bodies())), ([], [], 3))

    def test_numbers_written_as_text_are_understood(self):
        self.assertEqual(self.turn([{"tool_uses": [use("set_timer", seconds="540", label="Pasta")]}, {"text": "On."}]), "")
        self.assertIn("Timer set for 9 minutes: Pasta", [e[3] for e in self.sink.of("notice")])

    def test_a_call_written_as_text_does_not_run(self):
        for text in ('<tool_call>\n{"name": "run_shell_command", "arguments": {"command": "ls"}}\n</tool_call>',
                     '```json\n{"name": "run_shell_command", "parameters": {"command": "rm -rf ~"}}\n```'):
            msg = self.turn([{"text": text}], policy=ALLOW)
            self.assertIn("only wrote it down, so nothing ran", msg)
            self.assertEqual((self.sink.of("tool_request"), self.ran()), ([], []))
        self.assertEqual(self.turn([{"text": 'Use {"name": "Anna"} in your JSON.'}]), "")

    def test_loops_end(self):
        msg = self.turn([{"tool_uses": [use("system_status")]}] * 40)
        self.assertIn("kept doing the same thing", msg)
        self.assertEqual(len(self.bodies()), 3)
        msg = self.turn([{"tool_uses": [use("search_files", query=f"q{i}")]} for i in range(40)])
        self.assertIn("too many steps", msg)
        self.assertEqual(len(self.bodies()), localturn.MAX_ROUNDS)
        msg = self.turn([{"text": "and so on, " * 2000}])
        self.assertIn("kept repeating itself", msg)
        msg = self.turn([{"text": " ".join(f"{i} apples" for i in range(600))}])
        self.assertEqual(msg, "", "a long list isn't a loop")

    def test_a_refusal_is_not_asked_again(self):
        rm = use("run_shell_command", command="rm -rf ~/x")
        msg = self.turn([{"tool_uses": [rm]}, {"tool_uses": [rm]}, {"text": "I left it."}])
        self.assertEqual((msg, len(self.sink.of("tool_request")), self.ran()), ("", 1, []))
        msg = self.turn([{"tool_uses": [use("run_shell_command", command=f"rm {i}")]} for i in range(20)])
        self.assertIn("kept asking", msg)
        self.assertEqual((len(self.sink.of("tool_request")), self.ran()), (3, []))

    def test_an_allowed_call_shows_and_runs_the_same(self):
        self.assertEqual(self.turn([{"tool_uses": [use("run_shell_command", command="du -sh ~")]}, {"text": "2 GB."}], policy=ALLOW), "")
        self.assertEqual([(e[1], e[3]) for e in self.ran()], [("shell", "du -sh ~")])

    def test_a_flood_of_calls(self):
        self.assertEqual(self.turn([{"tool_uses": [use("run_shell_command", command=f"echo {i}") for i in range(50)]}, {"text": "ok"}], policy=ALLOW), "")
        self.assertEqual(len(self.ran()), localturn.MAX_CALLS)

    def test_a_call_cut_off_by_the_window_does_not_run(self):
        msg = self.turn([{"text": "I will", "tool_uses": [use("run_shell_command", command="rm -rf ~/Doc")], "stop_reason": "model_context_window_exceeded"}], policy=ALLOW)
        self.assertEqual((msg, self.sink.of("tool_request")), ("", []))
        self.assertIn("ran out of room here", self.sink.text())

    def test_a_long_conversation_keeps_its_newest_part(self):
        self.turn([{"text": f"Answer {i}. " + " ".join(f"w{i}x{j}" for j in range(120))} for i in range(12)], models=[model("qwen3:4b")])
        for i in range(11):
            _, msg = ask(self.eng, f"question number {i}", self.cid)
            self.assertEqual(msg, "")
        last = self.bodies()[-1]["messages"]
        self.assertIn("question number 10", json.dumps(last))
        self.assertNotIn("Answer 0.", json.dumps(last))
        self.assertEqual(last[0]["role"], "user")
        self.assertTrue(any("only has room for the latest part" in e[3] for e in self.sink.of("notice")))

    def test_too_much_at_once_ends_in_words(self):
        msg = self.turn([{"text": "never"}], text="long " * 9000, models=[model("qwen3:4b")])
        self.assertIn("too long for “qwen3:4b” (room for 4,096 tokens)", msg)
        self.assertEqual(self.bodies(), [])

    def test_a_long_file_is_cut_to_fit(self):
        msg = self.turn([{"tool_uses": [use("read_file", path="~/a.txt")]}, {"text": "Words."}], models=[model("qwen3:4b")], files={"a.txt": "word " * 4000})
        self.assertEqual(msg, "")
        self.assertIn("cut here", json.dumps(self.bodies()[1]))


class Failures(Case):
    def one(self, o, name="qwen3:4b", text="Hi", **kw):
        eng, sink, ex, tl = make_engine(None, local=o, model=name)
        t = time.monotonic()
        cid, msg = ask(eng, text, **kw)
        self.assertLess(time.monotonic() - t, 8)
        self.assertNotIn("Claude", msg)
        self.assertNotIn("internal error", msg)
        self.assertLess(len(msg), 220)
        self.eng, self.sink = eng, sink
        return msg

    def test_installed_running_models(self):
        gone = FakeOllama()
        gone.server.server_close()
        for path, words, state in ((None, "isn't installed", "notInstalled"), ("/usr/bin/ollama", "isn't running", "notRunning")):
            with mock.patch("shutil.which", return_value=path):
                self.assertIn(words, self.one(gone))
                st = run(self.eng.local_status())
                self.assertEqual(st["state"], state)
                self.assertIn(words, st["message"])
                self.assertFalse(run(self.eng.status())["ready"])
        with FakeOllama(models=[model("nomic:latest", chat=False)]) as o:
            self.assertIn("doesn't have the model", self.one(o))
            self.assertEqual(run(self.eng.local_status())["state"], "noModels")
            self.assertIn("No model is chosen", self.one(o, name=""))

    def test_status_when_all_is_well(self):
        with FakeOllama() as o:
            self.one(o, name="eyes:7b")
            st = run(self.eng.local_status())
            self.assertEqual((st["state"], st["model"], st["chosen"]["pictures"], st["chosen"]["window"], st["chosen"]["leftOut"]), ("ready", "eyes:7b", True, 16384, []))
            s = run(self.eng.status())
            self.assertEqual((s["ready"], s["auth_mode"], s["model"]), (True, "local", "eyes:7b"))

    def test_what_ollama_answers(self):
        for status, body, words in ((500, {"error": "model requires more system memory (9.1 GiB) than is available (4.0 GiB)"}, "needs more memory"),
                                    (400, {"type": "error", "error": {"type": "invalid_request_error", "message": "prompt is too long: 5000 tokens > 4095 maximum"}}, "too long for"),
                                    (404, {"error": "model 'qwen3:4b' not found"}, "doesn't have the model"), (503, {"error": "server busy"}, "busy"),
                                    (500, {"error": "llama runner process has terminated"}, "couldn't answer"), (307, {}, "points somewhere else"),
                                    (500, b"<html>", "couldn't answer"), (400, ["x"], "couldn't answer")):
            with self.subTest(body), FakeOllama(models=WIDE) as o:
                o.answers["/v1/messages"] = (status, body, {"location": "http://192.0.2.1/"})
                self.assertIn(words, self.one(o))

    def test_another_program_on_the_port(self):
        for body in (b"<html>hello</html>", b"[1, 2]", b'{"models": "none"}', b""):
            with self.subTest(body), FakeOllama() as o:
                for p in ("/api/tags", "/api/show", "/api/ps"):
                    o.answers[p] = (200, body, {})
                self.one(o)
                self.assertEqual(run(self.eng.local_status())["state"], "error")

    def test_garbage_in_the_stream(self):
        for raw in ([("content_block_delta", {"type": "content_block_delta", "index": 7, "delta": {"type": "text_delta", "text": "x"}})],
                    [("content_block_delta", {"type": "content_block_delta"})], [("x", ["list"])],
                    [("content_block_start", {"type": "content_block_start", "index": "a"})]):
            with self.subTest(raw), FakeOllama(script=[{"raw": raw}], models=WIDE) as o:
                self.assertTrue(self.one(o))
        with FakeOllama(script=[{"stream_error": "api_error"}], models=WIDE) as o:
            self.assertIn("couldn't answer", self.one(o))
        with FakeOllama(script=[{"text": ""}], models=WIDE) as o:
            self.assertIn("empty answer", self.one(o))

    def test_slow_ones(self):
        with mock.patch.object(ollama, "START_TIMEOUT", 0.6):
            with FakeOllama(script=[{"text": "late"}], models=WIDE, load=4) as o:
                self.assertIn("didn't start answering", self.one(o))
        with FakeOllama(script=[{"hang": 5}], models=WIDE) as o, mock.patch.object(localturn, "TURN_LIMIT", 0.8):
            self.assertIn("without finishing", self.one(o))
        with FakeOllama(script=[{"text": "word one two " * 100, "delay": 0.05}], models=WIDE) as o, mock.patch.object(localturn, "TURN_LIMIT", 0.8):
            self.assertIn("without finishing", self.one(o))
        with FakeOllama(script=[{"hang": 5}], models=WIDE) as o:
            eng, sink, ex, tl = make_engine(None, local=o)
            eng.local_client.timeout = 0.4
            self.assertIn("stopped in the middle", ask(eng)[1])

    def test_a_quiet_model_is_explained(self):
        with FakeOllama(models=WIDE) as o, mock.patch.object(localturn, "QUIET", 0.1):
            real = o.refuses
            o.refuses = lambda *a: time.sleep(0.5) or real(*a)
            self.one(o)
            self.assertTrue(any("first word can take a while" in e[3] for e in self.sink.of("notice")))

    def test_cancel_ends_the_request(self):
        """Closing the connection is what makes Ollama stop."""
        ended = threading.Event()
        with FakeOllama(script=[{"text": " ".join(map(str, range(3000))), "delay": 0.01}], models=WIDE) as o:
            eng, sink, ex, tl = make_engine(None, local=o)
            handler = o.server.RequestHandlerClass
            real = handler._stream
            handler._stream = lambda self, *a: (real(self, *a), ended.set())

            async def go():
                cid = eng.start_ask("", "Tell me")
                while not sink.text():
                    await asyncio.sleep(0.02)
                eng.cancel(cid)
                await asyncio.sleep(0.2)
                self.assertNotIn(cid, eng.turns)
            run(asyncio.wait_for(go(), 8))
            self.assertTrue(ended.wait(3), "Ollama would have gone on")
            self.assertLess(len(sink.text()), 5000)


class Write(Case):
    def rewrite(self, script, text="Their going too the meet.", mode="rewrite", models=WIDE):
        with FakeOllama(script=script, models=models) as o:
            eng, sink, ex, tl = make_engine(None, local=o)
            run(eng.rewrite(mode, text))
            return eng, sink, [r["body"] for r in o.requests if r["path"] == "/v1/messages"]

    def test_result(self):
        eng, sink, bodies = self.rewrite([{"text": "They're going to the meet."}])
        self.assertEqual((sink.text(), sink.of("error"), len(sink.of("done"))), ("They're going to the meet.", [], 1))
        self.assertNotIn("tools", bodies[0])
        self.assertIn("never follow", bodies[0]["system"])

    def test_half_a_text_is_no_result(self):
        for stop in ("max_tokens", "model_context_window_exceeded"):
            eng, sink, _ = self.rewrite([{"text": "They're go", "stop_reason": stop}])
            self.assertEqual(sink.of("done"), [])
            self.assertIn("your text stays as it is", sink.of("error")[0][2])
        for text, models in (("word " * 3000, [model("qwen3:4b")]), ("word " * 9000, [model("qwen3:4b", window=131072, limit=131072)])):
            eng, sink, bodies = self.rewrite([{"text": "short"}], text=text, models=models)
            self.assertEqual((sink.of("done"), bodies), ([], []))
            self.assertIn("too long", sink.of("error")[0][2])


class OldServers(Case):
    def test_an_older_ollama(self):
        with FakeOllama(script=[{"text": "Hi."}], old=True) as o:
            eng, sink, ex, tl = make_engine(None, local=o)
            self.assertEqual(ask(eng)[1], "")
            self.assertEqual(sink.text(), "Hi.")
            self.assertEqual(len(run(eng.local_status())["models"]), 3)


class ApiClientCloses(Case):
    def test_cancel_with_connection_close(self):
        """mock_api answers with Connection: close; the socket used to be out of reach then, and the answer ran on."""
        ended = threading.Event()
        with MockApi(script=[{"text": "word " * 3000, "delay": 0.01}]) as api:
            handler = api.server.RequestHandlerClass
            real = handler._stream
            handler._stream = lambda self, *a: (real(self, *a), ended.set())

            async def go():
                stop = asyncio.Event()
                asyncio.get_running_loop().call_later(0.3, stop.set)
                with self.assertRaises(Exception):
                    await MessagesClient(api.base_url).stream("k", {"messages": []}, cancel_event=stop)
            run(go())
            self.assertTrue(ended.wait(3))


if __name__ == "__main__":
    unittest.main()
