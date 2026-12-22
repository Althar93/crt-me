"""Writes testcards/c64-pal.png: a C64 PAL test picture, border included.

Colours follow Philip "Pepto" Timmermann's VIC-II model (pepto.de/projects/colorvic, later chip
revisions): a luma level out of 32, one chroma strength for every colour, and a hue angle in
steps of 22.5 degrees. They are written as video signal values (gamma-encoded R'G'B'), so that
crt-me's PAL encoder recovers the same Y, U and V.

The picture is 410 x 288: the 52 us active line at the VIC-II's 7.88 MHz dot clock, by 288 of
its 312 lines, with the 320 x 200 screen centred (approximately, as on a set). Render it with
--standard pal --signal 410 --lines 288. The lettering is our own, not the C64 character ROM.
"""
import math
import pathlib
import struct
import zlib

WIDTH, HEIGHT, SCALE = 410, 288, 4
LEFT, TOP = 45, 44  # of the 320 x 200 screen inside the border

NAMES = ["black", "white", "red", "cyan", "purple", "green", "blue", "yellow",
         "orange", "brown", "light red", "dark grey", "grey", "light green", "light blue", "light grey"]
LUMA = [0, 32, 10, 20, 12, 16, 8, 24, 12, 8, 16, 10, 15, 24, 15, 20]
HUE = {2: 4, 3: 12, 4: 2, 5: 10, 6: 15, 7: 7, 8: 5, 9: 6, 10: 4, 13: 10, 14: 15}
CHROMA = 40 / 256  # relative to white


def colour(index):
    y = LUMA[index] / 32
    u = v = 0.0
    if index in HUE:
        angle = math.radians(11.25 + 22.5 * HUE[index])
        u, v = CHROMA * math.cos(angle), CHROMA * math.sin(angle)
    r = y + v / 0.877
    b = y + u / 0.492
    g = (y - 0.299 * r - 0.114 * b) / 0.587
    return bytes(round(255 * min(max(c, 0), 1)) for c in (r, g, b))


FONT = {  # 5 x 7, drawn two pixels thick like the machine's own lettering
    "A": "01110 10001 10001 11111 10001 10001 10001", "B": "11110 10001 11110 10001 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110", "D": "11110 10001 10001 10001 10001 10001 11110",
    "E": "11111 10000 10000 11110 10000 10000 11111", "I": "01110 00100 00100 00100 00100 00100 01110",
    "K": "10001 10010 10100 11000 10100 10010 10001", "M": "10001 11011 10101 10101 10001 10001 10001",
    "O": "01110 10001 10001 10001 10001 10001 01110", "P": "11110 10001 10001 11110 10000 10000 10000",
    "R": "11110 10001 10001 11110 10100 10010 10001", "S": "01111 10000 10000 01110 00001 00001 11110",
    "T": "11111 00100 00100 00100 00100 00100 00100", "Y": "10001 10001 01010 00100 00100 00100 00100",
    "4": "00010 00110 01010 10010 11111 00010 00010", "6": "00110 01000 10000 11110 10001 10001 01110",
    "0": "01110 10001 10011 10101 11001 10001 01110", "1": "00100 01100 00100 00100 00100 00100 01110",
    "2": "01110 10001 00001 00010 00100 01000 11111", "3": "11110 00001 00001 01110 00001 00001 11110",
    ".": "00000 00000 00000 00000 00000 01100 01100", "-": "00000 00000 00000 11111 00000 00000 00000",
}

canvas = [[14] * WIDTH for _ in range(HEIGHT)]  # light blue border


def fill(x, y, w, h, index):
    for row in range(TOP + y, TOP + y + h):
        canvas[row][LEFT + x:LEFT + x + w] = [index] * w


def text(column, row, string, index):
    for n, letter in enumerate(string):
        if letter == " ":
            continue
        for dy, bits in enumerate(FONT[letter].split()):
            for dx, bit in enumerate(bits):
                if bit == "1":
                    fill((column + n) * 8 + dx + 1, row * 8 + dy, 2, 1, index)


fill(0, 0, 320, 200, 6)  # blue screen
text(8, 1, "CRT-ME C64 TEST CARD", 14)
text(0, 3, "READY.", 14)

for i in range(16):  # every colour, in the machine's order
    fill(i * 20, 40, 20, 48, i)
for n, i in enumerate(sorted(range(16), key=lambda c: (LUMA[c], c))):  # by brightness
    fill(n * 20, 92, 20, 24, i)

# One-pixel stripes. The middle pairs have equal brightness, so only colour separates them.
for n, (a, b) in enumerate([(0, 1), (6, 9), (4, 8), (5, 10), (2, 5), (6, 14)]):
    x = n * 54
    for dx in range(48):
        fill(x + dx, 124, 1, 32, a if dx % 2 == 0 else b)

# Checkerboards and horizontal lines.
for n, (a, b) in enumerate([(0, 1), (2, 6), (5, 4)]):
    for dy in range(24):
        for dx in range(48):
            fill(n * 54 + dx, 164 + dy, 1, 1, a if (dx + dy) % 2 == 0 else b)
for dy in range(0, 24, 2):
    fill(162, 164 + dy, 48, 1, 1)

for n, index in enumerate([1, 7, 13, 3]):  # text in a few colours
    text(28, 20 + n, "READY. 64", index)


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


palette = [colour(i) for i in range(16)]
rows = bytearray()
for line in canvas:
    pixels = b"".join(palette[i] * SCALE for i in line)
    rows += (b"\x00" + pixels) * SCALE
out = pathlib.Path(__file__).resolve().parent.parent / "testcards" / "c64-pal.png"
out.parent.mkdir(exist_ok=True)
out.write_bytes(b"\x89PNG\r\n\x1a\n"
                + chunk(b"IHDR", struct.pack(">IIBBBBB", WIDTH * SCALE, HEIGHT * SCALE, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))
for name, rgb in zip(NAMES, palette):
    print(f"{name:12} {rgb.hex()}")
print(out)
