#!/bin/bash
# mkrepo.sh <dir>: a made-up repository [extra] in two states (old, new) and a root with the old state installed
set -e
R=$1; rm -rf $R; mkdir -p $R/{build,old,new,newer,root/var/lib/pacman,root/var/cache/pacman/pkg,root/etc,root/tmp,root/usr/bin}
pkg() { # state name version depends...
  local s=$1 n=$2 v=$3; shift 3; local d=$R/build/$s-$n; mkdir -p $d/pkg/usr/share/$n; echo $v > $d/pkg/usr/share/$n/version
  { echo "pkgname = $n"; echo "pkgbase = $n"; echo "xdata = pkgtype=pkg"; echo "pkgver = $v"; echo "pkgdesc = $n, made up"; echo "url = https://example.org"; echo "builddate = 1700000000"; echo "packager = Test"; echo "size = 10"; echo "arch = any"; for x in "$@"; do echo "depend = $x"; done; } > $d/pkg/.PKGINFO
  ( cd $d/pkg && bsdtar --uid 0 --gid 0 -caf $R/$s/$n-$v-any.pkg.tar.zst .PKGINFO usr ); }
for s in old new; do
  v=1.0-1; [ $s = new ] && v=2.0-1
  pkg $s libthing $v; pkg $s base-app $v libthing; pkg $s paint $v libthing libpaint; pkg $s libpaint $v; pkg $s shelf-thing 1.0-1 base-app
  ( cd $R/$s && repo-add -q extra.db.tar.gz *.pkg.tar.zst )
done
pkg newer libthing 3.0-1
