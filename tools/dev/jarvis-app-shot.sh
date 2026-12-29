#!/bin/bash
# SHOT_APP_CMD helper for Jarvis app screenshots (with SHELL_WRAP=tools/dev/jarvis-wrap.sh, so the daemon runs against
# the mock API inside the scenario's private bus): seeds a few conversations, pins one, then opens the app and asks
# something consequential so its transcript shows the confirmation sheet.
#   SHOT_APP_CMD="bash tools/dev/jarvis-app-shot.sh <prefix>/bin/shelf-jarvis" kwin-shot.sh build OUT dark-run-jarvis
set -u
APP=$1; shift
A="gdbus call --session --dest org.shelf.Agent1 --object-path /org/shelf/Agent1 --method org.shelf.Agent1"
cid() { sed -E "s/^\('([^']*)',\)$/\1/"; }
c1=$($A.Ask "" "What's a good warm-up before a 5K?" | cid); sleep 1.5
c2=$($A.Ask "" "Summarise my training week" | cid); sleep 1.5
c3=$($A.Ask "" "How do I run negative splits in a race?" | cid); sleep 1.5
$A.PinConversation "$c1" true > /dev/null
exec "$APP" --ask "${JARVIS_SHOT_ASK:-Clean up the old screenshots on my Desktop}" "$@"
