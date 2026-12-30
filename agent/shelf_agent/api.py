"""Streaming client for the Anthropic Messages API over plain HTTPS + server-sent events (stdlib only).

Why no SDK: the daemon needs four things from the API (POST /v1/messages, SSE, tool_use blocks, usage), the
stdlib covers them, and the tests can run against tools' mock server with any Python. The blocking HTTP read runs
in a worker thread and hands events to asyncio; cancel() closes the socket so a Cancel from the UI stops billing
at once.
"""
import asyncio
import http.client
import json
import ssl
import threading
from dataclasses import dataclass, field
from urllib.parse import urlparse

DEFAULT_BASE = "https://api.anthropic.com"
API_VERSION = "2023-06-01"
RETRY_STATUSES = {429, 500, 502, 503, 504, 529}


class ApiError(Exception):
    def __init__(self, message: str, status: int = 0, kind: str = ""):
        super().__init__(message)
        self.status = status
        self.kind = kind

    def user_message(self) -> str:
        if self.status == 401 or self.kind == "authentication_error":
            return "The Anthropic API key was rejected. Check it in Settings > Jarvis."
        if self.status == 403 or self.kind == "permission_error":
            return "This API key isn't allowed to use Claude Opus 5.5."
        if self.status == 429 or self.kind == "rate_limit_error":
            return "Jarvis is being rate limited by Anthropic. Try again in a moment."
        if self.status in (529,) or self.kind == "overloaded_error":
            return "Anthropic's servers are busy. Try again in a moment."
        if self.kind in ("timeout", "start_timeout"):
            return "Claude stopped answering, so Jarvis stopped waiting. Try again."
        if self.kind == "cut":
            return "The connection dropped before the answer was complete. Try again."
        if self.status == 0:
            return ("Jarvis can't reach Claude. Check your internet connection, then try again. Timers, volume and "
                    "opening apps still work.")
        return f"Anthropic API error {self.status}: {self}"


class Cancelled(Exception):
    pass


class SSEParser:
    """Incremental text/event-stream parser: feed() lines, get (event, data) tuples."""

    def __init__(self):
        self.event = None
        self.data = []

    def feed_line(self, line: str):
        line = line.rstrip("\r\n")
        if line == "":
            if not self.data and self.event is None:
                return None
            ev = (self.event or "message", "\n".join(self.data))
            self.event, self.data = None, []
            return ev
        if line.startswith(":"):
            return None
        name, _, value = line.partition(":")
        if value.startswith(" "):
            value = value[1:]
        if name == "event":
            self.event = value
        elif name == "data":
            self.data.append(value)
        return None


@dataclass
class Message:
    content: list = field(default_factory=list)
    stop_reason: str | None = None
    usage: dict = field(default_factory=dict)
    model: str = ""


class Accumulator:
    """Builds the final assistant message from stream events; on_text gets each text delta as it arrives."""

    def __init__(self, on_text=None):
        self.msg = Message()
        self.on_text = on_text
        self._json = {}

    def handle(self, event: str, data: dict):
        t = data.get("type", event)
        if t == "message_start":
            m = data.get("message", {})
            self.msg.model = m.get("model", "")
            self.msg.usage = dict(m.get("usage") or {})
        elif t == "content_block_start":
            i = data["index"]
            block = dict(data.get("content_block") or {})
            while len(self.msg.content) <= i:
                self.msg.content.append(None)
            if block.get("type") in ("tool_use", "server_tool_use"):
                self._json[i] = []
                if block.get("input") in (None, {}):
                    block["input"] = {}
            self.msg.content[i] = block
            if block.get("type") == "text" and block.get("text") and self.on_text:
                self.on_text(block["text"])
        elif t == "content_block_delta":
            i = data["index"]
            d = data.get("delta") or {}
            block = self.msg.content[i]
            dt = d.get("type")
            if dt == "text_delta":
                block["text"] = block.get("text", "") + d.get("text", "")
                if self.on_text:
                    self.on_text(d.get("text", ""))
            elif dt == "input_json_delta":
                self._json.setdefault(i, []).append(d.get("partial_json", ""))
            elif dt == "thinking_delta":
                block["thinking"] = block.get("thinking", "") + d.get("thinking", "")
            elif dt == "signature_delta":
                block["signature"] = d.get("signature", "")
            elif dt == "citations_delta":
                block.setdefault("citations", []).append(d.get("citation"))
        elif t == "content_block_stop":
            i = data["index"]
            if i in self._json:
                raw = "".join(self._json.pop(i))
                try:
                    self.msg.content[i]["input"] = json.loads(raw) if raw.strip() else {}
                except ValueError:
                    self.msg.content[i]["input"] = {"_unparsed": raw}
        elif t == "message_delta":
            d = data.get("delta") or {}
            if "stop_reason" in d:
                self.msg.stop_reason = d["stop_reason"]
            for k, v in (data.get("usage") or {}).items():
                if v is not None:
                    self.msg.usage[k] = v
        elif t == "error":
            err = data.get("error") or {}
            raise ApiError(err.get("message", "stream error"), 0 if not err else 500, err.get("type", ""))

    def result(self) -> Message:
        self.msg.content = [b for b in self.msg.content if b is not None]
        return self.msg


class MessagesClient:
    retry_statuses = RETRY_STATUSES

    def __init__(self, base_url: str = DEFAULT_BASE, timeout: float = 120.0, retries: int = 2,
                 retry_delay: float = 1.0, connect_timeout: float = 15.0):
        """timeout: the longest silence while an answer streams (the API sends pings in between)."""
        self.base_url = base_url.rstrip("/")
        self.timeout = timeout
        self.connect_timeout = connect_timeout
        self.retries = retries
        self.retry_delay = retry_delay

    # what ollama.Client does differently
    def _connection(self) -> http.client.HTTPConnection:
        u = urlparse(self.base_url)
        if u.scheme == "https":
            return http.client.HTTPSConnection(u.hostname, u.port or 443, timeout=self.connect_timeout,
                                               context=ssl.create_default_context())
        return http.client.HTTPConnection(u.hostname, u.port or 80, timeout=self.connect_timeout)

    def _headers(self, api_key: str) -> dict:
        return {"x-api-key": api_key, "anthropic-version": API_VERSION, "content-type": "application/json",
                "accept": "text/event-stream"}

    def _first_timeout(self) -> float:
        """The longest silence before the first event."""
        return self.timeout

    async def stream(self, api_key: str, body: dict, on_text=None, cancel_event: asyncio.Event | None = None,
                     watch=None) -> Message:
        """POST body (stream forced on) and return the accumulated Message. Retries overload/rate errors that
        arrive before any content. watch(event dict) sees every event and may raise to end the answer."""
        body = dict(body, stream=True)
        attempt = 0
        while True:
            try:
                return await self._stream_once(api_key, body, on_text, cancel_event, watch)
            except ApiError as e:
                if e.status in self.retry_statuses and attempt < self.retries and not getattr(e, "streamed", False):
                    attempt += 1
                    await asyncio.sleep(self.retry_delay * attempt)
                    continue
                raise

    async def _stream_once(self, api_key, body, on_text, cancel_event, watch=None) -> Message:
        loop = asyncio.get_running_loop()
        queue: asyncio.Queue = asyncio.Queue()
        state = {"conn": None, "sock": None, "cancelled": False}
        payload = json.dumps(body).encode()
        path = urlparse(self.base_url).path + "/v1/messages"

        def worker():
            def put(item):
                try:
                    loop.call_soon_threadsafe(queue.put_nowait, item)
                except RuntimeError:   # the caller is gone (cancelled, loop closed): nobody to tell
                    pass
            try:
                conn = self._connection()
                state["conn"] = conn
                conn.connect()
                # held here as well: http.client lets go of it once the server says "Connection: close", and a Cancel
                # couldn't end the request any more
                sock = state["sock"] = conn.sock
                sock.settimeout(self._first_timeout())
                state["connected"] = True
                conn.request("POST", path, body=payload, headers=self._headers(api_key))
                resp = conn.getresponse()
                if resp.status != 200:
                    raw = resp.read().decode(errors="replace")
                    try:
                        err = json.loads(raw).get("error", {})
                    except (ValueError, AttributeError):
                        err = raw[:300] or resp.reason
                    if not isinstance(err, dict):
                        err = {"message": str(err)}
                    put(("error", ApiError(err.get("message", resp.reason), resp.status, err.get("type", ""))))
                    return
                state["answering"] = True
                parser = SSEParser()
                while True:
                    line = resp.readline()
                    if not line:
                        break
                    ev = parser.feed_line(line.decode("utf-8", errors="replace"))
                    if ev:
                        if not state.get("streaming"):
                            state["streaming"] = True
                            sock.settimeout(self.timeout)
                        put(("event", ev))
                ev = parser.feed_line("")
                if ev:
                    put(("event", ev))
                put(("end", None))
            except Exception as e:  # noqa: BLE001 - surfaced to the caller as an ApiError
                if state["cancelled"]:
                    put(("end", None))
                else:
                    late = isinstance(e, TimeoutError) and state.get("connected")
                    kind = ("timeout" if state.get("streaming") else "start_timeout") if late else "cut" if state.get("answering") else ""
                    put(("error", ApiError(str(e) or e.__class__.__name__, 0, kind)))
            finally:
                try:
                    if state["conn"]:
                        state["conn"].close()
                except Exception:  # noqa: BLE001
                    pass

        threading.Thread(target=worker, name="shelf-agent-http", daemon=True).start()
        acc = Accumulator(on_text)
        got_content = False

        async def next_item():
            if cancel_event is None:
                return await queue.get()
            getter = asyncio.ensure_future(queue.get())
            waiter = asyncio.ensure_future(cancel_event.wait())
            done, _ = await asyncio.wait({getter, waiter}, return_when=asyncio.FIRST_COMPLETED)
            if getter in done:
                waiter.cancel()
                return getter.result()
            getter.cancel()
            return ("cancel", None)

        try:
            while True:
                kind, item = await next_item()
                if kind == "cancel":
                    raise Cancelled()
                if kind == "error":
                    item.streamed = got_content
                    raise item
                if kind == "end":
                    break
                event, data = item
                if event == "ping" or not data:
                    continue
                try:
                    obj = json.loads(data)
                except ValueError:
                    continue
                if event == "error" or obj.get("type") == "error":
                    err = obj.get("error") or {}
                    e = ApiError(err.get("message", "stream error"), 529 if err.get("type") == "overloaded_error" else 500,
                                 err.get("type", ""))
                    e.streamed = got_content
                    raise e
                if obj.get("type") == "content_block_start":
                    got_content = True
                if watch is not None:
                    watch(obj)
                acc.handle(event, obj)
                if obj.get("type") == "message_stop":
                    break
        finally:
            state["cancelled"] = True
            if state["sock"] is not None:
                try:
                    state["sock"].shutdown(2)
                except OSError:
                    pass
        msg = acc.result()
        if msg.stop_reason is None:
            raise ApiError("the response stream ended early", 0, "cut")
        return msg
