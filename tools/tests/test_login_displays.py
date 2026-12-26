"""session/sddm/login-displays: the login screen's monitors as KWin saved them, and hands off when anything is odd."""
import importlib.machinery
import importlib.util
import json
import os
import pwd
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

SCRIPT = Path(__file__).resolve().parents[2] / "session/sddm/login-displays"
ME = pwd.getpwuid(os.getuid())


def edid(maker, product, serial=0x01010101, week=15, year=2020):
    m = sum((ord(c) - 64) << s for c, s in zip(maker, (10, 5, 0)))
    raw = bytearray(128)
    raw[8:18] = bytes([m >> 8, m & 255, product & 255, product >> 8, *serial.to_bytes(4, "little"), week, year - 1990])
    return bytes(raw)


def output(socket, ident, w=1920, h=1080, scale=1, transform="Normal"):
    return {"connectorName": socket, "edidIdentifier": ident, "scale": scale, "transform": transform,
            "mode": {"cvt": {"hdisplay": w, "vdisplay": h}, "flags": 0}}


def place(index, x, y, priority, enabled=True):
    return {"outputIndex": index, "position": {"x": x, "y": y}, "priority": priority, "enabled": enabled, "replicationSource": ""}


ASUS, OTHER, OLD = "AUS 9641 16843009 15 2020 0", "XXX 9216 0 40 2024 0", "DZX 5472 16843009 32 2019 0"
QUERY = """Screen 0: minimum 320 x 200, current 3840 x 1080, maximum 16384 x 16384
HDMI-1 connected primary 1920x1080+0+0 (normal left inverted right x axis y axis) 527mm x 296mm
   1920x1080     60.00*+ 180.00
   1280x720      60.00
DP-1 connected 1920x1080+1920+0 (normal left inverted right x axis y axis) 527mm x 296mm
   2560x1440     60.00
   1920x1080     60.00*+ 240.00
DP-2 disconnected (normal left inverted right x axis y axis)
"""


class LoginDisplays(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)
        self.home = self.root / ME.pw_dir.lstrip("/") / ".config"
        self.home.mkdir(parents=True)
        (self.root / "var/lib/sddm").mkdir(parents=True)
        (self.root / "var/lib/sddm/state.conf").write_text(f"[Last]\nSession=x\nUser={ME.pw_name}\n")
        self.socket("HDMI-A-1", edid("XXX", 9216, 0, 40, 2024))
        self.socket("DP-1", edid("AUS", 9641))
        self.socket("DP-2", None)
        (self.root / "bin").mkdir()
        self.query(QUERY)

    def query(self, text, rc=0):
        (self.root / "query").write_text(text)
        x = self.root / "bin/xrandr"
        x.write_text(f'#!/bin/sh\n[ "$1" = --query ] && {{ cat {self.root}/query; exit {rc}; }}\necho "$@" > {self.root}/ran\n')
        x.chmod(0o755)

    def socket(self, name, data):
        d = self.root / "sys/class/drm" / f"card0-{name}"
        d.mkdir(parents=True, exist_ok=True)
        (d / "status").write_text("connected\n" if data is not None else "disconnected\n")
        (d / "edid").write_bytes(data or b"")

    def save(self, outputs, *setups):
        (self.home / "kwinoutputconfig.json").write_text(json.dumps(
            [{"name": "outputs", "data": outputs}, {"name": "setups", "data": [{"lidClosed": False, "outputs": s} for s in setups]}]))

    def run_it(self):
        ran = self.root / "ran"
        ran.unlink(missing_ok=True)
        r = subprocess.run([SCRIPT], capture_output=True, text=True, timeout=20,
                           env={"PATH": f"{self.root}/bin:/usr/bin", "SHELF_LOGIN_ROOT": str(self.root)})
        self.assertEqual(r.returncode, 0, r.stderr)   # never in the way of the login
        return ran.read_text().strip() if ran.exists() else None

    def owner(self):   # the owner's own file, old single-monitor setups and a monitor that is gone included
        self.save([output("HDMI-A-1", OTHER), output("HDMI-A-1", OLD), output("DP-1", ASUS)],
                  [place(0, 0, 0, 0)], [place(0, 0, 0, 1), place(1, 0, 1080, 2)], [place(1, 0, 0, 0)],
                  [place(0, 0, 1080, 2), place(2, 0, 0, 1)])

    def test_one_above_the_other_with_the_main_one_on_top(self):
        self.owner()
        self.assertEqual(self.run_it(), "--output DP-1 --auto --pos 0x0 --rotate normal --primary "
                                        "--output HDMI-1 --auto --pos 0x1080 --rotate normal")

    def test_negative_places_and_main_below(self):
        self.save([output("HDMI-A-1", OTHER), output("DP-1", ASUS)], [place(0, -1920, 0, 2), place(1, 0, 0, 1)])
        self.assertEqual(self.run_it(), "--output DP-1 --auto --pos 1920x0 --rotate normal --primary "
                                        "--output HDMI-1 --auto --pos 0x0 --rotate normal")

    def test_sockets_swapped(self):
        self.owner()
        self.socket("HDMI-A-1", edid("AUS", 9641))
        self.socket("DP-1", edid("XXX", 9216, 0, 40, 2024))
        self.assertTrue(self.run_it().startswith("--output HDMI-1 --auto --pos 0x0 --rotate normal --primary"))

    def test_scale_rotation_and_another_resolution(self):
        self.save([output("HDMI-A-1", OTHER, transform="Rotated90"), output("DP-1", ASUS, 2560, 1440, scale=1.25)],
                  [place(0, 2048, 0, 2), place(1, 0, 0, 1)])
        self.assertEqual(self.run_it(), "--output DP-1 --mode 2560x1440 --pos 0x0 --rotate normal --primary "
                                        "--output HDMI-1 --auto --pos 2560x0 --rotate left")

    def test_switched_off(self):
        self.save([output("HDMI-A-1", OTHER), output("DP-1", ASUS)], [place(0, 0, 0, 2, False), place(1, 0, 0, 1)])
        self.assertEqual(self.run_it(), "--output DP-1 --auto --pos 0x0 --rotate normal --primary --output HDMI-1 --off")

    def test_hands_off(self):
        both = [output("HDMI-A-1", OTHER), output("DP-1", ASUS)]
        good = [place(0, 0, 1080, 2), place(1, 0, 0, 1)]
        cases = {
            "all off": lambda: self.save(both, [place(0, 0, 0, 2, False), place(1, 0, 0, 1, False)]),
            "a gap": lambda: self.save(both, [place(0, 0, 9000, 2), place(1, 0, 0, 1)]),
            "other monitors": lambda: self.save(both, [place(1, 0, 0, 1)]),
            "no such output": lambda: self.save(both, [place(7, 0, 0, 1), place(1, 0, 0, 2)]),
            "text for a number": lambda: self.save(both, [place(0, "0; reboot", 0, 2), place(1, 0, 0, 1)]),
            "odd rotation": lambda: self.save([both[0], output("DP-1", ASUS, transform="--off")], good),
            "not JSON": lambda: (self.home / "kwinoutputconfig.json").write_text("[" * 100000),
            "no file": lambda: (self.home / "kwinoutputconfig.json").unlink(),
            "a pipe": lambda: os.mkfifo(self.home / "kwinoutputconfig.json"),
            "nobody logged in yet": lambda: (self.root / "var/lib/sddm/state.conf").unlink(),
        }
        for name, spoil in cases.items():
            with self.subTest(name):
                spoil()
                self.assertIsNone(self.run_it())
        self.assertIsNone(self.run_it())

    def test_as_root_the_file_is_read_with_the_users_rights_alone(self):
        """root's supplementary groups stay behind too: a link to a file only they may read must fail"""
        loader = importlib.machinery.SourceFileLoader("login_displays", str(SCRIPT))
        mod = importlib.util.module_from_spec(importlib.util.spec_from_loader("login_displays", loader))
        sys.dont_write_bytecode = True
        loader.exec_module(mod)
        calls, real = [], os.open
        user = pwd.struct_passwd((ME.pw_name, "x", 1000, 1000, "", str(self.root), "/bin/sh"))
        (self.root / ".config").mkdir()
        (self.root / ".config/kwinoutputconfig.json").write_text('[{"name": "outputs", "data": []}, {"name": "setups", "data": []}]')
        names = ("setegid", "seteuid", "setgroups", "initgroups")
        fakes = [mock.patch.object(mod.os, n, lambda *a, n=n: calls.append((n, *a))) for n in names]
        fakes += [mock.patch.object(mod.os, "geteuid", lambda: 0), mock.patch.object(mod.os, "getgroups", lambda: [0, 7]), mock.patch.object(mod, "ROOT", ""),
                  mock.patch.object(mod.os, "open", lambda *a: calls.append(("open",)) or real(*a))]
        for f in fakes:
            f.start()
            self.addCleanup(f.stop)
        self.assertEqual(mod.saved_layout(user), ([], []))
        self.assertEqual(calls, [("initgroups", ME.pw_name, 1000), ("setegid", 1000), ("seteuid", 1000), ("open",),
                                 ("seteuid", 0), ("setegid", 0), ("setgroups", [0, 7])])

    def test_xrandr_fails(self):
        self.owner()
        self.query(QUERY, rc=1)
        self.assertIsNone(self.run_it())


if __name__ == "__main__":
    unittest.main()
