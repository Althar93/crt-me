"""Draws the signal's path through the shaders, stage 01 to 12, as a timeline beside an
exploded view of the parts being imitated.

    python tools/make_pipeline.py

Writes docs/images/pipeline.svg. Needs only Python. The stages and their effects are listed
below; change them here when a shader changes.
"""
import math
import pathlib
import textwrap
from xml.sax.saxutils import escape

OUT = pathlib.Path(__file__).resolve().parent.parent / "docs" / "images" / "pipeline.svg"

# (shader, title, what goes in and out, [(effect, kind)])
# kind: "s" simulated, "e" emulated, "p" plumbing (no CRT effect).
STAGES = [
    ("01_source", "Source", "Desktop pixels to video voltage", [
        ("Resample to the signal's lines and pixels", "s"),
        ("Interlaced fields", "s"),
        ("Black outside the source", "p"),
    ]),
    ("02_encode", "Encode", "RGB to a PAL or NTSC waveform (not on RGB)", [
        ("Luma and colour difference signals", "s"),
        ("Band limits on brightness and colour", "s"),
        ("Colour modulated onto a subcarrier", "s"),
        ("PAL phase switching on alternate lines", "s"),
    ]),
    ("03_decode", "Cable and decode", "Waveform back to RGB (not on RGB)", [
        ("Aerial ghost, noise and sound beat", "s"),
        ("Notch filter, dot crawl and false colour", "s"),
        ("Colour bleed and ringing", "s"),
        ("Tint error, PAL delay line, Hanover bars", "s"),
        ("Static from an empty channel", "s"),
        ("The set's colour and tint controls", "s"),
    ]),
    ("04_beam", "Video and electron gun", "Voltage to beam current along each line", [
        ("The set's on-screen lettering", "s"),
        ("Blanking while the input changes", "e"),
        ("Video amplifier softening", "s"),
        ("Contrast and red, green and blue drive", "s"),
        ("Gun gamma (2.4)", "s"),
        ("Horizontal spot size", "s"),
        ("Softer focus toward the sides", "s"),
        ("White balance: how hard each gun is driven", "s"),
        ("Brightness limiter", "s"),
        ("Mains hum", "s"),
        ("Dimmer while warming up", "s"),
    ]),
    ("05_mask", "Mask and phosphors", "Which parts of the screen can glow", [
        ("Slot mask, aperture grille or dot mask", "s"),
        ("Damper wire shadows (grille)", "s"),
        ("Filtered per screen pixel against moir\u00e9", "p"),
    ]),
    ("06_supply", "Supply and memory", "State carried between frames", [
        ("Load on the high voltage supply", "s"),
        ("Long faint phosphor tail", "s"),
        ("Heat in the mask (for doming)", "s"),
        ("Phosphor trails", "e"),
        ("Burn-in, sped up", "e"),
    ]),
    ("07_deflection", "Deflection", "Where the raster is drawn", [
        ("Picture swells when bright", "s"),
        ("Pincushion, tilt and overscan", "s"),
        ("Degauss ripple", "s"),
        ("Ripple when the window is moved", "e"),
    ]),
    ("08_halation", "Halation", "Light trapped in the faceplate", [
        ("Glow from reflections inside the glass", "s"),
    ]),
    ("09_glass", "Glass", "The eye's path to the phosphor", [
        ("Curved faceplate and refraction", "s"),
        ("Room seen along the reflected ray", "s"),
    ]),
    ("10_screen", "Screen", "Three beams draw onto the mask", [
        ("Scanlines, wider where brighter", "s"),
        ("Convergence error and line jitter", "s"),
        ("Phosphor saturation", "s"),
        ("Electron scatter lifting blacks", "s"),
        ("Colour drift from mask doming", "s"),
        ("Colour patches while degaussing", "s"),
        ("Phosphor grain", "e"),
        ("Rolling scan", "e"),
    ]),
    ("11_output", "Output", "Light from the face to your monitor", [
        ("Switch-off collapse and afterglow", "s"),
        ("Conversion to your monitor's colours", "p"),
        ("Tinted glass, room glare and reflections", "s"),
        ("Bloom", "e"),
        ("Tone map for brightness", "e"),
        ("Shadow around the set", "e"),
        ("Rounded corners and bowed edges of the bezel", "s"),
    ]),
    ("12_surround", "Screen glow", "The picture's light on what is around it (full screen)", [
        ("Glow around a full screen, in the picture's colours", "e"),
    ]),
]

WIDTH, ROW, LINE, WRAP = 900, 150, 17, 62
ART, SPINE, CARD = 160, 340, 376  # centre of the drawings, the timeline, left edge of the text
COLOURS = {"s": "#2f9e63", "e": "#d9822b", "p": "#8b949e"}
INK, DARK, BEAMS = "#57606a", "#24292f", ("#e5484d", "#30a46c", "#3e7bfa")


def text(x, y, body, size=12.5, fill="#1f2328", extra=""):
    return f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" {extra}>{escape(body)}</text>'


def shape(d, fill="none", stroke=INK, width=1.5, extra=""):
    return f'<path d="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{width}" {extra}/>'


def rect(x, y, w, h, fill, stroke=INK, r=0, extra=""):
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" '
            f'stroke="{stroke}" {extra}/>')


def oval(x, y, rx, ry, fill="none", stroke=INK, width=1.5):
    return (f'<ellipse cx="{x}" cy="{y}" rx="{rx}" ry="{ry}" fill="{fill}" stroke="{stroke}" '
            f'stroke-width="{width}"/>')


# The drawings are centred on 0, 0 and fit within 220 x 120. The signal travels downward.

def plate(content, fill, depth=6, stroke=INK, opacity=1):
    """A flat part seen from above at a slant. `content` is drawn on a 100 x 100 square."""
    edge = "M 0 -36 L 80 0 L 0 36 L -80 0 Z"
    return (f'<g opacity="{opacity}">'
            + shape(f"M -80 0 L 0 36 L 80 0 v {depth} L 0 {36 + depth} L -80 {depth} Z", "#c9d1d9", stroke)
            + shape(edge, fill, stroke)
            + f'<g transform="matrix(0.8 0.36 -0.8 0.36 0 -36)">{content}</g></g>')


def source_art():
    """A home computer's monitor picture, in coarse pixels."""
    colours = {"a": "#6c5eb5", "b": "#a5a5ff", "c": "#f2c94c", "d": "#30a46c"}
    rows = ["aaaaaaaa", "abbbbbba", "abccbbba", "abccbbba", "abbbbdda", "aaaaaaaa"]
    out = rect(-62, -47, 124, 94, DARK, r=6)
    for j, row in enumerate(rows):
        out += "".join(rect(-56 + 14 * i, -41 + 13.7 * j, 14, 13.7, colours[c], "none")
                       for i, c in enumerate(row))
    return out


def wave(x, y, cycles, size, colour, width=2):
    points = [(x + i, y - size * math.sin(2 * math.pi * cycles * i / 120)) for i in range(121)]
    return shape("M " + " L ".join(f"{a:.1f} {b:.1f}" for a, b in points), stroke=colour, width=width)


def encode_art():
    """An encoder chip turning three colours into one waveform."""
    out = "".join(shape(f"M {x} -52 V -22", stroke=c, width=3) for x, c in zip((-24, 0, 24), BEAMS))
    out += "".join(shape(f"M {x} -26 v -6 M {x} 14 v 6", width=3) for x in range(-36, 40, 12))
    out += rect(-46, -26, 92, 40, DARK, r=4) + text(0, -1, "PAL / NTSC", 12, "#ffffff", 'text-anchor="middle"')
    return out + wave(-60, 40, 6, 11, "#8250df")


def cable_art():
    """A cable with a phono plug at each end."""
    out = shape("M -66 -20 C -10 -64, -34 52, 66 16", stroke=DARK, width=9)
    for x, y, way in ((-66, -20, -1), (66, 16, 1)):
        out += rect(x - 11 + 9 * way, y - 10, 22, 20, "#f2c94c", r=4)
        out += rect(x - 6 + 24 * way, y - 3, 12, 6, "#c9d1d9")
    return out + wave(-60, 44, 9, 7, "#8250df", 1.5)


def gun_art():
    """Three cathodes in the neck of the tube, one beam each."""
    out = shape("M -52 -52 V 28 M 52 -52 V 28", stroke="#8b949e") + oval(0, -52, 52, 9)
    for x, colour in zip((-30, 0, 30), BEAMS):
        out += rect(x - 11, -44, 22, 46, "#c9d1d9") + oval(x, -44, 11, 4, "#eaeef2")
        out += rect(x - 7, 2, 14, 12, "#8b949e") + oval(x, 14, 7, 3, colour)
        out += shape(f"M {x} 17 L {x * 0.45} 58", stroke=colour, width=2.5)
    return out


def mask_art():
    """A slot mask: staggered openings in a steel sheet."""
    slots = "".join(rect(5 + 10 * i, 4 + 20 * j + 10 * (i % 2), 4, 13, "#f6f8fa", "none", 2)
                    for i in range(9) for j in range(5 if i % 2 == 0 else 4))
    return plate(slots, "#6e7781")


def supply_art():
    """The flyback transformer and its high voltage lead."""
    out = rect(-34, -26, 68, 56, "#6e7781", r=4)
    out += "".join(shape(f"M -40 {y} h 80", stroke="#c2703d", width=6) for y in range(-18, 28, 11))
    out += shape("M 20 -26 C 26 -58, 70 -50, 68 -12", stroke="#e5484d", width=5) + oval(68, -6, 14, 8, DARK)
    return out + shape("M -66 -22 l 14 22 h -10 l 8 22", stroke="#d9a100", width=4)


def yoke_art():
    """The deflection coils around the neck."""
    out = shape("M -36 -44 C -40 0, -66 12, -74 34 M 36 -44 C 40 0, 66 12, 74 34")
    out += oval(0, -44, 36, 10, "#57606a") + oval(0, 34, 74, 20)
    for y, rx in ((-28, 40), (-8, 50), (12, 62)):
        out += shape(f"M {-rx} {y} A {rx} {rx * 0.27} 0 0 0 {rx} {y}", stroke="#c2703d", width=8)
    return out


def halation_art():
    """A slab of glass with light bouncing inside it."""
    out = shape("M -90 -22 H 90 V 26 H -90 Z", "#ddeefb", "#7aa7cc")
    out += shape("M 0 26 L -28 -22 L -56 26 L -70 2 M 0 26 L 28 -22 L 56 26 L 70 2", stroke="#e8a000", width=2)
    out += oval(0, 26, 7, 4, "#ffd33d", "#e8a000")
    return out + "".join(oval(x, 26, 9, 3, "#ffe58f", "none") for x in (-56, 56))


def glass_art():
    """The curved faceplate, with the room's window mirrored in it."""
    face = "M -82 -8 Q 0 -60 82 -8 Q 0 62 -82 -8 Z"
    out = shape("M -82 -8 v 9 Q 0 71 82 1 v -9 Q 0 62 -82 -8 Z", "#b6d4ea", "#7aa7cc")
    out += shape(face, "#ddeefb", "#7aa7cc")
    return out + shape("M -48 -14 L -18 -28 L -6 -16 L -36 -2 Z", "#ffffff", "none")


def screen_art():
    """The phosphor coating: stripes of the three colours, scanned line by line."""
    stripes = "".join(rect(5 * i, 0, 4, 100, BEAMS[i % 3], "none") for i in range(20))
    lines = "".join(rect(0, y, 100, 5, "#000000", "none", extra='opacity="0.6"') for y in range(8, 100, 16))
    out = plate(stripes + lines, DARK)
    return out + "".join(shape(f"M {x} -58 L 0 0", stroke=c, width=2) for x, c in zip((-22, 0, 22), BEAMS))


def output_art():
    """You."""
    out = shape("M -66 0 Q 0 -54 66 0 Q 0 54 -66 0 Z", "#ffffff", DARK, 2.5)
    out += oval(0, 0, 24, 24, "#6c5eb5", DARK) + oval(0, 0, 11, 11, DARK, "none")
    return out + oval(8, -8, 5, 5, "#ffffff", "none")


def surround_art():
    """A lit screen, and its light on the dark around it."""
    out = "".join(rect(-62 - d, -42 - d, 124 + 2 * d, 84 + 2 * d, "#6c5eb5", "none", 8 + d, 'opacity="0.13"')
                  for d in (24, 16, 9, 3))
    return out + rect(-62, -42, 124, 84, "#a5a5ff", DARK, 6)


DRAWINGS = [source_art, encode_art, cable_art, gun_art, mask_art, supply_art, yoke_art,
            halation_art, glass_art, screen_art, output_art,
            surround_art]


def tag(x, y, number, name, to):
    """A numbered label with a line to the part it names."""
    return (shape(f"M {x} {y} L {to[0]} {to[1]}", stroke="#8b949e", width=1)
            + oval(to[0], to[1], 2.5, 2.5, INK, "none")
            + oval(x, y, 13, 13, DARK, "none")
            + text(x, y + 4, number, 11, "#ffffff", 'text-anchor="middle" font-weight="bold"')
            + text(x, y + 27, name, 11.5, extra='text-anchor="middle"'))


def cutaway():
    """The tube sliced down the middle, its parts in their true order. Drawn 900 x 320."""
    out = rect(20, 30, 860, 300, "#ffffff", "#d0d7de", 10)
    out += text(38, 56, "Where the parts sit", 16, extra='font-weight="bold"')
    out += text(38, 74, "A side-on cutaway, not to scale. Numbers match the stages below.", 12, "#656d76")

    # Outside the tube: the picture source, the encoder and the cable into the set.
    out += rect(40, 154, 40, 32, "#6c5eb5", DARK, 3) + rect(48, 161, 24, 18, "#a5a5ff", "none")
    out += rect(106, 158, 34, 24, DARK, r=3) + shape("M 80 170 H 106", stroke=DARK, width=3)
    out += shape("M 140 170 C 158 170, 160 196, 176 190 S 188 170, 204 170", stroke=DARK, width=4)

    # The envelope: neck, funnel and faceplate.
    out += shape("M 204 150 H 340 C 420 146, 500 88, 640 72 Q 676 170 640 268 "
                 "C 500 252, 420 194, 340 190 H 204 Z", "#eef4fa", INK, 2)
    out += shape("M 640 72 Q 676 170 640 268 L 658 272 Q 698 170 658 68 Z", "#b6d4ea", "#7aa7cc")

    # The gun, and three beams bent by the yoke, crossing at the mask.
    for y, colour in zip((158, 170, 182), BEAMS):
        out += rect(214, y - 4, 50, 8, "#c9d1d9")
        out += shape(f"M 264 {y} H 350 Q 390 {y} 430 {(y - 170) * 0.8 + 154} L 631 112",
                     stroke=colour, width=1.5)
        out += shape(f"M 631 112 L 653 {112 - (y - 170) * 0.6}", stroke=colour, width=1.5)

    out += shape("M 622 86 Q 650 170 622 254", stroke=DARK, width=4, extra='stroke-dasharray="7 4"')
    out += shape("M 640 72 Q 676 170 640 268", stroke="#30a46c", width=4)
    for y in (132, 196):  # the yoke, above and below the neck
        out += shape(f"M 334 {y} L 386 {y - 8 if y < 170 else y + 8} v 18 L 334 {y + 14 if y < 170 else y + 12} Z",
                     "#c2703d")
    out += rect(462, 98, 24, 14, DARK, r=4)  # the high voltage connector
    out += shape("M 474 98 C 474 80, 440 76, 426 92", stroke="#e5484d", width=4)
    out += oval(584, 87, 7, 7, "#c2703d") + oval(584, 253, 7, 7, "#c2703d")  # degaussing coil

    # What is around the face, catching its light.
    for y, way in ((72, -1), (268, 1)):
        out += rect(646, y + (2 if way > 0 else -16), 26, 14, "#57606a", DARK, 3)
        out += shape(f"M 666 {y - 22 * way} L 664 {y + way}", stroke="#e8a000", width=1.5,
                     extra='stroke-dasharray="2 3"')

    # Light leaving the glass for the viewer.
    out += shape("M 690 170 H 782", stroke="#e8a000", width=2.5, extra='stroke-dasharray="3 5"')
    out += shape("M 788 170 Q 818 146 848 170 Q 818 194 788 170 Z", "#ffffff", DARK, 2)
    out += oval(810, 170, 9, 9, "#6c5eb5", DARK)

    out += tag(60, 236, "01", "Source", (60, 186))
    out += tag(123, 112, "02", "Encode", (123, 158))
    out += tag(172, 236, "03", "Cable", (172, 190))
    out += tag(239, 236, "04", "Gun", (239, 186))
    out += tag(360, 256, "07", "Deflection", (360, 209))
    out += tag(376, 92, "06", "Supply", (464, 104))
    out += tag(520, 278, "07", "Degauss coil", (579, 257))
    out += tag(532, 50, "05", "Mask", (630, 108))
    out += tag(620, 296, "10", "Phosphor", (653, 220))
    out += tag(722, 92, "08", "Halation", (670, 124))
    out += tag(722, 236, "09", "Glass", (676, 188))
    out += tag(818, 236, "11", "Your eye", (818, 182))
    out += tag(722, 296, "12", "Surround", (672, 277))
    return out


def bullets(effects):
    """(text, kind, first line of its bullet) for every printed line."""
    return [(part, kind, i == 0)
            for words, kind in effects
            for i, part in enumerate(textwrap.wrap(words, WRAP))]


def draw():
    out, y, centres = [f'<g transform="translate(0 72)">{cutaway()}</g>'], 420, []
    for (shader, title, summary, effects), drawing in zip(STAGES, DRAWINGS):
        height = max(ROW, 74 + LINE * len(bullets(effects)))
        middle = y + height / 2
        centres.append(middle)
        out.append(f'<g transform="translate({ART} {middle})">{drawing()}</g>')
        out.append(shape(f"M {ART + 110} {middle} H {SPINE - 18}", stroke="#d0d7de"))
        out.append(rect(CARD, y + 6, WIDTH - CARD - 20, height - 12, "#ffffff", "#d0d7de", 10))
        out.append(oval(SPINE, middle, 17, 17, DARK, "none"))
        out.append(text(SPINE, middle + 5, shader[:2], 13, "#ffffff", 'text-anchor="middle" font-weight="bold"'))
        out.append(text(CARD + 18, y + 31, title, 16, extra='font-weight="bold"'))
        out.append(text(WIDTH - 36, y + 31, shader + ".slang", 11, "#656d76", 'text-anchor="end"'))
        out.append(text(CARD + 18, y + 49, summary, 12, "#656d76", 'font-style="italic"'))
        line_y = y + 71
        for words, kind, first in bullets(effects):
            if first:
                out.append(oval(CARD + 24, line_y - 4, 4, 4, COLOURS[kind], "none"))
            out.append(text(CARD + 36, line_y, words))
            line_y += LINE
        y += height

    # The timeline, behind everything on it.
    spine = shape(f"M {SPINE} {centres[0]} V {centres[-1]}", stroke="#8b949e", width=4)

    # The axis the parts are pulled apart along.
    axis = shape(f"M {ART} {centres[0]} V {centres[-1]}", stroke="#afb8c1", extra='stroke-dasharray="2 6"')

    head = [
        text(20, 36, "CRT-me: the path of the signal", 22, extra='font-weight="bold"'),
        text(20, 60, "desktop \u2192 signal \u2192 cable \u2192 electron beam \u2192 phosphor screen \u2192 glass \u2192 you",
             13, "#656d76"),
    ]
    x = 20
    for kind, name in (("s", "Simulated"), ("e", "Emulated (imitated for your monitor)"), ("p", "Overlay housekeeping")):
        head.append(oval(x + 5, 82, 5, 5, COLOURS[kind], "none"))
        head.append(text(x + 16, 86, name))
        x += 30 + 7 * len(name)
    y += 24
    for note in [
        "Numbers follow the shader files, which are not quite the order of the journey. The program runs some",
        "steps differently: 05, 07, 09 and 10 serve the final pass (11); 06 and 08 prepare what it reads.",
        "The overlay's own buttons and handles are not part of the television, and are left out.",
        "Drawings are schematic, not to scale. Many strengths are assumed rather than measured from a real set.",
    ]:
        head.append(text(20, y, note, 12, "#656d76"))
        y += 18
    return "\n".join([
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{y}" '
        f'viewBox="0 0 {WIDTH} {y}" font-family="Segoe UI, Helvetica, Arial, sans-serif">',
        rect(0, 0, "100%", "100%", "#f6f8fa", "none", 12),
        *head, axis, spine, *out, "</svg>", ""])


if __name__ == "__main__":
    OUT.write_text(draw(), encoding="utf-8", newline="\n")
    print("wrote", OUT)
