#!/bin/bash
# rockbox/test/run.sh SDCARD_FOLDER WORK OUT: starts the finished player in an ARM emulator with the stand-ins of shim.c, taps and
# presses keys, and saves pictures of its screen. Fails if the player ends or draws nothing.
set -u
D=$(readlink -f "$1"); W=$2; OUT=$3/screens; HERE=$(cd "$(dirname "$0")" && pwd); T=arm-linux-gnueabi; E=/tmp/eris
# in memory: the stand-in sound card writes a file after every bite, and a slow disk would hold up the thread it times
rm -rf $E; mkdir -p /dev/shm/eris; ln -sfn /dev/shm/eris $E
mkdir -p "$OUT" $E/ps/battery $E/ps/usb "$W/root/lib"; cp "$D/eris-player/ld-linux.so.3" "$W/root/lib/"
echo Charging > $E/ps/battery/status; echo 4012000 > $E/ps/battery/voltage_now; echo 83 > $E/ps/battery/capacity; echo 1 > $E/ps/usb/online
rm -rf /tmp/bt /tmp/bt.log /tmp/bt.lock $E/bt.*; cp "$D/eris-player/eris-bt" "$W/eris-bt.real"; install -m 755 "$HERE/fake-bt.py" "$D/eris-player/eris-bt"
rm -rf /tmp/net /tmp/net.log $E/net*; printf "exec python3 %s \$1\n" "$HERE/fake-net.py" > "$D/eris-player/net.sh"
head -c 307200 /dev/zero > $E/fb.raw; rm -f $E/event0 $E/rates.txt $E/plug $E/slept $E/stall; mkfifo $E/event0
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
ball() { ev 2 1 $1 0 0 0; }			# 1 = one line down
hold() { ev 3 57 5 3 53 $(($1 * 2)) 3 54 $(($2 * 2)) 1 330 1 0 0 0; sleep 0.9; ev 3 57 -1 1 330 0 0 0 0; }	# a long press
drag() { ev 3 57 5 3 53 $(($1 * 2)) 3 54 $(($2 * 2)) 1 330 1 0 0 0 / 3 54 $(($2 + ($3 - $2) / 2)) 0 0 0 / 3 54 $(($3 * 2)) 0 0 0 / 3 57 -1 1 330 0 0 0 0; }
shot() { sleep "$2"; python3 "$HERE/fb2png.py" $E/fb.raw "$OUT/$1.png"; }
songs() { key 172; sleep 0.5; tap 100 75; sleep 0.5; tap 100 302; }		# Home, Music, Songs
# the songs by title: 1 (wav), Apple (flac), Middle (opus), Zebra (mp3), Über allem (ogg)
shot 01-start 14
# rows are 60 high, the first one starts at 32
tap 100 75; shot 02-music 2; add=$(head -c 224000 $E/fb.raw | tail -c 172800 | md5sum)	# row 1: Music
tap 100 228; shot 03-albums 3			# row 4: Albums
tap 100 56; shot 04-album 3			# the first one
key 158; key 139; ball 1; shot 05-back-twice 2	# Back, Menu, one line down
key 102; tap 100 75; tap 100 60; shot 06-covers 4	# Home, Music, Covers
key 172; tap 100 242; shot 07-settings 2
tap 100 182; shot 08-equalizer 2
tap 100 104; shot 09-more-bass 2; tap 100 56; key 158
songs; shot 10-songs 2
tap 100 56; shot 11-now-playing 4		# the others follow by themselves
key 115; shot 12-volume 1
shot 13-later 3
touch $E/stall; sleep 3; hung=1; [ -e $E/stall ] && hung=0	# the screen hangs 0.6 s in the middle of a song: nobody may hear that
key 158; shot 14-mini-player 2
key 172; shot 15-home-playing 2
page() { head -c 224000 $E/fb.raw | tail -c 172800 | md5sum; }	# the middle of the screen: no battery, no clock
tap 100 75; tap 100 362; shot 16-add-music 2; key 172
sleep 16; key 158; shot 17-end 1		# a key keeps the screen lit
# playlists: hold a song, make a new one with the keyboard, add a whole album to it, take one song out
edit=1; bad() { echo "$1"; edit=0; }; M=$D/Music; has() { [ "$(tr -d '\r' < "$M/Playlists/Hi.m3u8" 2>/dev/null | tr '\n' '|')" = "$1" ] || { bad "Hi.m3u8 is not $1:"; cat "$M/Playlists/Hi.m3u8"; }; }
songs; sleep 1; hold 100 182; shot 21-hold 1; tap 100 412; shot 22-add-to 2; tap 100 56; sleep 1	# Middle; Add to Playlist; New Playlist
tap 176 350; tap 240 298; shot 23-keyboard 1; tap 270 454; shot 24-added 1; has "../Grün/5.opus|"			# H i Done
key 172; tap 100 75; tap 100 228; hold 100 56; tap 100 412; sleep 1; shot 25-lists 0; tap 100 182; sleep 1; has "../Grün/5.opus|../First Light/2.mp3|../First Light/3.flac|"
key 172; tap 100 75; tap 100 116; shot 26-playlists 1; tap 100 56; shot 27-evening 1; key 158; tap 100 104; sleep 1
hold 100 104; shot 28-hold-in-list 1; tap 100 412; shot 29-taken-out 1; has "../Grün/5.opus|../First Light/3.flac|"
key 172; tap 100 75; tap 100 302; sleep 1; lists=$(cat "$M/Playlists/Hi.m3u8" | md5sum); echo 1800 > $E/stall; ball 1; sleep 0.2; hold 100 182; sleep 2; tap 100 412; sleep 1; tap 100 182; sleep 1	# held while the screen hangs: Hi has another song now
[ "$(cat "$M/Playlists/Hi.m3u8" | md5sum)" = "$lists" ] && bad "a hold was taken for a tap"
# dark, and removing: the question first, then only what was chosen goes
key 172; tap 100 242; tap 100 362; shot 30-settings-dark 1; key 172; shot 31-home-dark 1; tap 100 75; shot 32-music-dark 1; tap 100 410; shot 33-remove-dark 1
tap 100 242; sleep 1; shot 34-remove-songs 0; tap 300 56; shot 35-question 1; tap 80 426; sleep 1; [ -e "$M/Loose/1.wav" ] || bad "Cancel removed it"
tap 300 56; sleep 1; tap 240 426; shot 36-removed 2; [ -e "$M/Loose" ] && bad "1.wav or its folder is still there"
key 158; tap 100 182; sleep 1; tap 300 104; sleep 1; tap 240 426; sleep 2; shot 37-album-removed 0; [ -e "$M/Grün/4.ogg" ] && bad "the album is still there"
for f in "First Light/2.mp3" "First Light/3.flac" Evening.m3u Playlists/Hi.m3u8 "Grün/cover.jpg"; do [ -e "$M/$f" ] || bad "$f is gone, too"; done
key 172; tap 100 242; tap 100 362; sleep 1; key 172
touch $E/plug; sleep 2; rm $E/plug; sleep 2	# headphones in and out again
# the lock: a tap on the power key, and then only another one helps; dark by itself: a touch lights the screen and does nothing else
lock=1; lit() { [ $(head -c 307200 $E/fb.raw | tr -d '\0' | wc -c) -gt 1000 ]; }
want() { if lit; then is=lit; else is=dark; fi; [ $is = $1 ] || { echo "screen $is, not $1: $2"; lock=0; }; }
key 172; sleep 1; want lit "before the lock"; key 107; sleep 2; want dark "power tapped"
tap 100 75; key 158; key 115; ball 1; sleep 2; want dark "locked, touched"
key 107; sleep 2; want lit "power tapped again"; shot 18-unlocked 0
for i in $(seq 90); do lit || break; sleep 1; done; echo "dark by itself after $i s"; want dark "left alone"; sleep 1
t=$(date +%s%N); tap 100 75; for i in $(seq 60); do lit && break; sleep 0.05; done; echo "lit $((($(date +%s%N) - t) / 1000000)) ms after the touch"; sleep 2; want lit "touched"; shot 19-touched 0
[ "$(page)" = "$add" ] && { echo "the touch that lit the screen also pressed a row"; lock=0; }
tap 100 75; shot 20-touched-again 2; [ "$(page)" = "$add" ] || { echo "the second touch did not press the row"; lock=0; }
# a locked phone really switches its screen off (4, not only dark = 1), also with the light "always on": it drained the battery in one night
key 172; tap 100 242; sleep 1
for i in 1 2 3 4; do
	tap 100 434; sleep 0.5; shot 61-light-$i 0; key 107; sleep 5; b=$(cat $E/blank); echo "light setting $i, locked: blank $b"
	[ "$b" = 4 ] || { echo "the screen stayed on in the dark"; lock=0; }
	key 107; sleep 1.5; want lit "unlocked, light setting $i"
done
# deep sleep: never with a cable; without one soon after the lock, and again after a wake-up that no key caused
echo 'tries 1 slept 1 ret 0 collapsed 1 exit 0 reason 0x8 pin -1' > $E/last
slept() { stat -c %s $E/slept 2>/dev/null || echo 0; }
[ $(slept) = 0 ] || { echo "it slept with the cable in"; lock=0; }
key 172; sleep 1; echo 0 > $E/ps/usb/online; echo Discharging > $E/ps/battery/status; sleep 3
[ $(slept) = 0 ] || { echo "it slept with the screen lit"; lock=0; }
key 107; sleep 1; [ $(slept) = 0 ] || { echo "it slept at once"; lock=0; }
sleep 8; n=$(slept); [ $n -ge 6 ] || { echo "locked, no cable, and it did not sleep twice"; lock=0; }; echo "slept $((n / 3)) times in 8 s"
want dark "woken by no key"; echo 1 > $E/ps/usb/online; key 107; sleep 2; want lit "power tapped after sleep"
# the power key ends a deep sleep, and nothing else tells the player: its tap was over too soon
key 107; sleep 1; echo 0 > $E/ps/usb/online; sleep 5; want dark "asleep"; m=$(slept)
last() { echo "tries 1 slept 1 ret 0 collapsed 1 exit 0 reason $1 pin $2 pending 0x0 time_ms 9" > $E/last.new; mv $E/last.new $E/last; }
last 0x4 31; sleep 3; want dark "locked, and another key ended the sleep"; [ $(slept) -gt $m ] || { echo "another key kept it from sleeping"; lock=0; }
last 0x4 20; sleep 3; want lit "the power key ended the sleep"; last 0x8 -1
m=$(slept); sleep 3; want lit "3 s after that"; [ $(slept) = $m ] || { echo "it slept with the screen lit"; lock=0; }
key 107; sleep 1; want dark "locked again"; echo 1 > $E/ps/usb/online; key 107; sleep 2; want lit "unlocked at the end"
# Bluetooth: switch it on, find the speaker, pair, play to it without the phone making a sound, lose it, and have it come back by itself
blue=1; no() { echo "Bluetooth: $1"; blue=0; }; size() { stat -c %s $E/$1 2>/dev/null || echo 0; }
key 172; tap 100 242; tap 100 122; tap 100 242; shot 38-bluetooth-off 1;	# repeat all: the songs are only seconds long
 tap 100 56; shot 39-speaker-found 7; grep -q "order scan" $E/bt.txt || no "it did not search by itself"
tap 100 182; shot 40-connected 4; grep -q "order pair 11:22" $E/bt.txt || no "no order to pair"
card=$(size sound.raw); songs; sleep 1; tap 100 56; sleep 2; a=$(size bt.raw); sleep 4; b=$(size bt.raw); shot 41-playing-on-bluetooth 0
echo "Bluetooth: $(((b - a) * 10 / 1764)) ms of music in 4 s"; [ $((b - a)) -gt 620000 ] && [ $((b - a)) -lt 800000 ] || no "the music does not run at its speed"
key 115; echo 600 > $E/stall; sleep 2; key 107; sleep 2; key 107; sleep 1
[ $(size sound.raw) = $card ] || no "the phone played, too"; grep GAP $E/bt.txt && no "gaps"
press() { printf $1 > $E/key.new; mv $E/key.new $E/bt-key; }		# a button on the speaker
press p; sleep 6; grep -q "^rest" $E/bt.txt || no "pause on the speaker did not stop it"; c=$(size bt.raw); press p; sleep 2; [ $(size bt.raw) -gt $((c + 200000)) ] || no "the same button did not go on"
press n; sleep 2; grep -q "^order playing" $E/bt.txt && grep -q "^order paused" $E/bt.txt || no "the speaker was not told"; [ "$(grep -c "button on the speaker" "$OUT/player.log")" = 3 ] || no "three buttons, not seen"
touch $E/bt-gone; sleep 3; shot 42-speaker-gone 0; [ $(tail -c +$((card + 1)) $E/sound.raw | tr -d "\0" | wc -c) = 0 ] || no "the phone went on aloud when the speaker was gone"
sleep 7; grep -q "order connect 11:22" $E/bt.txt || no "it did not come back"; c=$(size bt.raw); key 231; sleep 3; [ $(size bt.raw) -gt $((c + 300000)) ] || no "no music after it came back"; key 231
key 172; tap 100 242; tap 100 242; hold 100 182; shot 43-bluetooth-hold 1; tap 100 450; sleep 1; grep -q "order forget" $E/bt.txt || no "not forgotten"
shot 44-forgotten 0; tap 100 56; shot 45-bluetooth-off-again 6; grep -q "order quit" $E/bt.txt && [ -e /tmp/bt/off ] || no "it did not switch off"
# Wi-Fi: Music > Add Music > Over Wi-Fi; pick the network, type its password, a song comes in and is in the library afterwards
air=1; no() { echo "Wi-Fi: $1"; air=0; }
key 102; tap 100 75; tap 100 362; tap 100 56; shot 46-networks 4; tap 100 122; shot 47-password 2
type() { for k in "$@"; do tap ${k%,*} ${k#*,}; done; }		# Pass-word1: the key on the lower left goes abc > ABC > signs > abc
type 30,450 304,298 30,450 30,450 16,350 48,350 48,350 304,350 48,298 272,298 112,298 80,350 16,246; shot 48-typed 1; tap 270 450
shot 49-address 3; grep -qx "join 486f6d65 Pass-word1" $E/net.txt || no "the password did not arrive as typed"; shot 50-song-arrives 3; shot 51-song-there 4
key 158; sleep 5; tail -n 2 $E/net.txt | grep -q off || no "still on after leaving the page"
grep -q "A song that came by air" $D/.rockbox/eris-library* || no "the song is not in the library"
key 102; sleep 1; tap 90 22; shot 52-by-the-sign 5; tap 253 22; shot 53-bluetooth-sign 2; key 172; sleep 3; [ "$(grep -c "^off" $E/net.txt)" = 2 ] || no "on and off twice"; cat $E/net.txt
# typed search: the Search key, two letters, the best match plays; then all matches as a list. And the volume limit
seek=1; no() { echo "search: $1"; seek=0; }
key 217; sleep 1; tap 16 350; tap 304 298; shot 54-search 1; tap 100 125; shot 55-found-plays 3; key 158; sleep 1	# a p
tap 304 402; tap 304 402; tap 16 350; tap 272 350; sleep 1; tap 270 454; shot 56-search-list 1			# rubbed out; a l, Show
grep "^search" "$OUT/player.log"; grep -q "^search: al: [1-9]" "$OUT/player.log" || no "The Alphas not found"
tap 100 75; shot 57-search-artist 1; key 158; key 217; sleep 1; tap 304 402; tap 304 402; tap 0 246; tap 32 246; shot 58-search-nothing 1
key 172; tap 100 242; sleep 1; drag 100 400 100; sleep 2; drag 100 400 100; sleep 2; shot 59-volume-limit 0; tap 100 278; sleep 1; tap 100 278; sleep 1
grep -q "^limit 80" "$D/.rockbox/eris-ui.txt" || no "no volume limit of 80: $(grep limit "$D/.rockbox/eris-ui.txt")"
for i in $(seq 30); do key 115; done; shot 60-at-the-limit 1; key 172
echo "search and limit: $([ $seek = 1 ] && echo good || echo BAD)"
cat $E/bt.txt /tmp/bt.log $E/sound.txt; ls -l /tmp/bt /tmp/bt.lock; for t in /proc/$Q/task/*; do cat $t/wchan $t/stat; echo; done | cut -c1-90; cp $E/bt.txt "$OUT/bluetooth.txt"
alive=1; kill -0 $Q 2>/dev/null || { alive=0; wait $Q; echo "the player ended by itself with $?"; }
kill -9 $Q 2>/dev/null; sudo rm -f /sd
grep "^GAP" "$OUT/player.log"
echo "-- what it printed"; head -100 "$OUT/player.log"
python3 "$HERE/tones.py" check $E; sound=$?
route=$(grep -o "sound from the [a-z]*" "$OUT/player.log" | cut -d" " -f4 | uniq | tr "\n" " ")
echo "route: $route"; case "$route" in *"speaker headphones speaker ") ;; *) echo "wrong: wanted speaker headphones speaker"; sound=1;; esac
[ $hung = 1 ] || echo "the screen was never asked to hang"
echo "lock and touch: $([ $lock = 1 ] && echo good || echo BAD)"
echo "Wi-Fi: $([ $air = 1 ] && echo good || echo BAD)"
echo "Bluetooth: $([ $blue = 1 ] && echo good || echo BAD)"
echo "playlists and removing: $([ $edit = 1 ] && echo good || echo BAD)"
[ $alive = 1 ] && [ $lock = 1 ] && [ $edit = 1 ] && [ $blue = 1 ] && [ $air = 1 ] && [ $seek = 1 ] && [ $hung = 1 ] && [ $sound = 0 ] && [ "$(ls "$OUT"/*.png | wc -l)" = 64 ] && [ "$(md5sum "$OUT"/*.png | cut -d' ' -f1 | sort -u | wc -l)" -ge 14 ]
