#!/bin/bash
# install.sh and shelf-uninstall for real, in a virtual machine: what do they change about how a computer starts and signs in?
# Only the compiling is left out: a stand-in for makepkg hands out finished packages (free-packages.sh).
#   install-check.sh image gnome              makes the image "gnome": Arch with GRUB, GNOME and GDM
#   install-check.sh install IMAGE BUILD      a new machine "ins" from IMAGE; BUILD: test-release.sh's OUT/build. Then restart it, sign in, look
#   install-check.sh release IMAGE TAR        the same with the test release and its install.sh
#   install-check.sh remove                   shelf-uninstall --apply. Says what is different from before the installation
V=$(dirname "$(readlink -f "$0")")/vm.py; M=ins
r() { timeout 1800 "$V" run $M "$1"; }
fresh() { "$V" rm $M >/dev/null 2>&1; "$V" new $M "$1" && "$V" start $M; }
# what decides how the computer starts and what its owner had. dconf: GNOME's settings of the account
state() { cat <<'E'
#!/bin/bash
{ systemctl list-unit-files --state=enabled --no-legend | awk '{print "unit",$1}'; echo "login screen: $(readlink /etc/systemd/system/display-manager.service)"; echo "target: $(systemctl get-default)"
for f in $(find /etc/default /etc/mkinitcpio.conf /etc/mkinitcpio.conf.d /etc/mkinitcpio.d /etc/modprobe.d /etc/kernel /etc/sdboot-manage.conf /boot/loader /etc/keyd /etc/sddm.conf /etc/sddm.conf.d /etc/gdm \
    /etc/modules-load.d /etc/environment /etc/plymouth /etc/NetworkManager /etc/xdg/kdeglobals /etc/xdg/kwinrc /etc/pam.d /var/lib/AccountsService/users -type f 2>/dev/null); do sha256sum "$f"; done
for g in /boot/grub/grub.cfg /efi/grub/grub.cfg; do [ ! -f $g ] || grep -oE '^\s*(menuentry .[^{]*|linux.*|initrd.*)' $g; done
echo "splash: $(plymouth-set-default-theme 2>/dev/null)"; ls /usr/share/wayland-sessions /usr/share/xsessions 2>/dev/null
runuser -l tester -s /bin/bash -c 'dconf dump / 2>/dev/null; ls -A ~/.config ~/.config/gtk-3.0 ~/.config/gtk-4.0 2>/dev/null | sed "s/^/config: /"'; } | sort
E
}
before() {
  state > "${TMPDIR:-/tmp}/ins-state.sh"; "$V" put $M "${TMPDIR:-/tmp}/ins-state.sh" /root/state.sh
  r 'echo "Defaults:tester !authenticate" > /etc/sudoers.d/t; echo "Defaults:tester !secure_path" >> /etc/sudoers.d/t; bash /root/state.sh > /root/state0; pacman -Qq > /root/pk0; wc -l < /root/state0'
}
after() { echo "== different from before the installation"; r 'bash /root/state.sh > /root/state1; diff /root/state0 /root/state1 | grep "^[<>]" | cut -c1-200'; }
case "${1:-}" in
  image) [ "$2" = gnome ] || exit 2
    fresh arch || exit 1
    r 'pacman -Sy --noconfirm --needed gnome-shell gdm gnome-control-center gnome-console nautilus gnome-tweaks networkmanager xdg-desktop-portal-gnome grub 2>&1 | tail -3
       systemctl enable gdm NetworkManager; systemctl disable systemd-networkd; systemctl set-default graphical.target; pacman -Scc --noconfirm >/dev/null; sync' || exit 1
    "$V" freeze $M gnome ;;
  install) build=$3
    fresh "$2" && sleep 10 && before || exit 1
    r 'mkdir -p /opt/shim /opt/pk'; "$V" put $M "$build"/pkgs/*.pkg.tar.zst /opt/pk/; "$V" put $M "$build"/shelf-*-source.tar.gz /home/tester/src.tar.gz
    r 'printf "#!/bin/bash\ncase \"\$*\" in *printsrcinfo*) exec /usr/bin/makepkg \"\$@\";; esac\ncp /opt/pk/*.pkg.tar.zst \"\$PKGDEST\"/\n" > /opt/shim/makepkg; chmod 755 /opt/shim/makepkg; chown tester: /home/tester/src.tar.gz
       runuser -l tester -s /bin/bash -c "tar xf src.tar.gz && cd shelf-*/ && PATH=/opt/shim:\$PATH SHELF_NO_REBOOT=1 SHELF_SKIP_FONTS=1 SHELF_SKIP_BROWSER=1 bash install.sh" > /root/install.txt 2>&1; echo "INSTALL_RC $?"
       grep -a "^    !\|!!\|stays\|splash\|Other desktops" /root/install.txt | cut -c1-200'
    after ;;
  release) tar=$3; n=$(basename "$tar" .tar)
    fresh "$2" && sleep 10 && before || exit 1
    "$V" put $M "$tar" /home/tester/release.tar
    r "chown tester: /home/tester/release.tar; runuser -l tester -s /bin/bash -c 'tar xf release.tar && cd $n && bash install.sh --yes' > /root/install.txt 2>&1; echo \"INSTALL_RC \$?\"; pacman -Q shelf-shell; grep -a '^    !\|!!' /root/install.txt | cut -c1-200"
    after ;;
  remove)
    r 'runuser -l tester -s /bin/bash -c "shelf-uninstall --apply" > /root/remove.txt 2>&1; echo "UNINSTALL_RC $?"; grep -a "    !\|!!\|stay" /root/remove.txt; pacman -Qq | grep -c "^shelf"'
    after ;;
  *) sed -n '2,8p' "$0"; exit 2 ;;
esac
