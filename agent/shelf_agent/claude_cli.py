"""'Claude account' mode: Jarvis runs on the owner's Claude subscription through the official Claude Code CLI.

The daemon never touches Claude credentials. It starts the `claude` binary (which owns sign-in, tokens and
refresh) in headless mode and speaks its documented stream-json protocol; Anthropic counts that usage against the
Claude plan (support.claude.com/en/articles/15036540, "Use the Claude Agent SDK with your Claude plan").

One Ask = one `claude -p` process (code.claude.com/docs/en/cli-reference, code.claude.com/docs/en/headless):

    claude -p --input-format stream-json --output-format stream-json --verbose --include-partial-messages
           --model <model> --system-prompt <Jarvis personality + rules> --system-prompt-snapshot off
           --tools "" | "WebSearch"                  no built-in Bash/Read/Edit/Write: every action goes through Jarvis
           --disallowedTools Bash Edit Write NotebookEdit WebFetch
           --mcp-config <json> --strict-mcp-config   only Jarvis' own MCP server (mcp_bridge.py), never ~/.claude.json's
           --allowedTools mcp__jarvis[,WebSearch]    Claude Code doesn't prompt; Jarvis' tools show their own sheet
           --permission-mode default --disable-slash-commands --max-turns 16
           [--resume <session_id>]                   conversation continuity (the session id comes from system/init)

stdin gets one SDKUserMessage line ({"type": "user", "message": {"role": "user", "content": [...]}}); stdout
streams system/init, stream_event (text_delta), assistant, user (tool results), result. Cancel = kill the process
group (the CLI and the MCP bridge it spawned).

Jarvis' tools reach Claude through an MCP server: Claude Code spawns mcp_bridge.py (stdio), which forwards
tools/list and tools/call over a private Unix socket (0700 dir, per-turn random token) to ToolBridge here; the
engine runs each call through its normal tool path, so consequential tools still show the confirmation sheet and
nothing runs without Allow.
"""
import asyncio
import json
import os
import re
import secrets
import shutil
import signal
import sys
import tempfile
import time
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path

BRIDGE_SERVER = "jarvis"                          # tools appear to Claude as mcp__jarvis__<tool>
BRIDGE_SCRIPT = Path(__file__).with_name("mcp_bridge.py")
INSTALL_COMMAND = "curl -fsSL https://claude.ai/install.sh | bash"   # code.claude.com/docs/en/setup (native install)
AUR_PACKAGE = "claude-code"
LOGIN_COMMAND = ["auth", "login"]                 # `claude auth login` (cli-reference: CLI commands)
STATUS_COMMAND = ["auth", "status"]               # JSON; exit 0 signed in, 1 not
# Built-in tools that act on the machine. --tools "" already removes them; denying them as well is belt and braces.
DENIED_BUILTINS = ["Bash", "Edit", "Write", "NotebookEdit", "WebFetch"]
# Never let a key in the daemon's environment override the subscription (authentication docs: precedence).
SCRUB_ENV = ("ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN", "SHELF_AGENT_FAKE_KEY", "CLAUDECODE")

# --system-prompt-snapshot, the newest flag chat_argv() passes, came with this version (cli-reference). System Settings
# compares with the same number (jarvissettings.cpp kMinVersion).
MIN_VERSION = (2, 1, 257)

# No request may hang: how long the CLI may take to say its first line, and then stay silent while no tool runs (a
# confirmation sheet may wait far longer). Its own retries talk (system/api_retry), so silence means it is stuck.
START_TIMEOUT = float(os.environ.get("SHELF_AGENT_CLI_SILENCE") or 45)
STALL_TIMEOUT = float(os.environ.get("SHELF_AGENT_CLI_SILENCE") or 150)
OFFLINE_RETRIES = 3       # connection attempts without any HTTP answer before we call it offline (the CLI goes to 10)

# What went wrong, then what to do about it. "Settings > Jarvis" in a message makes the UI offer that pane.
STILL_WORKS = "Timers, volume and opening apps still work."
NOT_INSTALLED_MESSAGE = "Jarvis needs Claude Code, which isn't installed. Settings > Jarvis walks you through it."
OUTDATED_MESSAGE = "Your Claude Code is too old for Jarvis. Open Settings > Jarvis and choose Update…"
BROKEN_MESSAGE = "Claude Code won't start. Open Settings > Jarvis and install it again."
SIGNED_OUT_MESSAGE = "Jarvis isn't signed in to Claude. Open Settings > Jarvis and choose Sign In…"
OFFLINE_MESSAGE = f"Jarvis can't reach Claude. Check your internet connection, then try again. {STILL_WORKS}"
STALLED_MESSAGE = "Claude Code stopped answering, so Jarvis stopped waiting. Try again."
KILLED_MESSAGE = "Claude Code was closed before it finished. Try again."
BUSY_MESSAGE = "Claude's servers are busy. Try again in a minute."
MODEL_MESSAGE = "Your Claude plan can't use the chosen model. Pick another one in Settings > Jarvis."


def version_tuple(text: str) -> tuple[int, ...]:
    m = re.search(r"(\d+)\.(\d+)\.(\d+)", text or "")
    return tuple(int(x) for x in m.groups()) if m else ()


def limit_message(text: str = "", resets_at: float = 0) -> str:
    """The plan's usage limit: when it resets ("You've hit your session limit · resets 3:45pm", or the epoch seconds of
    a rate_limit_event) and what still works."""
    when = ""
    epoch = re.search(r"\|(\d{10})\b", text)
    if epoch and not resets_at:
        resets_at = float(epoch.group(1))
    said = re.search(r"resets?\s+(?:at\s+)?([^·|\n]{2,40})", text, re.I)
    if said:
        when = said.group(1).strip().rstrip(".")
        when = ("at " if when[0].isdigit() else "") + when
    elif resets_at:
        t = datetime.fromtimestamp(resets_at)
        clock = t.strftime("%I:%M %p").lstrip("0")
        when = f"at {clock}" if t.date() == datetime.now().date() else f"{t:%a} {clock}"
    family = re.search(r"\b(opus|sonnet|haiku|fable)\b", text, re.I)
    out = "You've reached your Claude plan's usage limit" + (f" for {family.group(1).capitalize()}" if family else "") + "."
    if when:
        out += f" It resets {when}."
    if family:
        return out + " Until then, pick another model in Settings > Jarvis."
    return out + (" " if when else " Try again later. ") + STILL_WORKS


def candidates(configured: str = "") -> list[str]:
    """Where `claude` may live. An explicit path (agent.json claudePath, else $SHELF_AGENT_CLAUDE) is the only place
    looked at. Otherwise PATH, then the native installer's ~/.local/bin (the systemd user unit's PATH often lacks it).
    System Settings > Jarvis looks in the same places (jarvissettings.cpp claudeExecutable)."""
    explicit = configured or os.environ.get("SHELF_AGENT_CLAUDE", "")
    if explicit:
        return [os.path.expanduser(explicit)]
    out = []
    w = shutil.which("claude")
    if w:
        out.append(w)
    home = Path.home()
    out += [str(home / ".local/bin/claude"), str(home / ".claude/local/claude"), "/usr/bin/claude",
            "/usr/local/bin/claude"]
    return out


def find(configured: str = "") -> str | None:
    for c in candidates(configured):
        p = Path(c)
        if p.is_file() and os.access(p, os.X_OK):
            return str(p)
    return None


def child_env(extra: dict | None = None) -> dict:
    env = {k: v for k, v in os.environ.items() if k not in SCRUB_ENV}
    env.update(extra or {})
    return env


@dataclass
class AuthStatus:
    installed: bool = False
    path: str = ""
    logged_in: bool = False
    method: str = ""          # none | claude.ai | oauth_token | api_key | api_key_helper | third_party
    email: str = ""
    plan: str = ""
    version: str = ""
    outdated: bool = False
    error: str = ""
    checked: float = 0.0

    def as_dict(self) -> dict:
        return {"installed": self.installed, "path": self.path, "loggedIn": self.logged_in, "authMethod": self.method,
                "email": self.email, "plan": self.plan, "version": self.version, "outdated": self.outdated,
                "error": self.error}


def kill_group(p, sig=signal.SIGKILL):
    """The CLI and whatever it started (it runs in its own session). Ignores one that is already gone."""
    try:
        os.killpg(p.pid, sig)
    except (ProcessLookupError, PermissionError):
        try:
            p.send_signal(sig)
        except ProcessLookupError:
            pass


async def _run(argv, timeout=15.0, env=None) -> tuple[int, str, str]:
    try:
        p = await asyncio.create_subprocess_exec(*argv, stdin=asyncio.subprocess.DEVNULL, stdout=asyncio.subprocess.PIPE,
                                                 stderr=asyncio.subprocess.PIPE, env=env or child_env(), start_new_session=True)
    except OSError as e:
        return -1, "", e.strerror or str(e)
    try:
        out, err = await asyncio.wait_for(p.communicate(), timeout=timeout)
    except asyncio.TimeoutError:
        kill_group(p)
        return -1, "", "timed out"
    except asyncio.CancelledError:
        kill_group(p)
        raise
    return p.returncode, out.decode(errors="replace"), err.decode(errors="replace")


def parse_status(code: int, out: str) -> dict:
    """`claude auth status` prints JSON (authMethod, loggedIn, email, subscriptionType, ...) and exits 0 when signed
    in. Only these display fields are kept; the command never prints tokens."""
    try:
        d = json.loads(out)
    except ValueError:
        d = {}
    if not isinstance(d, dict):
        d = {}
    method = str(d.get("authMethod") or "")
    logged = code == 0 and bool(d.get("loggedIn", True)) and method != "none"
    return {"logged_in": logged, "method": method, "email": str(d.get("email") or ""),
            "plan": str(d.get("subscriptionType") or d.get("plan") or "")}


async def auth_status(configured: str = "") -> AuthStatus:
    st = AuthStatus(checked=time.monotonic())
    exe = find(configured)
    if not exe:
        return st
    st.installed, st.path = True, exe
    code, out, err = await _run([exe, "--version"], timeout=10)
    st.version = out.strip().split("\n")[0][:60] if code == 0 else ""
    v = version_tuple(st.version)
    st.outdated = bool(v) and v < MIN_VERSION
    if code != 0:   # it can't even say its version: broken or hanging, so don't wait for a second answer
        st.error = STALLED_MESSAGE if err == "timed out" else BROKEN_MESSAGE
        return st
    code, out, err = await _run([exe, *STATUS_COMMAND], timeout=15)
    d = parse_status(code, out)
    st.logged_in, st.method, st.email, st.plan = d["logged_in"], d["method"], d["email"], d["plan"]
    if code not in (0, 1):
        st.error = (err.strip() or out.strip())[-200:]
    return st


# ---------------------------------------------------------------- the tool bridge (daemon side)
class ToolBridge:
    """Unix socket the stdio MCP bridge talks to. One request per connection: a JSON line
    {"token", "op": "list" | "call", "name", "arguments"} -> one JSON line back."""

    def __init__(self):
        self.handlers: dict[str, object] = {}
        self.server = None
        self.loop = None
        self.dir = None
        self.path = ""

    async def start(self):
        loop = asyncio.get_running_loop()
        if self.server is not None and self.loop is loop:
            return
        if self.server is not None:   # a new event loop (tests): the old server died with its loop
            self.drop()
        self.loop = loop
        base = os.environ.get("XDG_RUNTIME_DIR") or tempfile.gettempdir()
        if not os.path.isdir(base) or len(base) > 60:
            base = tempfile.gettempdir()
        self.dir = tempfile.mkdtemp(prefix="shelf-agent-", dir=base)   # mode 0700
        self.path = os.path.join(self.dir, "tools.sock")
        self.server = await asyncio.start_unix_server(self._client, path=self.path)
        os.chmod(self.path, 0o600)

    def register(self, handler) -> str:
        token = secrets.token_hex(16)
        self.handlers[token] = handler
        return token

    def unregister(self, token: str):
        self.handlers.pop(token, None)

    def drop(self):
        """Forget the server without its (possibly closed) event loop."""
        if self.server is not None:
            for s in list(self.server.sockets or []):
                try:
                    s._sock.close() if hasattr(s, "_sock") else s.close()
                except Exception:  # noqa: BLE001
                    pass
            self.server = None
        if self.dir:
            shutil.rmtree(self.dir, ignore_errors=True)
            self.dir = None

    async def close(self):
        if self.server is not None:
            self.server.close()
            try:
                await self.server.wait_closed()
            except Exception:  # noqa: BLE001
                pass
            self.server = None
        if self.dir:
            shutil.rmtree(self.dir, ignore_errors=True)
            self.dir = None

    async def _client(self, reader, writer):
        try:
            line = await reader.readline()
            try:
                req = json.loads(line)
            except ValueError:
                req = {}
            handler = self.handlers.get(str(req.get("token", ""))) if isinstance(req, dict) else None
            if handler is None:
                resp = {"error": "this Jarvis request has ended"}
            elif req.get("op") == "list":
                resp = {"tools": handler.list_tools()}
            elif req.get("op") == "call":
                args = req.get("arguments")
                text, is_error = await handler.call_tool(str(req.get("name", "")), args if isinstance(args, dict) else {})
                resp = {"content": text, "isError": bool(is_error)}
            else:
                resp = {"error": "unknown op"}
            writer.write((json.dumps(resp) + "\n").encode())
            await writer.drain()
        except (ConnectionError, asyncio.IncompleteReadError):
            pass
        finally:
            writer.close()


def mcp_config(bridge: ToolBridge, token: str) -> dict:
    return {"mcpServers": {BRIDGE_SERVER: {
        "type": "stdio", "command": sys.executable, "args": [str(BRIDGE_SCRIPT)],
        "env": {"SHELF_AGENT_BRIDGE": bridge.path, "SHELF_AGENT_BRIDGE_TOKEN": token}}}}


# ---------------------------------------------------------------- one turn
class ClaudeError(Exception):
    def __init__(self, message: str, kind: str = "error"):
        super().__init__(message)
        # error | signed_out | rate_limit | resume_failed | max_turns | outdated | offline | stalled | killed | broken | busy
        self.kind = kind


# Texts of code.claude.com/docs/en/errors, lower case. Only ever matched against the CLI's own errors, never an answer.
OFFLINE_TEXTS = ("unable to connect", "can't reach the api", "can’t reach the api", "connection refused", "no internet route",
                 "connection dropped", "connection lost", "connection error", "couldn't connect through your proxy",
                 "internet connection", "fetch failed", "enotfound", "econnrefused", "econnreset", "ehostunreach",
                 "enetunreach", "etimedout", "eai_again", "failedtoopensocket")
LOGIN_TEXTS = ("/login", "auth login", "not logged in", "login expired", "session expired", "invalid api key",
               "failed to authenticate", "authentication_error", "oauth token")
LIMIT_TEXTS = ("usage limit", "limit reached", "you've hit your", "you’ve hit your", "spend limit")
BUSY_TEXTS = ("overloaded", "high load", "temporarily limiting", "529", "503")


def classify(text: str, resets_at: float = 0) -> ClaudeError | None:
    """A CLI error text as something the user can act on; None = nothing known."""
    low = text.lower()

    def has(words):
        return any(w in low for w in words)
    if "no conversation found" in low or ("session" in low and "not found" in low):
        return ClaudeError(text.strip()[-200:], "resume_failed")
    if "unknown option" in low or "unknown argument" in low or "unknown command" in low:
        return ClaudeError(OUTDATED_MESSAGE, "outdated")
    if has(LIMIT_TEXTS):
        return ClaudeError(limit_message(text, resets_at), "rate_limit")
    if has(LOGIN_TEXTS):
        return ClaudeError(SIGNED_OUT_MESSAGE, "signed_out")
    if has(OFFLINE_TEXTS):
        return ClaudeError(OFFLINE_MESSAGE, "offline")
    if has(BUSY_TEXTS):
        return ClaudeError(BUSY_MESSAGE, "busy")
    return None


@dataclass
class TurnResult:
    session_id: str = ""
    text: str = ""
    usage: dict = field(default_factory=dict)
    model: str = ""
    stop_reason: str = ""
    num_turns: int = 0
    tainted: bool = False


def model_args(model: str) -> list[str]:
    """--model only for an explicit choice: without it the CLI uses the account's default model ("" or "default")."""
    model = (model or "").strip()
    return ["--model", model] if model and model != "default" else []


def chat_argv(exe: str, model: str, system: str, web_search: bool, mcp: dict | None, resume: str = "",
              max_turns: int = 16, persist: bool = True) -> list[str]:
    """persist=False: the CLI keeps no transcript of this turn in ~/.claude (it has a picture of the screen in it)."""
    argv = [exe, "-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
            "--include-partial-messages", *model_args(model), "--system-prompt", system,
            "--system-prompt-snapshot", "off",
            "--tools", "WebSearch" if web_search else "",
            "--disallowedTools", *DENIED_BUILTINS,
            "--strict-mcp-config"]
    allowed = []
    if mcp is not None:
        argv += ["--mcp-config", json.dumps(mcp)]
        allowed.append(f"mcp__{BRIDGE_SERVER}")
    if web_search:
        allowed.append("WebSearch")
    if allowed:
        argv += ["--allowedTools", ",".join(allowed)]
    argv += ["--permission-mode", "default", "--disable-slash-commands", "--max-turns", str(max_turns)]
    if not persist:
        argv.append("--no-session-persistence")
    elif resume:
        argv += ["--resume", resume]
    return argv


def rewrite_argv(exe: str, model: str, system: str) -> list[str]:
    return [exe, "-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
            "--include-partial-messages", *model_args(model), "--system-prompt", system, "--tools", "",
            "--disallowedTools", *DENIED_BUILTINS, "--strict-mcp-config", "--permission-mode", "default",
            "--disable-slash-commands", "--no-session-persistence", "--max-turns", "1"]


EXTERNAL_TOOLS = {"WebSearch", "WebFetch"}
EXTERNAL_BLOCKS = {"web_search_tool_result", "web_fetch_tool_result"}


class Runner:
    """Runs one `claude -p` turn. Callbacks: on_text(str), on_session(str), on_round(), on_external(), on_wait(str): the
    CLI is retrying (what to show meanwhile)."""

    def __init__(self, argv, cwd, env, on_text=None, on_session=None, on_round=None, on_external=None, on_wait=None):
        self.argv, self.cwd, self.env = argv, cwd, env
        self.on_text = on_text or (lambda t: None)
        self.on_session = on_session or (lambda s: None)
        self.on_round = on_round or (lambda: None)
        self.on_external = on_external or (lambda: None)
        self.on_wait = on_wait or (lambda t: None)
        self.tools_running = 0      # Jarvis tool calls in progress (engine): silence is fine then
        self.tool_ended = 0.0
        self.resets_at = 0.0
        self.no_answer = 0
        self.proc = None
        self.lines_seen = 0
        self.stderr = b""

    async def settle(self, budget: float = 0.25):
        """Ordering barrier for the tool bridge: let stdout lines written before an MCP call get parsed first (the
        assistant message announcing the call, a WebSearch result that taints the conversation)."""
        end = time.monotonic() + budget
        await asyncio.sleep(0.01)
        while self.proc and self.proc.stdout and time.monotonic() < end:
            buf = getattr(self.proc.stdout, "_buffer", b"")
            if not buf:
                break
            await asyncio.sleep(0.005)

    async def run(self, content) -> TurnResult:
        res = TurnResult()
        try:
            self.proc = await asyncio.create_subprocess_exec(
                *self.argv, cwd=self.cwd, env=self.env, stdin=asyncio.subprocess.PIPE,
                stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE, start_new_session=True,
                limit=16 * 1024 * 1024)
        except OSError as e:
            raise ClaudeError(BROKEN_MESSAGE, "broken") from e
        err_task = asyncio.ensure_future(self.proc.stderr.read())
        try:
            msg = {"type": "user", "message": {"role": "user", "content": content}, "parent_tool_use_id": None,
                   "session_id": ""}
            try:
                self.proc.stdin.write((json.dumps(msg) + "\n").encode())
                await asyncio.wait_for(self.proc.stdin.drain(), timeout=START_TIMEOUT)
            except ConnectionError:
                pass   # it ended without reading: its output or exit code below says why
            except asyncio.TimeoutError:
                raise ClaudeError(STALLED_MESSAGE, "stalled") from None
            result = await self._read(res)
            try:
                self.proc.stdin.close()
            except (ConnectionError, RuntimeError):
                pass
            try:
                await asyncio.wait_for(self.proc.wait(), timeout=10)
            except asyncio.TimeoutError:
                self.kill()
            try:
                self.stderr = await asyncio.wait_for(err_task, timeout=5)
            except asyncio.TimeoutError:   # something it started still holds the pipe
                self.kill()
            if result is None:
                raise self._exit_error()
            self._check_result(result, res)
            return res
        except BaseException:
            self.kill()
            raise
        finally:
            if not err_task.done():
                err_task.cancel()

    def kill(self):
        p = self.proc
        if p is None or p.returncode is not None:
            return
        kill_group(p, signal.SIGTERM)
        asyncio.get_event_loop().call_later(2.0, self._hard_kill, p)

    @staticmethod
    def _hard_kill(p):
        if p.returncode is None:
            kill_group(p)

    async def _line(self) -> bytes:
        while True:
            limit = STALL_TIMEOUT if self.lines_seen else START_TIMEOUT
            try:
                return await asyncio.wait_for(self.proc.stdout.readline(), limit)
            except asyncio.TimeoutError:
                if self.tools_running or time.monotonic() - self.tool_ended < limit:
                    continue
                raise ClaudeError(STALLED_MESSAGE, "stalled") from None

    def _retrying(self, ev: dict):
        """system/api_retry: the CLI would go on for minutes; without a network, say so after a few seconds."""
        if ev.get("error_status") is None and not ev.get("no_response"):
            self.no_answer += 1
            if self.no_answer >= OFFLINE_RETRIES:
                raise ClaudeError(OFFLINE_MESSAGE, "offline")
            self.on_wait("Trying to reach Claude")
        else:
            self.on_wait("Claude is busy, trying again")

    async def _read(self, res: TurnResult):
        streamed = False
        assistant_error = ""
        while True:
            line = await self._line()
            if not line:
                return None if not assistant_error else {"type": "result", "is_error": True,
                                                         "subtype": "error_during_execution",
                                                         "result": "", "_assistant_error": assistant_error}
            self.lines_seen += 1
            try:
                ev = json.loads(line)
            except ValueError:
                continue
            if not isinstance(ev, dict):
                continue
            t = ev.get("type")
            if ev.get("parent_tool_use_id"):   # subagent traffic (none expected: no Agent tool)
                continue
            if t == "system" and ev.get("subtype") == "init":
                sid = str(ev.get("session_id") or "")
                if sid:
                    res.session_id = sid
                    self.on_session(sid)
                res.model = str(ev.get("model") or "")
            elif t == "system" and ev.get("subtype") == "api_retry":
                self._retrying(ev)
            elif t == "rate_limit_event":
                info = ev.get("rate_limit_info") or {}
                if info.get("status") == "rejected":
                    self.resets_at = float(info.get("resetsAt") or 0)
            elif t == "stream_event":
                self.no_answer = 0
                e = ev.get("event") or {}
                if e.get("type") == "message_start":
                    streamed = False
                    self.on_round()
                elif e.get("type") == "content_block_delta":
                    d = e.get("delta") or {}
                    if d.get("type") == "text_delta" and d.get("text"):
                        streamed = True
                        res.text += d["text"]
                        self.on_text(d["text"])
            elif t == "assistant":
                m = ev.get("message") or {}
                if ev.get("error"):
                    assistant_error = str(ev["error"])
                blocks = m.get("content") or []
                for b in blocks if isinstance(blocks, list) else []:
                    if not isinstance(b, dict):
                        continue
                    # an assistant message carrying `error` (signed out, rate limit) is the CLI's own notice, not an
                    # answer: the error mapping below says it in Jarvis' words instead
                    if b.get("type") == "text" and not streamed and b.get("text") and not ev.get("error"):
                        res.text += b["text"]
                        self.on_text(b["text"])
                    elif (b.get("type") in ("tool_use", "server_tool_use") and b.get("name") in EXTERNAL_TOOLS) \
                            or b.get("type") in EXTERNAL_BLOCKS or b.get("name") == "web_search":
                        res.tainted = True
                        self.on_external()
                if m.get("stop_reason"):
                    res.stop_reason = m["stop_reason"]
                if m.get("model"):
                    res.model = m["model"]
                streamed = False
            elif t == "result":
                if assistant_error:
                    ev["_assistant_error"] = assistant_error
                return ev

    def _exit_error(self) -> ClaudeError:
        tail = self.stderr.decode(errors="replace").strip()
        code = self.proc.returncode if self.proc else None
        if known := classify(tail, self.resets_at):
            return known
        if code is None or code < 0 or code in (130, 137, 143):   # a signal (128 + n through a shell wrapper)
            return ClaudeError(KILLED_MESSAGE, "killed")
        if code in (126, 127):
            return ClaudeError(BROKEN_MESSAGE, "broken")
        msg = tail.splitlines()[-1][:200].rstrip(".") if tail else f"exit code {code}"
        return ClaudeError(f"Claude Code stopped unexpectedly: {msg}. Try again.")

    def _check_result(self, ev: dict, res: TurnResult):
        res.usage = ev.get("usage") if isinstance(ev.get("usage"), dict) else {}
        res.num_turns = int(ev.get("num_turns") or 0)
        if ev.get("session_id"):
            res.session_id = str(ev["session_id"])
        if ev.get("stop_reason"):
            res.stop_reason = str(ev["stop_reason"])
        aerr = ev.get("_assistant_error", "")
        text = str(ev.get("result") or "") or "; ".join(map(str, ev.get("errors") or []))
        if aerr in ("authentication_failed", "oauth_org_not_allowed"):
            raise ClaudeError(SIGNED_OUT_MESSAGE, "signed_out")
        if aerr == "rate_limit":
            if any(w in text.lower() for w in BUSY_TEXTS):   # a throttle, not the plan's limit
                raise ClaudeError(BUSY_MESSAGE, "busy")
            raise ClaudeError(limit_message(text, self.resets_at), "rate_limit")
        if aerr in ("billing_error", "account_on_hold"):
            raise ClaudeError(text.strip() or "Your Claude account can't take requests right now. Check claude.ai.")
        if aerr == "model_not_found":
            raise ClaudeError(MODEL_MESSAGE)
        if ev.get("subtype") == "error_max_turns":
            raise ClaudeError("Jarvis stopped after too many steps. Try breaking the request up.", "max_turns")
        if ev.get("is_error") or str(ev.get("subtype", "success")) != "success":
            if known := classify(text, self.resets_at):
                raise known
            if aerr in ("overloaded", "server_error"):
                raise ClaudeError(BUSY_MESSAGE, "busy")
            raise ClaudeError(f"Claude couldn't answer: {text.strip()[:300] or ev.get('subtype')}")
