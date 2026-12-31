#!/usr/bin/env python3
"""pacman's face for the App Store's tests, over a made-up system in $PACFAKE; the real one is never asked.
  $PACFAKE/db/local/*/desc      what is installed          $PACFAKE/foreign   names no repository has
  $PACFAKE/repo                 lines: repo/name version [provides,...] | description
What a stand-in for PackageKit does with it:
  --put name version [foreign] [conflict...]    --files <package files>    --repo <PackageKit ids>    --drop name"""
import os
import pathlib
import shutil
import subprocess
import sys

D = pathlib.Path(os.environ["PACFAKE"])
LOCAL = D / "db" / "local"
LOCAL.mkdir(parents=True, exist_ok=True)
(D / "db" / "sync").mkdir(exist_ok=True)
(LOCAL / "ALPM_DB_VERSION").write_text("9\n")      # the real makepkg asks the real pacman inside the sandbox
a = sys.argv[1:]


def installed():
    out = {}
    for d in LOCAL.glob("*/"):
        lines = (d / "desc").read_text().split("\n")
        out[lines[1]] = (lines[4], d)
    return out


def foreign():
    return set((D / "foreign").read_text().split()) if (D / "foreign").exists() else set()


def repo():
    out = []
    for line in (D / "repo").read_text().splitlines() if (D / "repo").exists() else []:
        head, _, text = line.partition(" | ")
        f = head.split()
        out.append((f[0].split("/")[0], f[0].split("/")[1], f[1], f[2].split(",") if len(f) > 2 else [], text))
    return out


def drop(name):
    if name in installed():
        shutil.rmtree(installed()[name][1])


def put(name, version, other, fields):
    drop(name)
    d = LOCAL / f"{name}-{version}"
    d.mkdir()
    (d / "desc").write_text(f"%NAME%\n{name}\n\n%VERSION%\n{version}\n\n" + "".join(f"%{k}%\n" + "\n".join(v) + "\n\n" for k, v in fields.items() if v))
    (D / "foreign").write_text("\n".join(sorted(foreign() - {name} | ({name} if other else set()))))


def info(path):
    text = subprocess.run(["bsdtar", "-xOqf", path, ".PKGINFO"], capture_output=True, text=True, check=True).stdout
    f = {}
    for line in text.splitlines():
        k, _, v = line.partition(" = ")
        f.setdefault(k, []).append(v)
    return f


def base(dep):
    for c in "<>=":
        dep = dep.split(c)[0]
    return dep


if a[0] == "--put":
    put(a[1], a[2], "foreign" in a[3:], {"CONFLICTS": [x for x in a[3:] if x != "foreign"]})
elif a[0] == "--drop":
    drop(a[1].split(";")[0])
elif a[0] == "--files":
    for f in map(info, a[1:]):
        for c in f.get("conflict", []):
            drop(base(c))
        put(f["pkgname"][0], f["pkgver"][0], True, {"PROVIDES": f.get("provides"), "CONFLICTS": f.get("conflict"), "DEPENDS": f.get("depend")})
elif a[0] == "--repo":
    for r, n, v, p, _ in repo():
        if n in [x.split(";")[0] for x in a[1:]]:
            put(n, v, False, {"PROVIDES": p})
elif a[0] == "-Q":
    print("\n".join(f"{n} {v[0]}" for n, v in sorted(installed().items())))
elif a[0] == "-Qmq":
    print("\n".join(sorted(foreign() & set(installed()))))
elif a[0] == "-Qeq":
    print("\n".join(sorted(installed())))
elif a[0] == "-Qo":
    for f in a[2:]:
        owner = pathlib.Path(f).stem
        if owner in installed():
            print(f"{f} is owned by {owner} {installed()[owner][0]}")
elif a[0] == "-Ss":
    for r, n, v, _, text in repo():
        print(f"{r}/{n} {v}{' [installed]' if n in installed() else ''}\n    {text}")
elif a[0] == "-Si":
    hit = [x for x in repo() if x[1] == a[-1]]
    if not hit:
        sys.exit(1)
    print(f"Repository      : {hit[0][0]}\nName            : {hit[0][1]}\nVersion         : {hit[0][2]}\nDescription     : {hit[0][4]}\nURL             : https://example.org/{hit[0][1]}\n"
          "Licenses        : MIT\nDepends On      : glibc  libthing>=2\nInstalled Size  : 1.50 MiB")
elif a[0] == "-Sddp":
    if not (D / "repo").exists():
        sys.exit("error: database file for 'core' does not exist (use '-Sy' to download)")
    want = base(a[-1])
    hit = [x for x in repo() if x[1] == want or want in [base(p) for p in x[3]]]
    if not hit:
        sys.exit(f"error: target not found: {a[-1]}")
    print(f"{hit[0][0]}/{hit[0][1]}")
elif a[0] == "-U" and "--print" in a:
    infos = [info(f) for f in a[a.index("--") + 1:]]
    have = set(installed()) | {base(line) for d in LOCAL.glob("*/") for line in (d / "desc").read_text().split("\n")}
    for f in infos:
        have |= {f["pkgname"][0], *map(base, f.get("provides", []))}
    for f in infos:
        for dep in f.get("depend", []):
            if base(dep) not in have:
                hit = [x for x in repo() if x[1] == base(dep)]
                if not hit:
                    sys.exit(f"error: failed to prepare transaction (could not satisfy dependencies)\n:: unable to satisfy dependency '{dep}' required by {f['pkgname'][0]}")
                print(f"{hit[0][0]}/{hit[0][1]}")
        print("local/" + f["pkgname"][0])
elif a[0] == "-Rs":
    print(a[-1])
else:
    sys.exit("fakepacman: " + " ".join(a))
