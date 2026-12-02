#!/bin/sh
# Tests for wifi_conf() in rootfs/etc/wifi.sh: from .lectio/wifi.txt to the
# configuration of wpa_supplicant. Runs on the PC (make test): wifi.sh is
# sourced with WIFI_LIB=1, so nothing touches a network; Amazon's
# wpa_passphrase is replaced by fake_psk, which records what it was given.

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
pass=0 fail=0

KEY=$(printf 'ab%.0s' 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32)
fake_psk() {
	printf '%s\n%s\n' "$1" "$2" > "$T/args"
	printf 'network={\n\tssid="%s"\n\t#psk="%s"\n\tpsk=%s\n}\n' "$1" "$2" "$KEY"
}
no_psk() { return 1; }

# set apart: bash would undo assignments written in front of "."
WIFI_LIB=1
WIFI_PSK=fake_psk
. "$ROOT/rootfs/etc/wifi.sh"

# net TEXT: wifi.txt with TEXT (printf format) · conf: wifi_conf on it
net() { printf "$1" > "$T/wifi.txt"; }
conf() { wifi_conf "$T/wifi.txt" > "$T/out" 2> "$T/err"; }
has() { grep -qx "$1" "$T/out"; }
says() { grep -q "$1" "$T/err"; }

check() {
	name=$1; shift
	if ( "$@" ) > /dev/null 2>&1; then pass=$((pass + 1)); echo "  ok    $name"
	else fail=$((fail + 1)); echo "  FAIL  $name"; fi
}

echo "wifi_test (rootfs/etc/wifi.sh)"

wpa() {
	net 'ssid=Casa\npassword=segreta123\n'
	conf && has "	ssid=43617361" && has "	key_mgmt=WPA-PSK" && has "	psk=$KEY" &&
		has "ctrl_interface=/tmp/wifi/ctrl" && [ "$SSID" = Casa ]
}
check "Una rete WPA diventa SSID in esadecimale e chiave di wpa_passphrase" wpa

open_net() {
	net 'ssid=Biblioteca\n'
	conf && has "	key_mgmt=NONE" && ! grep -q psk "$T/out"
}
check "Senza password la rete è aperta" open_net

empty_pass() { net 'ssid=Biblioteca\npassword=\n'; conf && has "	key_mgmt=NONE"; }
check "Una password vuota vale come rete aperta" empty_pass

windows() {
	net '\357\273\277ssid=Casa\r\npassword=segreta123\r\n'
	conf && has "	ssid=43617361" && [ "$(sed -n 2p "$T/args")" = segreta123 ]
}
check "Fine riga di Windows e BOM UTF-8 non entrano nell'SSID né nella password" windows

odd_ssid() {
	net 'ssid=Casa "Rossi" #2 \303\250 \n'
	# C a s a ␠ " R o s s i " ␠ # 2 ␠ è ␠
	conf && has "	ssid=436173612022526f7373692220233220c3a820"
}
check "Virgolette, #, accenti e spazio finale dell'SSID restano esatti" odd_ssid

odd_pass() {
	net 'ssid=Casa\npassword= p"a#s\\s w=rd \n'
	conf && [ "$(sed -n 2p "$T/args")" = ' p"a#s\s w=rd ' ]
}
check "La password arriva intatta a wpa_passphrase, spazi compresi" odd_pass

comments() {
	net '# la rete di casa\n\nssid=Casa\n\n# fine\npassword=segreta123'
	conf && has "	ssid=43617361" && has "	psk=$KEY"
}
check "Commenti, righe vuote e ultima riga senza a capo vanno bene" comments

hexkey() {
	k=0123456789abcdef0123456789ABCDEF0123456789abcdef0123456789abcdef
	net "ssid=Casa\npassword=$k\n"
	rm -f "$T/args"
	conf && has "	psk=$k" && [ ! -f "$T/args" ]
}
check "Una chiave di 64 cifre esadecimali si usa così com'è" hexkey

short() { net 'ssid=Casa\npassword=corta\n'; ! conf && says "8 to 63"; }
check "Una password sotto gli 8 caratteri si ferma con una frase" short

long() {
	net "ssid=Casa\npassword=$(printf 'x%.0s' $(seq 64))\n"
	! conf && says "hex key"
}
check "64 caratteri non esadecimali si fermano" long

toolong() {
	net "ssid=$(printf 'x%.0s' $(seq 33))\npassword=segreta123\n"
	! conf && says "32 bytes"
}
check "Un SSID oltre i 32 byte si ferma" toolong

unknown() { net 'ssid=Casa\nPassword=segreta123\n'; ! conf && says "line 2"; }
check "Una riga sconosciuta si ferma e dice quale" unknown

no_ssid() { net 'password=segreta123\n'; ! conf && says "no ssid"; }
check "Senza ssid= si ferma" no_ssid

missing() { rm -f "$T/wifi.txt"; ! conf && says "missing"; }
check "Senza wifi.txt si ferma" missing

# the file as the Kindle writes it (wifi_txt_make in src/wifi.c), comments on top
from_kindle() {
	net '# Lectio: the Wi-Fi network for sending books (Home > Wi-Fi transfer).\n# Choose it on the Kindle (Menu on that screen), or write the network name\nssid=Caff\303\250 Rossi\npassword=pa=ss #1 \n'
	conf && has "	ssid=43616666c3a820526f737369" && [ "$(sed -n 1p "$T/args")" = "$(printf 'Caff\303\250 Rossi')" ] &&
		[ "$(sed -n 2p "$T/args")" = "pa=ss #1 " ]
}
check "Il wifi.txt scritto dal Kindle arriva uguale: =, #, spazi e lettere accentate" from_kindle

psk_fails() { net 'ssid=Casa\npassword=segreta123\n'; WIFI_PSK=no_psk; ! conf && says "wpa_passphrase"; }
check "Se wpa_passphrase non risponde si ferma" psk_fails

echo "  $pass ok, $fail failed"
[ $fail -eq 0 ]
