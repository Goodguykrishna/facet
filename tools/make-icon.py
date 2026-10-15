# Render the Facet app icon with a quiet graphite field and a precise, warm-metal cut.
# Pure standard library so the asset can be regenerated without a graphics package.
import math
import struct
import zlib

N = 1024
SAMPLES = ((0.25, 0.25), (0.75, 0.25), (0.25, 0.75), (0.75, 0.75))


def inside(poly, x, y):
    c = False
    for i, (x1, y1) in enumerate(poly):
        x2, y2 = poly[(i + 1) % len(poly)]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            c = not c
    return c


def squircle(x, y):
    margin, radius = 88, 212
    dx = max(abs(x - N / 2) - (N / 2 - margin - radius), 0)
    dy = max(abs(y - N / 2) - (N / 2 - margin - radius), 0)
    return dx * dx + dy * dy <= radius * radius


def segment_distance_sq(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
    px, py = a[0] + t * dx, a[1] + t * dy
    return (x - px) ** 2 + (y - py) ** 2


outer = [(256, 366), (354, 246), (670, 246), (768, 366), (512, 785)]
facets = [
    ([(256, 366), (354, 246), (414, 366)], (179, 142, 82)),
    ([(354, 246), (670, 246), (610, 366), (414, 366)], (225, 205, 158)),
    ([(670, 246), (768, 366), (610, 366)], (202, 171, 109)),
    ([(256, 366), (414, 366), (512, 785)], (142, 109, 60)),
    ([(414, 366), (610, 366), (512, 785)], (177, 145, 89)),
    ([(610, 366), (768, 366), (512, 785)], (121, 91, 51)),
]
seams = [
    (outer[i], outer[(i + 1) % len(outer)]) for i in range(len(outer))
] + [
    ((256, 366), (768, 366)),
    ((354, 246), (414, 366)),
    ((670, 246), (610, 366)),
    ((414, 366), (512, 785)),
    ((610, 366), (512, 785)),
]
edge_color = (239, 222, 179)


def pixel_color(x, y):
    # Soft radial lift keeps the dark icon field from looking flat.
    r = min(1.0, math.sqrt(((x - 512) / 650) ** 2 + ((y - 450) / 650) ** 2))
    glow = max(0.0, 1.0 - r)
    bg = (int(25 - 8 * glow), int(27 - 8 * glow), int(32 - 7 * glow))
    color = bg
    if inside(outer, x, y):
        for poly, facet_color in facets:
            if inside(poly, x, y):
                color = facet_color
                break
        if any(segment_distance_sq(x, y, a, b) <= 3.2**2 for a, b in seams):
            color = edge_color
    return color


rows = []
for y in range(N):
    row = bytearray([0])
    for x in range(N):
        red = green = blue = alpha = 0
        for sx, sy in SAMPLES:
            px, py = x + sx, y + sy
            if not squircle(px, py):
                continue
            c = pixel_color(px, py)
            red += c[0]
            green += c[1]
            blue += c[2]
            alpha += 255
        if alpha:
            row.extend((red // 4, green // 4, blue // 4, alpha // 4))
        else:
            row.extend((0, 0, 0, 0))
    rows.append(bytes(row))


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 6, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
with open("build/icon.png", "wb") as icon:
    icon.write(png)
print("wrote build/icon.png", len(png), "bytes")
