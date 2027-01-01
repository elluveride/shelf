"""Opt-in resident-only CPU adapter for the pure model router.

The administrator explicitly attests to an isolated local CPU-only server and
supplies measured per-model RAM upper bounds tied to the exact model digest and serving context. Neither
loopback nor Ollama's process listing demonstrates that isolation. We do not
load, unload or stop a model, retry prompts, or use another backend on failure.
A check cannot make the final probe and server-side inference atomic.
"""
import asyncio
from copy import deepcopy
from dataclasses import dataclass
from pathlib import Path
import re

from . import ollama, router
from .api import ApiError, Cancelled

PROBE_TIMEOUT = 3.0
RAM_RESERVE_MIB = 4096
MAX_MODELS = 16
# Exclude externally routed reversible actions from this deliberately local mode.
BLOCKED_TOOLS = frozenset({"open_url", "get_weather"})
NAME = re.compile(r"[A-Za-z0-9._/-]+:[A-Za-z0-9._-]+")
DIGEST = re.compile(r"[0-9a-f]{64}")
ERROR = "Adaptive local selection unavailable. Check the local settings and resident model resources."


def mode(settings):
    """Distinguish absent/explicitly off from malformed or enabled opt-in."""
    raw = settings.adaptiveRouter
    if isinstance(raw, dict):
        if not raw or raw.get("enabled") is False:
            return "legacy"
        if raw.get("enabled") is True:
            return "active"
    return "invalid"


def fail():
    return ollama.LocalError("adaptive", ERROR)


def name_ok(name):
    return (isinstance(name, str) and NAME.fullmatch(name) is not None
            and not name.lower().endswith(":local") and not ollama.is_cloud_name(name))


def config_for(settings):
    raw = settings.adaptiveRouter
    if (mode(settings) != "active" or settings.enabled is not True
            or settings.authMode != "local" or settings.extra.get("unsure")
            or not isinstance(settings.localUrl, str) or not settings.localUrl.strip()
            or raw.keys() != {"enabled", "profile", "isolatedCpuServer", "models", "manual"}
            or raw["isolatedCpuServer"] is not True
            or raw["profile"] not in ("eco", "auto", "power", "manual", "gaming")
            or not isinstance(raw["manual"], str)):
        raise fail()
    ollama.address(settings.localUrl)
    specs = raw["models"]
    if not isinstance(specs, dict) or not 1 <= len(specs) <= MAX_MODELS:
        raise fail()
    if any(not name_ok(name) for name in specs) or len({n.casefold() for n in specs}) != len(specs):
        raise fail()
    for spec in specs.values():
        if (not isinstance(spec, dict) or spec.keys() != {"level", "context", "ramMiB", "digest"}
                or spec["level"] not in router.LEVELS or type(spec["context"]) is not int
                or spec["context"] < 4096 or type(spec["ramMiB"]) is not int or spec["ramMiB"] <= 0
                or not isinstance(spec["digest"], str) or not DIGEST.fullmatch(spec["digest"])):
            raise fail()
    if raw["profile"] == "manual" and raw["manual"] not in specs:
        raise fail()
    return raw


def available_ram():
    """No residency credit. Read only the aggregate OS counter."""
    try:
        values = re.findall(r"^MemAvailable:\s+(\d+)\s+kB\s*$", Path("/proc/meminfo").read_text(), re.M)
        return max(0, int(values[0]) // 1024 - RAM_RESERVE_MIB) if len(values) == 1 else None
    except (OSError, ValueError):
        return None


def indexed(data):
    """Strictly identify rows; ambiguous names invalidate the complete snapshot."""
    rows = data.get("models") if isinstance(data, dict) else None
    if not isinstance(rows, list) or len(rows) > 1024:
        raise fail()
    result = {}
    seen = set()
    for row in rows:
        if not isinstance(row, dict):
            raise fail()
        name = row.get("name")
        if not isinstance(name, str) or not name or row.get("model", name) != name or name.casefold() in seen:
            raise fail()
        seen.add(name.casefold())
        result[name] = row
    return result


def digest(row):
    d = row.get("digest")
    return d if isinstance(d, str) and DIGEST.fullmatch(d) else None


def no_remote(row):
    return all(v is None or (isinstance(v, str) and v == "") for v in (row.get("remote_host"), row.get("remote_model")))


def local(row):
    return no_remote(row) and name_ok(row.get("name"))


@dataclass(frozen=True)
class Observed:
    entry: router.Model
    model: ollama.Model
    digest: str


async def observe(settings, *, only=None):
    raw = config_for(settings)
    url = settings.localUrl
    available = available_ram()
    if type(available) is not int or available <= 0:
        raise fail()
    try:
        async with asyncio.timeout(PROBE_TIMEOUT):
            tags = indexed(await ollama.call(url, "GET", "/api/tags", timeout=PROBE_TIMEOUT))
            loaded = indexed(await ollama.call(url, "GET", "/api/ps", timeout=PROBE_TIMEOUT))
            observed = {}
            for name, spec in raw["models"].items():
                if (only is not None and name != only) or (raw["profile"] == "manual" and name != raw["manual"]):
                    continue
                tag, proc = tags.get(name), loaded.get(name)
                if (not tag or not proc or not local(tag) or not local(proc)
                        or digest(tag) != spec["digest"] or digest(proc) != spec["digest"]
                        or type(proc.get("context_length")) is not int or proc["context_length"] != spec["context"]
                        or type(proc.get("size_vram")) is not int or proc["size_vram"] != 0
                        or type(proc.get("size")) is not int or not 0 < proc["size"] <= spec["ramMiB"] * 1024 * 1024
                        or spec["ramMiB"] > available):
                    continue
                # A server that does not support :local is not eligible. No legacy fallback.
                d = await ollama.call(url, "POST", "/api/show", {"model": name + ":local"}, timeout=PROBE_TIMEOUT)
                caps = d.get("capabilities") if isinstance(d, dict) else None
                if (not isinstance(caps, list) or any(not isinstance(c, str) for c in caps)
                        or len(set(caps)) != len(caps) or "completion" not in caps
                        or not no_remote(d)):
                    continue
                # Check advertised local model limits as well as current process window.
                m = ollama._describe(name, d)
                if m.limit < proc["context_length"] or (m.window and m.window != proc["context_length"]):
                    continue
                m.window = proc["context_length"]
                m.send_as = name + ":local"
                values = d.get("thinking", {}).get("values", []) if isinstance(d.get("thinking"), dict) else []
                think = frozenset(values) if ("thinking" in caps and isinstance(values, list)
                            and all(type(v) is bool for v in values) and len(values) == len(set(values))) else frozenset()
                # For a thinking model do not guess an unsupported mode.
                if "thinking" in caps and True not in think:
                    continue
                entry = router.Model(name, spec["level"], m.window, spec["ramMiB"], 0, frozenset(caps),
                    installed=True, enabled=True, verified_local=True, resident=True, thinking_modes=think, cpu_only=True)
                observed[name] = Observed(entry, m, digest(tag))
            # Final read after all model descriptions; no trust credit for prior residency.
            final_tags = indexed(await ollama.call(url, "GET", "/api/tags", timeout=PROBE_TIMEOUT))
            final = indexed(await ollama.call(url, "GET", "/api/ps", timeout=PROBE_TIMEOUT))
            for name in list(observed):
                if final.get(name) != loaded.get(name) or final_tags.get(name) != tags.get(name):
                    observed.pop(name)
    except (ApiError, TimeoutError, OSError, TypeError, ValueError, KeyError, AttributeError):
        raise fail() from None
    latest = available_ram()
    budget = min(available, latest) if type(latest) is int and latest > 0 else 0
    return router.Snapshot(raw["profile"], tuple(o.entry for o in observed.values()),
                   router.Budget(budget, None), raw["manual"]), observed


class Admission:
    def __init__(self, engine, turn, settings, decision, observation):
        self.engine, self.turn = engine, turn
        self.settings = deepcopy(settings)
        self.decision, self.observation = decision, observation

    def current(self):
        if self.turn.cancel_event.is_set():
            raise Cancelled()
        if (self.engine._adaptive_owner is not self.turn
                or self.engine.load_settings() != self.settings):
            raise fail()

    async def check(self):
        self.current()
        state, seen = await observe(self.settings, only=self.decision.model)
        self.current()
        o = seen.get(self.decision.model)
        if o != self.observation or not router.eligible(state, self.decision.context, self.decision.required):
            raise fail()
        return o.model


async def choose(engine, turn, settings, text, *, vision, attached_text, minimum_context):
    state, seen = await observe(settings)
    if turn.cancel_event.is_set():
        raise Cancelled()
    if engine._adaptive_owner is not turn or engine.load_settings() != settings:
        raise fail()
    decision = router.decide(state, text, settings.localUrl, vision=vision,
                     attached_text=attached_text, minimum_context=minimum_context)
    if decision.backend != "local":
        raise ollama.LocalError("adaptive", decision.reason)
    return Admission(engine, turn, settings, decision, seen[decision.model])
