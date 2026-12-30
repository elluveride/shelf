#!/usr/bin/env python3
"""Mock Anthropic Messages API: a local HTTP server that streams SSE like POST /v1/messages does, including
tool_use blocks (input sent as input_json_delta pieces), usage, errors and pings. No real API is ever contacted.

In-process (tests):
    with MockApi(script=[{"text": "Hi"}, {"tool_uses": [{"name": "read_file", "input": {"path": "~/a"}}]}]) as api:
        api.base_url  -> "http://127.0.0.1:<port>";  api.requests -> recorded request bodies + headers

Standalone (harness, demo replies chosen by keywords):
    python3 agent/tests/mock_api.py --port 8765 [--delay 0.04]

Script turn keys: text, tool_uses [{name, input, id?}], stop_reason, usage {..}, status + error_type (HTTP error),
stream_error (SSE error event after message_start), delay (seconds between chunks).
"""
import argparse
import json
import re
import threading
import time
import uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

DEFAULT_USAGE = {"input_tokens": 1200, "output_tokens": 0, "cache_creation_input_tokens": 0,
                 "cache_read_input_tokens": 2400}


def demo_turn(body: dict) -> dict:
    """Keyword-driven replies for the visual harness (Spotlight -> answer card, confirmation sheet)."""
    msgs = body.get("messages") or []
    system = body.get("system") or []
    system = system if isinstance(system, str) else " ".join(b.get("text", "") for b in system if isinstance(b, dict))
    if "Write with Jarvis" in system:   # Rewrite(): a tidied-up copy of the selection
        last_blocks = msgs[-1].get("content") if msgs else []
        joined = "\n".join(b.get("text", "") for b in last_blocks if isinstance(b, dict)) if isinstance(last_blocks, list) else str(last_blocks)
        sel = re.search(r"<selected_text>\n(.*)\n</selected_text>", joined, re.S)
        text = sel.group(1) if sel else ""
        for a, b in ((r"\bTheir going\b", "They're going"), (r"\btoo the\b", "to the"), (r"\btomorow\b", "tomorrow"),
                     (r"\bwe was\b", "we were"), (r"\blets\b", "let's"), (r"last time so", "last time, so")):
            text = re.sub(a, b, text)
        return {"text": text or "(mock rewrite)"}
    last = msgs[-1] if msgs else {"content": []}
    content = last.get("content")
    blocks = [{"type": "text", "text": content}] if isinstance(content, str) else (content or [])
    results = [b for b in blocks if b.get("type") == "tool_result"]
    if results:
        if any(r.get("is_error") for r in results):
            return {"text": "Okay, I've left everything as it is."}
        told = " ".join(str(r.get("content")) for r in results)
        for sign, reply in (("<windows>", "Here's what is open."), ('"hours"', "Here's the forecast."), ("added reminder", "I'll remind you."),
                            ("<events", "This is on your calendar."), ("no events", "Nothing is planned."), ("added event", "It's on your calendar."),
                            ("<notes", "These are your notes."), ("added note", "I wrote it down."), ("to the Trash", "It's in the Trash."),
                            ('"results"', "These match."), ("dark mode", "Done.")):
            if sign in told:
                return {"text": reply}
        if any("saved memory" in str(r.get("content")) for r in results):
            return {"text": "Noted."}
        return {"text": "Done. Those old screenshots are gone, and your Desktop is tidy again."}
    text = " ".join(b.get("text", "") for b in blocks if b.get("type") == "text").lower()
    text = re.sub(r"\[now: [^\]]*\]", "", text)      # a local model gets the time and the home folder with the question
    if re.search(r"\b(clean|delete|remove|tidy|clear)\b", text):
        return {"text": "I can clear out screenshots older than 30 days from your Desktop. This is the command I'd run:",
                "tool_uses": [{"name": "run_shell_command",
                               "input": {"command": "find ~/Desktop -maxdepth 1 -name 'Screenshot*.png' -mtime +30 -print -delete"}}]}
    for word, name, inp in (("windows", "list_windows", {}), ("weather", "get_weather", {}), ("remind", "add_reminder", {"text": "Call the dentist"}),
                            ("find", "search_files", {"query": "lab"}), ("night look", "change_setting", {"setting": "dark_mode", "value": "on"}),
                            ("practice", "add_event", {"title": "Track practice", "start": f"{time.strftime('%Y-%m-%d', time.localtime(time.time() + 86400))}T15:00", "place": "North field"}),
                            ("training", "add_event", {"title": "Training", "start": f"{time.strftime('%Y-%m-%d', time.localtime(time.time() + 86400))}T06:30", "repeat": "weekly",
                                                       "repeat_on": [time.strftime("%a", time.localtime(time.time() + 86400 * n)).upper()[:2] for n in (1, 3)],
                                                       "repeat_until": time.strftime("%Y-%m-%d", time.localtime(time.time() + 86400 * 60))}),
                            ("calendar", "list_events", {}), ("jot", "add_note", {"title": "Shopping", "text": "Milk\nEggs"}),
                            ("my notes", "list_notes", {}), ("drop the note", "delete_note", {"name": "Shopping"})):
        if word in text:
            return {"tool_uses": [{"name": name, "input": inp}]}
    if re.search(r"\bremember\b", text):   # reversible -> a notice with Undo
        return {"text": "I'll keep that in mind.", "tool_uses": [{"name": "remember", "input": {"text": "Tea, not coffee"}}]}
    if "overloaded" in str(blocks[-1].get("text", "") if blocks else "").lower():   # (a failed question stays in the history)
        return {"status": 400, "error_type": "invalid_request_error", "message": "mock error"}
    if re.search(r"\b(warm ?up|5k|run|race)\b", text):
        return {"text": "A good 5K warm-up takes about 15 minutes:\n\n"
                        "1. **Easy jog**, 8–10 minutes at conversation pace.\n"
                        "2. **Dynamic drills**: leg swings, high knees and butt kicks, about 30 seconds each.\n"
                        "3. **Strides**: four 20-second pickups to race pace, with a walk back between them.\n\n"
                        "Finish five minutes before the start so your heart rate settles but you stay warm."}
    return {"text": "Here's what I found. This answer comes from Shelf's mock Messages API, so no real model was "
                    "asked, but the text streamed in exactly the way Claude's would."}


class MockApi:
    def __init__(self, script=None, delay: float = 0.0, demo: bool = False, require_key: bool = True,
                 host: str = "127.0.0.1", port: int = 0):
        self.script = list(script or [])
        self.delay = delay
        self.demo = demo
        self.require_key = require_key
        self.requests: list[dict] = []
        self.lock = threading.Lock()
        api = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a):
                pass

            def do_GET(self):
                if not api.other(self, "GET", {}):
                    self._json(404, {"error": "not found"})

            def do_POST(self):
                n = int(self.headers.get("content-length") or 0)
                raw = self.rfile.read(n)
                try:
                    body = json.loads(raw)
                except ValueError:
                    return self._json(400, {"type": "error", "error": {"type": "invalid_request_error", "message": "bad json"}})
                with api.lock:
                    api.requests.append({"path": self.path, "headers": {k.lower(): v for k, v in self.headers.items()},
                                         "body": body})
                if api.other(self, "POST", body):
                    return
                if self.path != "/v1/messages":
                    return self._json(404, {"type": "error", "error": {"type": "not_found_error", "message": self.path}})
                if api.require_key and not self.headers.get("x-api-key"):
                    return self._json(401, {"type": "error", "error": {"type": "authentication_error",
                                                                       "message": "invalid x-api-key"}})
                with api.lock:
                    turn = api.script.pop(0) if api.script else None
                if turn is None:
                    turn = demo_turn(body) if api.demo else {"text": "(mock: script exhausted)"}
                if turn.get("status"):
                    return self._json(turn["status"], {"type": "error", "error": {
                        "type": turn.get("error_type", "api_error"), "message": turn.get("message", "mock error")}})
                self._stream(body, turn)

            def _json(self, status, obj):
                data = json.dumps(obj).encode()
                self.send_response(status)
                self.send_header("content-type", "application/json")
                self.send_header("content-length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def _event(self, name, obj):
                self.wfile.write(f"event: {name}\ndata: {json.dumps(obj)}\n\n".encode())
                self.wfile.flush()
                d = turn_delay[0]
                if d:
                    time.sleep(d)

            def _stream(self, body, turn):
                turn_delay[0] = turn.get("delay", api.delay)
                self.close_connection = True
                self.send_response(200)
                self.send_header("content-type", "text/event-stream")
                self.send_header("cache-control", "no-cache")
                self.send_header("connection", "close")
                self.end_headers()
                usage = dict(DEFAULT_USAGE, **turn.get("usage", {}))
                try:
                    self._event("message_start", {"type": "message_start", "message": {
                        "id": "msg_mock_" + uuid.uuid4().hex[:8], "type": "message", "role": "assistant",
                        "model": body.get("model"), "content": [], "stop_reason": None,
                        "usage": {k: v for k, v in usage.items() if k != "output_tokens"} | {"output_tokens": 1}}})
                    self._event("ping", {"type": "ping"})
                    for name, obj in turn.get("raw", []):    # whatever a broken server sends
                        self._event(name, obj)
                    if turn.get("raw") or turn.get("hang"):  # hang: says no more, and doesn't hang up either
                        time.sleep(turn.get("hang", 0))
                        return
                    if turn.get("stream_error"):
                        self._event("error", {"type": "error", "error": {"type": turn["stream_error"], "message": "mock stream error"}})
                        return
                    idx = 0
                    if turn.get("thinking"):
                        self._event("content_block_start", {"type": "content_block_start", "index": idx, "content_block": {"type": "thinking", "thinking": ""}})
                        self._event("content_block_delta", {"type": "content_block_delta", "index": idx, "delta": {"type": "thinking_delta", "thinking": turn["thinking"]}})
                        self._event("content_block_stop", {"type": "content_block_stop", "index": idx})
                        idx += 1
                    if turn.get("text"):
                        self._event("content_block_start", {"type": "content_block_start", "index": idx,
                                                            "content_block": {"type": "text", "text": ""}})
                        for chunk in re.findall(r"\S+\s*|\s+", turn["text"]):
                            self._event("content_block_delta", {"type": "content_block_delta", "index": idx,
                                                                "delta": {"type": "text_delta", "text": chunk}})
                        self._event("content_block_stop", {"type": "content_block_stop", "index": idx})
                        idx += 1
                    for use in turn.get("tool_uses", []):
                        self._event("content_block_start", {"type": "content_block_start", "index": idx, "content_block": {
                            "type": "tool_use", "id": use.get("id") or "toolu_" + uuid.uuid4().hex[:12],
                            "name": use["name"], "input": {}}})
                        js = json.dumps(use.get("input", {}))
                        for i in range(0, len(js), 7):
                            self._event("content_block_delta", {"type": "content_block_delta", "index": idx,
                                                                "delta": {"type": "input_json_delta", "partial_json": js[i:i + 7]}})
                        self._event("content_block_stop", {"type": "content_block_stop", "index": idx})
                        idx += 1
                    stop = turn.get("stop_reason") or ("tool_use" if turn.get("tool_uses") else "end_turn")
                    out_tokens = usage.get("output_tokens") or max(1, len((turn.get("text") or "").split()) * 2 + 40 * len(turn.get("tool_uses", [])))
                    self._event("message_delta", {"type": "message_delta", "delta": {"stop_reason": stop, "stop_sequence": None},
                                                  "usage": {"output_tokens": out_tokens}})
                    self._event("message_stop", {"type": "message_stop"})
                except (BrokenPipeError, ConnectionResetError):
                    pass   # client cancelled

        turn_delay = [0.0]
        self.server = ThreadingHTTPServer((host, port), Handler)
        self.server.daemon_threads = True
        self.thread = threading.Thread(target=self.server.serve_forever, kwargs={"poll_interval": 0.02}, daemon=True)

    def other(self, handler, method: str, body: dict) -> bool:
        """fake_ollama.py answers more than /v1/messages here."""
        return False

    @property
    def base_url(self) -> str:
        return f"http://127.0.0.1:{self.server.server_address[1]}"

    def start(self):
        self.thread.start()
        return self

    def stop(self):
        self.server.shutdown()
        self.server.server_close()

    def __enter__(self):
        return self.start()

    def __exit__(self, *exc):
        self.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--delay", type=float, default=0.04, help="seconds between SSE events (visible streaming)")
    args = ap.parse_args()
    api = MockApi(demo=True, delay=args.delay, port=args.port).start()
    print(f"mock Messages API on {api.base_url}", flush=True)
    try:
        while True:
            time.sleep(3600)
    except KeyboardInterrupt:
        api.stop()


if __name__ == "__main__":
    main()
