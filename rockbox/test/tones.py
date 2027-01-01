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
    _, total, xruns = map(int, open(f'{d}/sound.txt').read().split())
    b = open(f'{d}/sound.raw', 'rb').read(); heard = dict.fromkeys(TONES, 0); line = []; played = 0
    marks = [tuple(map(int, x.split())) for x in open(f'{d}/rates.txt')] + [(len(b) // 4, 0)]
    for (start, rate), (end, _) in zip(marks, marks[1:]):       # the card changes its rate between songs
        n = rate // 10; played += (end - start) / rate
        for p in range(start, end - n, n):
            s = struct.unpack(f'<{2 * n}h', b[p * 4:(p + n) * 4])[::2]; e = sum(v * v for v in s) / n; name = '-'
            for k, f in TONES.items():
                c = sum(v * math.cos(2 * math.pi * f * i / rate) for i, v in enumerate(s)); q = sum(v * math.sin(2 * math.pi * f * i / rate) for i, v in enumerate(s))
                if e >= 100 and 2 * (c * c + q * q) / n / n > 0.8 * e: heard[k] += 1; name = k[0]
            line.append(name if e >= 100 else '.')
        line.append('|')
    print('every tenth of a second, which song (. silence, - something else, | new rate):', ''.join(line))
    print(f'sound: {played:.1f} s in all, {xruns} gaps;', ', '.join(f'{k} {v / 10:.1f} s' for k, v in heard.items()))
    sys.exit(not all(v > SEC * 9 for v in heard.values()) or xruns > 0)
{'make': make, 'check': check}[sys.argv[1]](sys.argv[2])
