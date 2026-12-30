#!/usr/bin/env python3
"""A stand-in for Ollama's server on 127.0.0.1: /api/version, tags, show, ps, generate (loading), create, and /v1/messages with the script or
the demo replies of mock_api.py. No model, no graphics card. It is as strict as Ollama where that matters (v0.40.21): a name with ":local" never
runs a cloud model, tool_use blocks need an id and a name, a full context window is answered with 400 "prompt is too long".

In-process:   with FakeOllama(script=[...], models=[model("tiny", tools=False)]) as o: o.base_url; o.requests; o.leaks
Standalone:   python3 agent/tests/fake_ollama.py --port 11500 [--state noModels] [--window 4096]     (harness; replies by keyword)
o.leaks lists every request the real server would have passed on to ollama.com.
"""
import argparse
import json
import time

from mock_api import MockApi


def model(name, tools=True, pictures=False, thinking="", limit=40960, window=0, remote="", size=2_500_000_000, parameters="4.0B", chat=True):
    """thinking: "off" = can be switched off, "always" = can't. window: num_ctx in the model's own parameters, 0 = Ollama's standard."""
    return {"name": name, "limit": limit, "window": window, "remote": remote, "size": size, "parameters": parameters,
            "capabilities": (["completion"] if chat else ["embedding"]) + ["tools"] * tools + ["vision"] * pictures + ["thinking"] * bool(thinking), "thinking": thinking}


MODELS = [model("qwen3:4b", thinking="always"), model("tiny:1b", tools=False, limit=8192, size=800_000_000, parameters="1.0B"),
          model("eyes:7b", pictures=True, limit=131072, window=16384, size=5_200_000_000, parameters="7.0B"),
          model("nomic-embed-text:latest", chat=False), model("glm-5.4:cloud", remote="https://ollama.com:443"),
          model("work:latest", remote="https://ollama.com:443")]


class FakeOllama(MockApi):
    def __init__(self, script=None, models=None, standard=4096, load=0.0, old=False, **kw):
        """standard: the window without num_ctx. old: an Ollama without ":local", capabilities in the list and context_length in /api/ps."""
        super().__init__(script, require_key=False, **kw)
        self.models = {m["name"]: dict(m) for m in (MODELS if models is None else models)}
        self.standard, self.load, self.old = standard, load, old
        self.loaded: set[str] = set()
        self.leaks: list[str] = []
        self.seen: list[str] = []         # every path
        self.answers: dict = {}           # path -> (status, body, headers): instead of the usual answer

    def find(self, name: str):
        local = name.endswith(":local") and not self.old
        base = name.removesuffix(":local") if local else name
        tag = base.rsplit(":", 1)[-1].lower() if ":" in base else ""
        if not local and (tag == "cloud" or tag.endswith("-cloud")):
            self.leaks.append(name)
        m = self.models.get(base) or self.models.get(base + ":latest")
        return None if m and local and m["remote"] else m

    def other(self, h, method, body):
        try:
            return self.reply(h, h.path, body)
        except (BrokenPipeError, ConnectionResetError):   # the daemon stopped waiting
            return True

    def reply(self, h, path, body):
        self.seen.append(path)
        if path in self.answers:
            status, obj, headers = self.answers[path]
            data = obj if isinstance(obj, bytes) else json.dumps(obj).encode()
            h.send_response(status)
            for k, v in {"content-length": str(len(data)), **headers}.items():
                h.send_header(k, v)
            h.end_headers()
            h.wfile.write(data)
            return True
        name = str(body.get("model") or "")
        if path == "/api/version":
            h._json(200, {"version": "0.40.21"})
        elif path == "/api/tags":
            h._json(200, {"models": [{"name": m["name"], "model": m["name"], "size": m["size"], "details": {"parameter_size": m["parameters"], "family": "fake"},
                                      **({"remote_host": m["remote"], "remote_model": "x"} if m["remote"] else {}),
                                      **({} if self.old else {"capabilities": m["capabilities"]})} for m in self.models.values()]})
        elif path == "/api/ps":
            h._json(200, {"models": [{"name": n, "model": n, **({} if self.old else {"context_length": self.window(self.models[n])})} for n in self.loaded]})
        elif path in ("/api/show", "/api/generate"):
            m = self.find(name)
            if m is None:
                h._json(404, {"error": f"model '{name}' not found"})
            elif path == "/api/show":
                h._json(200, {"capabilities": m["capabilities"], "parameters": f"num_ctx                        {m['window']}" if m["window"] else "",
                              "model_info": {"general.architecture": "fake", "fake.context_length": m["limit"]},
                              **({"thinking": {"values": [True] if m["thinking"] == "always" else [False, True], "default": True}} if m["thinking"] else {}),
                              **({"remote_host": m["remote"], "remote_model": "x"} if m["remote"] else {})})
            else:
                if m["remote"]:
                    self.leaks.append(name)
                time.sleep(self.load)
                self.loaded.add(m["name"])
                h._json(200, {"model": name, "response": "", "done": True, "done_reason": "load"})
        elif path == "/api/create":
            m = self.find(body.get("from", ""))
            if m is None:
                h._json(404, {"error": "not found"})
            else:
                self.models[name] = dict(m, name=name, window=body["parameters"]["num_ctx"])
                h._json(200, {"status": "success"})
        elif path == "/v1/messages":
            return self.refuses(h, name, body)
        else:
            return False
        return True

    def window(self, m) -> int:
        return min(m["window"] or self.standard, m["limit"])

    def refuses(self, h, name, body) -> bool:
        wrong = lambda status, kind, text: h._json(status, {"type": "error", "error": {"type": kind, "message": text}}) or True  # noqa: E731
        m = self.find(name)
        if m is None:
            return wrong(404, "not_found_error", f"model '{name}' not found")
        if m["remote"]:
            self.leaks.append(name)
        if any(str(t.get("type", "")).startswith("web_search") for t in body.get("tools", [])):
            self.leaks.append("web_search")
        if body.get("tools") and "tools" not in m["capabilities"]:
            return wrong(400, "invalid_request_error", f"{name} does not support tools")
        for b in (b for x in body["messages"] for b in x["content"]):
            if b["type"] == "tool_use" and not (b.get("id") and b.get("name")):
                return wrong(400, "invalid_request_error", "tool_use block missing required 'id' field")
        used = len(json.dumps([body.get("system"), body.get("tools"), [[b for b in x["content"] if b["type"] != "image"] for x in body["messages"]]])) // 4
        if used >= self.window(m):
            return wrong(400, "invalid_request_error", f"prompt is too long: {used} tokens > {self.window(m)} maximum")
        if m["thinking"] == "always" and body.get("thinking", {}).get("type") == "disabled":     # seen with the real qwen3:4b
            wrong(500, "api_error", "stand-in: this model would write its thoughts into the answer")
            return True
        self.loaded.add(m["name"])
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--port", type=int, default=11500)
    ap.add_argument("--delay", type=float, default=0.04)
    ap.add_argument("--load", type=float, default=1.0, help="seconds a model takes to load")
    ap.add_argument("--window", type=int, default=4096)
    ap.add_argument("--state", choices=["ready", "noModels"], default="ready")
    a = ap.parse_args()
    o = FakeOllama(models=[] if a.state == "noModels" else None, demo=True, delay=a.delay, load=a.load, standard=a.window, port=a.port).start()
    print(f"stand-in for Ollama on {o.base_url}", flush=True)
    try:
        while True:
            time.sleep(3600)
    except KeyboardInterrupt:
        o.stop()


if __name__ == "__main__":
    main()
