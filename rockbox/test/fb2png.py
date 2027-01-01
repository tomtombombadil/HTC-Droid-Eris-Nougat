import struct, sys, zlib
d = open(sys.argv[1], 'rb').read(307200); rows = bytearray(); colours = set()
for y in range(480):
    rows.append(0)
    for x in range(320):
        p = d[(y * 320 + x) * 2] | d[(y * 320 + x) * 2 + 1] << 8; colours.add(p)
        rows += bytes(((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31))
def c(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(sys.argv[2], 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>2I5B', 320, 480, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(bytes(rows))) + c(b'IEND', b''))
print(sys.argv[2].split('/')[-1], len(colours), 'colours')
