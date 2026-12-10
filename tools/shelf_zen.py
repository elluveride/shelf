#!/usr/bin/env python3
"""shelf-zen: opt-in installer for Shelf's Zen Browser look (session/zen: userChrome.css + user.js).

  shelf-zen profiles                         list Zen profiles (and whether the Shelf look is installed)
  shelf-zen install   --profile NAME|PATH    show what would change (dry run, the default)
                                             (--profile default = the profile Zen opens, from profiles.ini)
  shelf-zen install   --profile NAME|PATH --apply
  shelf-zen uninstall --profile NAME|PATH [--apply]

What install does to <profile>:
  chrome/shelf-zen.css   Shelf's stylesheet (a copy of session/zen/userChrome.css)
  chrome/userChrome.css  gets one line, @import "shelf-zen.css";  -- your own rules stay as they are
  user.js                gets a marked "shelf-zen" block with the prefs; the rest of the file stays as it is
Every existing file is copied to <file>.shelf-bak-<timestamp> before it is changed. Nothing is written without
--apply, and running it twice changes nothing. Quit Zen first: it reads user.js and userChrome.css at startup.
"""
from __future__ import annotations

import argparse
import configparser
import datetime as _dt
import os
import shutil
import sys
from dataclasses import dataclass
from pathlib import Path

CSS_NAME = "shelf-zen.css"
IMPORT_LINE = f'@import "{CSS_NAME}";  /* Shelf look (shelf-zen); remove this line to turn it off */'
BEGIN = "// >>> shelf-zen: managed block, `shelf-zen install` rewrites it (edits inside are lost)"
END = "// <<< shelf-zen"


def source_dir() -> Path:
    """session/zen in a checkout, else the installed copy."""
    env = os.environ.get("SHELF_ZEN_DIR")
    here = Path(__file__).resolve().parent
    cands = [Path(env)] if env else []
    cands += [here.parent / "session" / "zen", here.parent / "share" / "shelf" / "zen",
              Path("/usr/share/shelf/zen"), Path("/usr/local/share/shelf/zen")]
    for c in cands:
        if (c / "userChrome.css").is_file() and (c / "user.js").is_file():
            return c
    raise SystemExit("shelf-zen: can't find the Shelf Zen files (session/zen); set SHELF_ZEN_DIR")


# ---------------------------------------------------------------------------------------------- profiles

def zen_roots(home: Path | None = None) -> list[Path]:
    """Directories that hold Zen's profiles.ini: ~/.zen (older releases), $XDG_CONFIG_HOME/zen (newer), Flatpak."""
    home = home or Path.home()
    xdg = Path(os.environ.get("XDG_CONFIG_HOME") or home / ".config")
    roots = [home / ".zen", xdg / "zen", home / ".var/app/app.zen_browser.zen/.zen",
             home / ".var/app/app.zen_browser.zen/config/zen"]
    out = []
    for r in roots:
        if r not in out:
            out.append(r)
    return out


@dataclass
class Profile:
    name: str
    path: Path
    default: bool


def read_profiles(root: Path) -> list[Profile]:
    ini = root / "profiles.ini"
    if not ini.is_file():
        return []
    cp = configparser.RawConfigParser(strict=False, interpolation=None)
    cp.optionxform = str
    try:
        cp.read(ini, encoding="utf-8")
    except configparser.Error:
        return []
    # The profile Zen opens is the [Install<hash>] section's Default= (one per installation: tarball, Flatpak, ...).
    # [ProfileN] Default=1 is the legacy marker that Firefox/Zen only use when there is no Install section; it
    # often still points at a stale, empty "Default Profile", so it must not count once an Install default exists.
    install_defaults = {cp.get(s, "Default") for s in cp.sections() if s.startswith("Install") and cp.has_option(s, "Default")}
    out = []
    for s in cp.sections():
        if not s.startswith("Profile") or not cp.has_option(s, "Path"):
            continue
        raw = cp.get(s, "Path")
        rel = cp.get(s, "IsRelative", fallback="1").strip() == "1"
        path = (root / raw) if rel else Path(raw)
        if install_defaults:
            default = raw in install_defaults or str(path) in install_defaults
        else:
            default = cp.get(s, "Default", fallback="0").strip() == "1"
        out.append(Profile(cp.get(s, "Name", fallback=raw), path, default))
    return out


def all_profiles(home: Path | None = None) -> list[Profile]:
    return [p for r in zen_roots(home) for p in read_profiles(r)]


def resolve_profile(arg: str, home: Path | None = None) -> Path:
    """A profile directory path, the Name= of a profile in profiles.ini, or "default" (the profile Zen opens)."""
    p = Path(arg).expanduser()
    if p.is_dir():
        return p
    if arg == "default":
        defs = [x.path for x in all_profiles(home) if x.default and x.path.is_dir()]
        if len(defs) == 1:
            return defs[0]
        raise SystemExit("shelf-zen: " + ("no default Zen profile found" if not defs else
                         "several default Zen profiles (one per Zen install): " + ", ".join(map(str, defs)))
                         + "; pass --profile DIR. Try `shelf-zen profiles`.")
    matches = [x.path for x in all_profiles(home) if x.name == arg]
    if len(matches) == 1:
        return matches[0]
    if len(matches) > 1:
        raise SystemExit(f"shelf-zen: several Zen profiles are named {arg!r}; pass the directory instead: "
                         + ", ".join(map(str, matches)))
    raise SystemExit(f"shelf-zen: no Zen profile {arg!r} (not a directory, not a profile name). Try `shelf-zen profiles`.")


def is_installed(profile: Path) -> bool:
    uc = profile / "chrome" / "userChrome.css"
    return uc.is_file() and IMPORT_LINE.split(";")[0] in uc.read_text(encoding="utf-8", errors="replace")


# ---------------------------------------------------------------------------------------------- planning
# A plan is a list of Actions; nothing touches the disk until apply() runs them.

@dataclass
class Action:
    path: Path
    new: str | None          # new file content; None = delete
    why: str
    backup: bool             # copy the existing file aside first


def _read(p: Path) -> str | None:
    return p.read_text(encoding="utf-8") if p.is_file() else None


def _with_import(css: str) -> str:
    """Insert the @import as the first rule. @import must precede every rule except @charset (and @layer
    statements), so it goes right after a leading @charset line if there is one."""
    lines = css.splitlines(keepends=True)
    at = 1 if lines and lines[0].lstrip().lower().startswith("@charset") else 0
    lines.insert(at, IMPORT_LINE + "\n")
    return "".join(lines)


def _without_import(css: str) -> str:
    key = IMPORT_LINE.split(";")[0]
    return "".join(l for l in css.splitlines(keepends=True) if key not in l)


def _strip_block(text: str) -> str:
    out, skip = [], False
    for line in text.splitlines(keepends=True):
        s = line.strip()
        if s.startswith(BEGIN[:20]):
            skip = True
            continue
        if skip and s.startswith(END):
            skip = False
            continue
        if not skip:
            out.append(line)
    return "".join(out)


def _with_block(text: str, prefs: str) -> str:
    base = _strip_block(text).rstrip("\n")
    block = f"{BEGIN}\n{prefs.rstrip()}\n{END}\n"
    return (base + "\n\n" + block) if base else block


def plan_install(profile: Path, src: Path) -> list[Action]:
    chrome = profile / "chrome"
    css_src = (src / "userChrome.css").read_text(encoding="utf-8")
    prefs = (src / "user.js").read_text(encoding="utf-8")
    acts: list[Action] = []

    cur = _read(chrome / CSS_NAME)
    if cur != css_src:
        acts.append(Action(chrome / CSS_NAME, css_src, "update Shelf stylesheet" if cur is not None else "add Shelf stylesheet",
                           backup=cur is not None))

    uc = chrome / "userChrome.css"
    cur = _read(uc)
    if cur is None:
        acts.append(Action(uc, "/* userChrome.css: your own Zen tweaks go below the import. */\n" + IMPORT_LINE + "\n",
                           "create userChrome.css that imports the Shelf stylesheet", backup=False))
    elif IMPORT_LINE.split(";")[0] not in cur:
        acts.append(Action(uc, _with_import(cur), "add one @import line at the top of your userChrome.css", backup=True))

    uj = profile / "user.js"
    cur = _read(uj)
    new = _with_block(cur or "", prefs)
    if cur != new:
        acts.append(Action(uj, new, ("update" if cur and BEGIN[:20] in cur else "add") + " the shelf-zen prefs block in user.js",
                           backup=cur is not None))
    return acts


def plan_uninstall(profile: Path) -> list[Action]:
    chrome = profile / "chrome"
    acts: list[Action] = []
    if (chrome / CSS_NAME).is_file():
        acts.append(Action(chrome / CSS_NAME, None, "remove Shelf stylesheet", backup=True))
    cur = _read(chrome / "userChrome.css")
    if cur is not None and IMPORT_LINE.split(";")[0] in cur:
        acts.append(Action(chrome / "userChrome.css", _without_import(cur), "remove the @import line", backup=True))
    cur = _read(profile / "user.js")
    if cur is not None and BEGIN[:20] in cur:
        acts.append(Action(profile / "user.js", _strip_block(cur).rstrip("\n") + "\n", "remove the shelf-zen prefs block "
                           "(Zen keeps the values in prefs.js; reset them in about:config if you want the defaults back)",
                           backup=True))
    return acts


def backup_path(p: Path, stamp: str) -> Path:
    b = p.with_name(f"{p.name}.shelf-bak-{stamp}")
    n = 1
    while b.exists():
        b = p.with_name(f"{p.name}.shelf-bak-{stamp}-{n}")
        n += 1
    return b


def apply(acts: list[Action], stamp: str | None = None) -> list[Path]:
    """Run the plan. Returns the backups made."""
    stamp = stamp or _dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    backups = []
    for a in acts:
        if a.backup and a.path.exists():
            b = backup_path(a.path, stamp)
            shutil.copy2(a.path, b)
            backups.append(b)
        if a.new is None:
            a.path.unlink(missing_ok=True)
        else:
            a.path.parent.mkdir(parents=True, exist_ok=True)
            tmp = a.path.with_name(a.path.name + ".shelf-tmp")
            tmp.write_text(a.new, encoding="utf-8", newline="\n")
            os.replace(tmp, a.path)
    return backups


def profile_in_use(profile: Path) -> bool:
    """Zen holds a POSIX lock on .parentlock while it runs. The `lock` symlink alone proves nothing: it survives
    a crash or a killed session (and its host:+pid target is a Flatpak sandbox pid), so test the real lock."""
    parent = profile / ".parentlock"
    if parent.is_file():
        try:
            import fcntl
            with open(parent, "r+b") as f:
                fcntl.lockf(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                fcntl.lockf(f, fcntl.LOCK_UN)
            return False
        except OSError:
            return True
    return (profile / "lock").is_symlink() or (profile / "lock").exists()


# ---------------------------------------------------------------------------------------------- CLI

def cmd_profiles(_args) -> int:
    profs = all_profiles()
    if not profs:
        print("No Zen profiles found in: " + ", ".join(str(r) for r in zen_roots()))
        print("Start Zen once to create one, or pass a profile directory with --profile.")
        return 1
    for p in profs:
        flags = [f for f, on in (("default", p.default), ("Shelf look installed", is_installed(p.path)),
                                 ("missing", not p.path.is_dir())) if on]
        print(f"{p.name:24} {p.path}" + (f"  [{', '.join(flags)}]" if flags else ""))
    return 0


def run_plan(acts: list[Action], profile: Path, do_apply: bool, verb: str) -> int:
    if not acts:
        print(f"{profile}: nothing to do (already {verb}ed).")
        return 0
    print(f"{'Changing' if do_apply else 'Dry run, would change'} {profile}:")
    for a in acts:
        extra = " (backup first)" if a.backup else ""
        print(f"  {'delete' if a.new is None else 'write '} {a.path.relative_to(profile)}: {a.why}{extra}")
    if not do_apply:
        print("Nothing was changed. Re-run with --apply to do it.")
        return 0
    if profile_in_use(profile):
        print("Note: this profile looks open in Zen; quit and restart Zen to load the changes.")
    for b in apply(acts):
        print(f"  backup {b.relative_to(profile)}")
    print(f"Done. Restart Zen to see it." + (" To undo: shelf-zen uninstall --profile " + str(profile) + " --apply"
                                              if verb == "install" else ""))
    return 0


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(prog="shelf-zen", description="Install Shelf's macOS look into a Zen Browser profile (opt-in).")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("profiles", help="list Zen profiles")
    for name in ("install", "uninstall"):
        s = sub.add_parser(name, help=f"{name} the Shelf look (dry run unless --apply)")
        s.add_argument("--profile", help="profile directory or profile name (see `shelf-zen profiles`)")
        s.add_argument("--apply", action="store_true", help="really change files (default: only print the plan)")
    args = ap.parse_args(argv)
    if args.cmd == "profiles":
        return cmd_profiles(args)
    if not args.profile:
        print("shelf-zen: choose a profile with --profile NAME|PATH. Zen profiles on this machine:", file=sys.stderr)
        for p in all_profiles():
            print(f"  {p.name:24} {p.path}{'  [default]' if p.default else ''}", file=sys.stderr)
        return 2
    profile = resolve_profile(args.profile)
    acts = plan_install(profile, source_dir()) if args.cmd == "install" else plan_uninstall(profile)
    return run_plan(acts, profile, args.apply, args.cmd)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
