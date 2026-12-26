#!/bin/bash
# SHELL_WRAP for tools/dev/music-shell.py: gives the nested session a stand-in Music app (desktop file org.shelf.music and a
# `shelf-music` that writes down its arguments and opens a window with the id Music has from the Flatpak), then starts the shell.
#   SHELL_WRAP="bash tools/dev/music-wrap.sh <build dir>"
set -u
build=$(realpath "$1"); shift
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
case "$XDG_DATA_HOME" in "${SHELF_REAL_HOME:-/nonexistent}"/.local/share) echo "music-wrap.sh: only in the harness" >&2; exit 1;; esac
bin=$XDG_RUNTIME_DIR/music-bin; mkdir -p "$bin" "$XDG_DATA_HOME/applications"
[ -x "$build/bin/shelf-keycatcher" ] || bash "$here/keycatcher/build.sh" "$build/bin/shelf-keycatcher" >/dev/null
cat > "$bin/shelf-music" <<RUN
#!/bin/bash
echo "start \$*" >> "$XDG_RUNTIME_DIR/music-calls"
case "\${1:-}" in "") exec "$build/bin/shelf-keycatcher" --app-id app.zen_browser.zen.org.shelf.music --title "YouTube Music" >> "$XDG_RUNTIME_DIR/music-calls" 2>&1;; esac
RUN
chmod +x "$bin/shelf-music"
printf '[Desktop Entry]\nType=Application\nName=Music\nExec=shelf-music\nIcon=music\nStartupWMClass=app.zen_browser.zen.org.shelf.music\nCategories=AudioVideo;\n' \
  > "$XDG_DATA_HOME/applications/org.shelf.music.desktop"
export PATH="$bin:$build/bin:$PATH"
exec "$@"
