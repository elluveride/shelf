#!/bin/bash
# see-through.py with the real Zen (Flatpak), its transparency settings and the CSS of the "Transparent Zen" mod in a throwaway
# profile, deleted afterwards. The developer's Zen, its profiles and windows are never touched.
#   tools/dev/see-through.sh <build> <out> [mod.css]
set -u
here=$(dirname "$(realpath "$0")"); build=$(realpath "$1"); out=$(realpath -m "$2")
export ZEN_TEST=$HOME/.var/app/app.zen_browser.zen/shelf-dev-see-$$ UIDRIVE_BUILD=$build UIDRIVE_OUT=$out/shots DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
mkdir -p "$ZEN_TEST/chrome"; trap 'rm -rf "$ZEN_TEST"' EXIT
sed -n "/^cat > .*user.js/,/^PREFS/p;/user_pref/p" "$here/music-zen.sh" | grep '^user_pref' | sort -u > "$ZEN_TEST/user.js"
cat >> "$ZEN_TEST/user.js" <<'PREFS'
user_pref("zen.widget.linux.transparency", true);
user_pref("browser.tabs.allow_transparent_browser", true);
user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);
user_pref("zen.view.compact.enable-at-startup", false);
PREFS
[ -z "${3:-}" ] || cp "$3" "$ZEN_TEST/chrome/userChrome.css"
printf '%s' '<!doctype html><title>page</title><style>html,body{background:transparent!important}h1{color:#fff;font:600 40px sans-serif;margin:40px}</style><h1>A see-through page</h1>' > "$ZEN_TEST/page.html"
printf 'user_pref("browser.startup.page", 1);\nuser_pref("browser.startup.homepage", "file://%s/page.html");\n' "$ZEN_TEST" >> "$ZEN_TEST/user.js"
SHOT_APP_CMD="python3 $here/see-through.py zen" SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 \
  bwrap --dev-bind / / --tmpfs /dev/dri --die-with-parent bash "$here/kwin-shot.sh" "$build" "$out" dark-run-seezen
cat "$out/run-dark-run-seezen.log"; grep -qx "RESULT ok" "$out/run-dark-run-seezen.log"
