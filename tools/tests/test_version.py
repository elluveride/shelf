"""tools/version.sh: the build number read as a version, in this repository, in an exported tree and in a repository made from one."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


class Version(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.d = Path(t.name) / "tree"
        (self.d / "tools").mkdir(parents=True)
        shutil.copy(REPO / "tools/version.sh", self.d / "tools")

    def version(self, *args, ok=True):
        p = subprocess.run([self.d / "tools/version.sh", *args], capture_output=True, text=True)
        self.assertEqual(p.returncode == 0, ok, p.stderr)
        return p.stdout.strip()

    def git(self, *args):
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", "-c", "commit.gpgsign=false", *args], cwd=self.d, check=True, capture_output=True)

    def test_the_number_as_a_version(self):
        for n, v in {5: "0.0.5", 805: "0.8.5", 839: "0.8.39", 840: "0.8.40", 999: "0.9.99", 1000: "1.0.0", 1001: "1.0.1", 1234: "1.2.34", 12345: "12.3.45"}.items():
            (self.d / "VERSION").write_text(f"{n}.5d8e7a4\n")
            self.assertEqual((self.version(), self.version("--short"), self.version("--build")), (f"{v}.5d8e7a4", v, f"{n}.5d8e7a4"))

    def test_pacman_sees_every_step_as_newer(self):
        if not shutil.which("vercmp"):
            self.skipTest("no pacman")
        steps = ["0.1.0.r839.5d8e7a4-1", "0.8.40.aaaaaaa-1", "0.8.99.1234567-1", "0.9.0.fffffff-1", "0.9.99.0000000-1", "1.0.0.abcdef0-1", "1.0.1.0abcdef-1"]
        for a, b in zip(steps, steps[1:]):
            self.assertEqual(subprocess.run(["vercmp", a, b], capture_output=True, text=True).stdout.strip(), "-1", (a, b))

    def test_a_repository_made_from_an_export_counts_on(self):
        (self.d / "VERSION").write_text("998.5d8e7a4")   # without a line end, too
        self.assertEqual(self.version("--short"), "0.9.98")
        self.git("init", "-q")
        self.git("add", ".")
        self.git("commit", "-qm", "first")
        self.assertEqual(self.version("--short"), "0.9.98")
        self.assertNotIn("5d8e7a4", self.version())
        self.git("commit", "-qm", "two", "--allow-empty")
        self.git("commit", "-qm", "three", "--allow-empty")
        self.assertEqual(self.version("--short"), "1.0.0")

    def test_inside_another_repository(self):
        subprocess.run(["git", "init", "-q", str(self.d.parent)], check=True)
        (self.d / "VERSION").write_text("839.5d8e7a4\n")
        self.assertEqual(self.version(), "0.8.39.5d8e7a4")

    def test_a_plain_copy_and_nonsense(self):
        self.assertRegex(self.version(), r"^0\.0\.0\.local\d{12}$")
        (self.d / "VERSION").write_text("v1.0\n")
        self.version(ok=False)

    def test_nobody_else_makes_one_up(self):
        for f in ("packaging/arch/shelf/PKGBUILD", "tools/dev/vm/free-packages.sh", "CMakeLists.txt"):
            if not (REPO / f).exists():      # free-packages.sh isn't in the free source tree
                continue
            text = (REPO / f).read_text(encoding="utf-8")
            self.assertIn("version.sh", text, f)
            self.assertNotRegex(text, r"rev-list --count|0\.1\.0\.r", f)

    def test_shelf_update_knows_the_commit_of_both_kinds(self):
        expr = re.search(r"pacman -Q shelf-shell 2>/dev/null \| sed -nE '([^']+)'", (REPO / "tools/shelf-update").read_text(encoding="utf-8"))[1]
        for v, sha in {"0.1.0.r839.5d8e7a4-1": "5d8e7a4", "0.8.42.6453065-1": "6453065", "1.0.0.abcdef0-2": "abcdef0", "0.0.0.local202612301200-1": "", "0.1.0.local202612301200-1": ""}.items():
            self.assertEqual(subprocess.run(["sed", "-nE", expr], input=f"shelf-shell {v}\n", capture_output=True, text=True).stdout.strip(), sha, v)


if __name__ == "__main__":
    unittest.main()
