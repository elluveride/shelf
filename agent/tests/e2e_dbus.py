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
    spoken = Path(tmp.name) / "spoken.txt"
    mcp_log = Path(tmp.name) / "mcp.jsonl"
    (Path(tmp.name) / "config/shelf").mkdir(parents=True)
    (Path(tmp.name) / "config/shelf/agent.json").write_text(json.dumps({
        # fake push-to-talk chain: a "recorder" that writes a stub WAV, an STT that echoes a transcript, a TTS
        # that appends what it would say to a file. No microphone, no speakers.
        "voice": {"recordCommand": "bash -c 'echo RIFF > \"$0\"; exec sleep 30' {wav}",
                  "sttCommand": "bash -c 'test -s \"$0\" && echo \"[BLANK_AUDIO] What is a good warm-up before a 5K?\"' {wav}",
                  "ttsCommand": f"bash -c 'cat >> {spoken}; echo >> {spoken}'"},
        "mcpServers": {"strava": {"command": sys.executable,
                                  "args": [str(HERE / "mock_mcp.py"), "--stdio", "--log", str(mcp_log)],
                                  "readOnly": True}}}))
    notes = Path(tmp.name) / "notes.txt"
    notes.write_text("Long run Sunday, 18 km.\n")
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

        # history: transcript, pin, search
        conv = json.loads(await call("GetConversation", "s", cid2))
        kinds = [i["type"] for i in conv["transcript"]]
        check(kinds[0] == "user" and "request" in kinds, f"GetConversation transcript {kinds}")
        check([i["state"] for i in conv["transcript"] if i["type"] == "request"] == ["denied"], "sheet recorded as denied")
        check(await call("PinConversation", "sb", cid3, True) is True, "PinConversation")
        convs = json.loads(await call("ListConversations"))
        check(convs[0]["id"] == cid3 and convs[0]["pinned"], "pinned conversation sorts first")
        hits = json.loads(await call("SearchConversations", "s", "easy jog"))
        check([h["id"] for h in hits] == [cid], "SearchConversations finds the answer text")

        # Finder: Ask Jarvis about files
        cid4 = await call("AskWithFiles", "ssas", "", "What's in this?", [str(notes)])
        await wait_for(lambda e: e[0] == "ConversationStarted" and e[1] == cid4 and e[2] == "files")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid4)
        check("18 km" in json.dumps(api.requests[-1]["body"]["messages"]), "attached file went along as data")
        check(json.loads(await call("GetConversation", "s", cid4))["tainted"] is True, "conversation marked: outside content")

        # Write with Jarvis
        cid5 = await call("Rewrite", "ss", "proofread", "Their going too the race tomorow.")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid5)
        body = api.requests[-1]["body"]
        check("tools" not in body and "<selected_text>" in json.dumps(body["messages"]), "Rewrite: tool-less request")

        # MCP + memory views for Settings
        mcp = json.loads(await call("ReloadMcp"))
        check(mcp and mcp[0]["state"] == "ready" and "get_activities" in mcp[0]["tools"], f"MCP server ready: {mcp}")
        check(json.loads(await call("ListMemories")) == [], "ListMemories (empty)")

        # push-to-talk with the fake chain
        vs = json.loads(await call("GetVoiceStatus"))
        check(vs["available"] and vs["stt"] == "custom" and vs["speaks"], f"GetVoiceStatus {vs}")
        check(await call("StartListening", "s", "") is True, "StartListening")
        await wait_for(lambda e: e[0] == "VoiceState" and e[1] == "listening")
        await asyncio.sleep(0.3)
        check(await call("StopListening", "b", True) is True, "StopListening(submit)")
        tr = await wait_for(lambda e: e[0] == "Transcript")
        check(tr[2] == "What is a good warm-up before a 5K?", f"transcript {tr[2]!r}")
        await wait_for(lambda e: e[0] == "ConversationStarted" and e[1] == tr[1] and e[2] == "voice")
        await wait_for(lambda e: e[0] == "Done" and e[1] == tr[1])
        for _ in range(100):
            if spoken.exists() and "Finish five minutes" in spoken.read_text():
                break
            await asyncio.sleep(0.05)
        said = spoken.read_text().splitlines() if spoken.exists() else []
        check(len([l for l in said if l.strip()]) >= 3 and "Easy jog" in " ".join(said),
              f"answer spoken sentence by sentence ({len(said)} lines)")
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
