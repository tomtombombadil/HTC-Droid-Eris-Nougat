# tones.py make FOLDER: one test file per format, each with its own tone. tones.py check FOLDER: was each one played, for how long?
import math, os, struct, subprocess, sys, wave
TONES = {'1.wav': 440, '2.mp3': 620, '3.flac': 860, '4.ogg': 1180, '5.opus': 1500}
SEC = 5
def make(d):
    os.makedirs(d, exist_ok=True)
    for name, f in TONES.items():
        w = '/tmp/eris/t.wav'; o = f'{d}/{name}'
        with wave.open(w, 'wb') as x:
            x.setparams((2, 2, 44100, 0, 'NONE', ''))
            x.writeframes(b''.join(struct.pack('<2h', *[int(9000 * math.sin(2 * math.pi * f * i / 44100))] * 2) for i in range(44100 * SEC)))
        subprocess.run({'wav': ['cp', w, o], 'mp3': ['lame', '--quiet', '-b', '192', w, o], 'flac': ['flac', '-s', '-f', '-o', o, w],
                        'ogg': ['oggenc', '-Q', '-o', o, w], 'opus': ['opusenc', '--quiet', w, o]}[name.split('.')[1]], check=True)
def check(d):
    rate, total, xruns = map(int, open(f'{d}/sound.txt').read().split())
    b = open(f'{d}/sound.raw', 'rb').read(); n = rate // 10; heard = dict.fromkeys(TONES, 0)
    for p in range(0, len(b) - n * 4, n * 4):
        s = struct.unpack(f'<{2 * n}h', b[p:p + n * 4])[::2]; e = sum(v * v for v in s) / n
        if e < 100: continue
        for name, f in TONES.items():
            c = sum(v * math.cos(2 * math.pi * f * i / rate) for i, v in enumerate(s)); q = sum(v * math.sin(2 * math.pi * f * i / rate) for i, v in enumerate(s))
            if 2 * (c * c + q * q) / n / n > 0.8 * e: heard[name] += 1
    half = rate // 2; line = []
    for p in range(0, len(b) - half * 4, half * 4):
        s = struct.unpack(f'<{2 * half}h', b[p:p + half * 4])[::2]
        line.append(f'{sum(1 for x, y in zip(s, s[1:]) if x < 0 <= y) * 2}Hz/{math.sqrt(sum(v * v for v in s) / half):.0f}')
    print('every half second, pitch/loudness:', ' '.join(line))
    print(f'sound: {rate} Hz, {total / rate:.1f} s in all, {xruns} gaps;', ', '.join(f'{k} {v / 10:.1f} s' for k, v in heard.items()))
    sys.exit(not all(v > SEC * 8 for v in heard.values()))
{'make': make, 'check': check}[sys.argv[1]](sys.argv[2])
