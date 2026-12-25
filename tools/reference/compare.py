"""Renders one picture with both the reference and CRT-me, and shows where they differ.

    python tools/reference/compare.py testcards/c64-pal.png --standard c64

Runs the built crt-me.exe with its emulated extras off. Writes to testcards/local/reference/:
the two pictures side by side with their difference, and the figures printed.
"""
import argparse
import pathlib
import subprocess

import numpy as np
from PIL import Image

import render

ROOT = pathlib.Path(__file__).resolve().parents[2]
# Emulated in CRT-me, or left out of the reference.
PLAIN = ["--tonemap", "off", "--no-soft-edge", "--no-doming", "--no-trails", "--no-tail"]


def runtime(exe, picture, out, args):
    """CRT-me's picture of the same thing, back in linear light."""
    lines = args.lines or (240 if args.standard == "ntsc" else 288)
    across = args.signal or (410 if args.standard == "c64" else 320)
    command = [exe, "--render", picture, out, *map(str, args.size), *PLAIN,
               "--standard", args.standard, "--input", args.input, "--condition", args.condition,
               "--signal", str(across), "--lines", str(lines), "--field", str(args.field)]
    if args.unit:
        command += ["--unit", args.unit]
    if args.no_halation:
        command.append("--no-halation")
    if args.d65:
        command.append("--d65")
    subprocess.run(command, check=True, timeout=120)
    return render.to_linear(np.asarray(Image.open(out).convert("RGB"), dtype=float) / 255.0)


def blurred(image, sigma):
    """Roughly what the eye does with detail too fine to see: a Gaussian blur."""
    reach = int(np.ceil(3 * sigma))
    weights = np.exp(-0.5 * (np.arange(-reach, reach + 1) / sigma) ** 2)
    weights /= weights.sum()
    for axis in (0, 1):
        padding = [(reach, reach) if a == axis else (0, 0) for a in range(image.ndim)]
        wide = np.pad(image, padding, mode="edge")
        image = sum(w * np.take(wide, np.arange(i, i + image.shape[axis]), axis) for i, w in enumerate(weights))
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("picture", type=pathlib.Path)
    render.options(parser)
    parser.add_argument("--exe", type=pathlib.Path, default=ROOT / "build" / "Release" / "crt-me.exe")
    parser.add_argument("--blur", type=float, default=2.0, help="eye blur in output pixels before measuring")
    args = parser.parse_args()
    folder = ROOT / "testcards" / "local" / "reference"
    folder.mkdir(parents=True, exist_ok=True)
    name = f"{args.picture.stem} [{args.standard} {args.input}]"

    theirs = runtime(args.exe, args.picture.resolve(), folder / f"{name} crt-me.png", args)
    # The saved picture stops at white, so the reference must too.
    ours = np.clip(render.render(args.picture, args), 0.0, 1.0)

    soft_ours, soft_theirs = blurred(ours, args.blur), blurred(theirs, args.blur)
    print("mean light (R G B)  reference", np.round(ours.mean(axis=(0, 1)), 4))
    print("                    CRT-me   ", np.round(theirs.mean(axis=(0, 1)), 4))
    # Differences as seen: in sRGB steps, after the eye's blur.
    difference = (render.to_srgb(soft_theirs) - render.to_srgb(soft_ours)) * 255
    print(f"difference after blur, 8-bit levels: typical {np.sqrt(np.mean(difference**2)):.1f}, "
          f"99th percentile {np.percentile(np.abs(difference), 99):.1f}")
    # The same with overall brightness and tint matched, leaving differences of shape.
    gain = soft_ours.sum(axis=(0, 1)) / np.maximum(soft_theirs.sum(axis=(0, 1)), 1e-9)
    matched = (render.to_srgb(soft_theirs * gain) - render.to_srgb(soft_ours)) * 255
    print(f"with level matched (gain R G B {np.round(gain, 3)}): typical {np.sqrt(np.mean(matched**2)):.1f}")

    # Left: reference. Middle: CRT-me. Right: difference, grey where they agree.
    panels = [render.to_srgb(ours), render.to_srgb(theirs), np.clip(0.5 + matched / 64, 0, 1)]
    sheet = np.concatenate(panels, axis=1)
    Image.fromarray(np.round(sheet * 255).astype(np.uint8)).save(folder / f"{name} compare.png")
    print("wrote", folder / f"{name} compare.png")


if __name__ == "__main__":
    main()
