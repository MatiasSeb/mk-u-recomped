# Draws launcher/app.ico (our own art: a chain link that has been broken open). python launcher/icon.py
import math, os, struct, zlib

def cover(x, y):  # colour and alpha at x, y in -1..1
    r = math.hypot(x, y)
    if r > .98: return None
    c = (9 + 14 * (1 - r), 20 + 26 * (1 - r), 20 + 24 * (1 - r))
    if r > .90: return (150, 104, 40)
    a = math.radians(38)
    u, v = x * math.cos(a) + y * math.sin(a), -x * math.sin(a) + y * math.cos(a)
    q = math.hypot(max(abs(u) - .26, 0), v)          # stadium: the link
    broken = abs(u - .10) < .11 and v < 0             # the gap
    if .25 < q < .44 and not broken:
        k = 1 - (q - .25) / .19 * .35 - v * .25
        return (min(255, 246 * k), min(255, 178 * k), min(255, 66 * k))
    if v < -.2 and abs(u - .10) < .045 and -.62 < v: return (226, 70, 44)  # spark
    return c

def png(n):
    S, rows = 4, []
    for j in range(n):
        row = bytearray(b'\0')
        for i in range(n):
            px = [cover(((i + (a + .5) / S) / n) * 2 - 1, ((j + (b + .5) / S) / n) * 2 - 1) for a in range(S) for b in range(S)]
            on = [p for p in px if p]
            row += bytes(int(sum(p[k] for p in on) / len(on)) for k in range(3)) if on else b'\0\0\0'
            row.append(255 * len(on) // len(px))
        rows.append(bytes(row))
    ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', n, n, 8, 6, 0, 0, 0)) + ch(b'IDAT', zlib.compress(b''.join(rows), 9)) + ch(b'IEND', b'')

sizes = (16, 24, 32, 48, 64, 128, 256)
data = [png(n) for n in sizes]
out, off = struct.pack('<HHH', 0, 1, len(sizes)), 6 + 16 * len(sizes)
for n, d in zip(sizes, data):
    out += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(d), off)
    off += len(d)
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'app.ico'), 'wb').write(out + b''.join(data))
