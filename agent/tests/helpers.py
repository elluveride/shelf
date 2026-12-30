"""Shared test scaffolding: a recording sink that plays the user at the confirmation sheet, a fake executor that
records instead of touching the system, and one timeline both write to, so tests can prove ordering:
every consequential execution comes after its ToolRequest and an explicit Allow."""
import asyncio
import json
import os
import sqlite3
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))

from shelf_agent import config  # noqa: E402
from shelf_agent.api import MessagesClient  # noqa: E402
from shelf_agent.engine import Engine  # noqa: E402
from shelf_agent.keyring import StaticKey  # noqa: E402
from shelf_agent.ledger import Ledger  # noqa: E402
from shelf_agent.system import App, Executor, Result  # noqa: E402


class _NoWait(sqlite3.Connection):
    """Every engine gets three new databases, and each waited for the disk: beside a few builds the suite took minutes
    instead of seconds and ran into ctest's limit. Nothing here has to survive a power cut."""
    def __init__(self, *a, **kw):
        super().__init__(*a, **kw)
        super().execute("PRAGMA synchronous=OFF")

    def execute(self, sql, *a):
        return super().execute("PRAGMA synchronous=OFF" if sql.startswith("PRAGMA synchronous=") else sql, *a)


_connect = sqlite3.connect
sqlite3.connect = lambda *a, **kw: _connect(*a, **{"factory": _NoWait, **kw})


class Timeline(list):
    def add(self, *item):
        self.append(item)


class RecorderSink:
    """policy(tool, command, detail_json) -> True (Allow) | False (Don't Allow) | None (never answer)."""

    def __init__(self, timeline: Timeline, policy=None):
        self.t = timeline
        self.policy = policy or (lambda tool, command, detail: False)
        self.engine = None
        self.done_event = asyncio.Event()

    def delta(self, cid, text):
        self.t.add("delta", cid, text)

    def tool_request(self, cid, rid, tool, command, detail):
        self.t.add("tool_request", cid, rid, tool, command, detail)
        decision = self.policy(tool, command, detail)
        if decision is not None:
            def answer():
                self.t.add("confirm", rid, bool(decision))
                self.engine.confirm(rid, bool(decision))
            asyncio.get_running_loop().call_soon(answer)

    def notice(self, cid, kind, text, undo_id):
        self.t.add("notice", cid, kind, text, undo_id)

    def done(self, cid, info):
        self.t.add("done", cid, info)
        self.done_event.set()

    def error(self, cid, message):
        self.t.add("error", cid, message)
        self.done_event.set()

    # views
    def of(self, kind):
        return [e for e in self.t if e[0] == kind]

    def text(self):
        return "".join(e[2] for e in self.of("delta"))


class FakeExecutor(Executor):
    """Answers system queries with canned values, records commands, and records consequential operations after the
    guard check. Files under `home` (a temp dir) are real, so write/move tests check the disk too."""

    def __init__(self, timeline: Timeline, home: Path, files=None, clipboard="", search=None, apps=None):
        super().__init__(home=home)
        self.t = timeline
        self.commands: list[list[str]] = []
        self.spawned: list[list[str]] = []
        self._clipboard = clipboard
        self._search = search or []
        self._apps = apps if apps is not None else [
            App("org.mozilla.firefox", "Firefox", "/usr/share/applications/org.mozilla.firefox.desktop"),
            App("org.shelf.terminal", "Terminal", "/usr/share/applications/org.shelf.terminal.desktop"),
            App("org.shelf.settings", "System Settings", "/usr/share/applications/org.shelf.settings.desktop"),
            App("org.kde.kate", "Kate", "/usr/share/applications/org.kde.kate.desktop")]
        for rel, content in (files or {}).items():
            p = home / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(content)

    async def run(self, argv, timeout=10, cwd=None, stdin=None):
        self.commands.append(list(argv))
        self.t.add("command", list(argv))
        joined = " ".join(argv)
        if argv[:2] == ["wpctl", "get-volume"]:
            return Result(0, "Volume: 0.50\n")
        if argv[:2] == ["brightnessctl", "-m"]:
            return Result(0, "intel_backlight,backlight,600,60%,1000\n")
        if "IsDark" in joined:
            return Result(0, "(false,)\n")
        if argv[:3] == ["nmcli", "radio", "wifi"] and len(argv) == 3:
            return Result(0, "enabled\n")
        if argv[:2] == ["bluetoothctl", "show"]:
            return Result(0, "Powered: no\n")
        return Result(0, "")

    def spawn(self, argv):
        self.spawned.append(list(argv))
        self.t.add("spawn", list(argv))
        return True

    def apps(self):
        return self._apps

    async def search_files(self, query, limit):
        return self._search[:limit]

    async def clipboard(self):
        return self._clipboard

    async def status(self):
        return {"battery_percent": 81, "battery_status": "Discharging", "volume_percent": 50, "wifi_on": True}

    async def notify(self, title, body, opens=""):
        self.t.add("notify", title, body)
        return Result(0)

    # consequential: guard first (raises without an Allow), then record
    async def shell(self, command, cwd, grant):
        self.guard.consume(grant)
        self.t.add("exec", "shell", grant, command)
        return Result(0, "ok\n")

    async def write_file(self, path, content, append, grant):
        r = await super().write_file(path, content, append, grant)
        self.t.add("exec", "write_file", grant, path)
        return r

    async def move(self, src, dst, grant):
        r = await super().move(src, dst, grant)
        self.t.add("exec", "move_file", grant, f"{src} -> {dst}")
        return r

    async def trash(self, path, grant):
        self.guard.consume(grant)
        os.remove(path) if Path(path).is_file() else None
        self.t.add("exec", "delete_file", grant, path)
        return Result(0)

    # memory: reversible (recorded as "memory"), or consequential after outside content (recorded as "exec")
    async def memory_add(self, store, text, conversation, grant):
        mid = await super().memory_add(store, text, conversation, grant)
        self.t.add(*(("exec", "remember", grant, text) if grant is not None else ("memory", "add", text)))
        return mid

    async def memory_delete(self, store, mid, grant):
        ok = await super().memory_delete(store, mid, grant)
        self.t.add(*(("exec", "forget_memory", grant, str(mid)) if grant is not None else ("memory", "delete", str(mid))))
        return ok

    async def mcp_call(self, server, remote, args, grant, read_only):
        out = await super().mcp_call(server, remote, args, grant, read_only)   # guard first (unless read-only)
        self.t.add(*(("mcp_read", f"{server.cfg.name}.{remote}", json.dumps(args, sort_keys=True)) if read_only else
                     ("exec", "mcp", grant, f"{server.cfg.name}.{remote} {json.dumps(args, sort_keys=True)}")))
        return out


FAKE_CLAUDE = str(HERE / "fake_claude.py")


class FakeClaude:
    """Claude account mode backend for tests: points the engine at tests/fake_claude.py with a script, a fake login
    and a request log. `requests` mirrors MockApi.requests: one {"argv", "body": {model, system, tools, messages}} per
    model round the fake ran."""

    def __init__(self, script=None, logged_in=True, delay=0.0, demo=False):
        self.tmp = tempfile.TemporaryDirectory()
        d = Path(self.tmp.name)
        self.home = d / "claude-home"
        self.home.mkdir()
        if logged_in:
            (self.home / "auth.json").write_text(json.dumps({"email": "tanner@example.com", "subscriptionType": "max"}))
        self.script = d / "script.json"
        self.script.write_text(json.dumps(list(script or [])))
        self.log = d / "requests.jsonl"
        self.demo = demo
        self.delay = delay
        self.path = FAKE_CLAUDE
        self.base_url = "http://127.0.0.1:9"   # unused: no Messages API in this mode
        self._saved = {}

    def __enter__(self):
        env = {"FAKE_CLAUDE_HOME": str(self.home), "FAKE_CLAUDE_LOG": str(self.log),
               "FAKE_CLAUDE_DELAY": str(self.delay)}
        if not self.demo:
            env["FAKE_CLAUDE_SCRIPT"] = str(self.script)
        for k in ("FAKE_CLAUDE_HOME", "FAKE_CLAUDE_LOG", "FAKE_CLAUDE_DELAY", "FAKE_CLAUDE_SCRIPT", "FAKE_CLAUDE_FAIL"):
            self._saved[k] = os.environ.pop(k, None)
        os.environ.update(env)
        return self

    def __exit__(self, *exc):
        for k, v in self._saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        self.tmp.cleanup()

    def fail(self, how: str):
        """One of fake_claude.py's FAKE_CLAUDE_FAIL words, "" = work again."""
        (self.home / "fail").write_text(how)

    def set_script(self, script):
        self.script.write_text(json.dumps(list(script)))
        Path(str(self.script) + ".pos").unlink(missing_ok=True)

    @property
    def requests(self) -> list[dict]:
        if not self.log.exists():
            return []
        return [json.loads(line) for line in self.log.read_text().splitlines() if line.strip()]

    def argv_value(self, argv, flag):
        return argv[argv.index(flag) + 1] if flag in argv else None


def make_engine(base_url, policy=None, key="sk-test-mock", settings=None, files=None, clipboard="", search=None,
                confirm_timeout=5.0, memories=None, claude: FakeClaude | None = None, local=None, model="qwen3:4b"):
    """local: a FakeOllama, or its address; then nothing else is used, and base_url and key stay as traps."""
    tmp = tempfile.TemporaryDirectory()
    home = Path(tmp.name) / "home"
    home.mkdir()
    timeline = Timeline()
    sink = RecorderSink(timeline, policy)
    ex = FakeExecutor(timeline, home, files=files, clipboard=clipboard, search=search)
    s = settings or config.Settings()
    if claude is not None:   # Claude account mode: no API key at all, the fake CLI instead
        s.authMode, s.claudePath, key = "claude", claude.path, None
    elif local is not None:
        s.authMode, s.localModel, s.localUrl = "local", model, local if isinstance(local, str) else local.base_url
    if claude is None and not s.claudePath:
        # Never the developer's real `claude`: with no key, "auto" mode would find ~/.local/bin/claude and run real
        # requests on his plan (RewriteTest.test_no_key did once the CLI was installed). An explicit path is the
        # only place looked at.
        s.claudePath = "/nonexistent/claude"
    eng = Engine(sink, executor=ex, client=MessagesClient(base_url or "http://127.0.0.1:9", retries=2, retry_delay=0.01),
                 key_provider=StaticKey(key), ledger=Ledger(Path(tmp.name) / "usage.sqlite3"),
                 settings_loader=lambda: s, data_dir=Path(tmp.name) / "data", confirm_timeout=confirm_timeout)
    sink.engine = eng
    eng._tmp = tmp   # keep the temp dir alive with the engine
    for m in memories or []:
        eng.memory.add(m)

    def cleanup():
        eng.ledger.close()
        eng.close()
        try:
            asyncio.run(eng.mcp.close())
        except RuntimeError:
            pass
        tmp.cleanup()
    eng.cleanup = cleanup
    _ENGINES.append(eng)
    return eng, sink, ex, timeline


_ENGINES = []


def cleanup_all():
    """tearDownModule hook: close ledgers and remove temp homes."""
    while _ENGINES:
        _ENGINES.pop().cleanup()


def assert_no_unconfirmed(testcase, timeline):
    """The M5 gate: every consequential execution follows its own ToolRequest and an explicit Allow for that id."""
    requested, allowed = {}, set()
    for i, e in enumerate(timeline):
        if e[0] == "tool_request":
            requested[e[2]] = i
        elif e[0] == "confirm" and e[2]:
            testcase.assertIn(e[1], requested, "Allow for a request that was never shown")
            allowed.add(e[1])
        elif e[0] == "exec":
            grant = e[2]
            testcase.assertIn(grant, requested, f"{e[1]} ran without a ToolRequest")
            testcase.assertIn(grant, allowed, f"{e[1]} ran without the user's Allow")
            allowed.discard(grant)   # one Allow, one execution


def run(coro):
    return asyncio.run(coro)
