#!/bin/bash
# Runs on GitHub Actions (Linux). rockbox/build.sh WORK OUT
# Rockbox for the Droid Eris, as a folder to copy to the SD card: eris-player/ (program, C library, sound library)
# and .rockbox/ (codecs, fonts, themes). boot/player-init starts it. Fails if any step fails.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd); . "$ROOT/rockbox/versions"
W=$(readlink -m "$1"); OUT=$(readlink -m "$2"); mkdir -p "$W" "$OUT"
T=arm-linux-gnueabi; J=-j$(nproc)

echo "== sound library"
curl -fsSL --retry 3 -m 120 -o "$W/alsa.tar.bz2" "$ALSA_URL" || curl -fsSL --retry 3 -o "$W/alsa.tar.bz2" "$ALSA_URL2"
echo "$ALSA_SHA256  $W/alsa.tar.bz2" | sha256sum -c -
mkdir -p "$W/alsa"; tar xjf "$W/alsa.tar.bz2" -C "$W/alsa" --strip-components=1
( cd "$W/alsa" && ./configure -q --host=$T --prefix=/usr --with-configdir=/sd/eris-player/alsa --disable-python --disable-topology \
	--disable-ucm --disable-rawmidi --disable-hwdep --disable-seq --disable-alisp --disable-old-symbols --with-debug=no \
	CFLAGS="-Os -march=armv6 -marm -mfloat-abi=soft" && make -s $J && make -s DESTDIR="$W/alsaroot" install )
rm -f "$W"/alsaroot/usr/lib/*.la

echo "== rockbox"
R=$W/rockbox; rm -rf "$R"; git init -q "$R"
git -C "$R" fetch -q --depth 1 "$ROCKBOX_REPO" "$ROCKBOX_COMMIT"; git -C "$R" checkout -q FETCH_HEAD
git -C "$R" apply --whitespace=nowarn "$ROOT/rockbox/htc-eris.patch"
# the cross compiler looks here by itself
sudo cp -a "$W/alsaroot/usr/include/alsa" /usr/$T/include/; sudo cp -a "$W"/alsaroot/usr/lib/libasound.so* /usr/$T/lib/
mkdir -p "$W/rb"; cd "$W/rb"
"$R/tools/configure" --target=htceris --type=n --no-ccache
make -k $J > "$W/make.log" 2>&1 || { grep -nE 'error|undefined|Error' "$W/make.log" | head -60; tail -40 "$W/make.log"; exit 1; }
make zip >> "$W/make.log" 2>&1 || { tail -40 "$W/make.log"; exit 1; }
grep -c 'warning:' "$W/make.log" || true

echo "== folder for the SD card"
D=$OUT/sdcard; P=$D/eris-player; mkdir -p "$P/lib" "$P/alsa"
unzip -q rockbox.zip -d "$D"
$T-strip -o "$P/rockbox" rockbox.elf
echo "-- fonts: Inter (SIL Open Font License)"
gcc -O1 -w -DROCKBOX -o "$W/convttf" "$R/tools/convttf.c" $(pkg-config --cflags --libs freetype2) -lm
inter() { f=$(dpkg -L fonts-inter | grep -E "/Inter-$1\.(otf|ttf)$" | head -n 1); "$W/convttf" -p "$2" -c 1 -s 32 -l 8364 -o "$D/.rockbox/fonts/$3.fnt" "$f" > "$W/convttf.log" 2>&1 || { tail -5 "$W/convttf.log"; false; }; }
inter Regular 14 eris-small; inter SemiBold 18 eris-row; inter Bold 22 eris-big; inter SemiBold 24 eris-menu; ls -l "$D"/.rockbox/fonts/eris-*
cp "$(dpkg -L fonts-inter | grep -i copyright)" "$P/Inter-license.txt"
L=/usr/$T/lib
echo "-- Bluetooth"
NOTEST=1 bash "$ROOT/rockbox/bt/build.sh" "$W/bt" "$W/bt-out"; cp "$W/bt-out/eris-bt" "$ROOT/rockbox/bt/bt.sh" "$W/bt-out/sbc-license.txt" "$P/"
mkdir -p "$P/firmware/ti-connectivity"; cp "$W/bt-out/TIInit_5.3.53.bts" "$P/firmware/ti-connectivity/"
echo "-- Wi-Fi"
NOTEST=1 bash "$ROOT/rockbox/net/build.sh" "$W/net" "$W/net-out"; cp "$W/net-out/"* "$ROOT/rockbox/net/net.sh" "$P/"
cp -L $L/ld-linux.so.3 "$P/"; cp -L $L/{libc.so.6,libm.so.6,libdl.so.2,libpthread.so.0,librt.so.1,libasound.so.2} "$P/lib/"
# gcc's helper library, if anything asks for it
cp -L "$(readlink -f "$($T-gcc -print-file-name=libgcc_s.so.1)")" "$P/lib/libgcc_s.so.1"
$T-strip "$P"/lib/libasound.so.2
cp -r "$W/alsaroot"/sd/eris-player/alsa/. "$P/alsa/" 2>/dev/null || cp -r "$W/alsa/src/conf/alsa.conf" "$P/alsa/"
echo "-- every library the programs ask for must be there"
bad=0; for f in "$P/rockbox" "$P"/lib/* "$D"/.rockbox/codecs/*; do
	for n in $($T-readelf -d "$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
		[ -e "$P/lib/$n" ] || [ "$n" = ld-linux.so.3 ] || { echo "$f needs $n"; bad=1; }
	done
	# the phone is an ARMv6: no Thumb-2 or later code, no floating point unit
	$T-readelf -A "$f" 2>/dev/null | grep -E 'Tag_CPU_arch: v[789]|Tag_ABI_VFP_args' && { echo "$f is for a newer processor"; bad=1; }
done; [ $bad = 0 ]
( cd "$D" && find . -type f | sort | xargs -d '\n' sha256sum > "$OUT/SDCARD-FILES.txt" )
( cd "$D" && zip -qr "$OUT/eris-player-sdcard.zip" . )
( cd "$OUT" && sha256sum eris-player-sdcard.zip SDCARD-FILES.txt > SHA256SUMS )
echo "== the player on a stand-in phone"; r=0; $T-nm -n rockbox.elf > "$OUT/rockbox.map.txt"; bash "$ROOT/rockbox/test/run.sh" "$D" "$W" "$OUT" || { echo 'the player does NOT run'; r=1; }
rm -rf "$D"; ls -l "$OUT"; echo "$(grep -c . "$OUT/SDCARD-FILES.txt") files for the card"
exit $r
