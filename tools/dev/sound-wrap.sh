#!/bin/bash
# SHELL_WRAP for tools/dev/sound-timing.py: a sound server that nobody hears, sounds that begin with their first sample, and a shell
# whose frames are written down. SHELL_WRAP="bash tools/dev/sound-wrap.sh"
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
case "$XDG_DATA_HOME" in "${SHELF_REAL_HOME:-/nonexistent}"/.local/share) echo "sound-wrap.sh: only in the harness" >&2; exit 1;; esac
"$here/stallwatch/build.sh" "$XDG_RUNTIME_DIR/watch" || exit 1
. "$here/quiet-sound.sh"
python3 - "$XDG_DATA_HOME/sounds/shelf/stereo" <<'PY'
import math, os, struct, sys, wave
os.makedirs(sys.argv[1], exist_ok=True)
for name, rate in (("volume-tick", 48000), ("notification", 44100), ("alert", 48000), ("screenshot", 44100), ("trash", 44100)):
    w = wave.open(f"{sys.argv[1]}/shelf-{name}.oga", "wb")   # libsndfile goes by the content, not by the name
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(rate)
    n = rate * 15 // 100
    w.writeframes(b"".join(struct.pack("<hh", *[int(16000 * math.cos(i * 2 * math.pi * 440 / rate))] * 2) for i in range(n)))
    w.close()
PY
FRAMEWATCH_LOG="$XDG_RUNTIME_DIR/frames" LD_PRELOAD="$XDG_RUNTIME_DIR/watch/framewatch.so" exec "$@"
