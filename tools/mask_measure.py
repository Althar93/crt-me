"""Measures the dashes of a slot mask in a close-up, the same way for a photograph or a render.

    python tools/mask_measure.py image [left top right bottom] [...]

Prints, as fractions of one mask repeat across (the triad pitch): the slot pitch down, and the width,
length and squareness of the lit dashes. Each dash is taken at half of its own brightness, so the
figures do not depend much on exposure. The box should hold upright, evenly lit mask.
"""
import sys

import numpy as np
from PIL import Image


def period(profile, low):
    """The strongest repeat of at least `low` pixels, by autocorrelation."""
    p = profile - profile.mean()
    ac = np.correlate(p, p, "full")[len(p) - 1:]
    ac /= np.arange(len(p), 0, -1)  # the overlap shortens with the lag
    peaks = [i for i in range(low, len(p) // 2) if ac[i] >= ac[i - 1] and ac[i] >= ac[i + 1]]
    if not peaks:
        return None
    best = max(ac[i] for i in peaks)
    i = next(i for i in peaks if ac[i] > 0.7 * best)  # the shortest of the strong ones
    a, b, c = ac[i - 1], ac[i], ac[i + 1]
    return i + 0.5 * (a - c) / (a - 2 * b + c) if a - 2 * b + c else float(i)


def runs(mask):
    """Start and end of each unbroken run of true."""
    edges = np.flatnonzero(np.diff(np.concatenate(([0], mask.astype(np.int8), [0]))))
    return list(zip(edges[::2], edges[1::2]))


def dashes(rgb):
    """Connected patches lit above half their own peak: (width, height, filled share of the box)."""
    light = rgb.max(axis=2).astype(float)
    seen = np.zeros(light.shape, bool)
    found = []
    order = np.argsort(light, axis=None)[::-1]  # from the brightest, so each patch starts at its peak
    rows, cols = light.shape
    floor = max(30.0, np.percentile(light, 40))
    for flat in order:
        y, x = divmod(int(flat), cols)
        peak = light[y, x]
        if peak < floor:
            break
        if seen[y, x]:
            continue
        stack, patch, edge = [(y, x)], [], False
        seen[y, x] = True
        while stack:
            cy, cx = stack.pop()
            patch.append((cy, cx))
            for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
                if not (0 <= ny < rows and 0 <= nx < cols):
                    edge = True
                elif not seen[ny, nx] and light[ny, nx] > 0.5 * peak:
                    seen[ny, nx] = True
                    stack.append((ny, nx))
        ys, xs = zip(*patch)
        h, w = max(ys) - min(ys) + 1, max(xs) - min(xs) + 1
        if not edge and len(patch) >= 12:
            found.append((w, h, len(patch) / (w * h)))
    return np.array(found)


def measure(path, box=None):
    image = Image.open(path).convert("RGB")
    if box:
        image = image.crop(box)
    # Smaller structure than a few pixels cannot be measured: enlarge first.
    scale = 1
    rgb = np.asarray(image).astype(float)
    across = period(rgb.max(axis=2).mean(axis=0), 4)
    if across and across * 3 < 60:
        scale = int(np.ceil(60 / across))
        image = image.resize((image.width * scale, image.height * scale), Image.BICUBIC)
        rgb = np.asarray(image).astype(float)
    # Across, from each colour on its own: it repeats once to a triad.
    pitches = [period(rgb[:, :, c].mean(axis=0), 8) for c in range(3)]
    pitch = float(np.median([p for p in pitches if p]))
    found = dashes(rgb)
    third = pitch / 3
    # Whole single dashes only: not slivers, not two that have merged.
    keep = (found[:, 0] > 0.3 * third) & (found[:, 0] < 1.15 * third) & (found[:, 1] > 0.5 * found[:, 0])
    found = found[keep]
    # Down: the gaps along each column of dashes repeat once to a slot.
    down = []
    light = rgb.max(axis=2)
    for x in range(0, light.shape[1], max(1, int(third / 4))):
        column = light[:, x]
        if column.mean() > light.mean():
            # Without the slower scanlines, which would otherwise be found instead.
            window = np.ones(int(1.3 * pitch)) / int(1.3 * pitch)
            column = column - np.convolve(column, window, "same")
            p = period(column, max(8, int(0.4 * pitch)))
            if p and p < 2.2 * pitch:
                down.append(p)
    w, h, fill = np.median(found, axis=0)
    return {"dashes": len(found), "pitch_px": pitch / scale,
            "slot_pitch": float(np.median(down)) / pitch if down else float("nan"),
            "width": w / pitch, "length": h / pitch, "squareness": fill}


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    i = 0
    while i < len(args):
        path, box = args[i], None
        i += 1
        if i + 3 < len(args) and all(a.isdigit() for a in args[i:i + 4]):
            box = tuple(map(int, args[i:i + 4]))
            i += 4
        m = measure(path, box)
        print(f"{path} {box or ''}: {m['dashes']} dashes, repeat {m['pitch_px']:.1f} px, slot pitch {m['slot_pitch']:.2f}, "
              f"width {m['width']:.3f}, length {m['length']:.2f}, squareness {m['squareness']:.2f}")


if __name__ == "__main__":
    main()
