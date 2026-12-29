"""Makes the picture and the logo at the top of the front page.

    python tools/make_hero.py

docs/images/hero.jpg is the C64 test card on a Commodore 1702 over S-Video, with the buttons
showing and the TV unit's name lettered on the screen; hero-sharp.jpg is the same on a Sony
PVM-14M4U over RGB, faultless. docs/images/true-size/ has both at the size the sets really were
on common screens, with a thumbnail of each. docs/images/logo.png is the program's icon,
and buttons-corner.png and the button-*.png pictures show the buttons themselves. magnifier.jpg shows the
magnifying glass over the card's lettering, and benchmark.jpg the program's own test card with the
benchmark panel, its figures made up so that the picture comes out the same every time. sharpness.jpg sets a home
set over composite beside a broadcast monitor over RGB.
Needs Pillow and a built crt-me.exe.
"""
import json
import pathlib
import subprocess
import tempfile

from PIL import Image, ImageDraw, ImageFont

from mask_sheet import SCREENS  # common screens and their pixels to a millimetre

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "Release" / "crt-me.exe"
SIZE = (1920, 1440)
UNIT_BUTTON = 5  # as the Button enum in src/platform/windows/app.h
FULL_BUTTON = 9
HEROES = [("hero.jpg", "commodore-1702.json", "svideo", []),
          ("hero-sharp.jpg", "sony-pvm-14m4u.json", "rgb", ["--condition", "faultless"])]


def buttons(images, temp):
    """The two top corners side by side, enlarged, and each button on its own."""
    Image.new("RGB", (64, 48), (111, 109, 199)).save(temp / "blue.png")
    subprocess.run([str(EXE), "--render", str(temp / "blue.png"), str(temp / "buttons.png"), "800", "600",
                    "--frame", "--true-size", "2", "--hover", str(FULL_BUTTON)], check=True)
    shot = Image.open(temp / "buttons.png").convert("RGB")
    twice = lambda box: shot.crop(box).resize(((box[2] - box[0]) * 2, (box[3] - box[1]) * 2), Image.NEAREST)
    left, right = twice((0, 0, 168, 90)), twice((470, 0, 800, 90))
    corners = Image.new("RGB", (left.width + 40 + right.width, left.height))
    corners.paste(left, (0, 0))
    corners.paste(right, (left.width + 40, 0))
    corners.save(images / "buttons-corner.png")
    for name, in_from_right in (("close", 28), ("full", 62), ("true", 96), ("help", 130), ("input", 176),
                                ("signal", 210), ("source", 244), ("unit", 290)):  # as buttonAcross() in controls.cpp
        twice((800 - in_from_right - 16, 12, 800 - in_from_right + 16, 44)).save(images / f"button-{name}.png")
    for name, in_from_left in (("screenshot", 28), ("folder", 62), ("magnifier", 96), ("bug", 130)):
        twice((in_from_left - 16, 12, in_from_left + 16, 44)).save(images / f"button-{name}.png")


def magnifier(images, temp):
    """The magnifying glass over the card's lettering, its button lit. The radius is what 4 cm
    comes to on a 24 inch 1080p monitor."""
    rendered = temp / "lens.png"
    subprocess.run([str(EXE), "--render", str(ROOT / "testcards" / "c64-pal.png"), str(rendered), "960", "720",
                    "--unit", str(ROOT / "units" / "commodore-1702.json"), "--standard", "c64", "--input", "svideo",
                    "--room", "0", "--buttons", "--lens", "690", "540", "144"], check=True)
    Image.open(rendered).convert("RGB").save(images / "magnifier.jpg", quality=95, subsampling=0)


def benchmark(images, temp):
    """The PAL test card on the 1702 with the benchmark panel. The offline renderer letters fixed,
    made-up figures, so this is not a measurement of any machine."""
    rendered = temp / "benchmark.png"
    # --render wants a source picture, though the test card takes its place.
    subprocess.run([str(EXE), "--render", str(ROOT / "testcards" / "c64-pal.png"), str(rendered), "960", "720",
                    "--unit", str(ROOT / "units" / "commodore-1702.json"), "--standard", "pal", "--input", "svideo",
                    "--room", "0", "--buttons", "--test-card", "--readout"], check=True)
    Image.open(rendered).convert("RGB").save(images / "benchmark.jpg", quality=95, subsampling=0)


def caption(unit):
    """The lettering the program puts up for this unit: its place among those offered, and its name."""
    files = sorted(path.name for path in (ROOT / "units").glob("*.json"))
    files.remove("default.json")
    choices = ["default.json", *files]  # as unitChoices() in src/platform/windows/units.cpp
    name = json.loads((ROOT / "units" / unit).read_text(encoding="utf-8"))["name"]
    return f"Unit {choices.index(unit) + 1}/{len(choices)}\n{name}\nC64 PAL"


def true_size(images, temp):
    """Both heroes as large as the set's picture was, which each screen needs its own render for."""
    folder = images / "true-size"
    folder.mkdir(exist_ok=True)
    for name, unit, signal, extra in HEROES:
        stem = pathlib.Path(unit).stem
        size = json.loads((ROOT / "units" / unit).read_text(encoding="utf-8"))["screen"]
        for screen, per_mm in SCREENS:
            rendered = temp / "true.png"
            subprocess.run([str(EXE), "--render", str(ROOT / "testcards" / "c64-pal.png"), str(rendered),
                            str(round(size["widthMm"] * per_mm)), str(round(size["heightMm"] * per_mm)),
                            "--unit", str(ROOT / "units" / unit), "--standard", "c64", "--input", signal,
                            "--room", "0", "--buttons", "--true-size", "2", *extra], check=True)
            picture = Image.open(rendered).convert("RGB")
            picture.save(folder / f"{stem}-{screen}.jpg", quality=95, subsampling=0)
            if screen == "1440p":
                picture.resize((440, 330), Image.LANCZOS).save(folder / f"{stem}-thumb.jpg", quality=90)
    print("true-size", sum(f.stat().st_size for f in folder.iterdir()) // 1024, "KB")


def sharpness(images, temp):
    """The same part of the card, pixel for pixel, on an ordinary set and on a sharp one."""
    views = [("Home TV, composite, typical set", "commodore-1702.json", "composite", "typical"),
             ("Sony PVM-14M4U, RGB, faultless set", "sony-pvm-14m4u.json", "rgb", "faultless")]
    panels = []
    for title, unit, signal, condition in views:
        rendered = temp / "sharp.png"
        subprocess.run([str(EXE), "--render", str(ROOT / "testcards" / "c64-pal.png"), str(rendered), "2880", "2160",
                        "--unit", str(ROOT / "units" / unit), "--standard", "c64", "--input", signal,
                        "--condition", condition], check=True)
        panel = Image.open(rendered).convert("RGB").crop((1440, 1340, 2640, 1940)).resize((960, 480), Image.LANCZOS)
        draw = ImageDraw.Draw(panel)
        font = ImageFont.truetype("arialbd.ttf", 26)
        draw.rectangle(draw.textbbox((14, 10), title, font=font, anchor="lt"), fill=(0, 0, 0), outline=(0, 0, 0), width=8)
        draw.text((14, 10), title, font=font, fill=(255, 255, 255), anchor="lt")
        panels.append(panel)
    sheet = Image.new("RGB", (960, 968), (255, 255, 255))
    for i, panel in enumerate(panels):
        sheet.paste(panel, (0, i * 488))
    sheet.save(images / "sharpness.jpg", quality=92)


def main():
    images = ROOT / "docs" / "images"
    with tempfile.TemporaryDirectory() as temp:
        rendered = pathlib.Path(temp) / "hero.png"
        for name, unit, signal, extra in HEROES:
            subprocess.run([str(EXE), "--render", str(ROOT / "testcards" / "c64-pal.png"), str(rendered),
                            str(SIZE[0]), str(SIZE[1]), "--unit", str(ROOT / "units" / unit),
                            "--standard", "c64", "--input", signal, "--room", "0", "--buttons",
                            "--hover", str(UNIT_BUTTON), "--caption", caption(unit), *extra], check=True)
            Image.open(rendered).convert("RGB").save(images / name, quality=90)
        buttons(images, pathlib.Path(temp))
        sharpness(images, pathlib.Path(temp))
        magnifier(images, pathlib.Path(temp))
        benchmark(images, pathlib.Path(temp))
        true_size(images, pathlib.Path(temp))
    with Image.open(ROOT / "src" / "platform" / "windows" / "crt-me.ico") as icon:
        icon.size = (256, 256)
        icon.convert("RGBA").save(images / "logo.png")
    for name in ("hero.jpg", "hero-sharp.jpg", "logo.png", "sharpness.jpg", "magnifier.jpg", "benchmark.jpg"):
        print(name, (images / name).stat().st_size // 1024, "KB")


if __name__ == "__main__":
    main()
