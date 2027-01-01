"""One question or rewrite on a local model (ollama.py): the tool loop of engine.py with what small models need on top.

The tiers, the sheet and the guard are engine._run_tool's own, the same as for Claude. Added here, and only ever stricter:
  * a tool that wasn't offered, or input that doesn't fit the tool's schema, never gets as far as a sheet;
  * the same call again after Don't Allow is refused without asking a second time;
  * three wrong calls, three times the same call, three refusals or MAX_ROUNDS rounds end the turn;
  * an answer that repeats itself, a silent model and a turn beyond TURN_LIMIT end in words;
  * a call the model wrote into its text doesn't run.
The context window decides what goes along: tools by PRIORITY, then as much of the conversation as fits, newest first.
"""
import asyncio
import json
import re
import time
import uuid
from datetime import datetime

from . import ollama, resident_router, tools
from .api import ApiError
from .ollama import LocalError

MAX_ROUNDS = 12
MAX_CALLS = 8              # in one message
TURN_LIMIT = 900.0         # seconds the model may work on one question, confirmation sheets not counted
QUIET = 6.0                # seconds without a word before the card says why
PICTURE_TOKENS = 1200
SAME = STRIKES = 3

# When there isn't room for all: what is asked for most, and what can be done in few words, first.
PRIORITY = ["open_app", "change_setting", "search_files", "read_file", "open_file", "set_timer", "system_status", "add_reminder",
            "list_reminders", "run_shell_command", "open_url", "take_screenshot", "list_events", "get_weather", "write_file", "remember",
            "add_event", "list_apps", "read_clipboard", "delete_file", "move_file", "add_note", "list_notes", "read_note", "list_windows",
            "arrange_window", "close_window", "complete_reminder", "delete_reminder", "delete_event", "append_note", "delete_note",
            "forget_memory", "set_event_alert"]

ABILITY = {"open_app": "opening apps", "change_setting": "changing settings", "search_files": "finding files", "read_file": "reading files",
           "open_file": "opening files", "set_timer": "timers", "system_status": "system status", "add_reminder": "adding reminders",
           "list_reminders": "listing reminders", "run_shell_command": "commands", "open_url": "opening websites", "take_screenshot": "screenshots",
           "list_events": "reading the calendar", "get_weather": "weather", "write_file": "writing files", "remember": "remembering things",
           "add_event": "adding events", "list_apps": "listing apps", "read_clipboard": "the clipboard", "delete_file": "deleting files",
           "move_file": "moving files", "add_note": "writing notes", "list_notes": "listing notes", "read_note": "reading notes",
           "list_windows": "listing windows", "arrange_window": "arranging windows", "close_window": "closing windows",
           "complete_reminder": "finishing reminders", "delete_reminder": "deleting reminders", "delete_event": "deleting events",
           "append_note": "adding to notes", "delete_note": "deleting notes", "forget_memory": "forgetting things", "set_event_alert": "event alerts"}

LOCAL_NOTE = "You run on this computer, without the internet: you can't search the web. Keep answers short."
NO_TOOLS_NOTE = "You have no tools here: you can't open, change or look up anything on this computer. Say so when asked to."


# ---------------------------------------------------------------- what fits
def tokens(text: str) -> int:
    """A careful guess: the tokenizer is the model's own."""
    plain = sum(c < "\x80" for c in text)
    return int(plain / 3.3 + (len(text) - plain) * 0.9) + 1


def _size(messages: list) -> int:
    n = 0
    for m in messages:
        for b in m["content"]:
            n += PICTURE_TOKENS if b["type"] == "image" else tokens(b["text"] if b["type"] == "text" else json.dumps(b, ensure_ascii=False))
        n += 8
    return n


def reserve(window: int) -> int:
    """Kept free for the answer."""
    return min(1024, window // 4)


def pick_tools(defs: list[dict], system: str, window: int) -> tuple[list[dict], list[str]]:
    """(the tools that go along, the names left out): a quarter of the window stays for the question and its results."""
    left = window - reserve(window) - tokens(system) - window // 4
    rank = {n: i for i, n in enumerate(PRIORITY)}
    kept = set()
    for d in sorted(defs, key=lambda d: rank.get(d["name"], len(rank))):
        n = tokens(json.dumps(d)) + 6
        if n > left:
            break        # not a smaller one from further down: the list stays the same from one question to the next
        left -= n
        kept.add(d["name"])
    return [d for d in defs if d["name"] in kept], [d["name"] for d in defs if d["name"] not in kept]


def abilities(names: list[str]) -> list[str]:
    out = []
    for n in names:
        text = ABILITY.get(n) or f"“{n.split('__')[1]}”" if n.startswith("mcp__") or n in ABILITY else n
        if text not in out:
            out.append(text)
    return out


def _clip(text: str, chars: int) -> str:
    return text if len(text) <= chars else text[:max(0, chars)] + "\n[cut here: the rest doesn't fit]"


def for_ollama(messages: list, pictures: bool) -> list:
    """The conversation in the blocks Ollama reads: one text per message, no blocks of Anthropic's servers, no empty tool calls."""
    out = []
    for m in messages:
        texts, rest = [], []
        for b in [{"type": "text", "text": m["content"]}] if isinstance(m["content"], str) else m["content"]:
            kind = b.get("type")
            if kind == "text":
                texts.append(b.get("text", ""))
            elif kind == "image":
                if pictures:
                    rest.append({"type": "image", "source": b["source"]})
                else:
                    texts.append("[a picture was attached here; you can't see pictures, so say that you haven't seen it]")
            elif kind == "tool_use" and b.get("id") and b.get("name"):
                inp = b.get("input")
                rest.append({"type": "tool_use", "id": b["id"], "name": b["name"], "input": inp if isinstance(inp, dict) and "_unparsed" not in inp else {}})
            elif kind == "tool_result":
                c = b.get("content", "")
                rest.append({"type": "tool_result", "tool_use_id": b.get("tool_use_id", ""), "content": c if isinstance(c, str) else json.dumps(c),
                             **({"is_error": True} if b.get("is_error") else {})})
        text = "\n\n".join(t for t in texts if t.strip())
        if text or rest:
            out.append({"role": m["role"], "content": ([{"type": "text", "text": text}] if text else []) + rest})
    return out


def fit(messages: list, room: int) -> tuple[list, bool]:
    """(the newest part that fits, was something left out). Cuts only where a question begins; then shortens tool results. Too long
    even so: None."""
    starts = [i for i, m in enumerate(messages) if m["role"] == "user" and not any(b["type"] == "tool_result" for b in m["content"])] or [0]
    for i in ([0] if starts[0] else []) + starts:
        if _size(messages[i:]) <= room:
            return messages[i:], i > 0
    last = json.loads(json.dumps(messages[starts[-1]:]))
    results = [b for m in last for b in m["content"] if b["type"] == "tool_result"]
    for b in results:
        b["content"] = _clip(b["content"], 400)
        if _size(last) <= room:
            return last, True
    return None, True


# ---------------------------------------------------------------- what a small model gets wrong
_TYPES = {"string": str, "integer": int, "number": (int, float), "boolean": bool, "array": list, "object": dict}


def check_input(schema: dict, inp) -> tuple[dict, str]:
    """(the input, what is wrong with it). Numbers and switches written as text are taken as what they say; the sheet shows what runs."""
    if not isinstance(inp, dict) or "_unparsed" in inp:
        return {}, "the input wasn't valid JSON"
    inp = dict(inp)
    props = schema.get("properties") or {}
    for k in schema.get("required") or []:
        if inp.get(k) is None or inp[k] == "" and (props.get(k) or {}).get("type") == "string" and k != "content":
            return inp, f"`{k}` is missing"
    for k, v in list(inp.items()):
        p = props.get(k)
        kind = p.get("type") if isinstance(p, dict) else None
        if v is None:
            del inp[k]
            continue
        if not isinstance(kind, str) or kind not in _TYPES:
            continue
        if isinstance(v, str) and kind == "integer" and re.fullmatch(r"\s*-?\d{1,12}\s*", v):
            v = int(v)
        elif isinstance(v, float) and kind == "integer" and v.is_integer():
            v = int(v)
        elif isinstance(v, str) and kind == "boolean" and v.strip().lower() in ("true", "false"):
            v = v.strip().lower() == "true"
        elif isinstance(v, (int, float)) and not isinstance(v, bool) and kind == "string":
            v = str(v)
        if not isinstance(v, _TYPES[kind]) or isinstance(v, bool) and kind != "boolean":
            return inp, f"`{k}` has to be {'an' if kind[0] in 'aeiou' else 'a'} {kind}"
        if p.get("enum") and v not in p["enum"]:
            return inp, f"`{k}` has to be one of {', '.join(map(str, p['enum']))}"
        inp[k] = v
    return inp, ""


def wrote_a_call(text: str, names) -> bool:
    """A tool call as text: <tool_call>…, or JSON that names one of the tools."""
    if re.search(r"<\|?/?tool_call\|?>|<function[=>]|\[TOOL_CALLS\]", text):
        return True
    m = re.search(r'\{\s*"(?:name|tool|function|tool_name)"\s*:\s*"([\w-]+)"', text)
    return bool(m) and m[1] in names


class Watch:
    """Sees every piece of the answer: ends one that goes round in circles, and says why nothing comes yet."""

    def __init__(self, model: str, on_quiet=None, on_think=None):
        self.model, self.on_think = model, on_think
        self.tail = ""
        self.new = 0
        self.timer = asyncio.get_running_loop().call_later(QUIET, on_quiet) if on_quiet else None

    def stop(self):
        if self.timer:
            self.timer.cancel()

    def __call__(self, event: dict):
        self.stop()
        d = event.get("delta") if isinstance(event.get("delta"), dict) else {}
        if d.get("thinking") and self.on_think:
            self.on_think, tell = None, self.on_think
            tell()
        t = d.get("text") or d.get("thinking") or d.get("partial_json") or ""
        self.tail = (self.tail + str(t))[-1200:]
        self.new += len(str(t))
        if self.new >= 100 and len(self.tail) >= 1200:
            self.new = 0
            # the last 1200 characters are one piece of at most 200, over and over
            if any(self.tail[p:] == self.tail[:-p] for p in range(1, 201)):
                raise LocalError("loop", f"“{self.model}” kept repeating itself, so Jarvis stopped it. Ask in other words, or choose another model in Settings > Jarvis.")


class Clock:
    """The model's own working time in one turn."""

    def __init__(self, model: str):
        self.model, self.left = model, TURN_LIMIT

    async def run(self, coro):
        t = time.monotonic()
        try:
            async with asyncio.timeout(self.left):
                return await coro
        except TimeoutError:
            raise LocalError("slow", f"“{self.model}” worked on this for {round(TURN_LIMIT / 60)} minutes without finishing. It is too slow on this computer. "
                                     "Choose a smaller model in Settings > Jarvis.") from None
        finally:
            self.left = max(0.05, self.left - (time.monotonic() - t))


async def _ask(engine, turn, m, url: str, body: dict, clock: Clock, on_text, on_quiet, on_think=None, admission=None):
    if admission is not None:
        await admission.check()  # last check before the existing local transport
        budget = admission.decision.thinking_budget
        if budget is not None:
            budget = min(budget, body["max_tokens"] - 1)
            if budget < 1024:
                raise LocalError("adaptive", "Not enough context for the verified reasoning mode.")
            body["thinking"] = {"type": "enabled", "budget_tokens": budget}
    elif m.thinking:      # minutes on a processor, so off where the model can do without
        body["thinking"] = {"type": "disabled"} if m.thinking == "off" else {"type": "enabled", "budget_tokens": 1024}
    watch = Watch(m.name, on_quiet, on_think)
    try:
        client = engine.local_client.at(url)
        if admission is not None:
            client.retries = 0  # no repeated generation with stale admission
        msg = await clock.run(client.stream("", {"model": m.send_as, **body}, on_text=on_text,
                                                                 cancel_event=turn.cancel_event, watch=watch))
    except ApiError as e:
        raise ollama.explain(e, m.name) from None
    except (KeyError, IndexError, TypeError, AttributeError, ValueError):
        raise LocalError("strange", "Ollama sent an answer Jarvis can't read. Update Ollama, then try again.") from None
    finally:
        watch.stop()
    engine.ledger.record(m.name, msg.usage, turn.conv.id, billing="local")
    return msg


def system_text(engine, settings, m) -> str:
    parts = [settings.system_prompt(), LOCAL_NOTE]
    if not m.tools:
        parts.append(NO_TOOLS_NOTE)
    if settings.memory:
        parts.append(engine.memory.prompt_block())
    return "\n\n".join(p.strip() for p in parts if p)


def offered(engine, settings, m, *, adaptive=False, allow_tools=True) -> tuple[list[dict], list[str]]:
    """(tools for this model, names of the ones left out for lack of room). Never Anthropic's web search."""
    if not m.tools or not allow_tools:
        return [], []
    defs = tools.definitions(False, [] if adaptive else [t.definition() for t in engine.mcp.tools()], memory=settings.memory)
    if adaptive:
        defs = [d for d in defs if d["name"] not in resident_router.BLOCKED_TOOLS]
    defs = [{k: d[k] for k in ("name", "description", "input_schema")} for d in defs]
    return pick_tools(defs, system_text(engine, settings, m), m.window or min(ollama.STANDARD_WINDOW, m.limit or ollama.STANDARD_WINDOW))


async def chat(engine, turn, settings, *, admission=None):
    conv, cid, url, name = turn.conv, turn.conv.id, settings.localUrl, settings.localModel
    status = lambda text: engine.sink.notice(cid, "status", text, "")  # noqa: E731
    if admission is not None:
        name = admission.decision.model
        clock = Clock(name)
        m = await clock.run(admission.check())   # never prepare a model or change residency
    else:
        clock = Clock(name)
        m = await clock.run(ollama.prepare(url, name, on_load=lambda: status(f"Starting “{name}”")))
    system = system_text(engine, settings, m)
    allow_tools = admission is None or "tools" in admission.decision.required
    if not allow_tools and m.tools:
        system += "\n\n" + NO_TOOLS_NOTE
    defs, _ = offered(engine, settings, m, adaptive=admission is not None, allow_tools=allow_tools)
    if admission is not None and allow_tools and not defs:
        raise LocalError("adaptive", "The chosen resident model has no room for required tools.")
    schemas = {d["name"]: d["input_schema"] for d in defs}
    if admission is not None:
        turn.adaptive_offered = frozenset(schemas)  # independently enforce at Engine dispatch
    fixed = tokens(system) + sum(tokens(json.dumps(d)) + 6 for d in defs)
    room = m.window - reserve(m.window) - fixed
    now = datetime.now().astimezone()
    # in the question and not in the system prompt: what comes before it stays the same, and Ollama needn't read the tools again
    clock_line = {"type": "text", "text": f"[Now: {now:%A %d %B %Y, %H:%M %Z}. Home: {engine.executor.home}]"}
    asked = conv.messages[-1]
    if not m.pictures and any(b.get("type") == "image" for b in asked["content"]):
        status(f"“{m.name}” can't see pictures, so it only gets the text")
    said = {"any": False, "round": False}
    told_cut, wrong, refused, seen, denied = False, 0, 0, {}, set()

    def on_text(t):
        if not said["round"] and said["any"] and t:
            t = "\n\n" + t.lstrip()
        if t:
            said["round"] = said["any"] = True
            engine.sink.delta(cid, t)

    for _ in range(MAX_ROUNDS):
        said["round"] = False
        sent, cut = fit(for_ollama([dict(x, content=[clock_line, *x["content"]]) if x is asked else x for x in conv.messages], m.pictures), room)
        if sent is None or (admission is not None and cut):
            raise ollama.too_long(m.name, m.window)
        if cut and not told_cut:
            told_cut = True
            status(f"“{m.name}” only has room for the latest part of this conversation")
        body = {"max_tokens": max(256, min(settings.maxTokens, m.window - fixed - _size(sent))), "system": system, "messages": sent}
        if defs:
            body["tools"] = defs
        msg = await _ask(engine, turn, m, url, body, clock, on_text, lambda: status(f"“{m.name}” is reading. On this computer the first word can take a while"),
                         lambda: status(f"“{m.name}” is thinking"), admission=admission)
        text = "".join(b.get("text", "") for b in msg.content if b.get("type") == "text")
        uses = [b for b in msg.content if b.get("type") == "tool_use"]
        for b in uses:
            b["id"] = b.get("id") or "call_" + uuid.uuid4().hex[:12]
            b["name"] = str(b.get("name") or "unnamed")
        full = msg.stop_reason in ("max_tokens", "model_context_window_exceeded")
        if not uses or full:      # a call cut off in the middle doesn't run
            if not uses and wrote_a_call(text, schemas):
                raise LocalError("textCall", f"“{m.name}” tried to do something but only wrote it down, so nothing ran. Ask again, or choose another model in Settings > Jarvis.")
            if not text.strip() and not full:
                raise LocalError("empty", f"“{m.name}” gave an empty answer. Ask again, or choose another model in Settings > Jarvis.")
            conv.add_assistant([b for b in msg.content if b.get("type") == "text" and b.get("text")])
            if full:
                on_text(f"\n\n[“{m.name}” ran out of room here, so the answer isn't complete.]")
            engine.sink.done(cid, json.dumps({"stop_reason": msg.stop_reason, "cost_usd": 0, "billing": "local", "included": True}))
            return
        conv.add_assistant([b for b in msg.content if b.get("type") in ("text", "tool_use")])
        results = []
        for i, b in enumerate(uses):
            error = lambda why: {"type": "tool_result", "tool_use_id": b["id"], "content": why, "is_error": True}  # noqa: E731, B023
            if i >= MAX_CALLS:
                results.append(error(f"too many calls at once; at most {MAX_CALLS}"))
                continue
            if b["name"] not in schemas:
                wrong += 1
                results.append(error(f"unknown tool {b['name']!r}"))
                continue
            b["input"], why = check_input(schemas[b["name"]], b.get("input"))
            if why:
                wrong += 1
                results.append(error(f"{b['name']} didn't run: {why}"))
                continue
            key = json.dumps([b["name"], b["input"]], sort_keys=True)
            seen[key] = seen.get(key, 0) + 1
            if key in denied:
                refused += 1
                results.append(error("The user already chose Don't Allow for exactly this. Don't ask for it again."))
                continue
            if seen[key] >= SAME or refused >= STRIKES:
                results.append(error("this was done already" if refused < STRIKES else "the user refused; nothing more runs"))
                continue
            before = len([x for x in conv.transcript if x.get("state") == "denied"])
            r = await engine._run_tool(turn, b)
            if len([x for x in conv.transcript if x.get("state") == "denied"]) > before:
                denied.add(key)
                refused += 1
            if isinstance(r["content"], str):
                r["content"] = _clip(r["content"], max(800, (room - _size(for_ollama(conv.messages[-2:], m.pictures))) * 2))
            results.append(r)
        conv.add_user(results)
        if wrong >= STRIKES:
            raise LocalError("calls", f"“{m.name}” didn't manage to use Jarvis' tools. Ask in other words, or choose another model in Settings > Jarvis.")
        if refused >= STRIKES:
            raise LocalError("refused", f"You chose Don't Allow and “{m.name}” kept asking, so Jarvis stopped it.")
        if max(seen.values(), default=0) >= SAME:
            raise LocalError("loop", f"“{m.name}” kept doing the same thing, so Jarvis stopped it. Ask in other words, or choose another model in Settings > Jarvis.")
    raise LocalError("loop", "Jarvis stopped after too many steps. Try breaking the request up.")


async def rewrite(engine, turn, settings, mode: str, system: str, user: list, length: int, limit: int):
    """Write with Jarvis. The result may replace the text, so half a result is a failure and never an answer."""
    cid, url, name = turn.conv.id, settings.localUrl, settings.localModel
    clock = Clock(name)
    m = await clock.run(ollama.prepare(url, name))
    sent = for_ollama([{"role": "user", "content": user}], False)
    used = tokens(system) + _size(sent)
    answer = 400 if mode == "summarize" else int(_size(sent) * 1.2) + 100
    if length > limit or used + answer > m.window:
        raise ollama.too_long(m.name, m.window)
    msg = await _ask(engine, turn, m, url, {"max_tokens": m.window - used, "system": system, "messages": sent}, clock,
                     lambda t: t and engine.sink.delta(cid, t), None)
    text = "".join(b.get("text", "") for b in msg.content if b.get("type") == "text")
    if msg.stop_reason in ("max_tokens", "model_context_window_exceeded") or not text.strip():
        raise LocalError("cut", f"“{m.name}” didn't finish the text, so your text stays as it is. Try a shorter piece.")
    turn.conv.add_assistant([{"type": "text", "text": text}])
    engine.sink.done(cid, json.dumps({"rewrite": mode, "stop_reason": msg.stop_reason, "cost_usd": 0, "billing": "local", "included": True}))
