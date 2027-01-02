#!/bin/bash
# Runs on GitHub Actions (Linux). rockbox/net/build.sh WORK OUT: builds wpa_supplicant and eris-net for the phone and tests eris-net
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); W=$(readlink -m "$1"); OUT=$(readlink -m "$2"); mkdir -p "$W/nl" "$W/wpa" "$OUT"
CC="arm-linux-gnueabi-gcc -march=armv6 -marm -mfloat-abi=soft"
get() { curl -fsSL --retry 3 -m 90 -o "$W/$1" "$2" && echo "$3  $W/$1" | sha256sum -c -; }
build() { local o=$1; shift; "$@" -O2 -Wall -Wextra -Werror -Wno-format-truncation -DPAGE="\"$HERE/page.html\"" -static -s -pthread -o "$o" "$HERE/eris-net.c" "$HERE/web.c"; }
build "$OUT/eris-net" $CC; build "$W/eris-net-pc" gcc     # first: quick to fail
get nl.tar.gz https://github.com/thom311/libnl/releases/download/libnl3_11_0/libnl-3.11.0.tar.gz 2a56e1edefa3e68a7c00879496736fdbf62fc94ed3232c0baba127ecfa76874d
get wpa.tar.gz https://w1.fi/releases/wpa_supplicant-2.11.tar.gz 912ea06f74e30a8e36fbb68064d6cdff218d8d591db0fc5d75dee6c81ac7fc0a
tar xzf "$W/nl.tar.gz" -C "$W/nl" --strip-components=1; tar xzf "$W/wpa.tar.gz" -C "$W/wpa" --strip-components=1
( cd "$W/nl"; ./configure -q --host=arm-linux-gnueabi --prefix="$W/root" --disable-shared --enable-static --disable-cli CC="$CC" CFLAGS="-Os -w"
	make -s -j"$(nproc)" install ) > "$W/nl.log" 2>&1 || { tail -20 "$W/nl.log"; exit 1; }
cat > "$W/wpa/wpa_supplicant/.config" <<'E'
CONFIG_DRIVER_NL80211=y
CONFIG_LIBNL32=y
CONFIG_CTRL_IFACE=y
CONFIG_BACKEND=file
CONFIG_TLS=internal
CONFIG_INTERNAL_LIBTOMMATH=y
CONFIG_NO_CONFIG_BLOBS=y
CONFIG_NO_ROAMING=y
E
make -s -C "$W/wpa/wpa_supplicant" -j"$(nproc)" CC="$CC" LIBNL_INC="$W/root/include/libnl3" EXTRA_CFLAGS="-Os -w" LDFLAGS="-static -s -L$W/root/lib" wpa_supplicant > "$W/wpa.log" 2>&1 || { tail -30 "$W/wpa.log"; exit 1; }
cp "$W/wpa/wpa_supplicant/wpa_supplicant" "$OUT/"; cp "$W/wpa/COPYING" "$OUT/wpa_supplicant-license.txt"; cp "$W/nl/COPYING" "$OUT/libnl-license.txt"
for f in "$OUT/eris-net" "$OUT/wpa_supplicant"; do
	arm-linux-gnueabi-readelf -A "$f" | grep -E 'Tag_CPU_arch: v[789]|Tag_ABI_VFP_args' && { echo "$f is for a newer processor"; exit 1; }; done
qemu-arm -cpu arm1136 "$OUT/wpa_supplicant" -v | head -1
ls -l "$OUT"; sh -n "$HERE/net.sh"
[ -n "${NOTEST:-}" ] && exit
python3 "$HERE/test.py" "$W/t-pc" 8081 "$W/eris-net-pc" > "$W/t1" 2>&1 & a=$!; python3 "$HERE/test.py" "$W/t-arm" 8082 qemu-arm -cpu arm1136 "$OUT/eris-net" > "$W/t2" 2>&1 & b=$!; r=0; wait $a || r=1; wait $b || r=1; echo "== PC"; cat "$W/t1"; echo "== ARM"; cat "$W/t2"; exit $r
