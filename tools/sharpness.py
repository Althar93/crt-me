"""Compares photographs of a CRT with reference renders in grey: scanlines, mask and sharpness.

    python tools/sharpness.py           measure every photograph listed
    python tools/sharpness.py --check   measure renders given a known blur, to test the measuring

The list is testcards/local/sharpness.json, which git ignores, as it does the photographs.
Each entry gives the photograph, the screen's rectangle in it, the picture that was shown and its
width in the signal, the unit, the standard and the input. Sheets go to testcards/local/sharpness.

Only luminance is looked at. The camera's tone curve is allowed for by one monotonic curve from
the render to the photograph, fitted on blocks far larger than the mask, so that it sets
brightness and contrast without saying anything about detail.
"""
import argparse
import json
import math
import pathlib
import struct
import subprocess

import numpy as np
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
LOCAL = ROOT / "testcards" / "local"
OUT = LOCAL / "sharpness"
LUMA = np.array([0.2126, 0.7152, 0.0722], np.float32)
TILE, PADDED = 128, 512
BANDS = [(0.02, 0.05), (0.05, 0.09), (0.09, 0.14)]  # cycles per photograph pixel, below the lines
CHECK_BLUR = 1.0  # pixels


def linear(image):
    v = np.asarray(image.convert("RGB"), np.float32) / 255
    return np.where(v <= 0.04045, v / 12.92, ((v + 0.055) / 1.055) ** 2.4) @ LUMA


def grey(light):
    v = np.clip(light, 0, 1)
    v = np.where(v <= 0.0031308, v * 12.92, 1.055 * v ** (1 / 2.4) - 0.055)
    return Image.fromarray(np.round(v * 255).astype(np.uint8))


def read_exr(path):
    """The uncompressed float EXR that --render writes, as height x width x RGB."""
    data = path.read_bytes()
    head = data.index(b"screenWindowWidth\0float\0") + 24 + 4 + 4 + 1
    box = data.index(b"dataWindow\0box2i\0") + 17 + 4
    width, height = (v + 1 for v in struct.unpack("<2i", data[box + 8:box + 16]))
    rows = np.frombuffer(data, np.dtype([("at", "<i4", 2), ("bgr", "<f4", (3, width))]), height, head + 8 * height)
    return np.moveaxis(rows["bgr"], 1, 2)[..., ::-1]


def render(case, size, exe):
    """One field of the reference render, in luminance, at twice the given size."""
    picture = Image.open(LOCAL / case["picture"]).convert("RGB")
    lines = 240 if case["standard"] == "ntsc" else 288
    if picture.width != case["across"]:
        # Whole pixels, never mixed: averaging an enlarged screenshot smears its lettering.
        picture = picture.resize((case["across"], round(picture.height * case["across"] / picture.width)), Image.NEAREST)
    card = Image.new("RGB", (case["across"], lines))
    card.paste(picture, (0, (lines - picture.height) // 2))
    card.save(OUT / "card.png")
    width = 2 * size[0]
    subprocess.run([str(exe), "--render", str(OUT / "card.png"), str(OUT / "render.exr"), str(width), str(width * 3 // 4),
                    "--standard", case["standard"], "--signal", str(case["across"]), "--input", case["input"],
                    "--condition", "typical", "--room", "0", "--overscan",  # as the set hides its edges
                    "--unit", str(ROOT / "units" / f"{case['unit']}.json")], check=True)
    light = np.ascontiguousarray(read_exr(OUT / "render.exr") @ LUMA, np.float32)
    (OUT / "render.exr").unlink()
    return light


def affine(p, size, scale=1):
    """From photograph pixels to render pixels, for an image `scale` times the photograph's size."""
    sx, sy, tx, ty, turn = p
    w, h = size
    c, s = math.cos(turn), math.sin(turn)
    a, b, d, e = c * sx, -s * sy, s * sx, c * sy
    x = w / 2 + tx * w - a * w / 2 - b * h / 2
    y = w * 3 / 8 + ty * h - d * w / 2 - e * h / 2
    return (a, b, x * scale, d, e, y * scale)


def register(photo, ours):
    """Where the photograph lies on the render, by the correlation of their blurred brightness."""
    def small(light):
        image = Image.fromarray(np.ascontiguousarray(light, np.float32), "F")
        v = np.asarray(image.resize((light.shape[1] // 4, light.shape[0] // 4), Image.BOX))
        v = sum(np.roll(v, (i, j), (0, 1)) for i in (-1, 0, 1) for j in (-1, 0, 1)) / 9
        return Image.fromarray(np.ascontiguousarray(v, np.float32), "F")

    a, b = small(photo), small(ours)
    target = np.asarray(a).ravel()
    target = (target - target.mean()) / target.std()

    def score(p):
        v = np.asarray(b.transform(a.size, Image.AFFINE, affine(p, a.size), Image.BILINEAR)).ravel()
        return float(np.dot((v - v.mean()) / (v.std() + 1e-9), target)) / v.size

    starts = [[sx, sy, tx, ty, 0.0] for sx in (0.9, 0.95, 1.0, 1.05) for sy in (0.85, 0.9, 0.95, 1.0)
              for tx in (-0.04, 0, 0.04) for ty in (-0.04, 0, 0.04)]
    best = max(starts, key=score)
    top, steps = score(best), [0.02, 0.02, 0.02, 0.02, 0.01]
    while steps[0] > 0.0005:
        moved = False
        for i in range(5):
            for way in (1, -1):
                trial = best.copy()
                trial[i] += way * steps[i]
                if (found := score(trial)) > top:
                    best, top, moved = trial, found, True
        if not moved:
            steps = [step / 2 for step in steps]
    return best, top


def toned(photo, ours):
    """The render through the S-shaped curve, with a floor, that best gives the photograph's blocks."""
    h, w = photo.shape
    block = 24
    rows, cols = h // block, w // block
    where = np.random.default_rng(1).integers(0, block, (2, 64))  # not a grid, which the mask would beat with
    ys = (np.arange(rows)[:, None, None] * block + where[0]).repeat(cols, axis=1)
    xs = (np.arange(cols)[None, :, None] * block + where[1]).repeat(rows, axis=0)
    want = photo[:rows * block, :cols * block].reshape(rows, block, cols, block).mean(axis=(1, 3)).ravel()
    samples = np.clip(ours[ys, xs].reshape(rows * cols, -1), 0, None)
    typical = float(np.median(samples.mean(axis=1))) + 1e-6

    def shape(v, middle, contrast):
        p = (v / (middle * typical)) ** contrast
        return p / (1 + p)

    best = None
    for middle in np.geomspace(0.1, 10, 41):
        for contrast in np.linspace(0.6, 2.6, 21):
            basis = np.stack([np.ones_like(want), shape(samples, middle, contrast).mean(axis=1)], axis=1)
            floor, rise = np.linalg.lstsq(basis, want, rcond=None)[0]
            error = float(np.mean((basis @ (floor, rise) - want) ** 2))
            if best is None or error < best[0]:
                best = error, middle, contrast, floor, rise
    _, middle, contrast, floor, rise = best
    return np.clip(floor + rise * shape(np.clip(ours, 0, None), middle, contrast), 0, 1)


def tiles(light):
    h, w = light.shape
    for y in range(int(h * 0.06), int(h * 0.94) - TILE, TILE // 2):
        for x in range(int(w * 0.06), int(w * 0.94) - TILE, TILE // 2):
            yield light[y:y + TILE, x:x + TILE]


def wave(tile, fx, fy):
    """The complex amplitude, relative to the mean, of one frequency in a windowed tile."""
    window = np.hanning(TILE)
    t = (tile / tile.mean() - 1) * np.outer(window, window)
    across = np.exp(-2j * np.pi * fx * np.arange(TILE))
    down = np.exp(-2j * np.pi * fy * np.arange(TILE))
    return 2 * complex(down @ t @ across) / window.sum() ** 2


def measure(light, line_frequency, stripe_frequency):
    """Medians over the tiles: period and depth of the lines and stripes, and detail in each band."""
    window = np.hanning(TILE)
    fx = np.fft.fftfreq(PADDED)[None, :]
    fy = np.fft.fftfreq(PADDED)[:, None]
    lines_in = (np.abs(fx) < 0.02) & (fy > line_frequency * 0.75) & (fy < line_frequency * 1.3)
    stripes_in = (np.abs(fy) < 0.02) & (fx > stripe_frequency * 0.8) & (fx < stripe_frequency * 1.2)
    bands = {"across": [(np.abs(fy) < 0.02) & (np.abs(fx) >= low) & (np.abs(fx) < high) for low, high in BANDS],
             "down": [(np.abs(fx) < 0.02) & (np.abs(fy) >= low) & (np.abs(fy) < high) for low, high in BANDS]}
    found = []
    for tile in tiles(light):
        if tile.mean() < 0.08 or (tile > 0.95).mean() > 0.2:  # too dark to tell, or clipped flat
            found.append(None)
            continue
        spectrum = np.fft.fft2((tile / tile.mean() - 1) * np.outer(window, window), s=(PADDED, PADDED))
        power = np.abs(spectrum) ** 2
        one = {}
        for name, inside in (("line", lines_in), ("stripe", stripes_in)):
            y, x = np.unravel_index(np.argmax(np.where(inside, power, 0)), power.shape)
            peak_x, peak_y = fx[0, x], fy[y, 0]
            first = wave(tile, peak_x, peak_y)
            one[name] = abs(first), 1 / math.hypot(peak_x, peak_y)
            if name == "line":
                second = wave(tile, 2 * peak_x, 2 * peak_y)
                # The second harmonic against the first, its phase taken from the first's crest.
                one["shape"] = second * np.exp(-2j * np.angle(first)) / (abs(first) + 1e-9)
        for way, masks in bands.items():
            one[way] = [math.sqrt(power[inside].mean()) for inside in masks]
        found.append(one)
    return found


def summarise(photo, ours):
    """Figures for both, from the tiles that could be measured in both."""
    both = [(a, b) for a, b in zip(photo, ours) if a and b]
    out = {"tiles": len(both)}
    for i, label in enumerate(("photo", "render")):
        side = [pair[i] for pair in both]
        out[label] = {name: tuple(np.median([t[name] for t in side], axis=0)) for name in ("line", "stripe")}
        out[label]["shape"] = complex(np.median([t["shape"].real for t in side]), np.median([t["shape"].imag for t in side]))
    for way in ("across", "down"):
        ratio = np.median([[p / max(o, 1e-9) for p, o in zip(a[way], b[way])] for a, b in both], axis=0)
        ratio = ratio / ratio[0]
        low, high = (sum(BANDS[0]) / 2, sum(BANDS[-1]) / 2)
        # The Gaussian blur that would lose as much between the lowest band and the highest.
        lost = -math.log(ratio[-1])
        sigma = math.copysign(math.sqrt(abs(lost) / (2 * math.pi ** 2 * (high ** 2 - low ** 2))), lost)
        out[way] = ratio, sigma
    return out


def report(name, out, correlation):
    print(f"\n{name}: {out['tiles']} tiles, photograph and render aligned with correlation {correlation:.2f}")
    print(f"  {'':34}{'photograph':>12}{'render':>12}")
    for part, label in (("line", "scanlines"), ("stripe", "mask stripes")):
        for i, what in enumerate(("depth", "period, pixels")):
            index = 0 if what == "depth" else 1
            print(f"  {label + ' ' + what:34}{out['photo'][part][index]:12.3f}{out['render'][part][index]:12.3f}")
    for side in ("photo", "render"):
        out[side]["second"] = abs(out[side]["shape"])
    print(f"  {'scanline 2nd harmonic / 1st':34}{out['photo']['second']:12.3f}{out['render']['second']:12.3f}")
    for way in ("across", "down"):
        ratio, sigma = out[way]
        print(f"  detail {way}, photograph / render by band: {np.round(ratio, 2)}; as a blur, sigma {sigma:+.2f} px")


def sheet(name, photo, ours):
    h, w = photo.shape
    out = Image.new("L", (2 * w + 12, h + 28 + 720 + 28), 20)
    draw = ImageDraw.Draw(out)
    patch = (w // 2 - 120, h // 3 - 90, w // 2 + 120, h // 3 + 90)
    for i, (label, light) in enumerate((("photograph", photo), ("render, toned to the photograph", ours))):
        x = i * (w + 12)
        draw.text((x + 6, 6), label, fill=255, font_size=20)
        out.paste(grey(light), (x, 28))
        out.paste(grey(light).crop(patch).resize((960, 720), Image.BICUBIC), (x, h + 56))
    out.save(OUT / f"{name}.png")


def blurred(light, sigma):
    reach = math.ceil(3 * sigma)
    k = np.exp(-0.5 * (np.arange(-reach, reach + 1) / sigma) ** 2)
    k /= k.sum()
    for axis in (0, 1):
        wide = np.pad(light, [(reach, reach) if a == axis else (0, 0) for a in (0, 1)], mode="edge")
        light = sum(weight * wide.take(range(i, i + light.shape[axis]), axis=axis) for i, weight in enumerate(k))
    return light


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="measure renders with a known blur instead")
    parser.add_argument("--exe", type=pathlib.Path, default=ROOT / "build" / "Release" / "crt-me.exe")
    args = parser.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    for case in json.loads((LOCAL / "sharpness.json").read_text(encoding="utf-8")):
        x0, y0, x1, y1 = case["screen"]
        size = (x1 - x0, y1 - y0)
        big = render(case, size, args.exe)
        image = Image.fromarray(big, "F")
        small = np.asarray(image.resize((image.width // 2, image.height // 2), Image.BOX))
        photo = linear(Image.open(LOCAL / case["photo"]).crop(case["screen"]))
        p, correlation = register(photo, small)
        # Warped at twice the size, then averaged, as a camera's pixels take in the light.
        placed = image.transform((2 * size[0], 2 * size[1]), Image.AFFINE, affine(p, size, 2), Image.BICUBIC)
        placed = np.clip(np.asarray(placed.resize(size, Image.BOX)), 0, None)
        if args.check:  # a "photograph" made from the render itself
            photo = blurred(placed, CHECK_BLUR)
            photo = photo / np.percentile(photo, 99) * 0.7 + 0.01
        ours = toned(photo, placed)

        unit = json.loads((ROOT / "units" / f"{case['unit']}.json").read_text(encoding="utf-8"))
        lines = 240 if case["standard"] == "ntsc" else 288
        line_frequency = lines / size[1]
        stripe_frequency = unit["screen"]["widthMm"] / unit["mask"]["pitchMm"] / size[0]
        out = summarise(measure(photo, line_frequency, stripe_frequency),
                        measure(ours, line_frequency, stripe_frequency))
        report(case["name"], out, correlation)
        if args.check:
            for part in ("line", "stripe"):
                f = 1 / out["render"][part][1]
                print(f"  check: {part} depth should be about {math.exp(-2 * (math.pi * CHECK_BLUR * f) ** 2):.2f}"
                      f" of the render's, is {out['photo'][part][0] / out['render'][part][0]:.2f}")
            print(f"  check: the blur should be about {CHECK_BLUR:+.2f} px")
        else:
            sheet(case["name"], photo, ours)
    (OUT / "card.png").unlink()


if __name__ == "__main__":
    main()
