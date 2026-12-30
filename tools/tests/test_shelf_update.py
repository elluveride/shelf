"""shelf-update with fake pacman, sudo and makepkg: when it rebuilds Shelf, that a failed build is tried again, and the way
back: which packages it keeps and what --rollback does with them."""
import os
import pathlib
import shutil
import signal
import subprocess
import tempfile
import time
import unittest

TOOL = pathlib.Path(__file__).resolve().parents[2] / "tools/shelf-update"
FAKES = {
    "sudo": '#!/bin/sh\nexec "$@"\n',
    "flatpak": "#!/bin/sh\nexit 0\n",
    # now/<package> holds the installed version; -U takes it from the file names, all or nothing
    "pacman": """#!/bin/bash
echo "$*" >> "$T/pacman.log"
case "$1" in
  -Syu) cp "$T/new/"* "$T/now/" ;;
  -Q) [ -f "$T/now/$2" ] || exit 1; echo "$2 $(cat "$T/now/$2")" ;;
  -Qq) ls "$T/now" ;;
  -U) [ -f "$T/refuse" ] && exit 1; [ -f "$T/hang" ] && { touch "$T/hanging"; sleep 60; }; shift 2
      for f in "$@"; do [ -s "$f" ] || exit 1; done
      for f in "$@"; do f=${f##*/}; f=${f%-*.pkg.tar.zst}; r=${f##*-}; f=${f%-*}; echo "${f##*-}-$r" > "$T/now/${f%-*}"; done ;;
  -R) shift 2; for p in "$@"; do rm "$T/now/$p"; done ;;
  *) exit 9 ;;
esac
""",
    "makepkg": """#!/bin/bash
echo built >> "$T/builds"
cat PKGBUILD > "$T/what"
[ "$(cat "$T/rc")" = 0 ] || exit "$(cat "$T/rc")"
for p in shelf-shell shelfkit shelf-debug; do cat "$T/pkg" > "$PKGDEST/$p-$(cat "$T/ver" 2>/dev/null || echo 0.1.0.local1)-1-x86_64.pkg.tar.zst"; done
""",
}


class ShelfUpdate(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.t = pathlib.Path(self.tmp.name)
        for d in ("bin", "now", "new", "stamps", "src/packaging/arch/shelf"):
            (self.t / d).mkdir(parents=True)
        (self.t / "src/packaging/arch/shelf/PKGBUILD").touch()
        (self.t / "rc").write_text("0")
        self.pkg = subprocess.run(["zstd", "-qc"], input=b"pkg", capture_output=True, check=True).stdout
        (self.t / "pkg").write_bytes(self.pkg)
        for name, text in FAKES.items():
            (self.t / "bin" / name).write_text(text)
            (self.t / "bin" / name).chmod(0o755)
        self.versions("now", "6.8.4-1", "6.12.1-1")
        self.versions("new", "6.8.4-1", "6.12.1-1")
        (self.t / "stamps/kwin-built-against").write_text("6.8.4-1\n")

    def tearDown(self):
        self.tmp.cleanup()

    def versions(self, where, kwin, qt):
        (self.t / where / "kwin").write_text(kwin)
        (self.t / where / "qt6-base").write_text(qt)

    def update(self, *args, ok=True):
        # without what would lead out of the test's folder: XDG_DATA_HOME once put these stand-ins into a real home
        clean = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "SHELF_"))}
        env = {**clean, "T": str(self.t), "PATH": f"{self.t}/bin:/usr/bin:/bin", "HOME": str(self.t), "SHELF_SRC": str(self.t / "src"), "SHELF_STAMP_DIR": str(self.t / "stamps")}
        r = subprocess.run(["bash", TOOL, *args], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        self.said = r.stdout + r.stderr
        self.assertEqual(r.returncode == 0, ok, self.said)
        builds = self.t / "builds"
        return builds.read_text().count("built") if builds.exists() else 0

    def packages(self, version, *names, where="built"):
        d = self.t / where / version
        d.mkdir(parents=True)
        for n in names or ("shelf-shell", "shelfkit"):
            (d / f"{n}-{version}-1-x86_64.pkg.tar.zst").write_bytes(self.pkg)
        return d

    @property
    def keep(self):
        return self.t / ".local/share/shelf/packages"

    def shelf(self):
        return {f.name: f.read_text().strip() for f in (self.t / "now").glob("shelf*")}

    def kept(self, which):
        d = self.t / ".local/share/shelf/packages" / which
        return sorted(f.name.split("-1-")[0] for f in d.glob("*.zst")) if d.exists() else None

    def test_without_the_source_it_says_what_to_ask_for(self):
        (self.t / "src/packaging/arch/shelf/PKGBUILD").unlink()
        self.versions("new", "6.8.5-1", "6.12.2-1")
        self.assertEqual(self.update(ok=False), 0)
        self.assertIn("Ask for a version built for KWin 6.8.5-1 and Qt 6.12.2", self.said)

    def test_install_keep_and_rollback(self):
        one, two = "0.1.0.r1.aaaaaaa", "0.1.0.r2.bbbbbbb"
        self.update("--install", str(self.packages(one)))
        self.assertEqual(self.shelf(), {"shelf-shell": one + "-1", "shelfkit": one + "-1"})
        self.assertIsNone(self.kept("previous"))
        self.update("--rollback", ok=False)
        self.assertIn("nothing to go back to", self.said)
        # the next version brings one package more
        self.update("--install", str(self.packages(two, "shelf-shell", "shelfkit", "shelf-new")))
        self.assertEqual(self.kept("previous"), [f"shelf-shell-{one}", f"shelfkit-{one}"])
        self.update("--rollback")
        self.assertEqual(self.shelf(), {"shelf-shell": one + "-1", "shelfkit": one + "-1"})   # shelf-new is gone again
        self.assertIn("Restart", self.said)
        self.update("--rollback")   # and forward
        self.assertEqual(self.shelf(), {"shelf-shell": two + "-1", "shelfkit": two + "-1", "shelf-new": two + "-1"})
        self.update("--status")
        self.assertIn(f"Kept (previous): {one}-1", self.said)

    def test_refused_rollback_changes_nothing(self):
        for v in ("0.1.0.r1.a", "0.1.0.r2.b"):
            self.update("--install", str(self.packages(v)))
        (self.t / "refuse").touch()
        self.update("--rollback", ok=False)
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r2.b-1")
        self.assertEqual(self.kept("previous"), ["shelf-shell-0.1.0.r1.a", "shelfkit-0.1.0.r1.a"])
        self.update("--install", str(self.packages("0.1.0.r3.c")), ok=False)
        self.assertEqual(self.kept("current"), ["shelf-shell-0.1.0.r2.b", "shelfkit-0.1.0.r2.b"])

    def test_no_rollback_across_a_new_kwin(self):
        for v in ("0.1.0.r1.a", "0.1.0.r2.b"):
            self.update("--install", str(self.packages(v)))
        self.versions("now", "6.8.5-1", "6.12.1-1")
        self.update("--rollback", ok=False)
        self.assertIn("built for KWin 6.8.4-1", self.said)
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r2.b-1")
        self.update("--rollback", "--anyway")
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r1.a-1")
        self.assertEqual((self.t / "stamps/kwin-built-against").read_text().strip(), "6.8.4-1")   # so the next update rebuilds

    def test_half_a_set_is_never_installed(self):
        for v in ("0.1.0.r1.a", "0.1.0.r2.b"):
            self.update("--install", str(self.packages(v)))
        next((self.t / ".local/share/shelf/packages/previous").glob("shelfkit*")).unlink()
        self.update("--rollback", ok=False)
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r2.b-1")

    def test_damaged_mixed_and_missing_packages(self):
        one, two = "0.1.0.r1.a", "0.1.0.r2.b"
        self.update("--install", str(self.packages(one)))
        d = self.packages(two)
        good = (d / f"shelfkit-{two}-1-x86_64.pkg.tar.zst")
        good.write_bytes(self.pkg[:-3])   # the copy broke off
        self.update("--install", str(d), ok=False)
        self.assertIn("is damaged", self.said)
        good.unlink()   # the library is missing: shell of one version, library of the other
        self.update("--install", str(d), ok=False)
        self.assertIn("lacks packages that are installed: shelfkit", self.said)
        shutil.copy(self.t / f"built/{one}/shelfkit-{one}-1-x86_64.pkg.tar.zst", d)
        self.update("--install", str(d), ok=False)
        self.assertIn("more than one version", self.said)
        self.assertEqual(set(self.shelf().values()), {one + "-1"})
        self.assertEqual(self.kept("current"), [f"shelf-shell-{one}", f"shelfkit-{one}"])
        self.assertFalse((self.keep / "new").exists())
        # keep: half a set would be a rollback to nowhere
        (self.t / f"built/{one}/shelfkit-{one}-1-x86_64.pkg.tar.zst").unlink()
        self.update("--keep", str(self.t / "built" / one), ok=False)
        self.assertIn("lacks: shelfkit", self.said)

    def real(self, version, kwin="6.8.4-1", qt="6.12.1-1"):
        """Packages with a .BUILDINFO, as makepkg makes them."""
        d = self.t / "real" / version
        d.mkdir(parents=True)
        (self.t / ".BUILDINFO").write_text(f"format = 2\ninstalled = kwin-x11-9-9-x86_64\ninstalled = kwin-{kwin}-x86_64\ninstalled = qt6-base-{qt}-x86_64\n")
        for n in ("shelf-shell", "shelfkit"):
            subprocess.run(["bsdtar", "--zstd", "-cf", d / f"{n}-{version}-1-x86_64.pkg.tar.zst", "-C", self.t, ".BUILDINFO"], check=True)
        return d

    def test_packages_built_for_another_kwin(self):
        """Built last week, KWin updated since: they'd run without glass, and nothing would ever rebuild them."""
        self.update("--install", str(self.packages("0.1.0.r1.a")))
        self.versions("now", "6.8.5-1", "6.12.1-1")
        old = self.real("0.1.0.r2.b")
        self.update("--install", str(old), ok=False)
        self.assertIn("built for KWin 6.8.4-1 and Qt 6.12.1; you have KWin 6.8.5-1", self.said)
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r1.a-1")
        self.update("--install", str(old), "--anyway")
        self.assertEqual((self.t / "stamps/kwin-built-against").read_text().strip(), "6.8.4-1")   # the next update rebuilds
        self.versions("now", "6.8.4-2", "6.12.1-3")   # only the package's own number: KWin takes the plugins
        self.update("--install", str(self.real("0.1.0.r3.c")))
        self.assertEqual((self.t / "stamps/kwin-built-against").read_text().strip(), "6.8.4-2")
        # keep writes down what they were built for, not what is there now
        self.versions("now", "6.8.6-1", "6.12.1-1")
        self.update("--keep", str(self.t / "real/0.1.0.r3.c"))
        self.assertEqual((self.keep / "current/built-for").read_text(), "6.8.4-1\n6.12.1\n")

    def test_plain_pacman_in_between_keeps_a_way_back(self):
        self.update("--install", str(self.packages("0.1.0.r1.a")))
        two = self.packages("0.1.0.r2.b")
        for p in ("shelf-shell", "shelfkit"):
            (self.t / "now" / p).write_text("0.1.0.r2.b-1")   # pacman -U
        self.update("--keep", str(two))
        self.assertEqual(self.kept("previous"), ["shelf-shell-0.1.0.r1.a", "shelfkit-0.1.0.r1.a"])
        self.update("--rollback")
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r1.a-1")

    def test_ended_between_two_steps(self):
        one, two = "0.1.0.r1.a", "0.1.0.r2.b"
        for v in (one, two):
            self.update("--install", str(self.packages(v)))
        cur, prev, swap, new = (self.keep / n for n in ("current", "previous", "swap", "new"))
        both = {one: [f"shelf-shell-{one}", f"shelfkit-{one}"], two: [f"shelf-shell-{two}", f"shelfkit-{two}"]}

        def installed(v):
            for p in ("shelf-shell", "shelfkit"):
                (self.t / "now" / p).write_text(v + "-1")
        # a rollback: pacman was through, the folders not (at all, one of three moves, two of three)
        for moves in (0, 1, 2):
            with self.subTest(moves=moves):
                installed(one)
                if moves > 0: cur.rename(swap)      # noqa: E701
                if moves > 1: prev.rename(cur)      # noqa: E701
                self.update("--rollback")           # forward again
                self.assertEqual(self.shelf()["shelf-shell"], two + "-1")
                self.assertEqual((self.kept("current"), self.kept("previous"), swap.exists()), (both[two], both[one], False))
        # an install: pacman was through, new/ still waits for its place
        three = "0.1.0.r3.c"
        shutil.copytree(cur, new)
        for f in new.glob("*.zst"):
            f.rename(new / f.name.replace(two, three))
        (new / "list").write_text((new / "list").read_text().replace(two, three))
        installed(three)
        self.update("--rollback")
        self.assertEqual(self.shelf()["shelf-shell"], two + "-1")
        self.assertEqual(self.kept("previous"), [f"shelf-shell-{three}", f"shelfkit-{three}"])

    def test_one_at_a_time(self):
        self.update("--install", str(self.packages("0.1.0.r1.a")))
        two, three = self.packages("0.1.0.r2.b"), self.packages("0.1.0.r3.c")
        (self.t / "hang").touch()
        # without what would lead out of the test's folder: XDG_DATA_HOME once put these stand-ins into a real home
        clean = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "SHELF_"))}
        env = {**clean, "T": str(self.t), "PATH": f"{self.t}/bin:/usr/bin:/bin", "HOME": str(self.t), "SHELF_STAMP_DIR": str(self.t / "stamps")}
        p = subprocess.Popen(["bash", TOOL, "--install", str(two)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        try:
            for _ in range(200):
                if (self.t / "hanging").exists():
                    break
                time.sleep(0.05)
            self.update("--install", str(three), ok=False)
            self.assertIn("already running", self.said)
            self.update("--status")   # only looks
        finally:
            os.killpg(p.pid, signal.SIGKILL)
            p.wait()
        (self.t / "hang").unlink()
        self.update("--install", str(three))   # the lock went with the process
        self.assertEqual(self.kept("previous"), ["shelf-shell-0.1.0.r1.a", "shelfkit-0.1.0.r1.a"])

    @unittest.skipUnless(shutil.which("unshare") and subprocess.run(["unshare", "-rm", "true"], capture_output=True).returncode == 0, "needs user namespaces")
    def test_full_disk(self):
        """The folder of kept packages is on a disk with no room: nothing is installed or lost; a rollback needs no room."""
        for v in ("0.1.0.r1.a", "0.1.0.r2.b"):
            self.update("--install", str(self.packages(v)))
        self.pkg = subprocess.run(["zstd", "-qc"], input=os.urandom(300_000), capture_output=True, check=True).stdout
        three = self.packages("0.1.0.r3.c")
        full = self.t / "full"
        full.mkdir()
        # without what would lead out of the test's folder: XDG_DATA_HOME once put these stand-ins into a real home
        clean = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "SHELF_"))}
        env = {**clean, "T": str(self.t), "PATH": f"{self.t}/bin:/usr/bin:/bin", "HOME": str(self.t), "SHELF_STAMP_DIR": str(self.t / "stamps"), "SHELF_PKG_DIR": str(full)}
        # (id -u is 0 in there, and shelf-update asks for a normal user)
        (self.t / "bin/id").write_text("#!/bin/sh\necho 1000\n")
        (self.t / "bin/id").chmod(0o755)
        said = subprocess.run(["unshare", "-rm", "bash", "-c", f"""
            mount -t tmpfs -o size=200k t {full}; cp -r {self.keep}/current {self.keep}/previous {full}/
            bash {TOOL} --install {three}; echo "install $?"; ls {full}
            dd if=/dev/zero of={full}/fill bs=1k 2>/dev/null
            bash {TOOL} --rollback; echo "rollback $?"; ls {full}/current"""], env=env, capture_output=True, text=True).stdout
        self.assertIn("couldn't be copied", said)
        self.assertIn("install 1\ncurrent\nprevious\n", said)
        self.assertIn("rollback 0", said)
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r1.a-1")
        self.assertIn("shelf-shell-0.1.0.r1.a", said.split("rollback 0")[1])

    def test_keep_only_what_is_installed(self):
        (self.t / "now/shelf-shell").write_text("0.1.0.r1.a-1")
        self.update("--keep", str(self.packages("0.1.0.r2.b")), ok=False)
        self.assertIsNone(self.kept("current"))
        self.update("--keep", str(self.packages("0.1.0.r1.a")))
        self.update("--install", str(self.t / "built/0.1.0.r2.b"))
        self.update("--rollback")
        self.assertEqual(self.shelf()["shelf-shell"], "0.1.0.r1.a-1")

    def test_an_update_leaves_a_way_back(self):
        self.update("--install", str(self.packages("0.1.0.r1.a")))
        (self.t / "ver").write_text("0.1.0.r2.b")
        self.update("--rebuild")
        self.assertEqual(self.shelf(), {"shelf-shell": "0.1.0.r2.b-1", "shelfkit": "0.1.0.r2.b-1"})   # no debug package
        self.assertEqual(self.kept("previous"), ["shelf-shell-0.1.0.r1.a", "shelfkit-0.1.0.r1.a"])
        self.update("--rebuild")   # the same version again: the one before it stays
        self.assertEqual(self.kept("previous"), ["shelf-shell-0.1.0.r1.a", "shelfkit-0.1.0.r1.a"])

    def test_nothing_new(self):
        self.assertEqual(self.update(), 0)
        self.versions("new", "6.8.5-1", "6.12.1-1")
        self.assertEqual(self.update("--rebuild"), 1)
        self.assertEqual((self.t / "pacman.log").read_text().splitlines().count("-Syu"), 1)   # a rebuild updates nothing else

    def test_kwin(self):
        self.versions("new", "6.8.5-1", "6.12.1-1")
        self.assertEqual(self.update(), 1)
        self.assertEqual(self.update(), 1)   # once

    def test_qt_without_a_stamp(self):
        self.versions("new", "6.8.4-1", "6.12.2-1")
        self.assertEqual(self.update(), 1)
        self.assertEqual((self.t / "stamps/qt-built-against").read_text().strip(), "6.12.2")
        self.assertEqual(self.update(), 1)

    def test_qt_package_release_only(self):
        self.versions("new", "6.8.4-1", "6.12.1-2")
        self.assertEqual(self.update(), 0)

    def repo(self):
        """The source folder as a repository: an old commit checked out, the installed one on another branch."""
        src = self.t / "src"
        git = lambda *a: subprocess.run(["git", "-C", src, "-c", "user.name=t", "-c", "user.email=t@t", *a], check=True, capture_output=True, text=True).stdout.strip()
        git("init", "-q", "-b", "main")
        shas = []
        for n in ("old", "installed"):
            (src / "packaging/arch/shelf/PKGBUILD").write_text(n)
            git("add", "-A")
            git("commit", "-qm", n)
            shas.append(git("rev-parse", "--short", "HEAD"))
        git("branch", "integration")
        git("reset", "-q", "--hard", shas[0])
        return git, shas

    def test_never_builds_an_older_shelf(self):
        git, (old, new) = self.repo()
        self.versions("new", "6.8.5-1", "6.12.1-1")
        (self.t / "now/shelf-shell").write_text(f"0.1.0.r2.{new}-1")
        self.assertEqual(self.update(), 1)
        self.assertEqual((self.t / "what").read_text(), "installed")
        self.assertEqual(len(git("worktree", "list").splitlines()), 1)   # cleaned up
        self.assertEqual(git("rev-parse", "--short", "HEAD"), old)

    def test_newer_source_is_built_as_it_is(self):
        git, (old, new) = self.repo()
        git("reset", "-q", "--hard", new)
        (self.t / "now/shelf-shell").write_text(f"0.1.0.r1.{old}-1")
        self.assertEqual(self.update("--rebuild"), 1)
        self.assertEqual((self.t / "what").read_text(), "installed")

    def test_unknown_installed_version_stops(self):
        self.repo()
        self.versions("new", "6.8.5-1", "6.12.1-1")
        (self.t / "now/shelf-shell").write_text("0.1.0.r9.abcdef0-1")
        self.assertEqual(self.update(ok=False), 0)

    def test_source_without_history_never_replaces_a_known_version(self):
        """No .git (a copy, or git refuses the folder): nobody can tell if it is older than what is installed."""
        self.versions("new", "6.8.5-1", "6.12.1-1")
        (self.t / "now/shelf-shell").write_text("0.1.0.r355.72b9ffc-1")
        self.assertEqual(self.update(ok=False), 0)
        self.assertIn("Nothing was built", self.said)

    def test_failure_says_what_to_do(self):
        self.versions("new", "6.8.5-1", "6.12.1-1")
        (self.t / "rc").write_text("4")
        self.assertEqual(self.update(ok=False), 1)
        self.assertIn("couldn't be rebuilt", self.said)
        self.assertIn("shelf-update --rebuild", self.said)
        self.assertEqual((self.t / "stamps/kwin-built-against").read_text().strip(), "6.8.4-1")

    def test_system_update_that_fails_builds_nothing(self):
        (self.t / "bin/pacman").write_text('#!/bin/sh\ncase "$1" in -Syu) exit 1;; -Q) echo "$2 $(cat "$T/now/$2")";; esac\n')
        self.versions("now", "6.8.5-1", "6.12.1-1")
        self.assertEqual(self.update(ok=False), 0)
        self.assertIn("Shelf was not touched", self.said)

    def test_failed_build_is_tried_again(self):
        self.versions("new", "6.8.4-1", "6.12.2-1")
        (self.t / "rc").write_text("1")
        self.assertEqual(self.update(ok=False), 1)
        (self.t / "rc").write_text("0")
        self.assertEqual(self.update(), 2)
        self.assertEqual(self.update(), 2)


if __name__ == "__main__":
    unittest.main()
