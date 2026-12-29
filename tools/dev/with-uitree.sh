#!/bin/bash
# SHELL_WRAP="bash tools/dev/with-uitree.sh": the shell of a nested run with the uitree plugin, so a script can ask what texts it shows
bash "$(dirname "$0")/uitree/build.sh" "$UIDRIVE_BUILD/uitree" > /dev/null || exit 1
export QT_QPA_GENERIC_PLUGINS=uitree QT_PLUGIN_PATH="$UIDRIVE_BUILD/uitree/plugins:${QT_PLUGIN_PATH:-}" QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1
export PATH="$(dirname "$1"):$PATH"   # the tools it starts: this build's, not the installed ones
exec "$@"
