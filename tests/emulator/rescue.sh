#!/bin/bash
# tests/emulator/rescue.sh KERNEL_DIR: patch 7 in the emulator. Three failed starts before this one: the kernel
# must ask for a restart into recovery. Two: it must carry on. Once with the test image, once with the player's.
set -u
E=$(dirname "$0")/eris_emu.py; W=$(mktemp -d); bad=0
# the emulator often loses its place, mostly while the kernel unpacks itself: up to 8 tries to get as far as an answer
run() { local i; for i in 1 2 3 4 5 6 7 8; do EMU_BAD=$2 timeout 400 python3 "$E" "$1" dual 4 "$3" "$W/$4" > "$W/$4.txt" 2>&1
	echo "$4 try $i: $(head -1 "$W/$4.txt" | cut -c1-150)"; grep -q 'RESET_CHIP reason' "$W/$4.txt" && return; grep -qa 'Linux version' "$W/$4.log" && return; done; }
# the player's image hides the kernel's text, which is what is looked for here: show it in a copy
sed "s/loglevel=1 /loglevel=8 /" "$1/eris-player-boot.img" > "$W/player.img"
run "$1/eris-test-boot.img" 3 60 test3 & run "$1/eris-test-boot.img" 2 60 test2 &
run "$W/player.img" 3 60 player3 & run "$W/player.img" 2 60 player2 &
wait
for n in test3 player3; do
	grep -q 'ended: RESET_CHIP reason 0x77665502' "$W/$n.txt" && ! grep -qa 'Linux version' "$W/$n.log" && echo "$n: to recovery at once, good" || { echo "$n: WRONG"; bad=1; }
done
for n in test2 player2; do
	! grep -q 'ended: RESET_CHIP' "$W/$n.txt" && grep -qa 'Linux version' "$W/$n.log" && echo "$n: carries on, good" || { echo "$n: WRONG"; bad=1; }
done
for n in test3 test2 player3 player2; do echo "--- $n"; head -5 "$W/$n.txt" | cut -c1-400; grep -a 'hero_crumb: v' "$W/$n.log" | head -2; tail -c 600 "$W/$n.log"; echo; done
exit $bad
