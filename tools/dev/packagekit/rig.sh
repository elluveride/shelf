#!/bin/bash
# rig.sh <dir> <command...>: the real packagekitd (alpm) as "root" of a user namespace without a network, on a private bus, with a
# made-up system (/mnt/root) and repository (/mnt/repo; /mnt/new is its next state). The PC's own packages are only readable.
# PK_FILES: a folder with the unpacked packages x-packagekit and x-pkglib (libpackagekit-glib); needs bwrap and python-dbus-next.
#   tools/dev/packagekit/rig.sh ~/.cache/shelf-dev/pkrig tools/dev/packagekit/store-e2e.sh build
set -e
P=$(realpath "${PK_FILES:-$HOME/.cache/shelf-dev/pk}"); here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1"; R=$(realpath "$1"); shift
export RIG_HERE=$here RIG_FILES=$P
bash $here/mkrepo.sh $R
mkdir -p -m 700 $R/gnupg; mkdir -p $R/hooks $R/etcpk/alpm.d $R/run $R/varlib $R/varcache; cp $P/x-packagekit/etc/PackageKit/*.conf $R/etcpk/; cp $P/x-packagekit/etc/PackageKit/alpm.d/* $R/etcpk/alpm.d/
printf '[options]\nRootDir = /mnt/root\nDBPath = /mnt/root/var/lib/pacman/\nCacheDir = /mnt/root/var/cache/pacman/pkg/\nLogFile = /mnt/pacman.log\nGPGDir = /mnt/gnupg\nHookDir = /mnt/hooks\nArchitecture = auto\nSigLevel = Never\nHoldPkg = packagekit\nDisableSandbox\n[extra]\nServer = file:///mnt/repo\n' > $R/etcpk/alpm.d/pacman.conf
printf 'extra\n' > $R/etcpk/alpm.d/repos.list
[ -e $R/repo ] || cp -r $R/old $R/repo; [ -e $R/answer ] || echo yes > $R/answer
exec bwrap --unshare-user --uid 0 --gid 0 --unshare-net --cap-add ALL --die-with-parent --ro-bind / / --dev /dev --proc /proc --bind $HOME/.cache/shelf-dev $HOME/.cache/shelf-dev \
  --overlay-src /etc --overlay-src $P/x-packagekit/etc --ro-overlay /etc --overlay-src /usr --overlay-src $P/x-pkglib/usr --overlay-src $P/x-packagekit/usr --ro-overlay /usr --tmpfs /var/lib --tmpfs /var/cache \
  --bind $R /mnt --bind $R/etcpk /etc/PackageKit --bind $R/run /run --bind $R/varlib /var/lib/PackageKit --bind $R/varcache /var/cache/PackageKit \
  --tmpfs /tmp --setenv LD_LIBRARY_PATH $P/x-pkglib/usr/lib --setenv POLKIT_ANSWER_FILE /mnt/answer bash $here/inside.sh "$@"
