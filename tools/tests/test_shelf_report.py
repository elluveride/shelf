"""shelf-report goes to strangers: no user name, computer name, network, address or file name may be in it, and it must still say
what went wrong."""
import importlib.machinery
import importlib.util
import os
import pwd
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

TOOL = Path(__file__).resolve().parents[2] / "tools/shelf-report"
loader = importlib.machinery.SourceFileLoader("shelf_report", str(TOOL))
spec = importlib.util.spec_from_loader("shelf_report", loader)
report = importlib.util.module_from_spec(spec)
loader.exec_module(report)

ME = pwd.struct_passwd(("wilma", "x", os.getuid(), 1000, "Wilma Feuerstein,Room 3,,", "/home/wilma", "/usr/bin/fish"))
OTHER = pwd.struct_passwd(("fred", "x", 1007, 1007, "", "/home/fred", "/bin/bash"))
PRIVATE = ["wilma", "feuerstein", "fred", "steinbruch", "Muellers Netz", "Cafe_Rosa", "Wilmas Kopfhoerer", "Steuer", "Kuendigung", "Urlaub", "Geheim", "geheim", "notes.txt", "192.168", "fe80", "2a02:",
           "aa:bb:cc", "example.org", "STICK", "hunter2", "Vertrag", "Bewerbung", "4711-0815", "My ", "in Rom"]
LINES = r"""
[   12.100000] shelf-shell[900]: login: desktop after 1500 ms (shell started 300, KWin answered 900)
[   12.200000] shelf-shell[900]: file:///usr/lib/qt6/qml/ShelfKit/MenuList.qml:31: TypeError: Cannot read property 'width' of null
[   12.300000] shelf-shell[900]: QIODevice::read (QFile, "/home/wilma/Documents/Steuer 2026/Bescheid Finanzamt.pdf"): device not open
[   12.400000] shelf-finder[901]: can't open /home/wilma/Desktop/Kuendigung.odt: Permission denied
[   12.500000] shelf-finder[901]: couldn't copy My notes.txt
[   12.600000] shelf-finder[901]: thumbnail for /run/media/wilma/STICK/Urlaub in Rom/img 1.jpg failed
[   12.700000] shelf-finder[901]: thumbnail for ~/Geheim/x.png failed, file:///home/wilma/Geheim/x.png too
[   12.800000] kwin_wayland[800]: Window "Bewerbung bei Firma Schiefer – Kate" has no decoration
[   12.900000] kwin_wayland[800]: kwin_core: Failed to open drm device /dev/dri/card1: No such file or directory
[   13.000000] sddm[400]: Authentication for user  "wilma"  successful
[   13.100000] shelf-net-agent[950]: secrets for Muellers Netz (aa:bb:cc:dd:ee:ff) from 192.168.178.20 and fe80::1ff:fe23:4567:890a and 2a02:8109:1:2:3:4:5:6
[   13.200000] shelf-net-agent[950]: Wilmas Kopfhoerer wants to pair; password=hunter2
[   13.300000] shelf-agent[960]: steinbruch: mail from someone@example.org about 'Vertrag mit Fred'
[   13.400000] nouveau 0000:01:00.0: fifo: fault 01 [WRITE] at 0000000000120000 engine 40
[   13.500000] startshelf: Shelf couldn't start: KWin ended with an error (exit-code) (details: /home/wilma/.local/state/shelf/last-failed-start.txt)
[   13.600000] monitor DP-1 serial number: 4711-0815
""".strip()


class Report(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name) / "wilma"
        for f in ("Documents/Steuer 2026/Bescheid Finanzamt.pdf", "Desktop/Kuendigung.odt", "Desktop/My notes.txt", ".local/state/shelf/last-failed-start.txt"):
            (self.home / f).parent.mkdir(parents=True, exist_ok=True)
            (self.home / f).write_text("Shelf couldn't start: KWin gave up\nwilma on steinbruch\n")

        def run(*cmd, timeout=20):
            c = " ".join(cmd)
            if cmd[0] == "nmcli":
                return "Muellers Netz\nlo\nWired connection 1" if "NAME" in cmd else "Cafe_Rosa\n\nMuellers Netz"
            if cmd[0] == "bluetoothctl":
                return "Device AA:BB:CC:00:11:22 Wilmas Kopfhoerer"
            if cmd[0] == "journalctl":
                return LINES
            if cmd[0] == "pacman":
                return "shelf-shell 0.1.0.r800.abcdef0-1\nkwin 6.8.4-3\nfirefox 1-1"
            if c.startswith("coredumpctl --no-pager --no-legend"):
                return ("Tue 2026-12-29 10:00:00 CET 900 1000 1000 SIGSEGV present /usr/bin/shelf-shell 3M\n" * 2) + "Tue 2026-12-29 10:00:00 CET 9 1000 1000 SIGABRT present /home/wilma/geheim 3M"
            return ""
        self.patches = [mock.patch.object(report, "run", run), mock.patch.object(report, "HOME", self.home), mock.patch.object(report, "STATE", self.home / ".local/state/shelf"),
                        mock.patch.object(report.pwd, "getpwall", lambda: [ME, OTHER]), mock.patch.object(report.pwd, "getpwuid", lambda _: ME),
                        mock.patch.object(report.os, "uname", lambda: os.uname_result(("Linux", "steinbruch", "7.3.7-arch1-1", "", "x86_64")))]
        for p in self.patches:
            p.start()
            self.addCleanup(p.stop)
        self.addCleanup(self.tmp.cleanup)

    def test_nothing_personal(self):
        text = report.report()
        for word in PRIVATE:
            self.assertNotIn(word.casefold(), text.casefold(), text)

    def test_it_still_says_what_went_wrong(self):
        text = report.report()
        for words in ("login: desktop after 1500 ms", "/usr/lib/qt6/qml/ShelfKit/MenuList.qml:31: TypeError: Cannot read property 'width' of null", "Failed to open drm device /dev/dri/card1", "Permission denied",
                      "nouveau 0000:01:00.0: fifo: fault 01 [WRITE] at 0000000000120000", "KWin ended with an error (exit-code)", "KWin gave up", "kwin 6.8.4-3", "2 times SIGSEGV /usr/bin/shelf-shell", "Authentication for user", "DP-1"):
            self.assertIn(words, text)
        self.assertNotIn("firefox", text)

    def test_a_name_the_installer_gave_hides_nothing(self):
        """CachyOS calls every computer "cachyos": linux-cachyos-nvidia-open has to stay readable, and so have versions and screens"""
        real = report.run
        with mock.patch.object(report.os, "uname", lambda: os.uname_result(("Linux", "cachyos", "7.4.0-6-cachyos", "", "x86_64"))), \
                mock.patch.object(report, "run", lambda *c, timeout=20: "linux-cachyos-nvidia-open 7.4.0-6\nvulkan-icd-loader 1.4.350.0-1" if c[0] == "pacman" else real(*c, timeout=timeout)):
            text = report.report()
        for words in ("kernel 7.4.0-6-cachyos", "linux-cachyos-nvidia-open 7.4.0-6", "vulkan-icd-loader 1.4.350.0-1"):
            self.assertIn(words, text)
        self.assertEqual(report.Cleaner([])("Virtual-1 1440x900@75.00*! for wilma@example.org"), "Virtual-1 1440x900@75.00*! for <mail>")

    def test_the_usb_image_has_a_plain_name(self):
        for name in ("shelf", "shelf-live"):
            with mock.patch.object(report.os, "uname", lambda: os.uname_result(("Linux", name, "7.3", "", "x86_64"))):
                self.assertNotIn(name, dict(report.secrets()))

    def test_a_short_name_is_only_taken_out_as_a_word(self):
        clean = report.Cleaner([("al", "<user>")])
        self.assertEqual(clean("al started Al's signal journal"), "<user> started <user>'s signal journal")

    def test_asks_nothing_of_the_network_and_sends_nothing(self):
        self.assertNotRegex(TOOL.read_text(), r"urllib|socket|requests|curl|http\.client|sudo\b")

    def test_help(self):
        self.assertIn("without personal data", subprocess.run([TOOL, "--help"], capture_output=True, text=True).stdout)


if __name__ == "__main__":
    unittest.main()
