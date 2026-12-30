"""Which symbols Shelf's code can ask for (tools/tests/test_symbols.py, tools/dev/gen-sf-symbols.py)."""
from __future__ import annotations

import json
import re
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
APPLE = REPO / "apple-assets/symbols"      # not in every checkout
STANDINS = REPO / "shelfkit/symbols"
ICON_DATA = REPO / "shelfkit/icons"

# Shelf's own names -> the SF Symbol that shows the same thing (Apple's renames are in aliases.json)
ALIASES = {"cursorarrow": "pointer.arrow", "note.text": "text.page"}
LITERAL = re.compile(r"""["']([a-z0-9]+(?:\.[a-z0-9]+)*)["']""")


def table() -> dict[str, str]:
    """Symbol name -> character, Apple's older names included."""
    chars = json.loads((APPLE / "names.json").read_text(encoding="utf-8"))
    for old, new in {**json.loads((APPLE / "aliases.json").read_text(encoding="utf-8")), **ALIASES}.items():
        if old not in chars and new in chars:
            chars[old] = chars[new]
    return chars


def source_files() -> list[Path]:
    out = []
    for top in ("apps", "shell", "portal", "shelfkit", "kwin", "session", "agent"):
        for ext in ("*.qml", "*.js", "*.cpp", "*.h", "*.py"):
            out += [p for p in (REPO / top).rglob(ext) if "tests" not in p.parts and "build" not in p.parts]
    return out


def data_names() -> set[str]:
    """Symbols named by the icon recipes and document types."""
    names: set[str] = set()

    def walk(x):
        if isinstance(x, dict):
            for k, v in x.items():
                if k in ("symbol", "badge") and isinstance(v, str):
                    names.add(v)
                walk(v)
        elif isinstance(x, list):
            for v in x:
                walk(v)
    for f in ICON_DATA.glob("*.json"):
        data = json.loads(f.read_text(encoding="utf-8"))
        walk(data)
        names |= set(data.get("folders", {}).values())
    return names


def used_names(known: set[str]) -> set[str]:
    names = {p.stem for p in STANDINS.glob("*.svg")} | data_names()
    for f in source_files():
        for n in LITERAL.findall(f.read_text(encoding="utf-8", errors="ignore")):
            # one-word literals ("star", "house") are ordinary words too: those count only as stand-ins or recipes
            if "." in n and n in known:
                names.add(n)
    return names
