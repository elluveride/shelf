"""QML makes a singleton with its default constructor if it has one, and only otherwise with create(). A class with both
exists twice: what C++ tells the one from create() (back from sleep, the clock was set) never reaches what is on screen."""
import pathlib
import re
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class Singletons(unittest.TestCase):
    def test_create_is_the_only_way(self):
        seen = 0
        git = subprocess.run(["git", "ls-files", "*.h"], cwd=ROOT, capture_output=True, text=True)
        names = git.stdout.split() if git.returncode == 0 else [   # sources copied without .git, as install.sh allows
            str(p.relative_to(ROOT)) for d in ("apps", "portal", "shelfkit", "shell") for p in (ROOT / d).rglob("*.h")]
        for name in names:
            for m in re.finditer(r"^class (?:\w+_EXPORT )?(\w+)[^;{]*\{(.*?)^\};", (ROOT / name).read_text(), re.M | re.S):
                cls, body = m[1], m[2]
                if "QML_SINGLETON" not in body or not re.search(rf"static {cls} \*create\(QQmlEngine", body):
                    continue
                seen += 1
                for args in re.findall(rf"(?<![~\w]){cls}\(([^)]*)\)", body):
                    params = [a for a in args.split(",") if a.strip()]
                    self.assertTrue(any("=" not in a for a in params), f"{name}: {cls}({args}) can be called without arguments")
        self.assertGreater(seen, 20)


if __name__ == "__main__":
    unittest.main()
