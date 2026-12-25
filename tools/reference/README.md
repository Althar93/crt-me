# Offline reference renderer

A slow, separate simulation of the chain from source to eye, for checking CRT-me against. It
shares no code with the program and changes nothing in it.

```
pip install -r tools/reference/requirements.txt
python tools/reference/render.py testcards/c64-pal.png out.png --standard c64
python tools/reference/compare.py testcards/c64-pal.png --standard c64
python tools/reference/test_reference.py
```

`render.py` writes a PNG and, beside it, an `.npy` of the same picture in linear light.
`compare.py` needs a built `crt-me.exe`. It turns CRT-me's emulated extras off, prints the
differences, and writes a sheet to `testcards/local/reference/`: reference, CRT-me, and the
difference (grey where they agree).

| File | Simulates |
|---|---|
| `signals.py` | encoder, aerial, the set's colour circuits and video amplifiers, as waveforms in volts |
| `screen.py` | gun curve, spot, raster, high-voltage load, mask and phosphor on a 0.075 mm grid |
| `glass.py` | every internal reflection in the faceplate, and rays to the viewer's eye |
| `sets.py` | the figures that describe a set |

## How far to trust it

It is a reference for **method**, not for any real set. Its figures are the same assumptions
CRT-me uses (`docs/03-reference-tube.md`), and the circuits are typical ones, not from a
schematic. Where the two differ, the reference shows what a more complete model of those
assumptions gives. Only measurements of a real set can show which is right.

Left out:

- sync separator and timebases: the set is perfectly locked;
- tuner stages before the IF, and the insides of any chip;
- circuit-level (SPICE) models;
- electron paths in the gun and yoke: the spot is a Gaussian;
- phosphor decay, which does not change a still picture seen over a whole field;
- glass curvature along the path of internal reflections, and dispersion;
- room light, mask doming, grain, burn-in, power on and off;
- interlace.
