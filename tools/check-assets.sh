#!/bin/bash
# Which Apple material may be in the repository (CI step; also: bash tools/check-assets.sh). The repository is private and
# tracks the asset pack and the reference pack on purpose (.gitignore, docs/asset-pack.md). What must not happen:
#   - raw Apple files anywhere else, where nobody would look for them before sharing a folder
#   - Apple's fonts or installer images at all: `shelf-assets fetch-fonts` gets those from Apple
#   - a public repository with any of it (CI passes REPO_PRIVATE=true|false)
set -u
cd "${1:-$(dirname "$0")/..}" || exit 2
rc=0
say() { echo "$1"; sed 's/^/  /'; rc=1; }
raw=$(git ls-files | grep -iE '\.(pkg|icns|heic|heif|aiff?|caf|car|mov|mp4|webm)$' | grep -vE '^(apple-assets|design/reference-pack|design/references)/')
[ -z "$raw" ] || say "Raw Apple files belong in apple-assets/ or design/reference-pack/:" <<<"$raw"
fonts=$(git ls-files | grep -iE '\.(dmg|otf|ttf|ttc|woff2?)$')
[ -z "$fonts" ] || say "Fonts and disk images are never committed (shelf-assets fetch-fonts downloads them):" <<<"$fonts"
if [ "${REPO_PRIVATE:-true}" != true ]; then
  assets=$(git ls-files apple-assets design/reference-pack design/references | cut -d/ -f1-2 | sort -u)
  [ -z "$assets" ] || say "This repository is not private, and it holds Apple's material:" <<<"$assets"
fi
[ $rc = 0 ] && echo "Apple material only where it belongs."
exit $rc
