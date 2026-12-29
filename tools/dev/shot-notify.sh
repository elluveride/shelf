#!/bin/bash
# Extra notifications for harness shots (run INSIDE kwin-shot's private bus via SHOT_PRE_CMD; never on a real
# session):  SHOT_PRE_CMD='bash tools/dev/shot-notify.sh stack' kwin-shot.sh build OUT dark-nc
#   stack: two Mail notifications, then two more Messages ones, so (with the nc scenario's own Messages + Calendar)
#          Notification Center shows a 3-card Messages stack on top, Calendar, and a 2-card Mail stack.
set -u
N="gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications --method org.freedesktop.Notifications.Notify"
case "${1:-stack}" in
  stack)
    sleep 1.2   # after the nc scenario's own two notifications
    $N "Mail" 0 "org.shelf.finder" "Stephen Hackett" "hey buddy — are we still on for Thursday?" "[]" "{}" 0
    $N "Mail" 0 "org.shelf.finder" "Lucia Ortega" "Draft of the Q3 report attached, comments welcome." "[]" "{}" 0
    sleep 0.3
    $N "Messages" 0 "org.shelf.textedit" "Coach Brecht" "Also: hydrate tonight, it'll be warm at the start." "[]" "{}" 0
    $N "Messages" 0 "org.shelf.textedit" "Coach Brecht" "Warm-up at 6:00 sharp by the north gate." "[]" "{}" 0
    ;;
esac
