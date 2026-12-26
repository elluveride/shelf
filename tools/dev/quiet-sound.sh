# Sourced inside a nested session (its own $XDG_RUNTIME_DIR): a sound server of its own whose only output goes nowhere.
# Browsers announce a media player only for something audible, so they need one; the developer's speakers and sound server
# are never touched (wireplumber's hardware monitors are off). Sets QUIET_SOUND_PIDS.
_snd=$XDG_RUNTIME_DIR/sound
case "$XDG_RUNTIME_DIR" in /run/user/*) echo "quiet-sound.sh: not in a real session" >&2; return 1 2>/dev/null || exit 1;; esac
mkdir -p "$_snd/wireplumber/wireplumber.conf.d"
cat > "$_snd/wireplumber/wireplumber.conf.d/90-no-hardware.conf" <<'CONF'
wireplumber.profiles = {
  main = {
    hardware.audio = disabled, hardware.bluetooth = disabled, hardware.video-capture = disabled
    monitor.alsa = disabled, monitor.alsa-midi = disabled, monitor.alsa.reserve-device = disabled
    monitor.bluez = disabled, monitor.bluez-midi = disabled, monitor.v4l2 = disabled, monitor.libcamera = disabled
  }
}
CONF
XDG_CONFIG_HOME=$_snd XDG_STATE_HOME=$_snd/state pipewire > "$_snd/pipewire.log" 2>&1 & QUIET_SOUND_PIDS=$!
sleep 0.7
XDG_CONFIG_HOME=$_snd XDG_STATE_HOME=$_snd/state wireplumber > "$_snd/wireplumber.log" 2>&1 & QUIET_SOUND_PIDS="$QUIET_SOUND_PIDS $!"
XDG_CONFIG_HOME=$_snd pipewire-pulse > "$_snd/pulse.log" 2>&1 & QUIET_SOUND_PIDS="$QUIET_SOUND_PIDS $!"
sleep 1.5
pactl load-module module-null-sink sink_name=silent > "$_snd/sink.log" 2>&1
pactl set-default-sink silent
