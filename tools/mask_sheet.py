"""Makes a sheet of close-ups of every TV unit's mask, for working on their shapes.

    python tools/mask_sheet.py                          every unit, into testcards/local/masks/latest
    python tools/mask_sheet.py --name before            ... kept under a name of its own
    python tools/mask_sheet.py --against before         ... each close-up beside how it was then
    python tools/mask_sheet.py --unit sony --build      only units whose file name has "sony"; build first
    python tools/mask_sheet.py --zoom                   how each mask holds up as the output shrinks or grows
    python tools/mask_sheet.py --docs                   remake the pictures on docs/04-masks.md

Writes default.png (as seen by default) and tube.png (the mask itself, without the tone map). Each panel is the
same few millimetres of screen, rendered by crt-me.exe from flat white, grey, red and dim red.
With --zoom it writes zoom-area.png (the same patch of screen at each size, its pixels enlarged)
and zoom-pixels.png (the pixels as they are, where moire would show), from grey as seen by default. Each
size is given in output pixels per mask repeat, and "light" is the patch's mean brightness in linear
light, which should hardly change with size.
Changes to unit files show at once; changes to shaders or code need --build. Needs NumPy and Pillow.
"""
import argparse
import json
import pathlib
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFont

from sharpness import read_exr

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "Release" / "crt-me.exe"
OUT = ROOT / "testcards" / "local" / "masks"  # not kept in git

# Name, colour, and the quarter of the source it fills (its centre, as fractions).
PATCHES = [("White", (255, 255, 255), (0.25, 0.25)), ("Grey (35%)", (90, 90, 90), (0.75, 0.25)),
           ("Red", (255, 0, 0), (0.25, 0.75)), ("Dim red (35%)", (90, 0, 0), (0.75, 0.75))]
KINDS = {"slot": "slot mask", "grille": "aperture grille", "dot": "dot mask"}
AREA_MM = (9.0, 6.0)   # of screen in each panel
PANEL = (360, 240)
BACKGROUND = (111, 109, 199)  # the C64 border in testcards/c64-pal.png
PAGE_ZOOM_UNITS = ["commodore-1702", "13m51", "8513"]  # one of each kind, for docs/04-masks.md
LARGEST = 7600         # pixels across a render; much more and it fails
ZOOMS = [1.5, 2, 3, 4, 6, 12]  # output pixels per mask repeat
# Common screens, for the true-size pictures: file name, and pixels to a millimetre.
SCREENS = [("1080p", 3.61),  # 24-inch 1920 x 1080
           ("1440p", 4.30),  # 34-inch 3440 x 1440, or 27-inch 2560 x 1440
           ("4k", 6.42)]     # 27-inch 3840 x 2160
SLICE_MM = (112.0, 46.0)
GRAIN = ["Off", "Low", "Medium (default)", "High"]
PAGE_GRAIN_UNITS = ["default", "commodore-1702", "13m51", "8513"]


def font(size, bold=False):
    try:
        return ImageFont.truetype("arialbd.ttf" if bold else "arial.ttf", size)
    except OSError:
        return ImageFont.load_default(size)


def read_units(wanted):
    units = []
    for path in sorted((ROOT / "units").glob("*.json")):
        if wanted and not any(word.lower() in path.stem.lower() for word in wanted):
            continue
        unit = json.loads(path.read_text(encoding="utf-8"))
        units.append((path, unit))
    order = list(KINDS)
    units.sort(key=lambda u: (order.index(u[1]["mask"]["type"]), u[1]["mask"]["pitchMm"], u[0].name))
    return units


def make_source(path):
    image = Image.new("RGB", (320, 240))
    draw = ImageDraw.Draw(image)
    for _, colour, (x, y) in PATCHES:
        left, top = int((x - 0.25) * 320), int((y - 0.25) * 240)
        draw.rectangle((left, top, left + 159, top + 119), fill=colour)
    image.save(path)


def encoded(light):
    """Linear light as an sRGB picture."""
    v = np.clip(light, 0, 1)
    v = np.where(v <= 0.0031308, v * 12.92, 1.055 * v ** (1 / 2.4) - 0.055)
    return Image.fromarray(np.round(v * 255).astype(np.uint8))


def render(path, unit, scale, seen, source, temp, grain=0):
    """The set drawn at a number of pixels to a millimetre (fewer, if that would be too large)."""
    height_mm = unit.get("screen", {}).get("heightMm", 203)
    scale = min(scale, LARGEST / (height_mm * 4 / 3))
    height = round(height_mm * scale)
    width = height * 4 // 3
    # Without the tone map is the reference render, whose light is encoded here, clipped at white.
    rendered = temp / ("render.png" if seen else "render.exr")
    # Everything that could differ from one run to the next is fixed here.
    subprocess.run([str(EXE), "--render", str(source), str(rendered), str(width), str(height),
                    "--unit", str(path), "--standard", "ntsc", "--input", "rgb", "--flat",
                    "--no-halation", "--no-trails", "--grain", str(grain), "--condition", "faultless"], check=True)
    if seen:
        with Image.open(rendered) as opened:
            image = opened.convert("RGB")
    else:
        image = encoded(read_exr(rendered))
    rendered.unlink()
    return image, scale


def around(image, patch, width, height):
    """The box of that size about the middle of one of the source's patches."""
    x, y = PATCHES[patch][2]
    cx, cy = int(image.width * x), int(image.height * y)
    return (cx - width / 2, cy - height / 2, cx + width / 2, cy + height / 2)


def close_ups(path, unit, seen, source, temp):
    """The four panels of one unit."""
    image, scale = render(path, unit, 20.0, seen, source, temp)
    half_w, half_h = round(AREA_MM[0] * scale / 2), round(AREA_MM[1] * scale / 2)
    return [image.crop(tuple(map(int, around(image, i, 2 * half_w, 2 * half_h)))).resize(PANEL, Image.LANCZOS)
            for i in range(len(PATCHES))]


def light(image):
    """The mean brightness in linear light, 0 to 1."""
    linear = [((v / 255 + 0.055) / 1.055) ** 2.4 if v > 10 else v / 255 / 12.92 for v in range(256)]
    counts = image.histogram()
    means = [sum(n * l for n, l in zip(counts[c * 256:(c + 1) * 256], linear)) for c in range(3)]
    return (0.2126 * means[0] + 0.7152 * means[1] + 0.0722 * means[2]) / (image.width * image.height)


def zoomed(path, unit, source, temp):
    """Grey at each size: the same millimetres enlarged, and the pixels as they are."""
    areas, pixels = [], []
    pitch = unit["mask"]["pitchMm"]
    for repeats in ZOOMS:
        image, scale = render(path, unit, repeats / pitch, True, source, temp)
        # The same patch of screen every time, so only the number of pixels differs.
        area = image.resize(PANEL, Image.NEAREST, box=around(image, 1, AREA_MM[0] * scale, AREA_MM[1] * scale))
        actual = image.crop(tuple(map(int, around(image, 1, *PANEL))))
        level = light(image.crop(tuple(map(int, around(image, 1, 40 * scale, 30 * scale)))))
        label = f"{scale * pitch:.1f} px, light {level:.3f}"
        for panels, panel in ((areas, area), (pixels, actual)):
            ImageDraw.Draw(panel).rectangle((0, 0, 190, 22), fill=(0, 0, 0))
            ImageDraw.Draw(panel).text((5, 2), label, font=font(15), fill="white")
            panels.append(panel)
    return areas, pixels


def true_size(units, scale, path):
    """A slice of each set as large as in life on a screen of that many pixels to a millimetre,
    where the four patches meet, its pixels untouched."""
    width, height = (round(mm * scale) for mm in SLICE_MM)
    gap, label, columns = 16, 30, 3
    rows = (len(units) + columns - 1) // columns
    image = Image.new("RGB", (columns * (width + gap) + gap, rows * (height + label + gap) + gap), BACKGROUND)
    draw = ImageDraw.Draw(image)
    with tempfile.TemporaryDirectory() as folder:
        temp = pathlib.Path(folder)
        make_source(temp / "source.png")
        for n, (file, unit) in enumerate(units):
            print(f"true size: {file.stem}", flush=True)
            drawn, _ = render(file, unit, scale, True, temp / "source.png", temp)
            left, top = drawn.width // 2 - width // 2, drawn.height // 2 - height // 2
            x, y = gap + n % columns * (width + gap), gap + n // columns * (height + label + gap)
            draw.text((x, y), unit["name"], font=font(17, True), fill="white")
            image.paste(drawn.crop((left, top, left + width, top + height)), (x, y + label))
    image.save(path)
    print(path)


def grain_cards(units, out):
    """White, close up, at each strength of the emulated phosphor grain, with the mask itself (no tone map)."""
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        temp = pathlib.Path(folder)
        make_source(temp / "source.png")
        rows = []
        for path, unit in units:
            panels = []
            for level in range(len(GRAIN)):
                print(f"grain {GRAIN[level]}: {path.stem}", flush=True)
                image, scale = render(path, unit, 28.0, False, temp / "source.png", temp, level)
                box = around(image, 0, 4.5 * scale, 3.0 * scale)
                panels.append(image.resize(PANEL, Image.LANCZOS, box=box))
            rows.append((path, unit, panels))
    write(GRAIN, rows, out, "grain", None)


def sheet(titles, rows, before, path):
    """titles: one for each column. rows: (unit file, unit, panels). before: the folder to compare with, or None."""
    left, top, gap, pair_gap = 330, 62, 8, 3
    step = (PANEL[0] * 2 + pair_gap if before else PANEL[0]) + gap * (3 if before else 1)
    image = Image.new("RGB", (left + len(titles) * step, top + len(rows) * (PANEL[1] + gap)), BACKGROUND)
    draw = ImageDraw.Draw(image)
    for i, title in enumerate(titles):
        draw.text((left + i * step + 8, 8), title, font=font(20, True), fill="white")
        if before:
            draw.text((left + i * step + 8, 36), "before", font=font(17), fill="white")
            draw.text((left + i * step + PANEL[0] + pair_gap + 8, 36), "now", font=font(17), fill="white")
    changed = []
    for row, (file, unit, panels) in enumerate(rows):
        y = top + row * (PANEL[1] + gap)
        mask = unit["mask"]
        lines = [f"{KINDS[mask['type']]}, pitch {mask['pitchMm']} mm"]
        if "slotPitchMm" in mask:
            lines.append(f"slot pitch {mask['slotPitchMm']} mm")
        different = False
        for i, panel in enumerate(panels):
            x = left + i * step
            if before:
                old = before / f"{file.stem}-{i}.png"
                if old.exists():
                    with Image.open(old) as was:
                        image.paste(was, (x, y))
                        different |= ImageChops.difference(was.convert("RGB"), panel).getbbox() is not None
                else:
                    draw.text((x + 8, y + 8), "not there before", font=font(17), fill="white")
                    different = True
                x += PANEL[0] + pair_gap
            image.paste(panel, (x, y))
        if before:
            lines.append("changed" if different else "no change")
            if different:
                changed.append(file.stem)
        draw.text((10, y + 70), unit["name"], font=font(20, True), fill="white")
        for n, line in enumerate(lines):
            draw.text((10, y + 100 + 24 * n), line, font=font(17), fill="white")
    image.save(path)
    return changed


def write(titles, rows, out, kind, against):
    """Keeps the panels, for a later run to compare with, and writes the sheet."""
    folder = out / kind
    folder.mkdir(exist_ok=True)
    for path, _, panels in rows:
        for i, panel in enumerate(panels):
            panel.save(folder / f"{path.stem}-{i}.png")
    changed = sheet(titles, rows, OUT / against / kind if against else None, out / f"{kind}.png")
    print(out / f"{kind}.png")
    if against:
        print(f"changed since '{against}': {', '.join(changed) or 'nothing'}")


def make(units, zoom, out, against):
    """The colour sheets, or with zoom the size sheets, of these units, in the folder out."""
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        temp = pathlib.Path(folder)
        source = temp / "source.png"
        make_source(source)
        if zoom:
            titles = [f"{z} px per repeat" for z in ZOOMS]
            rows = {"zoom-area": [], "zoom-pixels": []}
            for path, unit in units:
                print(f"zoom: {path.stem}", flush=True)
                for kind, panels in zip(rows, zoomed(path, unit, source, temp)):
                    rows[kind].append((path, unit, panels))
            for kind in rows:
                write(titles, rows[kind], out, kind, against)
            return
        titles = [name for name, _, _ in PATCHES]
        for seen in (True, False):
            kind = "default" if seen else "tube"
            rows = []
            for path, unit in units:
                print(f"{kind}: {path.stem}", flush=True)
                rows.append((path, unit, close_ups(path, unit, seen, source, temp)))
            write(titles, rows, out, kind, against)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--name", default="latest", help="folder to write under testcards/local/masks")
    parser.add_argument("--against", help="name of an earlier run to set beside this one")
    parser.add_argument("--unit", nargs="*", help="only units whose file name contains one of these")
    parser.add_argument("--zoom", action="store_true", help="each mask at a range of output sizes")
    parser.add_argument("--docs", action="store_true", help="remake the pictures on the mask page")
    parser.add_argument("--build", action="store_true", help="build crt-me first")
    args = parser.parse_args()

    if args.against == args.name:
        sys.exit("--against must name a different run from the one being made (see --name).")
    if args.against and not (OUT / args.against).is_dir():
        sys.exit(f"There is no earlier run called '{args.against}' in {OUT}.")
    if args.build:
        subprocess.run(["cmake", "--build", str(ROOT / "build"), "--config", "Release"], check=True,
                       stdout=subprocess.DEVNULL)
    if not EXE.exists():
        sys.exit(f"{EXE} is not there: build first, or pass --build.")
    units = read_units(args.unit)
    if not units:
        sys.exit("No unit matches.")

    if not args.docs:
        make(units, args.zoom, OUT / args.name, args.against)
        return
    out = OUT / "docs"
    images = ROOT / "docs" / "images"
    make(read_units(None), False, out, None)
    make(read_units(PAGE_ZOOM_UNITS), True, out, None)
    for screen, scale in SCREENS:  # PNG: no compression marks
        true_size(read_units(None), scale, images / f"masks-true-size-{screen}.png")
    grain_cards(read_units(PAGE_GRAIN_UNITS), out)
    for sheet_name, page_name in (("grain", "masks-grain"), ("default", "masks-default"), ("tube", "masks-tube"),
                                  ("zoom-area", "masks-zoom")):
        with Image.open(out / f"{sheet_name}.png") as image:
            image.save(images / f"{page_name}.jpg", quality=90)
        print(images / f"{page_name}.jpg")


if __name__ == "__main__":
    main()
