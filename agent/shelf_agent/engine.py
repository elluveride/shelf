"""Conversations and the tool loop.

One Ask = one turn: fast path, or (key -> cap -> stream -> tools -> stream ...) until Opus stops. Every event goes to
a sink (the D-Bus service emits them as signals; tests record them):

    delta(conv, text)                                 streamed answer text
    tool_request(conv, request_id, tool, command, detail_json)   consequential action waiting for Confirm()
    notice(conv, kind, text, undo_id)                 kind: action (reversible ran; undo_id may be "") | status | declined
    done(conv, info_json)
    error(conv, message)

Permission rule (IDEA.md 7.4): a consequential tool only runs after confirm(request_id, True) from the user. There is
no setting, flag or code path that approves on its own; the ApprovalGuard in system.py enforces it a second time.
"""
import asyncio
import json
import time
import uuid
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from . import MODEL, config, fastpath, tools
from .api import ApiError, Cancelled, MessagesClient
from .keyring import NO_KEY_MESSAGE
from .ledger import Ledger
from .system import ApprovalGuard, Executor, NotApproved, resolve_app

MAX_ROUNDS = 16
CONFIRM_TIMEOUT = 600          # an unanswered sheet counts as Don't Allow after 10 minutes
UNDO_KEEP = 32
DISABLED_MESSAGE = "Jarvis is turned off. Turn it on in Settings > Jarvis."


def cap_message(spent: float, cap: float) -> str:
    return (f"Jarvis has reached this month's spend cap (${spent:.2f} of ${cap:.2f}). "
            "Raise the cap in Settings > Jarvis to keep going.")


@dataclass
class Conversation:
    id: str
    title: str = ""
    messages: list = field(default_factory=list)
    updated: float = field(default_factory=time.time)
    tainted: bool = False       # outside content (files, web, clipboard, command output) entered this conversation

    def add_user(self, content):
        blocks = [{"type": "text", "text": content}] if isinstance(content, str) else list(content)
        if self.messages and self.messages[-1]["role"] == "user":
            prev = self.messages[-1]["content"]
            prev = [{"type": "text", "text": prev}] if isinstance(prev, str) else prev
            self.messages[-1]["content"] = prev + blocks
        else:
            self.messages.append({"role": "user", "content": blocks})

    def add_assistant(self, content):
        blocks = [{"type": "text", "text": content}] if isinstance(content, str) else list(content)
        if not blocks:
            return
        self.messages.append({"role": "assistant", "content": blocks})

    def repair(self):
        """After a cancel: answer dangling tool_use blocks so the next request is valid."""
        if not self.messages or self.messages[-1]["role"] != "assistant":
            return
        pending = [b["id"] for b in self.messages[-1]["content"] if isinstance(b, dict) and b.get("type") == "tool_use"]
        if pending:
            self.add_user([{"type": "tool_result", "tool_use_id": i, "content": "Cancelled by the user.", "is_error": True}
                           for i in pending])


class Turn:
    def __init__(self, conv: Conversation):
        self.conv = conv
        self.cancel_event = asyncio.Event()
        self.task: asyncio.Task | None = None
        self.cost = 0.0


class ToolContext:
    def __init__(self, executor, timers):
        self.executor = executor
        self.timers = timers


class Engine:
    def __init__(self, sink, executor: Executor | None = None, client: MessagesClient | None = None,
                 key_provider=None, ledger: Ledger | None = None, settings_loader=None, model: str = MODEL,
                 data_dir: Path | None = None, confirm_timeout: float = CONFIRM_TIMEOUT):
        self.sink = sink
        self.guard = ApprovalGuard()
        self.executor = executor or Executor(self.guard)
        self.executor.guard = self.guard
        self.client = client or MessagesClient()
        self.key_provider = key_provider
        self.data_dir = Path(data_dir or config.data_dir())
        self.ledger = ledger or Ledger(self.data_dir / "usage.sqlite3")
        self.load_settings = settings_loader or config.load
        self.model = model
        self.confirm_timeout = confirm_timeout
        self.timers = tools.Timers(self.executor)
        self.ctx = ToolContext(self.executor, self.timers)
        self.conversations: dict[str, Conversation] = {}
        self.turns: dict[str, Turn] = {}
        self.pending: dict[str, tuple[str, asyncio.Future]] = {}
        self.undos: dict[str, tuple[str, Any]] = {}
        # TODO(M5 voice): whisper.cpp STT + Piper TTS feed/consume ask()/delta() here (IDEA.md 7.2).
        # TODO(M5 MCP): MCP servers configured in Settings add tools here, inheriting tiers (IDEA.md 7.4).
        # TODO(M5 memory): facts the user asks Jarvis to remember (SQLite next to the ledger) join the system prompt.
        # TODO(M5 screen awareness): focused-window screenshot + AT-SPI text, on invocation only, behind a toggle.

    # ------------------------------------------------------------ public API (D-Bus methods map 1:1)
    def start_ask(self, conversation_id: str, text: str) -> str:
        conv = self._conversation(conversation_id)
        if conv.id in self.turns:
            self.sink.error(conv.id, "Jarvis is still working on the last request.")
            return conv.id
        turn = Turn(conv)
        self.turns[conv.id] = turn
        turn.task = asyncio.ensure_future(self._run_turn(turn, text))
        return conv.id

    async def ask(self, conversation_id: str, text: str) -> str:
        cid = self.start_ask(conversation_id, text)
        t = self.turns.get(cid)
        if t and t.task:
            await asyncio.gather(t.task, return_exceptions=True)
        return cid

    def confirm(self, request_id: str, approved: bool) -> bool:
        entry = self.pending.get(request_id)
        if not entry or entry[1].done():
            return False
        entry[1].set_result(bool(approved))
        return True

    def cancel(self, conversation_id: str) -> bool:
        turn = self.turns.get(conversation_id)
        if not turn:
            return False
        turn.cancel_event.set()
        for rid, (cid, fut) in list(self.pending.items()):
            if cid == conversation_id and not fut.done():
                fut.set_result(False)
        if turn.task:
            turn.task.cancel()
        return True

    async def undo(self, undo_id: str) -> bool:
        entry = self.undos.pop(undo_id, None)
        if not entry:
            return False
        cid, fn = entry
        try:
            text = await fn()
        except Exception as e:  # noqa: BLE001
            self.sink.notice(cid, "status", f"Couldn't undo: {e}", "")
            return False
        self.sink.notice(cid, "undone", text, "")
        return True

    def list_conversations(self) -> list[dict]:
        convs = sorted(self.conversations.values(), key=lambda c: c.updated, reverse=True)
        return [{"id": c.id, "title": c.title, "updated": c.updated, "busy": c.id in self.turns} for c in convs]

    def usage(self) -> dict:
        s = self.load_settings()
        m = self.ledger.month()
        m.update({"cap_usd": s.monthlyCapUsd, "over_cap": m["cost_usd"] >= s.monthlyCapUsd, "model": self.model})
        return m

    async def status(self) -> dict:
        s = self.load_settings()
        key = await self.key_provider.get() if self.key_provider else None
        return {"enabled": s.enabled, "has_key": bool(key), "model": self.model,
                "over_cap": self.ledger.over_cap(s.monthlyCapUsd), "cap_usd": s.monthlyCapUsd,
                "spent_usd": self.ledger.spent()}

    # ------------------------------------------------------------ internals
    def _conversation(self, cid: str) -> Conversation:
        if cid and cid in self.conversations:
            return self.conversations[cid]
        conv = Conversation(cid or uuid.uuid4().hex[:12])
        self.conversations[conv.id] = conv
        return conv

    async def _run_turn(self, turn: Turn, text: str):
        conv = turn.conv
        cid = conv.id
        if not conv.title:
            conv.title = text.strip()[:80]
        conv.updated = time.time()
        try:
            settings = self.load_settings()
            if not settings.enabled:
                self.sink.error(cid, DISABLED_MESSAGE)
                return
            # 1. local fast path: never hits the API, works without a key or budget
            fp = fastpath.parse(text, lambda name: resolve_app(self.executor.apps(), name))
            if fp is not None:
                await self._fast_path(conv, text, *fp)
                return
            # 2. key, 3. cap, 4. Opus
            key = await self.key_provider.get() if self.key_provider else None
            if not key:
                self.sink.error(cid, NO_KEY_MESSAGE)
                return
            spent = self.ledger.spent()
            if spent >= settings.monthlyCapUsd:
                self.sink.error(cid, cap_message(spent, settings.monthlyCapUsd))
                return
            conv.add_user(text)
            await self._model_loop(turn, key, settings)
        except asyncio.CancelledError:
            conv.repair()
            self.sink.done(cid, json.dumps({"cancelled": True}))
        except Cancelled:
            conv.repair()
            self.sink.done(cid, json.dumps({"cancelled": True}))
        except ApiError as e:
            conv.repair()
            self.sink.error(cid, e.user_message())
        except Exception as e:  # noqa: BLE001 - the daemon must survive anything one turn does
            conv.repair()
            self.sink.error(cid, f"Jarvis hit an internal error: {e.__class__.__name__}: {e}")
        finally:
            self.turns.pop(cid, None)
            conv.updated = time.time()

    async def _fast_path(self, conv: Conversation, text: str, tool_name: str, inp: dict):
        tool = tools.BY_NAME[tool_name]
        assert tool.tier == tools.REVERSIBLE, "the fast path only runs reversible tools"
        out = await tool.run(self.ctx, inp)
        reply = (out.notice or out.content) if not out.is_error else f"Sorry, I couldn't do that: {out.content}"
        reply = reply.rstrip(".") + "."
        conv.add_user(text)
        conv.add_assistant(reply)
        self.sink.delta(conv.id, reply)
        if not out.is_error:
            self._action_notice(conv.id, out)
        self.sink.done(conv.id, json.dumps({"fast_path": True, "tool": tool_name, "cost_usd": 0}))

    def _request_body(self, conv: Conversation, settings) -> dict:
        now = datetime.now().astimezone()
        return {
            "model": self.model,
            "max_tokens": settings.maxTokens,
            # cached prefix: tools (breakpoint on the last tool) + the fixed system prompt (breakpoint here);
            # the clock line sits after the breakpoint so it doesn't invalidate the cache every minute
            "system": [{"type": "text", "text": settings.system_prompt(), "cache_control": {"type": "ephemeral"}},
                       {"type": "text", "text": f"Now: {now:%A %d %B %Y, %H:%M %Z}. Home: {self.executor.home}."}],
            "tools": tools.definitions(settings.webSearch),
            "messages": conv.messages,
        }

    async def _model_loop(self, turn: Turn, key: str, settings):
        conv = turn.conv
        cid = conv.id
        said = {"any": False, "round": False}

        def on_text(t):
            # a new round's text starts a new paragraph instead of running into the last round's sentence
            if not said["round"] and said["any"] and t:
                t = "\n\n" + t.lstrip()
            if t:
                said["round"] = said["any"] = True
                self.sink.delta(cid, t)

        for _ in range(MAX_ROUNDS):
            said["round"] = False
            spent = self.ledger.spent()
            if spent >= settings.monthlyCapUsd:
                self.sink.error(cid, cap_message(spent, settings.monthlyCapUsd))
                return
            msg = await self.client.stream(key, self._request_body(conv, settings),
                                           on_text=on_text, cancel_event=turn.cancel_event)
            turn.cost += self.ledger.record(msg.model or self.model, msg.usage, cid)
            conv.add_assistant(msg.content)
            if any(b.get("type") in tools.EXTERNAL_RESULT_BLOCKS for b in msg.content):
                conv.tainted = True
            if msg.stop_reason == "pause_turn":
                continue
            uses = [b for b in msg.content if b.get("type") == "tool_use"]
            if msg.stop_reason != "tool_use" or not uses:
                self.sink.done(cid, json.dumps({"stop_reason": msg.stop_reason, "cost_usd": round(turn.cost, 6),
                                                "month_usd": round(self.ledger.spent(), 6)}))
                return
            results = []
            for block in uses:
                results.append(await self._run_tool(turn, block))
            conv.add_user(results)
        self.sink.error(cid, "Jarvis stopped after too many steps. Try breaking the request up.")

    async def _run_tool(self, turn: Turn, block: dict) -> dict:
        cid = turn.conv.id
        name, inp, use_id = block.get("name", ""), block.get("input") or {}, block.get("id", "")
        tool = tools.BY_NAME.get(name)

        def result(content, is_error=False):
            r = {"type": "tool_result", "tool_use_id": use_id, "content": content}
            if is_error:
                r["is_error"] = True
            return r

        if tool is None:
            return result(f"unknown tool {name!r}", True)
        if not isinstance(inp, dict) or "_unparsed" in inp:
            return result("the tool input wasn't valid JSON", True)
        try:
            if tool.tier == tools.CONSEQUENTIAL:
                out = await self._consequential(turn, tool, dict(inp))
            elif tool.tier == tools.REVERSIBLE:
                out = await tool.run(self.ctx, inp)
                if not out.is_error:
                    self._action_notice(cid, out)
            else:
                self.sink.notice(cid, "status", _status_text(name, inp), "")
                out = await tool.run(self.ctx, inp)
        except NotApproved as e:   # defence in depth: should be unreachable
            return result(f"blocked: {e}", True)
        except (OSError, ValueError, TypeError) as e:
            return result(f"{name} failed: {e}", True)
        if out.external:
            turn.conv.tainted = True
        return result(out.content, out.is_error)

    async def _consequential(self, turn: Turn, tool, inp: dict):
        cid = turn.conv.id
        command, detail = tool.describe(self.ctx, inp)
        rid = uuid.uuid4().hex
        detail = dict(detail, tool=tool.name, afterExternalContent=turn.conv.tainted)
        fut = asyncio.get_running_loop().create_future()
        self.pending[rid] = (cid, fut)
        self.sink.tool_request(cid, rid, tool.name, command, json.dumps(detail))
        try:
            approved = await asyncio.wait_for(asyncio.shield(fut), timeout=self.confirm_timeout)
        except asyncio.TimeoutError:
            approved = False
        finally:
            self.pending.pop(rid, None)
        if not approved:
            self.sink.notice(cid, "declined", f"Didn't run: {command}", "")
            return tools.Outcome("The user chose Don't Allow, so nothing ran. Don't retry or work around it; "
                                 "ask what they'd like instead.", is_error=True)
        # The input that runs is the same object describe() rendered above.
        self.guard.grant(rid)
        out = await tool.run(self.ctx, inp, rid)
        short = command if len(command) <= 60 else command[:57] + "…"
        self.sink.notice(cid, "action" if not out.is_error else "declined",
                         ("Done: " if not out.is_error else "Failed: ") + short, "")
        return out

    def _action_notice(self, cid: str, out):
        undo_id = ""
        if out.undo is not None:
            undo_id = uuid.uuid4().hex[:12]
            self.undos[undo_id] = (cid, out.undo)
            while len(self.undos) > UNDO_KEEP:
                self.undos.pop(next(iter(self.undos)))
        self.sink.notice(cid, "action", out.notice or out.content, undo_id)


def _status_text(name: str, inp: dict) -> str:
    return {"search_files": f"Searching files for “{inp.get('query', '')}”",
            "read_file": f"Reading {inp.get('path', '')}",
            "list_apps": "Looking at your apps",
            "system_status": "Checking system status",
            "read_clipboard": "Reading the clipboard"}.get(name, name)
