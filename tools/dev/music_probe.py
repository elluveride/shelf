"""Questions to the page in the Music window of a test (tools/dev/music-real.sh): the other end of tools/dev/music-probe.js.

The page isn't remote-controlled by this (Marionette tells every site so, and the lyrics servers then don't answer): clicks and
keys come from tools/dev/fakeinput, like everybody's."""
import http.server
import itertools
import json
import os
import queue
import threading
import time
from pathlib import Path


class Probe:
    def __init__(self, profile):
        self.dir = Path(profile) / "probe"
        self.dir.mkdir(exist_ok=True)
        self.ids = itertools.count(time.time_ns() // 1000000)

    def ask(self, code, where="music.youtube.com", timeout=60):
        """`code`: the body of an async function, run in the page whose address contains `where` ("" = in the browser itself).
        What it returns must be plain data."""
        i = next(self.ids)
        tmp, out = self.dir / "in.tmp", self.dir / f"out-{i}.json"
        tmp.write_text(json.dumps({"id": i, "where": where, "code": code}))
        os.replace(tmp, self.dir / "in.json")
        end = time.time() + timeout
        while not out.exists():
            if time.time() > end:
                raise TimeoutError(code[:200])
            time.sleep(0.03)
        r = json.loads(out.read_text())
        out.unlink()
        if "e" in r:
            raise RuntimeError(r["e"][:300])
        return r["v"]

    def place(self, selector, text=None):
        """The middle of the first visible element, in the window; None if there is none."""
        return self.ask("""const e = [...document.querySelectorAll(%s)].find(e => e.getBoundingClientRect().width &&
            (%s === null || e.textContent.trim() === %s)); if (!e) return null;
            const r = e.getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2];"""
                        % (json.dumps(selector), json.dumps(text), json.dumps(text)))


class Bridge:
    """Music's menus, played by the test: the other end of what music-page-standin.py puts into the companion (MUSIC_BRIDGE=<port>)."""
    def __init__(self, port):
        self.commands, self.answers, self.states = queue.Queue(), queue.Queue(), []
        bridge = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def reply(self, data):
                body = json.dumps(data).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Access-Control-Allow-Origin", "*")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self):
                try:
                    self.reply({"shelf": bridge.commands.get(timeout=5)})
                except queue.Empty:
                    self.reply({})

            def do_POST(self):
                data = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                bridge.states.append(data) if self.path == "/state" else bridge.answers.put(data)
                self.reply({})

            def log_message(self, *args):
                pass

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", int(port)), Handler)
        self.server.daemon_threads = True
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def send(self, command, timeout=10):
        """The state page.js answers with."""
        while not self.answers.empty():
            self.answers.get()
        self.commands.put(command)
        return self.answers.get(timeout=timeout)["shelfState"]
