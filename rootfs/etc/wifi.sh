#!/bin/sh
# Wi-Fi on the Kindle 4 NT with Amazon's own driver, firmware and wpa_supplicant
# (NOTES.md, Wi-Fi), for the network in .lectio/wifi.txt:
#   sh /etc/wifi.sh on     connect; the progress goes to /tmp/wifi/state for Lectio
#                          ("connecting", "ready ADDRESS", "failed STEP [sentence]")
#   sh /etc/wifi.sh off    disconnect and unload the driver
#   sh /etc/wifi.sh scan   list the networks in range in /tmp/wifi/scan, then off
#                          (state "scanning", then "scanned N" or "failed STEP")
#   sh /etc/wifi.sh time   connect, set the clock from an NTP server, then off
#                          (state "timing", then "timed" or "failed STEP")
#   sh /etc/wifi.sh test   connect once, ping the gateway, switch off again
# on and off write what they do to .lectio/wifi-log.txt; test writes its report to
# lectio-flash/wifi-test.log (rc.local starts it for lectio-flash/WIFI_TEST).
# tests/unit/wifi_test.sh sources it with WIFI_LIB=1 and tries wifi_conf on the PC.

US=${WIFI_US:-/mnt/us}
NET_FILE=$US/.lectio/wifi.txt
LOG=$US/lectio-flash/wifi-test.log
RUN=/tmp/wifi                    # tmpfs: configuration, pid, outputs, the log itself
TMPLOG=$RUN/test.log             # the log being written, copied to $LOG line by line
TOOLS=/opt/wifi                  # Amazon's glibc tools (scripts/stockwifi.sh)
IFACE=wlan0
ASSOC_S=${WIFI_ASSOC_S:-60}      # seconds for wpa_supplicant to associate
DEBUG=$US/.lectio/wifi-debug.txt
# the arguments of Amazon's /etc/init.d/wifi
AR6K_ARGS="bmienable=1 wlaninitmode=3 enable_diversity=1"
WIFI_PSK=${WIFI_PSK:-glibc wpa_passphrase}
# NTP servers, tried in turn; the last one by address, for a network whose DNS
# does not answer (time.cloudflare.com)
NTP_SERVERS=${NTP_SERVERS:-"pool.ntp.org time.cloudflare.com 162.159.200.1"}
NTP_S=${NTP_S:-15}               # seconds for each server

# glibc PROG ARGS: one of Amazon's tools, through its own loader and libraries
glibc() {
	prog=$1; shift
	$TOOLS/lib/ld-linux.so.3 --library-path $TOOLS/lib $TOOLS/bin/$prog "$@"
}

# hex STRING: its bytes in lowercase hex, without spaces
hex() { printf %s "$1" | od -An -tx1 -v | tr -d ' \n'; }

# bytes STRING
bytes() { echo $(($(printf %s "$1" | wc -c))); }

# wifi_conf FILE: wpa_supplicant's configuration for the network in FILE, on stdout.
# FILE has an "ssid=" and a "password=" line; # starts a comment; Windows line ends
# and a UTF-8 BOM are fine; no password means an open network. The SSID is written
# in hex and the password as the 64-digit key from wpa_passphrase ($WIFI_PSK), so
# no character of either needs quoting. Sets SSID. On error: one sentence on
# stderr, status 1.
wifi_conf() {
	[ -f "$1" ] || { echo "$1 is missing" >&2; return 1; }
	cr=$(printf '\r')
	bom=$(printf '\357\273\277')
	ssid= pass= has_ssid= n=0
	while IFS= read -r line || [ -n "$line" ]; do
		n=$((n + 1))
		line=${line%"$cr"}
		[ $n = 1 ] && line=${line#"$bom"}
		case $line in
		''|'#'*) ;;
		ssid=*) ssid=${line#ssid=}; has_ssid=1 ;;
		password=*) pass=${line#password=} ;;
		*) echo "line $n of wifi.txt is not ssid=... or password=..." >&2; return 1 ;;
		esac
	done < "$1"
	[ -n "$has_ssid" ] && [ -n "$ssid" ] || { echo "wifi.txt has no ssid=... line" >&2; return 1; }
	[ "$(bytes "$ssid")" -le 32 ] || { echo "the SSID is longer than 32 bytes" >&2; return 1; }

	if [ -z "$pass" ]; then
		key="key_mgmt=NONE"
	else
		case $(bytes "$pass") in
		64) case $pass in
		    *[!0-9a-fA-F]*) echo "a 64-character password must be a hex key" >&2; return 1 ;;
		    esac
		    psk=$pass ;;
		[89]|[1-5][0-9]|6[0-3])
		    psk=$($WIFI_PSK "$ssid" "$pass" 2>/dev/null |
		          sed -n 's/^[[:space:]]*psk=\([0-9a-fA-F]\{64\}\)$/\1/p') ;;
		*) echo "the password must be 8 to 63 characters (WPA/WPA2)" >&2; return 1 ;;
		esac
		[ -n "$psk" ] || { echo "wpa_passphrase did not give a key" >&2; return 1; }
		key="key_mgmt=WPA-PSK
	psk=$psk"
	fi
	SSID=$ssid                                  # for the report
	printf 'ctrl_interface=%s\nap_scan=1\nnetwork={\n\tssid=%s\n\tscan_ssid=1\n\t%s\n}\n' \
		"$RUN/ctrl" "$(hex "$ssid")" "$key"
}

# ---- the test, on the Kindle -------------------------------------------------

mounted() { grep -q " $US " /proc/mounts; }

# log TEXT: one line with the seconds since the start, in RUN and on the drive
# (when the drive is not with a computer at that moment)
log() {
	t=$(awk -v t0="$T0" '{ printf "%5.1f", $1 - t0 }' /proc/uptime)
	echo "$t  $*" >> $TMPLOG
	mounted && cp $TMPLOG "$LOG" 2>/dev/null
}

# logfile FILE [LINES]: the last lines of FILE, indented
logfile() {
	tail -n "${2:-20}" "$1" 2>/dev/null | while IFS= read -r l; do log "      $l"; done
}

mem_free() { awk '/^MemFree:/ { print $2 }' /proc/meminfo; }

wpa_state() { glibc wpa_cli -p $RUN/ctrl -i $IFACE status 2>/dev/null | sed -n 's/^wpa_state=//p'; }

# the chip comes up once the driver has sent it the firmware: wlan0 then has a MAC
wait_mac() {
	i=0
	while [ $i -lt "$1" ]; do
		mac=$(cat /sys/class/net/$IFACE/address 2>/dev/null)
		case $mac in ''|00:00:00:00:00:00) ;; *) return 0 ;; esac
		sleep 1
		i=$((i + 1))
	done
	return 1
}

# chip_up: driver and firmware loaded, wlan0 up with power save off
chip_up() {
	STEP="driver"
	log "loading ar6003 ($AR6K_ARGS)"
	# the driver asks the kernel for its firmware; mdev answers (from /opt/ar6k)
	echo /sbin/mdev > /proc/sys/kernel/hotplug
	insmod /lib/modules/ar6003.ko $AR6K_ARGS > $RUN/out 2>&1
	rc=$?
	log "insmod: status $rc"
	logfile $RUN/out 5
	[ $rc = 0 ] || return 1
	if ! wait_mac 30; then
		log "no $IFACE with a MAC address after 30 s; interfaces: $(ls /sys/class/net | tr '\n' ' ')"
		return 1
	fi
	echo > /proc/sys/kernel/hotplug
	log "$IFACE is ready, MAC ..:..:..:${mac#*:*:*:}"
	ifconfig lo 127.0.0.1 up
	ifconfig $IFACE up || { log "ifconfig $IFACE up failed"; return 1; }
	# the chip's power save is on after loading; Amazon's wifid has a switch to
	# turn it off, and the association is the weakest step of this chip
	glibc iwconfig $IFACE power off > $RUN/out 2>&1
	log "power save off: status $?"
	logfile $RUN/out 2
}

wifi_on() {
	chip_up || return 1
	STEP="supplicant"
	# not through glibc(): $! must be wpa_supplicant itself
	$TOOLS/lib/ld-linux.so.3 --library-path $TOOLS/lib $TOOLS/bin/wpa_supplicant \
		-d -t -D wext -i $IFACE -c $RUN/wpa.conf > $RUN/wpa.out 2>&1 &
	echo $! > $RUN/wpa.pid
	log "wpa_supplicant started (pid $!)"

	STEP="association"
	last= i=0
	while [ $i -lt $ASSOC_S ]; do
		s=$(wpa_state)
		[ "$s" != "$last" ] && log "state: ${s:-(no answer)}" && last=$s
		[ "$s" = COMPLETED ] && break
		kill -0 "$(cat $RUN/wpa.pid)" 2>/dev/null || { log "wpa_supplicant has stopped"; break; }
		sleep 1
		i=$((i + 1))
	done
	glibc wpa_cli -p $RUN/ctrl -i $IFACE scan_results > $RUN/scan 2>/dev/null
	log "networks seen: $(($(grep -c ':..:..:..:..:' $RUN/scan)))"
	# wext gives the level as an unsigned byte: 186 is -70 dBm
	ours=$(S=$SSID awk -F'\t' '$5 == ENVIRON["S"] { l = $3; if (l > 127) l -= 256
		print "frequency " $2 " MHz, signal " l " dBm, " $4 }' $RUN/scan | head -1)
	log "this network: ${ours:-not in the last scan (the Kindle 4 sees 2.4 GHz only)}"
	if [ "$last" != COMPLETED ]; then
		log "not associated after $ASSOC_S s; wpa_supplicant said:"
		grep -E "State:|CTRL-EVENT|Trying to|Associat|Authenticat|reason|WPA:.*(fail|Invalid)|ioctl|rror" \
			$RUN/wpa.out > $RUN/wpa.short
		logfile $RUN/wpa.short 30
		save_debug
		return 1
	fi

	STEP="dhcp"
	rm -f $RUN/lease
	udhcpc -i $IFACE -n -q -t 5 -T 3 -s /etc/udhcpc.sh > $RUN/out 2>&1
	rc=$?
	[ $rc = 0 ] && [ -f $RUN/lease ] || { log "udhcpc: status $rc, no address"; logfile $RUN/out 8; return 1; }
	. $RUN/lease
	log "address $ip, mask $mask, gateway $router, DNS $dns"
	return 0
}

# save_debug: all of wpa_supplicant's output, for a failed association, in
# DEBUG on the drive. It runs without -K, so it prints no key; lines that name
# one are left out all the same.
save_debug() {
	mounted || return 0
	grep -viE "passphrase|psk=|(psk|pmk|ptk|gtk|kck|kek|key).*hexdump" $RUN/wpa.out | tail -n 4000 > "$DEBUG"
	log "the whole wpa_supplicant output: ${DEBUG#$US/}"
}

# the test only: is the network really there
ping_gateway() {
	STEP="gateway"
	[ -n "$router" ] || { log "no gateway in the lease"; return 1; }
	ping -c 4 -W 2 "$router" > $RUN/out 2>&1
	rc=$?
	logfile $RUN/out 2
	[ $rc = 0 ] || { log "the gateway does not answer"; return 1; }
}

wifi_off() {
	log "switching Wi-Fi off"
	glibc wpa_cli -p $RUN/ctrl -i $IFACE terminate > /dev/null 2>&1
	[ -f $RUN/wpa.pid ] && kill "$(cat $RUN/wpa.pid)" 2>/dev/null
	rm -f $RUN/wpa.pid
	ifconfig $IFACE down 2> /dev/null
	echo > /proc/sys/kernel/hotplug
	if grep -q '^ar6003 ' /proc/modules; then
		rmmod ar6003 > $RUN/out 2>&1
		log "rmmod: status $?"
		logfile $RUN/out 3
	fi
}

wifi_test() {
	mkdir -p $RUN
	mkdir $RUN/busy 2> /dev/null || return 1        # one test at a time
	: > $RUN/test.log
	T0=$(cut -d' ' -f1 /proc/uptime)
	STEP="configuration"
	log "Lectio Wi-Fi test, kernel $(cut -d' ' -f3 /proc/version), $(mem_free) kB free"
	if wifi_conf "$NET_FILE" > $RUN/wpa.conf 2> $RUN/err; then
		log "network: $SSID"
		wifi_on && ping_gateway
		ok=$?
	else
		log "$(cat $RUN/err)"
		ok=1
	fi
	wifi_off
	log "kernel messages:"
	dmesg | grep -iE "ar6|wlan|wmi|firmware|sdio|mmc[0-9]|hif|bmi" > $RUN/dmesg
	logfile $RUN/dmesg 40
	log "$(mem_free) kB free"
	if [ $ok = 0 ]; then
		log "RESULT: OK (connected, address $ip, the gateway answers)"
	else
		log "RESULT: FAILED at the $STEP step"
	fi
	rm -f $RUN/wpa.conf
	rmdir $RUN/busy
	sync
}

# state TEXT: what Lectio reads (transfer.c, wifi.c), replaced whole
state() { echo "$*" > $RUN/state.tmp && mv -f $RUN/state.tmp $RUN/state; }

wifi_up() {
	mkdir -p $RUN
	TMPLOG=$RUN/on.log
	LOG=$US/.lectio/wifi-log.txt
	[ -d $RUN/busy ] && wifi_down              # left on by a Lectio that stopped
	mkdir -p $RUN/busy
	: > $TMPLOG
	T0=$(cut -d' ' -f1 /proc/uptime)
	echo "$T0" > $RUN/t0
	state connecting
	STEP="configuration"
	log "Wi-Fi on, kernel $(cut -d' ' -f3 /proc/version), $(mem_free) kB free"
	if ! wifi_conf "$NET_FILE" > $RUN/wpa.conf 2> $RUN/err; then
		log "$(cat $RUN/err)"
		state "failed configuration $(cat $RUN/err)"
		return 1
	fi
	log "network: $SSID"
	if wifi_on; then
		state "ready $ip"
		return 0
	fi
	log "failed at the $STEP step"
	state "failed $STEP"
	wifi_off
}

# scan_cells: iwlist's answer in $RUN/scan; status 0 if it lists a network.
# iwlist keeps every byte of a name (\xHH), so Lectio gets it exactly.
scan_cells() {
	glibc iwlist $IFACE scan > $RUN/scan.tmp 2> $RUN/out
	grep -q "Cell [0-9]" $RUN/scan.tmp && mv -f $RUN/scan.tmp $RUN/scan
}

# wifi_scan: the networks in range in $RUN/scan (iwlist's text, or wpa_cli's
# scan_results if iwlist finds nothing; src/wifi.c reads both), then off
wifi_scan() {
	mkdir -p $RUN
	[ -d $RUN/busy ] && wifi_down              # left on by a Lectio that stopped
	TMPLOG=$RUN/scan.log
	LOG=$US/.lectio/wifi-scan-log.txt          # its own: the connection after it keeps wifi-log.txt
	mkdir -p $RUN/busy
	: > $TMPLOG
	T0=$(cut -d' ' -f1 /proc/uptime)
	echo "$T0" > $RUN/t0
	rm -f $RUN/scan
	state scanning
	log "Wi-Fi scan, kernel $(cut -d' ' -f3 /proc/version), $(mem_free) kB free"
	if chip_up; then
		STEP="scan"
		i=0                                    # the chip may still be busy: a few tries
		until scan_cells || [ $i -ge 5 ]; do
			sleep 1
			i=$((i + 1))
		done
		how=iwlist
		if [ ! -f $RUN/scan ]; then            # no answer from iwlist: wpa_supplicant's list
			how=wpa_cli
			log "iwlist found nothing:"; logfile $RUN/out 3
			printf 'ctrl_interface=%s\nap_scan=1\n' "$RUN/ctrl" > $RUN/wpa.conf
			$TOOLS/lib/ld-linux.so.3 --library-path $TOOLS/lib $TOOLS/bin/wpa_supplicant \
				-D wext -i $IFACE -c $RUN/wpa.conf > $RUN/wpa.out 2>&1 &
			echo $! > $RUN/wpa.pid
			sleep 1
			glibc wpa_cli -p $RUN/ctrl -i $IFACE scan > /dev/null 2>&1
			i=0
			while [ $i -lt 8 ]; do
				sleep 1
				glibc wpa_cli -p $RUN/ctrl -i $IFACE scan_results > $RUN/scan.tmp 2> /dev/null
				grep -q ':..:..:..:..:' $RUN/scan.tmp && mv -f $RUN/scan.tmp $RUN/scan && break
				i=$((i + 1))
			done
		fi
		n=0
		[ -f $RUN/scan ] && n=$(($(grep -c -e "Cell [0-9]" -e ':..:..:..:..:' $RUN/scan)))
		log "networks in range: $n (from $how; names in the list once each, 5 GHz left out)"
		state "scanned $n"
	else
		log "failed at the $STEP step"
		state "failed $STEP"
	fi
	wifi_off
	log "$(mem_free) kB free"
	rm -f $RUN/wpa.conf
	rmdir $RUN/busy 2> /dev/null
	sync
}

# ntp_once SERVER: busybox ntpd sets the clock from SERVER and quits; stopped
# after NTP_S seconds. Status 0 if it set it.
ntp_once() {
	ntpd -q -n -p "$1" > $RUN/out 2>&1 &
	p=$!
	echo $p > $RUN/ntpd.pid                    # for wifi_down, if Lectio stops us
	i=0
	while kill -0 $p 2> /dev/null && [ $i -lt "$NTP_S" ]; do
		sleep 1
		i=$((i + 1))
	done
	kill $p 2> /dev/null && { log "$1: no answer in $NTP_S s"; wait $p 2> /dev/null; return 1; }
	wait $p
	rc=$?
	rm -f $RUN/ntpd.pid
	logfile $RUN/out 3
	return $rc
}

# wifi_time: the clock from the network, for Lectio at start (main.c); its own
# log, .lectio/wifi-time-log.txt. Lectio then writes the clock to the RTC.
wifi_time() {
	mkdir -p $RUN
	[ -d $RUN/busy ] && wifi_down              # left on by a Lectio that stopped
	TMPLOG=$RUN/time.log
	LOG=$US/.lectio/wifi-time-log.txt
	mkdir -p $RUN/busy
	: > $TMPLOG
	T0=$(cut -d' ' -f1 /proc/uptime)
	echo "$T0" > $RUN/t0
	state timing
	STEP="configuration"
	log "Time from the network, clock now $(date -u '+%Y-%m-%d %H:%M:%S') UTC"
	if ! wifi_conf "$NET_FILE" > $RUN/wpa.conf 2> $RUN/err; then
		log "$(cat $RUN/err)"
		state "failed configuration $(cat $RUN/err)"
		rmdir $RUN/busy 2> /dev/null
		return 1
	fi
	log "network: $SSID"
	ok=1
	if wifi_on; then
		STEP="ntp"
		for s in $NTP_SERVERS; do
			if ntp_once "$s"; then
				log "clock set from $s: $(date -u '+%Y-%m-%d %H:%M:%S') UTC"
				ok=0
				break
			fi
		done
	fi
	if [ $ok = 0 ]; then
		state timed
	else
		log "failed at the $STEP step"
		state "failed $STEP"
	fi
	wifi_off
	rm -f $RUN/wpa.conf
	rmdir $RUN/busy 2> /dev/null
	sync
	return $ok
}

wifi_down() {
	mkdir -p $RUN
	TMPLOG=$RUN/on.log
	LOG=$US/.lectio/wifi-log.txt
	T0=$(cat $RUN/t0 2> /dev/null || cut -d' ' -f1 /proc/uptime)
	[ -f $RUN/ntpd.pid ] && kill "$(cat $RUN/ntpd.pid)" 2> /dev/null && rm -f $RUN/ntpd.pid
	wifi_off
	log "$(mem_free) kB free"
	rm -f $RUN/wpa.conf $RUN/state
	rmdir $RUN/busy 2> /dev/null
	sync
}

[ -n "$WIFI_LIB" ] && return 0

case $1 in
on) wifi_up ;;
scan) wifi_scan ;;
off) wifi_down ;;
test) wifi_test ;;
time) wifi_time ;;
*) echo "usage: wifi.sh on|off|scan|time|test" >&2; exit 1 ;;
esac
