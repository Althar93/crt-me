"""The guns, deflection, mask and phosphor: what glows where, on a fine grid of the screen.

Light is in units where an unmasked screen at full drive would be 1. A still picture is drawn
the same every field, so phosphor decay only spreads each field's light over time and does not
change what is seen over a whole field. It is therefore left out.
"""
import numpy as np

GAMMA = 2.4
SATURATION = (0.0, 0.06, 0.12)  # green and blue give a little less at high current
SCATTER = 0.02  # stray electrons, as a share of the average current


def phi(x):
    """Cumulative normal distribution (Abramowitz and Stegun 7.1.26)."""
    z = np.abs(x) * 0.70710678
    s = 1.0 / (1.0 + 0.3275911 * z)
    poly = s * (0.254829592 + s * (-0.284496736 + s * (1.421413741 + s * (-1.453152027 + s * 1.061405429))))
    erf = 1.0 - poly * np.exp(-z * z)
    return 0.5 + 0.5 * np.where(x < 0, -erf, erf)


def beam_current(drive):
    """The gun's transfer curve."""
    return np.clip(drive, 0.0, 1.1) ** GAMMA


def supply_load(current, field_seconds, line_seconds, lines_per_field, smoothing_seconds=0.004):
    """The high-voltage supply's load at each picture line, settled over several fields."""
    per_line = np.zeros(lines_per_field)
    per_line[:current.shape[1]] = current.mean(axis=(0, 2))
    keep = np.exp(-line_seconds / smoothing_seconds)
    level = per_line.mean()
    load = np.empty(lines_per_field)
    for _ in range(int(np.ceil(0.1 / field_seconds))):
        for line, value in enumerate(per_line):
            level = keep * level + (1.0 - keep) * value
            load[line] = level
    return load[:current.shape[1]]


def brightness_limiter(load, limiter):
    """Gain the set applies to hold down the average current."""
    return 1.0 / (1.0 + limiter * np.clip((load.mean() - 0.3) / 0.7, 0.0, 1.0))


def smeared(rows, sigma_samples):
    """Convolves each row with a Gaussian."""
    pad = int(np.ceil(4 * sigma_samples)) + 1
    wide = np.pad(rows, ((0, 0), (pad, pad)))
    f = np.fft.rfftfreq(wide.shape[1])
    response = np.exp(-2.0 * (np.pi * sigma_samples * f) ** 2)
    return np.fft.irfft(np.fft.rfft(wide, axis=1) * response, wide.shape[1], axis=1)[:, pad:-pad]


def horizontal_spot(current, dark_mm, bright_mm, sample_mm):
    """Spreads each gun's current along its line. A stronger beam makes a wider spot, so the
    current is shared between a few spot sizes and each share spread by its own.
    """
    widths = np.linspace(dark_mm, bright_mm, 4)
    place = np.sqrt(np.clip(current, 0.0, 1.0)) * (len(widths) - 1)
    total = np.zeros_like(current)
    for i, width in enumerate(widths):
        share = np.clip(1.0 - np.abs(place - i), 0.0, 1.0)
        total += smeared(current * share, width / sample_mm)
    return np.maximum(total, 0.0)


def scan(current, tube, faults, load, sample_mm, seed=0):
    """Draws the raster. current is (3, lines, samples) of beam current.

    Returns (3, rows, columns): the average current landing on each cell of the screen.
    """
    width, height = tube.width_mm, tube.height_mm
    columns, rows = int(round(width / sample_mm)), int(round(height / sample_mm))
    dx, dy = width / columns, height / rows
    lines, samples = current.shape[1], current.shape[2]
    across = (np.arange(columns) + 0.5) / columns - 0.5  # -0.5..0.5 on the glass
    screen = np.zeros((3, rows, columns))
    jitter = np.random.default_rng(seed).uniform(-0.5, 0.5, lines) * faults.jitter_pixels / 320.0

    for gun in range(3):
        miss = (1.0 - gun) * 0.5 * faults.convergence_mm  # red one way, blue the other
        for line in range(lines):
            sag = 1.0 + faults.breathing * load[line]
            down = (line + 0.5) / lines - 0.5  # this line's place in the signal
            # Where on the glass the beam is when it draws this line at each column.
            y = down * sag
            for _ in range(2):
                y = down * sag - y * faults.pincushion * 4.0 * across**2 + faults.tilt * across * sag
            signal_x = across * (1.0 + faults.pincushion * 4.0 * y**2) / sag + faults.tilt * y
            corner = 2.0 * (across**2 + y**2)
            signal_x = signal_x - miss * across * 2.0 * corner / width + jitter[line]
            centre = y * height + 0.5 * height + miss * across * 2.0 * corner

            # The signal is sample-and-hold finer than the screen grid; read it between samples.
            at = (signal_x + 0.5) * samples - 0.5
            along = np.interp(at, np.arange(-1, samples + 1),
                              np.concatenate(([0.0], current[gun, line], [0.0])))[None, :]
            widen = (1.0 + faults.defocus * 2.0 * (across[columns // 2] ** 2 + down**2)) * (1.0 + 4.0 * faults.breathing * load[line])
            spot = tube.spot_horizontal * width / 320.0 * widen
            along = horizontal_spot(along, spot, spot, dx)[0]

            sigma_lines = tube.spot_dark + (tube.spot_bright - tube.spot_dark) * np.sqrt(np.clip(along, 0.0, 1.0))
            sigma = sigma_lines * height / 240.0 * (1.0 + faults.defocus * corner) * (1.0 + 4.0 * faults.breathing * load[line])
            reach = 4.0 * sigma.max() + 0.5 * dy
            top = max(int((centre.min() - reach) / dy), 0)
            bottom = min(int((centre.max() + reach) / dy) + 1, rows)
            if bottom <= top:
                continue
            edges = np.arange(top, bottom + 1)[:, None] * dy
            share = np.diff(phi((edges - centre) / sigma), axis=0)
            # A line carries its current over one line's height.
            screen[gun, top:bottom] += along * share * (height / lines) / dy
    return screen


def saturated(current):
    k = np.array(SATURATION)[:, None, None]
    return current * (1.0 + k) / (1.0 + k * current)


# ---- Mask ----------------------------------------------------------------------------------

def coverage(cells, step, start, width, period):
    """The share of each cell lit by stripes `width` wide, every `period`, from `start`."""
    def lit_up_to(x):
        whole, part = np.divmod(x - start, period)
        return whole * width + np.minimum(part, width)
    edges = np.arange(cells + 1) * step
    return np.diff(lit_up_to(edges)) / step


def mask(tube, rows, columns, colour):
    """The share of each screen cell that carries this colour's phosphor behind an opening."""
    dx, dy = tube.width_mm / columns, tube.height_mm / rows
    pitch = tube.pitch_mm
    stripe = tube.stripe_fill * pitch / 3.0
    start = colour * pitch / 3.0 + (1.0 - tube.stripe_fill) * pitch / 6.0
    if tube.mask == "grille":
        return np.tile(coverage(columns, dx, start, stripe, pitch), (rows, 1))
    if tube.mask == "dot":
        return dot_mask(tube, rows, columns, colour)
    slot = tube.slot_fill * tube.slot_pitch_mm
    lit = np.zeros((rows, columns))
    # Neighbouring columns of slots are staggered by half a slot period.
    for column, drop in ((0, 0.0), (1, 0.5 * tube.slot_pitch_mm)):
        x = coverage(columns, dx, start + column * pitch, stripe, 2.0 * pitch)
        y = coverage(rows, dy, drop, slot, tube.slot_pitch_mm)
        lit += np.outer(y, x)
    return lit


def dot_mask(tube, rows, columns, colour, super_samples=3):
    """Round dots in triangles; each colour on a hexagonal lattice of the set's pitch."""
    pitch = tube.pitch_mm
    radius = tube.stripe_fill * pitch / (2.0 * np.sqrt(3.0))
    row_pitch = pitch * np.sqrt(3.0) / 2.0
    dx = tube.width_mm / columns / super_samples
    dy = tube.height_mm / rows / super_samples
    lit = np.zeros((rows, columns))
    x = (np.arange(columns * super_samples) + 0.5) * dx - colour * pitch / 3.0
    for first in range(0, rows, 256):
        count = min(256, rows - first)
        y = ((first * super_samples + np.arange(count * super_samples)) + 0.5) * dy
        nearest = np.full((y.size, x.size), np.inf, dtype=np.float32)
        base = np.floor(y / row_pitch)
        for step in (0, 1):
            row = base + step
            from_row = (y - row * row_pitch)[:, None]
            shifted = x[None, :] - 0.5 * pitch * np.mod(row, 2.0)[:, None]
            from_dot = shifted - pitch * np.round(shifted / pitch)
            nearest = np.minimum(nearest, from_row**2 + from_dot**2)
        inside = (nearest <= radius**2).reshape(count, super_samples, columns, super_samples)
        lit[first:first + count] = inside.mean(axis=(1, 3))
    return lit


def damper_shadow(tube, rows):
    """The faint lines cast by the wires that steady an aperture grille."""
    dy = tube.height_mm / rows
    y = (np.arange(rows) + 0.5) * dy
    shadow = np.ones(rows)
    for wire in range(tube.damper_wires):
        at = (wire + 1) / 3 if tube.damper_wires > 1 else 2 / 3
        sigma = max(0.05, 0.5 * dy)
        shadow -= 0.2 * (0.05 / sigma) * np.exp(-0.5 * ((y - at * tube.height_mm) / sigma) ** 2)
    return shadow[:, None]


def emission(current, tube, faults, load, sample_mm, seed=0):
    """Light leaving the phosphor: (3, rows, columns)."""
    landing = saturated(scan(current, tube, faults, load, sample_mm, seed))
    mean_current = current.mean()
    light = np.empty_like(landing)
    for colour in range(3):
        openings = mask(tube, landing.shape[1], landing.shape[2], colour)
        light[colour] = landing[colour] * openings + SCATTER * mean_current * openings.mean()
    return light * damper_shadow(tube, landing.shape[1])
