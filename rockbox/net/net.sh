#!/bin/sh
# net.sh on|off: Wi-Fi and the page for the browser. The player calls it. Also what busybox's udhcpc calls with an address (deconfig, bound, renew).
B=/bin/busybox; P=/sd/eris-player; R=/tmp/net; K=$P/wifi-networks.conf
case $1 in
deconfig) $B ifconfig $interface 0.0.0.0; exit;;
bound|renew) $B ifconfig $interface $ip netmask ${subnet:-255.255.255.0}
	for r in $router; do $B route add default gw $r dev $interface 2>/dev/null; break; done; exit;;
leasefail|nak) exit;;
esac
nap() { $B usleep 100000; }
runs() { [ -r $R/$1.pid ] && kill -0 "$(cat $R/$1.pid)" 2>/dev/null; }
failed() { echo "$1"; printf 'state failed\naddr \ncode \nssid \nnote %s\nfiles 0\n' "$1" > $R/state; rm -rf /tmp/net.lock; exit 1; }
mkdir -p $R
i=0; while ! mkdir /tmp/net.lock 2>/dev/null && [ $i -lt 100 ]; do nap; i=$((i + 1)); done
echo "$1 at $(cut -d' ' -f1 /proc/uptime) s"
case $1 in
on)
	if ! runs net; then
		rm -f $R/state $P/upload-*.tmp
		[ -d /sys/class/net/wlan0 ] || failed "This kernel has no Wi-Fi"
		[ -f $P/firmware/ti-connectivity/wl1251-fw.bin ] || failed "The Wi-Fi firmware is missing"
		cp $0 $R/net.sh; $B chmod 755 $R/net.sh
		cp $P/wpa_supplicant $P/eris-net /tmp/		# not from the card: that one may go to the PC
		[ -f $K ] || printf 'ctrl_interface=/tmp/wpa\nupdate_config=1\nap_scan=1\n' > $K
		$B ifconfig wlan0 up || failed "The Wi-Fi chip does not start"
		cd /; setsid /tmp/wpa_supplicant -i wlan0 -D nl80211 -c $K & echo $! > $R/wpa.pid
		setsid /tmp/eris-net $R /sd/Music $P /tmp/wpa/wlan0 wlan0 80 & echo $! > $R/net.pid
	fi;;
off)
	if runs net; then
		( echo quit > $R/ctl ) & i=0
		while runs net && [ $i -lt 20 ]; do nap; i=$((i + 1)); done
		runs net && kill -9 "$(cat $R/net.pid)"
	fi
	if runs wpa; then kill "$(cat $R/wpa.pid)"; i=0; while runs wpa && [ $i -lt 20 ]; do nap; i=$((i + 1)); done; runs wpa && kill -9 "$(cat $R/wpa.pid)"; fi
	$B ifconfig wlan0 0.0.0.0 down
	rm -f $R/*.pid $R/state $P/upload-*.tmp
	echo > $R/off;;
esac
rm -rf /tmp/net.lock 2>/dev/null
