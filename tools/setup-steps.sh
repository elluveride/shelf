# shellcheck shell=bash
# What install.sh and shelf-setup both do to a computer: services, keyboard, login screen, the account. Sourced, never run.
# The caller sets BACKUP (a new folder below /root/shelf-backup/install) and has info() and warn(). What is changed is noted there for
# shelf-uninstall. Nothing takes effect under the running system: it all counts from the next start.

# Root-side notes for shelf-uninstall: record <what> <value>, one line each in $BACKUP/state.
record() {
  sudo mkdir -p "$BACKUP"
  printf '%s\t%s\n' "$1" "$2" | sudo tee -a "$BACKUP/state" >/dev/null
}
# Root-side file backup: backup_file <path>. Copies once per run and records it in the manifest.
backup_file() {
  local f=$1
  # sudo: archinstall's ESP (/boot, dmask=0077) is unreadable for the user
  sudo test -e "$f" || { sudo grep -qsxF "created"$'\t'"$f" "$BACKUP/state" || record created "$f"; return 0; }
  sudo test -e "$BACKUP$f" && return 0
  sudo mkdir -p "$BACKUP$(dirname "$f")"
  sudo cp -a "$f" "$BACKUP$f"
  printf '%s\t%s\n' "$f" "$BACKUP$f" | sudo tee -a "$BACKUP/manifest" >/dev/null
}

# pacman wrapper. Leaves out what is there already, also under another name (mesa-git for mesa, tuned-ppd for power-profiles-daemon),
# what the repositories don't have, and what can't be installed beside something you have (jack2, pulseaudio): one of these would
# otherwise sink the whole run.
pac_install() {
  local missing want=() p c about
  mapfile -t missing < <(pacman -T "$@" || true)
  for p in "${missing[@]}"; do
    if about=$(LC_ALL=C pacman -Si "$p" 2>/dev/null); then
      for c in $(sed -n '/^Conflicts With *:/ { s/^[^:]*: *//; s/^None$//; p; q }' <<<"$about"); do
        if pacman -T "$c" >/dev/null 2>&1; then warn "'$p' is left out: it can't be installed beside '$c', which you have"; continue 2; fi
      done
    elif ! pacman -Sg "$p" >/dev/null 2>&1; then
      warn "package '$p' not in the repos; skipped"; continue
    fi
    want+=("$p")
  done
  [ ${#want[@]} -eq 0 ] || sudo pacman -S --needed --noconfirm "${want[@]}"
}
service_on() {   # enable a unit; what was off before is noted, and a unit that can't be enabled doesn't end the run
  local u
  for u in "$@"; do
    systemctl is-enabled -q "$u" 2>/dev/null && continue
    if sudo systemctl enable "$u" >/dev/null 2>&1; then record enabled "$u"; else warn "$u couldn't be switched on"; fi
  done
}
service_off() { systemctl is-enabled -q "$1" 2>/dev/null || return 0; sudo systemctl disable "$1" >/dev/null 2>&1 || true; record disabled "$1"; info "switched off $1 (from the next start)"; }

# Sound, network, power and what Shelf's own parts call, beside the packages' dependencies
RUNTIME_PKGS=(networkmanager bluez bluez-utils pipewire pipewire-pulse pipewire-alsa pipewire-jack wireplumber sof-firmware
  xdg-user-dirs xdg-utils noto-fonts noto-fonts-emoji noto-fonts-cjk inter-font ttf-jetbrains-mono 7zip libheif ffmpeg librsvg
  flatpak packagekit archlinux-appstream-data fish fastfetch sddm xorg-server kvantum breeze breeze-icons ddcutil brightnessctl)

# The session files of other desktops. Shelf's packages bring Plasma's along: without plasma-desktop there is no desktop behind it.
other_desktops() {
  local not='^$'
  if pacman -Qq shelf-session >/dev/null 2>&1 && ! pacman -Qq plasma-desktop >/dev/null 2>&1; then not='^plasma'; fi
  { find /usr/share/wayland-sessions /usr/share/xsessions -name '*.desktop' ! -name 'shelf*.desktop' -printf '%f\n' 2>/dev/null || true; } | { grep -v "$not" || true; } | sort -u
}
# The desktops that were here before Shelf, in DESKTOPS. Asked only the first time.
desktops_before() {
  if ! sudo test -f /var/lib/shelf/desktops-before; then
    sudo mkdir -p /var/lib/shelf
    other_desktops | sudo tee /var/lib/shelf/desktops-before >/dev/null
    pacman -Qq shelf-session >/dev/null 2>&1 || pacman -Qq | sudo tee /var/lib/shelf/packages-before >/dev/null
  fi
  DESKTOPS=$(sudo cat /var/lib/shelf/desktops-before | sed 's/\.desktop$//' | paste -sd ' ')
}

# TLP does the same job as power-profiles-daemon, and the two work against each other
power_package() { POWER=power-profiles-daemon; ! systemctl is-enabled -q tlp 2>/dev/null || POWER=""; }

# The login screen's pictures and fonts
login_look() {
  local wall pat
  PACK="${SHELF_ASSETS:-$HOME/.local/share/shelf/apple-assets}"
  # The login screen runs as the 'sddm' user and can't read your home folder: give it system-wide copies.
  if [ -d "$HOME/.local/share/fonts/shelf" ]; then
    sudo rm -rf /usr/local/share/fonts/shelf; sudo mkdir -p /usr/local/share/fonts/shelf
    sudo cp -rL --no-preserve=mode,ownership "$HOME/.local/share/fonts/shelf/." /usr/local/share/fonts/shelf/
    sudo fc-cache -f /usr/local/share/fonts/shelf >/dev/null
    info "SF fonts made available to the login screen"
  fi
  wall=""
  for pat in '*sunset*' 'golden-gate-light*' 'golden-gate*'; do
    wall=$(find "$PACK" -type f -iname "$pat" \( -iname '*.jpg' -o -iname '*.png' \) ! -path '*/raw/*' 2>/dev/null | sort | head -1 || true)
    [ -n "$wall" ] && break
  done
  [ -n "$wall" ] || ! [ -f /usr/share/shelf/own/wallpapers/tide-dark.jpg ] || wall=/usr/share/shelf/own/wallpapers/tide-dark.jpg   # what the desktop shows then, too
  [ -n "$wall" ] || wall=$(find "$HOME/.local/share/shelf/placeholders/wallpapers" -type f -iname '*.png' 2>/dev/null | sort | head -1 || true)
  if [ -n "$wall" ]; then
    sudo install -Dm644 "$wall" "/usr/share/shelf/login/wallpaper.${wall##*.}"
    printf '[General]\nbackground=/usr/share/shelf/login/wallpaper.%s\n' "${wall##*.}" | sudo tee /usr/share/sddm/themes/shelf/theme.conf.user >/dev/null
    info "Login wallpaper: $(basename "$wall")"
  fi
}

# Wi-Fi networks iwd knows, for NetworkManager
carry_over_wifi() {
  local psk ssid pass nmfile
  sudo test -d /var/lib/iwd || return 0
  while IFS= read -r -d '' psk; do
    ssid=$(basename "$psk" .psk)
    # iwd hex-encodes names with special characters as =<hex>
    case "$ssid" in =*) ssid=$(python3 -c 'import sys; print(bytes.fromhex(sys.argv[1]).decode())' "${ssid#=}" 2>/dev/null || true) ;; esac
    pass=$(sudo sed -n 's/^Passphrase=//p' "$psk" | head -1)
    [ -n "$ssid" ] && [ -n "$pass" ] || continue
    nmfile="/etc/NetworkManager/system-connections/${ssid//\//_}.nmconnection"
    sudo test ! -e "$nmfile" || continue
    sudo mkdir -p /etc/NetworkManager/system-connections
    sudo tee "$nmfile" >/dev/null <<EOF
[connection]
id=$ssid
type=wifi
autoconnect=true

[wifi]
mode=infrastructure
ssid=$ssid

[wifi-security]
key-mgmt=wpa-psk
psk=$pass

[ipv4]
method=auto

[ipv6]
method=auto
EOF
    sudo chmod 600 "$nmfile"
    record created "$nmfile"
    info "Wi-Fi network '$ssid' carried over to NetworkManager"
  done < <(sudo find /var/lib/iwd -maxdepth 1 -name '*.psk' -print0 2>/dev/null)
}

# Exactly one network manager. Where NetworkManager runs already, whatever else is switched on belongs to that setup (iwd can be
# its Wi-Fi part, systemd-networkd can serve containers) and stays. Otherwise archinstall's default (systemd-networkd + iwd) is
# replaced by it. Wi-Fi networks iwd already knows are imported so the first boot comes back online; nothing is stopped now,
# the switch happens at the reboot.
setup_network() {
  local svc
  if systemctl is-enabled -q NetworkManager 2>/dev/null; then
    info "NetworkManager is in use already; the network setup stays as it is"
  else
    carry_over_wifi
    if sudo grep -rqsE '^[[:space:]]*Address=' /etc/systemd/network; then
      warn "systemd-networkd has a fixed address in /etc/systemd/network. NetworkManager takes over with an automatic one: enter yours in Settings > Network."
    fi
    service_on NetworkManager
    if systemctl is-enabled -q NetworkManager 2>/dev/null; then   # never without any
      for svc in systemd-networkd.service systemd-networkd.socket iwd.service dhcpcd.service; do service_off "$svc"; done
    fi
  fi
}

setup_services() {
  setup_network
  service_on bluetooth
  [ -z "$POWER" ] || ! pacman -Q "$POWER" >/dev/null 2>&1 || service_on "$POWER"
}

# Cmd-key layout. keyd works for the whole computer: in another desktop Alt+Tab would stop working, so beside one it stays off
# until you choose it in the Setup Assistant. Another keyd setup is never pushed aside.
keyd_choice() {   # -> KEYD, KEYD_WHY
  KEYD_WHY=""
  KEYD=${SHELF_KEYD:-pc}
  if [ -z "${SHELF_KEYD:-}" ] && sudo test -f /etc/keyd/shelf.conf; then
    if cmp -s /etc/keyd/shelf.conf /usr/share/shelf/keyd/mac-layout.conf; then KEYD=mac; fi   # chosen in the Setup Assistant
  elif [ -z "${SHELF_KEYD:-}" ]; then
    if [ -f "$HOME/.local/share/shelf/setup-assistant.done" ]; then KEYD=off   # switched off there
    elif [ -n "$DESKTOPS" ]; then KEYD=off; KEYD_WHY="left off, because it would change the keys in $DESKTOPS too. The Setup Assistant asks."
    elif sudo find /etc/keyd -name '*.conf' 2>/dev/null | grep . >/dev/null; then KEYD=off; KEYD_WHY="you have a setup of your own in /etc/keyd, which stays"; fi
  fi
}
setup_keyboard() {
  local conf
  keyd_choice
  [ -z "$KEYD_WHY" ] || info "keyd: $KEYD_WHY"
  case "$KEYD" in
    pc|mac)
      conf=base.conf; [ "$KEYD" = mac ] && conf=mac-layout.conf
      backup_file /etc/keyd/shelf.conf
      sudo install -Dm644 "/usr/share/shelf/keyd/$conf" /etc/keyd/shelf.conf
      service_on keyd
      info "keyd: $conf (Cmd key semantics)" ;;
    off) [ -z "${SHELF_KEYD:-}" ] || info "keyd: left off" ;;
  esac
}

setup_account() {
  xdg-user-dirs-update
  mkdir -p "$HOME/.local/share/shelf"
  [ -f "$HOME/.local/share/shelf/setup-assistant.done" ] || touch "$HOME/.local/share/shelf/setup-assistant.pending"
}

# Shelf needs plasma-workspace, and that puts "Plasma" into the login screen's list: a black screen where plasma-desktop isn't installed.
# This copy of the entry is looked at first, and says which program has to be there. It shows up again by itself with plasma-desktop.
hide_empty_plasma() {
  local entry=/usr/share/wayland-sessions/plasma.desktop mine=/usr/local/share/wayland-sessions/plasma.desktop
  if [ ! -f "$entry" ] || [ -e "$mine" ] || pacman -Qq plasma-desktop >/dev/null 2>&1; then return 0; fi
  sudo mkdir -p "${mine%/*}"
  sed -e '/^TryExec=/d' -e '/^\[Desktop Entry\]/a TryExec=/usr/bin/kaccess' "$entry" | sudo tee "$mine" >/dev/null
  info "\"Plasma\" is left out of the login screen's list until plasma-desktop is installed"
}

# Last, so that whatever failed before leaves the login screen you had. LOGIN_AGAIN: the command to run again
setup_login_screen() {
  hide_empty_plasma
  local other target DM
  DM=$(basename "$(readlink /etc/systemd/system/display-manager.service 2>/dev/null || true)" .service)
  if [ -n "$DM" ] && [ "$DM" != sddm ] && [ "${SHELF_LOGIN:-keep}" != shelf ]; then
    info "Your login screen ($DM) stays. Choose \"Shelf\" in its list of sessions."
    info "Shelf's own login screen instead:  SHELF_LOGIN=shelf $LOGIN_AGAIN"
  else
    # SDDM starts on the Shelf session for this user the first time (it then remembers the last choice).
    backup_file /var/lib/sddm/state.conf
    sudo mkdir -p /var/lib/sddm
    printf '[Last]\nSession=/usr/share/wayland-sessions/shelf.desktop\nUser=%s\n' "$USER" | sudo tee /var/lib/sddm/state.conf >/dev/null
    sudo chown sddm:sddm /var/lib/sddm/state.conf 2>/dev/null || true
    # Let the login screen read ~/.face.icon (your account picture, set in the Setup Assistant).
    if setfacl -m u:sddm:x "$HOME" 2>/dev/null; then record acl "$HOME"; else warn "Could not grant the login screen access to your account picture (setfacl)."; fi
    other=$(sudo grep -hsE '^[[:space:]]*Current=.' /etc/sddm.conf /etc/sddm.conf.d/*.conf | tail -1 | cut -d= -f2 || true)
    [ -z "$other" ] || [ "$other" = shelf ] || info "SDDM keeps the theme you chose ($other). Shelf's: set Current=shelf in /etc/sddm.conf.d (docs/rollback.md 7 has the opposite)."
    if [ "$DM" != sddm ]; then
      record display-manager "${DM:-none}"
      [ -z "$DM" ] || info "$DM is switched off; shelf-uninstall brings it back"
      sudo systemctl enable --force sddm >/dev/null || { [ -z "$DM" ] || sudo systemctl enable --force "$DM" >/dev/null 2>&1 || true; die "SDDM couldn't be switched on; the login screen stays as it was."; }
    fi
  fi
  target=$(systemctl get-default 2>/dev/null || true)
  if [ "$target" != graphical.target ]; then record default-target "${target:-multi-user.target}"; sudo systemctl set-default graphical.target >/dev/null; fi
}
