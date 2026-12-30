#!/usr/bin/env python3
"""Which files in built packages come from Apple, and which tell about the computer they were built on? For packages that leave the
owner's computer: there must be none (IDEA2.0.md 10.1).

  tools/check-free-packages.py DIR-WITH-PACKAGES       exit code 1 and a list when there are any

Build such packages from a copy of the sources without apple-assets/ and design/reference*/ (docs/vm-tests.md). It looks for: whole
files of apple-assets/, the icon set made from them (/usr/share/shelf/icons), symbols compiled into programs (by the names of those
Shelf has no drawing of its own for), and Apple's logo in block characters. It can't recognise a picture that was changed otherwise.
It also looks for this account's folder and name, the computer's name, and the list of installed packages makepkg writes down
(tools/dev/vm/free-packages.sh keeps all of them out)."""
import hashlib
import os
import pwd
import re
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


def sha(p):
    return hashlib.sha256(p.read_bytes()).digest()


def about_this_computer(data, words):
    """what of it is in a file"""
    if re.search(rb"(?<![\w-])(?:" + b"|".join(re.escape(w.encode()) for w in words) + rb")(?![\w-])", data):
        return "files with the name of this account or computer"
    if data.startswith(b"format = 2") and data.count(b"\ninstalled = ") > 20:
        return "lists of what is installed on this computer"
    return None


def main(folder):
    me = pwd.getpwuid(os.getuid())
    host = os.uname().nodename
    # the bare names only where they can't be ordinary words
    words = {me.pw_dir, f"/home/{me.pw_name}", *(w for w in (me.pw_name, host) if len(w) > 5 and w not in ("archlinux", "localhost", "cachyos", "tester", "builder"))}
    words |= set(re.findall(r"^# Maintainer: ([^<\n]+?)\s*(?:<|$)", (REPO / "packaging/arch/shelf/PKGBUILD").read_text(), re.M))
    assets = {sha(p): p.relative_to(REPO) for p in (REPO / "apple-assets").rglob("*") if p.is_file() and p.stat().st_size > 64}
    if not assets:
        sys.exit("needs apple-assets/ of this repository to compare with")
    logo = sha(REPO / "session/fastfetch/apple.txt")
    own = {p.name for p in (REPO / "shelfkit/symbols").glob("*.svg")}
    # Qt keeps the names of built-in files as big-endian UTF-16
    symbols = [p.name.encode("utf-16-be") for p in sorted((REPO / "apple-assets/symbols").glob("*.svg")) if p.name not in own]
    found = 0
    packages = [p for p in sorted(Path(folder).glob("shelf*.pkg.tar.zst")) if "-debug-" not in p.name]
    if not packages:
        sys.exit(f"no packages in {folder}")
    for package in packages:
        kinds, example = Counter(), {}
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run(["bsdtar", "-xf", package, "-C", tmp], check=True)
            for f in Path(tmp).rglob("*"):
                if f.is_symlink() or not f.is_file():
                    continue
                name, data = "/" + str(f.relative_to(tmp)), f.read_bytes()
                digest = hashlib.sha256(data).digest()
                kind = ("copies of files in apple-assets" if digest in assets else
                        "Apple's logo in block characters" if digest == logo else
                        "icons made from Apple's" if name.startswith("/usr/share/shelf/icons/") else
                        "programs with Apple's symbols built in" if data[:4] == b"\x7fELF" and sum(s in data for s in symbols) > 5 else None)
                kind = kind or about_this_computer(data, words)
                if kind:
                    kinds[kind] += 1
                    example.setdefault(kind, name)
        for kind, n in kinds.items():
            found += n
            print(f"{package.name.rsplit('-', 3)[0]}: {n} {kind}, e.g. {example[kind]}")
    print(f"RESULT {'ok, nothing of Apple or of this computer' if not found else f'{found} files'} in {len(packages)} packages")
    return bool(found)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
