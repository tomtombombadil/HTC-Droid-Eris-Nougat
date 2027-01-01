#!/bin/bash
# tests/emulator/rescue.sh KERNEL_DIR ANDROID_DIR: patch 7 in the emulator. Three failed starts before this one: the kernel
# must ask for a restart into recovery. Two: it must carry on. Once with the test image, once with Android's.
set -u
E=$(dirname "$0")/eris_emu.py; W=$(mktemp -d); bad=0
run() { EMU_BAD=$2 timeout 400 python3 "$E" "$1" dual 4 "$3" "$W/$4" > "$W/$4.txt" 2>&1; }
run "$1/eris-test-boot.img" 3 60 test3 & run "$1/eris-test-boot.img" 2 60 test2 &
run "$2/boot.img" 3 60 android3 & run "$2/boot.img" 2 60 android2 &
wait
for n in test3 android3; do
	grep -q 'ended: RESET_CHIP reason 0x77665502' "$W/$n.txt" && ! grep -qa 'Linux version' "$W/$n.log" && echo "$n: to recovery at once, good" || { echo "$n: WRONG"; bad=1; }
done
for n in test2 android2; do
	! grep -q 'ended: RESET_CHIP' "$W/$n.txt" && grep -qa 'Linux version' "$W/$n.log" && echo "$n: carries on, good" || { echo "$n: WRONG"; bad=1; }
done
for n in test3 test2 android3 android2; do echo "--- $n"; head -5 "$W/$n.txt" | cut -c1-400; grep -a 'hero_crumb: v' "$W/$n.log" | head -2; tail -c 600 "$W/$n.log"; echo; done
exit $bad
