"""MCP client (IDEA.md 7.4): Jarvis loads Model Context Protocol servers configured in ~/.config/shelf/agent.json

    "mcpServers": {
        "strava":  {"command": "strava-mcp", "args": ["--stdio"], "env": {"TOKEN_FILE": "~/.strava"}},
        "github":  {"url": "http://127.0.0.1:3000/mcp", "headers": {"Authorization": "Bearer …"}},
        "weather": {"command": "weather-mcp", "readOnly": true},
        "old":     {"command": "x", "enabled": false}
    }

Transports: stdio (newline-delimited JSON-RPC 2.0 on the child's stdin/stdout) and streamable HTTP (POST JSON-RPC,
answer as application/json or a text/event-stream; Mcp-Session-Id kept). Stdlib only.

Tiers: every MCP tool is CONSEQUENTIAL (confirmation sheet with the server, tool and exact arguments) unless the
USER marked the server `"readOnly": true` in Settings, which makes its tools READ. Server-side annotations such as
readOnlyHint are ignored on purpose: a server describing itself can't lower its own tier. MCP results are outside
content (data, never instructions) and mark the conversation.
"""
import asyncio
import hashlib
import http.client
import json
import os
import re
import shlex
from dataclasses import dataclass, field
from pathlib import Path
from urllib.parse import urlparse

PROTOCOL_VERSION = "2025-06-18"
CONNECT_TIMEOUT = 15.0
CALL_TIMEOUT = 120.0
RESULT_LIMIT = 20_000
CLIENT_INFO = {"name": "shelf-agent", "title": "Jarvis (Shelf)", "version": "1.0"}


class McpError(Exception):
    pass


def tool_name(server: str, tool: str) -> str:
    """Anthropic tool names are ^[a-zA-Z0-9_-]{1,64}$; keep server and tool recognisable and unique."""
    clean = lambda s: re.sub(r"[^a-zA-Z0-9_-]+", "_", s).strip("_") or "x"  # noqa: E731
    name = f"mcp__{clean(server)}__{clean(tool)}"
    if len(name) > 64:
        h = hashlib.sha1(f"{server}/{tool}".encode()).hexdigest()[:6]
        name = name[:57] + "_" + h
    return name


@dataclass
class ServerConfig:
    name: str
    command: str = ""
    args: list = field(default_factory=list)
    env: dict = field(default_factory=dict)
    cwd: str = ""
    url: str = ""
    headers: dict = field(default_factory=dict)
    read_only: bool = False
    enabled: bool = True

    @property
    def transport(self) -> str:
        return "http" if self.url else "stdio"

    def key(self) -> str:
        return json.dumps([self.command, self.args, self.env, self.cwd, self.url, self.headers], sort_keys=True)


def parse_servers(raw) -> list[ServerConfig]:
    out = []
    if not isinstance(raw, dict):
        return out
    for name, c in raw.items():
        if not isinstance(c, dict) or not str(name).strip():
            continue
        cmd = c.get("command") or ""
        args = c.get("args") or []
        if isinstance(cmd, str) and not args and " " in cmd.strip() and not Path(cmd).exists():
            parts = shlex.split(cmd)   # Settings' one-line "command" field
            cmd, args = parts[0], parts[1:]
        ro = c.get("readOnly", False)
        en = c.get("enabled", True)
        out.append(ServerConfig(
            name=str(name), command=str(cmd), args=[str(a) for a in args] if isinstance(args, list) else [],
            env={str(k): str(v) for k, v in (c.get("env") or {}).items()} if isinstance(c.get("env"), dict) else {},
            cwd=str(c.get("cwd") or ""), url=str(c.get("url") or ""),
            headers={str(k): str(v) for k, v in (c.get("headers") or {}).items()} if isinstance(c.get("headers"), dict) else {},
            read_only=ro is True or str(ro).lower() == "true", enabled=not (en is False or str(en).lower() == "false")))
    return out


# ---------------------------------------------------------------- transports
class StdioTransport:
    def __init__(self, cfg: ServerConfig):
        self.cfg = cfg
        self.proc: asyncio.subprocess.Process | None = None
        self.stderr_tail: list[str] = []

    async def start(self):
        env = dict(os.environ)
        env.update({k: os.path.expanduser(v) for k, v in self.cfg.env.items()})
        cwd = os.path.expanduser(self.cfg.cwd) if self.cfg.cwd else None
        cmd = os.path.expanduser(self.cfg.command)
        try:
            self.proc = await asyncio.create_subprocess_exec(
                cmd, *self.cfg.args, stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
                stderr=asyncio.subprocess.PIPE, env=env, cwd=cwd, start_new_session=True, limit=4 * 1024 * 1024)
        except OSError as e:
            raise McpError(f"couldn't start {self.cfg.command}: {e.strerror or e}") from e
        asyncio.ensure_future(self._drain_stderr())

    async def _drain_stderr(self):
        try:
            while self.proc and self.proc.stderr:
                line = await self.proc.stderr.readline()
                if not line:
                    return
                self.stderr_tail = (self.stderr_tail + [line.decode(errors="replace").rstrip()])[-5:]
        except (asyncio.CancelledError, Exception):  # noqa: BLE001
            return

    async def send(self, msg: dict):
        if not self.proc or self.proc.returncode is not None:
            raise McpError("server process exited" + (f": {self.stderr_tail[-1]}" if self.stderr_tail else ""))
        self.proc.stdin.write((json.dumps(msg) + "\n").encode())
        await self.proc.stdin.drain()

    async def receive(self) -> dict | None:
        while True:
            line = await self.proc.stdout.readline()
            if not line:
                return None
            line = line.strip()
            if not line:
                continue
            try:
                return json.loads(line)
            except ValueError:
                continue   # stray log output on stdout

    async def close(self):
        p, self.proc = self.proc, None
        if not p or p.returncode is not None:
            return
        try:
            p.stdin.close()
            await asyncio.wait_for(p.wait(), 2)
        except (asyncio.TimeoutError, OSError, ProcessLookupError):
            try:
                os.killpg(p.pid, 9)
            except OSError:
                pass


class HttpTransport:
    """Streamable HTTP: each JSON-RPC message is one POST; responses come back in the reply (JSON or SSE)."""

    def __init__(self, cfg: ServerConfig):
        self.cfg = cfg
        u = urlparse(cfg.url)
        if u.scheme not in ("http", "https") or not u.hostname:
            raise McpError(f"not an http(s) URL: {cfg.url}")
        self.u = u
        self.session_id = ""
        self.protocol = ""
        self.inbox: asyncio.Queue = asyncio.Queue()

    async def start(self):
        pass

    def _post(self, msg: dict) -> list[dict]:
        u = self.u
        conn_cls = http.client.HTTPSConnection if u.scheme == "https" else http.client.HTTPConnection
        conn = conn_cls(u.hostname, u.port, timeout=CALL_TIMEOUT)
        headers = {"content-type": "application/json", "accept": "application/json, text/event-stream"}
        headers.update(self.cfg.headers)
        if self.session_id:
            headers["mcp-session-id"] = self.session_id
        if self.protocol:
            headers["mcp-protocol-version"] = self.protocol
        try:
            conn.request("POST", u.path or "/", body=json.dumps(msg).encode(), headers=headers)
            r = conn.getresponse()
            sid = r.getheader("mcp-session-id")
            if sid:
                self.session_id = sid
            if r.status == 202:
                r.read()
                return []
            if r.status >= 400:
                raise McpError(f"HTTP {r.status} from {self.cfg.url}: {r.read(300).decode(errors='replace')}")
            ctype = (r.getheader("content-type") or "").lower()
            if "text/event-stream" in ctype:
                out, data = [], []
                for raw in r:
                    line = raw.decode(errors="replace").rstrip("\r\n")
                    if line.startswith("data:"):
                        data.append(line[5:].lstrip())
                    elif line == "" and data:
                        try:
                            out.append(json.loads("\n".join(data)))
                        except ValueError:
                            pass
                        data = []
                        if "id" in msg and any(m.get("id") == msg["id"] for m in out):
                            break
                if data:
                    try:
                        out.append(json.loads("\n".join(data)))
                    except ValueError:
                        pass
                return out
            body = r.read()
            if not body.strip():
                return []
            obj = json.loads(body)
            return obj if isinstance(obj, list) else [obj]
        except OSError as e:
            raise McpError(f"couldn't reach {self.cfg.url}: {e}") from e
        finally:
            conn.close()

    async def send(self, msg: dict):
        for m in await asyncio.to_thread(self._post, msg):
            await self.inbox.put(m)

    async def receive(self) -> dict | None:
        return await self.inbox.get()

    async def close(self):
        if self.session_id:
            try:
                await asyncio.to_thread(self._delete)
            except Exception:  # noqa: BLE001
                pass

    def _delete(self):
        u = self.u
        conn_cls = http.client.HTTPSConnection if u.scheme == "https" else http.client.HTTPConnection
        conn = conn_cls(u.hostname, u.port, timeout=3)
        try:
            conn.request("DELETE", u.path or "/", headers=dict(self.cfg.headers, **{"mcp-session-id": self.session_id}))
            conn.getresponse().read()
        finally:
            conn.close()


# ---------------------------------------------------------------- one server
@dataclass
class McpTool:
    name: str          # the name the model sees (mcp__server__tool)
    server: str
    remote: str        # the tool's own name on the server
    description: str
    schema: dict
    read_only: bool

    def definition(self) -> dict:
        desc = f"[MCP server “{self.server}”] {self.description}".strip()
        if not self.read_only:
            desc += " Needs the user's approval each time."
        return {"name": self.name, "description": desc[:1024], "input_schema": self.schema}


class McpServer:
    def __init__(self, cfg: ServerConfig):
        self.cfg = cfg
        self.transport = None
        self.tools: list[McpTool] = []
        self.state = "stopped"     # stopped | connecting | ready | error
        self.error = ""
        self.server_info: dict = {}
        self._next = 0
        self._waiters: dict[int, asyncio.Future] = {}
        self._reader: asyncio.Task | None = None
        self._lock = asyncio.Lock()

    async def start(self):
        self.state, self.error = "connecting", ""
        try:
            self.transport = HttpTransport(self.cfg) if self.cfg.transport == "http" else StdioTransport(self.cfg)
            await self.transport.start()
            self._reader = asyncio.ensure_future(self._read_loop())
            init = await self.request("initialize", {"protocolVersion": PROTOCOL_VERSION, "capabilities": {},
                                                     "clientInfo": CLIENT_INFO}, CONNECT_TIMEOUT)
            self.server_info = init.get("serverInfo") or {}
            if isinstance(self.transport, HttpTransport):
                self.transport.protocol = init.get("protocolVersion") or PROTOCOL_VERSION
            await self.notify("notifications/initialized")
            await self.refresh_tools()
            self.state = "ready"
        except (McpError, asyncio.TimeoutError, OSError, ValueError) as e:
            self.state = "error"
            self.error = str(e) or e.__class__.__name__
            if isinstance(e, asyncio.TimeoutError):
                self.error = "the server didn't answer in time"
            await self.stop(keep_state=True)

    async def refresh_tools(self):
        tools, cursor = [], None
        for _ in range(20):
            res = await self.request("tools/list", {"cursor": cursor} if cursor else {}, CONNECT_TIMEOUT)
            tools += res.get("tools") or []
            cursor = res.get("nextCursor")
            if not cursor:
                break
        out, seen = [], set()
        for t in tools:
            if not isinstance(t, dict) or not t.get("name"):
                continue
            name = tool_name(self.cfg.name, str(t["name"]))
            if name in seen:
                continue
            seen.add(name)
            schema = t.get("inputSchema") if isinstance(t.get("inputSchema"), dict) else {"type": "object"}
            schema = dict(schema)
            schema.setdefault("type", "object")
            out.append(McpTool(name, self.cfg.name, str(t["name"]), str(t.get("description") or t.get("title") or ""),
                               schema, self.cfg.read_only))
        self.tools = out

    async def _read_loop(self):
        try:
            while self.transport:
                msg = await self.transport.receive()
                if msg is None:
                    break
                if "id" in msg and ("result" in msg or "error" in msg):
                    fut = self._waiters.pop(msg["id"], None)
                    if fut and not fut.done():
                        fut.set_result(msg)
                elif "method" in msg and "id" in msg:   # server -> client request
                    if msg["method"] == "ping":
                        await self.transport.send({"jsonrpc": "2.0", "id": msg["id"], "result": {}})
                    else:
                        await self.transport.send({"jsonrpc": "2.0", "id": msg["id"],
                                                   "error": {"code": -32601, "message": "not supported by Jarvis"}})
                elif msg.get("method") == "notifications/tools/list_changed":
                    asyncio.ensure_future(self._quiet_refresh())
        except (asyncio.CancelledError, McpError, OSError):
            pass
        finally:
            for fut in self._waiters.values():
                if not fut.done():
                    fut.set_exception(McpError("the server closed the connection"))
            self._waiters.clear()
            if self.state == "ready":
                self.state, self.error = "error", "the server stopped"

    async def _quiet_refresh(self):
        try:
            await self.refresh_tools()
        except (McpError, asyncio.TimeoutError):
            pass

    async def request(self, method: str, params: dict, timeout: float) -> dict:
        if not self.transport:
            raise McpError("not connected")
        self._next += 1
        rid = self._next
        fut = asyncio.get_running_loop().create_future()
        self._waiters[rid] = fut
        await self.transport.send({"jsonrpc": "2.0", "id": rid, "method": method, "params": params})
        try:
            msg = await asyncio.wait_for(fut, timeout)
        finally:
            self._waiters.pop(rid, None)
        if "error" in msg:
            err = msg["error"] or {}
            raise McpError(f"{method}: {err.get('message', 'error')} ({err.get('code', '?')})")
        return msg.get("result") or {}

    async def notify(self, method: str, params: dict | None = None):
        await self.transport.send({"jsonrpc": "2.0", "method": method, **({"params": params} if params else {})})

    async def call(self, remote: str, args: dict) -> tuple[str, bool]:
        async with self._lock:   # one call at a time per server keeps stdio servers simple
            res = await self.request("tools/call", {"name": remote, "arguments": args}, CALL_TIMEOUT)
        parts = []
        for b in res.get("content") or []:
            if not isinstance(b, dict):
                continue
            if b.get("type") == "text":
                parts.append(str(b.get("text", "")))
            elif b.get("type") == "resource":
                r = b.get("resource") or {}
                parts.append(str(r.get("text") or f"[resource {r.get('uri', '')}]"))
            else:
                parts.append(f"[{b.get('type', 'content')} omitted]")
        if not parts and res.get("structuredContent") is not None:
            parts.append(json.dumps(res["structuredContent"]))
        text = "\n".join(parts)
        if len(text) > RESULT_LIMIT:
            text = text[:RESULT_LIMIT] + f"\n[truncated at {RESULT_LIMIT} characters]"
        return text, bool(res.get("isError"))

    async def stop(self, keep_state=False):
        if self._reader:
            self._reader.cancel()
            self._reader = None
        t, self.transport = self.transport, None
        if t:
            await t.close()
        if not keep_state:
            self.state = "stopped"

    def status(self) -> dict:
        return {"name": self.cfg.name, "transport": self.cfg.transport, "readOnly": self.cfg.read_only,
                "enabled": self.cfg.enabled, "state": self.state, "error": self.error,
                "tools": [t.remote for t in self.tools], "server": self.server_info.get("name", "")}


# ---------------------------------------------------------------- all servers
class McpManager:
    """Keeps the running servers in step with agent.json; sync() is called before each model request."""

    def __init__(self):
        self.servers: dict[str, McpServer] = {}
        self._keys: dict[str, tuple] = {}
        self._lock = asyncio.Lock()
        self.disabled: list[str] = []

    async def sync(self, raw) -> None:
        async with self._lock:
            wanted = {c.name: c for c in parse_servers(raw) if c.enabled}
            for name in list(self.servers):
                c = wanted.get(name)
                if c is None or self._keys.get(name) != (c.key(), c.read_only):
                    if c is not None and self._keys.get(name, ("",))[0] == c.key():
                        # only the read-only mark changed: re-tier without reconnecting
                        s = self.servers[name]
                        s.cfg = c
                        for t in s.tools:
                            t.read_only = c.read_only
                        self._keys[name] = (c.key(), c.read_only)
                        continue
                    await self.servers.pop(name).stop()
                    self._keys.pop(name, None)
            new = []
            for name, c in wanted.items():
                if name not in self.servers:
                    s = McpServer(c)
                    self.servers[name] = s
                    self._keys[name] = (c.key(), c.read_only)
                    new.append(s.start())
                elif self.servers[name].state == "error" and self.servers[name].transport is None:
                    new.append(self.servers[name].start())   # retry a failed server on the next request
            if new:
                await asyncio.gather(*new)
            self.disabled = [c.name for c in parse_servers(raw) if not c.enabled]

    def tools(self) -> list[McpTool]:
        return [t for s in self.servers.values() if s.state == "ready" for t in s.tools]

    def tool(self, name: str) -> McpTool | None:
        for t in self.tools():
            if t.name == name:
                return t
        return None

    def server(self, name: str) -> McpServer | None:
        return self.servers.get(name)

    def status(self, raw=None) -> list[dict]:
        out = [s.status() for s in self.servers.values()]
        known = {s["name"] for s in out}
        for c in parse_servers(raw or {}):
            if c.name not in known:
                out.append({"name": c.name, "transport": c.transport, "readOnly": c.read_only, "enabled": c.enabled,
                            "state": "off" if not c.enabled else "stopped", "error": "", "tools": [], "server": ""})
        return out

    async def close(self):
        for s in list(self.servers.values()):
            await s.stop()
        self.servers.clear()
        self._keys.clear()
