"""install.sh from start to finish in a bubblewrap root made of a few files, with fake pacman, makepkg, systemctl, mkinitcpio...:
a fresh Arch, a second run, and a boot image that can't be built. Not covered: real packages, a real boot, a real login
(tools/vm does that, and needs qemu). Nothing outside the temporary folder can be written."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
VERSION = "0.1.0.r9.abcdef0-1"
FAKES = {
    "sudo": 'case "$1" in -v|-n) exit 0;; esac; exec "$@"',
    "pacman": r'''
echo "$*" >> /log/pacman
case "$1" in
  -Si) [ "$2" != sof-firmware ] ;;                     # one package the repositories don't have
  -Sg) exit 1 ;;
  -Syu) ;;
  -S) shift; for p in "$@"; do case $p in -*) ;; *) echo 1-1 > /db/$p;; esac; done ;;
  -Q) shift; [ -f "/db/$1" ] && echo "$1 $(cat "/db/$1")" ;;
  -Qq) shift; if [ $# = 0 ]; then ls /db; else for p in "$@"; do [ -f "/db/$p" ] && echo "$p"; done; fi ;;
  -U) for f in "$@"; do case $f in -*) ;; *) [ -s "$f" ] || exit 1; f=${f##*/}; f=${f%-x86_64.pkg.tar.zst}; r=${f##*-}; f=${f%-*}; echo "${f##*-}-$r" > "/db/${f%-*}";; esac; done ;;
  *) exit 9 ;;
esac''',
    "makepkg": r'''
if [ "$1" = --printsrcinfo ]; then printf '\tmakedepends = cmake\n\tdepends = kwin>=6.8\n\tdepends = qt6-base\n\tdepends = shelfkit\n'; exit 0; fi
echo build >> /log/makepkg
for p in shelf-shell shelfkit shelf-desktop shelf-debug; do printf pkg | zstd -qc > "$PKGDEST/$p-VERSION-x86_64.pkg.tar.zst"; done'''.replace("VERSION", VERSION),
    "systemctl": r'''
echo "$*" >> /log/systemctl
if [ "$1" = is-enabled ]; then shift; [ "$1" = -q ] && shift; case $1 in iwd*|systemd-networkd.service|gdm) exit 0;; esac; exit 1; fi''',
    "mkinitcpio": 'echo "$*" >> /log/mkinitcpio; [ ! -f /log/mkinitcpio-breaks ] || ! grep -q plymouth /etc/mkinitcpio.conf',
    "plymouth-set-default-theme": 'echo "$*" > /etc/plymouth-theme',
    "shelf-assets": 'echo "$*" >> /log/assets',
    "lspci": 'echo "01:00.0 VGA compatible controller [0300]: NVIDIA [10de:2504]"',
    "systemd-detect-virt": "echo none; exit 1",
    "bootctl": "echo /boot",
    **dict.fromkeys(("curl", "flatpak", "fc-cache", "setfacl", "xdg-user-dirs-update", "chown"), "exit 0"),
}


def usable():
    """bubblewrap can be there and not allowed (containers without user namespaces)"""
    return all(map(shutil.which, ("bwrap", "rsync", "git"))) and subprocess.run(["bwrap", "--unshare-pid", "--unshare-net", "--ro-bind", "/", "/", "true"], capture_output=True).returncode == 0


@unittest.skipUnless(usable(), "needs bubblewrap with user namespaces, rsync and git")
class Install(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.r = Path(self.tmp.name)
        for d in ("fake", "log", "db", "tmp", "proc", "dev", "root", "etc", "boot/loader/entries", "home/tanner/src/packaging/arch/shelf", "home/tanner/src/tools",
                  "usr/bin", "usr/lib", "usr/share/shelf/keyd", "usr/share/sddm/themes/shelf", "usr/share/plymouth/themes/shelf", "var/lib/iwd", "var/lib/sddm", "etc/keyd"):
            (self.r / d).mkdir(parents=True)
        for name, body in FAKES.items():
            f = self.r / "fake" / name
            f.write_text("#!/bin/bash\n" + body + "\n")
            f.chmod(0o755)
        self.write("etc/passwd", f"root:x:0:0::/root:/bin/bash\ntanner:x:{os.getuid()}:{os.getgid()}::/home/tanner:/bin/bash\n")
        self.write("etc/arch-release", "")
        self.write("etc/mkinitcpio.conf", "HOOKS=(base udev autodetect block filesystems)\n")
        self.write("boot/loader/entries/arch.conf", "title Arch\noptions root=UUID=1 rw\n")
        self.write("etc/keyd/shelf.conf", "# his own\n")
        self.write("var/lib/iwd/Home.psk", "[Security]\nPassphrase=secret pass\n")
        for f in ("base.conf", "mac-layout.conf"):
            shutil.copy(REPO / "keyd" / f, self.r / "usr/share/shelf/keyd" / f)
        src = self.r / "home/tanner/src"
        for f in ("CMakeLists.txt", "install.sh", "tools/shelf-update", "packaging/arch/shelf/PKGBUILD"):
            shutil.copy(REPO / f, src / f)
        self.write("home/tanner/src/apple-assets/icons/a.png", "x")

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, path, text):
        (self.r / path).parent.mkdir(parents=True, exist_ok=True)
        (self.r / path).write_text(text)

    def read(self, path):
        return (self.r / path).read_text()

    def install(self, ok=True, folder="src", **env):
        cmd = ["bwrap", "--unshare-pid", "--unshare-net", "--die-with-parent", "--bind", self.r, "/", "--ro-bind", "/usr/bin", "/usr/bin", "--ro-bind", "/usr/lib", "/usr/lib",
               "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib", "/lib", "--symlink", "usr/lib", "/lib64", "--proc", "/proc", "--dev", "/dev", "--clearenv"]
        for k, v in {"PATH": "/fake:/usr/bin", "HOME": "/home/tanner", "USER": "tanner", "LANG": "C.UTF-8", "SHELF_NO_REBOOT": "1", **env}.items():
            cmd += ["--setenv", k, v]
        r = subprocess.run([*cmd, "--chdir", "/", "bash", f"/home/tanner/{folder}/install.sh"], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=120)
        for link in ("bin", "lib", "lib64"):
            (self.r / link).unlink(missing_ok=True)
        self.said = r.stdout + r.stderr
        self.assertEqual(r.returncode == 0, ok, self.said[-3000:])

    def backups(self):
        return sorted(p for p in (self.r / "root/shelf-backup/install").glob("*") if p.is_dir())

    def test_fresh_then_again(self):
        self.install()
        self.assertIn("Shelf is installed", self.said)
        self.assertIn("'sof-firmware' not in the repos; skipped", self.said)   # one missing package doesn't stop it
        self.assertEqual(self.read("db/shelf-desktop").strip(), VERSION)
        self.assertFalse((self.r / "db/shelf-debug").exists())
        for p in ("vulkan-nouveau", "kwin", "cmake", "sddm"):
            self.assertTrue((self.r / "db" / p).exists(), p)
        self.assertEqual(self.read("var/lib/shelf/kwin-built-against").strip(), "1-1")
        # the way back starts here
        kept = self.r / "home/tanner/.local/share/shelf/packages/current"
        self.assertEqual(sorted(kept.glob("*.zst"))[0].name, f"shelf-desktop-{VERSION}-x86_64.pkg.tar.zst")
        self.assertEqual(list((self.r / "home/tanner/.cache").glob("shelf-pkgs*")), [])
        # login, keyboard, network, boot
        self.assertIn("shelf.desktop\nUser=tanner", self.read("var/lib/sddm/state.conf"))
        self.assertEqual(self.read("etc/keyd/shelf.conf"), (REPO / "keyd/base.conf").read_text())
        wifi = self.r / "etc/NetworkManager/system-connections/Home.nmconnection"
        self.assertIn("psk=secret pass", wifi.read_text())
        self.assertEqual(wifi.stat().st_mode & 0o777, 0o600)
        self.assertNotIn("secret pass", self.said)
        ctl = self.read("log/systemctl")
        for line in ("enable --force sddm", "enable keyd", "disable iwd.service", "disable gdm", "set-default graphical.target"):
            self.assertIn(line, ctl)
        self.assertNotRegex(ctl, r"(?m)^(stop|restart|reboot)")   # nothing is torn down under a running system
        self.assertIn("base udev plymouth autodetect", self.read("etc/mkinitcpio.conf"))
        self.assertIn("rw quiet splash\n", self.read("boot/loader/entries/arch.conf"))
        self.assertTrue((self.r / "home/tanner/.local/share/shelf/setup-assistant.pending").exists())
        # what it changed is backed up as it was, and the manifest says where it belongs
        (b,) = self.backups()
        self.assertEqual((b / "etc/keyd/shelf.conf").read_text(), "# his own\n")
        self.assertNotIn("plymouth", (b / "etc/mkinitcpio.conf").read_text())
        self.assertNotIn("splash", (b / "boot/loader/entries/arch.conf").read_text())
        for line in (b / "manifest").read_text().splitlines():
            where, copy = line.split("\t")
            self.assertTrue((self.r / copy.lstrip("/")).exists() and (self.r / where.lstrip("/")).exists(), line)
        # again, from the staged copy: no second build, nothing added twice
        subprocess.run(["sleep", "1.1"], check=True)   # another backup folder
        self.install(folder="shelf")
        self.assertIn("already installed; skipping the build", self.said)
        self.assertEqual(self.read("log/makepkg").count("build"), 1)
        self.assertEqual(self.read("etc/mkinitcpio.conf").count("plymouth"), 1)
        self.assertEqual(len(re.findall("splash", self.read("boot/loader/entries/arch.conf"))), 1)

    def test_a_broken_boot_image_is_put_back(self):
        self.write("log/mkinitcpio-breaks", "")
        self.install()
        self.assertIn("restoring the previous initramfs configuration", self.said)
        self.assertNotIn("plymouth", self.read("etc/mkinitcpio.conf"))
        # with the hook there from an earlier run there is nothing to put back: it says so and stops before a restart
        self.write("etc/mkinitcpio.conf", "HOOKS=(base udev plymouth block)\n")
        subprocess.run(["sleep", "1.1"], check=True)   # another backup folder (they are named by the second)
        self.install(ok=False)
        self.assertIn("Don't restart before this works", self.said)

    def test_a_folder_that_is_in_the_way_is_kept(self):
        self.write("home/tanner/shelf/mine.txt", "mine")
        self.install()
        (moved,) = (self.r / "home/tanner").glob("shelf.bak-*")
        self.assertEqual((moved / "mine.txt").read_text(), "mine")


if __name__ == "__main__":
    unittest.main()
