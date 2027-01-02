#!/usr/bin/env python3
"""The Android app beside a VPN, in the emulator: one that lets nobody around it, one that leaves the home network out, one that apps may go around.

  ANDROID_ADB_SERVER_PORT=... tools/dev/android-vpn.py

Env as in android-e2e.py. The app reaches the PC over the emulator's Wi-Fi (10.0.2.2 is this computer's loopback), not through adb: only then does a VPN count.
Port 47321 has to be free on 127.0.0.1. The VPN is the stage app's, and leads nowhere."""
import importlib.util
import sys
import tempfile
import time
from pathlib import Path

spec = importlib.util.spec_from_file_location("e2e", Path(__file__).with_name("android-e2e.py"))
e = importlib.util.module_from_spec(spec)
spec.loader.exec_module(e)


def vpn(kind):
    e.shell("logcat -c")
    e.stage("vpn", kind)
    up = kind != "off"
    ok = e.until(lambda: ("VPN CONNECTED" in e.shell("dumpsys connectivity | grep -o 'VPN CONNECTED' | head -1")) == up, 15)
    e.check(f"the VPN is {kind}", ok, e.shell("logcat -d -s Stage AndroidRuntime | tail -5"))
    time.sleep(1)


def compare():
    """Asks for the PC by its address; what the app then shows"""
    e.home()
    e.tap("Compare six digits instead")
    if not e.find("10.0.2.2"):
        e.tap("Address of the PC")
        e.shell("input text 10.0.2.2")
    e.tap("Connect")


def main():
    for apk in (e.APK, e.STAGE):
        print(apk.name, e.adb("install", "-r", apk, t=300).splitlines()[-1])
    e.shell(f"settings put global hide_error_dialogs 1; locksettings set-disabled true; appops set org.shelf.stage ACTIVATE_VPN allow; pm clear {e.ME}; input keyevent 224; wm dismiss-keyguard")
    p = e.fakepc.Pc(Path(tempfile.gettempdir()) / "shelf-vpn-pc", port=47321)
    p.forget()
    p.pairing = True
    e.adb("reverse", "--remove-all")
    try:
        vpn("all")
        compare()
        said = e.until(lambda: next((w for w in e.words() if "VPN" in w or "reached" in w or "answer" in w), None), 25)
        e.check("a VPN that lets nobody by is named as the reason", said and "VPN" in said, said)
        e.both("vpn-all")
        e.check("and nothing reached the PC", not p.sock and p.connections == 0, p.ends)
        e.tap("OK")
        vpn("lan")
        compare()
        e.check("one that leaves the home network out: the digits come", e.until(lambda: p.code and e.find(f"{p.code[:3]} {p.code[3:]}"), 15), (p.code, e.words()))
        e.tap("They match")
        e.check("paired and connected", p.wait("(arrived)", 15), p.ends)
        time.sleep(12)
        e.check("still connected after 12 seconds", p.sock, p.ends)
        for kind in ("off", "lan", "open", "off"):
            p.clear()
            vpn(kind)
            e.check(f"connected with it {kind}", e.until(lambda: p.sock, 45), p.ends[-3:])
        vpn("all")
        e.home()
        if p.sock:
            p.sock.close()
        e.check("the home page names the VPN", e.until(lambda: any("VPN" in w for w in e.words()), 60), e.words())
        vpn("off")
        e.check("back as soon as the VPN is gone", e.until(lambda: p.sock, 60), p.ends[-3:])
    finally:
        e.stage("vpn", "off")
    print(f"RESULT {'FAIL' if e.failures else 'ok'}: {e.checks - len(e.failures)} of {e.checks}" + "".join("\n  " + x for x in e.failures))
    return bool(e.failures)


if __name__ == "__main__":
    sys.exit(main())
