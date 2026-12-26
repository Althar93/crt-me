"""Measures the beam spot on a close-up photo of a CRT, by laying a pattern of markers over it.

    python tools/spot_fit.py photo.png --unit units/sony-kv-13m51.json --line 10.1

Each marker is an ellipse to be matched to a lit spot: its edge is where the light has fallen to
half. First scale and slide the whole pattern onto the photo's scanlines, then click markers and
fit them one by one. Only clicked markers are measured. The work is saved beside the photo, as
<photo>.spots.json.

    Right-drag, arrows      slide the pattern
    Q / A                   line spacing up / down (hold Shift for bigger steps, as below)
    W / S                   marker spacing across
    E / D                   tilt
    Left-click, drag        choose a marker, move it
    Wheel, Shift+wheel      its height, its width (with none chosen: every unfitted marker's)
    Delete                  drop the chosen marker
    G                       show or hide the unfitted markers
    Ctrl+wheel, middle-drag zoom, pan
    Ctrl+S                  save (closing the window saves too)
"""
import argparse
import json
import math
import pathlib
import tkinter as tk

from PIL import Image, ImageTk

# A Gaussian is this many sigmas wide where it has fallen to half.
HALF_WIDTH = 2.0 * math.sqrt(2.0 * math.log(2.0))


def linear(v):
    v /= 255.0
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def brightness(image, x, y):
    """Linear light at a point of the photo, averaged over 3 x 3 pixels."""
    total = 0.0
    for row in range(-1, 2):
        for column in range(-1, 2):
            at = (min(max(int(x) + column, 0), image.width - 1), min(max(int(y) + row, 0), image.height - 1))
            r, g, b = image.getpixel(at)[:3]
            total += 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b)
    return total / 9.0


def median(values):
    ordered = sorted(values)
    middle = len(ordered) // 2
    return ordered[middle] if len(ordered) % 2 else (ordered[middle - 1] + ordered[middle]) / 2


def dim_and_bright(samples):
    """spotDark and spotBright from (sigma, brightness) pairs, by the renderers' own law:
    sigma = dark + (bright - dark) * sqrt(current). The photo's brightest marker counts as full
    drive. None where the markers are too alike in brightness to tell the two apart."""
    if len(samples) < 4:
        return None
    full = max(light for _, light in samples)
    if full <= 0:
        return None
    drive = [math.sqrt(light / full) for _, light in samples]
    sigma = [s for s, _ in samples]
    mean_drive, mean_sigma = sum(drive) / len(drive), sum(sigma) / len(sigma)
    spread = sum((d - mean_drive) ** 2 for d in drive)
    if max(drive) - min(drive) < 0.3:
        return None
    slope = sum((d - mean_drive) * (s - mean_sigma) for d, s in zip(drive, sigma)) / spread
    dark = mean_sigma - slope * mean_drive
    return dark, dark + slope


class Fit:
    """The pattern and the fitted markers, all in the photo's pixels."""

    def __init__(self, image, line, across):
        self.image = image
        self.origin = [image.width / 2, image.height / 2]
        self.line, self.across, self.tilt = line, across, 0.0
        self.size = [across * 0.8, line * 0.5]  # an unfitted marker's width and height
        self.markers = {}  # (column, row): [offset x, offset y, width, height]

    def node(self, column, row):
        c, s = math.cos(self.tilt), math.sin(self.tilt)
        x, y = column * self.across, row * self.line
        return self.origin[0] + c * x - s * y, self.origin[1] + s * x + c * y

    def nearest(self, x, y):
        c, s = math.cos(self.tilt), math.sin(self.tilt)
        dx, dy = x - self.origin[0], y - self.origin[1]
        return round((c * dx + s * dy) / self.across), round((c * dy - s * dx) / self.line)

    def marker(self, key):
        """Centre, width and height."""
        x, y = self.node(*key)
        offset_x, offset_y, width, height = self.markers.get(key, [0.0, 0.0, *self.size])
        return x + offset_x, y + offset_y, width, height

    def choose(self, key):
        self.markers.setdefault(key, [0.0, 0.0, *self.size])

    def samples(self):
        """(vertical sigma in line spacings, brightness) of every fitted marker."""
        found = []
        for key in self.markers:
            x, y, _, height = self.marker(key)
            found.append((height / HALF_WIDTH / self.line, brightness(self.image, x, y)))
        return found

    def state(self):
        return {"origin": self.origin, "line": self.line, "across": self.across, "tilt": self.tilt,
                "size": self.size, "markers": [[*key, *value] for key, value in self.markers.items()]}

    def restore(self, state):
        self.origin, self.size = state["origin"], state["size"]
        self.line, self.across, self.tilt = state["line"], state["across"], state["tilt"]
        self.markers = {(m[0], m[1]): m[2:] for m in state["markers"]}


class Window:
    def __init__(self, root, fit, saved, line_mm):
        self.root, self.fit, self.saved, self.line_mm = root, fit, saved, line_mm
        self.zoom, self.pan, self.chosen, self.show_all, self.drag = 1.0, [0.0, 0.0], None, True, None
        self.status = tk.Label(root, anchor="w", justify="left", font=("Consolas", 10))
        self.status.pack(side="bottom", fill="x")
        self.canvas = tk.Canvas(root, width=1100, height=750, background="black", highlightthickness=0)
        self.canvas.pack(fill="both", expand=True)
        self.zoom = max(1.0, min(1100 / fit.image.width, 750 / fit.image.height))
        c = self.canvas
        c.bind("<Configure>", lambda e: self.draw())
        c.bind("<Button-1>", self.press)
        c.bind("<B1-Motion>", self.move_marker)
        c.bind("<Button-2>", self.start_drag)
        c.bind("<B2-Motion>", self.move_view)
        c.bind("<Button-3>", self.start_drag)
        c.bind("<B3-Motion>", self.move_pattern)
        c.bind("<MouseWheel>", self.wheel)
        root.bind("<Key>", self.key)
        root.bind("<Control-s>", lambda e: self.save())
        root.protocol("WM_DELETE_WINDOW", self.close)

    def to_screen(self, x, y):
        return x * self.zoom + self.pan[0], y * self.zoom + self.pan[1]

    def to_photo(self, x, y):
        return (x - self.pan[0]) / self.zoom, (y - self.pan[1]) / self.zoom

    def press(self, event):
        x, y = self.to_photo(event.x, event.y)
        # A fitted marker under the pointer, else the pattern's nearest.
        under = [k for k in self.fit.markers if inside(self.fit.marker(k), x, y)]
        self.chosen = under[0] if under else self.fit.nearest(x, y)
        self.fit.choose(self.chosen)
        self.drag = (x, y)
        self.draw()

    def move_marker(self, event):
        x, y = self.to_photo(event.x, event.y)
        marker = self.fit.markers[self.chosen]
        marker[0] += x - self.drag[0]
        marker[1] += y - self.drag[1]
        self.drag = (x, y)
        self.draw()

    def start_drag(self, event):
        self.drag = (event.x, event.y)

    def move_view(self, event):
        self.pan[0] += event.x - self.drag[0]
        self.pan[1] += event.y - self.drag[1]
        self.drag = (event.x, event.y)
        self.draw()

    def move_pattern(self, event):
        self.fit.origin[0] += (event.x - self.drag[0]) / self.zoom
        self.fit.origin[1] += (event.y - self.drag[1]) / self.zoom
        self.drag = (event.x, event.y)
        self.draw()

    def wheel(self, event):
        up = 1 if event.delta > 0 else -1
        if event.state & 0x4:  # Ctrl: zoom about the pointer
            x, y = self.to_photo(event.x, event.y)
            self.zoom = min(max(self.zoom * 1.25 ** up, 0.25), 40.0)
            self.pan = [event.x - x * self.zoom, event.y - y * self.zoom]
        else:
            axis = 0 if event.state & 0x1 else 1  # Shift: width
            size = self.fit.markers[self.chosen] if self.chosen else self.fit.size
            at = axis + 2 if self.chosen else axis
            size[at] = max(size[at] * 1.04 ** up, 0.5)
        self.draw()

    def key(self, event):
        fit, big = self.fit, bool(event.state & 0x1)
        step = 1.0 if big else 0.2
        name = event.keysym.lower()
        if name in ("left", "right"):
            fit.origin[0] += step if name == "right" else -step
        elif name in ("up", "down"):
            fit.origin[1] += step if name == "down" else -step
        elif name in ("q", "a"):
            fit.line *= (1.02 if big else 1.002) ** (1 if name == "q" else -1)
        elif name in ("w", "s") and not event.state & 0x4:
            fit.across *= (1.02 if big else 1.002) ** (1 if name == "w" else -1)
        elif name in ("e", "d"):
            fit.tilt += math.radians(0.5 if big else 0.05) * (1 if name == "e" else -1)
        elif name == "delete" and self.chosen:
            fit.markers.pop(self.chosen, None)
            self.chosen = None
        elif name == "escape":
            self.chosen = None
        elif name == "g":
            self.show_all = not self.show_all
        else:
            return
        self.draw()

    def draw(self):
        c, fit = self.canvas, self.fit
        wide, high = c.winfo_width(), c.winfo_height()
        c.delete("all")
        left, top = self.to_photo(0, 0)
        right, bottom = self.to_photo(wide, high)
        box = (max(int(left), 0), max(int(top), 0),
               min(int(right) + 1, fit.image.width), min(int(bottom) + 1, fit.image.height))
        if box[2] > box[0] and box[3] > box[1]:
            part = fit.image.crop(box)
            size = (round(part.width * self.zoom), round(part.height * self.zoom))
            self.shown = ImageTk.PhotoImage(part.resize(size, Image.NEAREST))
            c.create_image(*self.to_screen(box[0], box[1]), image=self.shown, anchor="nw")
        keys = set(fit.markers)
        corners = [fit.nearest(x, y) for x in (box[0], box[2]) for y in (box[1], box[3])]
        columns = range(min(k[0] for k in corners), max(k[0] for k in corners) + 1)
        rows = range(min(k[1] for k in corners), max(k[1] for k in corners) + 1)
        # Too many to draw, or to see, when zoomed far out.
        if self.show_all and len(columns) * len(rows) <= 1500:
            keys |= {(i, j) for i in columns for j in rows}
        for key in keys:
            x, y, width, height = fit.marker(key)
            colour = "yellow" if key == self.chosen else "lime" if key in fit.markers else "gray60"
            c.create_oval(*self.to_screen(x - width / 2, y - height / 2),
                          *self.to_screen(x + width / 2, y + height / 2), outline=colour)
        self.status.config(text=self.report())

    def millimetres(self, sigma):
        return f" = {sigma * self.line_mm:.3f} mm" if self.line_mm else ""

    def report(self):
        fit = self.fit
        lines = [f"line spacing {fit.line:.2f} px   across {fit.across:.2f} px   tilt {math.degrees(fit.tilt):.2f} deg"]
        if self.chosen:
            x, y, width, height = fit.marker(self.chosen)
            sigma = height / HALF_WIDTH / fit.line
            lines.append(f"chosen: spot height {sigma:.3f} of a line{self.millimetres(sigma)}, width "
                         f"{width / HALF_WIDTH:.2f} px sigma, brightness {brightness(fit.image, x, y):.2f}")
        samples = fit.samples()
        if samples:
            middle = median([s for s, _ in samples])
            lines.append(f"{len(samples)} fitted: median spot height {middle:.3f} of a line{self.millimetres(middle)}")
            both = dim_and_bright(samples)
            lines.append(f"spotDark {both[0]:.3f}   spotBright {both[1]:.3f}" if both else
                         "for spotDark and spotBright, fit at least 4 markers, dim and bright ones")
        return "\n".join(lines)

    def save(self):
        both = dim_and_bright(self.fit.samples())
        state = self.fit.state()
        state["result"] = {"heights": [round(s, 4) for s, _ in self.fit.samples()],
                           "spotDark": both and round(both[0], 3), "spotBright": both and round(both[1], 3)}
        self.saved.write_text(json.dumps(state, indent=1), encoding="utf-8")

    def close(self):
        self.save()
        self.root.destroy()


def inside(marker, x, y):
    centre_x, centre_y, width, height = marker
    return ((x - centre_x) / (width / 2)) ** 2 + ((y - centre_y) / (height / 2)) ** 2 <= 1


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("photo", type=pathlib.Path)
    parser.add_argument("--unit", type=pathlib.Path, help="a TV unit, for the stripe spacing and millimetres")
    parser.add_argument("--line", type=float, default=10.0, help="photo pixels from one scanline to the next")
    args = parser.parse_args()

    across, line_mm = args.line / 2, None
    if args.unit:
        unit = json.loads(args.unit.read_text(encoding="utf-8"))
        line_mm = unit["screen"]["heightMm"] / 240
        across = args.line * unit["mask"]["pitchMm"] / line_mm
    fit = Fit(Image.open(args.photo).convert("RGB"), args.line, across)
    saved = args.photo.with_name(args.photo.name + ".spots.json")
    if saved.exists():
        fit.restore(json.loads(saved.read_text(encoding="utf-8")))
    root = tk.Tk()
    root.title(f"Spot fit: {args.photo.name}")
    Window(root, fit, saved, line_mm)
    root.mainloop()


if __name__ == "__main__":
    main()
