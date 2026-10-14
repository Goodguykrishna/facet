# Renders build/icon.png (1024², macOS squircle + brilliant-cut gem). Pure stdlib.
import zlib, struct, math
N = 1024
def inside(poly, x, y):
    c = False
    for i in range(len(poly)):
        x1, y1 = poly[i]; x2, y2 = poly[(i + 1) % len(poly)]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1: c = not c
    return c
def squircle(x, y):  # macOS-style rounded rect, 824px inside 1024 canvas
    m, r = 100, 185
    dx = max(abs(x - N / 2) - (N / 2 - m - r), 0); dy = max(abs(y - N / 2) - (N / 2 - m - r), 0)
    return dx * dx + dy * dy <= r * r
cx, cy, w = 512, 470, 270
crown = [(cx - w, cy - 40), (cx - w * .55, cy - 190), (cx + w * .55, cy - 190), (cx + w, cy - 40)]
pav = [(cx - w, cy - 40), (cx + w, cy - 40), (cx, cy + 300)]
facets = [  # (polygon, shade 0..1)
    ([(cx - w, cy - 40), (cx - w * .55, cy - 190), (cx - w * .2, cy - 40)], .78),
    ([(cx - w * .55, cy - 190), (cx - w * .2, cy - 40), (cx, cy - 190)], .95),
    ([(cx, cy - 190), (cx - w * .2, cy - 40), (cx + w * .2, cy - 40)], .88),
    ([(cx, cy - 190), (cx + w * .2, cy - 40), (cx + w * .55, cy - 190)], 1.0),
    ([(cx + w * .55, cy - 190), (cx + w * .2, cy - 40), (cx + w, cy - 40)], .82),
    ([(cx - w, cy - 40), (cx - w * .2, cy - 40), (cx, cy + 300)], .62),
    ([(cx - w * .2, cy - 40), (cx + w * .2, cy - 40), (cx, cy + 300)], .74),
    ([(cx + w * .2, cy - 40), (cx + w, cy - 40), (cx, cy + 300)], .55),
]
rows = []
for y in range(N):
    row = bytearray([0])
    for x in range(N):
        a = 0; col = [0, 0, 0]
        for sx, sy in ((.25, .25), (.75, .25), (.25, .75), (.75, .75)):
            px, py = x + sx, y + sy
            if not squircle(px, py): continue
            a += 64
            t = py / N; bg = (int(42 - 22 * t), int(38 - 18 * t), int(70 - 30 * t))  # deep violet → near black
            c = bg
            for poly, s in facets:
                if inside(poly, px, py):
                    c = (int(150 + 105 * s), int(170 + 85 * s), int(200 + 55 * s)); break
            col = [col[i] + c[i] / 4 for i in range(3)]
        row += bytes([min(255, int(col[0] * 255 / max(a, 1) * 4 / 4 * (a and 4 * 64 / a or 0) / 4)) if False else min(255, int(col[i] * (256 / max(a, 1)) )) for i in range(3)] + [min(255, a)])
    rows.append(bytes(row))
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', N, N, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b'')
open('build/icon.png', 'wb').write(png)
print('ok', len(png))
