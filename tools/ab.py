"""Compares the picture before and after a change, across far more settings than the regression test.

    python tools/ab.py before     keep a copy of the build as it is now
    (change the code and build)
    python tools/ab.py compare    render everything with both, and write a page to look through

Both sides are drawn by the offline renderer (crt-me --render), not the running app. It covers
window sizes to 4K, signal widths, every signal, standard and TV unit, the magnifying glass and
the set's condition, on a hard-edged test pattern, the C64 card and whatever game screenshots
tools/fetch_testcards.py has fetched. Everything goes to testcards/local/ab/, which git ignores.
Needs NumPy and Pillow.
"""
import argparse
import concurrent.futures
import json
import pathlib
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUILD = ROOT / "build" / "Release"
LOCAL = ROOT / "testcards" / "local"
AB = LOCAL / "ab"
UNITS = ROOT / "units"


def pattern(width, height):
    """Bands of hard edges, ramps and noise, which show a change in filtering soonest."""
    path = AB / "in" / f"pattern {width}x{height}.png"
    if path.exists():
        return path
    picture = np.zeros((height, width, 3), np.uint8)
    y, x = np.mgrid[0:height, 0:width]
    band = height // 8
    rows = [slice(i * band, (i + 1) * band) for i in range(7)]
    picture[rows[0]][x[rows[0]] % 2 == 0] = 255                  # 1 px stripes
    picture[rows[1]][x[rows[1]] // 2 % 2 == 0] = 255             # 2 px stripes
    picture[rows[2]][(x + y)[rows[2]] % 2 == 0] = 255            # checkerboard
    picture[rows[3]][x[rows[3]] % 17 == 0] = 255                 # lone white columns
    bars = np.array([[255, 255, 255], [255, 255, 0], [0, 255, 255], [0, 255, 0],
                     [255, 0, 255], [255, 0, 0], [0, 0, 255], [0, 0, 0]], np.uint8)
    picture[rows[4]] = bars[x[rows[4]] * 8 // width]
    picture[rows[5]] = (x[rows[5]] * 255 // max(width - 1, 1))[..., None]
    picture[rows[6]] = np.random.default_rng(1).integers(0, 256, (band, width, 3))
    for column in (slice(0, 3), slice(-3, None), slice(width // 2, width // 2 + 1)):
        picture[7 * band:, column] = 255                         # edges of the line, and its middle
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(picture).save(path)
    return path


def cases():
    """(group, source image, window width and height, render options) for every comparison."""
    c64 = ROOT / "testcards" / "c64-pal.png"
    games = sorted(LOCAL.glob("* - *.png"))
    if not games:
        print("No game screenshots (tools/fetch_testcards.py): using the C64 card in their place.")
        games = [c64]
    default = ["--unit", UNITS / "default.json"]
    sharp = default + ["--standard", "native", "--input", "rgb"]  # the source's own resolution
    trinitron = ["--unit", UNITS / "sony-kv-13m51.json"]

    # Units differ in how soft their video amplifier is, so the same width filters differently.
    for unit in ("default", "generic-14-slot", "commodore-1084s", "sony-pvm-14m4u", "sony-cpd-g420", "brandt-55170rh"):
        for width in (160, 256, 320, 355, 360, 640, 700, 710, 720, 889, 1280, 1778, 1920, 3440):
            source = pattern(width, 240 if width < 1280 else 720)
            yield "signal widths", source, (1920, 1440), ["--unit", UNITS / f"{unit}.json", *sharp[2:]]
    for size in ((640, 480), (960, 720), (1152, 864), (1920, 1440), (2560, 1440), (3440, 1440), (3840, 2160)):
        yield "window sizes", pattern(3440, 1440), size, sharp
        yield "window sizes", pattern(1720, 720), size, sharp
        yield "window sizes", games[0], size, trinitron + ["--standard", "ntsc", "--input", "composite"]
        yield "window sizes", c64, size, []
    for standard in ("pal", "ntsc", "c64", "native"):
        for connection in ("rgb", "svideo", "composite", "rf"):
            for source in (pattern(320, 240), games[0], c64):
                yield "signals", source, (1440, 1080), ["--standard", standard, "--input", connection]
    for unit in sorted(UNITS.glob("*.json")):
        for source in (pattern(320, 240), games[3 % len(games)]):
            yield "units", source, (1440, 1080), ["--unit", unit]
    for source in games:
        for unit in ("default", "sony-kv-13m51", "commodore-1084s"):
            yield "games", source, (1440, 1080), ["--unit", UNITS / f"{unit}.json"]
    # The magnifying glass: in the middle, near a corner and over the edge.
    for width, height in ((1152, 864), (1920, 1440), (3440, 1440)):
        for x, y, radius in ((width // 2, height // 2, height // 5), (width // 8, height // 8, height // 6),
                             (width - 40, height // 2, height // 4)):
            lens = ["--lens", x, y, radius]
            yield "magnified", pattern(320, 240), (width, height), sharp + lens
            yield "magnified", games[0], (width, height), trinitron + lens
            yield "magnified", pattern(3440, 1440), (width, height), sharp + lens
    for condition in ("faultless", "typical", "worn"):
        for connection in ("rgb", "composite"):
            yield "condition", pattern(320, 240), (1440, 1080), ["--condition", condition, "--input", connection]
    yield "condition", pattern(640, 480), (1440, 1080), ["--interlaced", "--input", "rgb"]


def words(options):
    """The render options as a reader would say them."""
    said, rest = [], [str(option) for option in options]
    while rest:
        option = rest.pop(0)
        if option == "--unit":
            said.append("unit " + pathlib.Path(rest.pop(0)).stem)
        elif option in ("--standard", "--input", "--condition"):
            said.append(rest.pop(0))
        elif option == "--lens":
            said.append(f"magnifier at {rest.pop(0)},{rest.pop(0)}")
            rest.pop(0)
        else:
            said.append(option.lstrip("-"))
    return ", ".join(said)


def compare_one(number, case):
    """Renders a case with both builds. The result is a row for the page, or None if either failed."""
    group, source, (width, height), options = case
    name = f"{number:04d}.png"
    for side, program in (("before", AB / "build" / "crt-me.exe"), ("after", BUILD / "crt-me.exe")):
        command = [program, "--render", source, AB / side / name, width, height, *options]
        done = subprocess.run([str(part) for part in command], capture_output=True, timeout=300)
        if done.returncode or not (AB / side / name).exists():
            return None
    before, after = (np.asarray(Image.open(AB / side / name).convert("RGB"), np.int16) for side in ("before", "after"))
    changed = np.abs(after - before).max(axis=2)  # the largest of the three channels, at each pixel
    Image.fromarray(np.minimum(changed * 50, 255).astype(np.uint8)).save(AB / "diff" / name)
    y, x = np.unravel_index(int(changed.argmax()), changed.shape)
    what = f"{source.stem} | {width}x{height}" + (f" | {words(options)}" if options else "")
    return {"file": name, "group": group, "what": what, "max": int(changed.max()), "changed": int((changed > 0).sum()),
            "over2": int((changed > 2).sum()), "x": int(x), "y": int(y)}


def compare():
    if not (AB / "build" / "crt-me.exe").exists():
        sys.exit("Nothing to compare with. Run: python tools/ab.py before (and then change and build)")
    for side in ("before", "after", "diff"):
        shutil.rmtree(AB / side, ignore_errors=True)
        (AB / side).mkdir(parents=True)
    every = list(cases())
    print(f"Comparing {len(every)} cases with the offline renderer...", flush=True)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = list(pool.map(compare_one, range(len(every)), every))
    failed = [every[i] for i, row in enumerate(results) if row is None]
    rows = sorted((row for row in results if row), key=lambda row: (-row["max"], -row["changed"]))

    page = (ROOT / "tools" / "ab_page.html").read_text(encoding="utf-8")
    (AB / "index.html").write_text(page.replace("/*ROWS*/[]", json.dumps(rows)), encoding="utf-8")

    print(f"{'group':15}{'cases':>6}{'largest change':>16}{'pixels over 2':>15}")
    for group in dict.fromkeys(case[0] for case in every):
        of_group = [row for row in rows if row["group"] == group]
        if of_group:
            print(f"{group:15}{len(of_group):6}{max(row['max'] for row in of_group):16}"
                  f"{sum(row['over2'] for row in of_group):15}")
    print(f"{sum(row['max'] == 0 for row in rows)} of {len(rows)} identical. Largest changes:")
    for row in rows[:5]:
        print(f"  {row['max']:3}  {row['what']}")
    for case in failed:
        print(f"FAILED to render: {case[0]} {case[1].name} {case[2]} {words(case[3])}")
    print(f"Page: {AB / 'index.html'}")
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("step", choices=["before", "compare"])
    if parser.parse_args().step == "compare":
        return compare()
    if not (BUILD / "crt-me.exe").exists():
        sys.exit("Build the program first.")
    # The program and what it loads; not the screenshots and settings that collect beside it.
    shutil.rmtree(AB / "build", ignore_errors=True)
    shutil.copytree(BUILD, AB / "build", ignore=shutil.ignore_patterns("*.png", "*.jpg", "*.settings.json", "*.lib"))
    print(f"Kept the current build in {AB / 'build'}. Change the code, build, then: python tools/ab.py compare")
    return 0


if __name__ == "__main__":
    sys.exit(main())
