"""Renders a picture as a physically simulated set would show it. Slow, and separate from CRT-me.

    python tools/reference/render.py testcards/c64-pal.png out.png --standard c64

Writes out.png to look at and out.npy, the same picture in linear light without clipping,
for measuring against.
"""
import argparse
import pathlib
import time

import numpy as np
from PIL import Image

import glass
import screen
import signals
from sets import FAULTS, load_tube

WHITE_9300K = (0.2831, 0.2971)
WHITE_D65 = (0.3127, 0.3290)
XYZ_TO_SRGB = np.array([[3.2406, -1.5372, -0.4986], [-0.9689, 1.8758, 0.0415], [0.0557, -0.2040, 1.0570]])


def to_linear(v):
    return np.where(v <= 0.04045, v / 12.92, ((np.maximum(v, 0.0) + 0.055) / 1.055) ** 2.4)


def to_srgb(v):
    v = np.clip(v, 0.0, 1.0)
    return np.where(v <= 0.0031308, v * 12.92, 1.055 * v ** (1 / 2.4) - 0.055)


def phosphor_to_srgb(tube, white):
    """Linear phosphor light to linear sRGB, scaled so that tube white just fits."""
    def xyz(x, y):
        return np.array([x / y, 1.0, (1 - x - y) / y])
    primaries = np.column_stack([xyz(*tube.red), xyz(*tube.green), xyz(*tube.blue)])
    primaries = primaries * np.linalg.solve(primaries, xyz(*white))
    matrix = XYZ_TO_SRGB @ primaries
    return matrix / matrix.sum(axis=1).max()


def resample(image, across, down):
    """Area average, in linear light, to the source's picture size."""
    def weights(old, new):
        edges = np.arange(new + 1) * old / new
        cells = np.arange(old)
        overlap = np.minimum(edges[1:, None], cells + 1) - np.maximum(edges[:-1, None], cells)
        return np.clip(overlap, 0.0, None) / (old / new)
    linear = to_linear(image)
    linear = np.einsum("yr,rxc->yxc", weights(image.shape[0], down), linear)
    linear = np.einsum("xk,ykc->yxc", weights(image.shape[1], across), linear)
    return to_srgb(linear)


def fitted(image, tube, across, down):
    """The source at the signal's size, with bars where the set keeps another shape."""
    shape = image.shape[1] / image.shape[0]
    face = tube.width_mm / tube.height_mm
    if tube.source == "match":
        tube.width_mm = tube.height_mm * shape
        return resample(image, across, down)
    keep = tube.source == "keep" or (tube.source == "auto" and abs(face - 4 / 3) >= 0.02)
    if not keep or abs(shape - face) < 0.01:
        return resample(image, across, down)
    used_x = max(int(round(across * min(shape / face, 1.0))), 1)
    used_y = max(int(round(down * min(face / shape, 1.0))), 1)
    out = np.zeros((down, across, 3))
    top, left = (down - used_y) // 2, (across - used_x) // 2
    out[top:top + used_y, left:left + used_x] = resample(image, used_x, used_y)
    return out


def render(picture_path, args):
    tube = load_tube(args.unit)
    faults = FAULTS[args.condition]
    std = signals.STANDARDS[args.standard]
    lines = args.lines or (240 if args.standard == "ntsc" else 288)
    across = args.signal or (410 if args.standard == "c64" else 320)
    image = np.asarray(Image.open(picture_path).convert("RGB"), dtype=float) / 255.0
    picture = fitted(image, tube, across, lines)

    def step(text, started=[time.time()]):
        print(f"{time.time() - started[0]:6.1f} s  {text}", flush=True)

    step("signal")
    receiver = signals.Receiver()
    drive = signals.received_rgb(picture, args.standard, args.input, receiver, args.field, seed=args.field)
    seconds_per_sample = std.active_seconds / drive.shape[2]
    sigma = tube.video_amp / 320.0 * std.active_seconds
    drive = signals.video_amplifier(drive, seconds_per_sample, sigma)

    step("beam, mask and phosphor")
    current = screen.beam_current(drive)
    field_seconds = std.lines * std.line_seconds
    load = screen.supply_load(current, field_seconds, std.line_seconds, std.lines)
    gain = screen.brightness_limiter(load, faults.limiter)
    if faults.hum:
        rows = (np.arange(lines) + 0.5) / lines
        gain = gain * (1.0 + faults.hum * np.sin(2 * np.pi * rows))[None, :, None]
    current = current * gain
    light = screen.emission(current, tube, faults, load, args.sample_mm, seed=args.field)

    step("glass")
    if not args.no_halation:
        light = light + glass.halation(light, tube, args.sample_mm)
    width, height = args.size
    seen = glass.view(light, tube, width, height, window=args.window)

    step("done")
    matrix = phosphor_to_srgb(tube, WHITE_D65 if args.d65 else WHITE_9300K)
    return np.einsum("rc,cyx->yxr", matrix, seen).astype(np.float32)


def options(parser):
    parser.add_argument("--standard", choices=list(signals.STANDARDS), default="pal")
    parser.add_argument("--input", choices=["rgb", "svideo", "composite", "rf"], default="composite")
    parser.add_argument("--signal", type=int, help="source pixels across (320; 410 for the C64)")
    parser.add_argument("--lines", type=int, help="source lines (288, or 240 for NTSC)")
    parser.add_argument("--condition", choices=list(FAULTS), default="typical")
    parser.add_argument("--unit", type=pathlib.Path, help="a set from units/")
    parser.add_argument("--size", type=int, nargs=2, default=[960, 720], metavar=("W", "H"))
    parser.add_argument("--field", type=int, default=0, help="which field, for colour phase and noise")
    parser.add_argument("--sample-mm", type=float, default=0.075, help="grid on the screen; smaller is finer")
    parser.add_argument("--no-halation", action="store_true")
    parser.add_argument("--d65", action="store_true")
    parser.add_argument("--window", type=int, nargs=4, metavar=("LEFT", "TOP", "W", "H"),
                        help="draw only this part of the frame")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("picture", type=pathlib.Path)
    parser.add_argument("out", type=pathlib.Path)
    options(parser)
    args = parser.parse_args()
    light = render(args.picture, args)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    np.save(args.out.with_suffix(".npy"), light)
    Image.fromarray(np.round(to_srgb(light) * 255).astype(np.uint8)).save(args.out.with_suffix(".png"))


if __name__ == "__main__":
    main()
