"""tools/dev/clean-tree.py: the free tree has nothing of Apple's or the owner's in it or in its history, and changes go back and forth
without anything being replaced silently. A small repository made up here stands in for the real one."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from hashlib import sha256
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
NEEDS = ("tools/dev/clean-tree.py", "tools/dev/vm/clean-sources.py", "tools/check-free-packages.py", "tools/version.sh")
APPLES = "an icon of somebody else's, " * 5
NUMBERS = [f"{n}\n" for n in range(1, 30)]


class CleanTree(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.t = Path(t.name).resolve()
        self.here, self.free, self.words = self.t / "private", self.t / "free", self.t / "words"
        self.words.write_text("# what nobody should read\nQuillfeather\n")
        for f in NEEDS:
            (self.here / f).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(REPO / f, self.here / f)
        self.write("tools/data/apple-files.json", json.dumps({"files": [sha256(APPLES.encode()).hexdigest()[:20]], "shapes": [], "pictures": []}))
        self.write("tools/placeholders.py", "")            # makes Shelf's own sounds; there are none here
        self.write("packaging/arch/shelf/PKGBUILD", "# Maintainer: Wilma Robinson\npkgname=shelf\n")
        self.write("packaging/clean-tree/README.md", "# Shelf\n[more](docs/a.md)\n")
        self.write("packaging/clean-tree/gitignore", "/apple-assets/\n")
        self.write("README.md", "private\n")
        self.write("apple-assets/icon.svg", APPLES)
        self.write("docs/IDEA2.0.md", "plans\n")
        self.write("docs/a.md", "a\n")
        self.write("agent/test.py", "".join(["user = 'wilma'\n", *NUMBERS]))
        self.write("run.sh", "#!/bin/sh\n").chmod(0o755)
        self.git(self.here, "init", "-q", "-b", "main")
        self.commit(self.here, "one")

    def write(self, name, text, where=None):
        p = (where or self.here) / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)
        return p

    def git(self, where, *args):
        name = "Wilma Robinson" if where == self.here else "Fred"
        who = ["-c", f"user.name={name}", "-c", f"user.email={name.split()[0].lower()}@example.org", "-c", "commit.gpgsign=false"]
        return subprocess.run(["git", "-C", where, *who, *args], check=True, capture_output=True, text=True).stdout.strip()

    def commit(self, where, message):
        self.git(where, "add", "-A", "-f")
        self.git(where, "commit", "-q", "-m", message)

    def tool(self, *args, ok=True):
        env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")} | {
            "SHELF_PRIVATE_WORDS": str(self.words), "GIT_AUTHOR_NAME": "Wilma Robinson", "GIT_AUTHOR_EMAIL": "wilma@example.org",
            "GIT_COMMITTER_NAME": "Wilma Robinson", "GIT_COMMITTER_EMAIL": "wilma@example.org", "TZ": "Asia/Kathmandu", "PYTHONDONTWRITEBYTECODE": "1"}
        r = subprocess.run([sys.executable, self.here / "tools/dev/clean-tree.py", *args], capture_output=True, text=True, env=env)
        self.assertEqual(r.returncode == 0, ok, r.stdout + r.stderr)
        return r.stdout + r.stderr

    def tree(self, where):
        return self.git(where, "rev-parse", "HEAD^{tree}")

    def new(self):
        self.tool("new", self.free)
        self.head = self.git(self.free, "rev-parse", "HEAD")

    # ---------------------------------------------------------------- new and check
    def test_a_new_tree(self):
        self.free.mkdir()                  # an empty folder is fine
        out = self.tool("new", self.free)
        self.assertIn("nothing private", out)
        files = set(self.git(self.free, "ls-files").splitlines())
        self.assertLessEqual({"README.md", ".gitignore", "docs/a.md", "run.sh", "VERSION", "agent/test.py"}, files)
        self.assertFalse([f for f in files if f.startswith(("apple-assets", "docs/IDEA", "packaging/clean-tree")) or "clean" in f], files)
        self.assertIn("# Shelf", (self.free / "README.md").read_text())
        self.assertIn("user = 'taylor'", (self.free / "agent/test.py").read_text())
        self.assertIn("Maintainer: Shelf Developers", (self.free / "packaging/arch/shelf/PKGBUILD").read_text())
        self.assertTrue(os.access(self.free / "run.sh", os.X_OK))
        self.assertRegex((self.free / "VERSION").read_text(), r"^1\.[0-9a-f]{7}$")
        self.assertEqual(self.git(self.free, "rev-list", "--all", "--count"), "1")
        said = self.git(self.free, "log", "-1", "--format=%an %ae %cn %ce %ai %ci")
        self.assertNotIn("Wilma", said)
        self.assertEqual(said.count("+0000"), 2)
        self.assertEqual(sorted(p.name for p in self.t.iterdir()), ["free", "private", "words"])   # nothing left over

    def test_where_it_refuses(self):
        full = self.t / "full"
        self.write("mine.txt", "mine", full)
        self.assertIn("isn't an empty folder", self.tool("new", full, ok=False))
        self.assertEqual((full / "mine.txt").read_text(), "mine")
        for inside in (self.here, self.here / "sub", self.here / ".git/x", self.t):
            self.assertIn("in this repository, or around it", self.tool("new", inside, ok=False))
        other = self.t / "other"
        other.mkdir()
        self.git(other, "init", "-q")
        self.assertIn("another git repository", self.tool("new", other / "sub", ok=False))
        link = self.t / "link"
        link.symlink_to(self.here / "docs")
        self.assertIn("in this repository", self.tool("new", link / "x", ok=False))

    def test_what_it_finds_stops_it(self):
        key = "sk-ant-" + "a1B2" * 8
        cases = {"docs/b.md": ("by Quillfeather\n", "name of this account"), "k.py": (f"k = '{key}'\n", "key or password"), "x.bin": ("a\0b", "not text"),
                 "i.svg": (APPLES, "file"), "docs/c.md": ("[plans](IDEA2.0.md)\n", "link to IDEA2.0.md"),
                 "f.py": ("u = 'https://devimages-cdn.apple.com/x/SF.dmg'\n", "address of Apple's fonts")}
        for name, (text, what) in cases.items():
            with self.subTest(name):
                self.write(name, text)
                self.commit(self.here, "x")
                self.assertRegex(self.tool("new", self.free, ok=False), rf"{re.escape(name)}: .*{re.escape(what)}")
                self.assertFalse(self.free.exists())
                self.git(self.here, "rm", "-q", "-f", name)
                self.git(self.here, "commit", "-q", "-m", "y")

    def test_the_history_counts_too(self):
        self.new()
        self.write("i.svg", APPLES, self.free)
        self.commit(self.free, "in")
        self.git(self.free, "rm", "-q", "i.svg")
        self.git(self.free, "commit", "-q", "-m", "and out")
        self.assertIn("i.svg: file", self.tool("check", self.free, ok=False))
        self.git(self.free, "reset", "-q", "--hard", self.head)
        self.assertIn("i.svg: file", self.tool("check", self.free, ok=False))      # in no branch, still in there
        self.git(self.free, "reflog", "expire", "--expire=now", "--all")
        self.git(self.free, "gc", "-q", "--prune=now")
        self.tool("check", self.free)
        self.git(self.free, "commit", "-q", "--allow-empty", "-m", "thanks to Quillfeather")
        self.assertIn("a name in its message or author", self.tool("check", self.free, ok=False))
        self.words.write_text("Quillfeather\n+Quillfeather\n")
        self.tool("check", self.free)

    # ---------------------------------------------------------------- back and forth
    def change_there(self, last="29\n", new="twenty-nine\n"):
        p = self.free / "agent/test.py"
        p.write_text(p.read_text().replace(last, new))

    def test_there_and_back(self):
        self.new()
        self.change_there()
        self.write("docs/new.md", "new\n", self.free)
        self.write("README.md", "# Shelf\nbetter\n", self.free)
        self.git(self.free, "rm", "-q", "docs/a.md")
        self.write("tool.sh", "#!/bin/sh\n", self.free).chmod(0o755)
        self.commit(self.free, "A better number")
        self.write("other.txt", "meanwhile here\n")
        self.commit(self.here, "two")
        before = self.git(self.here, "rev-parse", "HEAD")
        # what is there and not here can't be lost
        self.assertIn("would be undone", self.tool("to-clean", self.free, "--apply", ok=False))
        out = self.tool("from-clean", self.free)
        self.assertIn("Nothing was changed", out)
        self.assertEqual((self.git(self.here, "rev-parse", "HEAD"), self.git(self.here, "status", "--porcelain")), (before, ""))
        self.tool("from-clean", self.free, "--apply")
        text = (self.here / "agent/test.py").read_text()
        self.assertIn("user = 'wilma'", text)                    # the name here stays
        self.assertIn("twenty-nine", text)
        self.assertEqual((self.here / "README.md").read_text(), "private\n")
        self.assertIn("better", (self.here / "packaging/clean-tree/README.md").read_text())
        self.assertFalse((self.here / "docs/a.md").exists())
        self.assertTrue(os.access(self.here / "tool.sh", os.X_OK))
        self.assertIn("Co-authored-by: Fred <fred@example.org>", self.git(self.here, "log", "-1", "--format=%B"))
        self.assertIn("nothing new there", self.tool("from-clean", self.free))
        # and the other way
        head = self.git(self.free, "rev-parse", "HEAD")
        out = self.tool("to-clean", self.free)
        self.assertIn("other.txt", out)
        self.assertNotIn("new.md", out)
        self.assertEqual(self.git(self.free, "rev-parse", "HEAD"), head)
        self.tool("to-clean", self.free, "--apply", "-m", "Two")
        self.assertEqual(self.git(self.free, "log", "-1", "--format=%s %P"), f"Two {head}")
        self.assertEqual((self.free / "other.txt").read_text(), "meanwhile here\n")
        self.assertRegex((self.free / "VERSION").read_text(), r"^1\.")          # where it began; version.sh counts on
        self.assertIn("has all of it already", self.tool("to-clean", self.free))
        self.assertIn("nothing new there", self.tool("from-clean", self.free))
        self.tool("check", self.free)
        # once more: the last common commit is now one made by to-clean
        self.write("docs/new.md", "newer\n", self.free)
        self.commit(self.free, "Newer")
        self.assertRegex(self.tool("from-clean", self.free, "--apply"), r"(?s)Newer.*change: docs/new.md")

    def test_conflicts(self):
        self.new()
        self.change_there()
        self.write("same.txt", "theirs\n", self.free)
        self.git(self.free, "rm", "-q", "docs/a.md")
        self.commit(self.free, "there")
        p = self.here / "agent/test.py"
        p.write_text(p.read_text().replace("29\n", "XXIX\n"))
        self.write("same.txt", "mine\n")
        self.write("docs/a.md", "changed here\n")
        self.commit(self.here, "here")
        before = self.tree(self.here)
        out = self.tool("from-clean", self.free, "--apply", ok=False)
        for line in ("CONFLICT, both changed the same lines: agent/test.py", "CONFLICT, new on both sides: same.txt", "CONFLICT, deleted there, changed here: docs/a.md"):
            self.assertIn(line, out)
        self.assertEqual((self.tree(self.here), self.git(self.here, "status", "--porcelain")), (before, ""))
        out = self.tool("from-clean", self.free, "--apply", "--conflicts")
        self.assertIn("<<<<<<< here\nXXIX\n", p.read_text())
        self.assertEqual([(self.here / f).read_text() for f in ("same.txt", "docs/a.md")], ["mine\n", "changed here\n"])
        self.assertIn("left as it is here: same.txt", out)
        p.write_text(re.sub(r"(?s)<<<<<<< here\n(.*?)\|{7}.*?>>>>>>> clean tree\n", r"\1", p.read_text()))
        self.git(self.here, "commit", "-q", "-a", "--allow-empty", "-F", re.search(r"git commit --allow-empty -F (\S+)", out)[1])
        self.assertIn("nothing new there", self.tool("from-clean", self.free))

    def test_what_never_comes_in(self):
        for name, text, what in (("i.svg", APPLES, "Apple's (file)"), ("apple-assets/x.txt", "x", "belongs to the private"), ("docs/IDEA2.0.md", "x", "belongs to the private"),
                                 ("VERSION", "9.abcdef0\n", "belongs to the private")):
            with self.subTest(name):
                shutil.rmtree(self.free, ignore_errors=True)
                self.new()
                self.write(name, text, self.free)
                self.commit(self.free, "x")
                self.assertRegex(self.tool("from-clean", self.free, "--apply", ok=False), rf"REFUSED {re.escape(name)}: .*{re.escape(what)}")
                self.assertEqual(self.git(self.here, "status", "--porcelain"), "")
        shutil.rmtree(self.free)
        self.new()
        (self.free / "link").symlink_to("/etc/passwd")
        self.commit(self.free, "x")
        self.assertIn("REFUSED link", self.tool("from-clean", self.free, "--apply", ok=False))
        self.git(self.free, "reset", "-q", "--hard", self.head)
        self.change_there()
        self.commit(self.free, "sly\n\nShelf-Source: 1234567")
        self.assertIn("didn't write", self.tool("from-clean", self.free, ok=False))

    def test_not_from_an_older_branch_or_with_loose_changes(self):
        self.git(self.here, "branch", "old")
        self.write("other.txt", "x\n")
        self.commit(self.here, "two")
        self.new()
        self.git(self.here, "checkout", "-q", "old")
        self.assertIn("take newer work out", self.tool("to-clean", self.free, "--apply", ok=False))
        self.git(self.here, "checkout", "-q", "main")
        self.write("loose.txt", "x", self.free)
        self.assertIn("aren't committed", self.tool("to-clean", self.free, "--apply", ok=False))
        (self.free / "loose.txt").unlink()
        self.change_there()
        self.commit(self.free, "there")
        self.write("loose.txt", "x")
        self.assertIn("aren't committed", self.tool("from-clean", self.free, "--apply", ok=False))
        self.assertEqual((self.here / "loose.txt").read_text(), "x")


class TheRealOne(unittest.TestCase):
    def test_what_stays_out_exists(self):
        """a renamed plan would go out"""
        text = (REPO / "tools/dev/vm/clean-sources.py").read_text()
        spec = {}
        exec(text[text.index("OUT = ["):text.index("KEEP =")], spec)   # noqa: S102
        self.assertEqual([p for p in spec["OUT"] if not (REPO / p).exists()], [])

    def test_the_testers_readme(self):
        text = (REPO / "packaging/test-release/README.txt").read_text()
        for needed in ("GNU General Public License, version 3", "source/shelf-@VERSION@-source.tar.gz", "shelf-uninstall --apply", "shelf-report", "Ctrl + Alt + F3", "bash install.sh"):
            self.assertIn(needed, text)
        self.assertLessEqual(max(map(len, text.splitlines())), 130)


if __name__ == "__main__":
    unittest.main()
