#!/usr/bin/env python3
"""Spotlight's dictionary: Open English WordNet (data/dictionary/) -> english.dict, the file shell/backend/dictionary.cpp
maps into memory, and the LICENSE.txt that is installed next to it.

  gen-dictionary.py --out DIR [--source ZIP]

Same input, same bytes out. Stdlib only, no network: the source is in the repository and checked against its hash.

english.dict, little endian, offsets from the start of the file:
  "SHELFDIC" u32 version, u32 keys, u32 index            header
  index: keys x (u32 key string, u32 record)              sorted by the bytes of the key
  string: u16 length, UTF-8
  record: u8 entries, entry...; u8 lemmas, (u32 number of a key, u8 part of speech)...     lemmas: "ran" -> run, verb
  entry: string headword, u8 blocks, block...              Polish and polish share a key
  block: u8 part of speech (n v a r), string pronunciation, u8 senses, u32 sense...
  sense: string definition, u8 examples, string...
"""
import argparse
import hashlib
import json
import struct
import sys
import unicodedata
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "data/dictionary"
SOURCE = DATA / "english-wordnet-2026-plus-json.zip"
SHA256 = "28c4e69e6efa1754a4cf38e48520548cdd70a67371dbe82d83f9df0a9b5feae5"
MAGIC, VERSION = b"SHELFDIC", 1
MAX_SENSES, MAX_EXAMPLES = 8, 2   # per part of speech, per sense: more than the card ever shows
POS = "nvar"
NOTE = """Spotlight's dictionary (english.dict) is made from Open English WordNet 2026 Plus, by the Open English WordNet team,
https://en-word.net/, derived from Princeton WordNet 3.1. Changed for Shelf by tools/gen-dictionary.py: only headwords,
irregular forms, pronunciations, definitions and examples are kept, at most %d senses per part of speech and %d examples
per sense, in a file format of its own. No endorsement by either team is implied.
""" % (MAX_SENSES, MAX_EXAMPLES)


def fold(text):
    """The key of a word; Dictionary::fold does the same to what is typed."""
    text = unicodedata.normalize("NFD", text.replace("\u2019", "'"))
    return " ".join("".join(c for c in text if unicodedata.category(c) != "Mn").lower().split())


def load(path):
    raw = path.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    if digest != SHA256:
        sys.exit(f"gen-dictionary: {path} is not the expected release (sha256 {digest})")
    entries, synsets = {}, {}
    with zipfile.ZipFile(path) as z:
        for name in sorted(z.namelist()):
            base = name.rsplit("/", 1)[-1]
            if base.endswith(".json") and base != "frames.json":
                (entries if base.startswith("entries-") else synsets).update(json.loads(z.read(name)))
    return entries, synsets


def pronunciation(block):
    said = block.get("pronunciation", [])
    for variety in ("US", None, "GB"):
        for p in said:
            if p.get("variety") == variety:
                return p["value"].strip("/[] ").replace("\u0279", "r")   # plain r, as dictionaries for readers print it
    return ""


def string(text):
    raw = text.encode()
    if len(raw) > 0xFFFF:
        raise ValueError(text[:60])
    return struct.pack("<H", len(raw)) + raw


def build(entries, synsets):
    words, lemmas = {}, {}
    for head in sorted(entries):
        blocks = []
        for tag, block in entries[head].items():
            pos = "n" if tag[0] == "e" else "a" if tag[0] == "s" else tag[0]   # e: a name; -1, -2: lead and lead
            if pos not in POS:
                raise ValueError(f"{head}: part of speech {tag}")
            senses = [s["synset"] for s in block["sense"] if synsets[s["synset"]]["definition"]]
            if senses:
                blocks.append((pos, pronunciation(block), len(senses), senses[:MAX_SENSES]))
            for form in block.get("form", []):
                if fold(form) != fold(head):
                    lemmas.setdefault(fold(form), set()).add((fold(head), pos))
        if blocks:
            blocks.sort(key=lambda b: -b[2])   # what a word mostly is comes first: run is a verb, computer a noun
            words.setdefault(fold(head), []).append((head, blocks))
    keys = sorted((k for k in set(words) | set(lemmas) if k), key=str.encode)
    number = {k: i for i, k in enumerate(keys)}

    index = 20
    out = bytearray(index + 8 * len(keys))
    struct.pack_into("<8sIII", out, 0, MAGIC, VERSION, len(keys), index)
    at = {}
    for sid in sorted({s for ws in words.values() for _, bs in ws for b in bs for s in b[3]}):
        at[sid] = len(out)
        syn = synsets[sid]
        examples = [e if isinstance(e, str) else e["text"] for e in syn.get("example", [])][:MAX_EXAMPLES]
        out += string("; ".join(syn["definition"])) + bytes([len(examples)]) + b"".join(string(e.strip('" ')) for e in examples)
    for i, key in enumerate(keys):
        name = len(out)
        out += string(key)
        struct.pack_into("<II", out, index + 8 * i, name, len(out))
        # "polish" before "Polish"
        ws = sorted(words.get(key, []), key=lambda w: (w[0] != w[0].lower(), w[0]))
        out += bytes([len(ws)])
        for head, blocks in ws:
            out += string(head) + bytes([len(blocks)])
            for pos, said, _, senses in blocks:
                out += pos.encode() + string(said) + bytes([len(senses)]) + b"".join(struct.pack("<I", at[s]) for s in senses)
        of = sorted((number[k], pos) for k, pos in lemmas.get(key, ()) if k in words)
        out += bytes([len(of)]) + b"".join(struct.pack("<I", n) + pos.encode() for n, pos in of)
    return bytes(out), len(keys)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--source", type=Path, default=SOURCE)
    a = ap.parse_args()
    data, keys = build(*load(a.source))
    a.out.mkdir(parents=True, exist_ok=True)
    (a.out / "english.dict").write_bytes(data)
    texts = [NOTE] + [(DATA / f).read_text(encoding="utf-8") for f in ("LICENSE.md", "WNDB_License.txt")]
    (a.out / "LICENSE.txt").write_text(("\n" + "=" * 71 + "\n\n").join(texts), encoding="utf-8")
    print(f"english.dict: {keys} words, {len(data) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
