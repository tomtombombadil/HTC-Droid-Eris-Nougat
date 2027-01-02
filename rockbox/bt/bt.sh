#!/bin/sh
# bt.sh on|off: the Bluetooth chip and eris-bt. The player calls it. /tmp/bt/off says that the chip has no power.
P=/sd/eris-player; R=/tmp/bt; D=/sys/bus/serial/drivers/hci-ti; T=/sys/module/hci_uart/parameters/ti_off
nap() { usleep 100000 2>/dev/null || sleep 0.1; }
runs() { [ -r $R/pid ] && kill -0 "$(cat $R/pid)" 2>/dev/null; }
mkdir -p $R
# one at a time; the last order wins. A lock left behind by a chip that hangs is broken after 6 s
i=0; while ! mkdir /tmp/bt.lock 2>/dev/null && [ $i -lt 60 ]; do nap; i=$((i + 1)); done
echo "$1 at $(cut -d' ' -f1 /proc/uptime) s"
case $1 in
on)
	rm -f $R/off
	if ! runs; then
		rm -f $R/state
		cp $P/eris-bt /tmp/eris-bt		# not from the card: that one may go to the PC
		[ -e $T ] && echo 0 > $T
		[ -d $D ] && [ ! -e $D/serial0-0 ] && echo serial0-0 > $D/bind
		cd /; setsid /tmp/eris-bt $R $P/bt-keys.txt &
		echo $! > $R/pid
	fi;;
off)
	if runs; then
		( echo quit > $R/ctl ) & i=0
		while runs && [ $i -lt 15 ]; do nap; i=$((i + 1)); done
		runs && kill -9 "$(cat $R/pid)"
	fi
	rm -f $R/pid $R/state /tmp/bt.free
	if [ -e $D/serial0-0 ]; then		# a chip that died can hold this up for ever
		( echo serial0-0 > $D/unbind; echo > /tmp/bt.free ) &
		i=0; while [ ! -e /tmp/bt.free ] && [ $i -lt 30 ]; do nap; i=$((i + 1)); done
		[ -e /tmp/bt.free ] || echo "the chip does not let go"
	fi
	[ -e $T ] && echo 1 > $T
	echo > $R/off;;
esac
rm -rf /tmp/bt.lock 2>/dev/null
