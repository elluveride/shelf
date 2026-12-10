#!/usr/bin/env python3
"""End to end over a private session bus: mock Messages API <- shelf-agent daemon <- D-Bus client.

Run by test_dbus_e2e.py inside `dbus-run-session`. Checks streaming Delta signals, Done, ToolRequest -> Confirm(false)
runs nothing, Confirm(true) runs it once (daemon in --dry-run, so "running" is a log line), GetStatus/GetUsage.
"""
import asyncio
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))

from dbus_next import BusType, Message, MessageType  # noqa: E402
from dbus_next.aio import MessageBus  # noqa: E402

from mock_api import MockApi  # noqa: E402

NAME, PATH, IFACE = "org.shelf.Agent1", "/org/shelf/Agent1", "org.shelf.Agent1"


def check(cond, what):
    if not cond:
        raise AssertionError(what)
    print("ok -", what, flush=True)


async def main() -> int:
    api = MockApi(demo=True, delay=0.002).start()
    tmp = tempfile.TemporaryDirectory()
    log = Path(tmp.name) / "agent.log"
    env = dict(os.environ, SHELF_AGENT_FAKE_KEY="sk-e2e", XDG_CONFIG_HOME=f"{tmp.name}/config",
               XDG_DATA_HOME=f"{tmp.name}/data", PYTHONPATH=str(HERE.parent), PYTHONUNBUFFERED="1")
    daemon = subprocess.Popen([sys.executable, "-m", "shelf_agent", "--api-base", api.base_url, "--dry-run"],
                              env=env, stdout=open(log, "w"), stderr=subprocess.STDOUT)
    bus = await MessageBus(bus_type=BusType.SESSION).connect()
    try:
        for _ in range(100):
            reply = await bus.call(Message(destination="org.freedesktop.DBus", path="/org/freedesktop/DBus",
                                           interface="org.freedesktop.DBus", member="NameHasOwner", signature="s",
                                           body=[NAME]))
            if reply.body and reply.body[0]:
                break
            await asyncio.sleep(0.05)
        check(reply.body[0], "daemon owns org.shelf.Agent1")

        events = []
        await bus.call(Message(destination="org.freedesktop.DBus", path="/org/freedesktop/DBus",
                               interface="org.freedesktop.DBus", member="AddMatch", signature="s",
                               body=[f"type='signal',interface='{IFACE}'"]))

        def on_message(msg):
            if msg.message_type == MessageType.SIGNAL and msg.interface == IFACE:
                events.append((msg.member, *msg.body))
        bus.add_message_handler(on_message)

        async def call(member, sig="", *body):
            r = await bus.call(Message(destination=NAME, path=PATH, interface=IFACE, member=member, signature=sig,
                                       body=list(body)))
            if r.message_type == MessageType.ERROR:
                raise RuntimeError(f"{member}: {r.error_name} {r.body}")
            return r.body[0] if r.body else None

        async def wait_for(pred, timeout=10):
            t0 = time.time()
            while time.time() - t0 < timeout:
                hit = [e for e in events if pred(e)]
                if hit:
                    return hit[0]
                await asyncio.sleep(0.02)
            raise AssertionError(f"timed out; events: {events[-8:]}")

        st = json.loads(await call("GetStatus"))
        check(st.get("enabled") is True, "GetStatus: enabled")

        cid = await call("Ask", "ss", "", "What's a good warm-up before a 5K?")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid)
        deltas = [e[2] for e in events if e[0] == "Delta" and e[1] == cid]
        check(len(deltas) > 5, f"answer streamed in {len(deltas)} Delta signals")
        check("Easy jog" in "".join(deltas), "streamed text is the mock's answer")

        cid2 = await call("Ask", "ss", "", "Clean up the old screenshots on my Desktop")
        req = await wait_for(lambda e: e[0] == "ToolRequest" and e[1] == cid2)
        check(req[3] == "run_shell_command" and "find ~/Desktop" in req[4], "ToolRequest shows the exact command")
        await asyncio.sleep(0.3)
        check("would run" not in log.read_text(), "nothing ran while the sheet was open")
        check(await call("Confirm", "sb", req[2], False) is True, "Confirm(false) accepted")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid2)
        check("would run" not in log.read_text(), "Don't Allow: nothing ran")
        check(await call("Confirm", "sb", req[2], True) is False, "a late Allow for a closed request is refused")

        cid3 = await call("Ask", "ss", "", "Please delete the old screenshots")
        req3 = await wait_for(lambda e: e[0] == "ToolRequest" and e[1] == cid3)
        await call("Confirm", "sb", req3[2], True)
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid3)
        ran = [l for l in log.read_text().splitlines() if "would run" in l]
        check(len(ran) == 1 and "find ~/Desktop" in ran[0], "Allow: the exact command ran once")

        usage = json.loads(await call("GetUsage"))
        check(usage["requests"] == 5 and usage["cost_usd"] > 0, f"GetUsage: {usage['requests']} requests, ${usage['cost_usd']:.4f}")
        convs = json.loads(await call("ListConversations"))
        check(len(convs) == 3, "ListConversations lists 3 conversations")
        check(all(r["headers"].get("x-api-key") == "sk-e2e" for r in api.requests), "key sent to the mock only")
        return 0
    finally:
        daemon.terminate()
        try:
            daemon.wait(5)
        except subprocess.TimeoutExpired:
            daemon.kill()
        api.stop()
        print("--- daemon log ---\n" + log.read_text(), flush=True)
        tmp.cleanup()


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
