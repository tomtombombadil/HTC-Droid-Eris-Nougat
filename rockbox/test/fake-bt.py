#!/usr/bin/env python3
"""Stands in for eris-bt on the build machine: one speaker to be found, which takes music as fast as a real one. /tmp/eris/bt-gone = it is
switched off. What it got goes to /tmp/eris/bt.raw, its orders and every gap to /tmp/eris/bt.txt."""
import fcntl, os, select, sys, time
D, KEYS, E = sys.argv[1], sys.argv[2], "/tmp/eris/"
A = "11:22:33:44:55:66"
for p in ("ctl", "pcm", "buttons"):
    try: os.unlink(D + "/" + p)
    except FileNotFoundError: pass
    os.mkfifo(D + "/" + p)
ctl, pcm, buttons = (os.open(D + "/" + p, os.O_RDWR | os.O_NONBLOCK) for p in ("ctl", "pcm", "buttons"))
fcntl.fcntl(pcm, 1031, 16384)
raw, log = open(E + "bt.raw", "ab", 0), open(E + "bt.txt", "a", 1)
state, music, note, seen, paired = "on", "off", "", False, os.path.exists(KEYS)
def show():
    with open(D + "/state.new", "w") as f:
        f.write("state %s\nmusic %s %s\nnote %s\n" % (state, music, A if music != "off" else "", note))
        if seen or paired: f.write("dev %s %d %d 1 -50 Test Speaker\n" % (A, paired, music != "off"))
        if seen: f.write("dev 22:22:33:44:55:66 0 0 0 -70 A Printer\n")
    os.rename(D + "/state.new", D + "/state")
time.sleep(0.5); show()
later, t0, got, last = [], 0, 0, 0
def then(s, f): later.append((time.time() + s, f))
def found():
    global state, seen; state, seen = "on", True
def ready():
    global state, music, paired; state, music, paired = "on", "ready", True; open(KEYS, "w").write(A)
while True:
    select.select([ctl], [], [], 0.01)
    now = time.time()
    try: orders = os.read(ctl, 500).decode().split("\n")
    except BlockingIOError: orders = []
    for o in filter(None, orders):
        log.write("order %s\n" % o); w = o.split()[0]
        if w == "quit": os.unlink(D + "/state"); sys.exit()
        if w == "scan": state = "scanning"; then(1.5, found)
        if w == "pair": state = "pairing"; then(1.5, ready)
        if w == "connect": music = "connecting"; then(1, ready)
        if w in ("drop", "forget"): music = "off"
        if w == "forget": paired = seen = False; os.path.exists(KEYS) and os.unlink(KEYS)
        show()
    for x in [x for x in later if x[0] <= now]: later.remove(x); x[1](); show()
    if os.path.exists(E + "bt-key"): os.write(buttons, open(E + "bt-key", "rb").read()); os.unlink(E + "bt-key")
    if os.path.exists(E + "bt-gone"): os.unlink(E + "bt-gone"); music = "off"; note = "Disconnected"; show()
    if music not in ("ready", "playing"): continue
    want = int((now - t0 + 0.18) * 44100) * 4 - got if music == "playing" else 16384
    try: b = os.read(pcm, max(want, 0)) if want > 0 else b""
    except BlockingIOError: b = b""
    if b:
        if music == "ready": music, t0, got = "playing", now, 0; show()
        elif now - t0 > got / 176400 + 0.02: log.write("GAP of %d ms\n" % ((now - last) * 1000)); t0, got = now, 0
        raw.write(b); got += len(b); last = now
    elif music == "playing" and now - last > 1.5: music = "ready"; log.write("rest\n"); show()
