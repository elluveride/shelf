"""The Anthropic API key, from the Secret Service (org.freedesktop.secrets: KWallet in a Shelf session, or
gnome-keyring), through libsecret's secret-tool. Never from a config file (IDEA.md 7.1).

System Settings > Jarvis stores it with the same attributes:
    secret-tool store --label "Jarvis (Anthropic API key)" application shelf-agent type anthropic-api-key
"""
import asyncio
import os
import shutil
from urllib.parse import urlparse

ATTRS = ["application", "shelf-agent", "type", "anthropic-api-key"]
NO_KEY_MESSAGE = "Jarvis needs an Anthropic API key. Add an API key in Settings > Jarvis."


class SecretServiceKey:
    """Looks the key up on every request (cheap), so adding a key in Settings works without a restart."""

    def __init__(self, tool: str = "secret-tool"):
        self.tool = tool

    async def get(self) -> str | None:
        exe = shutil.which(self.tool)
        if not exe:
            return None
        try:
            p = await asyncio.create_subprocess_exec(exe, "lookup", *ATTRS, stdin=asyncio.subprocess.DEVNULL,
                                                     stdout=asyncio.subprocess.PIPE,
                                                     stderr=asyncio.subprocess.DEVNULL)
            out, _ = await asyncio.wait_for(p.communicate(), timeout=10)
        except (OSError, asyncio.TimeoutError):
            return None
        key = out.decode(errors="replace").strip()
        return key if p.returncode == 0 and key else None


class StaticKey:
    """Tests and the mock-API harness only."""

    def __init__(self, key: str | None):
        self.key = key

    async def get(self) -> str | None:
        return self.key


def is_loopback(url: str) -> bool:
    host = (urlparse(url).hostname or "").lower()
    return host in ("localhost", "127.0.0.1", "::1")


def provider_from_env(api_base: str):
    """SHELF_AGENT_FAKE_KEY is honoured only when the API base is a loopback mock, so a real key can never be
    supplied (or leaked) that way."""
    fake = os.environ.get("SHELF_AGENT_FAKE_KEY")
    if fake and is_loopback(api_base):
        return StaticKey(fake)
    return SecretServiceKey()
