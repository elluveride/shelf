#!/bin/bash
# Demo Apple menu > Recent Items for harness shots: a Shelf launch history and a recently-used.xbel whose documents
# exist (Recent Items lists existing files only). Writes only into <dir> (kwin-shot passes OUT/data).
#   shot-recent.sh <dir>
set -u
D=${1:?usage: shot-recent.sh <dir>}
mkdir -p "$D/docs"
cat > "$D/recent-apps.json" <<'EOF'
{"apps": ["org.shelf.textedit", "org.shelf.finder", "org.shelf.calculator", "org.shelf.terminal", "org.shelf.settings"]}
EOF
for f in "Race Plan.txt" "Q3 Report.pdf" "Track Photo.png" "Warm-up Mix.mp3" "Notes.md"; do : > "$D/docs/$f"; done
url() { python3 -c 'import sys, pathlib; print(pathlib.Path(sys.argv[1]).as_uri())' "$D/docs/$1"; }
{
  echo '<?xml version="1.0" encoding="UTF-8"?>'
  echo '<xbel version="1.0" xmlns:bookmark="http://www.freedesktop.org/standards/desktop-bookmarks" xmlns:mime="http://www.freedesktop.org/standards/shared-mime-info">'
  i=0
  for f in "Race Plan.txt:text/plain" "Q3 Report.pdf:application/pdf" "Track Photo.png:image/png" "Warm-up Mix.mp3:audio/mpeg" "Notes.md:text/markdown"; do
    name=${f%%:*}; mime=${f#*:}; i=$((i + 1))
    echo "  <bookmark href=\"$(url "$name")\" added=\"2026-12-1${i}T10:00:00Z\" modified=\"2026-12-1${i}T10:00:00Z\" visited=\"2026-12-1${i}T10:00:00Z\">"
    echo "    <info><metadata owner=\"http://freedesktop.org\"><mime:mime-type type=\"$mime\"/></metadata></info>"
    echo "  </bookmark>"
  done
  echo '</xbel>'
} > "$D/recently-used.xbel"
