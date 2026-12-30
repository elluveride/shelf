#!/usr/bin/env python3
"""Writes apps/phone/tests/vectors.json: what the PC's side (tst_phoneprotocol), the fake phone (tools/tests/test_phone.py) and the Android
app (android/protocol, ProtocolTest.kt) must all agree on. Run it after a change of protocol.json; the numbers come from tools/dev/fakephone.py."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/dev"))
import fakephone as f  # noqa: E402


def make():
    pc, phone, secret = bytes(range(32)), bytes(range(100, 132)), bytes(range(200, 216))
    n1, n2 = bytes([7] * 32), bytes([9] * 32)
    good = f.link(47321, pc, secret, ["192.168.1.20", "10.0.0.5"])
    pairing = {"pc": pc.hex(), "phone": phone.hex(), "secret": secret.hex(), "proofPhone": f.b64(f.proof(secret, "phone", pc, phone)), "proofPc": f.b64(f.proof(secret, "pc", pc, phone)),
               "noncePc": n1.hex(), "noncePhone": n2.hex(), "commit": f.b64(f.commitment(n1, pc, phone)), "code": f.code(pc, phone, n1, n2)}
    b, s = f.b64(pc), f.b64(secret)
    links = [{"text": good, "port": 47321, "addresses": ["192.168.1.20", "10.0.0.5"]}, {"text": f"SHELF-PHONE:1:1:{b}:{s}:172.31.0.1", "port": 1, "addresses": ["172.31.0.1"]}]
    broken = ["", "https://example.com/", good + "\n", " " + good, good.replace(":1:", ":2:", 1), good.replace("47321", "0"), good.replace("47321", "65536"), good.replace("47321", "047321"),
              good.replace("10.0.0.5", "8.8.8.8"), good.replace("10.0.0.5", "127.0.0.1"), good.replace("10.0.0.5", "172.32.0.1"), good.replace("10.0.0.5", "10.0.0.256"),
              good.replace("10.0.0.5", "10.0.0.05"), good.replace("10.0.0.5", ""), good + ",10.0.0.1,10.0.0.2,10.0.0.3", good.replace(b, b[:-1]), good.replace(b, b[:-1] + "9"),
              good.replace(s, s[:-1] + "="), good.replace("47321", "٤٧٣٢١")]
    for text in broken:
        try:
            f.read_link(text)
        except f.Bad:
            links.append({"text": text})
        else:
            raise AssertionError(text)
    note = {"t": "note", "key": "k", "pkg": "com.example.app", "app": "App", "title": "T", "text": "x", "when": 1767100000000, "reply": True}
    message = {"id": "1", "out": False, "text": "Hi", "when": 5}
    cases = []

    def case(side, what, text, why=None):
        raw = text if isinstance(text, bytes) else (text if isinstance(text, str) else json.dumps(text, ensure_ascii=False)).encode("utf-8")
        try:
            got = f.Schema(side).check(raw)
            result = "unknown" if got is None else "ok"
        except f.Bad:
            got, result = None, "bad"
        assert result == what, (text, result, what)
        cases.append({"side": side, "hex": raw.hex(), "result": result, **({"message": got} if got else {}), **({"about": why} if why else {})})

    case("phone", "ok", note)
    case("phone", "ok", {**note, "extra": {"a": [1]}, "quiet": True}, "fields nobody knows are dropped")
    case("phone", "ok", {**note, "title": "ü" * 256})
    case("phone", "bad", {**note, "title": "ü" * 257}, "one too long")
    case("phone", "ok", {**note, "title": "🥖" * 128}, "UTF-16 units are counted")
    case("phone", "bad", {**note, "title": "🥖" * 128 + "x"})
    case("phone", "bad", {k: v for k, v in note.items() if k != "key"}, "a field is missing")
    case("phone", "bad", {**note, "reply": 1}, "1 isn't yes")
    case("phone", "bad", {**note, "title": None})
    case("phone", "bad", {**note, "when": -1})
    case("phone", "bad", {**note, "when": 1.5})
    case("phone", "bad", {**note, "when": 2**53 + 2})
    case("phone", "bad", {**note, "when": "5"})
    case("phone", "bad", json.dumps(note).replace("1767100000000", "NaN"))
    case("phone", "bad", json.dumps(note).replace("1767100000000", "1e999"))
    case("phone", "ok", {"t": "state", "battery": 100, "charging": False, "android": 36, "can": ["sms.read"]})
    case("phone", "bad", {"t": "state", "battery": 101, "charging": False, "android": 36, "can": []})
    case("phone", "bad", {"t": "state", "battery": 1, "charging": False, "android": 36, "can": ["x"] * 9})
    case("phone", "bad", {"t": "state", "battery": 1, "charging": False, "android": 36, "can": [1]})
    case("phone", "bad", {"t": "state", "battery": 1, "charging": False, "android": 36, "can": {}})
    case("phone", "ok", {"t": "sms.messages", "re": 1, "thread": "4", "messages": [message, {**message, "from": "+15550100", "extras": 2}], "more": False})
    case("phone", "bad", {"t": "sms.messages", "re": 1, "thread": "4", "messages": [message, {**message, "id": 4}], "more": False}, "one bad entry spoils the list")
    case("phone", "bad", {"t": "sms.messages", "re": 1, "thread": "4", "messages": [message] * 51, "more": False})
    case("phone", "bad", {"t": "sms.messages", "re": 0, "thread": "4", "messages": [], "more": False})
    case("phone", "ok", {"t": "sms.threads", "re": 2, "threads": [{"id": "1", "who": [{"address": "72345"}, {"name": "M", "address": "+1"}], "text": "", "when": 0, "out": True, "unread": 0}], "more": True})
    case("phone", "unknown", {"t": "sms.send", "re": 1, "id": "a", "to": "1", "text": "x"}, "only the PC says this")
    case("phone", "unknown", {"t": "video.start"})
    case("phone", "bad", {"key": "k"}, "no name")
    case("phone", "bad", {"t": 5})
    for text in ("[]", "null", "", "{", '{"t":"pong"} x', "{'t':'pong'}", '{"t":"pong",}'):
        case("phone", "bad", text)
    case("phone", "bad", b'{"t":"pong\xff"}', "not UTF-8")
    case("phone", "ok", '{"t":"pong"}')
    case("phone", "ok", '\n{ "t" : "pong" }\t')
    case("phone", "ok", '{"t":"note.gone","key":"\\u00fc\\n\\ud83e\\udd56"}', "escapes")
    case("phone", "bad", '{"t":"pong","a":' + "[" * 6 + "]" * 6 + "}", "too deep")
    case("phone", "ok", '{"t":"pong","a":' + "[" * 5 + "]" * 5 + "}")
    case("pc", "ok", {"t": "hello", "v": 1, "name": "desk", "paired": True, "addresses": ["192.168.1.20"]})
    case("pc", "ok", {"t": "bye", "why": "not-paired"})
    case("pc", "bad", {"t": "bye", "why": "because"})
    case("pc", "ok", {"t": "sms.send", "re": 7, "id": "0b8f", "to": "+15550100", "text": "See you"})
    case("pc", "bad", {"t": "sms.send", "re": 7, "id": "0b8f", "to": "+15550100", "text": "x" * 1601})
    case("pc", "unknown", note, "only the phone says this")
    limit, new = f.LIMITS["frame"], f.LIMITS["frameNew"]
    frames = [{"hex": f.frame(b'{"t":"pong"}').hex(), "limit": new, "kind": 1, "payload": b'{"t":"pong"}'.hex()}, {"hex": "0000000202ff", "limit": new, "kind": 2, "payload": "ff"},
              {"hex": "000000", "limit": new, "needs": "more"}, {"hex": "0000000501aa", "limit": new, "needs": "more"},
              *({"hex": h, "limit": n, "needs": "end"} for h, n in (("0000000001", new), ("0000000101", new), ("ffffffff01", limit), ("%08x01" % (new + 1), new), ("%08x01" % (limit + 1), limit)))]
    parts = [{"text": t, "parts": n} for t, n in (("", 0), ("a" * 160, 1), ("a" * 161, 2), ("a" * 306, 2), ("a" * 307, 3), ("€" * 80, 1), ("€" * 81, 2), ("é" * 160, 1), ("ç" * 70, 1), ("ç" * 71, 2), ("🥖" * 35, 1), ("🥖" * 36, 2),
                                                  ("ж" * 134, 2), ("ж" * 135, 3))]
    return {"$comment": "Made by apps/phone/tests/make-vectors.py. Don't edit.", "pairing": pairing, "links": links, "frames": frames, "messages": cases, "smsParts": parts}


if __name__ == "__main__":
    (Path(__file__).parent / "vectors.json").write_text(json.dumps(make(), ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
