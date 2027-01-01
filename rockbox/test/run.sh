#!/bin/bash
# rockbox/test/run.sh SDCARD_FOLDER WORK OUT: starts the finished player in an ARM emulator with the stand-ins of shim.c, taps and
# presses keys, and saves pictures of its screen. Fails if the player ends or draws nothing.
set -u
D=$(readlink -f "$1"); W=$2; OUT=$3/screens; HERE=$(cd "$(dirname "$0")" && pwd); T=arm-linux-gnueabi; E=/tmp/eris
mkdir -p "$OUT" $E/ps/battery $E/ps/usb "$W/root/lib"; cp "$D/eris-player/ld-linux.so.3" "$W/root/lib/"
echo Charging > $E/ps/battery/status; echo 4012000 > $E/ps/battery/voltage_now; echo 83 > $E/ps/battery/capacity; echo 1 > $E/ps/usb/online
head -c 307200 /dev/zero > $E/fb.raw; rm -f $E/event0 $E/rates.txt; mkfifo $E/event0
python3 "$HERE/tones.py" make "$D/Music" || exit 1
sudo ln -sfn "$D" /sd
$T-gcc -march=armv6 -marm -mfloat-abi=soft -shared -fPIC -O1 -w -U_FILE_OFFSET_BITS -U_TIME_BITS -o "$W/shim.so" "$HERE/shim.c" -ldl -lasound || exit 1
qemu-arm -cpu arm1136 -L "$W/root" -E LD_LIBRARY_PATH=/sd/eris-player/lib -E LD_PRELOAD="$W/shim.so" -E HOME=/tmp \
	-E ALSA_CONFIG_PATH=/sd/eris-player/alsa/alsa.conf -E ALSA_CONFIG_DIR=/sd/eris-player/alsa /sd/eris-player/rockbox > "$OUT/player.log" 2>&1 < /dev/null &
Q=$!
exec 9<>$E/event0
# press and release come from one process: a slow machine must not turn a short press into a long one
ev() { python3 -c 'import struct,sys,time
for part in " ".join(sys.argv[1:]).split("/"):
    a=list(map(int,part.split())); sys.stdout.buffer.write(b"".join(struct.pack("<IIHHi",0,0,*a[i:i+3]) for i in range(0,len(a),3))); sys.stdout.buffer.flush(); time.sleep(0.12)' "$@" >&9; }
tap() { ev 3 57 5 3 53 $(($1 * 2)) 3 54 $(($2 * 2)) 1 330 1 0 0 0 / 3 57 -1 1 330 0 0 0 0; }
key() { ev 1 $1 1 0 0 0 / 1 $1 0 0 0 0; }
shot() { sleep "$2"; python3 "$HERE/fb2png.py" $E/fb.raw "$OUT/$1.png"; }
shot 1-start 12
key 217; key 217; shot 2-search-key-twice 2	# next line, twice
key 139; shot 3-menu-key 2			# back up one
tap 100 70; shot 4-tap 4
key 158; shot 5-back 3
key 28; key 231; shot 6-call-key 5
key 115; shot 7-volume-up 1
key 217; key 231; shot 8-music-folder 3
key 231; shot 9-playing 4			# first song, the others follow by themselves
shot 10-later 10
sleep 3; key 114; shot 11-fourth 1; sleep 12; key 114; shot 12-end 1	# a key keeps the screen lit
alive=1; kill -0 $Q 2>/dev/null || { alive=0; wait $Q; echo "the player ended by itself with $?"; }
kill -9 $Q 2>/dev/null; sudo rm -f /sd
echo "-- what it printed"; head -60 "$OUT/player.log"
python3 "$HERE/tones.py" check $E; sound=$?
[ $alive = 1 ] && [ $sound = 0 ] && [ "$(ls "$OUT"/*.png | wc -l)" = 12 ] && [ "$(md5sum "$OUT"/*.png | cut -d' ' -f1 | sort -u | wc -l)" -ge 3 ]
