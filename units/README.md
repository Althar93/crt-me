# TV units

Each `.json` file here is one set. They appear under *TV unit* in the tray menu. Put your own file in the `units` folder beside `crt-me.exe` and it shows the next time you open the menu.

Saving the file of the set in use updates the picture within about a second. If the file has a mistake, a notification says what is wrong and the picture stays as it was.

A first run uses `default.json`, the made-up set that takes the source's shape (`"source": "match"`) and resolution (`"signal": "native"`).

The easiest start is to copy `commodore-1702.json`. Only `name` is required; anything left out takes the value of the built-in generic slot-mask set (except `slotRound`, then 0). A misspelt setting is reported, not ignored.

| Setting | Meaning | Range |
|---|---|---|
| `name` | shown in the menu | text |
| `notes`, `sources` | for readers; the program ignores them | anything |
| `screen.widthMm`, `screen.heightMm` | visible picture | 50-1000, 40-800 |
| `screen.cornerRadiusMm` | rounding of the visible picture's corners by the bezel; 0, square, if not given | 0-80 |
| `screen.edgeBowMm` | how far the bezel's opening draws in from the middle of each edge to its ends; 0, straight, if not given | 0-20 |
| `screen.source` | a source of another shape: `keep` it, with black bars, `stretch` it to fill, `match` (the screen takes the source's shape, so `widthMm` only counts until there is one), or `auto` (stretch on 4:3, keep on others) | |
| `screen.overscanAcrossPercent`, `screen.overscanDownPercent` | how much of the picture is hidden at each side, and at the top and bottom, when *Overscan* is on; 5 if not given. Only the KV-13M51's and the Commodore 1702's were taken from photographs; the other supplied figures are assumed | 0-15 |
| `mask.type` | `slot`, `grille` (aperture grille) or `dot` | |
| `mask.pitchMm` | from one colour to the next of the same colour; for `dot`, between nearest dots of one colour | 0.15-2 |
| `mask.slotPitchMm` | slot mask: from slot to slot downwards | 0.15-3 |
| `mask.stripeFill` | lit part of each stripe's third; for `dot`, dot size, 1 being touching | 0.2-1 |
| `mask.slotFill` | slot mask: lit part of each slot | 0.2-1 |
| `mask.slotRound` | slot mask: ends of the slots, 0 square to 1 half circles; seen once a slot is some 8 screen pixels wide | 0-1 |
| `mask.damperWires` | grille: wires whose shadows cross the picture | 0-3 |
| `mask.wholePixels` | round the pitch across to a whole number of screen pixels, which keeps a flat mask free of moire; for made-up sets such as *Default* | `true` or `false` |
| `beam.spotDark`, `beam.spotBright` | spot height at low and full drive (Gaussian sigma, in lines of a 240-line picture) | 0.05-1, 0.05-1.5 |
| `beam.horizontalSpot`, `beam.videoAmp` | spot width and amplifier softness (sigma, in pixels of a 320-wide picture) | 0.05-3 |
| `glass.shape` | `spherical`, `cylindrical` (curved across, straight down) or `flat` | |
| `glass.radiusMm` | radius of the front surface | 250-10000 |
| `glass.thicknessMm`, `glass.index` | thickness and refractive index | 1-40, 1.3-1.8 |
| `glass.transmission` | how much light the tinted glass passes | 0.1-1 |
| `glass.viewingDistanceMm` | how far the viewer sits | 200-5000 |
| `phosphor.red`, `.green`, `.blue` | CIE x, y of each phosphor | two numbers |
| `phosphor.reflectance` | how much light the screen scatters back | 0-0.9 |
| `phosphor.whiteNits` | brightness of a white screen, cd/m²; 100 if not given | 30-500 |
| `phosphor.whitePoint` | the white the set is adjusted to, `d65` or `9300k`; `9300k` if not given. Used while the *White point* menu is on *Set's own*. Only the PVM-14M4U's has a source; the others are assumed | |
| `phosphor.persistence` | light left over to the next field, red, green, blue (emulated; needs *Phosphor trails*) | three numbers, 0-0.95 |
| `inputs` | any of `rgb`, `svideo`, `composite`, `rf`, `vga`; all but `vga` if left out. The order matters: choosing a unit keeps the input in use if it is listed, else takes the first. `vga` is RGB from a VGA card: on *Native*, a source of up to 240 lines has each line drawn twice | |
| `signals` | any of `pal`, `ntsc`, `c64`, `native`; all of them if left out. Likewise kept if listed, else the first | |

The size of the overlay window is yours to choose: a unit sets the proportions of mask and picture, not how big it is on your screen. A fine mask on a large tube can be finer than your display can show, and then fades to a plain colour.

## How far to trust the supplied files

They are not measurements. Makers rarely published mask pitch, and no curvature, spot size or phosphor data was found for any of these sets. Each file's `sources` lists what has a source; **treat everything else as assumed**. Corrections from a real set or a service manual are welcome. [TV units: values and where they come from](../docs/05-units.md) lists every figure of every set. After changing a unit file, rebuild that page with `python tools/make_units_doc.py`. Its two drawings come from `python tools/make_units_diagrams.py`.

Not modelled for any set: its own decoder, comb filter, or faults peculiar to the model.
