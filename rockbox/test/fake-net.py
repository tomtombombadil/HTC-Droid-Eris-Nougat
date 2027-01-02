#!/usr/bin/env python3
"""Stands in for eris-net on the build machine: one network with the password Pass-word1, and one song that comes in once it is joined. Its orders go to
/tmp/eris/net.txt. bt.sh's sister net.sh is replaced as a whole: it needs a phone."""
import os, select, shutil, sys, time
D, E, H = "/tmp/net", "/tmp/eris/", "486f6d65"
if sys.argv[1] == "off":
    with open(E + "net.txt", "a") as f: f.write("off\n")
    try: open(D + "/ctl", "w").write("quit\n")
    except OSError: pass
    sys.exit()
if os.fork(): sys.exit()
os.makedirs(D, exist_ok=True)
try: os.unlink(D + "/ctl")
except FileNotFoundError: pass
os.mkfifo(D + "/ctl"); ctl = os.open(D + "/ctl", os.O_RDWR | os.O_NONBLOCK); log = open(E + "net.txt", "a", 1); log.write("on\n")
saved = os.path.exists(E + "net-saved"); later = []
def show(state, note="", addr="", files=0, busy=""):
    with open(D + "/state.new", "w") as f:
        f.write("state %s\naddr %s\ncode %s\nssid %s\nnote %s\nfiles %d\n%snet %s 1 %d -50 Home\nnet 43616665 0 0 -60 Cafe\nnet 4f6666696365 2 0 -70 Office\n" % (state, addr, "4711", "Home" if state in ("on", "joining") else "", note, files, busy, H, saved))
    os.rename(D + "/state.new", D + "/state")
def on(s): later.append((time.time() + s, lambda: show("on", addr="192.168.1.23")))
def song():
    show("on", addr="192.168.1.23", busy="busy 40 A song that came by air.wav\n")
def there():
    shutil.copy("/sd/Music/Loose/1.wav" if os.path.exists("/sd/Music/Loose/1.wav") else E + "t.wav", "/sd/Music/A song that came by air.wav"); show("on", addr="192.168.1.23", files=1)
show("idle") if not saved else (show("joining"), on(2))
while True:
    select.select([ctl], [], [], 0.05)
    try: o = os.read(ctl, 500).decode().split("\n")
    except BlockingIOError: o = []
    for x in filter(None, o):
        log.write(x + "\n")
        if x == "quit": os.unlink(D + "/state"); sys.exit()
        if x == "join %s Pass-word1" % H: saved = True; open(E + "net-saved", "w"); show("joining"); on(1); later += [(time.time() + 5, song), (time.time() + 9, there)]
        elif x.startswith("join"): show("idle", "Wrong password")
    for x in [x for x in later if x[0] <= time.time()]: later.remove(x); x[1]()
