#!/usr/bin/env bash
# Shelf installer: an installed, booted Arch Linux (or CachyOS) -> the full Shelf desktop.
#
#   bash install.sh            (run from the Shelf folder, as your normal user, not root)
#
# What is there stays: the graphics driver, other desktops, the login screen you use, the network setup if NetworkManager already
# runs it. The way back:  shelf-uninstall  (docs/rollback.md 8). Hardware: docs/hardware.md.
#
# Asks for your sudo password once and then runs unattended. Customisation happens afterwards, in the
# Setup Assistant on your first Shelf login. It never partitions, formats or wipes disks. Every file it changes outside
# Shelf's own packages is backed up to /root/shelf-backup/install/<timestamp>/ first (manifest included).
# You can re-run it after a failure: finished steps are cheap no-ops.
#
# Optional environment:
#   SHELF_ASSETS_DIR=/path   Apple asset pack folder (default: ./apple-assets, ../apple-assets, ~/apple-assets)
#   SHELF_KEYD=pc|mac|off    Cmd-key layout for the whole computer: pc = Alt acts as Cmd, mac = Mac keyboard, off = no keyd.
#                            Default: pc, or off when another desktop is installed (the Setup Assistant asks)
#   SHELF_LOGIN=shelf|keep   login screen: shelf = Shelf's (SDDM), also in place of another one. Default: keep the one you have
#   SHELF_SKIP_PLYMOUTH=1    don't set up the boot splash (leaves bootloader and initramfs alone)
#   SHELF_SKIP_CHECK=1       skip the test suite during the package build
#   SHELF_SKIP_FONTS=1       don't download SF fonts from Apple
#   SHELF_SKIP_BROWSER=1     don't install Zen Browser (Flatpak)
#   SHELF_NO_REBOOT=1        don't reboot at the end
set -Eeuo pipefail

TS=$(date +%Y%m%d-%H%M%S)
LOG_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/shelf"
LOG="$LOG_DIR/install-$TS.log"
DEST="$HOME/shelf"
BACKUP="/root/shelf-backup/install/$TS"
STEP="starting"

mkdir -p "$LOG_DIR"
exec > >(tee -a "$LOG") 2>&1

bold=$'\e[1m'; dim=$'\e[2m'; red=$'\e[31m'; yel=$'\e[33m'; grn=$'\e[32m'; off=$'\e[0m'
step() { STEP="$*"; printf '\n%s==> %s%s\n' "$bold" "$*" "$off"; }
info() { printf '    %s\n' "$*"; }
warn() { printf '%s    ! %s%s\n' "$yel" "$*" "$off"; WARNINGS+=("$*"); }
die()  { printf '%s!! %s%s\n' "$red" "$*" "$off"; exit 1; }
WARNINGS=()
trap 'printf "%s!! Install failed during: %s (line %s)%s\n   This computer still starts the way it did: the login screen is switched last.\n   Log: %s\n   Fix the problem and run  bash %s/install.sh  again; finished steps are skipped quickly.\n" "$red" "$STEP" "$LINENO" "$off" "$LOG" "$DEST"' ERR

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

# ---------------------------------------------------------------------------------------------------------------
step "Preflight"
[ "$(id -u)" -ne 0 ] || die "Run this as your normal user (it uses sudo itself), not as root."
# CachyOS has ID=cachyos and ID_LIKE=arch; not every relative of Arch has /etc/arch-release
OS=$( (. /etc/os-release && echo "${ID:-} ${ID_LIKE:-}") 2>/dev/null || true)
[[ " $OS " == *" arch "* || -f /etc/arch-release ]] && command -v pacman >/dev/null || die "This installer is for Arch Linux and CachyOS."
command -v systemctl >/dev/null || die "Shelf needs systemd."
[ "$(uname -m)" = x86_64 ] || die "Shelf is built for x86-64 only so far; this is $(uname -m)."
command -v sudo >/dev/null || die "sudo is missing. As root: pacman -S sudo, then add your user to the wheel group (EDITOR=nano visudo)."
SRC_IN="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[ -f "$SRC_IN/CMakeLists.txt" ] && [ -f "$SRC_IN/packaging/arch/shelf/PKGBUILD" ] || die "Run install.sh from inside the Shelf folder."
info "Shelf source: $SRC_IN"
info "Log: $LOG"
sudo -v || die "sudo failed. Your user needs sudo rights (wheel group)."
# Keep the sudo timestamp fresh for the whole run (the package build takes a while).
( while kill -0 $$ 2>/dev/null; do sudo -n true 2>/dev/null; sleep 50; done ) &
curl -fsS --max-time 15 -o /dev/null https://archlinux.org || die "No internet connection (needed for packages). Connect first, e.g. with iwctl or nmtui."
avail_gb=$(df -Pk "$HOME" | awk 'NR==2 {print int($4/1048576)}')
[ "$avail_gb" -ge 12 ] || warn "Only ${avail_gb} GB free in $HOME; the build needs about 12 GB."
VIRT=$(systemd-detect-virt 2>/dev/null || true); [ -n "$VIRT" ] || VIRT=none
info "Virtualisation: $VIRT"
case "${OS%% *}" in arch|cachyos|"") ;; *) warn "Shelf was never tried on '${OS%% *}', only on Arch and (by a tester) CachyOS." ;; esac
# Asked before anything is installed, and only the first time: Shelf brings Plasma's session file along.
if ! sudo test -f /var/lib/shelf/desktops-before; then
  sudo mkdir -p /var/lib/shelf
  { find /usr/share/wayland-sessions /usr/share/xsessions -name '*.desktop' ! -name 'shelf*.desktop' -printf '%f\n' 2>/dev/null || true; } | sort -u | sudo tee /var/lib/shelf/desktops-before >/dev/null
  pacman -Qq | sudo tee /var/lib/shelf/packages-before >/dev/null
fi
DESKTOPS=$(sudo cat /var/lib/shelf/desktops-before | sed 's/\.desktop$//' | paste -sd ' ')
[ -z "$DESKTOPS" ] || info "Other desktops here: $DESKTOPS. They stay, and the login screen offers them."

# ---------------------------------------------------------------------------------------------------------------
step "System update and base packages"
sudo pacman -Syu --noconfirm
pac_install base-devel git rsync pciutils acl curl \
  networkmanager bluez bluez-utils \
  pipewire pipewire-pulse pipewire-alsa pipewire-jack wireplumber sof-firmware \
  xdg-user-dirs xdg-utils \
  noto-fonts noto-fonts-emoji noto-fonts-cjk inter-font ttf-jetbrains-mono \
  7zip xorg-xcursorgen libheif ffmpeg librsvg python-pillow python-numpy \
  flatpak packagekit archlinux-appstream-data fish fastfetch sddm xorg-server plymouth kvantum breeze breeze-icons \
  ddcutil brightnessctl
# TLP does the same job as power-profiles-daemon, and the two work against each other
POWER=power-profiles-daemon; systemctl is-enabled -q tlp 2>/dev/null && POWER=""
[ -z "$POWER" ] || pac_install "$POWER"
# The way back when Shelf doesn't start. Shelf brings Plasma's session file along, and without plasma-desktop that is a black screen.
# With another desktop here there is a way back already.
[ -n "$DESKTOPS" ] || pac_install plasma-desktop

# ---------------------------------------------------------------------------------------------------------------
step "Stage the Shelf source in $DEST"
if [ "$SRC_IN" != "$DEST" ]; then
  if [ -e "$DEST" ] && [ ! -f "$DEST/.shelf-install-copy" ]; then
    mv "$DEST" "$DEST.bak-$TS"
    warn "An existing $DEST was moved to $DEST.bak-$TS (nothing deleted)."
  fi
  # of the asset pack only what the build puts into the packages (icons, symbols); the rest is imported further down
  rsync -a --delete --include /apple-assets/ --include '/apple-assets/icons/***' --include '/apple-assets/symbols/***' \
        --exclude '/apple-assets/*' --exclude /build/ --exclude '/packaging/arch/*/src/' --exclude '/packaging/arch/*/pkg/' \
        --exclude '*.pkg.tar.zst' "$SRC_IN/" "$DEST/"
  touch "$DEST/.shelf-install-copy"
fi
# Copies via FAT32 USB sticks lose executable bits: restore them from git's index, or by file type without git.
if git -C "$DEST" rev-parse --git-dir >/dev/null 2>&1; then
  git -C "$DEST" config core.fileMode false
  git -C "$DEST" ls-files -s -z | while IFS= read -r -d '' entry; do
    [ "${entry%% *}" = 100755 ] && chmod +x "$DEST/${entry#*$'\t'}" || true
  done
else
  find "$DEST" \( -path "$DEST/build" -o -path "$DEST/packaging/arch/*/src" -o -path "$DEST/packaging/arch/*/pkg" \) -prune -o -type f \( -name '*.sh' -o -name '*.py' \) -exec chmod +x {} +
  chmod +x "$DEST"/session/startshelf "$DEST"/session/shelf-firstrun "$DEST"/tools/shelf-* "$DEST"/tools/gpu/* 2>/dev/null || true
fi

# ---------------------------------------------------------------------------------------------------------------
step "Graphics drivers"
# What is installed and works stays. Only the open part that belongs to it (Mesa's Vulkan driver) is added.
# One line per card: the kernel driver that runs it, a tab, what it is.
GPUS=$(lspci -nnk | awk '/^[0-9a-f]/ { if (h) print d "\t" h; h = ""; d = "-"; if ($0 ~ /\[03[0-9a-f][0-9a-f]\]/) h = $0 }
                         /Kernel driver in use:/ { d = $NF }  END { if (h) print d "\t" h }' || true)
gpu_pkgs=(mesa vulkan-tools mesa-utils)
nvidia_pkgs=$(pacman -Qq | grep -E '^nvidia(-[0-9]+xx)?(-open)?(-lts|-dkms|-utils)*$|^linux.*-nvidia' | paste -sd ' ' || true)
[ -n "$GPUS" ] || info "No graphics card found: Shelf draws with the processor, without glass."
while IFS=$'\t' read -r driver card; do
  [ -n "$card" ] || continue
  info "${card#* }"
  if [ "$driver" = vfio-pci ]; then info "  -> set aside for a virtual machine; left alone"; continue; fi
  [ "$driver" != - ] || warn "No kernel driver runs this card at the moment: ${card#* }"
  case "$card" in
    *'[10de:'*)
      if [ "$driver" = nvidia ] || [ -n "$nvidia_pkgs" ]; then
        info "  -> NVIDIA's own driver (${nvidia_pkgs:-not from a package}) stays as it is"
        if [ "$(sudo cat /sys/module/nvidia_drm/parameters/modeset 2>/dev/null || echo Y)" = N ]; then
          warn "NVIDIA's driver runs without kernel mode setting, so no Wayland desktop can start. To switch it on:  echo 'options nvidia_drm modeset=1 fbdev=1' | sudo tee /etc/modprobe.d/nvidia-kms.conf  and rebuild the boot image"
        fi
      elif [ "$driver" = nouveau ]; then
        info "  -> the open driver nouveau, with Mesa's NVK"
        gpu_pkgs+=(vulkan-nouveau)
      else
        info "  -> no driver works yet: the open one is set up (nouveau, with Mesa's NVK). NVIDIA's own would be nvidia-open"
        info "     (GTX 16 and RTX cards; older ones need nvidia-580xx-dkms or earlier from the AUR). You can change that any time."
        gpu_pkgs+=(vulkan-nouveau linux-firmware-nvidia)
        blocked=$(grep -oE '(nomodeset|nouveau\.modeset=0|modprobe\.blacklist=[^ ]*nouveau[^ ]*)' "${SHELF_CMDLINE_FILE:-/proc/cmdline}" | paste -sd ' ' || true)
        [ -z "$blocked" ] || warn "The kernel options keep every graphics driver from starting: $blocked. Take them out in your boot loader."
      fi ;;
    *'[1002:'*)
      info "  -> AMD: Mesa with RADV"; gpu_pkgs+=(vulkan-radeon); [ "$driver" != - ] || gpu_pkgs+=(linux-firmware-amdgpu) ;;
    *'[8086:'*)
      info "  -> Intel: Mesa with ANV"; gpu_pkgs+=(vulkan-intel intel-media-driver); [ "$driver" != - ] || gpu_pkgs+=(linux-firmware-intel) ;;
    *) info "  -> Mesa" ;;
  esac
done <<<"$GPUS"
case "$VIRT" in
  oracle) gpu_pkgs+=(virtualbox-guest-utils) ;;
  kvm|qemu) gpu_pkgs+=(spice-vdagent qemu-guest-agent) ;;
  vmware) gpu_pkgs+=(open-vm-tools gtkmm3) ;;
esac
pac_install "${gpu_pkgs[@]}"

# ---------------------------------------------------------------------------------------------------------------
step "Build and install the Shelf packages"
# Version marker: skip the (long) build when this exact source is already installed.
if git -C "$DEST" rev-parse --git-dir >/dev/null 2>&1; then
  SRC_ID=$( { git -C "$DEST" rev-parse HEAD; git -C "$DEST" status --porcelain=v1 --untracked-files=no | sha256sum; } | sha256sum | cut -c1-16)
else
  SRC_ID=$(find "$DEST" -path "$DEST/build" -prune -o -path "$DEST/packaging/arch/shelf/src" -prune -o -path "$DEST/packaging/arch/shelf/pkg" -prune \
           -o -type f -printf '%P %T@\n' | sort | sha256sum | cut -c1-16)
fi
BUILT_ID_FILE="$LOG_DIR/built-source-id"
if pacman -Q shelf-desktop >/dev/null 2>&1 && [ "$(cat "$BUILT_ID_FILE" 2>/dev/null)" = "$SRC_ID" ]; then
  info "Shelf $(pacman -Q shelf-desktop | cut -d' ' -f2) from this source is already installed; skipping the build."
else
  info "This compiles the shell, KWin plugins and apps: usually 10 to 30 minutes."
  # Dependencies and the final install go through this script's own sudo (cached once at the start): makepkg's -s/-i
  # call sudo themselves and re-prompt for the password mid-run, which breaks "type it once and walk away".
  mapfile -t deps < <(cd "$DEST/packaging/arch/shelf" && makepkg --printsrcinfo \
    | sed -nE 's/^\s*(make|check)?depends = ([^<>=]+).*/\2/p' | grep -vE '^shelf(kit)?(-|$)' | sort -u)
  pac_install "${deps[@]}"
  PKGOUT=$(mktemp -d "$HOME/.cache/shelf-pkgs.XXXXXX" 2>/dev/null || { mkdir -p "$HOME/.cache"; mktemp -d "$HOME/.cache/shelf-pkgs.XXXXXX"; })
  mk_args=(-f --cleanbuild --noconfirm)
  [ "${SHELF_SKIP_CHECK:-0}" = 1 ] && mk_args+=(--nocheck)
  ( cd "$DEST/packaging/arch/shelf" && PKGDEST="$PKGOUT" PKGEXT=.pkg.tar.zst CARCH=x86_64 makepkg "${mk_args[@]}" )
  mapfile -t pkgs < <(find "$PKGOUT" -name '*.pkg.tar.zst' ! -name '*-debug-*' | sort)
  [ ${#pkgs[@]} -gt 0 ] || die "makepkg produced no packages (see the log)."
  sudo pacman -U --needed --noconfirm "${pkgs[@]}"
  echo "$SRC_ID" > "$BUILT_ID_FILE"
  sudo mkdir -p /var/lib/shelf
  pacman -Q kwin | cut -d' ' -f2 | sudo tee /var/lib/shelf/kwin-built-against >/dev/null
  pacman -Q qt6-base | sed 's/^[^ ]* //; s/-[^-]*$//' | sudo tee /var/lib/shelf/qt-built-against >/dev/null
  # the packages stay in ~/.local/share/shelf/packages, so that a later version can be rolled back (shelf-update --rollback)
  bash "$DEST/tools/shelf-update" --keep "$PKGOUT" || warn "The packages couldn't be kept; shelf-update --rollback won't know this version."
  rm -rf "$PKGOUT"
fi

# ---------------------------------------------------------------------------------------------------------------
step "Apple asset pack (fonts, icons, cursors, wallpapers, sounds)"
ASSETS=""
for d in "${SHELF_ASSETS_DIR:-}" "$SRC_IN/apple-assets" "$SRC_IN/../apple-assets" "$HOME/apple-assets"; do
  [ -n "$d" ] && [ -d "$d" ] && { ASSETS=$(cd "$d" && pwd); break; }
done
if [ -n "$ASSETS" ]; then
  info "Importing $ASSETS"
  if [ "$ASSETS" != "$HOME/apple-assets" ]; then rsync -a "$ASSETS/" "$HOME/apple-assets/"; fi
  shelf-assets import "$HOME/apple-assets" || warn "Asset import reported problems (see the log). Shelf uses placeholders for anything missing."
else
  warn "No asset pack found. Shelf will use FOSS placeholders. Import later: shelf-assets import <folder>"
  [ -d "$HOME/.local/share/shelf/placeholders/wallpapers" ] || python3 /usr/lib/shelf/placeholders.py >/dev/null || warn "The placeholder pictures couldn't be drawn; the first login tries again."
fi
if [ "${SHELF_SKIP_FONTS:-0}" != 1 ]; then
  info "Downloading SF Pro / SF Compact / SF Mono / New York from Apple's developer site"
  shelf-assets fetch-fonts || warn "Font download failed; placeholder fonts (Inter, JetBrains Mono) are used. Retry later: shelf-assets fetch-fonts"
fi
shelf-assets check || true

PACK="${SHELF_ASSETS:-$HOME/.local/share/shelf/apple-assets}"
# The login screen runs as the 'sddm' user and can't read your home folder: give it system-wide copies.
if [ -d "$HOME/.local/share/fonts/shelf" ]; then
  sudo mkdir -p /usr/local/share/fonts/shelf
  sudo rsync -a --delete "$HOME/.local/share/fonts/shelf/" /usr/local/share/fonts/shelf/
  sudo fc-cache -f /usr/local/share/fonts/shelf >/dev/null
  info "SF fonts made available to the login screen"
fi
wall=""
for pat in '*sunset*' 'golden-gate-light*' 'golden-gate*'; do
  wall=$(find "$PACK" -type f -iname "$pat" \( -iname '*.jpg' -o -iname '*.png' \) ! -path '*/raw/*' 2>/dev/null | sort | head -1 || true)
  [ -n "$wall" ] && break
done
[ -n "$wall" ] || wall=$(find "$HOME/.local/share/shelf/placeholders/wallpapers" -type f -iname '*.png' 2>/dev/null | sort | head -1 || true)
if [ -n "$wall" ]; then
  sudo install -Dm644 "$wall" "/usr/share/shelf/login/wallpaper.${wall##*.}"
  printf '[General]\nbackground=/usr/share/shelf/login/wallpaper.%s\n' "${wall##*.}" | sudo tee /usr/share/sddm/themes/shelf/theme.conf.user >/dev/null
  info "Login wallpaper: $(basename "$wall")"
fi
logo=$(find "$PACK" -type f -iname 'apple-logo-white.png' 2>/dev/null | head -1 || true)
if [ -n "$logo" ] && [ -d /usr/share/plymouth/themes/shelf ]; then
  python3 - "$logo" <<'PY' | sudo tee /usr/share/plymouth/themes/shelf/pack-logo.png >/dev/null
import sys, io
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGBA")
h = 96; im = im.resize((max(1, round(im.width * h / im.height)), h), Image.LANCZOS)
buf = io.BytesIO(); im.save(buf, "PNG"); sys.stdout.buffer.write(buf.getvalue())
PY
  info "Boot splash logo installed"
fi

# ---------------------------------------------------------------------------------------------------------------
step "Services"
# Exactly one network manager. Where NetworkManager runs already, whatever else is switched on belongs to that setup (iwd can be
# its Wi-Fi part, systemd-networkd can serve containers) and stays. Otherwise archinstall's default (systemd-networkd + iwd) is
# replaced by it. Wi-Fi networks iwd already knows are imported so the first boot comes back online; nothing is stopped now,
# the switch happens at the reboot.
if systemctl is-enabled -q NetworkManager 2>/dev/null; then
  info "NetworkManager is in use already; the network setup stays as it is"
else
  if sudo test -d /var/lib/iwd; then
  while IFS= read -r -d '' psk; do
    ssid=$(basename "$psk" .psk)
    # iwd hex-encodes names with special characters as =<hex>
    case "$ssid" in =*) ssid=$(python3 -c 'import sys; print(bytes.fromhex(sys.argv[1]).decode())' "${ssid#=}" 2>/dev/null || true) ;; esac
    pass=$(sudo sed -n 's/^Passphrase=//p' "$psk" | head -1)
    [ -n "$ssid" ] && [ -n "$pass" ] || continue
    nmfile="/etc/NetworkManager/system-connections/${ssid//\//_}.nmconnection"
    if ! sudo test -e "$nmfile"; then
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
    fi
  done < <(sudo find /var/lib/iwd -maxdepth 1 -name '*.psk' -print0 2>/dev/null)
fi
  if sudo grep -rqsE '^[[:space:]]*Address=' /etc/systemd/network; then
    warn "systemd-networkd has a fixed address in /etc/systemd/network. NetworkManager takes over with an automatic one: enter yours in Settings > Network."
  fi
  service_on NetworkManager
  if systemctl is-enabled -q NetworkManager 2>/dev/null; then   # never without any
    for svc in systemd-networkd.service systemd-networkd.socket iwd.service dhcpcd.service; do service_off "$svc"; done
  fi
fi
service_on bluetooth
[ -z "$POWER" ] || ! pacman -Q "$POWER" >/dev/null 2>&1 || service_on "$POWER"
case "$VIRT" in
  oracle) sudo systemctl enable vboxservice >/dev/null 2>&1 || true ;;
  vmware) sudo systemctl enable vmtoolsd >/dev/null 2>&1 || true ;;
  kvm|qemu) sudo systemctl enable qemu-guest-agent >/dev/null 2>&1 || true ;;
esac
sudo flatpak remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo || warn "Flathub couldn't be added; the App Store tries again."

# Cmd-key layout. keyd works for the whole computer: in another desktop Alt+Tab would stop working, so beside one it stays off
# until you choose it in the Setup Assistant. Another keyd setup is never pushed aside.
KEYD=${SHELF_KEYD:-pc}
if [ -z "${SHELF_KEYD:-}" ] && sudo test -f /etc/keyd/shelf.conf; then
  if cmp -s /etc/keyd/shelf.conf /usr/share/shelf/keyd/mac-layout.conf; then KEYD=mac; fi   # chosen in the Setup Assistant
elif [ -z "${SHELF_KEYD:-}" ]; then
  if [ -f "$HOME/.local/share/shelf/setup-assistant.done" ]; then KEYD=off   # switched off there
  elif [ -n "$DESKTOPS" ]; then KEYD=off; info "keyd: left off, because it would change the keys in $DESKTOPS too. The Setup Assistant asks."
  elif sudo find /etc/keyd -name '*.conf' 2>/dev/null | grep . >/dev/null; then KEYD=off; info "keyd: you have a setup of your own in /etc/keyd, which stays"; fi
fi
case "$KEYD" in
  pc|mac)
    conf=base.conf; [ "$KEYD" = mac ] && conf=mac-layout.conf
    backup_file /etc/keyd/shelf.conf
    sudo install -Dm644 "/usr/share/shelf/keyd/$conf" /etc/keyd/shelf.conf
    service_on keyd
    info "keyd: $conf (Cmd key semantics)" ;;
  off) [ -z "${SHELF_KEYD:-}" ] || info "keyd: left off" ;;
esac

# ---------------------------------------------------------------------------------------------------------------
step "Your account"
xdg-user-dirs-update
mkdir -p "$HOME/.local/share/shelf"
[ -f "$HOME/.local/share/shelf/setup-assistant.done" ] || touch "$HOME/.local/share/shelf/setup-assistant.pending"

# ---------------------------------------------------------------------------------------------------------------
if [ "${SHELF_SKIP_BROWSER:-0}" != 1 ]; then
  step "Web browser (Zen Browser, Flatpak)"
  flatpak info app.zen_browser.zen >/dev/null 2>&1 || sudo flatpak install -y --noninteractive flathub app.zen_browser.zen \
    || warn "Zen Browser install failed; get it later from the App Store or: flatpak install flathub app.zen_browser.zen"
fi

# ---------------------------------------------------------------------------------------------------------------
add_cmdline() {  # add_cmdline <file> <sed-address> : append "quiet splash" to matching kernel command lines
  local f=$1 addr=$2 tok
  backup_file "$f"; BOOT_FILES+=("$f")
  for tok in quiet splash; do
    sudo sed -i -E "$addr { /(^|[ \"'=])$tok([ \"']|\$)/! s/[\"']?\$/ $tok&/ }" "$f"
  done
  record cmdline "$f"
}
# The hooks in effect: mkinitcpio reads these files one after the other as shell scripts, and a later one can change what an
# earlier one set (CachyOS' 10-chwd-kms.conf takes kms out that way).
hooks_now() { bash -c 'for f in /etc/mkinitcpio.conf /etc/mkinitcpio.conf.d/*.conf; do [ ! -f "$f" ] || . "$f"; done; echo " ${HOOKS[*]} "' 2>/dev/null; }
boot_images() { if command -v limine-mkinitcpio >/dev/null; then sudo limine-mkinitcpio; else sudo mkinitcpio -P; fi; }
boot_options() {   # quiet splash where this computer's boot loader takes its kernel options from
  local done=0 esp l e cfg
  if command -v limine-mkinitcpio >/dev/null; then
    # limine-entry-tool writes limine.conf itself. A first KERNEL_CMDLINE of ours would replace the options it takes from
    # /proc/cmdline, root= included, so only a line that is there is extended
    if [ -f /etc/default/limine ] && grep -qE '^KERNEL_CMDLINE\["?default"?\]' /etc/default/limine; then
      l=$(grep -nE '^KERNEL_CMDLINE\["?default"?\]' /etc/default/limine | tail -1 | cut -d: -f1)
      add_cmdline /etc/default/limine "$l"; done=1
    elif [ -f /etc/kernel/cmdline ]; then add_cmdline /etc/kernel/cmdline '/./'; done=1; fi
    [ $done = 1 ]; return
  fi
  if [ -f /etc/kernel/cmdline ]; then add_cmdline /etc/kernel/cmdline '/./'; done=1; fi
  if command -v sdboot-manage >/dev/null && [ -f /etc/sdboot-manage.conf ]; then   # it writes the entries anew with every kernel
    if grep -qE '^LINUX_OPTIONS=' /etc/sdboot-manage.conf; then add_cmdline /etc/sdboot-manage.conf '/^LINUX_OPTIONS=/'
    else backup_file /etc/sdboot-manage.conf; BOOT_FILES+=(/etc/sdboot-manage.conf); record cmdline /etc/sdboot-manage.conf
      echo 'LINUX_OPTIONS="quiet splash"' | sudo tee -a /etc/sdboot-manage.conf >/dev/null; fi
  fi
  # archinstall mounts the ESP at /boot with fmask/dmask=0077: only root can list or read the loader entries.
  esp=$(sudo bootctl --print-esp-path 2>/dev/null || true)
  while IFS= read -r -d '' e; do
    add_cmdline "$e" '/^options/'; done=1
  done < <(sudo find ${esp:+"$esp/loader/entries"} /boot/loader/entries -maxdepth 1 -name '*.conf' -print0 2>/dev/null | sort -zu)
  if [ -f /etc/default/grub ] && command -v grub-mkconfig >/dev/null; then
    cfg=/boot/grub/grub.cfg; sudo test -f "$cfg" || cfg=$(sudo find /boot /efi -name grub.cfg 2>/dev/null | head -1)
    if [ -n "$cfg" ]; then
      add_cmdline /etc/default/grub '/^GRUB_CMDLINE_LINUX_DEFAULT=/'
      backup_file "$cfg"; BOOT_FILES+=("$cfg")
      sudo grub-mkconfig -o "$cfg" >/dev/null 2>&1 || return 2
      done=1
    fi
  fi
  for l in /boot/limine.conf /boot/limine/limine.conf /boot/EFI/limine/limine.conf /efi/limine.conf; do
    if sudo test -f "$l"; then add_cmdline "$l" '/^[[:space:]]*(kernel_)?cmdline:/'; done=1; fi
  done
  if sudo test -f /boot/refind_linux.conf; then add_cmdline /boot/refind_linux.conf '/^"Boot (using|with) (default|standard) options"/'; done=1; fi
  [ $done = 1 ]
}
boot_undo() {   # everything this step changed, back to what it was when the step began
  local f
  for f in "${BOOT_FILES[@]}"; do sudo cp -a "$BACKUP$f" "$f"; done
  [ -z "$OLD_THEME" ] || sudo plymouth-set-default-theme "$OLD_THEME" || true
  boot_images || die "The boot images couldn't be rebuilt (see above). Don't restart before this works:  sudo $(command -v limine-mkinitcpio >/dev/null && echo limine-mkinitcpio || echo mkinitcpio -P)"
}
splash_blocked() {   # why the boot files are better left alone
  local free
  if ! command -v limine-mkinitcpio >/dev/null; then
    # mkinitcpio can be installed without making the images that are started (dracut, booster)
    command -v mkinitcpio >/dev/null && sudo find /etc/mkinitcpio.d -name '*.preset' 2>/dev/null | grep . >/dev/null || { echo "this computer's boot images aren't made by mkinitcpio"; return; }
    # Limine refuses to start files that don't match the checksum in limine.conf
    ! sudo grep -qsE '^[[:space:]]*(module_path|kernel_path|path):.*#[0-9a-fA-F]{64,}' /boot/limine.conf /boot/limine/limine.conf /boot/EFI/limine/limine.conf /efi/limine.conf ||
      { echo "limine.conf has checksums of the boot images"; return; }
  fi
  free=$(sudo df -Pm /boot 2>/dev/null | awk 'NR==2 {print $4}')
  [ "${free:-999}" -ge 64 ] || echo "only $free MB are free in /boot"
}
if [ "${SHELF_SKIP_PLYMOUTH:-0}" != 1 ] && [ "$VIRT" != wsl ]; then
  step "Boot splash (Plymouth)"
  why=$(splash_blocked)
  if [ -n "$why" ]; then
    warn "No boot splash: $why. Nothing about the start of this computer was changed."
  else
    BOOT_FILES=(); hooks_file=""
    OLD_THEME=$(plymouth-set-default-theme 2>/dev/null || true)
    [ "$OLD_THEME" = shelf ] || [ -z "$OLD_THEME" ] || record plymouth-theme "$OLD_THEME"
    if [[ "$(hooks_now)" != *" plymouth "* ]]; then
      for f in /etc/mkinitcpio.conf /etc/mkinitcpio.conf.d/*.conf; do
        if [ -f "$f" ] && grep -qE '^HOOKS=.*\b(systemd|udev)\b' "$f"; then hooks_file=$f; fi
      done
      if [ -n "$hooks_file" ]; then
        backup_file "$hooks_file"; BOOT_FILES+=("$hooks_file")
        # plymouth goes right after udev/systemd, which also keeps it before encrypt/sd-encrypt (password prompt).
        sudo sed -i -E '/^HOOKS=/ s/\b(systemd|udev)\b/\1 plymouth/' "$hooks_file"
        record hook "$hooks_file"
      fi
    fi
    if [[ "$(hooks_now)" == *" plymouth "* ]]; then
      sudo plymouth-set-default-theme shelf || true
      opts=0
      # the options this computer was started with: nothing to add on CachyOS
      if ! grep -qw quiet "${SHELF_CMDLINE_FILE:-/proc/cmdline}" || ! grep -qw splash "${SHELF_CMDLINE_FILE:-/proc/cmdline}"; then boot_options || opts=$?; fi
      [ $opts != 1 ] || warn "Bootloader not recognised: add 'quiet splash' to your kernel command line for the boot splash."
      if [ $opts = 2 ]; then
        warn "The boot loader's menu couldn't be made with the splash; everything about the start is back as it was."
        boot_undo
      elif ! boot_images; then
        if [ ${#BOOT_FILES[@]} -gt 0 ] || [ "$OLD_THEME" != shelf ]; then
          warn "mkinitcpio failed with the plymouth hook; restoring the previous initramfs configuration."
          boot_undo
        else   # an earlier run had set it all up
          die "mkinitcpio failed (see above). Don't restart before this works:  sudo mkinitcpio -P"
        fi
      fi
    else
      [ -z "$hooks_file" ] || sudo cp -a "$BACKUP$hooks_file" "$hooks_file"
      warn "Could not place the plymouth hook in mkinitcpio HOOKS; boot splash skipped."
    fi
  fi
fi

# ---------------------------------------------------------------------------------------------------------------
# Last, so that whatever failed above leaves the login screen you had.
step "Login screen"
DM=$(basename "$(readlink /etc/systemd/system/display-manager.service 2>/dev/null || true)" .service)
if [ -n "$DM" ] && [ "$DM" != sddm ] && [ "${SHELF_LOGIN:-keep}" != shelf ]; then
  info "Your login screen ($DM) stays. Choose \"Shelf\" in its list of sessions."
  info "Shelf's own login screen instead:  SHELF_LOGIN=shelf bash $DEST/install.sh"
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

# ---------------------------------------------------------------------------------------------------------------
step "Done"
printf '%s' "$grn"
cat <<EOF
    Shelf is installed.
      - First login: choose your account and the session "Shelf" on the login screen. The Setup Assistant walks you through
        appearance, accent colour, wallpaper, Dock, keyboard and your account picture.
      - Keep it updated with:  shelf-update   (system update + rebuilds Shelf's KWin plugins when KWin changes)
      - Something wrong?       shelf-update --rollback   (the version before), and docs/rollback.md
      - Undo everything:       shelf-uninstall    (shows what it would do; docs/rollback.md 8; backups in $BACKUP)
      - Log:                   $LOG
EOF
printf '%s' "$off"
if [ ${#WARNINGS[@]} -gt 0 ]; then
  printf '%s    Warnings:%s\n' "$yel" "$off"; for w in "${WARNINGS[@]}"; do printf '%s      - %s%s\n' "$yel" "$w" "$off"; done
fi
if [ "${SHELF_NO_REBOOT:-0}" != 1 ] && [ "$VIRT" != wsl ]; then
  printf '\n    Rebooting in 15 seconds (Ctrl+C to stay here)...\n'
  sleep 15 && sudo systemctl reboot
fi
