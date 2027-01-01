#!/usr/bin/env python3
"""A PC made of Python: the other end of docs/phone.md, for testing the Android app. Listens on the loopback only.

As a module: Pc. Everything the phone says is kept in `heard`; ask(), send_files() and say() do what the desktop would do."""
import ctypes
import ctypes.util
import hashlib
import secrets
import select
import socket
import struct
import threading
import time
from pathlib import Path

import fakephone as f


class Tls:
    """TLS 1.3 as a server that takes any client certificate and hands it over; its hash is what counts. Python's own ssl refuses what nobody
    has signed before one can look at it, so this speaks to OpenSSL itself."""
    lib, crypto = ctypes.CDLL(ctypes.util.find_library("ssl")), ctypes.CDLL(ctypes.util.find_library("crypto"))
    P, I = ctypes.c_void_p, ctypes.c_int
    for name, gives, *takes in (("TLS_server_method", P), ("SSL_CTX_new", P, P), ("SSL_CTX_ctrl", ctypes.c_long, P, I, ctypes.c_long, P), ("SSL_CTX_use_certificate_file", I, P, ctypes.c_char_p, I),
                                ("SSL_CTX_use_PrivateKey_file", I, P, ctypes.c_char_p, I), ("SSL_CTX_set_verify", None, P, I, P), ("SSL_CTX_set_num_tickets", I, P, ctypes.c_size_t), ("SSL_new", P, P), ("SSL_set_fd", I, P, I),
                                ("SSL_accept", I, P), ("SSL_read", I, P, P, I), ("SSL_write", I, P, ctypes.c_char_p, I), ("SSL_get_error", I, P, I), ("SSL_get1_peer_certificate", P, P), ("SSL_free", None, P), ("SSL_CTX_free", None, P)):
        getattr(lib, name).restype, getattr(lib, name).argtypes = gives, takes
    crypto.i2d_X509.argtypes, crypto.i2d_X509.restype, crypto.X509_free.argtypes = [P, P], I, [P]
    fine = ctypes.CFUNCTYPE(I, I, P)(lambda ok, store: 1)

    def __init__(self, raw, cert, key):
        self.raw, self.lock, self.open = raw, threading.Lock(), True
        ctx = self.lib.SSL_CTX_new(self.lib.TLS_server_method())
        self.lib.SSL_CTX_ctrl(ctx, 123, 0x0304, None)                  # SSL_CTRL_SET_MIN_PROTO_VERSION: TLS 1.3
        self.lib.SSL_CTX_set_num_tickets(ctx, 0)
        if self.lib.SSL_CTX_use_certificate_file(ctx, str(cert).encode(), 1) != 1 or self.lib.SSL_CTX_use_PrivateKey_file(ctx, str(key).encode(), 1) != 1:
            raise OSError("certificate")
        self.lib.SSL_CTX_set_verify(ctx, 3, ctypes.cast(self.fine, self.P))      # has to come, may be anything
        self.ssl = self.lib.SSL_new(ctx)
        self.lib.SSL_CTX_free(ctx)
        raw.setblocking(False)
        self.lib.SSL_set_fd(self.ssl, raw.fileno())
        self._do(lambda: self.lib.SSL_accept(self.ssl), 10)

    def _do(self, run, seconds=None):
        end = time.monotonic() + seconds if seconds else None
        while True:
            with self.lock:
                if not self.open:
                    raise EOFError("closed")
                n = run()
                e = 0 if n > 0 else self.lib.SSL_get_error(self.ssl, n)
            if n > 0:
                return n
            if e not in (2, 3):                                        # wants to read, wants to write
                raise OSError("closed") if e != 6 else EOFError("closed")
            if end and time.monotonic() > end:
                raise OSError("timeout")
            select.select([self.raw] if e == 2 else [], [self.raw] if e == 3 else [], [], 0.5)

    def peer(self):
        x = self.lib.SSL_get1_peer_certificate(self.ssl)
        out = ctypes.create_string_buffer(self.crypto.i2d_X509(x, None))
        self.crypto.i2d_X509(x, ctypes.byref(ctypes.c_void_p(ctypes.addressof(out))))
        self.crypto.X509_free(x)
        return out.raw

    def recv(self, n):
        out = ctypes.create_string_buffer(n)
        got = self._do(lambda: self.lib.SSL_read(self.ssl, out, n))
        return out.raw[:got]

    def sendall(self, data):
        self._do(lambda: self.lib.SSL_write(self.ssl, data, len(data)))      # without partial writes: all or wait

    def close(self):
        with self.lock:
            if self.open:
                self.open = False
                self.raw.close()
                self.lib.SSL_free(self.ssl)


class Pc:
    def __init__(self, folder, name="Desk", can=None, port=0):
        self.folder, self.name, self.can = Path(folder), name, list(f.SPEC["can"]["pc"] if can is None else can)
        self.key, self.cert, self.hash = f.make_identity(self.folder, "pc")
        self.known = self.folder / "phone.txt"
        self.phone = bytes.fromhex(self.known.read_text()) if self.known.exists() else None
        self.secret = secrets.token_bytes(16)
        self.door = socket.create_server(("127.0.0.1", port))
        self.port = self.door.getsockname()[1]
        self.pairing, self.code, self.same, self.accept = False, None, True, True
        self.heard, self.news, self.sock, self.lock = [], threading.Condition(), None, threading.Lock()
        self.files, self.out = f.FilesIn("pc"), None
        self.video, self.pictures, self.shows = f.VideoIn(), [], True
        self.numbers, self.connections, self.ends = 0, 0, []
        threading.Thread(target=self._door, daemon=True).start()

    # ---- the line
    def link(self, address="127.0.0.1", port=None):
        return f.link(port or self.port, self.hash, self.secret, [address])

    def _door(self):
        while True:
            try:
                raw, _ = self.door.accept()
            except OSError:
                return
            threading.Thread(target=self._talk, args=(raw,), daemon=True).start()

    def raw(self, data, sock=None):
        with self.lock:
            (sock or self.sock).sendall(data)

    def say(self, t, sock=None, **fields):
        self.raw(f.frame(f.json.dumps({"t": t, **fields}, ensure_ascii=False).encode("utf-8", "surrogatepass")), sock)

    def _talk(self, raw):
        try:
            s = Tls(raw, self.cert, self.key)
        except OSError as e:
            self.ends.append(f"handshake: {e}")
            raw.close()
            return
        try:
            self._serve(s)
        except (OSError, EOFError) as e:
            self._end(s, str(e))
        except f.Bad as e:
            self._end(s, f"BAD {e}")

    def _end(self, s, why):
        self.ends.append(why)
        if s is self.sock:
            self.sock = None
            self._note({"t": "(left)", "why": why})
        s.close()

    def _take(self, s, n):
        out = b""
        while len(out) < n:
            got = s.recv(n - len(out))
            if not got:
                raise EOFError("closed")
            out += got
        return out

    def _hear(self, s):
        schema = f.Schema("phone")
        while True:
            size, kind = struct.unpack(">IB", self._take(s, 5))
            if not 2 <= size <= f.LIMITS["frame"]:
                raise f.Bad("length")
            payload = self._take(s, size - 1)
            if kind == f.JSON_FRAME:
                if m := schema.check(payload):
                    return m
                raise f.Bad("unknown message from our own app: " + payload[:80].decode())
            head, data = f.read_head(kind, payload)
            return {"t": "(file)" if kind == f.FILE_FRAME else "(video)", "head": head, "data": data}

    def _serve(self, s):
        their = hashlib.sha256(s.peer()).digest()
        m = self._hear(s)
        if m["t"] != "hello" or m["v"] != f.SPEC["version"]:
            return self.say("bye", s, why="version")
        known = self.phone == their
        if not known and (self.phone or not self.pairing):
            self.say("bye", s, why="not-paired")
            return s.close()
        if not known:
            self.say("hello", s, v=f.SPEC["version"], name=self.name, paired=False)
            m = self._hear(s)
            if m["t"] == "pair.qr":
                if f.unb64(m["proof"], 32) != f.proof(self.secret, "phone", self.hash, their):
                    raise f.Bad("proof")
                self._pair(their)
                self.say("pair.done", s, proof=f.b64(f.proof(self.secret, "pc", self.hash, their)))
            elif m["t"] == "pair.start":
                mine = secrets.token_bytes(32)
                self.say("pair.commit", s, commit=f.b64(f.commitment(mine, self.hash, their)))
                m = self._hear(s)
                theirs = f.unb64(m["nonce"], 32)
                self.code = f.code(self.hash, their, mine, theirs)
                self.say("pair.reveal", s, nonce=f.b64(mine))
                m = self._hear(s)
                if m["t"] != "pair.ok" or not self.same:
                    self.say("pair.no", s)
                    raise f.Bad("declined")
                self._pair(their)
                self.say("pair.ok", s)
            else:
                raise f.Bad("stranger")
        self.sock = s
        self.connections += 1
        self.say("hello", v=f.SPEC["version"], name=self.name, paired=True, addresses=["192.168.1.20"])
        if self.out:
            for i, o in list(self.out.open.items()):
                if o["run"]:
                    o["run"] += 1
                    self.say("file.resume", id=i)
        else:
            self.out = f.FilesOut("pc", self.say, self.raw)
        self.say("state", can=self.can)
        self._note({"t": "(arrived)"})
        while True:
            m = self._hear(s)
            self._answer(m)
            if m["t"] not in ("(file)", "(video)"):
                self._note(m)

    def _pair(self, their):
        self.phone, self.pairing = their, False
        self.known.write_text(their.hex())

    def _note(self, m):
        with self.news:
            self.heard.append(m)
            self.news.notify_all()

    def _answer(self, m):
        t = m["t"]
        if t == "(file)":
            self._tell(self.files.data(m["head"], m["data"]))
        elif t == "(video)":
            if (p := self.video.data(m["head"], m["data"])) is not None:
                with self.news:
                    self.pictures.append((time.monotonic(), *p))
                    self.news.notify_all()
                if self.shows:
                    self.say("video.shown", id=self.video.video, picture=p[0])
        elif t.startswith("file."):
            self.out.hear(m)
            self._tell(self.files.hear(m))
            if t == "file.offer" and m["id"] in self.files.open and self.accept is not None:
                self._tell(self.files.answer(m["id"], self.accept))
        elif t == "unpair":
            self.forget()

    def _tell(self, answers):
        for a in answers:
            self.say(**a)

    # ---- what a desktop does
    def forget(self):
        self.phone = None
        self.known.unlink(missing_ok=True)

    def wait(self, test, seconds=15):
        """The first thing heard from now or before that passes; None after the time. `test` is a name or a function"""
        ok = (lambda m: m["t"] == test) if isinstance(test, str) else test
        found = []
        with self.news:
            self.news.wait_for(lambda: bool(found) or any(ok(m) and not found.append(m) for m in self.heard), seconds)
        return found[0] if found else None

    def clear(self):
        with self.news:
            self.heard.clear()

    def ask(self, t, seconds=15, **fields):
        """A request with a number; gives the answer"""
        self.numbers += 1
        n = self.numbers
        self.say(t, re=n, **fields)
        return self.wait(lambda m: m.get("re") == n, seconds)

    def send_files(self, items):
        return self.out.offer(items)

    def start_video(self, what, **more):
        self.numbers += 1
        i = self.numbers
        self.video.start(i)
        self.pictures.clear()
        return i, self.ask("video.start", 90, id=i, what=what, **{"most": 1280, "fps": 30, **more})
