#!/bin/sh
# Shelf's version, the one place that makes it (PKGBUILD, CMake, releases). It is the build number, which is the number of commits,
# read as a version: build 839 is 0.8.39, build 1000 is 1.0.0, build 1234 is 1.2.34 (the owner, 30 December 2026).
#   tools/version.sh           0.8.39.5d8e7a4   with the commit: packages, so that two builds can be told apart
#   tools/version.sh --short   0.8.39           what people see
#   tools/version.sh --build   839.5d8e7a4      what the file VERSION of an exported tree holds
# An exported tree has no history to count: its file VERSION says where it came from. If it became a repository of its own, its
# first commit is that build and every commit after it counts on. The file must not be in this repository.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
base=; from=
[ ! -f "$root/VERSION" ] || IFS=. read -r base from < "$root/VERSION" || [ -n "$base" ]
case $base in *[!0-9]*) echo "version.sh: VERSION should be like 839.5d8e7a4" >&2; exit 1 ;; esac
top=$(git -C "$root" rev-parse --show-toplevel 2>/dev/null) && top=$(CDPATH= cd -- "$top" && pwd -P) || top=
if [ "$top" = "$root" ] && sha=$(git -C "$root" rev-parse --short=7 HEAD 2>/dev/null); then   # not a repository that merely lies around the tree
    n=$(git -C "$root" rev-list --count HEAD)
    [ -z "$base" ] || n=$((base + n - 1))
elif [ -n "$base" ]; then n=$base sha=$from
else n=0 sha=local$(date +%Y%m%d%H%M)   # a copy that nobody exported
fi
v=$((n / 1000)).$((n / 100 % 10)).$((n % 100))
case ${1:-} in
    --short) echo "$v" ;;
    --build) echo "$n.$sha" ;;
    '') echo "$v.$sha" ;;
    *) echo "version.sh [--short | --build]" >&2; exit 2 ;;
esac
