#!/usr/bin/env python3
"""Makes an exported source tree fit for somebody outside: takes out what is about the one computer Shelf is made on, and the names of
its owner in tests and stand-ins. The packages are built from the tree after this, so they and the sources that go with them agree.

  tools/dev/vm/clean-sources.py DIR      DIR comes from "git archive" (free-packages.sh); never a checkout"""
import os
import pwd
import re
import shutil
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
# plans, audits and reports about that computer, and the older test rig with its folders
OUT = ["docs/IDEA.md", "docs/IDEA2.0.md", "docs/images", "docs/spec-status.md", "docs/sleep.md", "docs/hardware.md", "docs/vm-tests.md", "docs/wake-word.md",
       "docs/mesa-context-leak.md", "docs/m4-no-kde-ui.md", "docs/screen-saver.md", "tools/vm/README.md", "tools/vm/run-install.sh"]
KEEP = ("data/", "tools/data/", "LICENSES/")   # dictionaries, where such a name is a word


def names():
    """what to write in place of what"""
    maintainer = re.search(r"^# Maintainer: (.+)$", (REPO / "packaging/arch/shelf/PKGBUILD").read_text(), re.M)[1]
    first, last = maintainer.split()[0], maintainer.split()[-1]
    account = pwd.getpwuid(os.getuid()).pw_name
    return [(re.compile(rf"\b{re.escape(maintainer)}\b"), "Shelf Developers"), (re.compile(rf"\b{re.escape(first)}\b"), "Taylor"),
            (re.compile(rf"\b{re.escape(first.lower())}\b"), "taylor"), (re.compile(rf"\b{re.escape(last)}\b"), "Home"),
            (re.compile(rf"\b{re.escape(account)}\b"), "kim")]


def clean(root: Path, words) -> int:
    for name in OUT:
        p = root / name
        shutil.rmtree(p) if p.is_dir() else p.unlink(missing_ok=True)
    changed = 0
    for f in root.rglob("*"):
        if f.is_symlink() or not f.is_file() or str(f.relative_to(root)).startswith(KEEP):
            continue
        try:
            text = f.read_bytes().decode("utf-8")
        except UnicodeDecodeError:
            continue
        new = text
        for word, to in words:
            new = word.sub(to, new)
        if new != text:
            f.write_bytes(new.encode())
            changed += 1
    shutil.copy(REPO / "packaging/test-release/SOURCE.md", root / "README.md")
    return changed


if __name__ == "__main__":
    if len(sys.argv) != 2 or not Path(sys.argv[1], "packaging/arch/shelf/PKGBUILD").exists() or Path(sys.argv[1], ".git").exists():
        sys.exit(__doc__)
    print(f"names replaced in {clean(Path(sys.argv[1]), names())} files")
