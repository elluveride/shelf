"""shelf-update with fake pacman, sudo and makepkg: when it rebuilds Shelf, and that a failed build is tried again."""
import os
import pathlib
import subprocess
import tempfile
import unittest

TOOL = pathlib.Path(__file__).resolve().parents[2] / "tools/shelf-update"
FAKES = {
    "sudo": '#!/bin/sh\nexec "$@"\n',
    "flatpak": "#!/bin/sh\nexit 0\n",
    "pacman": '#!/bin/sh\ncase "$1" in -Syu) cp "$T/new/"* "$T/now/";; -Q) echo "$2 $(cat "$T/now/$2")";; *) exit 9;; esac\n',
    "makepkg": '#!/bin/sh\necho built >> "$T/builds"\ncat PKGBUILD > "$T/what"\nexit "$(cat "$T/rc")"\n',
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

    def test_nothing_new(self):
        self.assertEqual(self.update(), 0)
        self.assertEqual(self.update("--rebuild"), 1)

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
