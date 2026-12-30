#!/usr/bin/env bash
# Installs this test version of Shelf on Arch Linux or CachyOS, or updates an older one.  README.txt says what to do before.
#   bash install.sh            shows what it will do and asks first
#   bash install.sh --yes      doesn't ask
set -Eeuo pipefail
cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")"
YES=0; [ "${1:-}" != --yes ] || YES=1
quiet=(); [ $YES = 0 ] || quiet=(--noconfirm)
say() { printf '\n==> %s\n' "$*"; }
die() { printf '\n!! %s\n' "$*"; exit 1; }
trap 'printf "\n!! This step failed (line %s). Your login screen is still the one you had: it is switched last.\n   Please send what  ./shelf-report  writes, and the lines above.\n" "$LINENO"' ERR

[ "$(id -u)" -ne 0 ] || die "Run this as your normal user. It asks for your password itself."
ID=""; ID_LIKE=""; . /etc/os-release
[[ " $ID ${ID_LIKE:-} " == *" arch "* ]] && command -v pacman >/dev/null || die "This is for Arch Linux and CachyOS."
[ "$(uname -m)" = x86_64 ] || die "This is for x86-64 computers."
sha256sum --quiet -c SHA256SUMS || die "The download is damaged (see above). Unpack it again, or ask for it again. Nothing was changed."

built() { bsdtar -xOqf "$(find packages -name 'shelf-kwin-*' | head -1)" .BUILDINFO | sed -nE "s/^installed = $1-([0-9][^-]*)-.*/\1/p"; }
have() { pacman -Q "$1" 2>/dev/null | sed -E 's/^[^ ]* //; s/-[^-]*$//' || true; }
fits() { [ "$(built kwin)" = "$(have kwin)" ] && [ "$(built qt6-base)" = "$(have qt6-base)" ]; }

cat <<EOF
This will
  1. update the whole computer (pacman -Syu), because Shelf needs current packages,
  2. install the Shelf packages of this folder, and what they need from the repositories,
  3. switch on what Shelf uses: shelf-setup says what that is.
Your desktop, login screen, graphics driver and boot loader stay as they are. "Shelf" becomes one more session to choose at the login.
EOF
if [ $YES = 0 ]; then
  read -rp "Do you have a backup of your files, and shall it start? [y/N] " answer
  [[ "$answer" == [yY]* ]] || { echo "Nothing was changed."; exit 0; }
fi
sudo -v || die "Your account needs administrator rights (sudo)."
# notes for the way back: which desktops and packages were here before Shelf
info() { printf '    %s\n' "$*"; }; warn() { printf '    ! %s\n' "$*"; }
# shellcheck source=/dev/null
. ./setup-steps.sh
desktops_before

say "Updating the computer"
sudo pacman -Syu "${quiet[@]}"
if [ -n "$(have kwin)" ] && ! fits; then
  say "This Shelf was built for KWin $(built kwin) and Qt $(built qt6-base). This computer has KWin $(have kwin) and Qt $(have qt6-base)."
  echo "    It may start, but without glass and with plain title bars. Better: ask for a newer test version."
  if [ $YES = 0 ]; then read -rp "    Install it all the same? [y/N] " answer; [[ "$answer" == [yY]* ]] || { echo "Shelf was not installed."; exit 0; }; fi
fi

if pacman -Qq shelf-shell >/dev/null 2>&1; then
  say "Updating Shelf"
  shelf-update --install packages --anyway   # keeps the version before for shelf-update --rollback
else
  say "Installing Shelf"
  sudo pacman -U --needed "${quiet[@]}" packages/*.pkg.tar.zst
  shelf-update --keep packages || true
fi

say "Setting up"
shelf-setup --apply

cat <<'EOF'

Shelf is installed. Now restart the computer and choose the session "Shelf" on the login screen.

  If the screen stays black:   press the power button, start again, and choose your old desktop at the login
  When something is wrong:     shelf-report      (writes a text file for us, without personal data)
  To remove Shelf:             shelf-uninstall   (shows what it would do; shelf-uninstall --apply does it)
EOF
