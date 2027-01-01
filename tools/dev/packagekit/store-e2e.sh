#!/bin/bash
# The App Store's backend against the real PackageKit; run it through rig.sh:  rig.sh <dir> store-e2e.sh <build>
export TMPDIR=/tmp; B=$(realpath "$1"); conf=/etc/PackageKit/alpm.d/pacman.conf; bad=0
printf '#!/bin/bash\nexec /usr/bin/pacman --config %s "$@"\n' $conf > /mnt/pacman; chmod +x /mnt/pacman; export SHELF_APPSTORE_PACMAN=/mnt/pacman
have() { echo $(/mnt/pacman -Q); }
lists() { /mnt/pacman -Si base-app | sed -n 's/^Version *: //p'; }
is() { if [[ "$2" == $3 ]]; then echo "ok   $1"; else echo "FAIL $1: $2"; bad=1; fi; }
drive() { timeout 60 "$B/bin/pkdrive" "$@" 2>&1; }
asked() { grep -c "^ASK" /mnt/polkit.log; }
publish() { rm -rf /mnt/repo/*; cp /mnt/$1/* /mnt/repo/; }
old="base-app 1.0-1 libthing 1.0-1 shelf-thing 1.0-1"

/mnt/pacman -Sy --noconfirm shelf-thing > /mnt/setup.log 2>&1
is "the made-up system" "$(have)" "$old"
publish new
r=$(drive install paint extra no); is "the question names two updates" "$r" "ASK*2 other*NO "
is "Cancel in the question: nothing changed" "$(have) $(lists) $(asked)" "$old 1.0-1 0"
echo cancel > /mnt/answer; r=$(drive install paint extra yes); is "no password: no message" "$r" "ASK*NO "
is "no password: neither packages nor lists changed" "$(have) $(lists) $(asked)" "$old 1.0-1 1"
echo yes > /mnt/answer
sleep 1.2   # time stamps are whole seconds
mv /mnt/repo /mnt/repo.off; r=$(drive install paint extra yes); is "no network: said, and no password asked" "$r $(asked)" "NO *internet* 1"; mv /mnt/repo.off /mnt/repo
touch /mnt/root/var/lib/pacman/db.lck; r=$(drive install paint extra yes); is "pacman is running" "$r" "ASK*NO Another program*"; rm /mnt/root/var/lib/pacman/db.lck
r=$(drive install paint extra yes); is "installed" "$r" "ASK*OK "
is "with everything up to date" "$(have)" "base-app 2.0-1 libpaint 2.0-1 libthing 2.0-1 paint 2.0-1 shelf-thing 1.0-1"
is "chosen by the user, its library not" "$(echo $(/mnt/pacman -Qqe))" "paint shelf-thing"
r=$(drive install nosuch extra yes); is "a package nobody has" "$r" "NO ?*"
r=$(drive remove libthing extra yes); is "needed by others: refused" "$r" "NO *needs it.*"
r=$(drive remove shelf-thing extra yes); is "part of Shelf: refused" "$r" "NO It is part of Shelf."
r=$(drive remove paint extra no); is "the question names what else goes" "$r" "ASK*libpaint*NO "
is "Cancel: still there" "$(have)" "*paint 2.0-1*"
r=$(drive remove paint extra yes); is "removed" "$r $(have)" "ASK*OK  base-app 2.0-1 libthing 2.0-1 shelf-thing 1.0-1"
publish old; ( cd /mnt/repo && rm -f extra.* libthing* && cp /mnt/newer/libthing* . && cp /mnt/new/{base-app,paint,libpaint,shelf-thing}* . && rm -f base-app-1* paint-1* libpaint-1* && repo-add -q extra.db.tar.gz *.pkg.tar.zst > /dev/null )
r=$(drive system - - yes); is "the system alone" "$r $(have)" "ASK*1 package*OK  base-app 2.0-1 libthing 3.0-1 shelf-thing 1.0-1"
r=$(drive system - - yes); is "nothing left to update" "$r" "OK "
# what the AUR backend does: packages built here, as files
own() { local n=$1 e=$2; shift 2; rm -rf /tmp/own; mkdir -p /tmp/own/usr/share/$n; echo x > /tmp/own/usr/share/$n/f
  { printf 'pkgname = %s\npkgbase = %s\nxdata = pkgtype=pkg\npkgver = 1.0-1\npkgdesc = made up\nurl = https://example.org\nbuilddate = 1700000000\npackager = Test\nsize = 10\narch = any\n' "$n" "$n"; printf '%s\n' "$@"; } > /tmp/own/.PKGINFO
  ( cd /tmp/own && bsdtar --uid 0 --gid 0 -caf "/mnt/$n-1.0-1-any.pkg.tar.$e" .PKGINFO usr ); }
own mine gz "depend = libthing"; own mine zst; own mine-git gz "conflict = mine" "provides = mine"; own lacks gz "depend = nosuch"
n=$(grep -c ^ASK /mnt/polkit.log)
r=$(drive files /mnt/mine-1.0-1-any.pkg.tar.zst - yes); is "a .zst file: not taken (why builds are packed as .gz)" "$r" "NO *not found or unsupported*"
echo cancel > /mnt/answer; r=$(drive files /mnt/mine-1.0-1-any.pkg.tar.gz - yes); is "no password: no message" "$r" "NO "; echo yes > /mnt/answer
r=$(drive files /mnt/mine-1.0-1-any.pkg.tar.gz - yes); is "a finished package from the disk" "$r $(have)" "OK *mine 1.0-1*"
is "polkit was asked about untrusted software" "$(grep ^ASK /mnt/polkit.log | tail -n +$((n + 1)) | sort -u)" "ASK org.freedesktop.packagekit.package-install-untrusted interactive cancel"$'\n'"ASK org.freedesktop.packagekit.package-install-untrusted interactive yes"
r=$(drive files /mnt/lacks-1.0-1-any.pkg.tar.gz - yes); is "something it needs is nowhere: said" "$r" "NO *nosuch*"
touch /mnt/root/var/lib/pacman/db.lck; r=$(drive files /mnt/mine-1.0-1-any.pkg.tar.gz - yes); is "a file while pacman is running" "$r" "NO Another program*"; rm /mnt/root/var/lib/pacman/db.lck
r=$(drive files /mnt/mine-git-1.0-1-any.pkg.tar.gz - yes); is "what conflicts goes without a word (why the store asks before)" "$r $(have)" "OK *mine-git 1.0-1*"
is "really gone" "$(/mnt/pacman -Q | grep -c '^mine ')" 0
is "in no repository" "$(echo $(/mnt/pacman -Qmq))" "mine-git"
r=$(drive remove mine-git - yes); is "removed like any other" "$r $(have)" "ASK*OK  base-app 2.0-1 libthing 3.0-1 shelf-thing 1.0-1"
is "every change asked for a password" "$(grep ^ASK /mnt/polkit.log | grep -vc interactive)" 0
[ $bad = 0 ] && echo "RESULT ok" || echo "RESULT FAILED"
exit $bad
