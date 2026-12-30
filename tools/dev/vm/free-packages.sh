#!/bin/bash
# Packages without a single file of Apple's and without a trace of this computer, for a tester outside: builds the last commit from a
# copy without apple-assets/, design/reference*/ and Apple's logo in letters, then checks both by content (tools/check-free-packages.py). Takes 20 to 60 minutes; run it as
# a unit:
#   systemd-run --user --unit=free-pack -p CPUWeight=idle -p Nice=19 -E JOBS=2 tools/dev/vm/free-packages.sh OUT
# With --again after OUT it compiles only what changed since the last time.
# OUT/pkgs holds the packages, OUT/shelf-VERSION-source.tar.gz the sources they were made of, OUT/makepkg.log ends in "PACK_RC 0" when all is well. OUT must be new or made by this script.
repo=$(cd "$(dirname "$0")/../../.." && pwd)
again=${2:-}
[ $# = 1 ] || [ "$again" = --again ] || { sed -n '2,7p' "$0"; exit 2; }
mkdir -p "$1" && out=$(cd "$1" && pwd) || exit 1
[ -z "$(ls -A "$out")" ] || [ -e "$out/made-by-free-packages" ] || { echo "$out isn't empty"; exit 1; }
touch "$out/made-by-free-packages"
work=$out/build/shelf/src
[ -d "$work/build" ] || again=
[ -n "$again" ] || rm -rf "$out/src" "$out/build"
rm -rf "$out/new" "$out/pkgs" "$work/stage" "$work/taken" "$out/build/shelf/pkg" "$out"/*-source.tar.gz; mkdir -p "$out/new" "$out/src" "$out/build" "$out/pkgs"
# makepkg writes into every package what is installed on the computer that built it, all of it. Only what decides whether the package
# fits is anybody's business (shelf-update reads kwin and qt6-base there).
cat > "$out/pacman" <<'E2'
#!/bin/bash
[ $# = 1 ] && [ "$1" = -Qi ] && set -- -Qi kwin qt6-base qt6-declarative kdecoration layer-shell-qt gcc glibc cmake
exec /usr/bin/pacman "$@"
E2
chmod +x "$out/pacman"
{
    git -C "$repo" log -1 --format='%h %s'
    # the copy has no .git, so the version is written down here
    version=$(printf '0.1.0.r%s.%s' "$(git -C "$repo" rev-list --count HEAD)" "$(git -C "$repo" rev-parse --short HEAD)")
    git -C "$repo" archive HEAD -- . ':!apple-assets' ':!design/reference-pack' ':!design/references' ':!session/fastfetch/apple.txt' | tar -x -C "$out/new" &&
    "$repo/tools/dev/vm/clean-sources.py" "$out/new" &&
    sed -i "s/^    printf '0.1.0.local.*/    printf '$version'/" "$out/new/packaging/arch/shelf/PKGBUILD" &&
    "$repo/tools/check-free-packages.py" --tree "$out/new" &&
    # unchanged files keep their time, so --again compiles the rest only
    rsync -r --links --perms --checksum --delete "$out/new/" "$out/src/" && rm -rf "$out/new" &&
    # what the packages are made of, to go with them (GPL version 3, section 6)
    tar -C "$out" --owner=0 --group=0 --numeric-owner --sort=name --transform "s|^src|shelf-$version|" -czf "$out/shelf-$version-source.tar.gz" src &&
    # in /mnt, so that no folder of this computer's gets into the packages. (In there root doesn't exist, and fakeroot would really try.)
    bwrap --dev-bind / / --tmpfs /mnt --bind "$out" /mnt --chdir /mnt/src/packaging/arch/shelf --setenv HOME /mnt --setenv PACMAN /mnt/pacman --setenv PACKAGER "Shelf <shelf@example.invalid>" \
        --setenv CMAKE_BUILD_PARALLEL_LEVEL "${JOBS:-5}" --setenv BUILDDIR /mnt/build --setenv PKGDEST /mnt/pkgs --setenv SRCDEST /mnt/build --unsetenv XDG_CONFIG_HOME \
        --setenv FAKEROOTDONTTRYCHOWN 1 \
        makepkg -fd --nocheck &&
    rm -f "$out"/pkgs/*-debug-* && "$repo/tools/check-free-packages.py" "$out/pkgs"
    code=$?
    echo "PACK_RC $code"
} > "$out/makepkg.log" 2>&1
tail -2 "$out/makepkg.log"
exit "$code"
