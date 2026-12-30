#!/usr/bin/env python3
"""The free source tree of Shelf: made from this private repository, checked, and kept in step with it (docs/clean-tree.md).

  tools/dev/clean-tree.py new DIR              a fresh git repository in the empty folder DIR, with one commit: the last commit here
                                               without Apple's files and without anything about this computer or its owner
  tools/dev/clean-tree.py check DIR            looks through such a repository, every object of its history included
  tools/dev/clean-tree.py from-clean DIR       what was changed there since the last time, into this repository
  tools/dev/clean-tree.py to-clean DIR         what was changed here since the last time, into that one. from-clean comes first

from-clean and to-clean only show what they would do; with --apply they do it, as one new commit. Neither replaces a file that was
changed on both sides: from-clean merges line by line and stops at a conflict (--conflicts leaves marks to solve by hand), to-clean
refuses while something over there isn't here yet. Nothing is ever pushed or sent.

What stays out and which names are replaced: tools/dev/vm/clean-sources.py. More words that must not be in there, one per line:
$SHELF_PRIVATE_WORDS, or ~/.cache/shelf-dev/clean/private-words.txt, which is in no repository. A line "+Name" allows a name, such as
that of a contributor who commits in both."""
import argparse
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]


def load(name, file):
    spec = importlib.util.spec_from_file_location(name, REPO / file)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


sources, apples = load("clean_sources", "tools/dev/vm/clean-sources.py"), load("check_free", "tools/check-free-packages.py")
NAME, MAIL = "Shelf Developers", "shelf@example.invalid"
SOURCE, TAKEN = "Shelf-Source", "Clean-Commit"      # last lines of commits: which commit of the other side is in it
WORDS = Path(os.environ.get("SHELF_PRIVATE_WORDS", Path.home() / ".cache/shelf-dev/clean/private-words.txt"))
# what isn't text has to be named here once somebody has looked at it
BINARY = re.compile(r"apps/appstore/tests/(arch/xml/extra\.xml\.gz|fixtures/icons/128x128/org\.(example\.Game|example\.Paint|gimp\.GIMP)\.png)"
                    r"|data/dictionary/english-wordnet-[\w-]+\.zip")
SECRET = re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----\s+[A-Za-z0-9+/]{20}|sk-ant-[A-Za-z0-9_-]{24,}|gh[pousr]_[A-Za-z0-9]{30,}|github_pat_\w{30,}|AKIA[0-9A-Z]{16}|xox[bp]-[\w-]{20,}")
APPLE_FONTS = re.compile(rb"https?://[\w./-]*apple\.com[^\s\"')]*\.(?:dmg|otf|ttf|pkg)|devimages-cdn", re.I)


class Stop(Exception):
    pass


def git(repo, *args, raw=False, ok=(0,), env=None, data=None):
    r = subprocess.run(["git", "-C", str(repo), *map(str, args)], capture_output=True, input=data, env={**os.environ, **(env or {})})
    if r.returncode not in ok:
        raise Stop(f"git {args[0]}: {r.stderr.decode(errors='replace').strip()}")
    return r.stdout if raw else r.stdout.decode(errors="replace").strip()


def identity():
    now = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S +0000")      # the time zone says where somebody lives
    return {f"GIT_{who}_{what}": v for who in ("AUTHOR", "COMMITTER") for what, v in (("NAME", NAME), ("EMAIL", MAIL), ("DATE", now))}


# ---------------------------------------------------------------- the check
def private_words() -> set:
    words = apples.own_words()
    for line in git(REPO, "log", "--format=%an%n%ae").splitlines():
        if len(line) > 5 and not re.search(r"shelf|\bdev\b|noreply@", line, re.I):
            words.add(line)
    if m := re.search(r"[:/]([\w.-]+)/[\w.-]+$", git(REPO, "config", "--get", "remote.origin.url", ok=(0, 1))):
        words.add(m[1])
    if WORDS.exists():
        lines = [w.strip() for w in WORDS.read_text(encoding="utf-8").splitlines() if w.strip() and w[0] != "#"]
        words = {w for w in words | {w for w in lines if w[0] != "+"} if "+" + w not in lines}
    return words


def objects(repo) -> tuple[dict, dict]:
    """Every blob and every commit or tag that is in there, reachable or not, and the names a blob ever had"""
    kinds = {}
    for line in git(repo, "cat-file", "--batch-all-objects", "--batch-check=%(objectname) %(objecttype)").splitlines():
        sha, kind = line.split()
        kinds.setdefault(kind, []).append(sha)
    paths = {}
    for tree in {git(repo, "rev-parse", f"{c}^{{tree}}") for c in kinds.get("commit", [])}:
        for entry in git(repo, "ls-tree", "-r", "-z", tree, raw=True).split(b"\0"):
            if entry:
                meta, name = entry.split(b"\t", 1)
                paths.setdefault(meta.split()[2].decode(), set()).add(name.decode(errors="replace"))
    return kinds, paths


def dead_links(files: dict) -> list:
    """Links in the documents that lead nowhere"""
    out = []
    for name, data in files.items():
        if name.endswith(".md"):
            for link in re.findall(r"\]\(([^)#\s]+)(?:#[^)]*)?\)", re.sub(r"`[^`\n]*`", "", data.decode())):
                target = os.path.normpath(os.path.join(os.path.dirname(name), link))
                if "://" not in link and not link.startswith("mailto:") and target not in files and not any(f.startswith(target + "/") for f in files):
                    out.append((name, f"link to {link}"))
    return out


def problems(repo) -> tuple[list, int]:
    """What must not be in a free repository: (where, what), and how many objects were looked at"""
    apple, sounds, words = apples.Apple(), apples.own_sounds(), private_words()
    kinds, paths = objects(repo)
    bad = []
    forbidden = tuple(p + "/" for p in sources.APPLE + sources.OUT)
    for sha in kinds.get("blob", []):
        data = git(repo, "cat-file", "blob", sha, raw=True)
        for name in sorted(paths.get(sha, {f"(in no commit) {sha[:10]}"})):
            what = apple.kinds("/" + name, data, sounds)
            if not name.startswith(sources.KEEP):
                what |= apples.about_this_computer(data, words)
            what |= {"key or password"} if SECRET.search(data) else set()
            what |= {"address of Apple's fonts"} if APPLE_FONTS.search(data) else set()
            if (name + "/").startswith(forbidden):
                what.add("belongs to the private repository")
            if b"\0" in data[:8000] and not BINARY.fullmatch(name):
                what.add("not text: look at it, then name it in BINARY")
            bad += [(name, w) for w in sorted(what)]
    for sha in kinds.get("commit", []) + kinds.get("tag", []):
        if apples.about_this_computer(git(repo, "cat-file", "-p", sha, raw=True), words):
            bad.append((f"commit {sha[:10]}", "a name in its message or author"))
    tree = [n for n in git(repo, "ls-tree", "-r", "--name-only", "-z", "HEAD").split("\0") if n]
    bad += dead_links({n: git(repo, "show", f"HEAD:{n}", raw=True) if n.endswith(".md") else b"" for n in tree})
    if git(repo, "rev-parse", "--is-bare-repository") == "false" and (loose := git(repo, "status", "--porcelain", "--ignored")):
        bad.append((loose.splitlines()[0], f"not in the last commit ({len(loose.splitlines())} such files)"))
    return bad, sum(map(len, kinds.values()))


def judge(repo) -> None:
    if not WORDS.exists():
        print(f"note: no list of private words at {WORDS}; only names this computer knows by itself are looked for")
    bad, seen = problems(repo)
    for where, what in bad:
        print(f"  {where}: {what}")
    if bad:
        raise Stop(f"{len(bad)} things that must not be in a free repository, in {seen} objects")
    print(f"checked {seen} objects in {git(repo, 'rev-list', '--all', '--count')} commits: nothing of Apple's, nothing private")


# ---------------------------------------------------------------- making it
def outside(path: Path) -> Path:
    """A folder that has nothing to do with this repository"""
    path = path.resolve()
    ours = {Path(line[9:]).resolve() for line in git(REPO, "worktree", "list", "--porcelain").splitlines() if line.startswith("worktree ")}
    ours |= {REPO, Path(git(REPO, "rev-parse", "--path-format=absolute", "--git-common-dir")).resolve()}
    for p in ours:
        if path == p or p in path.parents or path in p.parents:
            raise Stop(f"{path} is in this repository, or around it ({p})")
    return path


def commit_tree(repo: Path, folder: Path, parent: str | None, message: str) -> str:
    """The folder as a commit in repo, without touching its files or branches"""
    with tempfile.TemporaryDirectory() as t:
        env = {"GIT_INDEX_FILE": f"{t}/index"}
        git(repo, f"--work-tree={folder}", "-c", "core.excludesFile=", "-c", "core.autocrlf=false", "add", "-A", "-f", ".", env=env)
        tree = git(repo, "write-tree", env=env)
    return git(repo, "commit-tree", tree, *(["-p", parent] if parent else []), "-F", "-", env=identity(), data=message.encode())


def new(target: Path) -> None:
    target = outside(target)
    if target.exists() and (not target.is_dir() or any(target.iterdir())):
        raise Stop(f"{target} isn't an empty folder")
    target.parent.mkdir(parents=True, exist_ok=True)
    if git(target.parent, "rev-parse", "--show-toplevel", ok=(0, 128)):
        raise Stop(f"{target} lies in another git repository")
    if git(REPO, "status", "--porcelain"):
        print("note: only what is committed here goes along")
    source = git(REPO, "rev-parse", "HEAD")
    with tempfile.TemporaryDirectory(prefix=f".{target.name}.", dir=target.parent) as t:      # never half a tree in DIR
        tree, repo = Path(t, "tree"), Path(t, "repo")
        print(f"names replaced in {sources.export(tree, source)} files")
        # the build this is; tools/version.sh counts on from it, so later updates leave the file alone
        (tree / "VERSION").write_text(subprocess.run([REPO / "tools/version.sh", "--build"], check=True, capture_output=True, text=True).stdout)
        repo.mkdir()
        git(repo, "init", "-q", "-b", "main", "--template=")
        commit = commit_tree(repo, tree, None, f"Shelf, a desktop for Arch Linux\n\n{SOURCE}: {source}\n")
        git(repo, "reset", "-q", "--hard", commit, env=identity())
        judge(repo)
        if target.exists():
            target.rmdir()          # empty, or this fails
        repo.rename(target)
    print(f"{len(git(target, 'ls-files').splitlines())} files, one commit: {target}")


# ---------------------------------------------------------------- the way back and forth
def trailer(repo, key, rev="HEAD") -> list[tuple[str, str]]:
    """(commit, value) of the commits with such a last line, the newest first"""
    out = git(repo, "log", "--topo-order", f"--format=%H %ce %(trailers:key={key},valueonly,separator=%x2C)", rev)
    found = [line.split(" ", 2) for line in out.splitlines()]
    if key == SOURCE and (odd := [f[0][:10] for f in found if len(f) == 3 and f[2] and f[1] != MAIL]):
        raise Stop(f"{', '.join(odd)}: a line \"{SOURCE}:\" that this script didn't write. Such a commit could hide a change; look at it first")
    return [(f[0], f[2].strip()) for f in found if len(f) == 3 and f[2].strip()]


def ancestor(repo, old, young) -> bool:
    return subprocess.run(["git", "-C", str(repo), "merge-base", "--is-ancestor", old, young], capture_output=True).returncode == 0


def last_common(clean: Path) -> str:
    """The youngest commit of the free repository whose content is all here"""
    known = [c for c, _ in trailer(clean, SOURCE)[:1]]
    if not known:
        raise Stop(f"{clean} wasn't made by this script")
    known += [v for _, v in trailer(REPO, TAKEN) if ancestor(clean, v, "HEAD")][:1]
    return known[-1] if ancestor(clean, known[0], known[-1]) else known[0]


def tidy(repo, name) -> None:
    if git(repo, "status", "--porcelain"):
        raise Stop(f"{name} has changes that aren't committed")


def here(name: str) -> str:
    """Where a file of the free tree lives in this repository"""
    over = "gitignore" if name == ".gitignore" else name
    return f"{sources.OVERLAY}/{over}" if (REPO / sources.OVERLAY / over).is_file() else name


def blob(repo, rev, name):
    r = subprocess.run(["git", "-C", str(repo), "show", f"{rev}:{name}"], capture_output=True)
    return r.stdout if r.returncode == 0 else None


def merged(mine: bytes, base: bytes, theirs: bytes) -> tuple[bytes, bool]:
    """Three ways, line by line; True when both changed the same lines"""
    with tempfile.TemporaryDirectory() as t:
        for n, d in (("here", mine), ("before", base), ("clean tree", theirs)):
            Path(t, n).write_bytes(d)
        r = subprocess.run(["git", "merge-file", "-p", "--diff3", "-L", "here", "-L", "before", "-L", "clean tree", "here", "before", "clean tree"], cwd=t, capture_output=True)
    if r.returncode < 0 or r.returncode > 127:
        return mine, True           # not text
    return r.stdout, r.returncode != 0


def from_clean(clean: Path, apply: bool, conflicts: bool) -> None:
    clean = outside(clean)
    tidy(REPO, "this repository")
    base, head = last_common(clean), git(clean, "rev-parse", "HEAD")
    if git(clean, "status", "--porcelain"):
        print("note: only what is committed there is looked at")
    fields = git(clean, "diff", "--raw", "--no-renames", "-z", "--no-abbrev", base, head).split("\0")
    if base == head or fields == [""]:
        return print("nothing new there")
    words = sources.names()
    apple, sounds = apples.Apple(), apples.own_sounds()
    todo, clashes, refused = [], [], []
    for meta, name in zip(fields[0::2], fields[1::2]):
        old_mode, mode, *_, kind = meta.lstrip(":").split()
        to = here(name)
        path = REPO / to
        if mode in ("120000", "160000"):
            refused.append(f"{name}: a link or another repository; do this one by hand")
            continue
        if name == "VERSION" or (to + "/").startswith(tuple(p + "/" for p in sources.APPLE)) or (to == name and (name + "/").startswith(tuple(p + "/" for p in sources.OUT))):
            refused.append(f"{name}: this place belongs to the private repository")
            continue
        if path.is_symlink() or any(p.is_symlink() for p in path.parents if REPO in p.parents):
            refused.append(f"{name}: a link here")
            continue
        before, theirs = blob(clean, base, name), blob(clean, head, name)
        if theirs is not None and (what := apple.kinds("/" + name, theirs, sounds) - apple.kinds("/" + name, before or b"", sounds)):
            refused.append(f"{name}: Apple's ({', '.join(sorted(what))})")
            continue
        mine = path.read_bytes() if path.is_file() else None
        same = mine is not None and before is not None and (sources.without_names(mine, words) if not name.startswith(sources.KEEP) else mine) == before
        result, clash = theirs, None
        if mine is None:
            clash = "changed there, deleted here" if kind == "M" else None
            if kind == "D":
                continue
        elif kind == "D":
            clash = None if same else "deleted there, changed here"
        elif kind == "A":
            clash = None if mine == theirs else "new on both sides"
        else:
            result, both = merged(mine, before, theirs)
            clash = "both changed the same lines" if both else None
        (clashes if clash else todo).append((name, to, result, mode, clash))
    print(git(clean, "log", "--reverse", "--format=  %h %an: %s", f"{base}..{head}"))
    for name, to, result, _, clash in todo + clashes:
        what = f"CONFLICT, {clash}" if clash else "delete" if result is None else "change" if (REPO / to).exists() else "new"
        print(f"  {what}: {to}")
    for r in refused:
        print(f"  REFUSED {r}")
    if refused:
        raise Stop("nothing was changed. Sort these out in the free tree first")
    if not apply:
        return print(f"{len(todo)} files, {len(clashes)} conflicts. Nothing was changed; --apply does it. Read it first: git -C {clean} diff {base[:10]} {head[:10]}")
    if clashes and not conflicts:
        raise Stop("nothing was changed because of the conflicts. --apply --conflicts leaves marks (<<<<<<< here) to solve by hand")
    for name, to, result, mode, clash in todo + clashes:
        path = REPO / to
        if clash and clash != "both changed the same lines":
            print(f"  left as it is here: {to} ({clash})")
            continue
        if result is None:
            path.unlink()
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(result)
            path.chmod(0o755 if mode == "100755" else 0o644)
    people = sorted({p for p in git(clean, "log", "--format=%an <%ae>", f"{base}..{head}").splitlines() if MAIL not in p})
    message = "\n".join(["From the free tree: " + git(clean, "log", "-1", "--format=%s", head), "", git(clean, "log", "--reverse", "--format=- %s (%an)", f"{base}..{head}"), "",
                         *(f"Co-authored-by: {p}" for p in people), f"{TAKEN}: {head}", ""])
    if clashes:
        note = Path(git(REPO, "rev-parse", "--path-format=absolute", "--git-dir"), "FROM_CLEAN_MSG")
        note.write_text(message, encoding="utf-8")
        return print(f"Solve the conflicts, stage the files, test, then: git commit --allow-empty -F {note}")
    changed = [to for _, to, *_ in todo]
    if changed:
        git(REPO, "add", "-A", "-f", "--", *changed)
    git(REPO, "commit", "-q", "--allow-empty", "-F", "-", data=message.encode())
    print(f"committed here as {git(REPO, 'rev-parse', '--short', 'HEAD')}, not tested yet. Undo: git reset --hard HEAD~1")


def to_clean(clean: Path, apply: bool, message: str) -> None:
    clean = outside(clean)
    tidy(clean, "the free tree")
    branch = git(clean, "symbolic-ref", "--short", "HEAD")
    if git(REPO, "status", "--porcelain"):
        print("note: only what is committed here goes along")
    base, head, source = last_common(clean), git(clean, "rev-parse", "HEAD"), git(REPO, "rev-parse", "HEAD")
    if base != head and git(clean, "diff", "--name-only", base, head):
        raise Stop(f"{git(clean, 'rev-list', '--count', f'{base}..{head}')} commits over there aren't here yet; they would be undone. First: tools/dev/clean-tree.py from-clean {clean}")
    was = trailer(clean, SOURCE)[0][1]
    if not ancestor(REPO, was, source):
        raise Stop(f"the free tree was last made from {was[:10]}, which isn't in this branch. This would take newer work out of it")
    with tempfile.TemporaryDirectory() as t:
        tree, repo = Path(t, "tree"), Path(t, "repo")
        sources.export(tree, source)
        (tree / "VERSION").write_bytes(blob(clean, "HEAD", "VERSION"))
        subprocess.run(["git", "clone", "-q", "--no-hardlinks", "--no-checkout", str(clean), str(repo)], check=True)      # nothing gets into DIR before the check
        commit = commit_tree(repo, tree, head, f"{message}\n\n{SOURCE}: {source}\n")
        if not (stat := git(repo, "diff", "--stat=130", head, commit)):
            return print("the free tree has all of it already")
        print(stat)
        git(repo, "reset", "-q", "--hard", commit, env=identity())
        judge(repo)
        if not apply:
            return print("Nothing was changed; --apply makes this one new commit there")
        git(clean, "fetch", "-q", "--no-tags", repo, "HEAD")
        git(clean, "merge", "-q", "--ff-only", commit, env=identity())
    print(f"committed there on {branch} as {git(clean, 'rev-parse', '--short', 'HEAD')}. Nothing was pushed. Undo: git -C {clean} reset --hard {head[:10]}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="what", required=True)
    for name in ("new", "check", "from-clean", "to-clean"):
        p = sub.add_parser(name)
        p.add_argument("dir", type=Path)
        if name.endswith("-clean"):
            p.add_argument("--apply", action="store_true")
        if name == "from-clean":
            p.add_argument("--conflicts", action="store_true")
        if name == "to-clean":
            p.add_argument("-m", dest="message", default="Update from the main repository")
    a = ap.parse_args()
    try:
        {"new": lambda: new(a.dir), "check": lambda: judge(a.dir), "from-clean": lambda: from_clean(a.dir, a.apply, a.conflicts),
         "to-clean": lambda: to_clean(a.dir, a.apply, a.message)}[a.what]()
    except Stop as e:
        print(f"STOPPED: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
