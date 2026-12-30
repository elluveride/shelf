#!/usr/bin/env python3
"""End to end over a private session bus: fake_ollama.py <- the real shelf-agent process, set to a model on this computer <- D-Bus client.
In Anthropic's place, in every proxy variable and as the `claude` on PATH sit recorders: at the end nobody may have called them.
Run by test_dbus_e2e.py inside `dbus-run-session`."""
import asyncio
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from dbus_next import BusType, Message, MessageType  # noqa: E402
from dbus_next.aio import MessageBus  # noqa: E402

from e2e_dbus import IFACE, NAME, PATH, check  # noqa: E402
from fake_ollama import FakeOllama  # noqa: E402
from test_local import Recorder  # noqa: E402


async def main() -> int:
    tmp = tempfile.TemporaryDirectory()
    home = Path(tmp.name)
    log, called = home / "agent.log", home / "claude-was-called"
    (home / "bin").mkdir()
    (home / "bin/claude").write_text(f"#!/bin/sh\necho \"$@\" >> {called}\n")
    (home / "bin/claude").chmod(0o755)
    (home / "config/shelf").mkdir(parents=True)
    conf = home / "config/shelf/agent.json"
    events = []
    with FakeOllama(demo=True, delay=0.002) as o, Recorder() as anthropic, Recorder() as proxy:
        settings = {"authMode": "local", "localModel": "eyes:7b", "localUrl": o.base_url}
        conf.write_text(json.dumps(settings))
        env = dict(os.environ, SHELF_AGENT_FAKE_KEY="sk-e2e", XDG_CONFIG_HOME=f"{home}/config", XDG_DATA_HOME=f"{home}/data", PYTHONPATH=str(HERE.parent),
                   PYTHONUNBUFFERED="1", HOME=str(home), PATH=f"{home}/bin:" + os.environ["PATH"])
        env.pop("SHELF_AGENT_CLAUDE", None)
        env.update({k: proxy.url for k in ("http_proxy", "https_proxy", "all_proxy", "HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY")})
        daemon = subprocess.Popen([sys.executable, "-m", "shelf_agent", "--api-base", anthropic.url, "--dry-run"], env=env, stdout=open(log, "w"), stderr=subprocess.STDOUT)
        bus = await MessageBus(bus_type=BusType.SESSION).connect()

        async def raw(member, sig, *body):
            return await bus.call(Message(destination="org.freedesktop.DBus", path="/org/freedesktop/DBus", interface="org.freedesktop.DBus", member=member, signature=sig, body=list(body)))

        async def call(member, sig="", *body):
            r = await bus.call(Message(destination=NAME, path=PATH, interface=IFACE, member=member, signature=sig, body=list(body)))
            if r.message_type == MessageType.ERROR:
                raise RuntimeError(f"{member}: {r.error_name} {r.body}")
            return r.body[0] if r.body else None

        async def event(name, cid):
            for _ in range(750):
                for e in events:
                    if e[:2] == (name, cid):
                        return e
                await asyncio.sleep(0.02)
            raise AssertionError(f"no {name}; events: {events[-8:]}\n{log.read_text()}")
        try:
            bus.add_message_handler(lambda m: events.append((m.member, *m.body)) if m.message_type == MessageType.SIGNAL and m.interface == IFACE else None)
            await raw("AddMatch", "s", f"type='signal',interface='{IFACE}'")
            for _ in range(200):
                if (await raw("NameHasOwner", "s", NAME)).body[0]:
                    break
                await asyncio.sleep(0.05)
            st = json.loads(await call("GetLocalStatus"))
            check(st["state"] == "ready" and [m["name"] for m in st["models"]] == ["qwen3:4b", "tiny:1b", "eyes:7b"] and st["cloud"] == 2, "GetLocalStatus: three models here, two of Ollama's cloud left out")
            check(st["chosen"]["window"] == 16384 and st["chosen"]["pictures"] and not st["chosen"]["leftOut"], "GetLocalStatus: what the chosen model can do")
            await call("GetStatus")
            await asyncio.sleep(0.5)
            st = json.loads(await call("GetStatus"))
            check(st["auth_mode"] == "local" and st["ready"] and not st["claude"]["installed"], "GetStatus: local, ready, and the Claude CLI not even looked for")

            cid = await call("Ask", "ss", "", "What's a good warm-up before a 5K?")
            info = json.loads((await event("Done", cid))[2])
            check(info["billing"] == "local" and "Easy jog" in "".join(e[2] for e in events if e[:2] == ("Delta", cid)), "answer streamed")

            for text, allow in (("Clean up the old screenshots on my Desktop", False), ("Please delete the old screenshots", True)):
                c = await call("Ask", "ss", "", text)
                req = await event("ToolRequest", c)
                await asyncio.sleep(0.2)
                check("would run" not in log.read_text(), "nothing ran while the sheet was open")
                await call("Confirm", "sb", req[2], allow)
                await event("Done", c)
                check(log.read_text().count("would run") == int(allow), "Allow: ran once" if allow else "Don't Allow: nothing ran")

            c = await call("Rewrite", "ss", "proofread", "Their going too the race tomorow.")
            await event("Done", c)
            check("They're going to the race tomorrow." in "".join(e[2] for e in events if e[:2] == ("Delta", c)), "Write with Jarvis")
            r = json.loads(await call("GiveLocalRoom", "s", "qwen3:4b"))
            check(r == {"model": "jarvis-qwen3:4b"}, "GiveLocalRoom")
            u = json.loads(await call("GetUsage"))
            check(u["included"] and u["cost_usd"] == 0 and u["auth_mode"] == "local", "GetUsage: nothing to pay")

            o.stop()        # Ollama ends: words, and still nobody else is asked
            for member, args in (("Ask", ("ss", "", "And now?")), ("Rewrite", ("ss", "rewrite", "text"))):
                c = await call(member, *args)
                msg = (await event("Error", c))[2]
                check("Ollama" in msg and "Claude" not in msg, f"{member} without Ollama: {msg}")
            conf.write_text(json.dumps(settings)[:-20])
            c = await call("Ask", "ss", "", "And with a broken settings file?")
            check("asked nobody" in (await event("Error", c))[2], "a damaged settings file asks nobody")
            check((anthropic.calls, proxy.calls, called.exists(), o.leaks) == ([], [], False, []), "no connection to Anthropic, to a proxy or to Ollama's cloud, and `claude` never started")

            conf.write_text("{}")
            c = await call("Ask", "ss", "", "The same daemon with the key")
            await event("Error", c)
            check(len(anthropic.calls) >= 1, "the recorder works: with the key it is called")
            return 0
        finally:
            daemon.terminate()
            try:
                daemon.wait(5)
            except subprocess.TimeoutExpired:
                daemon.kill()
            print("--- daemon log ---\n" + log.read_text(), flush=True)
            tmp.cleanup()


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
