#!/usr/bin/env python3
"""A phone made of Python: speaks the whole protocol of docs/phone.md, for tests, pictures and hostile cases. Loopback only.

  tools/dev/fakephone.py --dir DIR --link LINK           pair with a QR code's text, then stay connected and answer
  tools/dev/fakephone.py --dir DIR --port N              connect again with what DIR remembers

DIR holds the made-up phone's key and what it knows about the PC. As a module: Phone, Wire, Schema, and the pairing arithmetic.
Every text in here is invented; a "text message" it is asked to send only lands in its list."""
import argparse
import base64
import hashlib
import hmac
import json
import re
import secrets
import socket
import ssl
import struct
import subprocess
import sys
import threading
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SPEC = json.loads((ROOT / "apps/phone/protocol.json").read_text())
LIMITS = SPEC["limits"]
TAG = b"shelf-phone-1"
JSON_FRAME, VIDEO_FRAME, FILE_FRAME = 1, 2, 3
KEY, CONFIG, LAST = 1, 2, 4        # flags of a video frame


class Bad(Exception):
    pass


# ---------------------------------------------------------------- frames, messages
def frame(payload: bytes, kind=JSON_FRAME) -> bytes:
    return struct.pack(">IB", len(payload) + 1, kind) + payload


def units(s: str) -> int:
    return len(s.encode("utf-16-le", "surrogatepass")) // 2


class Schema:
    """What one side may say ("phone" or "pc")"""

    def __init__(self, side):
        self.messages = SPEC[side]

    def _value(self, kind, v):
        if m := re.fullmatch(r"(\d+)\*(.+)", kind):
            inner = SPEC["shapes"].get(m[2], m[2])
            if not isinstance(v, list) or len(v) > int(m[1]):
                raise Bad("list")
            return [self._fields(inner, x) if isinstance(inner, dict) else self._value(inner, x) for x in v]
        if m := re.fullmatch(r"s(\d+)", kind):
            if not isinstance(v, str) or units(v) > int(m[1]):
                raise Bad("text")
            return v
        if kind == "t" or (m := re.fullmatch(r"i(\d+)-(\d+)", kind)):
            low, high = (0, 2**53) if kind == "t" else (int(m[1]), int(m[2]))
            if isinstance(v, bool) or not isinstance(v, (int, float)) or not low <= v <= high or v != int(v):
                raise Bad("number")
            return int(v)
        if kind == "b":
            if not isinstance(v, bool):
                raise Bad("yes or no")
            return v
        if v not in kind.split("|"):
            raise Bad("word")
        return v

    def _fields(self, fields, obj):
        if not isinstance(obj, dict):
            raise Bad("object")
        out = {}
        for name, kind in fields.items():
            if name in obj:
                out[name] = self._value(kind.rstrip("?"), obj[name])
            elif not kind.endswith("?"):
                raise Bad("missing " + name)
        return out

    def check(self, payload: bytes):
        """The message with only the fields it may have; None for one nobody knows here; Bad for a broken one"""
        def constant(_):
            raise Bad("not JSON")
        try:
            obj = json.loads(payload.decode("utf-8"), parse_constant=constant)
        except (ValueError, RecursionError) as e:
            raise Bad("not JSON") from e
        if depth(obj) > LIMITS["depth"]:
            raise Bad("too deep")
        if not isinstance(obj, dict) or not isinstance(obj.get("t"), str):
            raise Bad("no name")
        if obj["t"] not in self.messages:
            return None
        return {"t": obj["t"], **self._fields(self.messages[obj["t"]], obj)}


def depth(v) -> int:
    inner = v.values() if isinstance(v, dict) else v if isinstance(v, list) else None
    return 0 if inner is None else 1 + max(map(depth, inner), default=0)


# ---------------------------------------------------------------- frames of their own kind: files and video
def file_frame(offer, file, at, data) -> bytes:
    return frame(struct.pack(">IHQ", offer, file, at) + data, FILE_FRAME)


def video_frame(video, picture, flags, ms, data) -> bytes:
    return frame(struct.pack(">IIBI", video, picture, flags, ms) + data, VIDEO_FRAME)


def read_head(kind, payload):
    """The numbers in front of the data, and the data; Bad for a frame that can't be one"""
    form, names, most = {VIDEO_FRAME: (">IIBI", ("video", "picture", "flags", "ms"), LIMITS["videoChunk"]), FILE_FRAME: (">IHQ", ("offer", "file", "at"), LIMITS["fileChunk"])}.get(kind, (None, None, 0))
    if not form or not 1 <= len(payload) - struct.calcsize(form) <= most:
        raise Bad("frame")
    size = struct.calcsize(form)
    head = dict(zip(names, struct.unpack(form, payload[:size])))
    if head.get("flags", 0) > 7:
        raise Bad("flags")
    return head, payload[size:]


HIDDEN = re.compile("[\\x00-\\x1f\\x7f-\\x9f\\u00ad\\u061c\\u180e\\u200b-\\u200f\\u2028-\\u202e\\u2060-\\u206f\\ufeff\\ufff9-\\ufffb\\ud800-\\udfff]")


def safe_name(name: str) -> str:
    """What a file from the other side may be called here: one name, no folder, not hidden, nothing that looks like something else"""
    name = HIDDEN.sub("", re.split(r"[/\\\\]", name)[-1]).replace(":", "-")
    name = name.strip(" ").lstrip(". ").rstrip(". ")
    if not name:
        return "file"
    stem, dot, end = name.rpartition(".")
    if not stem or len(end.encode()) > 16:
        stem, dot, end = name, "", ""
    while len((stem + dot + end).encode()) > 200:
        stem = stem[:-1]
    return stem + dot + end


def good_page(url: str) -> bool:
    """A web address that may be offered to open: http or https, no name or password in it, nothing but plain ASCII"""
    return bool(len(url) <= 2048 and re.fullmatch(r"(?i:https?)://([A-Za-z0-9.-]{1,253}|\[[0-9A-Fa-f:.]{2,45}\])(:[0-9]{1,5})?([/?#][!#-;=?-\[\]_a-z~]*)?", url))


class FilesIn:
    """One side's half of receiving (docs/phone.md, Files): takes messages and frames, gives back what to answer. `me` is "phone" or "pc".
    The bytes are kept in `done` as (name, data); a real receiver writes them to a file that gets its name at the very end."""

    def __init__(self, me):
        self.theirs, self.open, self.done, self.stray, self.finished = 1 if me == "phone" else 0, {}, [], 0, {}      # the PC's offers have odd numbers, the phone's even ones

    def offer(self, m):
        """Somebody has to be asked now; answers only if the offer can't be"""
        i = m["id"]
        if i % 2 != self.theirs or i in self.open or not m["files"]:
            raise Bad("offer")
        if len(self.open) >= LIMITS["fileOffers"]:
            return [{"t": "file.stop", "id": i, "why": "declined"}]
        self.open[i] = {"files": m["files"], "ok": False, "file": 0, "data": bytearray(), "told": 0}
        return []

    def answer(self, i, yes):
        if not yes:
            return self.stop(i, "declined")
        self.open[i]["ok"] = True
        return [self._where(i)]

    def _where(self, i):
        o = self.open[i]
        return {"t": "file.answer", "id": i, "file": o["file"], "at": len(o["data"])}

    def stop(self, i, why):
        self.open.pop(i, None)
        self.stray = 0
        return [{"t": "file.stop", "id": i, "why": why}]

    def hear(self, m):
        i = m["id"]
        if m["t"] == "file.offer":
            return self.offer(m)
        if i % 2 != self.theirs:
            return []                 # about one of our own offers: FilesOut's
        o = self.open.get(i)
        if m["t"] == "file.stop":
            self.open.pop(i, None)
        elif m["t"] == "file.resume":
            if i in self.finished:    # only the last word got lost
                return [self.finished[i]]
            if not o or not o["ok"]:
                return self.stop(i, "unknown")
            o["told"] = len(o["data"])
            return [self._where(i)]
        elif m["t"] == "file.end" and o:
            want = o["files"][o["file"]] if o["ok"] and m["file"] == o["file"] else None
            if not want or len(o["data"]) != want["size"]:
                raise Bad("end")
            if m["hash"] != b64(hashlib.sha256(o["data"]).digest()):
                return self.stop(i, "broken")
            self.done.append((safe_name(want["name"]), bytes(o["data"])))
            o.update(file=o["file"] + 1, data=bytearray(), told=0)
            got = {"t": "file.got", "id": i, "file": m["file"], "at": want["size"]}
            if o["file"] == len(o["files"]):
                del self.open[i]
                self.finished[i] = got
            return [got]
        return []

    def data(self, head, data):
        o = self.open.get(head["offer"])
        if not o:                     # still on the way when it was stopped
            self.stray += len(data)
            if self.stray > LIMITS["fileWindow"]:
                raise Bad("files nobody asked for")
            return []
        have = len(o["data"])
        if not o["ok"] or head["file"] != o["file"] or head["at"] != have or have + len(data) > o["files"][o["file"]]["size"]:
            raise Bad("file")
        o["data"] += data
        if len(o["data"]) - o["told"] < LIMITS["fileWindow"] // 4 or len(o["data"]) == o["files"][o["file"]]["size"]:
            return []                 # the whole file is only confirmed after its hash
        o["told"] = len(o["data"])
        return [{"t": "file.got", "id": head["offer"], "file": head["file"], "at": o["told"]}]


class FilesOut:
    """The other half: offers files and sends them in small pieces. `say` and `raw` write to the connection"""

    def __init__(self, me, say, raw):
        self.ours, self.say, self.raw, self.open, self.ended, self.turn = 0 if me == "phone" else 1, say, raw, {}, {}, threading.Condition()

    def offer(self, items, why="files"):
        """items: (name, bytes)"""
        i = secrets.randbelow(2**30 - 1) * 2 + 2 - self.ours
        self.open[i] = {"items": items, "file": 0, "at": 0, "got": 0, "run": 0}
        self.say("file.offer", id=i, **{"for": why}, files=[{"name": n, "size": len(d)} for n, d in items])
        return i

    def stop(self, i, why="stopped"):
        with self.turn:
            if self.open.pop(i, None):
                self.ended[i] = why
            self.turn.notify_all()
        self.say("file.stop", id=i, why=why)

    def hear(self, m):
        i = m["id"]
        if i % 2 != self.ours:
            return
        with self.turn:
            o = self.open.get(i)
            if not o:
                return
            if m["t"] == "file.stop":
                self.ended[i] = m["why"]
                del self.open[i]
            elif m["t"] == "file.answer":
                if m["file"] >= len(o["items"]) or m["at"] > len(o["items"][m["file"]][1]):
                    raise Bad("answer")
                o.update(file=m["file"], at=m["at"], got=m["at"], run=o["run"] + 1)
                threading.Thread(target=self._send, args=(i, o, o["run"]), daemon=True).start()
            elif m["t"] == "file.got":
                if m["file"] == o["file"]:
                    o["got"] = m["at"]
                if m["file"] == len(o["items"]) - 1 and m["at"] == len(o["items"][-1][1]):
                    self.ended[i] = "done"
                    del self.open[i]
            self.turn.notify_all()

    def _send(self, i, o, run):
        try:
            while True:
                with self.turn:
                    data = o["items"][o["file"]][1]
                    self.turn.wait_for(lambda: self.open.get(i) is not o or o["run"] != run or o["at"] - o["got"] < LIMITS["fileWindow"])
                    if self.open.get(i) is not o or o["run"] != run:
                        return
                    file, at = o["file"], o["at"]
                    piece = data[at:at + min(LIMITS["fileChunk"], LIMITS["fileWindow"] - (at - o["got"]))]
                    o["at"] += len(piece)
                if piece:
                    self.raw(file_frame(i, file, at, piece))
                else:
                    self.say("file.end", id=i, file=file, hash=b64(hashlib.sha256(data).digest()))
                    if file + 1 == len(o["items"]):
                        return
                    with self.turn:
                        o.update(file=file + 1, at=0, got=0)
        except OSError:
            pass                      # the connection is gone; file.resume goes on later


class VideoIn:
    """What the PC checks about pictures before a decoder sees them"""

    def __init__(self):
        self.video, self.picture, self.parts, self.flags, self.began = None, None, b"", 0, False

    def start(self, video):
        self.__init__()
        self.video = video

    def data(self, head, data):
        """A whole picture (number, flags, ms, bytes), or None"""
        if self.video is None or head["video"] != self.video:
            return None               # of one that was stopped; the bytes still count for videoPerSecond
        new = not self.parts
        if new and self.picture is not None and head["picture"] <= self.picture:
            raise Bad("order")
        if not new and (head["picture"] != self.picture or head["flags"] & 3 != self.flags):
            raise Bad("a picture within another")
        self.picture, self.flags, self.parts = head["picture"], head["flags"] & 3, self.parts + data
        if len(self.parts) > LIMITS["videoPicture"]:
            raise Bad("picture")
        if not head["flags"] & LAST:
            return None
        whole, self.parts = self.parts, b""
        return self.picture, self.flags, head["ms"], whole


# ---------------------------------------------------------------- pairing
def b64(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).decode().rstrip("=")


def unb64(text: str, size: int) -> bytes:
    if not re.fullmatch(r"[A-Za-z0-9_-]*", text):
        raise Bad("base64")
    try:
        data = base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))
    except ValueError as e:
        raise Bad("base64") from e
    if len(data) != size or b64(data) != text:
        raise Bad("base64")
    return data


def proof(secret, who, pc, phone) -> bytes:
    return hmac.digest(secret, TAG + who.encode() + pc + phone, "sha256")


def commitment(nonce, pc, phone) -> bytes:
    return hashlib.sha256(TAG + b"commit" + nonce + pc + phone).digest()


def code(pc, phone, nonce_pc, nonce_phone) -> str:
    return "%06d" % (int.from_bytes(hashlib.sha256(TAG + b"code" + pc + phone + nonce_pc + nonce_phone).digest()[:8], "big") % 1000000)


def private(address: str) -> bool:
    """An IPv4 address of a home network"""
    m = re.fullmatch(r"([0-9]{1,3})\.([0-9]{1,3})\.([0-9]{1,3})\.([0-9]{1,3})", address)
    if not m or any(int(x) > 255 or str(int(x)) != x for x in m.groups()):
        return False
    a, b = int(m[1]), int(m[2])
    return a == 10 or (a == 172 and 16 <= b <= 31) or (a, b) in ((192, 168), (169, 254))


def link(port, pc, secret, addresses) -> str:
    return f"SHELF-PHONE:1:{port}:{b64(pc)}:{b64(secret)}:{','.join(addresses)}"


def read_link(text, loopback=False):
    """(port, pc, secret, addresses); loopback only for tests"""
    m = re.fullmatch(r"SHELF-PHONE:1:([0-9]{1,5}):([\w-]{43}):([\w-]{22}):([0-9.,]{7,63})", text, re.A)
    if not m or not 1 <= int(m[1]) <= 65535 or str(int(m[1])) != m[1]:
        raise Bad("link")
    addresses = m[4].split(",")
    if len(addresses) > 4 or not all(private(a) or (loopback and a == "127.0.0.1") for a in addresses):
        raise Bad("link")
    return int(m[1]), unb64(m[2], 32), unb64(m[3], 16), addresses


# ---------------------------------------------------------------- a connection
def make_identity(folder: Path, name="phone"):
    folder.mkdir(parents=True, exist_ok=True)
    key, cert = folder / f"{name}.key", folder / f"{name}.crt"
    if not cert.exists():
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes", "-keyout", key, "-out", cert,
                        "-days", "36500", "-subj", "/CN=Shelf Phone"], check=True, capture_output=True)
    return key, cert, hashlib.sha256(ssl.PEM_cert_to_DER_cert(cert.read_text())).digest()


class Wire:
    """TLS to the PC; `pin` is the hash its certificate must have"""

    def __init__(self, port, key=None, cert=None, pin=None, version=ssl.TLSVersion.TLSv1_3, timeout=10):
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.check_hostname, ctx.verify_mode = False, ssl.CERT_NONE      # the hash is compared below, before anything is said
        ctx.minimum_version = version
        ctx.maximum_version = version
        if cert:
            ctx.load_cert_chain(cert, key)
        raw = socket.create_connection(("127.0.0.1", port), timeout)
        try:
            self.sock = ctx.wrap_socket(raw)
        except Exception:
            raw.close()
            raise
        self.pc = hashlib.sha256(self.sock.getpeercert(True)).digest()
        if pin and self.pc != pin:
            self.sock.close()
            raise Bad("another PC's certificate")
        self.schema, self.lock = Schema("pc"), threading.Lock()

    def say(self, t, **fields):
        self.raw(frame(json.dumps({"t": t, **fields}, ensure_ascii=False).encode("utf-8", "surrogatepass")))

    def raw(self, data):
        with self.lock:
            self.sock.sendall(data)

    def _take(self, n):
        out = b""
        while len(out) < n:
            try:
                got = self.sock.recv(n - len(out))
            except BlockingIOError:      # not the PC's: Python reads the errno of the thread that writes meanwhile
                time.sleep(0.002)
                continue
            if not got:
                raise EOFError("closed")
            out += got
        return out

    def hear(self, timeout=10):
        """The next message this side knows; EOFError when the PC has hung up"""
        self.sock.settimeout(timeout)
        while True:
            try:
                size, kind = struct.unpack(">IB", self._take(5))
                if not 2 <= size <= LIMITS["frame"] or kind not in (JSON_FRAME, FILE_FRAME):
                    raise Bad("frame")
                if kind == FILE_FRAME:
                    if size > LIMITS["fileChunk"] + 15:
                        raise Bad("frame")
                    head, data = read_head(kind, self._take(size - 1))
                    return {"t": "(file)", "head": head, "data": data}
                if m := self.schema.check(self._take(size - 1)):
                    return m
            except TimeoutError:
                raise
            except (ConnectionError, ssl.SSLError) as e:
                raise EOFError("closed") from e

    def want(self, t, timeout=10):
        while (m := self.hear(timeout))["t"] != t:
            if m["t"] in ("bye", "pair.no"):
                raise Bad(m.get("why", "no"))
        return m

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


def png(rgb, size=48):
    """A plain rounded square, as an app's icon"""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    r, rows = size // 4, b""
    for y in range(size):
        rows += b"\0"
        for x in range(size):
            dx, dy = max(r - x, x - (size - 1 - r), 0), max(r - y, y - (size - 1 - r), 0)
            rows += bytes((*rgb, 255 if dx * dx + dy * dy <= r * r else 0))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


class Phone:
    """The whole made-up phone: pairs, keeps the PC's hash, answers"""
    NAME = "Galaxy S23"

    def __init__(self, folder, name=NAME, can=None, release="16"):
        self.folder, self.name, self.can, self.release = Path(folder), name, list(SPEC["can"]["phone"] if can is None else can), release
        self.key, self.cert, self.hash = make_identity(self.folder)
        self.known = self.folder / "pc.json"
        self.wire, self.sent, self.replies, self.dismissed, self.seen_ids = None, [], [], [], set()
        self.battery, self.charging, self.ended, self.fail_sending = 82, False, None, None
        self.threads, self.messages = invented()
        self.pc_can, self.clips, self.pages, self.rings, self.media_asked, self.calls_done, self.inputs, self.focus, self.shown = [], [], [], [], [], [], [], None, []
        self.pc_media, self.pc_art = {}, {}
        self.files, self.out, self.accept = FilesIn("phone"), None, True      # accept: what the person answers; None leaves the question open
        self.movie, self.video, self.scan = None, None, ("Scan.pdf", b"%PDF-1.4\n% made up\n")     # movie: (width, height, [(flags, bytes)]), H.264 with start codes

    # -- pairing
    @property
    def pin(self):
        return bytes.fromhex(json.loads(self.known.read_text())["pc"]) if self.known.exists() else None

    def remember(self, pc, port):
        self.known.write_text(json.dumps({"pc": pc.hex(), "port": port}))

    def connect(self, port, pin=None):
        self.wire = Wire(port, self.key, self.cert, pin)
        self.wire.say("hello", v=SPEC["version"], name=self.name, app="0.1")
        if self.out:                  # the files that were on their way stay with the phone
            self.out.say, self.out.raw = self.wire.say, self.wire.raw
        else:
            self.out = FilesOut("phone", self.wire.say, self.wire.raw)
        return self.wire.want("hello")

    def pair(self, text):
        port, pc, secret, _ = read_link(text, loopback=True)
        if not self.connect(port, pc)["paired"]:
            self.wire.say("pair.qr", proof=b64(proof(secret, "phone", pc, self.hash)))
            if unb64(self.wire.want("pair.done")["proof"], 32) != proof(secret, "pc", pc, self.hash):
                raise Bad("the PC doesn't know the secret")
        self.remember(pc, port)
        self.greet()

    def pair_by_code(self, port, confirm):
        """confirm(code) says whether the person pressed Pair"""
        self.connect(port)
        self.wire.say("pair.start")
        promise = unb64(self.wire.want("pair.commit")["commit"], 32)
        mine = secrets.token_bytes(32)
        self.wire.say("pair.nonce", nonce=b64(mine))
        theirs = unb64(self.wire.want("pair.reveal")["nonce"], 32)
        if commitment(theirs, self.wire.pc, self.hash) != promise:
            raise Bad("the PC changed its number")
        if not confirm(code(self.wire.pc, self.hash, theirs, mine)):
            self.wire.say("pair.no")
            self.wire.close()
            return False
        self.wire.say("pair.ok")
        self.wire.want("pair.ok", 130)
        self.remember(self.wire.pc, port)
        self.greet()
        return True

    def again(self, port):
        """Connect as a phone that is paired; forgets the PC when that says so"""
        try:
            if not self.connect(port, self.pin)["paired"]:
                raise Bad("not-paired")
        except Bad as e:
            if str(e) == "not-paired":
                self.known.unlink(missing_ok=True)
            raise
        self.greet()

    # -- daily life
    def greet(self):
        self.state()
        for pkg, (_, rgb) in APPS.items():
            self.wire.say("icon", pkg=pkg, png=base64.b64encode(png(rgb)).decode())

    def state(self):
        self.wire.say("state", battery=self.battery, charging=self.charging, system="android", release=self.release, can=self.can)

    def note(self, key, pkg, title, text, reply=False, **more):
        self.wire.say("note", **{"key": key, "pkg": pkg, "app": APPS[pkg][0], "title": title, "text": text, "when": int(time.time() * 1000), "reply": reply, **more})

    def receive(self, thread, text):
        """A text comes in"""
        self.messages.setdefault(thread, []).append({"id": f"s{secrets.randbelow(10**9)}", "out": False, "text": text, "when": int(time.time() * 1000)})
        t = next(t for t in self.threads if t["id"] == thread)
        t["unread"] += 1
        self.wire.say("sms.new", thread=thread)

    def call(self, state="ringing", number="+1" + "5555550100", name="Mara Lindholm", id="call-1"):
        self.wire.say("call", id=id, state=state, number=number, name=name, when=int(time.time() * 1000), can=["silence", "decline", "answer"] if state == "ringing" else [])

    def play(self, playing=True, title="Paper Boats", artist="The Invented", album="Nothing Real", at=61000, length=200000, rgb=(230, 90, 70)):
        self.wire.say("media", id="player-1", app="Music", title=title, artist=artist, album=album, playing=playing, at=at, length=length, can=["play", "pause", "next", "previous", "seek"])
        self.wire.say("media.art", id="player-1", png=base64.b64encode(png(rgb, 96)).decode())

    def _film(self, m):
        """Sends the movie in a loop until it is stopped, never more pictures ahead than allowed"""
        width, height, pictures = self.movie
        n, began = 0, time.monotonic()
        self.wire.say("video.on", id=m["id"], what=m["what"], width=width, height=height, turn=0)
        while self.video == m["id"]:
            flags, data = pictures[n % len(pictures)]
            if n - max(self.shown, default=0) > LIMITS["videoBehind"] + 1:
                time.sleep(0.005)
                continue
            n += 1
            parts = [data[i:i + LIMITS["videoChunk"]] for i in range(0, len(data), LIMITS["videoChunk"])]
            try:
                for i, part in enumerate(parts):
                    self.wire.raw(video_frame(m["id"], n, flags | (LAST if i == len(parts) - 1 else 0), int((time.monotonic() - began) * 1000), part))
            except OSError:
                return
            time.sleep(1 / m["fps"])

    def _send(self, m):
        if "sms.send" not in self.can:
            return False, "not-allowed"
        if m["id"] in self.seen_ids:
            return True, None       # asked twice: done once
        if self.fail_sending:
            return False, self.fail_sending
        self.seen_ids.add(m["id"])
        self.sent.append((m["to"], m["text"]))
        thread = next((t for t in self.threads if [w["address"] for w in t["who"]] == [m["to"]]), None)
        if not thread:
            thread = {"id": str(100 + len(self.threads)), "who": [{"address": m["to"]}], "unread": 0}
            self.threads.append(thread)
        self.messages.setdefault(thread["id"], []).append({"id": "o" + m["id"][:8], "out": True, "text": m["text"], "when": int(time.time() * 1000)})
        self.wire.say("sms.new", thread=thread["id"])
        return True, None

    def answer(self, m):
        t, w = m["t"], self.wire
        if t == "ping":
            w.say("pong")
        elif t == "unpair":
            self.known.unlink(missing_ok=True)
            raise EOFError("unpaired")
        elif t == "bye":
            if m["why"] == "not-paired":
                self.known.unlink(missing_ok=True)
            raise EOFError(m["why"])
        elif t == "note.reply":
            self.replies.append((m["key"], m["text"]))
            w.say("done", re=m["re"], ok=True)
        elif t == "note.dismiss":
            self.dismissed.append(m["key"])
        elif t == "sms.threads.get":
            if "sms.read" not in self.can:
                return w.say("done", re=m["re"], ok=False, why="not-allowed")
            rows = sorted(({**t, **{k: self.messages[t["id"]][-1][k] for k in ("text", "when", "out")}} for t in self.threads), key=lambda r: -r["when"])
            w.say("sms.threads", re=m["re"], threads=[{**r, "text": r["text"][:200]} for r in rows[:m["count"]]], more=len(rows) > m["count"])
        elif t == "sms.messages.get":
            if "sms.read" not in self.can:
                return w.say("done", re=m["re"], ok=False, why="not-allowed")
            old = [x for x in self.messages.get(m["thread"], []) if x["when"] < m["before"]]
            w.say("sms.messages", re=m["re"], thread=m["thread"], messages=old[-m["count"]:], more=len(old) > m["count"])
        elif t == "sms.send":
            ok, why = self._send(m)
            w.say("done", re=m["re"], ok=ok, **({"why": why} if why else {}))
        elif t == "state":
            self.pc_can = m["can"]
        elif t == "(file)":
            self._tell(self.files.data(m["head"], m["data"]))
        elif t.startswith("file."):
            self.out.hear(m)
            self._tell(self.files.hear(m))
            if t == "file.offer" and m["id"] in self.files.open and self.accept is not None:
                self._tell(self.files.answer(m["id"], self.accept))
        elif t == "clip":
            self.clips.append(m["text"])
        elif t == "page":
            if good_page(m["url"]):
                self.pages.append(m["url"])
        elif t == "ring":
            self.rings.append(m["on"])
            w.say("ringing", on=m["on"])
        elif t == "media":
            self.pc_media[m["id"]] = m
        elif t == "media.art":
            self.pc_art[m["id"]] = m["png"]
        elif t == "media.gone":
            self.pc_media.pop(m["id"], None)
        elif t == "media.do":
            self.media_asked.append((m["id"], m["what"], m.get("at")))
            if m["what"] in ("play", "pause"):
                self.play(m["what"] == "play")
        elif t == "call.do":
            self.calls_done.append((m["id"], m["what"]))
            w.say("done", re=m["re"], ok=True)
            if m["what"] != "silence":
                self.call("active" if m["what"] == "answer" else "ended", id=m["id"])
        elif t == "focus":
            self.focus = m["on"]
        elif t == "video.start":
            if not self.movie or m["what"] not in self.can:
                return w.say("done", re=m["re"], ok=False, why="refused")
            w.say("done", re=m["re"], ok=True)
            self.video, self.shown = m["id"], [0]
            threading.Thread(target=self._film, args=(m,), daemon=True).start()
        elif t == "video.shown":
            self.shown.append(m["picture"])
        elif t == "video.stop":
            self.video = None
        elif t.startswith("input."):
            if "screen.control" in self.can and m["id"] == self.video:
                self.inputs.append(m)
        elif t == "scan.start":
            w.say("done", re=m["re"], ok=True)
            self.out.offer([self.scan], "scan")

    def _tell(self, answers):
        for a in answers:
            self.wire.say(**a)

    def run(self):
        """Answers until the PC hangs up"""
        try:
            while True:
                try:
                    self.answer(self.wire.hear(3600))
                except TimeoutError:
                    pass
        except (EOFError, OSError, ValueError, Bad) as e:
            self.ended = str(e)

    def start(self):
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()
        return self


APPS = {"com.whatsapp": ("WhatsApp", (37, 211, 102)), "com.google.android.apps.messaging": ("Messages", (26, 115, 232)),
        "com.example.bank": ("Bank", (120, 60, 160)), "com.example.weather": ("Weather", (250, 160, 30))}


def invented():
    now = int(time.time() * 1000)
    minute, hour, day = 60000, 3600000, 86400000
    people = [("1", [("Mara Lindholm", "+15550100")], 1, [
                  (3 * day, 0, "Are we still on for the lake on Saturday?"), (3 * day - 5 * minute, 1, "Yes! I'll bring the small boat."),
                  (2 * hour, 0, "Perfect. Can you pick up bread on the way?"), (2 * hour - minute, 1, "Sure, the dark one from the corner?"),
                  (12 * minute, 0, "Exactly that one 🥖 And maybe some cheese.")]),
              ("2", [("Jonas", "+15550101"), ("Priya", "+15550102"), (None, "+15550103")], 0, [
                  (day, 0, "Rehearsal moves to 7 pm", "+15550101"), (day - hour, 0, "Works for me", "+15550102"), (day - 2 * hour, 0, "", "+15550103", 2)]),
              ("3", [("Dentist Dr. Okafor", "+15550110")], 0, [(5 * day, 0, "Reminder: your appointment is on January 14 at 9:30. Reply C to confirm."), (5 * day - minute, 1, "C")]),
              ("4", [(None, "72345")], 0, [(9 * day, 0, "Your parcel was delivered to the pick-up shop. Open until 8 pm.")])]
    threads, messages = [], {}
    for tid, who, unread, texts in people:
        threads.append({"id": tid, "who": [{"address": a, **({"name": n} if n else {})} for n, a in who], "unread": unread})
        messages[tid] = [{"id": f"{tid}-{i}", "out": bool(out), "text": text, "when": now - ago, **({"from": rest[0]} if rest else {}), **({"extras": rest[1]} if len(rest) > 1 else {})}
                         for i, (ago, out, text, *rest) in enumerate(texts)]
    return threads, messages


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dir", required=True)
    ap.add_argument("--link")
    ap.add_argument("--port", type=int)
    ap.add_argument("--name", default=Phone.NAME)
    a = ap.parse_args()
    phone = Phone(a.dir, a.name)
    if a.link:
        phone.pair(a.link)
    else:
        phone.again(a.port or json.loads(phone.known.read_text())["port"])
    print("connected", flush=True)
    phone.note("0|mara", "com.whatsapp", "Mara Lindholm", "Did you see the photos?", reply=True)
    phone.run()
    print("ended:", phone.ended)


if __name__ == "__main__":
    sys.exit(main())
