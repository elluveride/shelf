"""D-Bus service org.shelf.Agent1 on the session bus (dbus-next, asyncio).

    busctl --user call org.shelf.Agent1 /org/shelf/Agent1 org.shelf.Agent1 Ask ss "" "what's on my calendar?"

Methods
    Ask(s conversation_id, s text) -> s conversation_id     "" starts a new conversation; returns at once, the
                                                            answer arrives as signals
    Confirm(s request_id, b approved) -> b                  answer a ToolRequest (the confirmation sheet)
    Cancel(s conversation_id) -> b
    Undo(s undo_id) -> b                                    undo a reversible action (Notice with an undo_id)
    ListConversations() -> s                                JSON [{id, title, updated, busy}]
    GetUsage() -> s                                         JSON {month, requests, *_tokens, cost_usd, cap_usd, over_cap}
    GetStatus() -> s                                        JSON {enabled, has_key, model, over_cap, cap_usd, spent_usd}
Signals
    Delta(s conversation_id, s text)
    ToolRequest(s conversation_id, s request_id, s tool, s command, s detail_json)
    Notice(s conversation_id, s kind, s text, s undo_id)
    Done(s conversation_id, s info_json)
    Error(s conversation_id, s message)
"""
import asyncio
import json

from dbus_next import BusType, RequestNameReply
from dbus_next.aio import MessageBus
from dbus_next.service import ServiceInterface, method, signal

from . import DBUS_INTERFACE, DBUS_NAME, DBUS_PATH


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

    def done(self, cid, info):
        self.Done(cid, info)

    def error(self, cid, message):
        self.Error(cid, message)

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
    def ListConversations(self) -> "s":  # noqa: F821
        return json.dumps(self.engine.list_conversations())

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
    def Done(self, conversation_id, info) -> "ss":  # noqa: F821
        return [conversation_id, info]

    @signal()
    def Error(self, conversation_id, message) -> "ss":  # noqa: F821
        return [conversation_id, message]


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
    try:
        await bus.wait_for_disconnect()
    finally:
        for cid in list(iface.engine.turns):   # SIGTERM: stop answers cleanly (pending sheets count as Don't Allow)
            iface.engine.cancel(cid)
    return 0
