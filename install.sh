#!/usr/bin/env bash
# Shelf installer: an installed, booted Arch Linux -> the full Shelf desktop.
#
#   bash install.sh            (run from the Shelf folder, as your normal user, not root)
#
# Asks for your sudo password once and then runs unattended. Customisation happens afterwards, in the
# Setup Assistant on your first Shelf login. It never partitions, formats or wipes disks. Every file it changes outside
# Shelf's own packages is backed up to /root/shelf-backup/install/<timestamp>/ first (manifest included).
# You can re-run it after a failure: finished steps are cheap no-ops.
#
# Optional environment:
#   SHELF_ASSETS_DIR=/path   Apple asset pack folder (default: ./apple-assets, ../apple-assets, ~/apple-assets)
#   SHELF_KEYD=pc|mac|off    Cmd-key layout: pc = Alt acts as Cmd (default), mac = Mac keyboard, off = no keyd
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
trap 'printf "%s!! Install failed during: %s (line %s)%s\n   Log: %s\n   Fix the problem and run  bash %s/install.sh  again; finished steps are skipped quickly.\n" "$red" "$STEP" "$LINENO" "$off" "$LOG" "$DEST"' ERR

# Root-side file backup: backup_file <path>. Copies once per run and records it in the manifest.
backup_file() {
  local f=$1
  sudo test -e "$f" || return 0   # sudo: archinstall's ESP (/boot, dmask=0077) is unreadable for the user
  sudo test -e "$BACKUP$f" && return 0
  sudo mkdir -p "$BACKUP$(dirname "$f")"
  sudo cp -a "$f" "$BACKUP$f"
  printf '%s\t%s\n' "$f" "$BACKUP$f" | sudo tee -a "$BACKUP/manifest" >/dev/null
}

# pacman wrapper: installs only packages that exist in the sync DBs, so one renamed package can't sink the run.
pac_install() {
  local want=() p
  for p in "$@"; do
    if pacman -Si "$p" >/dev/null 2>&1 || pacman -Sg "$p" >/dev/null 2>&1; then want+=("$p"); else warn "package '$p' not in the repos; skipped"; fi
  done
  [ ${#want[@]} -eq 0 ] || sudo pacman -S --needed --noconfirm "${want[@]}"
}

# ---------------------------------------------------------------------------------------------------------------
step "Preflight"
[ "$(id -u)" -ne 0 ] || die "Run this as your normal user (it uses sudo itself), not as root."
[ -f /etc/arch-release ] || die "This installer is for Arch Linux."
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

# ---------------------------------------------------------------------------------------------------------------
step "System update and base packages"
sudo pacman -Syu --noconfirm
pac_install base-devel git rsync pciutils acl curl \
  networkmanager bluez bluez-utils \
  pipewire pipewire-pulse pipewire-alsa pipewire-jack wireplumber sof-firmware \
  power-profiles-daemon xdg-user-dirs xdg-utils \
  noto-fonts noto-fonts-emoji noto-fonts-cjk inter-font ttf-jetbrains-mono \
  7zip xorg-xcursorgen libheif ffmpeg librsvg python-pillow python-numpy \
  flatpak packagekit archlinux-appstream-data fish fastfetch sddm xorg-server plymouth kvantum breeze breeze-icons \
  ddcutil brightnessctl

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
  find "$DEST" -path "$DEST/build" -prune -o -type f \( -name '*.sh' -o -name '*.py' \) -exec chmod +x {} +
  chmod +x "$DEST"/session/startshelf "$DEST"/session/shelf-firstrun "$DEST"/tools/shelf-* "$DEST"/tools/gpu/* 2>/dev/null || true
fi

# ---------------------------------------------------------------------------------------------------------------
step "Graphics drivers"
GPUS=$(lspci -nn | grep -Ei 'vga|3d|display' || true)
printf '%s\n' "$GPUS" | sed 's/^/    /'
gpu_pkgs=(mesa vulkan-tools mesa-utils)
if grep -qi '\[10de:' <<<"$GPUS"; then
  info "NVIDIA: nouveau + NVK (open-source; GSP firmware)"
  fw=linux-firmware-nvidia; pacman -Si "$fw" >/dev/null 2>&1 || fw=linux-firmware
  gpu_pkgs+=(vulkan-nouveau "$fw")
  if pacman -Qq nvidia nvidia-open nvidia-dkms nvidia-open-dkms nvidia-utils 2>/dev/null | grep -q .; then
    info "Proprietary NVIDIA driver found: switching it out (backed up, reversible: docs/rollback.md)"
    sudo bash "$DEST/tools/gpu/shelf-gpu-switch" --apply
  fi
fi
grep -qi '\[1002:' <<<"$GPUS" && { info "AMD: Mesa + RADV"; gpu_pkgs+=(vulkan-radeon libva-mesa-driver); }
grep -qi '\[8086:' <<<"$GPUS" && { info "Intel: Mesa + ANV"; gpu_pkgs+=(vulkan-intel intel-media-driver); }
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
  ( cd "$DEST/packaging/arch/shelf" && PKGDEST="$PKGOUT" makepkg "${mk_args[@]}" )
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
# Exactly one network manager: archinstall's default (systemd-networkd + iwd) is replaced by NetworkManager.
# Wi-Fi networks iwd already knows are imported so the first boot comes back online; nothing is stopped now,
# the switch happens at the reboot.
if systemctl is-enabled -q iwd 2>/dev/null || sudo test -d /var/lib/iwd; then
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
      info "Wi-Fi network '$ssid' carried over to NetworkManager"
    fi
  done < <(sudo find /var/lib/iwd -maxdepth 1 -name '*.psk' -print0 2>/dev/null)
fi
for svc in systemd-networkd.service systemd-networkd.socket iwd.service dhcpcd.service; do
  systemctl is-enabled -q "$svc" 2>/dev/null && { sudo systemctl disable "$svc" >/dev/null 2>&1 || true; info "disabled $svc (NetworkManager takes over after reboot)"; }
done
for dm in gdm lightdm lxdm ly greetd; do
  systemctl is-enabled -q "$dm" 2>/dev/null && { sudo systemctl disable "$dm" >/dev/null 2>&1 || true; info "disabled display manager $dm"; }
done
sudo systemctl enable NetworkManager bluetooth power-profiles-daemon >/dev/null
sudo systemctl enable --force sddm >/dev/null
sudo systemctl set-default graphical.target >/dev/null
case "$VIRT" in
  oracle) sudo systemctl enable vboxservice >/dev/null 2>&1 || true ;;
  vmware) sudo systemctl enable vmtoolsd >/dev/null 2>&1 || true ;;
  kvm|qemu) sudo systemctl enable qemu-guest-agent >/dev/null 2>&1 || true ;;
esac
sudo flatpak remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo

# Cmd-key layout (keyd is system-wide). The Setup Assistant can switch it later.
case "${SHELF_KEYD:-pc}" in
  pc|mac)
    conf=base.conf; [ "${SHELF_KEYD:-pc}" = mac ] && conf=mac-layout.conf
    backup_file /etc/keyd/shelf.conf
    sudo install -Dm644 "/usr/share/shelf/keyd/$conf" /etc/keyd/shelf.conf
    sudo systemctl enable keyd >/dev/null
    info "keyd: $conf (Cmd key semantics)" ;;
  off) info "keyd: left off" ;;
esac

# ---------------------------------------------------------------------------------------------------------------
step "Login screen and your account"
# SDDM starts on the Shelf session for this user the first time (it then remembers the last choice).
backup_file /var/lib/sddm/state.conf
sudo mkdir -p /var/lib/sddm
printf '[Last]\nSession=/usr/share/wayland-sessions/shelf.desktop\nUser=%s\n' "$USER" | sudo tee /var/lib/sddm/state.conf >/dev/null
sudo chown sddm:sddm /var/lib/sddm/state.conf 2>/dev/null || true
# Let the login screen read ~/.face.icon (your account picture, set in the Setup Assistant).
setfacl -m u:sddm:x "$HOME" 2>/dev/null || warn "Could not grant the login screen access to your account picture (setfacl)."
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
add_cmdline() {  # add_cmdline <file> <sed-address-regex> : append "quiet splash" to matching kernel command lines
  local f=$1 addr=$2 tok
  backup_file "$f"
  for tok in quiet splash; do
    sudo sed -i -E "/$addr/ { /(^|[ \"'=])$tok([ \"']|\$)/! s/[\"']?\$/ $tok&/ }" "$f"
  done
}
if [ "${SHELF_SKIP_PLYMOUTH:-0}" != 1 ] && [ "$VIRT" != wsl ] && command -v mkinitcpio >/dev/null; then
  step "Boot splash (Plymouth)"
  # The HOOKS line in effect is the last one across mkinitcpio.conf and its drop-ins.
  hooks_file=""
  for f in /etc/mkinitcpio.conf /etc/mkinitcpio.conf.d/*.conf; do [ -f "$f" ] && grep -qE '^HOOKS=' "$f" && hooks_file=$f; done
  if [ -n "$hooks_file" ] && ! grep -qE '^HOOKS=.*\bplymouth\b' "$hooks_file"; then
    backup_file "$hooks_file"
    # plymouth goes right after udev/systemd, which also keeps it before encrypt/sd-encrypt (password prompt).
    sudo sed -i -E '/^HOOKS=/ s/\b(systemd|udev)\b/\1 plymouth/' "$hooks_file"
  fi
  if grep -qE '^HOOKS=.*\bplymouth\b' "${hooks_file:-/dev/null}"; then
    sudo plymouth-set-default-theme shelf
    cmdline_done=0
    if [ -f /etc/kernel/cmdline ]; then add_cmdline /etc/kernel/cmdline '.'; cmdline_done=1; fi
    # archinstall mounts the ESP at /boot with fmask/dmask=0077: only root can list or read the loader entries.
    esp=$(sudo bootctl --print-esp-path 2>/dev/null || true)
    while IFS= read -r -d '' e; do
      add_cmdline "$e" '^options'; cmdline_done=1
    done < <(sudo find ${esp:+"$esp/loader/entries"} /boot/loader/entries -maxdepth 1 -name '*.conf' -print0 2>/dev/null | sort -zu)
    if [ -f /etc/default/grub ] && command -v grub-mkconfig >/dev/null; then
      add_cmdline /etc/default/grub '^GRUB_CMDLINE_LINUX_DEFAULT='
      cfg=/boot/grub/grub.cfg; sudo test -f "$cfg" || cfg=$(sudo find /boot /efi -name grub.cfg 2>/dev/null | head -1)
      [ -n "$cfg" ] && { backup_file "$cfg"; sudo grub-mkconfig -o "$cfg" >/dev/null 2>&1; cmdline_done=1; }
    fi
    for l in /boot/limine.conf /boot/limine/limine.conf /boot/EFI/limine/limine.conf /efi/limine.conf; do
      sudo test -f "$l" && { add_cmdline "$l" '^[[:space:]]*(kernel_)?cmdline:'; cmdline_done=1; }
    done
    [ $cmdline_done = 1 ] || warn "Bootloader not recognised: add 'quiet splash' to your kernel command line for the boot splash."
    if ! sudo mkinitcpio -P; then
      if sudo test -e "$BACKUP$hooks_file"; then   # (not there: an earlier run had added the hook)
        warn "mkinitcpio failed with the plymouth hook; restoring the previous initramfs configuration."
        sudo cp -a "$BACKUP$hooks_file" "$hooks_file"
        sudo mkinitcpio -P
      else
        die "mkinitcpio failed (see above). Don't restart before this works:  sudo mkinitcpio -P"
      fi
    fi
  else
    warn "Could not place the plymouth hook in mkinitcpio HOOKS; boot splash skipped."
  fi
fi

# ---------------------------------------------------------------------------------------------------------------
step "Done"
printf '%s' "$grn"
cat <<EOF
    Shelf is installed.
      - First login: pick your account on the Shelf login screen. The Setup Assistant walks you through
        appearance, accent colour, wallpaper, Dock, keyboard and your account picture.
      - Keep it updated with:  shelf-update   (system update + rebuilds Shelf's KWin plugins when KWin changes)
      - Something wrong?       shelf-update --rollback   (the version before), and docs/rollback.md
      - Undo everything:       docs/rollback.md   (backups in $BACKUP)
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
