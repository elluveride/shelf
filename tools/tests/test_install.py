"""install.sh from start to finish in a bubblewrap root made of a few files, with fake pacman, makepkg, systemctl, mkinitcpio...:
a fresh Arch, a second run, CachyOS with NVIDIA's driver, other desktops and boot loaders, failures on the way, and shelf-uninstall
putting it all back. Not covered: real packages, a real boot, a real login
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
  -Si) [ "$2" != sof-firmware ] || exit 1; echo "Conflicts With  : $(cat "/conflicts/$2" 2>/dev/null || echo None)" ;;   # one package the repositories don't have
  -T) shift; rc=0; for p in "$@"; do [ -f "/db/$p" ] || [ -f "/provides/$p" ] || { echo "$p"; rc=127; }; done; exit $rc ;;
  -R) shift; for p in "$@"; do case $p in -*) ;; *) rm "/db/$p" || exit 1;; esac; done ;;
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
[ ! -f /log/makepkg-breaks ] || exit 1
for p in shelf-shell shelfkit shelf-desktop shelf-debug; do printf pkg | zstd -qc > "$PKGDEST/$p-VERSION-x86_64.pkg.tar.zst"; done'''.replace("VERSION", VERSION),
    # /units: what is enabled
    "systemctl": r'''
echo "$*" >> /log/systemctl
do=$1; shift; units=(); for u in "$@"; do case $u in -*) ;; *) units+=("${u%.service}");; esac; done
dm=/etc/systemd/system/display-manager.service
case $do in
  is-enabled) [ -f "/units/${units[0]}" ] ;;
  enable) for u in "${units[@]}"; do
      [ ! -f "/log/no-$u" ] || exit 1
      case $u in sddm|gdm|plasmalogin) rm -f /units/{sddm,gdm,plasmalogin}; ln -sfn "/usr/lib/systemd/system/$u.service" $dm;; esac; touch "/units/$u"; done ;;
  disable) for u in "${units[@]}"; do rm -f "/units/$u"; case "$(readlink $dm)" in */$u.service) rm $dm;; esac; done; true ;;
  get-default) cat /units-default ;;
  set-default) echo "${units[0]}" > /units-default ;;
  is-active) exit 3 ;;
esac''',
    "mkinitcpio": 'echo "$*" >> /log/mkinitcpio; [ ! -f /log/mkinitcpio-breaks ] || ! grep -q plymouth /etc/mkinitcpio.conf',
    "grub-mkconfig": 'echo "$*" >> /log/grub; [ ! -f /log/grub-breaks ] || exit 1; cp /etc/default/grub "$2"',
    "plymouth-set-default-theme": '[ $# = 0 ] && exec cat /etc/plymouth-theme; echo "$*" > /etc/plymouth-theme',
    "shelf-app-theme": 'echo "$*" >> /log/app-theme',
    "shelf-assets": 'echo "$*" >> /log/assets',
    "lspci": "cat /log/lspci",
    "systemd-detect-virt": "echo none; exit 1",
    "bootctl": "echo /boot",
    **dict.fromkeys(("curl", "flatpak", "fc-cache", "setfacl", "keyd", "xdg-user-dirs-update", "chown"), "exit 0"),
}

FOREIGN = ("limine", "sdboot-manage", "dracut", "booster", "chwd", "nvidia")

CARD = "01:00.0 VGA compatible controller [0300]: {} (rev a1)\n\tSubsystem: Display thing [1043:8882]\n{}01:00.1 Audio device [0403]: HDMI [10de:228e]\n\tKernel driver in use: snd_hda_intel\n"
USED = "\tKernel driver in use: {}\n\tKernel modules: nouveau, nvidia_drm\n"


def card(name, driver=None):
    return CARD.format(name, USED.format(driver) if driver else "")


def usable():
    """bubblewrap can be there and not allowed (containers without user namespaces)"""
    return all(map(shutil.which, ("bwrap", "rsync", "git"))) and subprocess.run(["bwrap", "--unshare-pid", "--unshare-net", "--ro-bind", "/", "/", "true"], capture_output=True).returncode == 0


@unittest.skipUnless(usable(), "needs bubblewrap with user namespaces, rsync and git")
class Install(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.r = Path(self.tmp.name)
        for d in ("fake", "log", "db", "tmp", "proc", "dev", "root", "etc/systemd/system", "etc/mkinitcpio.d", "units", "provides", "conflicts", "boot/loader/entries", "home/taylor/src/packaging/arch/shelf", "home/taylor/src/tools",
                  "usr/bin", "usr/lib", "usr/share/shelf/keyd", "usr/share/sddm/themes/shelf", "usr/share/plymouth/themes/shelf", "var/lib/iwd", "var/lib/sddm", "etc/keyd"):
            (self.r / d).mkdir(parents=True)
        # This computer's programs, without those that install.sh takes as a sign of another boot setup (CachyOS has them)
        (self.r / "tools").mkdir()
        for f in os.scandir("/usr/bin"):
            if not f.name.startswith(FOREIGN):
                (self.r / "tools" / f.name).symlink_to(f"/usr/bin/{f.name}")
        for name, body in FAKES.items():
            f = self.r / "fake" / name
            f.write_text("#!/bin/bash\n" + body + "\n")
            f.chmod(0o755)
        self.write("etc/passwd", f"root:x:0:0::/root:/bin/bash\ntaylor:x:{os.getuid()}:{os.getgid()}::/home/taylor:/bin/bash\n")
        self.write("etc/os-release", 'NAME="Arch Linux"\nID=arch\n')
        self.write("etc/mkinitcpio.d/linux.preset", "")
        self.write("etc/plymouth-theme", "bgrt\n")
        self.write("units-default", "multi-user.target\n")
        self.write("cmdline", "root=UUID=1 rw\n")
        self.write("log/lspci", card("NVIDIA Corporation GA106 [10de:2504]", "nouveau"))
        for u in ("iwd", "systemd-networkd"):
            self.write(f"units/{u}", "")
        self.write("etc/mkinitcpio.conf", "HOOKS=(base udev autodetect block filesystems)\n")
        self.write("boot/loader/entries/arch.conf", "title Arch\noptions root=UUID=1 rw\n")
        self.write("etc/keyd/shelf.conf", "# his own\n")
        self.write("var/lib/iwd/Home.psk", "[Security]\nPassphrase=secret pass\n")
        for f in ("base.conf", "mac-layout.conf"):
            shutil.copy(REPO / "keyd" / f, self.r / "usr/share/shelf/keyd" / f)
        src = self.r / "home/taylor/src"
        for f in ("shelf-uninstall", "shelf-setup", "setup-steps.sh"):
            shutil.copy(REPO / "tools" / f, self.r / "fake" / f)
        for f in ("CMakeLists.txt", "install.sh", "tools/setup-steps.sh", "tools/shelf-update", "packaging/arch/shelf/PKGBUILD"):
            shutil.copy(REPO / f, src / f)
        self.write("home/taylor/src/apple-assets/icons/a.png", "x")

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, path, text):
        (self.r / path).parent.mkdir(parents=True, exist_ok=True)
        (self.r / path).write_text(text)

    def read(self, path):
        return (self.r / path).read_text()

    def install(self, ok=True, folder="src", **env):
        self.run_in(["bash", f"/home/taylor/{folder}/install.sh"], ok, **env)
        self.assertFalse(ok and "Install failed" in self.said, self.said[-3000:])

    def uninstall(self, *args, ok=True):
        self.run_in(["shelf-uninstall", *args], ok)

    def state(self):
        """what decides how this computer starts and behaves"""
        out = {}
        for top in ("etc", "boot", "units", "units-default", "var/lib/sddm"):
            for f in [self.r / top, *(self.r / top).rglob("*")]:
                if f.is_symlink():
                    out[str(f.relative_to(self.r))] = os.readlink(f)
                elif f.is_file():
                    out[str(f.relative_to(self.r))] = f.read_text()
        return out

    def run_in(self, what, ok=True, **env):
        cmd = ["bwrap", "--unshare-pid", "--unshare-net", "--die-with-parent", "--bind", self.r, "/", "--ro-bind", "/usr/bin", "/usr/bin", "--ro-bind", "/usr/lib", "/usr/lib",
               "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib", "/lib", "--symlink", "usr/lib", "/lib64", "--proc", "/proc", "--dev", "/dev", "--clearenv"]
        for k, v in {"PATH": "/fake:/tools", "HOME": "/home/taylor", "USER": "taylor", "LANG": "C.UTF-8", "SHELF_NO_REBOOT": "1", "SHELF_CMDLINE_FILE": "/cmdline", **env}.items():
            cmd += ["--setenv", k, v]
        r = subprocess.run([*cmd, "--chdir", "/", *what], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=120)
        for link in ("bin", "lib", "lib64"):
            (self.r / link).unlink(missing_ok=True)
        self.said = r.stdout + r.stderr
        self.assertEqual(r.returncode == 0, ok, self.said[-3000:])

    def backups(self):
        return sorted(p for p in (self.r / "root/shelf-backup/install").glob("*") if p.is_dir())

    def test_none_of_this_computers_boot_tools(self):
        """On CachyOS the real limine-mkinitcpio was found in here and never ended, and with it the build of the packages"""
        self.run_in(["bash", "-c", "command -v rsync; command -v limine-mkinitcpio sdboot-manage dracut booster || echo none"])
        self.assertEqual(self.said, "/tools/rsync\nnone\n")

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
        kept = self.r / "home/taylor/.local/share/shelf/packages/current"
        self.assertEqual(sorted(kept.glob("*.zst"))[0].name, f"shelf-desktop-{VERSION}-x86_64.pkg.tar.zst")
        self.assertEqual(list((self.r / "home/taylor/.cache").glob("shelf-pkgs*")), [])
        # login, keyboard, network, boot
        self.assertIn("shelf.desktop\nUser=taylor", self.read("var/lib/sddm/state.conf"))
        self.assertEqual(self.read("etc/keyd/shelf.conf"), (REPO / "keyd/base.conf").read_text())
        wifi = self.r / "etc/NetworkManager/system-connections/Home.nmconnection"
        self.assertIn("psk=secret pass", wifi.read_text())
        self.assertEqual(wifi.stat().st_mode & 0o777, 0o600)
        self.assertNotIn("secret pass", self.said)
        ctl = self.read("log/systemctl")
        for line in ("enable NetworkManager", "enable --force sddm", "enable keyd", "disable iwd.service", "set-default graphical.target"):
            self.assertIn(line, ctl)
        self.assertNotRegex(ctl, r"(?m)^(stop|restart|reboot)")   # nothing is torn down under a running system
        self.assertIn("base udev plymouth autodetect", self.read("etc/mkinitcpio.conf"))
        self.assertIn("rw quiet splash\n", self.read("boot/loader/entries/arch.conf"))
        self.assertTrue((self.r / "home/taylor/.local/share/shelf/setup-assistant.pending").exists())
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

    def only_packages(self):
        """pacman -U of Shelf's packages on a fresh Arch: everything is there and nothing is on"""
        for p in ("shelf-desktop", "shelf-session", "shelf-shell", "kwin", "plasma-workspace"):
            self.write(f"db/{p}", "1-1\n")
        for f in ("shelf.desktop", "shelf-safe.desktop", "plasma.desktop"):
            self.write(f"usr/share/wayland-sessions/{f}", "")
        (self.r / "etc/keyd/shelf.conf").unlink()

    def test_shelf_setup_after_the_packages_alone(self):
        self.only_packages()
        self.write("usr/share/shelf/own/wallpapers/tide-dark.jpg", "tide")
        before = self.state()
        self.run_in(["shelf-setup"])
        for words in ("switch on NetworkManager from the next start, and systemd-networkd off, and iwd off", "Alt works as the Cmd key", "Shelf's (SDDM); there is none now",
                      "plasma-desktop", "open the Setup Assistant", "Nothing was changed"):
            self.assertIn(words, self.said)
        self.assertEqual(self.state(), before)
        self.assertFalse((self.r / "var/lib/shelf").exists())
        self.assertFalse((self.r / "root/shelf-backup").exists())
        self.run_in(["shelf-setup", "--apply"])
        for u in ("sddm", "NetworkManager", "bluetooth", "keyd", "power-profiles-daemon"):
            self.assertTrue((self.r / "units" / u).exists(), u)
        self.assertEqual(self.read("units-default"), "graphical.target\n")
        self.assertEqual(self.read("usr/share/shelf/login/wallpaper.jpg"), "tide")   # the desktop's own, where there are no files of Apple's
        self.assertIn("shelf.desktop\nUser=taylor", self.read("var/lib/sddm/state.conf"))
        self.assertTrue((self.r / "home/taylor/.local/share/shelf/setup-assistant.pending").exists())
        for p in ("plasma-desktop", "noto-fonts-cjk", "power-profiles-daemon"):   # Plasma's session file came with Shelf: that is no other desktop
            self.assertTrue((self.r / "db" / p).exists(), p)
        self.assertNotRegex(self.read("log/systemctl"), r"(?m)^(stop|start|restart|reboot)|--now")
        self.assertFalse((self.r / "log/mkinitcpio").exists())   # the start of the computer is install.sh's
        self.run_in(["shelf-setup"])
        for words in ("NetworkManager is switched on already", "yours (sddm) stays"):
            self.assertIn(words, self.said)
        self.uninstall("--apply")
        after = self.state()
        after.pop("etc/NetworkManager/system-connections/Home.nmconnection")
        self.assertEqual(after, before)

    def test_shelf_setup_keeps_another_desktop(self):
        self.cachyos()
        for p in ("shelf-desktop", "shelf-session", "shelf-shell"):
            self.write(f"db/{p}", "1-1\n")
        before = self.state()
        self.run_in(["shelf-setup", "--apply"])
        self.assertIn("login screen (plasmalogin) stays", self.said)
        self.assertIn("would change the keys in plasma too", self.said)
        after = self.state()
        self.assertEqual({k for k in before.keys() | after.keys() if before.get(k) != after.get(k)}, {"units/power-profiles-daemon"})

    def release(self, version, kwin="1", qt="1"):
        """the folder a tester gets (packaging/test-release)"""
        d = self.r / "home/taylor/shelf-test"
        shutil.rmtree(d, ignore_errors=True)
        (d / "packages").mkdir(parents=True)
        for f in ("packaging/test-release/install.sh", "tools/setup-steps.sh"):
            shutil.copy(REPO / f, d)
        with tempfile.TemporaryDirectory() as t:
            Path(t, ".BUILDINFO").write_text(f"format = 2\ninstalled = kwin-{kwin}-3-x86_64\ninstalled = qt6-base-{qt}-3-x86_64\n")
            for p in ("shelf-desktop", "shelf-session", "shelf-shell", "shelf-kwin"):
                subprocess.run(["bsdtar", "--zstd", "-cf", d / f"packages/{p}-{version}-1-x86_64.pkg.tar.zst", "-C", t, ".BUILDINFO"], check=True)
        sums = subprocess.run("find . -type f -printf '%P\\n' | xargs sha256sum", shell=True, cwd=d, capture_output=True, text=True, check=True).stdout
        (d / "SHA256SUMS").write_text(sums)
        shutil.copy(REPO / "tools/shelf-update", self.r / "fake/shelf-update")
        return d

    @unittest.skipUnless((REPO / "packaging/test-release").is_dir(), "not in the free source tree")
    def test_the_testers_folder(self):
        self.cachyos()
        for p in ("kwin", "qt6-base"):
            self.write(f"db/{p}", "1-1\n")
        before = self.state()
        d = self.release("0.1.0.r1.a")
        # damaged on the way: nothing happens
        with open(d / "packages/shelf-shell-0.1.0.r1.a-1-x86_64.pkg.tar.zst", "ab") as f:
            f.write(b"x")
        self.run_in(["bash", "/home/taylor/shelf-test/install.sh", "--yes"], ok=False)
        self.assertIn("The download is damaged", self.said)
        self.assertFalse((self.r / "db/shelf-shell").exists())
        self.release("0.1.0.r1.a")
        self.run_in(["bash", "/home/taylor/shelf-test/install.sh"], ok=False)   # nobody there to say yes
        self.assertFalse((self.r / "db/shelf-shell").exists())
        self.run_in(["bash", "/home/taylor/shelf-test/install.sh", "--yes"])
        self.assertEqual(self.read("db/shelf-shell").strip(), "0.1.0.r1.a-1")
        self.assertEqual(self.read("var/lib/shelf/desktops-before"), "plasma.desktop\n")
        self.assertNotIn("shelf", self.read("var/lib/shelf/packages-before"))
        self.assertIn("login screen (plasmalogin) stays", self.said)
        self.assertFalse((self.r / "log/limine-mkinitcpio").exists())
        after = self.state()
        self.assertEqual({k for k in before.keys() | after.keys() if before.get(k) != after.get(k)}, {"units/power-profiles-daemon"})
        # a newer one over it, and there is a way back
        self.release("0.1.0.r2.b", kwin="2")
        self.run_in(["bash", "/home/taylor/shelf-test/install.sh", "--yes"])
        self.assertIn("built for KWin 2", self.said)
        self.assertEqual(self.read("db/shelf-shell").strip(), "0.1.0.r2.b-1")
        self.assertTrue(list((self.r / "home/taylor/.local/share/shelf/packages/previous").glob("shelf-shell-0.1.0.r1.a*")))
        self.uninstall("--apply")
        self.assertEqual(self.state(), before)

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

    def cachyos(self):
        """as its installer leaves it: KDE with its own login manager, NVIDIA's driver from a prebuilt kernel module, Limine written by a tool"""
        self.write("etc/os-release", 'NAME="CachyOS Linux"\nID=cachyos\nID_LIKE=arch\n')
        self.write("log/lspci", card("NVIDIA Corporation AD104 [GeForce RTX 4070] [10de:2786]", "nvidia"))
        for p in ("nvidia-utils", "linux-cachyos-nvidia-open", "linux-cachyos", "plasma-desktop", "networkmanager"):
            self.write(f"db/{p}", "620-1\n")
        for f in (self.r / "units").iterdir():
            f.unlink()
        for u in ("NetworkManager", "plasmalogin", "bluetooth"):
            self.write(f"units/{u}", "")
        (self.r / "etc/systemd/system/display-manager.service").symlink_to("/usr/lib/systemd/system/plasmalogin.service")
        self.write("units-default", "graphical.target\n")
        (self.r / "etc/keyd/shelf.conf").unlink()
        (self.r / "etc/mkinitcpio.d/linux.preset").unlink()
        self.write("etc/mkinitcpio.conf", "HOOKS=(base systemd autodetect kms plymouth block filesystems)\n")
        self.write("etc/mkinitcpio.conf.d/10-chwd-kms.conf", "# generated\nHOOKS=(${HOOKS[@]/kms/})\n")
        self.write("etc/plymouth-theme", "cachyos\n")
        self.write("usr/share/plymouth/themes/cachyos/cachyos.plymouth", "")
        self.write("cmdline", "root=UUID=1 rw quiet splash\n")
        self.write("etc/default/limine", 'KERNEL_CMDLINE[default]+=quiet nowatchdog splash rw root=UUID=1\n')
        self.write("boot/limine.conf", "/+CachyOS\n  //linux-cachyos\n  module_path: boot():/x/initramfs#" + "a" * 128 + "\n  cmdline: quiet splash root=UUID=1\n")
        self.write("usr/share/wayland-sessions/plasma.desktop", "")
        self.fake("limine-mkinitcpio", "echo run >> /log/limine-mkinitcpio")

    def fake(self, name, body):
        self.write(f"fake/{name}", f"#!/bin/bash\n{body}\n")
        (self.r / "fake" / name).chmod(0o755)

    def test_cachyos_with_nvidias_driver_keeps_what_it_has(self):
        self.cachyos()
        before = self.state()
        self.install()
        log = self.read("log/pacman")
        self.assertNotRegex(log, r"(?m)^-R")
        self.assertNotIn("vulkan-nouveau", log)
        self.assertIn("own driver (linux-cachyos-nvidia-open nvidia-utils) stays", self.said)
        self.assertFalse((self.r / "root/shelf-backup/nvidia").exists())
        after = self.state()
        changed = {k for k in before.keys() | after.keys() if before.get(k) != after.get(k)}
        self.assertEqual(changed - {"units/power-profiles-daemon"}, {"etc/plymouth-theme"})   # no key, boot option, service or login screen of his
        self.assertIn("login screen (plasmalogin) stays", self.said)
        self.assertIn("keyd: left off", self.said)
        self.assertEqual(self.read("log/limine-mkinitcpio"), "run\n")   # never mkinitcpio beside it: Limine checks the images
        self.assertFalse((self.r / "log/mkinitcpio").exists())
        self.assertNotIn("Install failed", self.said)
        self.uninstall("--apply")
        self.assertEqual(self.state(), before)

    def test_shelfs_login_screen_on_request_and_back(self):
        self.cachyos()
        before = self.state()
        self.install(SHELF_LOGIN="shelf", SHELF_KEYD="pc")
        self.assertIn("sddm.service", os.readlink(self.r / "etc/systemd/system/display-manager.service"))
        self.assertTrue((self.r / "units/keyd").exists())
        subprocess.run(["sleep", "1.1"], check=True)
        self.install(folder="shelf", SHELF_LOGIN="shelf")   # a second run doesn't forget what was there before the first
        self.uninstall()
        self.assertIn("Nothing was changed", self.said)
        self.assertTrue((self.r / "units/keyd").exists() and (self.r / "db/shelf-shell").exists())
        self.uninstall("--apply")
        self.assertEqual(self.state(), before)
        self.assertEqual([p.name for p in (self.r / "db").glob("shelf*")], [])
        self.assertTrue((self.r / "db/kwin").exists())   # not Shelf's to remove
        self.assertIn("kwin", self.read("home/taylor/packages-since-shelf.txt"))

    def test_installed_again_after_an_uninstall(self):
        """what was here before the first time doesn't count any more"""
        self.install()
        self.uninstall("--apply")
        self.assertEqual(self.backups(), [])
        self.assertTrue(list((self.r / "root/shelf-backup").glob("install-undone-*/*/manifest")))   # his old files are still kept
        self.cachyos()   # another desktop and login screen since then
        before = self.state()
        self.install(SHELF_LOGIN="shelf")
        self.assertIn("Other desktops here: plasma", self.said)
        self.uninstall("--apply")
        self.assertEqual(self.state(), before)

    def test_a_fresh_arch_and_back(self):
        before = self.state()
        self.install()
        # a kernel update since then: the entry has changed, and isn't replaced by the old copy
        self.write("boot/loader/entries/arch.conf", self.read("boot/loader/entries/arch.conf").replace("UUID=1", "UUID=2"))
        self.uninstall("--apply")
        before["boot/loader/entries/arch.conf"] = before["boot/loader/entries/arch.conf"].replace("UUID=1", "UUID=2")
        after = self.state()
        for d in (before, after):
            d.pop("etc/NetworkManager/system-connections/Home.nmconnection", None)
        self.assertEqual(after, before)

    def test_uninstall_stops_before_a_computer_without_login_screen(self):
        self.cachyos()
        self.install(SHELF_LOGIN="shelf")
        self.write("log/no-plasmalogin", "")
        now = self.state()
        self.uninstall("--apply", ok=False)
        self.assertEqual(self.state(), now)
        self.assertTrue((self.r / "db/shelf-shell").exists())

    def test_boot_loaders(self):
        self.install()
        limine = "timeout: 5\n/Arch\n    kernel_path: boot():/vmlinuz-linux\n    cmdline: root=UUID=1 rw\n    module_path: boot():/initramfs-linux.img{}\n"
        ownlimine = "TARGET_OS_NAME=x\nKERNEL_CMDLINE[default]=\"root=UUID=1 rw\"\n"
        for name, files, tool, want in (
                ("grub", {"etc/default/grub": "GRUB_TIMEOUT=5\nGRUB_CMDLINE_LINUX_DEFAULT='loglevel=3'\n", "boot/grub/grub.cfg": "old"}, None, ("etc/default/grub", "DEFAULT='loglevel=3 quiet splash'")),
                ("limine", {"boot/limine.conf": limine.format("")}, None, ("boot/limine.conf", "cmdline: root=UUID=1 rw quiet splash\n")),
                ("limine with checksums", {"boot/limine.conf": limine.format("#" + "0" * 128)}, None, None),
                ("limine's tool", {"etc/default/limine": ownlimine, "boot/limine.conf": limine.format("")}, "limine-mkinitcpio", ("etc/default/limine", 'root=UUID=1 rw quiet splash"')),
                # its options come from /proc/cmdline: a line of ours would replace them, root= included
                ("limine's tool without a line", {"etc/default/limine": "ESP_PATH=/boot\n", "boot/limine.conf": limine.format("")}, "limine-mkinitcpio", "manual"),
                ("sdboot-manage", {"etc/sdboot-manage.conf": '#LINUX_OPTIONS=""\n', "boot/loader/entries/a.conf": "options root=UUID=1\n"}, "sdboot-manage", ("etc/sdboot-manage.conf", '\nLINUX_OPTIONS="quiet splash"')),
                ("rEFInd", {"boot/refind_linux.conf": '"Boot with standard options"  "root=UUID=1 rw"\n"Boot to single-user mode"  "root=UUID=1 single"\n'}, None, ("boot/refind_linux.conf", '"root=UUID=1 rw quiet splash"\n"Boot to single-user mode"  "root=UUID=1 single"')),
                ("dracut", {"boot/loader/entries/a.conf": "options root=UUID=1\n"}, "no preset", None)):
            with self.subTest(name):
                shutil.rmtree(self.r / "boot")
                (self.r / "boot").mkdir()
                for f in ("etc/default/grub", "etc/default/limine", "etc/sdboot-manage.conf", "fake/limine-mkinitcpio", "fake/sdboot-manage", "etc/mkinitcpio.d/linux.preset"):
                    (self.r / f).unlink(missing_ok=True)
                if tool != "no preset":
                    self.write("etc/mkinitcpio.d/linux.preset", "")
                if tool in ("limine-mkinitcpio", "sdboot-manage"):
                    self.fake(tool, "true")
                self.write("etc/mkinitcpio.conf", "HOOKS=(base udev block)\n")
                for f, text in files.items():
                    self.write(f, text)
                before = self.state()
                subprocess.run(["sleep", "1.1"], check=True)
                self.install(folder="shelf")
                if want is None:
                    self.assertIn("No boot splash", self.said)
                    self.assertEqual(self.state(), before)
                elif want == "manual":
                    self.assertIn("Bootloader not recognised", self.said)
                    self.assertEqual({f: self.read(f) for f in files}, files)
                else:
                    self.assertIn(want[1], self.read(want[0]))
                    self.assertIn("udev plymouth", self.read("etc/mkinitcpio.conf"))

    def test_grub_that_fails_leaves_the_boot_as_it_was(self):
        self.write("etc/default/grub", 'GRUB_CMDLINE_LINUX_DEFAULT=""\n')
        self.write("boot/grub/grub.cfg", "the old menu")
        self.write("log/grub-breaks", "")
        boot = lambda: {k: v for k, v in self.state().items() if k.startswith("boot/") or k in ("etc/default/grub", "etc/mkinitcpio.conf", "etc/plymouth-theme")}   # noqa: E731
        before = boot()
        self.install()
        self.assertEqual(boot(), before)

    def test_grub_and_back(self, cfg="boot/grub/grub.cfg"):
        self.write("etc/default/grub", "GRUB_TIMEOUT=5\n# quiet splash is what others have\nGRUB_CMDLINE_LINUX_DEFAULT='nowatchdog loglevel=3'\nGRUB_CMDLINE_LINUX=\"\"\n")
        self.write(cfg, self.read("etc/default/grub"))
        before = self.state()
        self.install()
        self.assertIn("loglevel=3 quiet splash'", self.read(cfg))
        self.uninstall("--apply")
        after = self.state()
        for d in (before, after):
            d.pop("etc/NetworkManager/system-connections/Home.nmconnection", None)
        self.assertEqual(after, before)

    def test_grub_with_its_menu_elsewhere(self):
        self.test_grub_and_back("boot/EFI/arch/grub/grub.cfg")

    def test_gnome_with_gdm_and_grub(self):
        self.write("usr/share/wayland-sessions/gnome.desktop", "")
        self.fake("makepkg", FAKES["makepkg"] + "\nprintf '[Desktop Entry]\\nExec=/usr/bin/startplasma-wayland\\n' > /usr/share/wayland-sessions/plasma.desktop")   # it comes with plasma-workspace
        self.write("units/gdm", "")
        self.write("units/NetworkManager", "")
        self.write("units-default", "graphical.target\n")
        (self.r / "etc/systemd/system/display-manager.service").symlink_to("/usr/lib/systemd/system/gdm.service")
        self.write("etc/default/grub", 'GRUB_CMDLINE_LINUX_DEFAULT="loglevel=3 quiet"\n')
        self.write("boot/grub/grub.cfg", self.read("etc/default/grub"))
        before = self.state()
        self.install()
        self.assertIn("login screen (gdm) stays", self.said)
        self.assertIn("Other desktops here: gnome", self.said)
        self.assertIn("gdm.service", os.readlink(self.r / "etc/systemd/system/display-manager.service"))
        self.assertFalse((self.r / "units/sddm").exists())
        self.assertEqual(self.read("boot/grub/grub.cfg"), 'GRUB_CMDLINE_LINUX_DEFAULT="loglevel=3 quiet splash"\n')
        # Plasma without plasma-desktop is a black screen: left out of the list, until it is installed
        self.assertIn("[Desktop Entry]\nTryExec=/usr/bin/kaccess\nExec=/usr/bin/startplasma-wayland\n", self.read("usr/local/share/wayland-sessions/plasma.desktop"))
        self.uninstall("--apply")
        self.assertEqual(self.state(), before)
        self.assertEqual(self.read("log/app-theme"), "leave\n")

    def test_a_failed_build_changes_nothing(self):
        for setup in (lambda: None, self.cachyos):
            setup()
            self.write("log/makepkg-breaks", "")
            before = self.state()
            self.install(ok=False)
            self.assertIn("still starts the way it did", self.said)
            self.assertEqual(self.state(), before)

    def test_what_cant_be_installed_beside_what_is_there(self):
        self.write("db/jack2", "1\n")
        self.write("conflicts/pipewire-jack", "jack2")
        for p in ("mesa", "power-profiles-daemon"):   # mesa-git, tuned-ppd
            self.write(f"provides/{p}", "")
        self.write("units/tlp", "")
        self.install()
        self.assertIn("'pipewire-jack' is left out: it can't be installed beside 'jack2'", self.said)
        for p in ("pipewire-jack", "mesa", "power-profiles-daemon"):
            self.assertFalse((self.r / "db" / p).exists(), p)
        self.assertFalse((self.r / "units/power-profiles-daemon").exists())

    def test_graphics_cards(self):
        """(cards, what is installed) -> packages, words"""
        amd, intel = "Advanced Micro Devices Navi 33 [1002:7480]", "Intel Corporation Raptor Lake-P [8086:a7a0]"
        nv = "NVIDIA Corporation GA106 [10de:2504]"
        gpu = {"vulkan-nouveau", "vulkan-radeon", "vulkan-intel", "intel-media-driver", "linux-firmware-nvidia", "linux-firmware-amdgpu", "nvidia-open"}
        for cards, have, want, words in (
                (card(nv, "nouveau"), (), {"vulkan-nouveau"}, "nouveau"),
                (card(nv, "nvidia"), ("nvidia-580xx-dkms", "nvidia-580xx-utils"), set(), "nvidia-580xx-utils) stays"),
                (card(nv, "nouveau"), ("nvidia-open", "nvidia-utils"), {"nvidia-open"}, "stays"),   # installed, not started yet
                (card(nv), (), {"vulkan-nouveau", "linux-firmware-nvidia"}, "NVIDIA's own would be nvidia-open"),
                (card(nv, "vfio-pci") + card(amd, "amdgpu"), (), {"vulkan-radeon"}, "set aside"),
                (card(amd, "amdgpu"), (), {"vulkan-radeon"}, "RADV"),
                (card(intel, "i915") + card(nv, "nvidia").replace("VGA compatible controller [0300]", "3D controller [0302]"), ("nvidia-open-dkms",), {"vulkan-intel", "intel-media-driver"}, "stays"),
                (card("Red Hat, Inc. Virtio 1.0 GPU [1af4:1050]", "virtio-pci"), (), set(), "Mesa"),
                ("", (), set(), "without glass")):
            with self.subTest(cards + str(have)):
                for p in [*gpu, *(p.name for p in (self.r / "db").glob("nvidia*"))]:
                    (self.r / "db" / p).unlink(missing_ok=True)
                for p in have:
                    self.write(f"db/{p}", "1\n")
                self.write("log/lspci", cards)
                self.install(folder="shelf" if (self.r / "db/shelf-desktop").exists() else "src", SHELF_SKIP_PLYMOUTH="1")
                self.assertEqual({p for p in gpu if (self.r / "db" / p).exists()} - set(have), want - set(have))
                self.assertIn(words, self.said)
                self.assertNotRegex(self.read("log/pacman"), r"(?m)^-R")
        self.write("cmdline", "root=UUID=1 nomodeset modprobe.blacklist=nouveau\n")
        self.write("log/lspci", card(nv))
        self.install(folder="shelf", SHELF_SKIP_PLYMOUTH="1")
        self.assertIn("keep every graphics driver from starting: nomodeset modprobe.blacklist=nouveau", self.said)

    def test_the_driver_switch_is_never_part_of_it(self):
        text = (REPO / "install.sh").read_text()
        self.assertNotIn("shelf-gpu-switch", text)
        self.assertNotRegex(text, r"pacman -R")

    def test_other_systems_are_turned_away(self):
        self.write("etc/os-release", "ID=fedora\n")
        before = self.state()
        self.install(ok=False)
        self.assertIn("for Arch Linux and CachyOS", self.said)
        self.assertEqual(self.state(), before)

    def test_a_folder_that_is_in_the_way_is_kept(self):
        self.write("home/taylor/shelf/mine.txt", "mine")
        self.install()
        (moved,) = (self.r / "home/taylor").glob("shelf.bak-*")
        self.assertEqual((moved / "mine.txt").read_text(), "mine")


if __name__ == "__main__":
    unittest.main()
