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
    "makepkg": '#!/bin/sh\necho built >> "$T/builds"\nexit "$(cat "$T/rc")"\n',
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
        env = {**os.environ, "T": str(self.t), "PATH": f"{self.t}/bin:/usr/bin:/bin", "SHELF_SRC": str(self.t / "src"), "SHELF_STAMP_DIR": str(self.t / "stamps")}
        r = subprocess.run(["bash", TOOL, *args], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        self.assertEqual(r.returncode == 0, ok, r.stdout + r.stderr)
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

    def test_failed_build_is_tried_again(self):
        self.versions("new", "6.8.4-1", "6.12.2-1")
        (self.t / "rc").write_text("1")
        self.assertEqual(self.update(ok=False), 1)
        (self.t / "rc").write_text("0")
        self.assertEqual(self.update(), 2)
        self.assertEqual(self.update(), 2)


if __name__ == "__main__":
    unittest.main()
