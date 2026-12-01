#!/bin/sh
# Tests for guard() in scripts/flash.sh: which writes it lets through before
# USB recovery is verified. Runs on the PC (make test): flash.sh is sourced
# with FLASH_LIB=1, so nothing is re-run from RAM and nothing is flashed.
# Each case runs in a subshell, because die() exits.

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
pass=0 fail=0

# a layout like the real one; RECOVERY_VERIFIED comes from each case
load() {
	IN_RAM=1 DIR="$ROOT/scripts" FLASH_LIB=1 . "$ROOT/scripts/flash.sh"
	RECOVERY_VERIFIED=$1
}

# ok "name" CMD...: CMD must succeed · no "name" CMD...: CMD must stop
ok() {
	name=$1; shift
	if ( "$@" ) >/dev/null 2>&1; then pass=$((pass + 1)); echo "  ok    $name"
	else fail=$((fail + 1)); echo "  FAIL  $name"; fi
}
no() {
	name=$1; shift
	if ( "$@" ) >/dev/null 2>&1; then fail=$((fail + 1)); echo "  FAIL  $name"
	else pass=$((pass + 1)); echo "  ok    $name"; fi
}

g() { load "$1"; shift; guard "$@"; }

echo "flash_test (scripts/flash.sh)"
load 0
end=$((DIAGS_KERNEL_OFFSET + DIAGS_KERNEL_LEN))

ok "Il sistema si scrive su p1" g 0 "$ROOTFS_PART" 0 1048576
ok "Il sistema diags si scrive su p2" g 0 "$DIAGS_PART" 0 "$DIAGS_PART_LEN"
ok "Il kernel diags si scrive nel suo spazio" g 0 "$DISK" "$DIAGS_KERNEL_OFFSET" "$DIAGS_KERNEL_LEN"
no "U-boot resta chiuso finché il ripristino USB non è provato" g 0 "$DISK" 1024 65536
no "Il kernel di Amazon resta chiuso finché il ripristino USB non è provato" g 0 "$DISK" "$MAIN_KERNEL_OFFSET" 4096
no "Un kernel diags troppo grande per il suo spazio si ferma" g 0 "$DISK" "$DIAGS_KERNEL_OFFSET" $((DIAGS_KERNEL_LEN + 512))
no "Dopo lo spazio del kernel diags non si scrive" g 0 "$DISK" "$end" 512
no "Il disco USB dell'utente non si scrive mai" g 1 /dev/mmcblk0p4 0 512
no "Senza RECOVERY_VERIFIED in layout.env u-boot resta chiuso" g "" "$DISK" 1024 512
ok "Con il ripristino USB provato u-boot si può scrivere" g 1 "$DISK" 1024 65536

# put() must stop before dd touches the "disk"
printf 'untouched' > "$T/disk"
head -c 512 /dev/zero > "$T/img"
put_on_file() { load 0; DISK=$T/disk; DIAGS_KERNEL_OFFSET=1048576; put "$T/img" "$DISK" 0; }
no "Una scrittura rifiutata non tocca il disco" put_on_file
ok "Il disco è rimasto com'era" test "$(cat "$T/disk")" = untouched

echo "  $pass ok, $fail failed"
[ $fail -eq 0 ]
