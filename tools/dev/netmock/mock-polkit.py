#!/usr/bin/env python3
"""Mock polkitd (org.freedesktop.PolicyKit1.Authority) and its PAM helper, for a REAL polkit agent on a private bus: no real
password is asked for or checked, and nothing reaches pam_faillock (three wrong tries lock the owner's account).

An agent registers as with polkitd. mock-accounts.py (mode "ask") calls org.shelf.MockPolkit.Ask ACTION MESSAGE, which goes to
the agent and answers whether it was allowed. The agent's library talks to the helper over /run/polkit/agent-helper.socket:
  mock-polkit.py --run-dir DIR   puts agent-helper.socket into DIR, which the sandbox has mounted over /run/polkit
(tools/dev/users-e2e.sh). The right password is PASSWORD below.
Usage: mock-polkit.py --run-dir DIR [--ready FILE]
"""
import argparse
import asyncio
import os

from dbus_next import Variant

from netmock import CONTROL, Mock, MockError

P = "org.freedesktop.PolicyKit1"
AUTHORITY = P + ".Authority"
PASSWORD = "right1"


class Polkit(Mock):
    def __init__(self, run_dir):
        super().__init__(P)
        self.run_dir = run_dir
        self.agent = None
        self.passed = set()   # cookies whose password was right
        self.tries = []       # "right" / "wrong", in order (never what was typed)
        self.cookies = 0
        self.add("/org/freedesktop/PolicyKit1/Authority",
                 {AUTHORITY: {"BackendName": ("s", "mock"), "BackendVersion": ("s", "128"), "BackendFeatures": ("u", 1)}}, signal=False)
        for name in ("RegisterAuthenticationAgent", "RegisterAuthenticationAgentWithOptions"):
            self.method(AUTHORITY, name, self.register)
        self.method(AUTHORITY, "UnregisterAuthenticationAgent", self.unregister)
        self.method("org.shelf.MockPolkit", "Ask", self.ask)
        self.method(CONTROL, "Tries", self.told)

    async def register(self, msg):
        self.agent = (msg.sender, msg.body[2])
        return "", []

    async def unregister(self, msg):
        self.agent = None
        return "", []

    async def told(self, msg):
        return "as", [self.tries]

    async def ask(self, msg):
        if not self.agent:
            raise MockError(P + ".Error.Failed", "no agent")
        action, message = msg.body
        self.cookies += 1
        cookie = f"cookie-{self.cookies}"
        me = ["unix-user", {"uid": Variant("u", os.getuid())}]
        await self.call(self.agent[0], self.agent[1], P + ".AuthenticationAgent", "BeginAuthentication", "sssa{ss}sa(sa{sv})",
                        [action, message, "", {}, cookie, [me]])
        return "b", [cookie in self.passed]

    async def helper(self, reader, writer):
        """polkit-agent-helper-1 --socket-activated: user, cookie, then PAM's conversation"""
        try:
            await reader.readline()
            cookie = (await reader.readline()).decode().strip()
            writer.write(b"PAM_PROMPT_ECHO_OFF Password: \n")
            await writer.drain()
            right = (await reader.readline()).decode().rstrip("\n") == PASSWORD
            self.tries.append("right" if right else "wrong")
            if right:
                self.passed.add(cookie)
            await asyncio.sleep(0.3)
            writer.write(b"SUCCESS\n" if right else b"FAILURE\n")
            await writer.drain()
            await asyncio.sleep(0.2)
            writer.close()
        except (ConnectionError, OSError):
            pass   # cancelled

    async def serve(self, ready):
        server = await asyncio.start_unix_server(self.helper, os.path.join(self.run_dir, "agent-helper.socket"))
        async with server:
            await self.run(ready)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--run-dir", required=True)
    ap.add_argument("--ready")
    a = ap.parse_args()
    asyncio.run(Polkit(a.run_dir).serve(a.ready))
