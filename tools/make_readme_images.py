"""Makes the comparison pictures on the front page from one source picture.

    python tools/make_readme_images.py [source.png] [name]

Writes docs/images/<name>-compare.jpg (the whole screen) and <name>-detail.jpg (a close-up),
each showing the source as it is and then through the tube over S-Video, composite and aerial.
Needs Pillow and a built crt-me.exe.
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


def main():
    source = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "testcards" / "c64-pal.png"
    name = sys.argv[2] if len(sys.argv) > 2 else "testcard"
    out = ROOT / "docs" / "images"
    out.mkdir(parents=True, exist_ok=True)

    screens = []
    with tempfile.TemporaryDirectory() as temp:
        for title, signal in VIEWS:
            if signal is None:
                image = Image.open(source).convert("RGB").resize(PANEL, Image.NEAREST)
            else:
                rendered = pathlib.Path(temp) / f"{signal}.png"
                subprocess.run([str(EXE), "--render", str(source), str(rendered), str(PANEL[0]), str(PANEL[1]),
                                "--standard", "c64", "--input", signal], check=True)
                image = Image.open(rendered).convert("RGB")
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


if __name__ == "__main__":
    main()
