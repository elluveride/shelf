"""D-Bus service org.shelf.Agent1 on the session bus (dbus-next, asyncio).

    busctl --user call org.shelf.Agent1 /org/shelf/Agent1 org.shelf.Agent1 Ask ss "" "what's on my calendar?"

Methods
    Ask(s conversation_id, s text) -> s conversation_id     "" starts a new conversation; returns at once, the
                                                            answer arrives as signals
    Confirm(s request_id, b approved) -> b                  answer a ToolRequest (the confirmation sheet)
    Cancel(s conversation_id) -> b
    Undo(s undo_id) -> b                                    undo a reversible action (Notice with an undo_id)
    UseCard(s conversation_id, s card_id, s action) -> b    a click on a card: on | off, done:<id> | open:<id>, front:<window>,
                                                            open:<path>; only what that card lists. Answers with Card
    AskWithFiles(s conversation_id, s text, as paths) -> s   Finder's Ask Jarvis: the files' contents go along as
                                                            data and mark the conversation as holding outside content
    AskSpoken(s conversation_id, s text) -> s               like Ask; the answer is also spoken (TTS) if available
    AskWithScreen(s conversation_id, s text, s window_json, ay picture) -> s    like Ask, with the front window {app, appId,
                                                            title, pid} and its PNG/JPEG (screen.py); without the setting
                                                            the window is ignored. Notice kind "screen" says what was used
    Rewrite(s mode, s text) -> s conversation_id            Write with Jarvis (rewrite|proofread|summarize|friendly|
                                                            professional|concise); the result streams as Delta
    ListConversations() -> s                                JSON [{id, title, kind, updated, pinned, tainted, snippet, busy}]
    SearchConversations(s query) -> s                       same shape, filtered (title + transcript text)
    GetConversation(s id) -> s                              JSON {id, title, ..., transcript: [...]} ("" if unknown)
    PinConversation(s id, b pinned) -> b / RenameConversation(s id, s title) -> b / DeleteConversation(s id) -> b
    ListMemories() -> s / DeleteMemory(x id) -> b           memory store (Settings reads the SQLite file directly)
    GetEvent(s key) -> s / DeleteEvent(s key) -> b           an event of the local calendar for the Jarvis app's page, JSON {id, key,
                                                            title, when, place, notes, alert, alerts: [{value, text}]} ("" if it is gone);
                                                            keys: events.py, upcoming.json
                                                            one date of a repeating event is "7@2026-12-30", "7" are all of them
    PreviewCalendar(as paths) -> s                          what is in these .ics files, JSON {token, file, new, changed, same, events:
                                                            [{title, when, place, repeats, alert, state}], more, notes} or {error}
    AddCalendar(s token) -> s                               add exactly what that showed: JSON {new, changed, same} or {error}
    UndoCalendar(s token) -> s                              take that back, for the last file only: JSON {removed, restored, kept: [title],
                                                            more} or {error}; what was changed since is kept, the first three by name
    SetEventAlert(x id, i minutes) -> b                     one of that event's `alerts`, -1 = none
    GetMcpStatus() -> s / ReloadMcp() -> s                  JSON [{name, transport, readOnly, enabled, state, error, tools}]
    GetVoiceStatus() -> s                                   JSON {available, stt, tts, recorder, hint, ttsHint, speaks}
    StartListening(s conversation_id) -> b / StopListening(b submit) -> b    push-to-talk
    StopListeningWithScreen(s window_json, ay picture) -> b  submit, with the front window as in AskWithScreen
    GetUsage() -> s                                         JSON {month, requests, *_tokens, cost_usd, cap_usd, over_cap}
    GetStatus() -> s                                        JSON {enabled, has_key, model, over_cap, cap_usd, spent_usd,
                                                            auth_mode (apiKey|claude|local), auth_setting (auto|claude|apiKey|local),
                                                            ready, claude {installed, path, loggedIn, authMethod,
                                                            email, plan, version, error}}
    GetLocalStatus() -> s                                   what Ollama has (ollama.look, engine.local_status): JSON {state (ready|noModels|
                                                            notRunning|notInstalled|error), message, models, cloud, model, chosen}
    GiveLocalRoom(s model) -> s                             a copy of the model with a larger context window: JSON {model} or {error}
    GetUsage() in Claude account mode adds included=true: plan turns are recorded with tokens at $0
Signals
    Delta(s conversation_id, s text)
    ToolRequest(s conversation_id, s request_id, s tool, s command, s detail_json)
    Notice(s conversation_id, s kind, s text, s undo_id)
    Card(s conversation_id, s item_json)                    {type: "card", id, kind: weather|windows|reminders|events|notes|files|setting, data};
                                                            the same id again = it changed
    Done(s conversation_id, s info_json)
    Error(s conversation_id, s message)
    ConversationStarted(s conversation_id, s origin)        a conversation began outside this client (voice, Finder)
    VoiceState(s state, s text)                             listening | transcribing | idle | unavailable | error
    Transcript(s conversation_id, s text)                   what speech-to-text heard (then the answer streams)
"""
import asyncio
import json
import sys

# dbus_next also loads GLib's half of itself where PyGObject is installed: 5 MB nobody here uses. It does without if gi is missing.
_gi = sys.modules.get("gi", ...)
sys.modules["gi"] = None
try:
    from dbus_next import BusType, RequestNameReply  # noqa: E402
    from dbus_next.aio import MessageBus  # noqa: E402
    from dbus_next.service import ServiceInterface, method, signal  # noqa: E402
finally:   # also when dbus_next is missing or broken
    if _gi is ...:
        del sys.modules["gi"]
    else:
        sys.modules["gi"] = _gi

from . import DBUS_INTERFACE, DBUS_NAME, DBUS_PATH  # noqa: E402
from .screen import Window  # noqa: E402


def parse_window(info: str, picture: bytes) -> Window | None:
    try:
        d = json.loads(info)
    except ValueError:
        return None
    return Window.parse(d, picture) if isinstance(d, dict) else None


class AgentInterface(ServiceInterface):
    def __init__(self):
        super().__init__(DBUS_INTERFACE)
        self.engine = None
        self._status: dict = {}

    # -- sink (engine -> signals)
    def delta(self, cid, text):
        self.Delta(cid, text)

    def tool_request(self, cid, rid, tool, command, detail):
        self.ToolRequest(cid, rid, tool, command, detail)

    def notice(self, cid, kind, text, undo_id):
        self.Notice(cid, kind, text, undo_id)

    def card(self, cid, item):
        self.Card(cid, item)

    def done(self, cid, info):
        self.Done(cid, info)

    def error(self, cid, message):
        self.Error(cid, message)

    def voice_state(self, state, text):
        self.VoiceState(state, text)

    def transcript(self, cid, text):
        self.Transcript(cid, text)

    # -- methods
    @method()
    def Ask(self, conversation_id: "s", text: "s") -> "s":  # noqa: F821 - dbus-next signature annotations
        return self.engine.start_ask(conversation_id, text)

    @method()
    def Confirm(self, request_id: "s", approved: "b") -> "b":  # noqa: F821
        return self.engine.confirm(request_id, approved)

    @method()
    def Cancel(self, conversation_id: "s") -> "b":  # noqa: F821
        return self.engine.cancel(conversation_id)

    @method()
    def Undo(self, undo_id: "s") -> "b":  # noqa: F821
        if undo_id not in self.engine.undos:
            return False
        asyncio.ensure_future(self.engine.undo(undo_id))
        return True

    @method()
    async def UseCard(self, conversation_id: "s", card_id: "s", action: "s") -> "b":  # noqa: F821
        return await self.engine.use_card(conversation_id, card_id, action)

    @method()
    def AskWithFiles(self, conversation_id: "s", text: "s", paths: "as") -> "s":  # noqa: F821
        cid = self.engine.start_ask(conversation_id, text, files=list(paths))
        self.ConversationStarted(cid, "files")
        return cid

    @method()
    def AskSpoken(self, conversation_id: "s", text: "s") -> "s":  # noqa: F821
        return self.engine.start_ask(conversation_id, text, speak=True)

    @method()
    def AskWithScreen(self, conversation_id: "s", text: "s", window: "s", picture: "ay") -> "s":  # noqa: F821
        return self.engine.start_ask(conversation_id, text, window=parse_window(window, picture))

    @method()
    def Rewrite(self, mode: "s", text: "s") -> "s":  # noqa: F821
        return self.engine.start_rewrite(mode, text)

    @method()
    def ListConversations(self) -> "s":  # noqa: F821
        return json.dumps(self.engine.list_conversations())

    @method()
    def SearchConversations(self, query: "s") -> "s":  # noqa: F821
        return json.dumps(self.engine.list_conversations(query))

    @method()
    def GetConversation(self, conversation_id: "s") -> "s":  # noqa: F821
        c = self.engine.get_conversation(conversation_id)
        return json.dumps(c) if c else ""

    @method()
    def PinConversation(self, conversation_id: "s", pinned: "b") -> "b":  # noqa: F821
        return self.engine.pin_conversation(conversation_id, pinned)

    @method()
    def RenameConversation(self, conversation_id: "s", title: "s") -> "b":  # noqa: F821
        return self.engine.rename_conversation(conversation_id, title)

    @method()
    def DeleteConversation(self, conversation_id: "s") -> "b":  # noqa: F821
        return self.engine.delete_conversation(conversation_id)

    @method()
    def ListMemories(self) -> "s":  # noqa: F821
        return json.dumps(self.engine.list_memories())

    @method()
    def DeleteMemory(self, memory_id: "x") -> "b":  # noqa: F821
        return self.engine.delete_memory(memory_id)

    @method()
    def GetEvent(self, key: "s") -> "s":  # noqa: F821
        e = self.engine.show_event(key)
        return json.dumps(e) if e else ""

    @method()
    def SetEventAlert(self, event_id: "x", minutes: "i") -> "b":  # noqa: F821
        return self.engine.set_event_alert(event_id, minutes)

    @method()
    async def PreviewCalendar(self, paths: "as") -> "s":  # noqa: F821
        return json.dumps(await self.engine.preview_calendar(list(paths)))

    @method()
    def AddCalendar(self, token: "s") -> "s":  # noqa: F821
        return json.dumps(self.engine.add_calendar(token))

    @method()
    def UndoCalendar(self, token: "s") -> "s":  # noqa: F821
        return json.dumps(self.engine.undo_calendar(token))

    @method()
    def DeleteEvent(self, key: "s") -> "b":  # noqa: F821
        return self.engine.delete_event(key)

    @method()
    async def GetMcpStatus(self) -> "s":  # noqa: F821
        return json.dumps(await self.engine.mcp_status())

    @method()
    async def ReloadMcp(self) -> "s":  # noqa: F821
        return json.dumps(await self.engine.reload_mcp())

    @method()
    async def GetLocalStatus(self) -> "s":  # noqa: F821
        return json.dumps(await self.engine.local_status())

    @method()
    async def GiveLocalRoom(self, model: "s") -> "s":  # noqa: F821
        return json.dumps(await self.engine.give_local_room(model))

    @method()
    def GetVoiceStatus(self) -> "s":  # noqa: F821
        return json.dumps(self.engine.voice_status())

    @method()
    async def StartListening(self, conversation_id: "s") -> "b":  # noqa: F821
        return await self.engine.start_listening(conversation_id)

    @method()
    def StopListening(self, submit: "b") -> "b":  # noqa: F821
        return self._stop_listening(submit)

    @method()
    def StopListeningWithScreen(self, window: "s", picture: "ay") -> "b":  # noqa: F821
        return self._stop_listening(True, parse_window(window, picture))

    def _stop_listening(self, submit, window=None) -> bool:
        if self.engine.recorder is None:
            return False

        async def stop():
            cid = await self.engine.stop_listening(submit, window)
            if cid:
                self.ConversationStarted(cid, "voice")
        asyncio.ensure_future(stop())
        return True

    @method()
    def GetUsage(self) -> "s":  # noqa: F821
        return json.dumps(self.engine.usage())

    @method()
    def GetStatus(self) -> "s":  # noqa: F821
        # the key lookup is async (secret-tool); answer with the last result and refresh in the background
        asyncio.ensure_future(self._refresh_status())
        s = dict(self._status) if self._status else {"enabled": self.engine.load_settings().enabled,
                                                      "model": self.engine.model}
        s.update(over_cap=self.engine.usage()["over_cap"])
        return json.dumps(s)

    async def _refresh_status(self):
        self._status = await self.engine.status()

    # -- signals
    @signal()
    def Delta(self, conversation_id, text) -> "ss":  # noqa: F821
        return [conversation_id, text]

    @signal()
    def ToolRequest(self, conversation_id, request_id, tool, command, detail) -> "sssss":  # noqa: F821
        return [conversation_id, request_id, tool, command, detail]

    @signal()
    def Notice(self, conversation_id, kind, text, undo_id) -> "ssss":  # noqa: F821
        return [conversation_id, kind, text, undo_id]

    @signal()
    def Card(self, conversation_id, item) -> "ss":  # noqa: F821
        return [conversation_id, item]

    @signal()
    def Done(self, conversation_id, info) -> "ss":  # noqa: F821
        return [conversation_id, info]

    @signal()
    def Error(self, conversation_id, message) -> "ss":  # noqa: F821
        return [conversation_id, message]

    @signal()
    def ConversationStarted(self, conversation_id, origin) -> "ss":  # noqa: F821
        return [conversation_id, origin]

    @signal()
    def VoiceState(self, state, text) -> "ss":  # noqa: F821
        return [state, text]

    @signal()
    def Transcript(self, conversation_id, text) -> "ss":  # noqa: F821
        return [conversation_id, text]


async def serve(make_engine) -> int:
    """make_engine(sink) -> Engine. Returns when the bus connection drops."""
    bus = await MessageBus(bus_type=BusType.SESSION).connect()
    iface = AgentInterface()
    iface.engine = make_engine(iface)
    bus.export(DBUS_PATH, iface)
    reply = await bus.request_name(DBUS_NAME)
    if reply not in (RequestNameReply.PRIMARY_OWNER, RequestNameReply.ALREADY_OWNER):
        print(f"shelf-agent: {DBUS_NAME} is already owned by another process", flush=True)
        return 1
    print(f"shelf-agent: serving {DBUS_NAME} at {DBUS_PATH}", flush=True)
    asyncio.ensure_future(iface._refresh_status())
    iface.engine.reminders.start()
    iface.engine.calendar.start()
    if iface.engine.load_settings().screenAwareness:
        asyncio.ensure_future(iface.engine.screen.prepare())
    try:
        await bus.wait_for_disconnect()
    finally:
        for cid in list(iface.engine.turns):   # SIGTERM: stop answers cleanly (pending sheets count as Don't Allow)
            iface.engine.cancel(cid)
        if iface.engine.recorder is not None:
            await iface.engine.stop_listening(False)
        await iface.engine.mcp.close()
        await iface.engine.bridge.close()
    return 0
