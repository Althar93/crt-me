"""Writes src/platform/windows/crt-me.ico: a small CRT showing colour bars, on a C64 blue tile.

Each size is drawn separately, so that small ones can drop detail that would turn to mush.
Run `python tools/make_icon.py [preview.png]`.
"""
import pathlib
import struct
import sys
import zlib

SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]

# C64 colours, as in make_c64_card.py.
BLUE, LIGHT_BLUE = (0x37, 0x35, 0x8F), (0x6F, 0x6D, 0xC7)
BARS = [(0xFF, 0xFF, 0xFF), (0xC8, 0xCA, 0x70), (0x73, 0xB3, 0xAF), (0x5A, 0x9B, 0x53),
        (0x85, 0x44, 0x8D), (0x7C, 0x3C, 0x40), (0x37, 0x35, 0x8F)]
GREYS = [(0x00, 0x00, 0x00), (0x50, 0x50, 0x50), (0x78, 0x78, 0x78), (0x9F, 0x9F, 0x9F), (0xFF, 0xFF, 0xFF)]
CASE, CASE_SHADE, DARK = (0xD6, 0xCF, 0xBC), (0x9E, 0x97, 0x86), (0x1A, 0x18, 0x22)


def inside(x, y, left, top, right, bottom, radius):
    """Whether a point lies in a rounded rectangle."""
    if not (left <= x < right and top <= y < bottom):
        return False
    dx = max(left + radius - x, x - (right - radius), 0)
    dy = max(top + radius - y, y - (bottom - radius), 0)
    return dx * dx + dy * dy <= radius * radius


def design(size):
    """Returns the colour at a point, in units of 1/256 of the icon; None is transparent."""
    small = size < 40
    # The set, and the screen within it. Small icons give the screen more of the space.
    case = (20, 40, 236, 214) if small else (30, 48, 226, 208)
    screen = (36, 56, 220, 188) if small else (48, 66, 192, 180)
    bezel = 0 if small else 8

    def at(x, y):
        if not inside(x, y, 0, 0, 256, 256, 44):
            return None
        colour = LIGHT_BLUE if not inside(x, y, 14, 14, 242, 242, 32) else BLUE
        # Feet.
        if inside(x, y, 58, case[3] - 4, 92, case[3] + 16, 4) or inside(x, y, 164, case[3] - 4, 198, case[3] + 16, 4):
            colour = DARK
        if inside(x, y, *case, 18):
            colour = CASE_SHADE if y > case[3] - 12 else CASE
        if bezel and inside(x, y, screen[0] - bezel, screen[1] - bezel, screen[2] + bezel, screen[3] + bezel, 24):
            colour = DARK
        if inside(x, y, *screen, 20):
            u = (x - screen[0]) / (screen[2] - screen[0])
            v = (y - screen[1]) / (screen[3] - screen[1])
            if v < 0.68:
                bars = BARS[:4] + BARS[4:6] if size < 24 else BARS
                colour = bars[min(int(u * len(bars)), len(bars) - 1)]
            else:
                colour = GREYS[min(int(u * len(GREYS)), len(GREYS) - 1)]
            if not small:
                if int((y - screen[1]) / 6) % 2:  # scanlines
                    colour = tuple(int(c * 0.82) for c in colour)
                # A reflection on the curved glass.
                if (u - 0.08) * 1.0 + (v - 0.05) * 1.4 < 0.22:
                    colour = tuple(int(c + (255 - c) * 0.22) for c in colour)
        if not small:  # two knobs and a lamp beside the screen
            for cx, cy, r, fill in [(210, 84, 9, DARK), (210, 112, 9, DARK), (210, 172, 4, (0xE0, 0x40, 0x30))]:
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                    colour = fill
        return colour

    return at


def render(size):
    """Rows of RGBA bytes, supersampled for smooth edges."""
    at, n, rows = design(size), 4, []
    for py in range(size):
        row = bytearray()
        for px in range(size):
            total, hits = [0, 0, 0], 0
            for sy in range(n):
                for sx in range(n):
                    colour = at((px + (sx + 0.5) / n) * 256 / size, (py + (sy + 0.5) / n) * 256 / size)
                    if colour:
                        hits += 1
                        total = [t + c for t, c in zip(total, colour)]
            row += bytes([round(t / hits) if hits else 0 for t in total] + [round(255 * hits / (n * n))])
        rows.append(bytes(row))
    return rows


def png(width, height, rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(b"\x00" + r for r in rows), 9)) + chunk(b"IEND", b""))


def bitmap(size, rows):
    """The older icon image format, which every part of Windows reads at small sizes."""
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = bytearray()
    for row in reversed(rows):
        for i in range(0, len(row), 4):
            r, g, b, a = row[i:i + 4]
            pixels += bytes((b, g, r, a))
    mask = bytes((size + 31) // 32 * 4 * size)  # unused: the alpha channel decides
    return header + bytes(pixels) + mask


drawn = {size: render(size) for size in SIZES}
images = [png(s, s, drawn[s]) if s == 256 else bitmap(s, drawn[s]) for s in SIZES]
offset = 6 + 16 * len(SIZES)
directory = struct.pack("<HHH", 0, 1, len(SIZES))
for size, image in zip(SIZES, images):
    directory += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(image), offset)
    offset += len(image)
out = pathlib.Path(__file__).resolve().parent.parent / "platform" / "windows" / "crt-me.ico"
out.write_bytes(directory + b"".join(images))
print(out)

if len(sys.argv) > 1:  # the large icon, then small ones enlarged, on a grey ground
    width, height = 256 + 16 + 3 * 128 + 3 * 16, 256
    sheet = [bytearray((128, 128, 128, 255) * width) for _ in range(height)]

    def paste(size, x0, y0, zoom):
        for y in range(size * zoom):
            row = drawn[size][y // zoom]
            for x in range(size * zoom):
                r, g, b, a = row[(x // zoom) * 4:(x // zoom) * 4 + 4]
                i = (x0 + x) * 4
                for c, v in enumerate((r, g, b)):
                    sheet[y0 + y][i + c] = (v * a + 128 * (255 - a)) // 255

    paste(256, 0, 0, 1)
    paste(16, 272, 0, 8)
    paste(24, 416, 0, 5)
    paste(32, 560, 0, 4)
    paste(16, 272, 160, 1)
    paste(24, 416, 160, 1)
    paste(32, 560, 160, 1)
    paste(48, 272, 200, 1)
    pathlib.Path(sys.argv[1]).write_bytes(png(width, height, [bytes(r) for r in sheet]))
