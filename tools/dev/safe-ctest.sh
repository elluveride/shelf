#!/bin/bash
# The test suite in a sandbox that shows what it would touch: an empty home, no session or system bus, no network, and a
# `claude` that only writes down who called it. Fails when a test calls claude or leaves files in the home's data or config.
#   tools/dev/safe-ctest.sh <build-dir> [ctest args...]      (needs bubblewrap)
# finder-core moves files to a Trash on its own volume; the sandbox's mounts look like other volumes, so it is left out here.
set -u
build=$(realpath "${1:?build dir}"); shift
src=$(cd "$(dirname "$(realpath "$0")")/../.." && pwd)
out=$(mktemp -d /var/tmp/shelf-safe-ctest.XXXXXX); trap 'rm -rf "$out"' EXIT
mkdir -p "$out/home/.local/bin"; : > "$out/calls"
printf '#!/bin/sh\necho "$(tr "\\0" " " </proc/$PPID/cmdline | cut -c1-200) :: $*" >> "%s/calls"\nexit 1\n' "$out" > "$out/home/.local/bin/claude"
chmod +x "$out/home/.local/bin/claude"
git=$(git -C "$src" rev-parse --path-format=absolute --git-common-dir)
[ "${SHELF_CORES:-0}" = 1 ] || ulimit -c 0   # crashes.py finds a crash without core files
export SHELF_CRASH_TAG=$$-$(date +%s%N); since=$(date +%s)
bwrap --dev-bind / / --bind "$out/home" "$HOME" --bind "$src" "$src" --bind "$build" "$build" --ro-bind "$git" "$git" --bind "$out" "$out" \
  --tmpfs "/run/user/$(id -u)" --chmod 0700 "/run/user/$(id -u)" --tmpfs /tmp --tmpfs /run/dbus --unshare-net --unshare-pid \
  --proc /proc --die-with-parent --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv WAYLAND_DISPLAY --unsetenv DISPLAY \
  --setenv PATH "$HOME/.local/bin:$PATH" --setenv TMPDIR /tmp --chdir "$src" \
  ctest --test-dir "$build" --timeout 300 --output-on-failure -E '^finder-core$' "$@"
rc=$?
if [ -s "$out/calls" ]; then echo "FAIL: tests ran the real claude CLI:"; sort "$out/calls" | uniq -c; rc=1; fi
python3 "$src/tools/dev/crashes.py" "$SHELF_CRASH_TAG" "$since" || rc=1
left=$(find "$out/home" -type f \( -path '*/.config/*' -o -path '*/.local/share/*' \))
[ -z "$left" ] || { echo "FAIL: tests wrote to the home folder:"; echo "$left"; rc=1; }
exit $rc
