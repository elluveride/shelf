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
#   SHELF_SKIP_FONTS=1       don't download Apple's fonts (the free version never does: tools/apple_fonts.py isn't in it)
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
# shellcheck source=tools/setup-steps.sh
. "$SRC_IN/tools/setup-steps.sh"   # services, keyboard, login screen: what shelf-setup does, too
LOGIN_AGAIN="bash $DEST/install.sh"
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
desktops_before   # asked before anything is installed
[ -z "$DESKTOPS" ] || info "Other desktops here: $DESKTOPS. They stay, and the login screen offers them."

# ---------------------------------------------------------------------------------------------------------------
step "System update and base packages"
sudo pacman -Syu --noconfirm
pac_install base-devel git rsync pciutils acl curl xorg-xcursorgen python-pillow python-numpy plymouth "${RUNTIME_PKGS[@]}"
power_package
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
  info "Shelf's own icons, wallpapers and sounds are used (no asset pack beside this folder)"
  [ -d "$HOME/.local/share/shelf/placeholders/wallpapers" ] || python3 /usr/lib/shelf/placeholders.py >/dev/null || warn "The placeholder pictures couldn't be drawn; the first login tries again."
fi
if [ "${SHELF_SKIP_FONTS:-0}" != 1 ] && [ -f "$SRC_IN/tools/apple_fonts.py" ]; then
  info "Downloading SF Pro / SF Compact / SF Mono / New York from Apple's developer site"
  shelf-assets fetch-fonts || warn "Font download failed; placeholder fonts (Inter, JetBrains Mono) are used. Retry later: shelf-assets fetch-fonts"
fi
shelf-assets check || true
login_look

PACK="${SHELF_ASSETS:-$HOME/.local/share/shelf/apple-assets}"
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
setup_services
case "$VIRT" in
  oracle) sudo systemctl enable vboxservice >/dev/null 2>&1 || true ;;
  vmware) sudo systemctl enable vmtoolsd >/dev/null 2>&1 || true ;;
  kvm|qemu) sudo systemctl enable qemu-guest-agent >/dev/null 2>&1 || true ;;
esac
sudo flatpak remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo || warn "Flathub couldn't be added; the App Store tries again."
setup_keyboard

# ---------------------------------------------------------------------------------------------------------------
step "Your account"
setup_account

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
setup_login_screen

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
