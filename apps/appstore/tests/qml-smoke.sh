#!/usr/bin/env bash
# App Store QML runtime smoke: open every page offscreen (light and dark) on the fixture catalog with the in-memory
# demo backend, and fail on any QML runtime error. Nothing touches a real Flatpak installation (--demo), and the
# catalog never comes from the network (SHELF_APPSTORE_APPSTREAM + --offline).
#   qml-smoke.sh <shelf-appstore binary> <fixture dir>
set -u
bin=${1:?usage: qml-smoke.sh <shelf-appstore> <fixtures>}
fixtures=${2:?usage: qml-smoke.sh <shelf-appstore> <fixtures>}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export QT_QPA_PLATFORM=offscreen HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" XDG_CACHE_HOME="$work/home/.cache" \
  XDG_DATA_HOME="$work/home/.local/share" SHELF_APPSTORE_APPSTREAM="$fixtures/appstream.xml" SHELF_APPSTORE_OFFLINE=1
mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
pattern='TypeError|ReferenceError|Unable to assign|is not a type|Cannot assign to non-existent property|module .* is not installed|Binding loop|QML .*: .*[Ee]rror|qrc:.*: '
# the fixture's pictures are on example.invalid: whether that is reported depends on how fast the DNS says no
expected='Host example\.invalid not found'
status=0
for mode in --dark --light; do
  for page in discover create work play develop categories category:Graphics arch aur updates search:paint app:org.example.Paint app:org.gimp.GIMP app:org.example.Game app:org.not.in.Catalog app:aur:nothing; do
    log="$work/run.log"
    timeout 60 "$bin" --standalone --demo --offline $mode --page "$page" --quit-after 1500 >"$log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then echo "FAIL ($mode $page): exit $rc"; tail -20 "$log"; status=1; continue; fi
    if grep -vE "$expected" "$log" | grep -qE "$pattern"; then
      echo "FAIL ($mode $page): QML runtime errors:"
      grep -vE "$expected" "$log" | grep -E "$pattern" | sed 's/^.*qrc:/qrc:/' | sort | uniq -c | sort -rn | head -15
      status=1
    else
      echo "ok ($mode $page)"
    fi
  done
done
exit $status
