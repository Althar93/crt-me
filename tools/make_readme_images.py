"""Makes the comparison and close-up pictures on the front page.

    python tools/make_readme_images.py

Writes all of them into docs/images: for the test card, Camel Park and Zyron a <name>-compare.jpg
(the whole screen) and <name>-detail.jpg (a close-up), each showing the source as it is and through
the tube over S-Video, composite and aerial; units-detail.jpg, the same moment of Sunrush on four
sets; and features.jpg, static, lettering and wear. Needs Pillow and a built crt-me.exe.

    python tools/make_readme_images.py source.png name

makes just the compare and detail pictures of another source.
"""
import pathlib
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "Release" / "crt-me.exe"
PANEL = (960, 720)
DETAIL = (0.09, 0.50, 0.49, 0.90)  # the close-up, as fractions of the picture
VIEWS = [("Without CRT-me", None), ("S-Video", "svideo"), ("Composite", "composite"), ("Aerial (RF)", "rf")]


def label(image, text):
    draw = ImageDraw.Draw(image)
    try:
        font = ImageFont.truetype("arialbd.ttf", 28)
    except OSError:
        font = ImageFont.load_default(28)
    left, top, right, bottom = draw.textbbox((16, 12), text, font=font)
    draw.rectangle((left - 8, top - 6, right + 8, bottom + 6), fill=(0, 0, 0))
    draw.text((16, 12), text, font=font, fill=(255, 255, 255))


def grid(panels, path):
    w, h = panels[0].size
    gap = 8
    sheet = Image.new("RGB", (2 * w + gap, 2 * h + gap), (255, 255, 255))
    for i, panel in enumerate(panels):
        sheet.paste(panel, ((i % 2) * (w + gap), (i // 2) * (h + gap)))
    sheet.save(path, quality=88)
    print(path.relative_to(ROOT), path.stat().st_size // 1024, "KB")


def render(source, path, *options):
    subprocess.run([str(EXE), "--render", str(source), str(path), str(PANEL[0]), str(PANEL[1]), *options], check=True)
    return Image.open(path).convert("RGB")


def connections(source, name, out):
    """One source as it is and over three connections, whole and close up."""
    screens = []
    with tempfile.TemporaryDirectory() as temp:
        for title, signal in VIEWS:
            if signal is None:
                image = Image.open(source).convert("RGB").resize(PANEL, Image.NEAREST)
            else:
                image = render(source, pathlib.Path(temp) / f"{signal}.png", "--standard", "c64", "--input", signal)
            screens.append((title, image))

    whole, close = [], []
    for title, image in screens:
        box = tuple(int(f * PANEL[i % 2]) for i, f in enumerate(DETAIL))
        part = image.crop(box).resize(PANEL, Image.LANCZOS)
        image = image.copy()
        label(image, title)
        label(part, title)
        whole.append(image)
        close.append(part)
    grid(whole, out / f"{name}-compare.jpg")
    grid(close, out / f"{name}-detail.jpg")


def sets_and_features(out):
    """Sunrush on four sets, close up; then static, lettering and wear."""
    source = ROOT / "testcards" / "sunrush" / "sunrush-screen.png"
    unit = lambda name: ["--unit", str(ROOT / "units" / f"{name}.json")]
    c64 = ["--standard", "c64", "--input", "composite"]
    named = [*c64, *unit("commodore-1702"), "--caption", "TV unit|Commodore 1702"]
    with tempfile.TemporaryDirectory() as temp:
        def shot(title, options, box=None):
            image = render(source, pathlib.Path(temp) / "shot.png", *options)
            if box:
                image = image.crop(box).resize(PANEL, Image.LANCZOS)
            label(image, title)
            return image

        close = (250, 300, 650, 600)  # pixels of a panel
        grid([shot("Default (RGB)", [*unit("default"), "--standard", "c64", "--input", "rgb"], close),
              shot("Commodore 1702", [*unit("commodore-1702"), *c64], close),
              shot("Commodore 1084S", [*unit("commodore-1084s"), *c64], close),
              shot("Sony KV-13TR28 (NTSC)",
                   [*unit("sony-kv-13tr28"), "--standard", "ntsc", "--input", "composite"], close)],
             out / "units-detail.jpg")
        grid([shot("Changing TV unit: static", [*named, "--snow"]),
              shot("Then the new set, named", named),
              shot("Worn set over aerial", ["--standard", "c64", "--input", "rf", "--condition", "worn"]),
              shot("Commodore 1702, composite", [*c64, *unit("commodore-1702")])],
             out / "features.jpg")


def main():
    out = ROOT / "docs" / "images"
    out.mkdir(parents=True, exist_ok=True)
    if len(sys.argv) > 2:
        connections(pathlib.Path(sys.argv[1]), sys.argv[2], out)
        return
    cards = ROOT / "testcards"
    connections(cards / "c64-pal.png", "testcard", out)
    connections(cards / "camelpark" / "CamelPark_part9_bobbyborder1.png", "camelpark", out)
    connections(cards / "zyron" / "zyron-screen.png", "zyron", out)
    sets_and_features(out)


if __name__ == "__main__":
    main()
