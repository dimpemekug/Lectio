#!/bin/sh
# Build the lectio root filesystem (ext3) without root rights.
#   scripts/mkrootfs.sh build/rootfs.img
# Contents: /sbin/init = lectio, busybox for the few shell helpers,
# Amazon's kernel modules (build/stock-modules, `make stock-modules`), rootfs/etc,
# Amazon's Wi-Fi firmware and tools (build/stock-wifi, `make stock-wifi`).
set -e
OUT=$1
SIZE_KB=${ROOTFS_KB:-98304}      # must stay below ROOTFS_MAX in layout.env
R=build/rootfs

rm -rf $R
mkdir -p $R/bin $R/sbin $R/etc $R/lib/modules $R/proc $R/sys $R/dev $R/tmp $R/mnt/us
cp build/lectio $R/sbin/init
cp third_party/busybox $R/bin/busybox
for a in sh awk cat chmod cp cut dd dirname echo grep head ln losetup ls mkdir mount mv \
         od printf rm sleep sync tr umount wc sha256sum reboot \
         date dmesg kill ping sed tail rmdir touch; do
	ln -s busybox $R/bin/$a
done
for a in mdev insmod rmmod ifconfig route udhcpc ntpd; do
	ln -s ../bin/busybox $R/sbin/$a
done
# the DNS servers from the last DHCP lease (rootfs/etc/udhcpc.sh); / is read-only
ln -s /tmp/wifi/resolv.conf $R/etc/resolv.conf
# flat /lib/modules/NAME.ko, loaded with insmod (rc.local, config.h)
for m in $(grep -v '^#' rootfs/etc/modules | cut -d' ' -f1) g_file_storage; do
	ko=$(find build/stock-modules -name "$m.ko" | head -1)
	[ -n "$ko" ] || { echo "missing stock module $m.ko (make stock-modules)"; exit 1; }
	cp "$ko" $R/lib/modules/
done
# Wi-Fi (rootfs/etc/wifi.sh): the driver is not in /etc/modules, it is
# loaded only while Wi-Fi is on. Its firmware stays where Amazon keeps it; the
# kernel asks for it by that path, and mdev looks in /lib/firmware first.
cp $(find build/stock-modules -name ar6003.ko | head -1) $R/lib/modules/
mkdir -p $R/opt/wifi $R/lib/firmware
cp -R build/stock-wifi/opt/ar6k $R/opt/
cp -R build/stock-wifi/bin build/stock-wifi/lib $R/opt/wifi/
ln -s /opt $R/lib/firmware/opt
cp rootfs/etc/* $R/etc/
# Amazon's sleep pictures (make stock-screensavers), shown away from a book
mkdir -p $R/usr/share/screensavers
cp build/stock-screensavers/*.png $R/usr/share/screensavers/ 2>/dev/null || true
chmod +x $R/etc/rc.local $R/etc/wifi.sh $R/etc/udhcpc.sh

rm -f "$OUT"
genext2fs -b $SIZE_KB -N 4096 -U -d $R -D rootfs/devtable "$OUT"
tune2fs -j "$OUT" >/dev/null           # add a journal: ext3
echo "$OUT: $(du -h "$OUT" | cut -f1)"
