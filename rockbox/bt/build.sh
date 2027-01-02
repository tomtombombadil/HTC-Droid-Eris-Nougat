#!/bin/bash
# Runs on GitHub Actions (Linux). rockbox/bt/build.sh WORK OUT: builds eris-bt for the phone and lets it play to pretended headphones
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); W=$(readlink -m "$1"); OUT=$(readlink -m "$2"); mkdir -p "$W/sbc" "$OUT"
V=2.1; SUM=426633cabd7c798236443516dfa8335b47e004b0ef37ff107e0c7ead3299fcc2
curl -fsSL --retry 3 -m 60 -o "$W/sbc.tar.xz" https://www.kernel.org/pub/linux/bluetooth/sbc-$V.tar.xz
echo "$SUM  $W/sbc.tar.xz" | sha256sum -c -
tar xJf "$W/sbc.tar.xz" -C "$W/sbc" --strip-components=1
build() { local out=$1; shift; "$@" -O2 -Wall -Wextra -Wno-sign-compare -Werror -I"$W/sbc" -c -o "$out.1.o" "$HERE/eris-bt.c"; "$@" -O2 -Wall -Wextra -Werror -I"$W/sbc" -c -o "$out.2.o" "$HERE/a2dp.c"; "$@" -O2 -Wall -Wextra -Werror -c -o "$out.3.o" "$HERE/avrcp.c"
	for f in sbc sbc_primitives sbc_primitives_armv6 sbc_primitives_neon sbc_primitives_mmx sbc_primitives_sse sbc_primitives_iwmmxt; do "$@" -O2 -w -c -o "$out.$f.o" "$W/sbc/sbc/$f.c"; done
	"$@" -static -s -pthread -o "$out" "$out".*.o; }
build "$OUT/eris-bt" arm-linux-gnueabi-gcc -march=armv6 -marm -mfloat-abi=soft & a=$!
build "$W/eris-bt-pc" gcc -g & b=$!; wait $a; wait $b
arm-linux-gnueabi-readelf -A "$OUT/eris-bt" | grep -E 'Tag_CPU_arch: v[789]|Tag_ABI_VFP_args' && { echo "for a newer processor"; exit 1; }
# What the kernel's driver sends to the chip at the start. HTC's script is not used: with its patches the chip (ROM 5.3.53) dies as soon as pairing
# or a known key needs the cipher. The one command here turns the chip's own sleep mode off (HCILL_SLEEP_MODE, 0xfd0c).
{ printf 'BTSB\1\0\0\0'; head -c 24 /dev/zero; printf '\1\0\15\0\1\14\375\11\0\0\0\377\377\377\0\0\0'; } > "$OUT/TIInit_5.3.53.bts"
cp "$W/sbc/COPYING.LIB" "$OUT/sbc-license.txt"; rm -f "$OUT"/*.o; ls -l "$OUT"
[ -n "${NOTEST:-}" ] && exit
python3 "$HERE/test.py" "$W/t-pc" "$W/eris-bt-pc" & a=$!; python3 "$HERE/test.py" "$W/t-arm" qemu-arm -cpu arm1136 "$OUT/eris-bt" & b=$!; r=0; wait $a || r=1; wait $b || r=1; exit $r
