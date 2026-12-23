#!/usr/bin/env python3
"""End to end over a private session bus: mock Messages API <- shelf-agent daemon <- D-Bus client
(`--claude`: tests/fake_claude.py <- daemon in Claude account mode <- D-Bus client).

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
               XDG_DATA_HOME=f"{tmp.name}/data", PYTHONPATH=str(HERE.parent), PYTHONUNBUFFERED="1",
               HOME=tmp.name, SHELF_AGENT_CLAUDE="/nonexistent/claude")   # never the developer's signed-in CLI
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

        # screen awareness: off, a window that is sent anyway is ignored; on, a password app is refused by name
        window, picture = json.dumps({"app": "KeePassXC", "appId": "org.keepassxc.KeePassXC", "title": "Vault", "pid": 1}), b"\x89PNG vault"
        question = "What's a good warm-up before a 5K?"
        cid6 = await call("AskWithScreen", "sssay", "", question, window, picture)
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid6)
        check(not [e for e in events if e[0] == "Notice" and e[1] == cid6 and e[2] == "screen"], "screen awareness is off by default")
        cfg = Path(tmp.name) / "config/shelf/agent.json"
        cfg.write_text(json.dumps(json.loads(cfg.read_text()) | {"screenAwareness": True}))
        cid7 = await call("AskWithScreen", "sssay", "", question, window, picture)
        seen = await wait_for(lambda e: e[0] == "Notice" and e[1] == cid7 and e[2] == "screen")
        check("password apps" in seen[3], f"on: {seen[3]!r}")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid7)
        await call("StartListening", "s", "")
        await asyncio.sleep(0.3)
        check(await call("StopListeningWithScreen", "say", window, picture) is True, "StopListeningWithScreen")
        spoken_ask = await wait_for(lambda e: e[0] == "Transcript" and e[1] != tr[1])
        await wait_for(lambda e: e[0] == "Notice" and e[1] == spoken_ask[1] and e[2] == "screen")
        await wait_for(lambda e: e[0] == "Done" and e[1] == spoken_ask[1])
        check("Vault" not in json.dumps([r["body"] for r in api.requests]), "nothing of the window reached the API")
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


async def main_claude() -> int:
    """Claude account mode: the daemon drives tests/fake_claude.py (demo replies) instead of the Messages API. No key
    anywhere; tools go through the MCP bridge; Cancel kills the CLI; a follow-up Ask resumes the same session."""
    tmp = tempfile.TemporaryDirectory()
    log = Path(tmp.name) / "agent.log"
    fake_log = Path(tmp.name) / "claude-requests.jsonl"
    fake_home = Path(tmp.name) / "claude-home"
    fake_home.mkdir()
    (fake_home / "auth.json").write_text(json.dumps({"email": "tanner@example.com", "subscriptionType": "max"}))
    (Path(tmp.name) / "config/shelf").mkdir(parents=True)
    (Path(tmp.name) / "config/shelf/agent.json").write_text(json.dumps({
        "authMode": "claude", "claudePath": str(HERE / "fake_claude.py")}))
    env = {k: v for k, v in os.environ.items() if k not in ("SHELF_AGENT_FAKE_KEY", "ANTHROPIC_API_KEY")}
    env.update(XDG_CONFIG_HOME=f"{tmp.name}/config", XDG_DATA_HOME=f"{tmp.name}/data", PYTHONPATH=str(HERE.parent),
               PYTHONUNBUFFERED="1", FAKE_CLAUDE_HOME=str(fake_home), FAKE_CLAUDE_LOG=str(fake_log),
               FAKE_CLAUDE_DELAY="0.002", ANTHROPIC_API_KEY="sk-ant-must-not-reach-claude")
    env.pop("FAKE_CLAUDE_SCRIPT", None)
    daemon = subprocess.Popen([sys.executable, "-m", "shelf_agent", "--api-base", "http://127.0.0.1:9", "--dry-run"],
                              env=env, stdout=open(log, "w"), stderr=subprocess.STDOUT)
    bus = await MessageBus(bus_type=BusType.SESSION).connect()

    def fake_requests():
        return [json.loads(l) for l in fake_log.read_text().splitlines()] if fake_log.exists() else []
    try:
        for _ in range(100):
            reply = await bus.call(Message(destination="org.freedesktop.DBus", path="/org/freedesktop/DBus",
                                           interface="org.freedesktop.DBus", member="NameHasOwner", signature="s",
                                           body=[NAME]))
            if reply.body and reply.body[0]:
                break
            await asyncio.sleep(0.05)
        check(reply.body[0], "daemon owns org.shelf.Agent1 (Claude account mode)")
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

        async def wait_for(pred, timeout=15):
            t0 = time.time()
            while time.time() - t0 < timeout:
                hit = [e for e in events if pred(e)]
                if hit:
                    return hit[0]
                await asyncio.sleep(0.02)
            raise AssertionError(f"timed out; events: {events[-8:]}")

        await call("GetStatus")
        await asyncio.sleep(1.0)    # the first GetStatus refreshes in the background (claude auth status)
        st = json.loads(await call("GetStatus"))
        check(st.get("auth_mode") == "claude" and st.get("ready") is True and st["claude"]["loggedIn"],
              f"GetStatus: Claude account, signed in ({st.get('claude')})")

        cid = await call("Ask", "ss", "", "What's a good warm-up before a 5K?")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid)
        deltas = [e[2] for e in events if e[0] == "Delta" and e[1] == cid]
        check(len(deltas) > 5 and "Easy jog" in "".join(deltas), f"answer streamed in {len(deltas)} Delta signals")
        first = fake_requests()[0]
        check("--resume" not in first["argv"] and "--strict-mcp-config" in first["argv"], "headless run, strict MCP")

        cid2 = await call("Ask", "ss", "", "Clean up the old screenshots on my Desktop")
        req = await wait_for(lambda e: e[0] == "ToolRequest" and e[1] == cid2)
        check(req[3] == "run_shell_command" and "find ~/Desktop" in req[4], "ToolRequest over the MCP bridge")
        await asyncio.sleep(0.3)
        check("would run" not in log.read_text(), "nothing ran while the sheet was open")
        await call("Confirm", "sb", req[2], False)
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid2)
        check("would run" not in log.read_text(), "Don't Allow: nothing ran")

        cid3 = await call("Ask", "ss", "", "Please delete the old screenshots")
        req3 = await wait_for(lambda e: e[0] == "ToolRequest" and e[1] == cid3)
        await call("Confirm", "sb", req3[2], True)
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid3)
        ran = [l for l in log.read_text().splitlines() if "would run" in l]
        check(len(ran) == 1 and "find ~/Desktop" in ran[0], "Allow: the exact command ran once")

        # continuity: the same conversation resumes the Claude Code session from its first turn
        sid = json.loads([e for e in events if e[0] == "Done" and e[1] == cid][0][2])["session_id"]
        n = len(fake_requests())
        await call("Ask", "ss", cid, "And how long should the run itself take?")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid and len([x for x in events if x[0] == "Done" and x[1] == cid]) == 2)
        later = fake_requests()[n]
        check(later["argv"][later["argv"].index("--resume") + 1] == sid, f"follow-up resumed session {sid[:8]}…")
        check("Easy jog" in json.dumps(later["body"]["messages"]), "resumed session holds the earlier answer")

        # Cancel while the sheet is up: the claude process group goes away and nothing runs
        cid4 = await call("Ask", "ss", "", "Remove the old screenshots")
        await wait_for(lambda e: e[0] == "ToolRequest" and e[1] == cid4)
        pid = fake_requests()[-1]["pid"]
        check(await call("Cancel", "s", cid4) is True, "Cancel accepted")
        done = await wait_for(lambda e: e[0] == "Done" and e[1] == cid4)
        check('"cancelled": true' in done[2], "Done reports cancelled")
        for _ in range(100):
            try:
                os.kill(pid, 0)
                stat = Path(f"/proc/{pid}/stat").read_text().split()[2]
                if stat == "Z":
                    break
            except (ProcessLookupError, FileNotFoundError):
                break
            await asyncio.sleep(0.05)
        else:
            raise AssertionError("claude process still running after Cancel")
        check(True, "Cancel killed the claude process")
        check(len([l for l in log.read_text().splitlines() if "would run" in l]) == 1, "cancelled request ran nothing")

        usage = json.loads(await call("GetUsage"))
        check(usage["included"] is True and usage["cost_usd"] == 0 and usage["plan_requests"] >= 4,
              f"GetUsage: {usage['plan_requests']} plan requests, included with the Claude plan")
        cid5 = await call("Rewrite", "ss", "proofread", "Their going too the race tomorow.")
        await wait_for(lambda e: e[0] == "Done" and e[1] == cid5)
        text = "".join(e[2] for e in events if e[0] == "Delta" and e[1] == cid5)
        check("They're going to the race tomorrow." in text, "Rewrite on the Claude account")
        check(all("sk-ant-must-not-reach-claude" not in json.dumps(r) for r in fake_requests()), "no API key passed on")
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
    sys.exit(asyncio.run(main_claude() if "--claude" in sys.argv else main()))
