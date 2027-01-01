# tones.py make FOLDER: one test file per format, each with its own tone. tones.py check FOLDER: was each one played, for how long?
import math, os, struct, subprocess, sys, wave
TONES = {'1.wav': 440, '2.mp3': 620, '3.flac': 860, '4.ogg': 1180, '5.opus': 1500}
SEC = 5
# artist, album, title, track: the library must sort and group them
TAGS = {'1.wav': None, '2.mp3': ('The Alphas', 'First Light', 'Zebra', 1), '3.flac': ('The Alphas', 'First Light', 'Apple Tree With A Title That Does Not Fit', 2),
        '4.ogg': ('Bärbel', 'Grün', 'Über allem', 1), '5.opus': ('Bärbel', 'Grün', 'Middle', 2)}
def make(d):
    os.makedirs(d, exist_ok=True)
    for name, f in TONES.items():
        w = '/tmp/eris/t.wav'
        with wave.open(w, 'wb') as x:
            x.setparams((2, 2, 44100, 0, 'NONE', ''))
            x.writeframes(b''.join(struct.pack('<2h', *[int(9000 * math.sin(2 * math.pi * f * i / 44100))] * 2) for i in range(44100 * SEC)))
        t = TAGS[name]; v = t and [f'ARTIST={t[0]}', f'ALBUM={t[1]}', f'TITLE={t[2]}', f'TRACKNUMBER={t[3]}']
        o = f'{d}/{t[1] if t else "Loose"}/{name}'; os.makedirs(os.path.dirname(o), exist_ok=True)
        subprocess.run({'wav': lambda: ['cp', w, o],
                        'mp3': lambda: ['lame', '--quiet', '-b', '192', '--ta', t[0], '--tl', t[1], '--tt', t[2], '--tn', str(t[3]), '--ti', cover('a.jpg', 500, 500), w, o],
                        'flac': lambda: ['flac', '-s', '-f', *[f'--tag={x}' for x in v], '-o', o, w],
                        'ogg': lambda: ['oggenc', '-Q', *sum((['-c', x] for x in v), []), '-o', o, w],
                        'opus': lambda: ['opusenc', '--quiet', *sum((['--comment', x] for x in v), []), w, o]}[name.split('.')[1]](), check=True)
    cover(f'{d}/Grün/cover.jpg', 640, 480)
    open(f'{d}/Evening.m3u', 'w').write('Grün/5.opus\nFirst Light/2.mp3\n')
def cover(name, w, h):
    if '/' not in name: name = '/tmp/eris/' + name
    ppm = f'P6 {w} {h} 255\n'.encode() + b''.join(bytes((x * 255 // w, y * 255 // h, 255 if (x - w // 2) ** 2 + (y - h // 2) ** 2 < (h // 3) ** 2 else 60)) for y in range(h) for x in range(w))
    open(name, 'wb').write(subprocess.run(['cjpeg', '-quality', '85'], input=ppm, stdout=subprocess.PIPE, check=True).stdout)
    return name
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
