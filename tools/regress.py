"""Renders the test cards and compares them with stored results.

    python tools/regress.py            compare with the baselines; exit 1 on any difference
    python tools/regress.py --update   make the current output the baseline

Game screenshots come from tools/fetch_testcards.py. Baselines and results stay in
testcards/local/, which git ignores. Run --update only when a change to the picture is meant.
"""
import argparse
import pathlib
import struct
import subprocess
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
LOCAL = ROOT / "testcards" / "local"
BASELINE, RESULTS = LOCAL / "baseline", LOCAL / "results"
SYSTEMS = ["nes", "snes", "megadrive", "psx"]
WIDTH, HEIGHT = 960, 720
TOLERANCE = 2  # 8-bit levels; rounding may differ between drivers
FEATURES = {
    "buttons and frame": "--frame --true-size 2",
    "buttons alone": "--buttons --full --true-size 0",
    "hovered button": "--frame --hover 6",
    "lens": "--buttons --lens 480 360 120",
    "lens over the edge": "--frame --lens 930 40 100",
    "lens no bloom": "--lens 300 300 90 --no-bloom",
    "lettering": "--caption TV|unit --readout --buttons",
    "about card": "--about",
    "test card": "--test-card",
    "static": "--snow",
    "switching on": "--power-on 3.5",
    "switching off": "--power-off 0.1",
    "flat, lit room": "--flat --room 2",
    "worn, burn-in": "--condition worn --burn-in --rolling",
    "effect off": "--off --buttons --caption off",
    "no tone map": "--tonemap off --overscan",
    "reinhard": "--tonemap 2",
}


def cases():
    """(name, source image, render options) for every run."""
    for system in SYSTEMS:
        found = sorted(LOCAL.glob(f"{system} - *.png"))
        if not found:
            sys.exit(f"No {system} screenshots. Run: python tools/fetch_testcards.py")
        for card in found:
            width = int.from_bytes(card.read_bytes()[16:20], "big")
            signal = next(w for w in (256, 320, 410, 640) if w >= width or w == 640)
            base = ["--standard", "ntsc", "--signal", str(signal)]
            yield f"{card.stem} [composite]", card, base + ["--input", "composite"]
            yield f"{card.stem} [rgb]", card, base + ["--input", "rgb"]
        yield f"{found[0].stem} [pal aerial]", found[0], ["--standard", "pal", "--input", "rf"]
        yield f"{found[0].stem} [bleed heavy]", found[0], ["--standard", "ntsc", "--input", "svideo", "--bleed", "2"]
    c64 = ROOT / "testcards" / "c64-pal.png"
    for connection in ("composite", "svideo"):
        yield f"c64 [{connection}]", c64, ["--standard", "c64", "--input", connection]
    # What is drawn over and around the picture, and the parts of the tube no card above reaches.
    for name, options in FEATURES.items():
        yield f"c64 [{name}]", c64, ["--standard", "c64", "--input", "composite", *options.split()]
    for name, options in FIELDS.items():
        after = ["--after", sorted(LOCAL.glob("nes - *.png"))[0]] if name.startswith("trails") else []
        yield f"c64 [{name}]", c64, [*options.split(), *after]


def outputs(out, options):
    """The files a render writes: one, or with --separate one for each field."""
    if "--separate" not in options:
        return [out]
    count = int(options[options.index("--fields") + 1])
    return [out.with_name(f"{out.stem}-{i:03}{out.suffix}") for i in range(count)]


# Cases of several fields, which catch what moves from one to the next: (options, game screenshot
# first and drawn before, so that trails have something to fade).
FIELDS = {
    "composite, 4 fields": "--standard ntsc --input composite --fields 4",
    "composite, sequence": "--standard ntsc --input composite --fields 4 --separate",
    "pal aerial, 4 fields": "--standard pal --input rf --fields 4",
    "interlaced": "--standard ntsc --input composite --interlaced",
    "interlaced, sequence": "--standard pal --input rgb --interlaced --fields 4 --separate",
    "trails, sequence": "--standard pal --input rgb --trails --fields 3 --separate",
}


def load(path):
    """Width, height and unfiltered RGB rows of an 8-bit RGB or RGBA PNG."""
    data, at, packed = path.read_bytes(), 8, b""
    while at < len(data):
        length, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + length]
        at += 12 + length
        if kind == b"IHDR":
            width, height, depth, colour = struct.unpack(">IIBB", body[:10])
            assert depth == 8 and colour in (2, 6), f"{path.name}: unexpected PNG format"
        elif kind == b"IDAT":
            packed += body
    step = 4 if colour == 6 else 3
    raw, stride, rows, previous = zlib.decompress(packed), width * step, [], bytearray(width * step)
    for y in range(height):
        start = y * (stride + 1)
        method, line = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for x in range(stride):
            a = line[x - step] if x >= step else 0
            b = previous[x]
            c = previous[x - step] if x >= step else 0
            if method == 1:
                line[x] = (line[x] + a) & 255
            elif method == 2:
                line[x] = (line[x] + b) & 255
            elif method == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif method == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        previous = line
        rows.append(bytes(line) if step == 3 else bytes(v for i, v in enumerate(line) if i % 4 != 3))
    return width, height, rows


def difference(a, b):
    """Largest difference in any channel, and the share of channels beyond the tolerance."""
    if a[:2] != b[:2]:
        return 255, 1.0
    worst, beyond = 0, 0
    for left, right in zip(a[2], b[2]):
        if left != right:
            for u, v in zip(left, right):
                d = abs(u - v)
                worst = max(worst, d)
                beyond += d > TOLERANCE
    return worst, beyond / (a[0] * a[1] * 3)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--update", action="store_true", help="store the output as the baseline")
    parser.add_argument("--options", default="", help="extra render options for every case, e.g. --options=--no-bloom")
    parser.add_argument("--exe", type=pathlib.Path, default=ROOT / "build" / "Release" / "crt-me.exe")
    args = parser.parse_args()
    target = BASELINE if args.update else RESULTS
    target.mkdir(parents=True, exist_ok=True)

    failures, total, failed = [], 0, 0
    for name, source, options in cases():
        total += 1
        out = target / f"{name}.png"
        written = outputs(out, options)
        for path in written:
            path.unlink(missing_ok=True)
        run = subprocess.run([args.exe, "--render", source, out, str(WIDTH), str(HEIGHT), *options, *args.options.split()], timeout=120)
        before = len(failures)
        if run.returncode or not all(path.exists() for path in written):
            failures.append(f"{name}: render failed, exit {run.returncode}")
        elif not args.update:
            for path in written:
                reference = BASELINE / path.name
                if not reference.exists():
                    failures.append(f"{path.stem}: no baseline")
                    continue
                worst, share = difference(load(path), load(reference))
                if worst > TOLERANCE:
                    failures.append(f"{path.stem}: differs by up to {worst} in {share:.2%} of channels")
        failed += len(failures) > before

    for failure in failures:
        print("FAIL ", failure)
    print(f"{total - failed}/{total} {'stored as baseline' if args.update else 'match the baseline'}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
