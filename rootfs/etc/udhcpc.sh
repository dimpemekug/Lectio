#!/bin/sh
# udhcpc's script for Wi-Fi (rootfs/etc/wifi.sh): sets the address and the
# default route, and writes what the network gave to /tmp/wifi/lease, which
# wifi.sh reads as shell variables (ip, mask, router, dns), and the DNS
# servers to /tmp/wifi/resolv.conf (/etc/resolv.conf points there: the root
# filesystem is read-only), for "wifi.sh time".
L=/tmp/wifi/lease
case $1 in
deconfig)
	ifconfig "$interface" 0.0.0.0 ;;
bound|renew)
	ifconfig "$interface" "$ip" netmask "${subnet:-255.255.255.0}"
	while route del default dev "$interface" 2>/dev/null; do :; done
	gw=${router%% *}
	[ -n "$gw" ] && route add default gw "$gw" dev "$interface"
	printf "ip='%s'\nmask='%s'\nrouter='%s'\ndns='%s'\n" "$ip" "$subnet" "$gw" "$dns" > $L
	: > /tmp/wifi/resolv.conf
	for d in $dns; do echo "nameserver $d" >> /tmp/wifi/resolv.conf; done ;;
esac
exit 0
