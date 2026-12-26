"""The numbers that describe a set.

Nothing here is measured from a real tube. The values repeat the assumptions in
docs/03-reference-tube.md, so that a difference from CRT-me comes from the method and not from
the data. Replace them with measurements when a set is available.
"""
import dataclasses
import json
import pathlib


@dataclasses.dataclass
class Tube:
    width_mm: float = 270.0
    height_mm: float = 203.0
    source: str = "auto"  # for a source of another shape: keep, stretch, match or auto
    mask: str = "slot"  # slot, grille or dot
    pitch_mm: float = 0.6
    slot_pitch_mm: float = 0.7
    stripe_fill: float = 0.70
    slot_fill: float = 0.85
    # Spot sizes are Gaussian sigmas: vertical in lines of a 240-line picture, horizontal and
    # video amplifier in pixels of a 320-wide picture.
    spot_dark: float = 0.14
    spot_bright: float = 0.21
    spot_horizontal: float = 0.35
    video_amp: float = 0.30
    faceplate: str = "spherical"  # spherical, cylindrical or flat
    radius_mm: float = 600.0
    thickness_mm: float = 11.0
    index: float = 1.53
    transmission: float = 0.60
    reflectance: float = 0.35  # light the phosphor screen scatters back
    viewing_mm: float = 700.0
    damper_wires: int = 0  # across an aperture grille
    red: tuple = (0.630, 0.340)  # CIE x, y
    green: tuple = (0.310, 0.595)
    blue: tuple = (0.155, 0.070)


@dataclasses.dataclass
class Faults:  # as src/core/defects.h
    convergence_mm: float = 0.0  # red against blue, at the corners
    defocus: float = 0.0  # spot growth at the corners
    breathing: float = 0.0  # picture growth from black to full white
    limiter: float = 0.0  # dimming at full white
    pincushion: float = 0.0
    tilt: float = 0.0  # radians
    hum: float = 0.0  # mains ripple on the supply
    jitter_pixels: float = 0.0  # line timing error, in picture pixels


FAULTS = {
    "faultless": Faults(),
    "typical": Faults(0.5, 0.35, 0.015, 0.25, 0.005),
    "worn": Faults(1.2, 0.8, 0.035, 0.45, 0.014, 0.008, 0.035, 0.35),
}

UNIT_FILE_KEYS = {
    "screen": {"widthMm": "width_mm", "heightMm": "height_mm", "source": "source"},
    "mask": {"type": "mask", "pitchMm": "pitch_mm", "slotPitchMm": "slot_pitch_mm",
             "stripeFill": "stripe_fill", "slotFill": "slot_fill", "damperWires": "damper_wires"},
    "beam": {"spotDark": "spot_dark", "spotBright": "spot_bright",
             "horizontalSpot": "spot_horizontal", "videoAmp": "video_amp"},
    "glass": {"shape": "faceplate", "radiusMm": "radius_mm", "thicknessMm": "thickness_mm",
              "index": "index", "transmission": "transmission", "viewingDistanceMm": "viewing_mm"},
    "phosphor": {"red": "red", "green": "green", "blue": "blue", "reflectance": "reflectance"},
}


def load_tube(path=None):
    """The built-in set, with whatever a unit file (units/*.json) says laid over it."""
    tube = Tube()
    if path is None:
        return tube
    unit = json.loads(pathlib.Path(path).read_text(encoding="utf-8"))
    for section, keys in UNIT_FILE_KEYS.items():
        for key, field in keys.items():
            if key in unit.get(section, {}):
                setattr(tube, field, unit[section][key])
    return tube
