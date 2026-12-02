#!/bin/sh
# Copy Amazon's Wi-Fi pieces out of the stock system image (never in this repo).
#   scripts/stockwifi.sh BACKUP_DIR/p1.img build/stock-wifi
# Result:
#   opt/ar6k/target/   firmware of the Atheros AR6003 chip, asked for by ar6003.ko
#   bin/               wpa_supplicant, wpa_cli, wpa_passphrase (v0.6.10), iwconfig, iwlist
#   lib/               the glibc 2.12.1 they need, with its loader as ld-linux.so.3
# The tools are dynamic glibc builds; Lectio's userspace is static musl, so
# they run through this loader (/opt/wifi/lib/ld-linux.so.3 --library-path ...,
# rootfs/etc/wifi.sh) and nothing else on the Kindle sees these libraries.
set -e
IMG=$1
OUT=$2
[ -f "$IMG" ] || { echo "no $IMG (make restore-images BACKUP=...)"; exit 1; }

rm -rf "$OUT" && mkdir -p "$OUT/opt/ar6k" "$OUT/bin" "$OUT/lib"
debugfs -R "rdump /opt/ar6k/target $OUT/opt/ar6k" "$IMG" 2>/dev/null

# dump IMAGE_PATH LOCAL_FILE, following symlinks inside the image
dump() {
	p=$1
	for _ in 1 2 3 4 5; do
		dest=$(debugfs -R "stat $p" "$IMG" 2>/dev/null | sed -n 's/^Fast link dest: "\(.*\)"$/\1/p')
		[ -n "$dest" ] || break
		case $dest in
		/*) p=$dest ;;
		*) p=$(dirname "$p")/$dest ;;
		esac
	done
	debugfs -R "dump $p $2" "$IMG" 2>/dev/null
	[ -s "$2" ] || { echo "missing $1 in $IMG"; exit 1; }
}

for f in /usr/bin/wpa_supplicant /usr/bin/wpa_cli /usr/bin/wpa_passphrase /sbin/iwconfig /sbin/iwlist; do
	dump $f "$OUT/bin/$(basename $f)"
done
for f in /lib/ld-linux.so.3 /lib/libc.so.6 /lib/libdl.so.2 /lib/libm.so.6 /lib/libgcc_s.so.1 \
         /usr/lib/libcrypto.so.0.9.8 /usr/lib/libssl.so.0.9.8; do
	dump $f "$OUT/lib/$(basename $f)"
done
# libiw is in /lib on some firmware versions and /usr/lib on others
( dump /lib/libiw.so.29 "$OUT/lib/libiw.so.29" ) >/dev/null 2>&1 ||
	dump /usr/lib/libiw.so.29 "$OUT/lib/libiw.so.29"
chmod 755 "$OUT"/bin/* "$OUT"/lib/*

for f in athwlan.bin otp.bin data.patch.hw3_0.bin device.bin; do
	[ -s "$OUT/opt/ar6k/target/AR6003/hw2.1.1/bin/$f" ] || { echo "missing firmware $f"; exit 1; }
done
echo "$OUT: $(du -sh "$OUT" | cut -f1)"
