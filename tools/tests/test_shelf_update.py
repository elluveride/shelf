"""shelf-update with fake pacman, sudo and makepkg: when it rebuilds Shelf, that a failed build is tried again, and the way
back: which packages it keeps and what --rollback does with them."""
import os
import pathlib
import subprocess
import tempfile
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
  -U) [ -f "$T/refuse" ] && exit 1; shift 2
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
for p in shelf-shell shelfkit shelf-debug; do echo pkg > "$PKGDEST/$p-$(cat "$T/ver" 2>/dev/null || echo 0.1.0.local1)-1-x86_64.pkg.tar.zst"; done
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
        env = {**os.environ, "T": str(self.t), "PATH": f"{self.t}/bin:/usr/bin:/bin", "HOME": str(self.t), "SHELF_SRC": str(self.t / "src"), "SHELF_STAMP_DIR": str(self.t / "stamps")}
        r = subprocess.run(["bash", TOOL, *args], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        self.said = r.stdout + r.stderr
        self.assertEqual(r.returncode == 0, ok, self.said)
        builds = self.t / "builds"
        return builds.read_text().count("built") if builds.exists() else 0

    def packages(self, version, *names, where="built"):
        d = self.t / where / version
        d.mkdir(parents=True)
        for n in names or ("shelf-shell", "shelfkit"):
            (d / f"{n}-{version}-1-x86_64.pkg.tar.zst").write_text("pkg")
        return d

    def shelf(self):
        return {f.name: f.read_text().strip() for f in (self.t / "now").glob("shelf*")}

    def kept(self, which):
        d = self.t / ".local/share/shelf/packages" / which
        return sorted(f.name.split("-1-")[0] for f in d.glob("*.zst")) if d.exists() else None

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
