"""Optional per-turn resident-model policy: no probes, IO, loading, or execution.

The caller must validate local authentication, snapshot freshness and ownership,
and enforce existing tool permissions. Decisions are advisory and never execute.
"""
from collections import Counter
from dataclasses import dataclass
import re
from typing import Literal

from . import ollama

Profile = Literal["off", "eco", "auto", "power", "manual", "gaming"]
Level = Literal["simple", "normal", "complex"]
LEVELS = ("simple", "normal", "complex")


@dataclass(frozen=True)
class Model:
    name: str
    level: Level
    context: int
    ram_mib: int
    vram_mib: int
    capabilities: frozenset[str] = frozenset()
    installed: bool = False
    enabled: bool = False
    verified_local: bool = False
    resident: bool = False
    thinking_modes: frozenset[bool] = frozenset()
    cpu_only: bool = False  # independently verified by the inventory boundary


@dataclass(frozen=True)
class Budget:
    # Available after OS/application reserves. Costs include the serving window.
    ram_mib: int | None = None
    vram_mib: int | None = None


@dataclass(frozen=True)
class Snapshot:
    profile: Profile = "off"
    models: tuple[Model, ...] = ()
    budget: Budget = Budget()
    manual: str = ""


@dataclass(frozen=True)
class RouteDecision:
    backend: Literal["direct", "local", "clarify", "unavailable"]
    reason: str
    context: int
    required: frozenset[str]
    model: str | None = None
    thinking_budget: int | None = None  # None inherits backend defaults


def classify(text: str) -> Level:
    text = " ".join(text.casefold().split()).strip("¿?¡!. ")
    # Strip common request openings for complexity only, never for action parsing.
    request = re.sub(r"^(?:(?:please|por favor|can you|could you),? )+", "", text)
    if (len(text) > 1600 or re.search(r"\b(arquitectura|depura|audita|refactoriza|paso a paso)\b", text)
            or re.match(r"analiza (?:las )?(?:posibles )?regresiones\b", request)
            or re.match(r"(?:debug|audit|refactor) \w|design (?:the |an? )?architecture\b"
                        r"|explain step[ -]by[ -]step\b"
                        r"|analy[sz]e (?:the )?(?:possible )?regressions\b", request)):
        return "complex"
    if len(text) <= 120 and (re.match(r"(hola|gracias|define|traduce|qué es)\b", text)
                             or re.fullmatch(r"buenas (?:tardes|noches)|buenos días", text)
                             or re.fullmatch(r"dime qué significa \w+(?:[-.]\w+)*", text)
                             or re.fullmatch(r"hi|hello|hey|thanks|thank you"
                                             r"|what is (?:a |an |the )?\w+(?:[-.]\w+)*"
                                             r"|what does \w+(?:[-.]\w+)* stand for", request)
                             or re.fullmatch(r"translate (?!this\b|that\b|the\b|attached\b|following\b)"
                                             r"[\w'-]+(?: [\w'-]+){0,5} (?:to|into) "
                                             r"(?:english|spanish|french|german|italian|portuguese|catalan|japanese|chinese)", request)):
        return "simple"
    return "normal"


def _fits(model, budget, profile, context, required, rank):
    # No cold loading, and incomplete or malformed observations never qualify.
    if not isinstance(model, Model) or not all(v is True for v in (
            model.enabled, model.installed, model.verified_local, model.resident)):
        return False
    if (not isinstance(model.name, str)
            or not re.fullmatch(r"[A-Za-z0-9._/-]+:[A-Za-z0-9._-]+", model.name)
            or model.name.lower().endswith(":local") or ollama.is_cloud_name(model.name)):
        return False
    if (type(model.context) is not int or type(model.ram_mib) is not int
            or type(model.vram_mib) is not int
            or not isinstance(model.capabilities, frozenset)
            or "completion" not in model.capabilities
            or not isinstance(model.thinking_modes, frozenset)
            or any(type(v) is not bool for v in model.thinking_modes)):
        return False
    if model.level not in LEVELS or LEVELS.index(model.level) < rank:
        return False
    if model.context < context or not required <= model.capabilities:
        return False
    if model.ram_mib <= 0 or model.vram_mib < 0 or (model.vram_mib == 0 and model.cpu_only is not True):
        return False
    if type(budget.ram_mib) is not int or model.ram_mib > budget.ram_mib:
        return False
    if model.vram_mib and (type(budget.vram_mib) is not int or model.vram_mib > budget.vram_mib):
        return False
    # Ollama may evict between inspection and generation. Even a resident GPU
    # model could be reloaded, so gaming accepts verified CPU-only plans only.
    return profile != "gaming" or (model.vram_mib == 0 and model.cpu_only is True)


def eligible(state: Snapshot, context=0, required=frozenset(), rank=0) -> list[Model]:
    """Apply the shared model constraints, with or without a specific request."""
    if (not isinstance(state, Snapshot) or state.profile not in ("eco", "auto", "power", "manual", "gaming")
            or not isinstance(state.budget, Budget) or not isinstance(required, frozenset)
            or type(context) is not int or context < 0
            or type(rank) is not int or not 0 <= rank < len(LEVELS)):
        return []
    if state.profile == "power":
        rank = max(1, rank)
    context = max(context, (4096, 8192, 16384)[rank])
    if not isinstance(state.models, tuple):
        return []
    # Ambiguous entries (even if one would otherwise fit) are not trusted.
    names = Counter(m.name.casefold() for m in state.models if isinstance(m, Model) and isinstance(m.name, str))
    duplicates = {n for n, count in names.items() if count > 1}
    return [m for m in state.models if _fits(m, state.budget, state.profile, context, required, rank)
            and m.name.casefold() not in duplicates and (state.profile != "manual" or m.name == state.manual)]


def decide(state: Snapshot, text: str, url: str, *, vision=False, tools=False,
           minimum_context=0, fast_hit=False, attached_text=False) -> RouteDecision:
    if fast_hit is True:
        return RouteDecision("direct", "Already handled by Shelf.", 0, frozenset())
    if (not isinstance(state, Snapshot) or not isinstance(text, str)
            or type(minimum_context) is not int or minimum_context < 0
            or any(type(v) is not bool for v in (vision, tools, fast_hit, attached_text))):
        return RouteDecision("unavailable", "Invalid policy input.", 0, frozenset())
    query = " ".join(text.casefold().split()).strip("¿?¡!. ")
    required = set()
    if vision is True:
        required.add("vision")
    # Capability routing, not authorization. Exact reversible fastpath is
    # already resolved above; other explicit system requests need a capable
    # model, including in English. Pure writing/math requests don't.
    request = re.sub(r"^(?:(?:please|por favor|can you|could you),? )+", "", query)
    english_action = re.match(
        r"(?:open (?!source\b)\w|(?:close|launch|delete|move|rename) \w"
        r"|(?:find|search for|read|copy) (?:(?:the|a|an|my|this|that) )?(?:file|folder|document|note|window|app)\b"
        r"|(?:write|create|add|complete|remove) (?:(?:the|a|an|my|this|that) )?(?:note|reminder|event|file|folder)\b"
        r"|(?:set|start|cancel) (?:(?:the|a|an|my) )?(?:timer|reminder|alarm)\b)", request)
    spanish_action = re.match(
        r"(?:abre|busca|crea|borra|cierra|ejecuta|envía|pon|mueve|elimina|renombra|copia|lee|recuérdame)\b"
        r"|(?:escribe|añade|apunta|lista|muestra|muéstrame) (?:(?:el|la|los|las|un|una|mis|mi) )?"
        r"(?:archivo|carpeta|documento|nota|notas|recordatorio|recordatorios|evento|eventos|ventana|ventanas)\b", request)
    # Requests for current personal/system data, not general explanations.
    current_data = re.match(
        r"(?:what(?:'s| is) (?:my|the current) (?:battery|volume|brightness|disk space|weather|agenda|calendar)"
        r"|(?:show|list) (?:my|the) (?:notes|reminders|calendar|events|windows|apps|files|battery|system status)"
        r"|what activities did i do"
        r"|(?:cuánto|cuánta) (?:me queda de |tengo de )?(?:batería|espacio libre)"
        r"|(?:qué|cuál) (?:es )?(?:mi |el )?(?:nivel de batería|volumen actual|brillo actual|tiempo hace)"
        r"|qué (?:tengo|hay) (?:en (?:mi|el) calendario|mañana en (?:mi|el) calendario))\b", request)
    if tools is True or english_action or spanish_action or current_data:
        required.add("tools")
    required = frozenset(required)
    profile = state.profile
    rank = LEVELS.index(classify(query))
    if profile == "power" or attached_text is True:
        rank = max(1, rank)
    context = max(minimum_context, (4096, 8192, 16384)[rank], 8192 if required else 0)

    def stop(reason):
        return RouteDecision("unavailable", reason, context, required)

    if profile not in ("eco", "auto", "power", "manual", "gaming"):
        return stop("Adaptive profile disabled or unknown.")
    if (not query and vision is not True) or query in {
        "hazlo", "eso", "borra", "bórralo", "abre", "ábrelo", "ciérralo", "borra eso", "abre eso", "cierra eso",
        "do it", "that", "delete it", "open it", "close it", "delete that", "close that", "open that",
    }:
        return RouteDecision("clarify", "Please clarify the request and its target.", context, required)
    if not isinstance(url, str) or not url.strip():
        return stop("An explicit local Ollama address is required.")
    try:
        ollama.address(url)
    except ollama.LocalError:
        return stop("Ollama address must be local.")
    candidates = eligible(state, context, required, rank)
    if not candidates:
        return stop("No verified resident model fits the requirements and budget.")
    def cost(m):
        size = m.ram_mib + m.vram_mib
        return (size, m.name)  # resident-only: no residency credit or cold-load difference

    chosen = min(candidates, key=cost)
    budget = None
    if True in chosen.thinking_modes:
        budget = 2048 if profile == "power" or rank == 2 else 1024
    return RouteDecision("local", "Verified resident model fits the budget.", context, required,
                         chosen.name, thinking_budget=budget)
