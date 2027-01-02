#!/bin/bash
# Runs on GitHub Actions (Linux). ci/build-kernel.sh KERNEL_SRC WORK OUT
# KERNEL_SRC: a clean heronougat-kernel checkout at the tag in ci/versions. Applies patches/, builds the test and the
# release kernel, busybox and the test boot image. Fails if any step or check fails.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd); . "$ROOT/ci/versions"
K=$(readlink -f "$1"); W=$(readlink -m "$2"); OUT=$(readlink -m "$3"); mkdir -p "$W" "$OUT/modules"
BUILD=${BUILD_NAME:-local}; J=-j$(nproc)

[ "$(git -C "$K" rev-parse HEAD)" = "$KERNEL_COMMIT" ] || { echo "kernel source is not $KERNEL_COMMIT" >&2; exit 1; }
git -C "$K" -c user.name=ci -c user.email=ci@localhost am -q "$ROOT"/patches/*.patch
echo "#define HERO_CRUMB_BUILD \"$BUILD\"" > "$K/arch/arm/mach-msm7x00/hero_crumb_build.h"

echo "== touch decode against HTC's arithmetic"
gcc -O2 -Wall -I "$K/drivers/input/touchscreen" -o "$W/melfas-test" "$ROOT/tests/melfas-decode/test.c"
"$W/melfas-test"

# every option asked for in a defconfig must be in the result (a dropped one once left the screen without text)
cfgcheck() {
	local l k bad=0
	while read -r l; do case "$l" in
		CONFIG_*) grep -qxF -- "$l" "$2" || { echo "option dropped: $l"; bad=1; } ;;
		"# CONFIG_"*" is not set") k=${l#\# }; k=${k%% *}; ! grep -q "^$k=" "$2" || { echo "option still on: $k"; bad=1; } ;;
	esac; done < "$1"
	return $bad
}
CFG=$K/arch/arm/configs
mk() { local o=$1; shift; make -s -C "$K" O="$W/$o" ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- "$@"; }
echo "== test kernel";    mk test desirec_test_defconfig; cfgcheck "$CFG/desirec_test_defconfig" "$W/test/.config"; mk test $J zImage dtbs
echo "== release kernel"; mk rel desirec_defconfig; cfgcheck "$CFG/desirec_defconfig" "$W/rel/.config"; mk rel $J zImage dtbs modules
mk rel INSTALL_MOD_PATH="$W/modroot" INSTALL_MOD_STRIP=1 modules_install
find "$W/modroot" -name '*.ko' -exec cp {} "$OUT/modules/" \;

for f in init player-init; do sh -n "$ROOT/boot/$f"; done
echo "== busybox"
curl -fsSL --retry 3 -o "$W/busybox.tar.bz2" "$BUSYBOX_URL" || curl -fsSL --retry 3 -o "$W/busybox.tar.bz2" "$BUSYBOX_URL2"
echo "$BUSYBOX_SHA256  $W/busybox.tar.bz2" | sha256sum -c -
mkdir -p "$W/bb"; tar xjf "$W/busybox.tar.bz2" -C "$W/bb" --strip-components=1
cp "$ROOT/boot/busybox.config" "$W/bb/.config"
(yes "" || true) | make -s -C "$W/bb" ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- oldconfig >/dev/null
make -s -C "$W/bb" $J ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- EXTRA_CFLAGS=-march=armv5te busybox 2>&1 | grep -v warning | tail -3

DTB=arch/arm/boot/dts/qcom/msm7600-desirec.dtb
python3 "$ROOT/boot/pack_eris.py" "$W/test/arch/arm/boot/zImage" "$W/test/$DTB" "$ROOT/boot/init" "$W/bb/busybox" \
	"$OUT/eris-test-boot.img" "$BUILD"
# the music player: same kernel, another init, and a start animation instead of the kernel's text (loglevel=1: only a panic shows). life=0: no forced restart; the log says which speed the CPU runs at.
# hero_suspend.mode=1: a sleeping player has the processor's power cut
arm-linux-gnueabi-gcc -Os -marm -march=armv6 -nostdlib -static -ffreestanding -fno-stack-protector -fno-pie -no-pie -Wall -s -Wl,--build-id=none "$ROOT/boot/splash/splash.c" -lgcc -o "$W/splash"; ls -l "$W/splash"
python3 "$ROOT/boot/pack_eris.py" "$W/test/arch/arm/boot/zImage" "$W/test/$DTB" "$ROOT/boot/player-init" "$W/bb/busybox" \
	"$OUT/eris-player-boot.img" "$BUILD" msm7k_audio.enable=1 hero_crumb.life=0 hero_acpu.enable=1 hero_battery.smem_cable=1 ci_hdrc_hero.vbus_follow=1 hero_suspend.mode=1 \
	hci_uart.ti_off=1 firmware_class.path=/sd/eris-player/firmware \
	loglevel=1 vt.global_cursor_default=0 file:bin/splash="$W/splash"
cp "$W/rel/arch/arm/boot/zImage" "$OUT/zImage"; cp "$W/rel/$DTB" "$OUT/eris.dtb"
cp "$W/rel/System.map" "$OUT/System.map"; cp "$W/test/System.map" "$OUT/System.map.test"
cp "$W/rel/.config" "$OUT/config"; cp "$W/modroot"/lib/modules/*/modules.dep "$OUT/"
( cd "$OUT" && find . -type f ! -name SHA256SUMS | sort | xargs sha256sum > SHA256SUMS )
ls -l "$OUT"; echo "$(ls "$OUT/modules" | wc -l) modules"
