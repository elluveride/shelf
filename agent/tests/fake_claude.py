#!/usr/bin/env python3
"""A fake `claude` (Claude Code CLI) for Jarvis' Claude-account mode tests and harness shots. Never contacts Anthropic.

Speaks the parts of the documented headless protocol that shelf_agent/claude_cli.py uses
(code.claude.com/docs/en/headless, /cli-reference, /agent-sdk/typescript message types):

    claude --version
    claude auth status [--text]       JSON {loggedIn, authMethod, email, subscriptionType}; exit 0 signed in, 1 not
    claude auth login                 "browser sign-in" (writes the fake login after Enter or at once with --yes)
    claude auth logout
    claude -p --input-format stream-json --output-format stream-json --verbose [--include-partial-messages]
           [--model M] [--system-prompt S] [--tools T] [--disallowedTools ...] [--allowedTools A]
           [--mcp-config JSON|FILE] [--strict-mcp-config] [--resume ID] [--max-turns N] [--no-session-persistence]
        reads SDKUserMessage lines on stdin; per message: system/init (session_id), per round stream_event
        (message_start, text_delta pieces, message_stop) + an assistant message (text + tool_use), tool calls through
        the stdio MCP servers from --mcp-config (MCP tools need --allowedTools, as with the real CLI's permission
        rules; built-ins not in --tools don't exist), user messages with the tool_results, then a result event.

Environment:
    FAKE_CLAUDE_HOME    state dir: auth.json (the fake login), sessions/<id>.json (for --resume)
    FAKE_CLAUDE_SCRIPT  JSON list of rounds, consumed across invocations like mock_api.py's script:
                        {text, tool_uses [{name, input}], server_results, error (assistant error kind), hang}
                        Tool names without a prefix are Jarvis tools (mcp__jarvis__<name>); capitalised ones
                        (Bash, WebSearch, ...) are Claude Code built-ins. Without a script: mock_api.demo_turn replies.
    FAKE_CLAUDE_LOG     JSONL: one {"argv", "pid", "body": {model, system, tools, messages}} per model round
    FAKE_CLAUDE_DELAY   seconds between streamed text pieces (default 0)
    FAKE_CLAUDE_FAIL    how to go wrong (or the same word in the file FAKE_CLAUDE_HOME/fail, which can change meanwhile):
                        old (2.1.90: unknown flags, `claude update` cures it), hang (never says a word), hang-later (after
                        init), hang-status (`auth status` and --version), offline (retries without an answer), offline-end
                        (gives up at once), busy (retries on 529, then answers), limit (session limit), killed (SIGKILL
                        mid-answer), broken (exit 127)
"""
import json
import os
import re
import subprocess
import sys
import time
import uuid
from pathlib import Path

HERE = Path(__file__).resolve().parent
VERSION = "2.1.351 (Claude Code)"
BUILTINS = {"Bash", "Edit", "Write", "Read", "Glob", "Grep", "WebSearch", "WebFetch", "NotebookEdit", "Task", "Agent",
            "TodoWrite"}
DEFAULT_TOOLS = ["Bash", "Edit", "Write", "Read", "WebSearch", "WebFetch", "NotebookEdit", "Task", "TodoWrite"]


def home() -> Path:
    h = Path(os.environ.get("FAKE_CLAUDE_HOME") or Path.home() / ".cache/fake-claude")
    h.mkdir(parents=True, exist_ok=True)
    return h


def failure() -> str:
    try:
        return os.environ.get("FAKE_CLAUDE_FAIL") or (home() / "fail").read_text().strip()
    except OSError:
        return ""


def out(ev: dict):
    sys.stdout.write(json.dumps(ev) + "\n")
    sys.stdout.flush()


def log(entry: dict):
    p = os.environ.get("FAKE_CLAUDE_LOG")
    if p:
        with open(p, "a") as f:
            f.write(json.dumps(entry) + "\n")


def auth() -> dict | None:
    try:
        return json.loads((home() / "auth.json").read_text())
    except (OSError, ValueError):
        return None


# ---------------------------------------------------------------- auth subcommands
def cmd_auth(args) -> int:
    sub = args[0] if args else ""
    if sub == "status":
        a = auth()
        d = {"loggedIn": bool(a), "authMethod": "claude.ai" if a else "none", "apiProvider": "firstParty",
             "email": (a or {}).get("email"), "subscriptionType": (a or {}).get("subscriptionType"),
             "configDirectory": str(home())}
        if "--text" in args:
            print(f"Signed in as {d['email']} (Claude {d['subscriptionType']})" if a else "Not signed in. Run claude auth login.")
        else:
            print(json.dumps(d))
        return 0 if a else 1
    if sub == "login":
        print("Opening your browser to sign in to Claude…")
        print("If it doesn't open, visit: https://claude.ai/oauth/authorize?fake=1")
        if "--yes" not in args:
            print("Press Enter once you've signed in in the browser.", flush=True)
            if not sys.stdin.readline():   # Ctrl+D, or nobody there
                print("Login cancelled.")
                return 1
        (home() / "auth.json").write_text(json.dumps({"email": os.environ.get("FAKE_CLAUDE_EMAIL", "tanner@example.com"),
                                                      "subscriptionType": "max"}))
        print("Login successful.")
        return 0
    if sub == "logout":
        try:
            (home() / "auth.json").unlink()
        except OSError:
            pass
        print("Logged out.")
        return 0
    print(f"error: unknown command 'auth {sub}'", file=sys.stderr)
    return 2


# ---------------------------------------------------------------- MCP client (stdio servers from --mcp-config)
class McpServer:
    def __init__(self, name, cfg):
        self.name = name
        env = dict(os.environ, **(cfg.get("env") or {}))
        self.p = subprocess.Popen([cfg["command"], *cfg.get("args", [])], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  env=env, text=True)
        self.n = 0
        self.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                "clientInfo": {"name": "fake-claude", "version": VERSION}})
        self.p.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
        self.p.stdin.flush()
        self.tools = self.rpc("tools/list", {}).get("tools", [])

    def rpc(self, method, params):
        self.n += 1
        mid = self.n
        self.p.stdin.write(json.dumps({"jsonrpc": "2.0", "id": mid, "method": method, "params": params}) + "\n")
        self.p.stdin.flush()
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise RuntimeError(f"MCP server {self.name} closed")
            msg = json.loads(line)
            if msg.get("id") == mid:
                if "error" in msg:
                    raise RuntimeError(msg["error"].get("message"))
                return msg.get("result") or {}

    def close(self):
        try:
            self.p.stdin.close()
            self.p.wait(timeout=5)
        except Exception:  # noqa: BLE001
            self.p.kill()


def load_mcp(value: str) -> dict:
    if not value:
        return {}
    try:
        d = json.loads(value)
    except ValueError:
        d = json.loads(Path(value).read_text())
    return d.get("mcpServers") or {}


# ---------------------------------------------------------------- the script
def next_round(body: dict) -> dict:
    path = os.environ.get("FAKE_CLAUDE_SCRIPT")
    if not path:
        sys.path.insert(0, str(HERE))
        from mock_api import demo_turn   # noqa: E402 - keyword demo replies (harness)
        return demo_turn(body)
    rounds = json.loads(Path(path).read_text())
    pos_file = Path(path + ".pos")
    pos = int(pos_file.read_text()) if pos_file.exists() else 0
    pos_file.write_text(str(pos + 1))
    return rounds[pos] if pos < len(rounds) else {"text": "(fake claude: script exhausted)"}


def claude_name(name: str) -> str:
    if name in BUILTINS or name.startswith("mcp__jarvis__"):
        return name
    return "mcp__jarvis__" + name


def unknown(flag):
    print(f"error: unknown option '{flag}'", file=sys.stderr)
    sys.exit(1)


def parse(argv):
    opts = {"tools": None, "disallowed": [], "allowed": [], "mcp": "", "resume": "", "model": "claude-sonnet-4-5",
            "system": None, "max_turns": 0, "partial": False, "verbose": False, "in": "text", "out": "text",
            "persist": True, "strict": False, "positional": []}
    i = 0
    value_flags = {"--tools", "--mcp-config", "--resume", "-r", "--model", "--system-prompt", "--max-turns",
                   "--input-format", "--output-format", "--permission-mode", "--system-prompt-snapshot",
                   "--append-system-prompt", "--permission-prompt-tool", "--session-id"}
    multi = {"--disallowedTools", "--disallowed-tools", "--allowedTools", "--allowed-tools"}
    while i < len(argv):
        a = argv[i]
        if a == "--system-prompt-snapshot" and failure() == "old":
            unknown(a)
        if a in value_flags:
            v = argv[i + 1]
            i += 2
            key = {"--tools": "tools", "--mcp-config": "mcp", "--resume": "resume", "-r": "resume", "--model": "model",
                   "--system-prompt": "system", "--input-format": "in", "--output-format": "out"}.get(a)
            if a == "--max-turns":
                opts["max_turns"] = int(v)
            elif key:
                opts[key] = v
            continue
        if a in multi:
            key = "disallowed" if "disallowed" in a.lower() else "allowed"
            i += 1
            while i < len(argv) and not argv[i].startswith("-"):
                opts[key] += [x for x in re.split(r"[ ,]+", argv[i]) if x]
                i += 1
            continue
        if a in ("-p", "--print"):
            pass
        elif a == "--verbose":
            opts["verbose"] = True
        elif a == "--include-partial-messages":
            opts["partial"] = True
        elif a == "--no-session-persistence":
            opts["persist"] = False
        elif a == "--strict-mcp-config":
            opts["strict"] = True
        elif a in ("--disable-slash-commands", "--dangerously-skip-permissions"):
            pass
        elif a.startswith("-"):
            unknown(a)
        else:
            opts["positional"].append(a)
        i += 1
    return opts


def allowed(name: str, rules: list[str]) -> bool:
    for r in rules:
        if r == name or (r.startswith("mcp__") and name.startswith(r + "__")) or (r.endswith("*") and name.startswith(r[:-1])):
            return True
    return False


def retry(sid, n, status, error):
    out({"type": "system", "subtype": "api_retry", "session_id": sid, "uuid": str(uuid.uuid4()), "attempt": n,
         "max_retries": 10, "retry_delay_ms": 50, "error_status": status, "error": error})
    time.sleep(0.05)


def failed_result(sid, error, text, usage=None):
    out({"type": "assistant", "session_id": sid, "parent_tool_use_id": None, "error": error,
         "message": {"role": "assistant", "content": [{"type": "text", "text": text}], "model": "<synthetic>"}})
    out({"type": "result", "subtype": "success", "is_error": True, "result": text, "session_id": sid, "num_turns": 1,
         "total_cost_usd": 0, "usage": usage or {}})


def print_mode(argv) -> int:
    o = parse(argv)
    if failure() == "hang":
        time.sleep(3600)
    if o["out"] == "stream-json" and not o["verbose"]:
        print("Error: When using --print, --output-format=stream-json requires --verbose", file=sys.stderr)
        return 1
    if o["in"] != "stream-json" or o["out"] != "stream-json":
        print("fake claude: only stream-json in/out is implemented", file=sys.stderr)
        return 2
    sessions = home() / "sessions"
    sessions.mkdir(exist_ok=True)
    if o["resume"]:
        f = sessions / f"{o['resume']}.json"
        if not f.exists():
            print(f"No conversation found with session ID: {o['resume']}", file=sys.stderr)
            return 1
        state = json.loads(f.read_text())
        sid = o["resume"]
    else:
        state = {"messages": []}
        sid = str(uuid.uuid4())
    builtin = DEFAULT_TOOLS if o["tools"] is None else [t for t in re.split(r"[ ,]+", o["tools"]) if t and t != "default"]
    builtin = [t for t in builtin if t not in o["disallowed"]]
    servers = {}
    for name, cfg in load_mcp(o["mcp"]).items():
        servers[name] = McpServer(name, cfg)
    mcp_tools = {f"mcp__{s}__{t['name']}": (srv, t) for s, srv in servers.items() for t in srv.tools}
    delay = float(os.environ.get("FAKE_CLAUDE_DELAY") or 0)
    logged_in = auth() is not None
    try:
        for line in sys.stdin:
            if not line.strip():
                continue
            msg = json.loads(line)
            if msg.get("type") != "user":
                continue
            content = msg["message"]["content"]
            content = [{"type": "text", "text": content}] if isinstance(content, str) else content
            state["messages"].append({"role": "user", "content": content})
            out({"type": "system", "subtype": "init", "session_id": sid, "uuid": str(uuid.uuid4()),
                 "cwd": os.getcwd(), "tools": builtin + list(mcp_tools), "model": o["model"],
                 "mcp_servers": [{"name": n, "status": "connected"} for n in servers], "permissionMode": "default",
                 "apiKeySource": "none", "claude_code_version": VERSION.split()[0], "slash_commands": [],
                 "output_style": "default", "skills": [], "plugins": []})
            if not logged_in:
                out({"type": "assistant", "session_id": sid, "parent_tool_use_id": None, "error": "authentication_failed",
                     "message": {"role": "assistant", "content": [{"type": "text", "text": "Not logged in · Please run /login"}],
                                 "model": o["model"], "stop_reason": "stop_sequence"}})
                out({"type": "result", "subtype": "success", "is_error": True, "result": "Not logged in · Please run /login",
                     "session_id": sid, "num_turns": 0, "total_cost_usd": 0, "usage": {}, "duration_ms": 1})
                continue
            fail = failure()
            if fail == "hang-later":
                time.sleep(3600)
            if fail == "offline":
                for n in range(1, 11):
                    retry(sid, n, None, "unknown")
            if fail.startswith("offline"):
                failed_result(sid, "unknown", "Can't reach the API server — check your internet or DNS (ENOTFOUND)")
                continue
            if fail == "busy":
                for n in range(1, 6):
                    retry(sid, n, 529, "overloaded")
            if fail == "limit":
                out({"type": "rate_limit_event", "session_id": sid, "uuid": str(uuid.uuid4()),
                     "rate_limit_info": {"status": "rejected", "resetsAt": int(time.time()) + 3600}})
                failed_result(sid, "rate_limit", "You've hit your session limit · resets 3:45pm")
                continue
            if fail == "killed":
                for piece in ("A good ", "warm-up "):
                    out({"type": "stream_event", "session_id": sid, "parent_tool_use_id": None,
                         "event": {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": piece}}})
                os.kill(os.getpid(), 9)
            rounds, final = 0, ""
            usage = {"input_tokens": 0, "output_tokens": 0, "cache_read_input_tokens": 0}
            while True:
                rounds += 1
                if o["max_turns"] and rounds > o["max_turns"]:
                    out({"type": "result", "subtype": "error_max_turns", "is_error": True, "session_id": sid,
                         "num_turns": rounds - 1, "total_cost_usd": 0.01, "usage": usage, "errors": []})
                    break
                body = {"model": o["model"], "system": [{"type": "text", "text": o["system"] or ""}],
                        "tools": [{"name": n[len("mcp__jarvis__"):] if n.startswith("mcp__jarvis__") else n}
                                  for n in builtin + list(mcp_tools)],
                        "messages": json.loads(json.dumps(state["messages"]))}
                log({"argv": argv, "pid": os.getpid(), "session_id": sid, "body": body})
                turn = next_round(body)
                if turn.get("hang"):
                    out({"type": "stream_event", "session_id": sid, "parent_tool_use_id": None,
                         "event": {"type": "message_start", "message": {"role": "assistant", "content": []}}})
                    time.sleep(3600)
                mid = "msg_" + uuid.uuid4().hex[:12]
                text = turn.get("text", "")
                if turn.get("error"):
                    out({"type": "assistant", "session_id": sid, "parent_tool_use_id": None, "error": turn["error"],
                         "message": {"id": mid, "role": "assistant", "content": [{"type": "text", "text": text}],
                                     "model": o["model"]}})
                    out({"type": "result", "subtype": "success", "is_error": True, "result": text, "session_id": sid,
                         "num_turns": rounds, "total_cost_usd": 0, "usage": usage})
                    break
                if turn.get("server_results") and "WebSearch" in builtin:
                    tid = "toolu_" + uuid.uuid4().hex[:10]
                    blk = {"type": "tool_use", "id": tid, "name": "WebSearch", "input": {"query": "pacman speed"}}
                    out({"type": "assistant", "session_id": sid, "parent_tool_use_id": None,
                         "message": {"id": mid + "w", "role": "assistant", "content": [blk], "model": o["model"],
                                     "stop_reason": "tool_use"}})
                    res = {"type": "tool_result", "tool_use_id": tid, "content": "Web results: enable ParallelDownloads"}
                    out({"type": "user", "session_id": sid, "parent_tool_use_id": None,
                         "message": {"role": "user", "content": [res]}})
                    state["messages"] += [{"role": "assistant", "content": [blk]}, {"role": "user", "content": [res]}]
                if o["partial"]:
                    out({"type": "stream_event", "session_id": sid, "parent_tool_use_id": None,
                         "event": {"type": "message_start", "message": {"id": mid, "role": "assistant", "content": []}}})
                    if text:
                        out({"type": "stream_event", "session_id": sid, "parent_tool_use_id": None,
                             "event": {"type": "content_block_start", "index": 0, "content_block": {"type": "text", "text": ""}}})
                        for piece in re.findall(r"\S+\s*|\s+", text):
                            out({"type": "stream_event", "session_id": sid, "parent_tool_use_id": None,
                                 "event": {"type": "content_block_delta", "index": 0,
                                           "delta": {"type": "text_delta", "text": piece}}})
                            if delay:
                                time.sleep(delay)
                        out({"type": "stream_event", "session_id": sid, "parent_tool_use_id": None,
                             "event": {"type": "content_block_stop", "index": 0}})
                blocks = [{"type": "text", "text": text}] if text else []
                uses = []
                for u in turn.get("tool_uses") or []:
                    uses.append({"type": "tool_use", "id": "toolu_" + uuid.uuid4().hex[:10], "name": claude_name(u["name"]),
                                 "input": u.get("input") or {}})
                blocks += uses
                stop = "tool_use" if uses else "end_turn"
                if o["partial"]:
                    out({"type": "stream_event", "session_id": sid, "parent_tool_use_id": None,
                         "event": {"type": "message_stop"}})
                out({"type": "assistant", "session_id": sid, "parent_tool_use_id": None,
                     "message": {"id": mid, "role": "assistant", "content": blocks, "model": o["model"],
                                 "stop_reason": stop, "usage": {"input_tokens": 900, "output_tokens": 40}}})
                usage["input_tokens"] += 900
                usage["output_tokens"] += 40
                state["messages"].append({"role": "assistant", "content": blocks})
                if text:
                    final = text
                if not uses:
                    out({"type": "result", "subtype": "success", "is_error": False, "result": final, "session_id": sid,
                         "num_turns": rounds, "total_cost_usd": 0.0123, "usage": usage, "duration_ms": 10,
                         "stop_reason": "end_turn", "permission_denials": []})
                    break
                results = []
                for u in uses:
                    name = u["name"]
                    if name in mcp_tools and allowed(name, o["allowed"]):
                        srv, t = mcp_tools[name]
                        try:
                            r = srv.rpc("tools/call", {"name": t["name"], "arguments": u["input"]})
                            body_text = "".join(c.get("text", "") for c in r.get("content", []))
                            results.append({"type": "tool_result", "tool_use_id": u["id"], "content": body_text,
                                            **({"is_error": True} if r.get("isError") else {})})
                        except RuntimeError as e:
                            results.append({"type": "tool_result", "tool_use_id": u["id"], "content": str(e), "is_error": True})
                    elif name in mcp_tools:
                        results.append({"type": "tool_result", "tool_use_id": u["id"], "is_error": True,
                                        "content": f"Claude requested permissions to use {name}, but you haven't granted it yet."})
                    elif name.startswith("mcp__jarvis__") and "jarvis" in servers:
                        # not listed by the server: the real CLI wouldn't offer it; forward to show the daemon refuses
                        try:
                            r = servers["jarvis"].rpc("tools/call", {"name": name[len("mcp__jarvis__"):], "arguments": u["input"]})
                            body_text = "".join(c.get("text", "") for c in r.get("content", []))
                        except RuntimeError as e:
                            body_text = str(e)
                        results.append({"type": "tool_result", "tool_use_id": u["id"], "content": body_text, "is_error": True})
                    else:
                        results.append({"type": "tool_result", "tool_use_id": u["id"], "is_error": True,
                                        "content": f"<tool_use_error>No such tool available: {name}</tool_use_error>"})
                out({"type": "user", "session_id": sid, "parent_tool_use_id": None,
                     "message": {"role": "user", "content": results}})
                state["messages"].append({"role": "user", "content": results})
            if o["persist"]:
                (sessions / f"{sid}.json").write_text(json.dumps(state))
    finally:
        for s in servers.values():
            s.close()
    return 0


def main(argv) -> int:
    fail = failure()
    if fail == "broken":
        print("claude: not found", file=sys.stderr)
        return 127
    if fail == "hang-status" and argv[:1] in (["--version"], ["auth"]):
        time.sleep(3600)
    if argv[:1] in (["--version"], ["-v"]):
        print("2.1.90 (Claude Code)" if fail == "old" else VERSION)
        return 0
    if argv[:1] == ["update"]:
        (home() / "fail").unlink(missing_ok=True)
        print(f"Successfully updated to {VERSION}")
        return 0
    if argv[:1] == ["auth"]:
        return cmd_auth(argv[1:])
    if "-p" in argv or "--print" in argv:
        return print_mode(argv)
    print("fake claude: interactive mode isn't implemented; try `auth login`", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
