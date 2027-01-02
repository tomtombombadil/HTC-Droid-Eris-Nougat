#!/usr/bin/env python3
"""test.py FOLDER PORT COMMAND...: eris-net with a pretended wpa_supplicant and a pretended browser"""
import http.client, json, os, shutil, socket, subprocess, sys, threading, time
from urllib.parse import quote
D, PORT, CMD = os.path.abspath(sys.argv[1]), int(sys.argv[2]), sys.argv[3:]
shutil.rmtree(D, ignore_errors=True)
for x in ("net", "Music/Old", "spare"): os.makedirs(D + "/" + x)
open(D + "/secret", "w").write("secret"); open(D + "/Music/Old/a.mp3", "wb").write(b"old")
bad = 0
def check(ok, what):
    global bad; bad += not ok; print("ok  " if ok else "BAD ", what, flush=True)

class Wpa(threading.Thread):
    """the router is called Näbe"rs, its password is right-pass!"""
    def __init__(s):
        super().__init__(daemon=True); s.k = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM); s.k.bind(D + "/wpa"); s.nets = {}; s.ev = None; s.saved = 0; s.n = 0; s.on = None; s.log = []
    def tell(s, t, wait=0.2): threading.Timer(wait, lambda: s.k.sendto(("<3>" + t).encode(), s.ev)).start()
    def run(s):
        while True:
            q, a = s.k.recvfrom(4096); q = q.decode(); w = q.split(" ", 3); s.log.append(q); r = "OK\n"
            if q == "ATTACH": s.ev = a
            elif q == "SCAN": s.tell("CTRL-EVENT-SCAN-RESULTS ")
            elif q == "SCAN_RESULTS":
                r = "bssid / frequency / signal level / flags / ssid\n" + "".join("02:00:00:00:00:%02x\t2412\t%d\t%s\t%s\n" % x for x in (
                    (1, -60, "[WPA2-PSK-CCMP][ESS]", 'N\\xc3\\xa4be\\"rs'), (2, -40, "[ESS]", "Cafe"), (3, -50, "[WPA2-EAP-CCMP][ESS]", "Office"), (4, -45, "[WPA2-PSK-CCMP][ESS]", 'N\\xc3\\xa4be\\"rs'), (5, -30, "[WPA2-PSK-CCMP][ESS]", "")))
            elif q == "LIST_NETWORKS": r = "network id / ssid / bssid / flags\n" + "".join("%d\t%s\tany\t\n" % (i, n.get("show", "")) for i, n in s.nets.items())
            elif q == "ADD_NETWORK": s.nets[s.n] = {}; r = "%d\n" % s.n; s.n += 1
            elif w[0] == "SET_NETWORK":
                n = s.nets[int(w[1])]; n[w[2]] = w[3]
                if w[2] == "ssid": n["show"] = {"4ec3a4626522": 'N\\xc3\\xa4be\\"'}.get(w[3][:12], "Cafe") + ("rs" if w[3].startswith("4ec3") else "")
                if w[2] == "psk" and not 10 <= len(w[3]) <= 65: r = "FAIL\n"
            elif w[0] == "SELECT_NETWORK":
                n = s.nets[int(w[1])]; s.on = None
                if n.get("key_mgmt") == "NONE" or n.get("psk") == '"right-pass!"': s.on = n; s.tell("CTRL-EVENT-CONNECTED - Connection to x completed")
                else: s.tell('CTRL-EVENT-SSID-TEMP-DISABLED id=0 ssid="x" auth_failures=1 duration=10 reason=WRONG_KEY')
            elif w[0] == "REMOVE_NETWORK": s.nets.pop(int(w[1]), None)
            elif q == "SAVE_CONFIG": s.saved += 1
            elif q == "STATUS": r = "bssid=x\nssid=%s\nwpa_state=COMPLETED\n" % s.on["show"] if s.on else "wpa_state=SCANNING\n"
            s.k.sendto(r.encode(), a)
def state():
    try: return open(D + "/net/state", encoding="utf-8").read()
    except OSError: return ""
def wait(t, secs=6):
    end = time.time() + secs
    while time.time() < end:
        if t in state(): return True
        time.sleep(0.05)
    return False
def order(s):
    with open(D + "/net/ctl", "w") as f: f.write(s + "\n")
COOKIE = ""
def code(): return [l for l in state().splitlines() if l.startswith("code ")][0][5:]
def ask(verb, url, body=None, head=(), mark=True, host="127.0.0.1", key=True):
    c = http.client.HTTPConnection("127.0.0.1", PORT, timeout=30); h = {"Host": host, **({"X-EriSonic": "1"} if mark else {}), **({"Cookie": "a=b; " + COOKIE} if key else {}), **dict(head)}
    try: c.request(verb, url, body, h); r = c.getresponse(); ask.cookie = r.getheader("Set-Cookie"); return r.status, r.read()
    except OSError as e: return 0, repr(e).encode()
    finally: c.close()

w = Wpa(); w.start()
p = subprocess.Popen([*CMD, D + "/net", D + "/Music", D + "/spare", D + "/wpa", "lo", str(PORT)], env={**os.environ, "ERIS_NET_ADDR": "127.0.0.1"})
N = 'Näbe"rs'.encode().hex()
check(wait("net " + N), "sees the networks"); s = state()
check(s.count("\nnet ") == 3 and "net %s 1 0 -45 Näbe\"rs" % N in s and "0 0 -40 Cafe" in s and "2 0 -50 Office" in s, "each once, strongest signal, names and kinds right")
order("join %s short" % N); check(wait("note A password has"), "too short a password"); check(not w.nets, "nothing left of it")
order("join %s wrong-pass" % N); check(wait("note Wrong password") and wait("state idle"), "wrong password"); check(not w.nets, "nothing left of it")
order("join %s right-pass!" % N); check(wait("state on") and "addr 127.0.0.1\ncode %s\nssid Näbe\"rs\n" % code() in state() and w.saved > 0, "joined and saved"); check(wait("net %s 1 1" % N), "known now")
w.on = None; w.tell("CTRL-EVENT-DISCONNECTED bssid=x reason=3", 0); check(wait("state joining"), "connection lost"); w.on = w.nets[max(w.nets)]; w.tell("CTRL-EVENT-CONNECTED - x"); check(wait("state on"), "and back")

st, b = ask("GET", "/"); check(st == 200 and b.startswith(b"<!DOCTYPE html>") and b.rstrip().endswith(b"</html>"), "the page")
check(ask("GET", "/list?")[0] == 401 and ask("PUT", "/file?/x.mp3", b"x")[0] == 401 and ask("GET", "/get?/Old/a.mp3")[0] == 401 and ask("POST", "/delete?/Old")[0] == 401 and os.path.isdir(D + "/Music/Old"), "nothing without the code")
c0 = code(); check(len(c0) == 4 and c0.isdigit(), "a code of four digits"); no = "%04d" % ((int(c0) + 1) % 10000); t = time.time()
check(all(ask("POST", "/login?" + x)[0] == 403 for x in (no, "", c0 + "0", c0[:3])) and time.time() - t > 3.9 and ask("GET", "/list?")[0] == 401, "wrong codes: no, and slowly")
check(ask("POST", "/login?" + c0, mark=False)[0] == 403, "not for other web sites"); check(ask("POST", "/login?" + no)[0] == 403, "five times wrong"); time.sleep(0.7); check(ask("POST", "/login?" + c0)[0] == (200 if code() == c0 else 403), "the old code is over")
check(ask("POST", "/login?" + code())[0] == 200 and "HttpOnly; SameSite=Strict" in ask.cookie, "the right code"); COOKIE = ask.cookie.split(";")[0]
check(ask("GET", "/list?", head={"Cookie": "erisonic="})[0] == 401, "an empty cookie is none")
st, b = ask("GET", "/list?"); check(st == 200 and json.loads(b)["items"] == [{"n": "Old", "d": 1}] and json.loads(b)["free"] > 0, "the list")
song = os.urandom(3_000_001); name = "Björk/Début #1/01 100% \"live\"? & more.mp3"; url = "/file?/" + quote(name)
st, b = ask("PUT", url, song); real = D + "/Music/Björk/Début #1/01 100% _live__ & more.mp3"
check(st == 200 and open(real, "rb").read() == song, "a song arrives whole, its folders are made, signs that FAT can not store are replaced")
check(ask("PUT", "/file?/empty.mp3", b"")[0] == 200 and os.path.getsize(D + "/Music/empty.mp3") == 0, "an empty file")
st, b = ask("GET", "/get?/" + quote("Björk/Début #1/01 100% _live__ & more.mp3")); check(b == song, "and comes back the same")
check(ask("PUT", "/file?/Old/a.mp3", b"new")[0] == 200 and open(D + "/Music/Old/a.mp3", "rb").read() == b"new", "a file with the same name is replaced")
check("files 3\n" in state() or wait("files 3\n"), "counted")
res = []; ts = [threading.Thread(target=lambda i=i: res.append(ask("PUT", "/file?/many/%d.mp3" % i, song[i:])[0])) for i in range(4)]
[t.start() for t in ts]; [t.join() for t in ts]; check(res == [200] * 4 and all(open(D + "/Music/many/%d.mp3" % i, "rb").read() == song[i:] for i in range(4)), "four at a time")
k = socket.create_connection(("127.0.0.1", PORT)); k.sendall(b"PUT /file?/cut.mp3 HTTP/1.1\r\nHost: 1.2.3.4\r\nX-EriSonic: 1\r\nCookie: " + COOKIE.encode() + b"\r\nContent-Length: 999999\r\n\r\n" + b"x" * 5000)
check(wait("busy 0 cut.mp3"), "shows what is on its way"); k.close(); time.sleep(0.7); check(not os.path.exists(D + "/Music/cut.mp3") and not os.listdir(D + "/spare") and "busy" not in state(), "a broken connection leaves nothing behind")
for u in ("/get?/../secret", "/get?/%2e%2e/secret", "/get?/Old/..%2f..%2fsecret", "/get?../secret", "/list?/..", "/get?/%2e%2e%5csecret", "/get?/.%2e/secret", "/get?/%00"): check(b"secret" != ask("GET", u)[1] and ask("GET", u)[0] in (400, 404), "no way out: " + u)
check(ask("PUT", "/file?/../out.mp3", b"x")[0] == 400 and ask("POST", "/delete?/../secret")[0] == 400 and os.path.exists(D + "/secret"), "neither for writing")
check(ask("PUT", "/file?/x.mp3", b"x", mark=False)[0] == 403 and ask("POST", "/delete?/Old", mark=False)[0] == 403 and os.path.isdir(D + "/Music/Old"), "other web sites can not write")
check(ask("GET", "/list?", host="evil.example")[0] == 403, "nor come in under another name")
check(ask("PUT", "/file?/big.mp3", None, head={"Content-Length": str(1 << 50)})[0] == 507, "card full")
check(ask("PUT", "/file?/neg.mp3", None, head={"Content-Length": "-5"})[0] == 411, "nonsense for a length")
check(ask("GET", "/list?/" + "a" * 5000)[0] == 414, "a name far too long")
check(ask("POST", "/mkdir?/New%20one/inside")[0] == 200 and os.path.isdir(D + "/Music/New one/inside"), "new folder")
check(ask("POST", "/delete?/" + quote("Björk"))[0] == 200 and not os.path.exists(D + "/Music/Björk"), "delete a folder")
check(ask("POST", "/delete?")[0] == 404 and ask("POST", "/delete?/")[0] == 404 and os.path.isdir(D + "/Music/Old"), "never everything")
order("forget " + N); time.sleep(0.5); check(not w.nets, "forget")
order("quit"); check(p.wait(5) == 0 and not state(), "ends")
sys.exit(bad > 0)
