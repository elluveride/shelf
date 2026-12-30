#!/usr/bin/env python3
"""A commit's sources, fit for somebody outside: without Apple's files, without what is about the one computer Shelf is made on, and
without the names of its owner. tools/dev/clean-tree.py makes the free repository of it, free-packages.sh the packages, so both agree.

  tools/dev/vm/clean-sources.py DIR [COMMIT]      DIR must be empty; without COMMIT the last one is taken

Files under packaging/clean-tree/ take the place of this repository's own (README.md, .gitignore) or are added (CONTRIBUTING.md)."""
import os
import pwd
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
APPLE = ["apple-assets", "design/reference-pack", "design/references", "session/fastfetch/apple.txt"]
OUT = [
    # plans, audits and reports about that computer, and what is still for its owner to decide
    "docs/IDEA.md", "docs/IDEA2.0.md", "docs/images", "docs/spec-status.md", "docs/sleep.md", "docs/hardware.md", "docs/vm-tests.md", "docs/wake-word.md",
    "docs/mesa-context-leak.md", "docs/m4-no-kde-ui.md", "docs/screen-saver.md", "docs/clock.md", "docs/names.md", "docs/clean-tree.md",
    # where Apple's fonts and pictures come from, and tools that are no use without them
    "docs/asset-pack.md", "tools/apple_fonts.py", "tools/fetch-design-refs.py", "tools/dev/gen-sf-symbols.py", "tools/dev/compare.py", "tools/dev/compare.json",
    "tools/dev/run-compare.sh", "tools/dev/center-shading.py", "tools/dev/desktop-shading.py", "tools/dev/fidelity.py", "tools/dev/fidelity.json",
    "tools/dev/fidelity-layout.py", "tools/dev/fidelity-layout.json", "tools/dev/settings-compare.py", "tools/dev/settings-shots.sh",
    "tools/dev/music-reference.py", "tools/tests/test_fidelity.py",
    # making this very tree, and packages for others from the private repository
    "packaging/clean-tree", "packaging/test-release", "tools/dev/clean-tree.py", "tools/tests/test_clean_tree.py", "tools/dev/vm/clean-sources.py",
    "tools/dev/vm/free-packages.sh", "tools/dev/vm/test-release.sh", "tools/dev/vm/update.sh",
    # the older test rig with its folders (tools/dev/vm/vm.py uses its qmp.py)
    "tools/vm/README.md", "tools/vm/run-install.sh", "tools/vm/make-base.sh", "tools/vm/test-bootentry.sh"]
KEEP = ("data/", "tools/data/", "LICENSES/")   # dictionaries, where such a name is a word
OVERLAY = "packaging/clean-tree"               # README.md there is README.md in the free tree; "gitignore" is .gitignore


def overlay(name: str) -> str:
    """packaging/clean-tree/X -> its place in the free tree"""
    return ".gitignore" if name == "gitignore" else name


def names(repo=REPO):
    """what to write in place of what"""
    maintainer = re.search(r"^# Maintainer: (.+)$", (Path(repo) / "packaging/arch/shelf/PKGBUILD").read_text(), re.M)[1]
    first, last = maintainer.split()[0], maintainer.split()[-1]
    account = pwd.getpwuid(os.getuid()).pw_name
    return [(word(maintainer), "Shelf Developers"), (word(first), "Taylor"), (word(first.lower()), "taylor"), (word(last), "Home"), (word(account), "kim")]


def word(w):
    return re.compile(rf"(?:(?<!\w)|(?<=\\n)){re.escape(w)}\b")   # in a program's text it may stand right behind a "\n"


def without_names(data: bytes, words) -> bytes:
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        return data
    for w, to in words:
        text = w.sub(to, text)
    return text.encode()


def clean(root: Path, words) -> int:
    over = {overlay(str(p.relative_to(root / OVERLAY))): p.read_bytes() for p in (root / OVERLAY).rglob("*") if p.is_file()}
    for name in APPLE + OUT:
        p = root / name
        shutil.rmtree(p) if p.is_dir() else p.unlink(missing_ok=True)
    for name, data in over.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).write_bytes(data)
    changed = 0
    for f in root.rglob("*"):
        if f.is_symlink() or not f.is_file() or str(f.relative_to(root)).startswith(KEEP):
            continue
        old = f.read_bytes()
        if (new := without_names(old, words)) != old:
            f.write_bytes(new)
            changed += 1
    return changed


def export(dest: Path, commit="HEAD", repo=REPO) -> int:
    """The free sources of a commit in an empty folder; how many files had a name in them"""
    dest.mkdir(parents=True, exist_ok=True)
    if any(dest.iterdir()):
        raise SystemExit(f"{dest} isn't empty")
    archive = subprocess.Popen(["git", "-C", repo, "archive", commit, "--", ".", *(f":!{p}" for p in APPLE)], stdout=subprocess.PIPE)
    subprocess.run(["tar", "-x", "-C", dest], stdin=archive.stdout, check=True)
    if archive.wait():
        raise SystemExit("git archive failed")
    return clean(dest, names(repo))


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or sys.argv[1].startswith("-"):
        sys.exit(__doc__)
    print(f"names replaced in {export(Path(sys.argv[1]), *sys.argv[2:])} files")
