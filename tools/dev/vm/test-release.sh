#!/bin/bash
# One folder for a tester: Shelf's packages without Apple's files, their sources, the licence, an install script, checksums and a README. Nothing is published or sent.
#   systemd-run --user --unit=test-release -p CPUWeight=idle -p Nice=19 -E JOBS=2 tools/dev/vm/test-release.sh OUT
# builds the last commit (tools/dev/vm/free-packages.sh, 20 to 60 minutes) into OUT/build and puts OUT/shelf-test-VERSION together,
# with a .tar beside it. OUT/release.log ends in "RELEASE_RC 0" when all is well.
#   test-release.sh OUT --packed    takes the packages that are in OUT/build already
#   test-release.sh OUT --again     builds the last commit, but compiles only what changed since the build in OUT/build
# Try it before it leaves the house: docs/vm-tests.md, "The test release".
repo=$(cd "$(dirname "$0")/../../.." && pwd)
[ $# -ge 1 ] || { sed -n '2,8p' "$0"; exit 2; }
mkdir -p "$1" && out=$(cd "$1" && pwd) || exit 1
make() {
    set -e
    [ "${2:-}" = --packed ] || "$repo/tools/dev/vm/free-packages.sh" "$out/build" ${2:+"$2"}
    "$repo/tools/check-free-packages.py" "$out/build/pkgs"
    pkg=$(find "$out/build/pkgs" -name 'shelf-shell-0*.pkg.tar.zst'); [ -n "$pkg" ]
    version=${pkg##*/shelf-shell-}; version=${version%-*-x86_64.pkg.tar.zst}
    built() { bsdtar -xOqf "$pkg" .BUILDINFO | sed -nE "s/^installed = $1-([0-9][^-]*)-.*/\1/p"; }
    [ -n "$(built kwin)" ] && [ -n "$(built qt6-base)" ]
    # every package of the PKGBUILD, all of one version
    want=$(bash -c '. "$1"; printf "%s\n" "${pkgname[@]}"' - "$repo/packaging/arch/shelf/PKGBUILD" | sort)
    is=$(find "$out/build/pkgs" -name '*.pkg.tar.zst' -printf '%f\n' | sed -nE "s/-${version//./\\.}-[0-9]+-(x86_64|any)\.pkg\.tar\.zst$//p" | sort)
    [ "$want" = "$is" ] || { echo "not one complete set of packages:"; diff <(echo "$want") <(echo "$is"); return 1; }
    dir=$out/shelf-test-$version
    rm -rf "$dir" "$dir.tar"; mkdir -p "$dir/packages"
    cp "$out"/build/pkgs/*.pkg.tar.zst "$dir/packages/"
    cp "$repo/packaging/test-release/install.sh" "$repo/LICENSE" "$repo/LICENSING.md" "$dir/"
    # the repository is private, so the sources go along: the very tree the packages were built from (GPL version 3, section 6 a)
    mkdir "$dir/source"; cp "$out/build/shelf-$version-source.tar.gz" "$dir/source/"
    [ "$(tar -xOzf "$dir"/source/*.tar.gz "shelf-$version/LICENSE" | sha256sum)" = "$(sha256sum < "$repo/LICENSE")" ]
    cp "$repo/tools/setup-steps.sh" "$dir/"
    cp "$repo/tools/shelf-report" "$dir/shelf-report"
    python3 - "$repo/packaging/test-release" "$dir/README.txt" "$version" "$(built kwin)" "$(built qt6-base)" <<'P'
import pathlib, sys
src, out, version, kwin, qt = sys.argv[1:]
text = pathlib.Path(src, "README.txt").read_text()
for a, b in (("@VERSION@", version), ("@KWIN@", kwin), ("@QT@", qt), ("@UNTESTED@", pathlib.Path(src, "untested.txt").read_text().strip())):
    text = text.replace(a, b)
pathlib.Path(out).write_text(text)
P
    chmod +x "$dir/install.sh" "$dir/shelf-report"
    ( cd "$dir" && find . -type f ! -name SHA256SUMS -printf '%P\n' | sort | xargs -d '\n' sha256sum > SHA256SUMS && sha256sum --quiet -c SHA256SUMS )
    ! grep -rIl "$HOME" "$dir" || { echo "this computer's folder is in there"; return 1; }
    tar -C "$out" --owner=0 --group=0 --numeric-owner --sort=name -cf "$dir.tar" "${dir##*/}"
    sha256sum "$dir.tar" | sed "s| .*/| |"
    echo "$dir"
}
( make "$@" ) > "$out/release.log" 2>&1; code=$?
echo "RELEASE_RC $code" >> "$out/release.log"
tail -3 "$out/release.log"; exit $code
