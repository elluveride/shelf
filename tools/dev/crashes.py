#!/usr/bin/env python3
"""Did one of our own programs crash in this test run? test-bus.sh and safe-ctest.sh ask at the end, uidrive.finish() before.
  crashes.py <tag> <since, seconds since 1970>     prints a line per crash; exit code 1 if there was one
Every process of a run carries SHELF_CRASH_TAG in its environment, and systemd-coredump writes that down with the crash, also
when core files are off (SHELF_CORES=1 turns them on). Foreign programs (KDE's portal and the like) don't count."""
import json
import os
import re
import subprocess
import sys
import time

OURS = re.compile(r"(shelf-.*|xdg-desktop-portal-shelf|tst_.*|kwin_wayland)$")
CRASH = "MESSAGE_ID=fc2e22bc6ee647b6b90729ab34a250b1"


def text(v):
    return bytes(v).decode("utf-8", "replace") if isinstance(v, list) else str(v or "")   # journalctl gives bytes as numbers


def parse(lines, tag):
    """[(program, signal, pid)] of our programs with this tag"""
    found = []
    for line in lines:
        j = json.loads(line)
        name = os.path.basename(text(j.get("COREDUMP_EXE")).removesuffix(" (deleted)"))
        if OURS.match(name) and f"SHELF_CRASH_TAG={tag}" in text(j.get("COREDUMP_ENVIRON")).split("\n"):
            found.append((name, text(j.get("COREDUMP_SIGNAL_NAME")), text(j.get("COREDUMP_PID"))))
    return found


def busy():
    r = subprocess.run(["systemctl", "list-units", "--no-legend", "--plain", "systemd-coredump@*"], capture_output=True, text=True)
    return bool(r.stdout.strip())


def crashes(tag, since, settle=1.0):
    time.sleep(settle)           # the kernel hands a crash over before the parent hears of it, writing it down takes a moment
    for _ in range(40):
        if not busy():
            break
        time.sleep(0.25)
    try:
        r = subprocess.run(["journalctl", "--no-pager", "-q", "-o", "json", "--all", "--since", f"@{int(since)}", CRASH], capture_output=True, text=True, errors="replace")
    except FileNotFoundError:
        return []                # no systemd: nobody writes crashes down
    return parse(r.stdout.splitlines(), tag)


if __name__ == "__main__":
    all_ = crashes(sys.argv[1], float(sys.argv[2]))
    for name, sig, pid in all_:
        print(f"FAIL: {name} crashed ({sig}, pid {pid}); SHELF_CORES=1 keeps the core file for coredumpctl")
    sys.exit(1 if all_ else 0)
