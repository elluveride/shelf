"""tools/dev/vm/live-image.sh: the USB image runs on somebody's computer and must leave it alone. Reads the archiso profile it writes, made
from a stand-in for archiso's own "releng". The image itself is built and started in a virtual machine (tools/dev/vm/live.py)."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


@unittest.skipUnless(shutil.which("openssl"), "needs openssl")
class LiveImage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        releng = Path(cls.tmp.name, "releng")
        for f in ("pacman.conf", "packages.x86_64", "profiledef.sh", "efiboot/loader/entries/02-archiso-speech-linux.conf", "syslinux/archiso_sys.cfg", "grub/grub.cfg",
                  "airootfs/etc/systemd/system/multi-user.target.wants/sshd.service", "airootfs/etc/systemd/system/sysinit.target.wants/systemd-timesyncd.service",
                  "airootfs/etc/pacman.d/hooks/zzzz99-remove-custom-hooks-from-airootfs.hook", "airootfs/root/.automated_script.sh"):
            (releng / f).parent.mkdir(parents=True, exist_ok=True)
            (releng / f).write_text("# remove from airootfs!\n")
        (releng / "airootfs/etc/resolv.conf").symlink_to("/run/systemd/resolve/stub-resolv.conf")
        cls.p = Path(cls.tmp.name, "profile")
        subprocess.run(["bash", REPO / "tools/dev/vm/live-image.sh", "--profile", releng, cls.p], check=True)
        cls.etc = cls.p / "airootfs/etc"

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def off(self, path):
        self.assertTrue((self.etc / path).is_symlink() and os.readlink(self.etc / path) == "/dev/null", path)

    def test_nothing_of_the_computers_is_mounted_or_written(self):
        self.off("systemd/system-generators/systemd-gpt-auto-generator")
        for rule in ("64-md-raid-assembly", "69-dm-lvm"):
            self.off(f"udev/rules.d/{rule}.rules")
        for unit in ("systemd-hibernate-clear", "systemd-pstore", "systemd-boot-random-seed", "systemd-boot-update", "systemd-timesyncd"):
            self.off(f"systemd/system/{unit}.service")
        rule = (self.etc / "udev/rules.d/90-shelf-live-disks.rules").read_text()
        self.assertIn('ENV{ID_BUS}!="usb"', rule)
        self.assertIn("blockdev --setro", rule)
        self.assertIn('UDISKS_IGNORE}="1"', rule)
        self.assertFalse((self.etc / "fstab").exists())
        self.assertNotIn("hwclock", (self.etc / "NetworkManager/dispatcher.d/50-live-clock").read_text())

    def test_only_the_services_it_names(self):
        self.assertEqual((self.etc / "systemd/system-preset/00-live.preset").read_text(), "disable *\n")
        left = [f.name for f in (self.etc / "systemd/system").rglob("*") if "sshd" in f.name or "networkd" in f.name]
        self.assertEqual(left, [])
        # with archiso's link to systemd-resolved, which doesn't run, no name would be found
        self.assertFalse((self.etc / "resolv.conf").is_symlink())

    def test_boot_menus(self):
        menus = [*self.p.glob("efiboot/loader/entries/*"), self.p / "syslinux/syslinux.cfg", self.p / "grub/loopback.cfg"]
        text = "\n".join(f.read_text() for f in menus)
        self.assertNotIn("Arch Linux", text)
        lines = [x for x in text.splitlines() if "archisobasedir=" in x]
        self.assertEqual(len(lines), 6)
        self.assertEqual(sum("nomodeset" in x for x in lines), 3)
        for x in lines:
            self.assertRegex(x, r"cow_spacesize=\d+%")
            self.assertRegex(x, r"(archisosearchuuid=%ARCHISO_UUID%|img_dev=UUID=\$\{stick_uuid\})")

    def test_start_needs_no_program_that_is_missing(self):
        self.assertNotRegex((self.etc / "mkinitcpio.conf.d/archiso.conf").read_text(), "pxe|memdisk")

    def test_the_same_programs_as_an_installation(self):
        steps = (REPO / "tools/setup-steps.sh").read_text()
        runtime = re.search(r"^RUNTIME_PKGS=\(([^)]*)\)", steps, re.M)[1].split()
        have = (self.p / "packages.x86_64").read_text().split()
        # the App Store's packages: this system has no package lists, Flatpaks work
        self.assertEqual(set(runtime) - set(have) - {"packagekit", "archlinux-appstream-data"}, set())

    def test_the_report_can_be_read(self):
        """shelf-report replaces the computer's name: with "shelf" it would spoil every line"""
        self.assertNotIn("shelf", re.split(r"\W", (self.etc / "hostname").read_text().strip())[1:] + [(self.etc / "hostname").read_text().strip()])


if __name__ == "__main__":
    unittest.main()
