#!/usr/bin/env python3
"""Writes apps/phone/tests/vectors.json: what the PC's side (tst_phoneprotocol), the fake phone (tools/tests/test_phone.py) and the Android
app (android/protocol, ProtocolTest.kt) must all agree on. Run it after a change of protocol.json; the numbers come from tools/dev/fakephone.py."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/dev"))
import fakephone as f  # noqa: E402


def transfers_to_play():
    """(about, me, steps). A step is a message, or a piece (offer, file, at, size) filled with "a", or yes/no to an offer"""
    limit, piece = f.LIMITS["fileWindow"], f.LIMITS["fileChunk"]

    def offer(i, *sizes):
        return {"t": "file.offer", "id": i, "for": "files", "files": [{"name": f"../{n}.bin", "size": s} for n, s in enumerate(sizes)]}

    def end(i, n, size):
        return {"t": "file.end", "id": i, "file": n, "hash": f.b64(f.hashlib.sha256(b"a" * size).digest())}

    whole = [(1, 0, at, min(piece, 300000 - at)) for at in range(0, 300000, piece)]
    return [("two files and an empty one", "phone", [offer(1, 5, 0, 3), ("yes", 1), (1, 0, 0, 2), (1, 0, 2, 3), end(1, 0, 5), end(1, 1, 0), (1, 2, 0, 3), end(1, 2, 3)]),
            ("confirmed on the way", "phone", [offer(1, 300000), ("yes", 1), *whole, end(1, 0, 300000)]),
            ("declined", "pc", [offer(2, 5), ("no", 2), (2, 0, 0, 5)]),
            ("the wrong side's number", "pc", [offer(1, 5)]),
            ("the same number twice", "phone", [offer(1, 5), offer(1, 5)]),
            ("nothing in it", "phone", [offer(1)]),
            ("too many questions", "phone", [offer(1, 5), offer(3, 5), offer(5, 5), offer(7, 5), offer(9, 5)]),
            ("data before anybody agreed", "phone", [offer(1, 5), (1, 0, 0, 5)]),
            ("a gap", "phone", [offer(1, 5), ("yes", 1), (1, 0, 1, 4)]),
            ("more than was offered", "phone", [offer(1, 5), ("yes", 1), (1, 0, 0, 6)]),
            ("the second file first", "phone", [offer(1, 5, 5), ("yes", 1), (1, 1, 0, 5)]),
            ("ends too early", "phone", [offer(1, 5), ("yes", 1), (1, 0, 0, 4), end(1, 0, 4)]),
            ("another hash", "phone", [offer(1, 5), ("yes", 1), (1, 0, 0, 5), end(1, 0, 4)]),
            ("goes on after a break", "phone", [offer(1, 9), ("yes", 1), (1, 0, 0, 4), {"t": "file.resume", "id": 1}, (1, 0, 4, 5), end(1, 0, 9)]),
            ("only the last word got lost", "phone", [offer(1, 2), ("yes", 1), (1, 0, 0, 2), end(1, 0, 2), {"t": "file.resume", "id": 1}]),
            ("goes on with something nobody knows", "phone", [{"t": "file.resume", "id": 1}]),
            ("stopped, and what was on its way", "phone", [offer(1, 9), ("yes", 1), (1, 0, 0, 4), {"t": "file.stop", "id": 1, "why": "stopped"}, (1, 0, 4, 5)]),
            ("a flood nobody asked for", "phone", [(1, 0, 0, piece)] * (limit // piece + 1)),
            ("about the phone's own offer", "phone", [{"t": "file.got", "id": 2, "file": 0, "at": 5}, {"t": "file.stop", "id": 2, "why": "stopped"}])]


def transfer(about, me, steps):
    r, out, bad = f.FilesIn(me), [], False
    for step in steps:
        if isinstance(step, dict):
            play, one = lambda: r.hear(step), {"message": step}
        elif step[0] in ("yes", "no"):
            play, one = lambda: r.answer(step[1], step[0] == "yes"), {step[0]: step[1]}
        else:
            offer, file, at, size = step
            play, one = lambda: r.data({"offer": offer, "file": file, "at": at}, b"a" * size), {"piece": list(step)}
        try:
            one["answers"] = play()
        except f.Bad:
            bad = one["bad"] = True
        out.append(one)
        if bad:
            break
    return {"about": about, "me": me, "steps": out, "done": [{"name": n, "size": len(d)} for n, d in r.done]}


def films_to_play():
    """(about, pieces). A piece is (video, picture, flags, size); the PC has asked for video 5"""
    most, whole = f.LIMITS["videoChunk"], f.LIMITS["videoPicture"]
    return [("whole pictures", [(5, 1, 3 | 4, 10), (5, 2, 4, 20), (5, 4, 4, 5)]),
            ("a picture in pieces", [(5, 1, 3, most), (5, 1, 3, most), (5, 1, 3 | 4, 7)]),
            ("of another video: dropped", [(4, 9, 4, 10), (5, 1, 7, 10), (6, 2, 4, 10)]),
            ("a picture within another", [(5, 1, 3, 10), (5, 2, 4, 10)]),
            ("other flags within a picture", [(5, 1, 3, 10), (5, 1, 4, 10)]),
            ("the same number again", [(5, 2, 7, 10), (5, 2, 4, 10)]),
            ("numbers going back", [(5, 2, 7, 10), (5, 1, 4, 10)]),
            ("a picture that never ends", [(5, 1, 3, most)] * (whole // most + 1)),
            ("as big as allowed", [(5, 1, 3, most)] * (whole // most - 1) + [(5, 1, 7, most)])]


def film(about, pieces):
    """`gives`: for each piece the size of the picture that is whole now, or null"""
    v, gives, bad = f.VideoIn(), [], False
    v.start(5)
    for video, picture, flags, size in pieces:
        try:
            whole = v.data({"video": video, "picture": picture, "flags": flags, "ms": 0}, b"v" * size)
            gives.append(len(whole[3]) if whole else None)
        except f.Bad:
            bad = True
            break
    return {"about": about, "video": 5, "pieces": [list(p) for p in pieces], "gives": gives, "bad": bad}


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
    case("phone", "ok", {"t": "state", "battery": 100, "charging": False, "system": "android", "release": "16", "can": ["sms.read"]})
    case("phone", "bad", {"t": "state", "battery": 101, "charging": False, "system": "android", "release": "16", "can": []})
    case("phone", "bad", {"t": "state", "battery": 1, "charging": False, "system": "android", "release": "16", "can": ["x"] * 33})
    case("phone", "bad", {"t": "state", "battery": 1, "charging": False, "system": "android", "release": "16", "can": [1]})
    case("phone", "bad", {"t": "state", "battery": 1, "charging": False, "system": "android", "release": "16", "can": {}})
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
    case("phone", "bad", {"t": "state", "battery": 1, "charging": False, "system": "windows", "release": "16", "can": []})
    offer = {"t": "file.offer", "id": 2, "for": "files", "files": [{"name": "a.txt", "size": 3, "type": "text/plain"}, {"name": "b", "size": 0}]}
    call = {"t": "call", "id": "c", "state": "ringing", "number": "+1" + "5555550100", "when": 5, "can": ["silence", "decline"]}
    media = {"t": "media", "id": "m", "app": "Music", "title": "T", "artist": "", "album": "", "playing": True, "at": 0, "length": 1000, "can": ["play", "seek"]}
    for side in ("phone", "pc"):
        case(side, "ok", offer)
        case(side, "bad", {**offer, "files": offer["files"] * 51})
        case(side, "bad", {**offer, "files": [{"name": "a", "size": 2**40 + 1}]})
        case(side, "bad", {**offer, "id": 0})
        case(side, "bad", {**offer, "for": "update"})
        case(side, "ok", {"t": "file.answer", "id": 2, "file": 0, "at": 2**40})
        case(side, "ok", {"t": "file.got", "id": 2, "file": 99, "at": 5})
        case(side, "bad", {"t": "file.got", "id": 2, "file": 100, "at": 5})
        case(side, "bad", {"t": "file.stop", "id": 2, "why": "bored"})
        case(side, "ok", {"t": "clip", "text": "€" * 20})
        case(side, "ok", {"t": "page", "url": "https://example.com/"})
        case(side, "bad", {"t": "page", "url": "https://example.com/" + "a" * 2048})
        case(side, "ok", media)
        case(side, "bad", {**media, "can": ["play", "explode"]}, "a word nobody knows in a list")
        case(side, "ok", {"t": "media.do", "id": "m", "what": "seek", "at": 5})
        case(side, "ok", {"t": "focus", "on": True, "name": "Work"})
    case("phone", "ok", call)
    case("phone", "bad", {**call, "can": ["record"]})
    case("phone", "ok", {"t": "video.on", "id": 1, "what": "screen", "width": 720, "height": 1560, "turn": 0})
    case("phone", "bad", {"t": "video.on", "id": 1, "what": "screen", "width": 72000, "height": 1560, "turn": 0})
    case("phone", "unknown", {"t": "input.key", "id": 1, "what": "home"}, "only the PC says this")
    case("pc", "ok", {"t": "call.do", "re": 1, "id": "c", "what": "answer"})
    case("pc", "ok", {"t": "video.start", "re": 1, "id": 1, "what": "camera", "side": "back", "most": 1280, "fps": 30})
    case("pc", "bad", {"t": "video.start", "re": 1, "id": 1, "what": "camera", "side": "top", "most": 1280, "fps": 30})
    case("pc", "ok", {"t": "input.stroke", "id": 1, "stroke": 1, "points": [{"x": 0, "y": 65535, "at": 0}] * 64, "last": True})
    case("pc", "bad", {"t": "input.stroke", "id": 1, "stroke": 1, "points": [{"x": 0, "y": 65536, "at": 0}], "last": True})
    case("pc", "bad", {"t": "input.key", "id": 1, "what": "power"})
    limit, new = f.LIMITS["frame"], f.LIMITS["frameNew"]
    frames = [{"hex": f.frame(b'{"t":"pong"}').hex(), "limit": new, "kind": 1, "payload": b'{"t":"pong"}'.hex()}, {"hex": "0000000202ff", "limit": new, "kind": 2, "payload": "ff"},
              {"hex": "000000", "limit": new, "needs": "more"}, {"hex": "0000000501aa", "limit": new, "needs": "more"},
              *({"hex": h, "limit": n, "needs": "end"} for h, n in (("0000000001", new), ("0000000101", new), ("ffffffff01", limit), ("%08x01" % (new + 1), new), ("%08x01" % (limit + 1), limit)))]
    f_most, v_most = f.LIMITS["fileChunk"], f.LIMITS["videoChunk"]
    heads = []
    for kind, payload, why in ((3, f.file_frame(2, 1, 2**33, b"abc")[5:], None), (3, f.file_frame(2, 1, 0, b"")[5:], "no data"), (3, b"\0" * 13, "half a head"), (2, f.video_frame(1, 7, 1 | 4, 99, b"xy")[5:], None),
                               (2, f.video_frame(1, 7, 8, 99, b"xy")[5:], "a flag nobody knows"), (2, f.video_frame(1, 7, 0, 99, b"")[5:], "no data"), (4, b"abc", "a kind nobody knows"), (0, b"abc", None)):
        try:
            head, data = f.read_head(kind, payload)
            heads.append({"kind": kind, "payload": payload.hex(), "head": head, "data": data.hex()})
        except f.Bad:
            heads.append({"kind": kind, "payload": payload.hex(), **({"about": why} if why else {})})
    sizes = [{"kind": 3, "head": 14, "most": f_most}, {"kind": 2, "head": 13, "most": v_most}]
    names = [{"in": n, "out": f.safe_name(n)} for n in ("Holiday.jpeg", "../../etc/passwd", "a\\b\\c.txt", "/", "", ".", "...", ".bashrc", " .. hidden", "a\u202egnp.exe", "zero\u200bwidth.txt", "line\nbreak.txt", "con: a.txt", " b .",
                                                        "tail. . ", "x" * 300 + ".jpeg", "ü" * 150 + ".png", "🥖" * 80, "a." + "y" * 40, "🥖.png", "archive.tar.gz", "C:\\x\\y.doc", "a\u0000b")]
    pages = [{"url": u, "ok": f.good_page(u)} for u in ("https://example.com", "http://example.com/a?b=c%20d#e", "HTTPS://EXAMPLE.COM/", "http://[::1]:8080/x", "https://a.b/'()*+,;=:@!$&", "https://a.b/" + "c" * 2036, "https://a.b/" + "c" * 2037, "javascript:alert(1)",
                                                         "file:///etc/passwd", "intent://x#Intent;end", "https://me:word@example.com/", "https://example.com\n", "https://example.com/a b", "https://exämple.com/", "https://example.com/<b>", "https:///x", " https://a.b", "https://a.b\\c", "")]
    transfers = [transfer(*t) for t in transfers_to_play()]
    films = [film(*t) for t in films_to_play()]
    parts = [{"text": t, "parts": n} for t, n in (("", 0), ("a" * 160, 1), ("a" * 161, 2), ("a" * 306, 2), ("a" * 307, 3), ("€" * 80, 1), ("€" * 81, 2), ("é" * 160, 1), ("ç" * 70, 1), ("ç" * 71, 2), ("🥖" * 35, 1), ("🥖" * 36, 2),
                                                  ("ж" * 134, 2), ("ж" * 135, 3))]
    return {"$comment": "Made by apps/phone/tests/make-vectors.py. Don't edit.", "pairing": pairing, "links": links, "frames": frames, "messages": cases, "heads": heads, "headSizes": sizes,
            "names": names, "pages": pages, "transfers": transfers, "films": films, "smsParts": parts}


if __name__ == "__main__":
    (Path(__file__).parent / "vectors.json").write_text(json.dumps(make(), ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
