"""CI: the asset check agrees with what the private repository tracks, and the workflow builds with the packages' own list."""
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CHECK = REPO / "tools/check-assets.sh"
YML = (REPO / ".github/workflows/ci.yml").read_text(encoding="utf-8")


def check(folder, private="true"):
    r = subprocess.run(["bash", CHECK, folder], env={**os.environ, "REPO_PRIVATE": private}, capture_output=True, text=True)
    return r.returncode, r.stdout


class Ci(unittest.TestCase):
    @unittest.skipUnless(subprocess.run(["git", "-C", REPO, "rev-parse"], capture_output=True).returncode == 0, "no git history here")
    def test_this_repository_passes(self):
        rc, out = check(REPO)
        self.assertEqual(rc, 0, out)
        if (REPO / "apple-assets").is_dir():
            self.assertEqual(check(REPO, "false")[0], 1)   # and could never go public like this

    def test_strays_are_found(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(["git", "init", "-q", d], check=True)
            for f, ok in (("apple-assets/a.heic", True), ("shell/a.heic", False), ("apple-assets/SF-Pro.otf", False)):
                p = Path(d, f)
                p.parent.mkdir(exist_ok=True)
                p.touch()
                subprocess.run(["git", "-C", d, "add", f], check=True)
                rc, out = check(d)
                self.assertEqual(rc == 0, ok, out)
                if not ok:
                    self.assertIn(f, out)
                    subprocess.run(["git", "-C", d, "rm", "-q", "-f", f], check=True)

    def test_dependencies_come_from_the_pkgbuild(self):
        line = re.search(r"set -- \$\((.*)\)$", YML, re.M)[1]
        out = subprocess.run(["bash", "-c", line], cwd=REPO, capture_output=True, text=True, check=True).stdout.split()
        self.assertGreater(len(out), 30)
        self.assertLessEqual({"kwin", "kpipewire", "keyd", "konsole"}, set(out))

    def test_schedule_is_off(self):
        self.assertNotRegex(YML, r"(?m)^\s*schedule:")


if __name__ == "__main__":
    unittest.main()
