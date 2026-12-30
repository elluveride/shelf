#!/bin/bash
# Packages without a single file of Apple's, for a tester outside: builds the last commit from a copy without apple-assets/,
# design/reference*/ and Apple's logo in letters, then checks the copy and the packages by content (tools/check-free-packages.py). Takes 20 to 40 minutes; run it as a unit:
#   systemd-run --user --unit=free-pack -p CPUWeight=idle -p Nice=19 tools/dev/vm/free-packages.sh OUT
# OUT/pkgs holds the packages, OUT/makepkg.log ends in "PACK_RC 0" when all is well. OUT must be new or made by this script.
repo=$(cd "$(dirname "$0")/../../.." && pwd)
[ $# = 1 ] || { sed -n '2,6p' "$0"; exit 2; }
mkdir -p "$1" && out=$(cd "$1" && pwd) || exit 1
[ -z "$(ls -A "$out")" ] || [ -e "$out/made-by-free-packages" ] || { echo "$out isn't empty"; exit 1; }
touch "$out/made-by-free-packages"
rm -rf "$out/src" "$out/build" "$out/pkgs"; mkdir "$out/src" "$out/build" "$out/pkgs"
{
    git -C "$repo" log -1 --format='%h %s'
    git -C "$repo" archive HEAD -- . ':!apple-assets' ':!design/reference-pack' ':!design/references' ':!session/fastfetch/apple.txt' | tar -x -C "$out/src" &&
    "$repo/tools/check-free-packages.py" --tree "$out/src" &&
    cd "$out/src/packaging/arch/shelf" &&
    CMAKE_BUILD_PARALLEL_LEVEL=${JOBS:-5} BUILDDIR="$out/build" PKGDEST="$out/pkgs" SRCDEST="$out/build" makepkg -fd --nocheck &&
    rm -f "$out"/pkgs/*-debug-* && "$repo/tools/check-free-packages.py" "$out/pkgs"
    code=$?
    echo "PACK_RC $code"
} > "$out/makepkg.log" 2>&1
tail -2 "$out/makepkg.log"
exit "$code"
