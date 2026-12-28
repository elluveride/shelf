#!/usr/bin/env python3
"""Does the shell's main thread ever stand still? Restarts it again and again (`--replace`, as at a login and an update) while Music
runs and reconnects, notifications come in and settings change, with other work on the PC, and watches it with stallwatch
(tools/dev/stallwatch): every time it doesn't answer for STALL_MS, its stack and what the kernel had it waiting for are written down.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHELL_WRAP="bash tools/dev/music-wrap.sh $PWD/build" SHOT_APP_WAIT=1500 SHOT_APP_EXITS=1 \\
  SHOT_APP_CMD='python3 tools/dev/restart-stall.py' tools/dev/kwin-shot.sh build OUT dark-run-stall
  STALL_ROUNDS=40  STALL_MS=500   STALL_BURN=6 processes that only compute   STALL_SYNC=3 that write and fdatasync in ~/.cache
  STALL_GPU=1: the shells draw with the graphics card (default: in software, to spare it)
  STALL_SLOW_SYNC=<ms>: every fdatasync and fsync of the shell takes that much longer, as on a busy disk; the shell must not notice
Fails on a stall while the event loop runs, on one that began before it and lasts over 3 s, and on a restart that takes over 8 s, a setting that was lost.
With STALL_SLOW_SYNC a new shell waits for the old one's saving (up to 10 s), and that is no failure."""
import collections
import json
import os
import random
import re
import signal
import socket
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

env = lambda k, d: int(os.environ.get("STALL_" + k, d))  # noqa: E731
ROUNDS, MS, BURN, SYNC, SLOW = env("ROUNDS", 40), env("MS", 500), env("BURN", 6), env("SYNC", 3), env("SLOW_SYNC", 0)
RUN = os.environ["XDG_RUNTIME_DIR"]
SHELL = os.path.dirname(RUN) + "/prefix/bin/shelf-shell"
LOG = os.path.dirname(RUN) + "/stalls.jsonl"
LIB = RUN + "/watch/stallwatch.so"
subprocess.run([f"{ui.HERE}/stallwatch/build.sh", os.path.dirname(LIB)], check=True)
libs = LIB
if SLOW:
    with open(RUN + "/slowsync.c", "w") as f:
        f.write("#include <unistd.h>\n#include <sys/syscall.h>\nstatic int s(long n, int f){usleep(%d);return syscall(n,f);}\n"
                "int fsync(int f){return s(SYS_fsync,f);}\nint fdatasync(int f){return s(SYS_fdatasync,f);}\n" % (SLOW * 1000))
    subprocess.run(["cc", "-shared", "-fPIC", "-o", RUN + "/slowsync.so", RUN + "/slowsync.c"], check=True)
    libs += " " + RUN + "/slowsync.so"
helpers = []


def helper(code):
    helpers.append(subprocess.Popen([sys.executable, "-c", code], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))


for _ in range(BURN):
    helper("while True: sum(range(10**6))")
for i in range(SYNC):
    helper(f"import os,time\np={os.path.dirname(RUN)!r}+'/busy{i}'\nwhile True:\n f=os.open(p,os.O_CREAT|os.O_WRONLY|os.O_TRUNC)\n"
           " for _ in range(24): os.write(f,os.urandom(1<<20))\n os.fdatasync(f); os.close(f); time.sleep(.3)")


def music():
    """The other end of the line to Music: a server that says what the page would."""
    s = socket.socket(socket.AF_UNIX)
    path = RUN + "/shelf-music.sock"
    if os.path.exists(path):
        os.unlink(path)
    s.bind(path)
    s.listen(8)

    def talk(c):
        try:
            for n in range(100000):
                c.sendall(json.dumps({"state": {"page": "library", "shuffle": n % 2 == 0, "volume": n % 100, "lyrics": False}}).encode() + b"\n")
                time.sleep(0.25)
        except OSError:
            pass
    met = 0
    while True:
        c, _ = s.accept()
        met += 1
        reconnects.append(time.time())
        threading.Thread(target=talk, args=(c,), daemon=True).start()


reconnects = []
threading.Thread(target=music, daemon=True).start()


def owner():
    r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.freedesktop.DBus", "/", "org.freedesktop.DBus",
                        "GetConnectionUnixProcessID", "s", "org.shelf.Shell"], capture_output=True, text=True).stdout
    return json.loads(r)["data"][0] if r else 0


def answers(secs=5):
    t = time.time()
    r = subprocess.run(["gdbus", "call", "--session", "--timeout", str(secs), "--dest", "org.shelf.Shell", "--object-path", "/Shell",
                        "--method", "org.freedesktop.DBus.Peer.Ping"], capture_output=True)
    return r.returncode == 0, time.time() - t


lines = {}


def resolve(stacks):
    """Every address of our own files at once: the shell's debug information takes seconds to open."""
    by = collections.defaultdict(set)
    for s in stacks:
        for obj, _, off in s:
            if "/prefix/" in obj:
                by[obj].add(off)
    for obj, offs in by.items():
        offs = sorted(offs)
        r = subprocess.run(["addr2line", "-Cfe", obj, *[hex(int(o, 16) - 1) for o in offs]], capture_output=True, text=True).stdout.split("\n")
        for n, o in enumerate(offs):
            lines[obj, o] = r[2 * n], re.sub(r"^.*/(shell|shelfkit|apps)/", r"\1/", r[2 * n + 1])
    names = sorted({n for s in stacks for _, n, _ in s if n})
    plain = subprocess.run(["c++filt"], input="\n".join(names), capture_output=True, text=True).stdout.split("\n")
    lines.update(zip(names, plain))


def readable(stack):
    out = []
    for obj, name, off in stack:
        f, where = lines.get((obj, off), ("??", "??"))
        if f == "??":
            f = lines.get(name, name) or off
        if "stallwatch" not in obj:
            out.append(f"{f.split('(')[0]} [{os.path.basename(obj) if where.startswith('??') else where}]")
    return out


random.seed(env("SEED", 1))
times, slow = [], []
saved = set()
procs = []
if ui.window("YouTube Music", 1) is None:
    subprocess.Popen([RUN + "/music-bin/shelf-music"], start_new_session=True)   # the stand-in, never the real one
    time.sleep(3)
start_env = dict(os.environ, LD_PRELOAD=libs, STALLWATCH_LOG=LOG, STALLWATCH_MS=str(MS), QT_FORCE_STDERR_LOGGING="1", SHELF_TRACE_STARTUP="1")
if os.environ.get("STALL_GPU") != "1":
    start_env["LIBGL_ALWAYS_SOFTWARE"] = "1"
for n in range(ROUNDS):
    old, met = owner(), len(reconnects)
    if n % 3 == 2:
        os.kill(old, signal.SIGTERM)   # as systemd does it
    t = time.time()
    p = subprocess.Popen([SHELL, "--replace"], env=start_env, stdout=open(f"{RUN}/shell-{n}.log", "w"), stderr=subprocess.STDOUT, start_new_session=True)
    procs.append(p)
    while time.time() - t < 20 and not (owner() == p.pid or p.poll() is not None):
        time.sleep(0.05)
    took = time.time() - t
    ok, _ = answers(15)
    times.append(took)
    if owner() != p.pid or not ok or took > (18 if SLOW else 8):
        slow.append((n, round(took, 1), ok, p.poll(), open(f"{RUN}/shell-{n}.log").read()[-300:]))
    # what a shell has to do at any time, right after the start as well as later
    end = time.time() + random.choice([1.0, 3.0, 6.0])
    while time.time() < end:
        what = random.choice(["ShowHud", "note", "note", "cc", "nc", "none"])
        if what == "note":
            name = f"App {n} {time.time():.0f}"
            r = subprocess.run(["gdbus", "call", "--session", "--timeout", "10", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications",
                            "--method", "org.freedesktop.Notifications.Notify", name, "0", "org.shelf.textedit", "Hello", f"{n}",
                            "[]", "{}", "1500"], capture_output=True)   # an app it doesn't know yet: that is saved
            if r.returncode == 0:
                saved.add(name)
        elif what == "ShowHud":
            subprocess.run(["gdbus", "call", "--session", "--timeout", "10", "--dest", "org.shelf.Shell", "--object-path", "/Shell", "--method", "org.shelf.Shell.ShowHud", "volume", "0.4"], capture_output=True)
        elif what in ("cc", "nc"):
            m = {"cc": "ToggleControlCenter", "nc": "ToggleNotificationCenter"}[what]
            for _ in range(2):
                subprocess.run(["gdbus", "call", "--session", "--timeout", "10", "--dest", "org.shelf.Shell", "--object-path", "/Shell", "--method", "org.shelf.Shell." + m], capture_output=True)
                time.sleep(0.3)
        time.sleep(0.2)
    if len(reconnects) == met:
        time.sleep(1.5)
    if n % 10 == 9:
        print(f"info {n + 1} restarts, longest {max(times):.1f} s, Music reconnected {len(reconnects)} times, load {os.getloadavg()[0]:.0f}", flush=True)

for h in helpers:
    h.kill()
events = [json.loads(x) for x in open(LOG)] if os.path.exists(LOG) else []
stalls = [e for e in events if e["event"] == "stall"]
seen = collections.OrderedDict()
resolve([e["stack"] for e in events if "stack" in e])
for i, e in enumerate(events):
    if e["event"] not in ("stall", "late"):
        continue
    s = readable(e["stack"])
    own = [f for f in s if re.search(r"\[(shell|shelfkit)/", f)]
    key = (e.get("phase", "late"), e.get("state", ""), e.get("wchan", ""), tuple(own[:4] or s[:6]))
    k = seen.setdefault(key, [0, 0, s])
    k[0], k[1] = k[0] + 1, max(k[1], e["ms"])
for (phase, state, wchan, own), (times_, ms, s) in sorted(seen.items(), key=lambda x: -x[1][1]):
    print(f"info STALL {phase}: {times_} x, up to {ms} ms, state {state}, kernel {wchan}\n       " + "\n       ".join(s[:16]), flush=True)
over = [e["ms"] for e in events if e["event"] == "over"]
print(f"info stalls that ended: {len(over)}, longest {max(over, default=0)} ms; starts watched: {sum(e['event'] == 'start' for e in events)}", flush=True)
ui.check(f"{ROUNDS} restarts, each done in time and answering", not slow, slow)
conf = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"
missing = lambda: sorted(s for s in saved if s not in open(conf).read())  # noqa: E731
ui.wait_for(lambda: not missing(), 15)
ui.check(f"all {len(saved)} apps that sent something are in shell.conf, whichever shell was quitting", saved and not missing(), missing())
ui.check("Music was there again after nearly every one", len(reconnects) >= ROUNDS * 0.8, len(reconnects))
ui.check(f"the running shell never stood still for {MS} ms", not [e for e in stalls if e["phase"] == "running"], len([e for e in stalls if e["phase"] == "running"]))
ui.check("no start held up for over 3 s", SLOW or not [e for e in stalls if e["phase"] == "before the event loop" and e["ms"] > 3000])
ui.finish()
