# Sourced by the harness scripts after OUT is set and emptied: HOME and every XDG dir move into $OUT/home, so a nested
# shell, Finder or Jarvis never sees or changes the developer's Trash, files, history or caches (they used to: only
# XDG_CONFIG_HOME was moved, and --open empty-trash! emptied the real Trash). Fonts and icons are linked, read only in use.
# Jarvis never finds the developer's signed-in `claude`: tests that need one name a fake in agent.json (claudePath).
[ "${SHELF_CORES:-0}" = 1 ] || ulimit -c 0   # no core files (test-bus.sh)
_real=${SHELF_REAL_HOME:-$HOME}
export SHELF_REAL_HOME="$_real" HOME="$OUT/home"
export XDG_DATA_HOME="$HOME/.local/share" XDG_STATE_HOME="$HOME/.local/state" XDG_CACHE_HOME="${OUT}/cache"
export SHELF_AGENT_CLAUDE="${SHELF_AGENT_CLAUDE:-/nonexistent/claude}"
mkdir -p "$XDG_DATA_HOME" "$XDG_STATE_HOME" "$XDG_CACHE_HOME"
[ -d "$_real/.local/share/fonts" ] && ln -sfn "$_real/.local/share/fonts" "$XDG_DATA_HOME/fonts"
mkdir -p "$XDG_DATA_HOME/icons"   # a folder of its own: Settings writes pointer themes there
for _d in "$_real"/.local/share/icons/*; do [ -e "$_d" ] && ln -sfn "$_d" "$XDG_DATA_HOME/icons/"; done
[ -d "$_real/.fonts" ] && ln -sfn "$_real/.fonts" "$HOME/.fonts"
if [ -n "${SHOT_SOUNDS:-}" ]; then   # the names of Shelf's sounds, empty: what would play can be seen and not heard
    mkdir -p "$XDG_DATA_HOME/sounds/shelf/stereo"
    for _d in "$_real"/.local/share/sounds/shelf/stereo/*.oga; do [ -e "$_d" ] && : > "$XDG_DATA_HOME/sounds/shelf/stereo/${_d##*/}"; done
fi
unset _real _d
