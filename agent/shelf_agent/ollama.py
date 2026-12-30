"""Jarvis on this computer: Ollama's server, and nothing else (IDEA2.0.md 10.1, 5).

Ollama speaks the Messages API at /v1/messages (docs/api/anthropic-compatibility.mdx in its repository; read at v0.40.21
and main, December 2026). Not there: tool_choice, metadata, cache_control, count_tokens, PDFs. It joins the text blocks of a
message without a space between them, refuses tool_use blocks without an id or a name, and answers 400 "prompt is too long"
when the context window is full. That window is 4,096 tokens unless the model or OLLAMA_CONTEXT_LENGTH says otherwise
(more only from 24 GB of video memory), and a request to /v1/messages can't change it. /api/tags lists the models, /api/show says
what one can do, /api/ps how large the window of a loaded one really is.

Private means private, so three ways out of the computer are closed here:
  * the address: only 127.0.0.0/8 and ::1, written as numbers ("localhost" is taken as 127.0.0.1, never looked up). http.client
    knows no proxies and follows no redirects; the peer's address is checked once more after connecting.
  * Ollama's own cloud: a local server passes "name:cloud", "name:tag-cloud" and models with a remote_host on to ollama.com. They
    are never listed and never asked, and the name goes out as "name:tag:local", with which Ollama itself refuses such a model.
  * web search: Ollama runs Anthropic's web_search tool on ollama.com. It is never offered to a local model.
"""
import asyncio
import http.client
import ipaddress
import json
import re
import shutil
import socket
import threading
from dataclasses import dataclass
from urllib.parse import urlsplit

from .api import API_VERSION, ApiError, MessagesClient

DEFAULT_URL = "http://127.0.0.1:11434"
STANDARD_WINDOW = 4096     # tokens; Ollama's own choice below 24 GB of video memory
GOOD_WINDOW = 16384        # what give_room() asks for: every tool, a long question and its answer
CONNECT_TIMEOUT = 3.0
LOOK_TIMEOUT = 8.0         # list, details: Ollama has them at hand
START_TIMEOUT = 300.0      # loading a model and reading the question, without a word: minutes on a processor
STALL_TIMEOUT = 90.0       # between two words
MAX_REPLY = 16_000_000     # bytes of a list or a description
MAX_MODELS = 60
_NEXT = "Choose another one in Settings > Jarvis."


class LocalError(ApiError):
    """Always about this computer: the words never suggest Claude, and nothing falls back to it."""

    def __init__(self, kind: str, text: str, status: int = 0):
        super().__init__(text, status, kind)
        self.text = text

    def user_message(self) -> str:
        return self.text


def not_running() -> LocalError:
    if not shutil.which("ollama"):
        return LocalError("notInstalled", "Ollama isn't installed on this computer. Settings > Jarvis shows how to get it.")
    return LocalError("notRunning", "Ollama isn't running on this computer. Start it in Settings > Jarvis.")


def explain(e: ApiError, model: str) -> LocalError:
    """What a failed request means, for people."""
    if isinstance(e, LocalError):
        return e
    text, low = str(e), str(e).lower()
    say = lambda kind, words: LocalError(kind, words, e.status)  # noqa: E731
    if e.kind == "start_timeout":
        return say("slow", f"“{model}” didn't start answering within {round(START_TIMEOUT / 60)} minutes. It may be too large for this computer. "
                           "Choose a smaller one in Settings > Jarvis.")
    if e.kind == "timeout":
        return say("stalled", f"“{model}” stopped in the middle of its answer, so Jarvis stopped waiting. Try again.")
    if e.kind == "cut":
        return say("cut", "Ollama closed the connection before the answer was complete. Try again.")
    if 300 <= e.status < 400:
        return say("redirect", "Ollama's address points somewhere else. Jarvis didn't follow it, and nothing left this computer.")
    if "too long" in low or "context" in low and "exceed" in low:
        return too_long(model)
    if "does not support tools" in low:
        return say("tools", f"“{model}” can't use tools. {_NEXT}")
    if "more system memory" in low or "out of memory" in low or "insufficient memory" in low:
        return say("memory", f"“{model}” needs more memory than is free. Close some apps, or choose a smaller model in Settings > Jarvis.")
    if e.status == 404 or "not found" in low:
        return gone(model)
    if e.status in (429, 503):
        return say("busy", "Ollama is busy with other requests. Try again in a moment.")
    if e.status:
        return say("failed", f"Ollama couldn't answer with “{model}”: {text[:160]}")
    return not_running() if "refused" in low else say("unreachable", "Ollama isn't answering on this computer. Restart it, then try again.")


def gone(model: str) -> LocalError:
    return LocalError("missing", f"Ollama doesn't have the model “{model}” on this computer. {_NEXT}")


def cloud(model: str) -> LocalError:
    return LocalError("cloud", f"“{model}” runs on Ollama's servers, not on this computer, so Jarvis doesn't use it. {_NEXT}")


def too_long(model: str, window: int = 0) -> LocalError:
    size = f" (room for {window:,} tokens)" if window else ""
    return LocalError("tooLong", f"This is too long for “{model}”{size}. Ask with less text, or give the model more room in Settings > Jarvis.")


# ---------------------------------------------------------------- the address
def _is_loopback(host: str) -> bool:
    try:
        ip = ipaddress.ip_address(host)
    except ValueError:
        return False
    return ip in ipaddress.ip_network("127.0.0.0/8") if ip.version == 4 else ip == ipaddress.IPv6Address("::1")


def address(url: str) -> tuple[str, int]:
    """(ip, port) of this computer, or a LocalError. Names are never looked up: one can point anywhere."""
    try:
        u = urlsplit((url or DEFAULT_URL).strip())
        host, port = u.hostname or "", u.port or 11434
        ok = u.scheme == "http" and "@" not in u.netloc and u.path in ("", "/") and not u.query and not u.fragment
    except ValueError:
        host, port, ok = "", 0, False
    if host == "localhost":
        host = "127.0.0.1"
    if not ok or not _is_loopback(host):
        raise LocalError("address", "Jarvis only uses Ollama on this computer. The address in agent.json (localUrl) is another one, "
                                    "so nothing was sent.")
    return host, port


class Loopback(http.client.HTTPConnection):
    def connect(self):
        self.sock = socket.create_connection((self.host, self.port), self.timeout)
        if not _is_loopback(self.sock.getpeername()[0]):
            self.close()
            raise OSError("not this computer")


async def call(url: str, method: str, path: str, body: dict | None = None, timeout: float = LOOK_TIMEOUT) -> dict:
    """One JSON request. A cancelled caller closes the connection, so Ollama stops working on it too."""
    host, port = address(url)
    loop, done, held = asyncio.get_running_loop(), asyncio.get_running_loop().create_future(), {}

    def finish(result, error=None):
        def put():
            if not done.done():
                done.set_exception(error) if error else done.set_result(result)
        try:
            loop.call_soon_threadsafe(put)
        except RuntimeError:   # the loop is closed
            pass

    def work():
        conn = Loopback(host, port, timeout=CONNECT_TIMEOUT)
        try:
            conn.connect()
            held["sock"] = conn.sock
            conn.sock.settimeout(timeout)
            held["connected"] = True
            conn.request(method, path, body=json.dumps(body) if body is not None else None, headers={"content-type": "application/json"})
            r = conn.getresponse()
            raw = r.read(MAX_REPLY + 1)
            try:
                d = json.loads(raw) if len(raw) <= MAX_REPLY else None
            except ValueError:
                d = None
            if r.status != 200:
                err = d.get("error") if isinstance(d, dict) else None
                finish(None, ApiError(str(err or r.reason), r.status))
            elif not isinstance(d, dict):
                finish(None, LocalError("strange", "Something else than Ollama is answering at its address. Stop that program, then start Ollama."))
            else:
                finish(d)
        except Exception as e:  # noqa: BLE001 - told to the caller
            late = isinstance(e, TimeoutError) and held.get("connected")
            finish(None, ApiError(str(e) or e.__class__.__name__, 0, "start_timeout" if late and timeout >= START_TIMEOUT else ""))
        finally:
            conn.close()

    threading.Thread(target=work, name="shelf-agent-ollama", daemon=True).start()
    try:
        return await asyncio.wait_for(done, timeout + CONNECT_TIMEOUT)
    except asyncio.TimeoutError:
        raise ApiError("timed out", 0, "start_timeout" if timeout >= START_TIMEOUT else "") from None
    finally:
        if held.get("sock") is not None:
            try:
                held["sock"].shutdown(2)
            except OSError:
                pass


class Client(MessagesClient):
    """/v1/messages on this computer. The key argument of stream() is not sent."""
    retry_statuses = {503}

    def __init__(self, **kw):
        super().__init__("", **{"timeout": STALL_TIMEOUT, "connect_timeout": CONNECT_TIMEOUT, "retries": 1, **kw})

    def at(self, url: str) -> "Client":
        address(url)
        c = Client(timeout=self.timeout, connect_timeout=self.connect_timeout, retries=self.retries, retry_delay=self.retry_delay)
        c.url = url
        return c

    def _connection(self):
        return Loopback(*address(self.url), timeout=self.connect_timeout)

    def _headers(self, api_key):
        return {"anthropic-version": API_VERSION, "content-type": "application/json", "accept": "text/event-stream"}

    def _first_timeout(self):
        return START_TIMEOUT


# ---------------------------------------------------------------- models
@dataclass
class Model:
    name: str
    tools: bool = False
    pictures: bool = False
    thinking: str = ""      # "" = never, "off" = can be switched off, "always" = can't (qwen3:4b): told to stop, it thinks aloud in its answer
    limit: int = 0          # the longest context the model was made for
    window: int = 0         # what Ollama gives it; 0 = not known before it is loaded
    send_as: str = ""


def is_cloud_name(name: str) -> bool:
    """Ollama's own rule (internal/modelref): these names are passed on to ollama.com."""
    tag = name.rsplit(":", 1)[1].strip().lower() if ":" in name else ""
    return tag == "cloud" or (tag.endswith("-cloud") and "/" not in tag)


def _same(a: str, b: str) -> bool:
    full = lambda n: n if ":" in n.rsplit("/", 1)[-1] else n + ":latest"  # noqa: E731
    return full(a) == full(b)


def _describe(name: str, d: dict) -> Model:
    caps = d.get("capabilities") or []
    info = d.get("model_info") if isinstance(d.get("model_info"), dict) else {}
    number = lambda v: v if isinstance(v, int) and not isinstance(v, bool) and v > 0 else 0  # noqa: E731
    limit = next((number(v) for k, v in info.items() if k.endswith(".context_length")), 0)
    set_ = re.search(r"(?m)^num_ctx\s+(\d+)\s*$", str(d.get("parameters") or ""))
    window = number(d.get("serving_context_length")) or (int(set_[1]) if set_ else 0)
    how = d.get("thinking") if isinstance(d.get("thinking"), dict) else {}
    thinking = "" if "thinking" not in caps else "off" if False in (how.get("values") or []) else "always"     # not said: rather a thought too many
    return Model(name, "tools" in caps, "vision" in caps, thinking, limit, min(window, limit) if limit else window)


async def show(url: str, name: str) -> Model:
    """What the model can do. Refuses one that runs somewhere else."""
    name = name.strip().removesuffix(":local")
    if is_cloud_name(name):
        raise cloud(name)       # before anything is asked: even /api/show would go to ollama.com
    send_as = name + ":local"
    try:
        try:
            d = await call(url, "POST", "/api/show", {"model": send_as})
        except ApiError as e:
            if e.status not in (400, 404):
                raise
            d = await call(url, "POST", "/api/show", {"model": name})    # an Ollama from before ":local", or a cloud model
            send_as = name
    except ApiError as e:
        raise explain(e, name) from None
    if d.get("remote_host") or d.get("remote_model"):
        raise cloud(name)
    m = _describe(name, d)
    m.send_as = send_as
    return m


async def _loaded_window(url: str, name: str) -> int | None:
    """The window of a loaded model, None when it isn't loaded."""
    d = await call(url, "GET", "/api/ps")
    for e in d.get("models") or []:
        if isinstance(e, dict) and _same(str(e.get("name", "")), name):
            n = e.get("context_length")
            return n if isinstance(n, int) else 0
    return None


async def prepare(url: str, name: str, on_load=None) -> Model:
    """The model, loaded, with the window it really has. on_load() is called when it has to be loaded first."""
    m = await show(url, name)
    try:
        window = await _loaded_window(url, m.name)
        if window is None:
            if on_load:
                on_load()
            await call(url, "POST", "/api/generate", {"model": m.send_as, "stream": False}, START_TIMEOUT)   # no prompt: load it
            window = await _loaded_window(url, m.name)
    except ApiError as e:
        raise explain(e, m.name) from None
    m.window = window or m.window or min(STANDARD_WINDOW, m.limit or STANDARD_WINDOW)
    return m


async def give_room(url: str, name: str) -> str:
    """A copy of the model with a larger window, as Ollama has it: the same files under a second name, no download. Returns the name."""
    m = await show(url, name)
    size = min(GOOD_WINDOW, m.limit or GOOD_WINDOW)
    copy = "jarvis-" + m.name.replace("/", "-").removeprefix("jarvis-")
    try:
        await call(url, "POST", "/api/create", {"model": copy, "from": m.name, "parameters": {"num_ctx": size}, "stream": False}, 60)
    except ApiError as e:
        raise explain(e, m.name) from None
    return copy


async def look(url: str, chosen: str = "") -> dict:
    """For Settings: {state: ready | noModels | notRunning | notInstalled | error, message, models: [{name, bytes, parameters, tools, pictures}],
    cloud: how many were left out because they run elsewhere, chosen: Model or None}."""
    out = {"state": "ready", "message": "", "models": [], "cloud": 0, "chosen": None}
    try:
        try:
            tags = await call(url, "GET", "/api/tags")
        except ApiError as e:
            raise explain(e, chosen) from None
        if not isinstance(tags.get("models", []), list | None):
            raise LocalError("strange", "Something else than Ollama is answering at its address. Stop that program, then start Ollama.")
        for e in (tags.get("models") or [])[:MAX_MODELS]:
            name = str(e.get("name") or "") if isinstance(e, dict) else ""
            if not name:
                continue
            if is_cloud_name(name) or e.get("remote_host") or e.get("remote_model"):
                out["cloud"] += 1
                continue
            caps = e.get("capabilities")
            if not isinstance(caps, list):      # an older Ollama
                try:
                    d = await call(url, "POST", "/api/show", {"model": name})
                except ApiError:
                    continue
                if d.get("remote_host"):
                    out["cloud"] += 1
                    continue
                caps = d.get("capabilities") or ["completion"]
            if "completion" not in caps:        # embeddings, speech, pictures: nothing to talk to
                continue
            details = e.get("details") if isinstance(e.get("details"), dict) else {}
            out["models"].append({"name": name, "bytes": e.get("size") or 0, "parameters": str(details.get("parameter_size") or ""),
                                  "tools": "tools" in caps, "pictures": "vision" in caps})
        if not out["models"]:
            out["state"] = "noModels"
        if chosen and any(_same(m["name"], chosen) for m in out["models"]):
            m = out["chosen"] = await show(url, chosen)
            m.window = m.window or await _loaded_window(url, m.name) or 0
    except ApiError as e:
        e = explain(e, chosen)
        out["state"] = e.kind if e.kind in ("notRunning", "notInstalled") else "error"
        out["message"] = e.text
    return out
