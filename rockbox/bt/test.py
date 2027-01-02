# test.py FOLDER PROGRAM...: pretended headphones for eris-bt. They answer as AVDTP wants it, decode what comes and check tone, pace and order.
import math, os, socket, struct, subprocess, sys, threading, time
D, PROG = sys.argv[1], sys.argv[2:]
os.makedirs(D, exist_ok=True)
bad = []
def check(ok, what):
    print(("ok   " if ok else "BAD  ") + os.path.basename(D) + ": " + what, flush=True)
    if not ok: bad.append(what)

class Sink:
    """one pair of headphones; caps = what it says about SBC"""
    def __init__(self, path, caps):
        self.caps, self.seen, self.media, self.conf = caps, [], [], None
        if os.path.exists(path): os.unlink(path)
        self.l = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET); self.l.bind(path); self.l.listen(4)
        threading.Thread(target=self.run, daemon=True).start()
    def run(self):
        self.sg, _ = self.l.accept()
        # some headphones ask first: the program has to answer in the middle of its own question
        self.sg.send(bytes([0x50, 1]))
        threading.Thread(target=self.signals, daemon=True).start()
        self.tr, _ = self.l.accept()
        while True:
            p = self.tr.recv(2000)
            if not p: break
            self.media.append((time.monotonic(), p))
    def signals(self):
        while True:
            try: p = self.sg.recv(700)
            except OSError: return
            if not p: return
            if p[0] & 3: self.seen.append(("answer", p)); continue
            s = p[1] & 63; self.seen.append((s, p[2:]))
            r = {1: bytes([1 << 2 | 2, 8, 2 << 2, 1 << 4 | 8, 3 << 2, 8]), 2: bytes([1, 0, 8, 2, 0, 0, 7, 6, 0, 0]) + self.caps}.get(s, b"")
            if s == 3: self.conf = p[-4:]
            self.sg.send(bytes([p[0] & 0xf0 | 2, s]) + r)

def state():
    try: return dict(l.split(" ", 1) for l in open(D + "/state").read().splitlines() if " " in l)
    except OSError: return {}
def wait(key, value, secs):
    end = time.time() + secs
    while time.time() < end:
        if value in (state().get(key, "").strip(), (state().get(key, "").split() or [""])[0]): return True
        time.sleep(0.02)
    return False
def order(s):
    with open(D + "/ctl", "w") as f: f.write(s + "\n")
def tone(secs):
    n = int(44100 * secs)
    return b"".join(struct.pack("<hh", int(12000 * math.sin(2 * math.pi * 1000 * i / 44100)), int(9000 * math.sin(2 * math.pi * 400 * i / 44100))) for i in range(n))
def level(x, f):        # how much of this pitch is in it
    a = sum(v * math.cos(2 * math.pi * f * i / 44100) for i, v in enumerate(x)); b = sum(v * math.sin(2 * math.pi * f * i / 44100) for i, v in enumerate(x))
    return 2 * math.hypot(a, b) / len(x)

def round_(name, caps, secs, pitch):
    s = Sink(D + "/air", bytes(caps))
    order("connect 00:11:22:33:44:55")
    check(wait("music", "ready", 10), name + ": connected")
    check([x[0] for x in s.seen if x[0] != "answer"] == [1, 2, 3, 6] and s.seen[2][1][0] == 3 << 2, name + ": asks in the right order, takes the free audio end")
    check(any(x[0] == "answer" and x[1] == bytes([0x52, 1, 4, 0]) for x in s.seen), name + ": answers a question of the headphones")
    c = s.conf
    print("     %s: settings %s" % (name, c.hex()))
    check(all(bin(c[0] >> k & 15).count("1") == 1 and not (c[0] >> k & 15) & ~(caps[0] >> k & 15) for k in (0, 4)) and c[3] <= caps[3], name + ": only what both can do")
    pcm = tone(secs)
    t0 = time.monotonic()
    with open(D + "/pcm", "wb") as f: f.write(pcm)
    wrote = time.monotonic() - t0
    check(secs - 0.9 < wrote < secs + 0.5, name + ": takes %.1f s of music in %.2f s" % (secs, wrote))
    time.sleep(0.5)
    m = s.media
    check(all(p[:2] == b"\x80\x60" for _, p in m), name + ": packet heads")
    q = [struct.unpack(">HI", p[2:8]) for _, p in m]
    per = q[1][1] - q[0][1]
    check(all(p[13] == 0x9c and p[15] == c[3] for _, p in m), name + ": quality %d as agreed, %d bytes a packet" % (m[0][1][15], len(m[0][1])))
    check(all((b[0] - a[0]) & 0xffff == 1 and b[1] - a[1] == per for a, b in zip(q, q[1:])), name + ": %d packets in order" % len(q))
    late = max((t - m[0][0]) - i * per / 44100 for i, (t, _) in enumerate(m))
    check(late < 0.05, name + ": latest packet %.0f ms behind its time" % (late * 1000))
    fn = D + "/" + name
    open(fn + ".sbc", "wb").write(b"".join(p[13:] for _, p in m))
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "sbc", "-i", fn + ".sbc", "-f", "s16le", "-ac", "2", fn + ".raw"], check=True)
    d = open(fn + ".raw", "rb").read(); v = struct.unpack("<%dh" % (len(d) // 2), d)
    l, r = v[2 * 4410:2 * 48510:2], v[2 * 4410 + 1:2 * 48510:2]
    check(abs(len(v) / 2 / 44100 - secs) < 0.05, name + ": %.2f s decoded" % (len(v) / 2 / 44100))
    want = [(l, 1000, 12000, "left"), (r, 400, 9000, "right")]
    for x, f, a, side in want:
        g = level(x, f); rest = math.sqrt(max(0, sum(t * t for t in x) / len(x) - g * g / 2))
        check(abs(g / a - 1) < 0.05 and rest < a * 0.02, name + ": %s %d Hz at %.0f of %d, noise %.0f" % (side, f, g, a, rest))
    return s

log = open(D + "/log.txt", "w")
p = subprocess.Popen(PROG + [D, D + "/keys"], env=dict(os.environ, ERIS_BT_FAKE=D + "/air"), stdout=log, stderr=log)
try:
    check(wait("state", "on", 10), "starts")
    s = round_("good", [0x3f, 0xff, 2, 53], 6, 1000)
    check(wait("music", "ready", 6) and [x[0] for x in s.seen].count(9) == 1, "rests when the music stops")
    with open(D + "/pcm", "wb") as f: f.write(tone(1))
    time.sleep(0.5)
    check(state().get("music", "").split()[:1] == ["playing"] and [x[0] for x in s.seen].count(7) == 2, "plays again")
    # its buttons
    k = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET); k.settimeout(3); k.connect(D + "/air.buttons"); fifo = os.open(D + "/buttons", os.O_RDONLY | os.O_NONBLOCK)
    def av(hexs): k.send(bytes.fromhex(hexs)); return k.recv(700).hex()
    def letters():
        time.sleep(0.1)
        try: return os.read(fifo, 50).decode()
        except BlockingIOError: return ""
    check(av("10110e00487c4400") == "12110e09487c4400" and letters() == "P" and av("20110e00487cc400") == "22110e09487cc400" and letters() == "", "play: answered, one letter, none for letting go")
    for op, c in (("46", "p"), ("4b", "n"), ("4c", "b"), ("45", "s"), ("41", "+")): check(av("10110e00487c%s00" % op) == "12110e09487c%s00" % op and letters() == c, "button " + c)
    check(av("30110e01ff30ffffffffff") == "32110e0cff300748001958", "unit info"); check(av("30110e01ff3107ffffffff") == "32110e0cff310748ffffff", "subunit info")
    check(av("40110e0148000019581000000103") == "42110e0c48000019581000000303" + "0101", "knows one event")
    order("playing"); time.sleep(0.4)
    check(av("50110e034800001958310000050100000000") == "52110e0f48000019583100000201" + "01", "told that it plays")
    order("paused"); check(k.recv(700).hex() == "52110e0d48000019583100000201" + "02", "and when that changes")
    check(av("60110e01480000195830000000") == "62110e0c480000195830000009" + "ff" * 8 + "02", "play status"); check(av("70110e01480000195820000000") == "72110e0a48000019582000000100", "says no to what it can not")
    check(av("80111e00487c4400") == "83111e", "not for us"); k.send(b"\x10"); k.send(bytes.fromhex("10110e00")); k.close(); time.sleep(0.5)
    k = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET); k.settimeout(3); k.connect(D + "/air.buttons"); check(av("10110e00487c4b00") == "12110e09487c4b00" and letters() == "n", "comes back after nonsense")
    s.sg.send(bytes([0x70, 10])); check(wait("music", "off", 5), "the headphones hang up")
    s = round_("modest", [0x26, 0x15, 2, 35], 3, 1000)
    order("drop 00:11:22:33:44:55"); check(wait("music", "off", 5), "drop")
    s.l.close()
    order("connect 00:11:22:33:44:55"); check(wait("note", "No connection: Connection refused", 5), "nobody there is said so")
    order("quit"); check(p.wait(5) == 0, "quits")
finally:
    p.kill(); log.close(); print("".join("     | " + l for l in open(D + "/log.txt"))[:5000])
sys.exit(1 if bad else 0)
