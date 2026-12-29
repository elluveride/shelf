#!/bin/bash
# rig.sh starts this inside the sandbox
P=$RIG_FILES; here=$RIG_HERE
printf '<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd"><busconfig><type>system</type><listen>unix:path=/run/bus</listen><auth>EXTERNAL</auth><policy context="default"><allow user="*"/><allow own="*"/><allow send_type="method_call"/><allow send_type="signal"/><allow receive_type="signal"/><allow receive_type="method_call"/><allow receive_type="method_return"/><allow receive_type="error"/><allow send_requested_reply="true"/></policy></busconfig>' > /run/bus.conf
rm -f /run/bus; dbus-daemon --config-file=/run/bus.conf --nofork > /mnt/bus.log 2>&1 & B=$!
for i in $(seq 50); do [ -S /run/bus ] && break; sleep .1; done
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/run/bus
python3 $here/polkit.py > /mnt/polkit.log 2>&1 & K=$!
sleep 1; $P/x-packagekit/usr/lib/packagekitd --verbose --keep-environment > /mnt/pkd.log 2>&1 & D=$!
for i in $(seq 50); do gdbus call --system -d org.freedesktop.DBus -o / -m org.freedesktop.DBus.NameHasOwner org.freedesktop.PackageKit 2>/dev/null | grep -q true && break; sleep .1; done
"$@"; r=$?; kill $D $K $B 2>/dev/null; exit $r
