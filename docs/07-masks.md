# Masks

Behind the glass of a colour tube is a sheet with openings, which lets each electron beam reach only its own colour of phosphor. The shape of those openings is much of what a set looks like close up. CRT-me draws three kinds, each worked out per screen pixel from the unit's figures, with no bitmaps:

| Kind | `mask.type` | Looks like | Units |
|---|---|---|---|
| Slot mask | `slot` | staggered upright dashes | Default, generic 14-inch, Commodore 1702 and 1084S, Sanyo, the Philips sets |
| Aperture grille | `grille` | unbroken upright stripes | the Sony Trinitrons |
| Dot mask | `dot` | round dots in triangles | the example monitor |

These are CRT-me's own renderings, not photographs. The sizes of the lit parts are mostly assumed: see [how far to trust the unit files](../units/README.md#how-far-to-trust-the-supplied-files).

## True size

A 112 x 46 mm slice from the middle of each set, where white, grey, red and dim red meet, as large as it was in life. Pick the picture for your screen, open it on its own and view it with one image pixel to one screen pixel (100%, allowing for any display scaling). The page itself shrinks wide pictures.

| Your screen | Picture |
|---|---|
| 1080p, 24-inch | [1080p](images/masks-true-size-1080p.png) |
| 1440p, 27-inch, or 34-inch ultrawide | [1440p](images/masks-true-size-1440p.png) |
| 4K, 27-inch | [4K](images/masks-true-size-4k.png) |

![A slice of each set's picture at true size, for a 1440p screen](images/masks-true-size-1440p.png)

The program does the same for the whole picture with *Frame and snapping*, then *True size*.

## Close up

Each panel is 9 x 6 mm of screen. As seen by default, with brightness boost on, which gives up mask contrast in bright areas:

![Every unit's mask close up, with brightness boost on](images/masks-boost-on.jpg)

With brightness boost off, which shows the mask itself:

![Every unit's mask close up, with brightness boost off](images/masks-boost-off.jpg)

## From small to large

One unit of each kind, the same patch of screen drawn with 1.5 to 12 output pixels to each repeat of the mask. Under about 3 pixels the pattern cannot be shown and fades towards an even tone, and the average light stays much the same throughout.

![A slot mask, an aperture grille and a dot mask drawn at six sizes](images/masks-zoom.jpg)

## Phosphor grain (emulated)

A real tube's phosphor coating is not quite even. CRT-me imitates that with a fixed mottle, broad patches and finer blotches within each dash. This is **emulated**: its sizes and strengths are chosen by eye, not measured. It is on at *Medium* by default, and set under *Effects*, *Phosphor grain* in the tray.

Each panel is 4.5 x 3 mm of white, with brightness boost off:

![Four units' masks with phosphor grain off, low, medium and high](images/masks-grain.jpg)

The other pictures on this page have it off, to show the mask alone.

## Giving a unit a mask

A unit is a `.json` file in the `units` folder beside `crt-me.exe`. Its `mask` section sets the pattern:

```json
"mask": { "type": "slot", "pitchMm": 0.6, "slotPitchMm": 0.7, "stripeFill": 0.7, "slotFill": 0.85, "slotRound": 0.7 }
```

| Setting | Used by | Meaning | Range |
|---|---|---|---|
| `type` | all | `slot`, `grille` or `dot` | |
| `pitchMm` | all | from one colour to the next of the same colour; for `dot`, between nearest dots of one colour | 0.15-2 |
| `slotPitchMm` | slot | from slot to slot downwards | 0.15-3 |
| `stripeFill` | all | lit part of each stripe's third; for `dot`, dot size, 1 being touching | 0.2-1 |
| `slotFill` | slot | lit part of each slot | 0.2-1 |
| `slotRound` | slot | ends of the slots, 0 square to 1 half circles; only seen magnified | 0-1 |
| `damperWires` | grille | wires whose shadows cross the picture | 0-3 |

The mask's size on your screen follows from `screen.widthMm` and `screen.heightMm` and the size of the window. The other settings of a unit are in [units/README.md](../units/README.md). Saving the file of the set in use updates the picture within about a second.

## Making these pictures

With Python, Pillow and a built `crt-me.exe`, `python tools/mask_sheet.py --docs` remakes the pictures here. While working on a mask:

```
python tools/mask_sheet.py --name before
python tools/mask_sheet.py --against before
python tools/mask_sheet.py --zoom --unit dot
```

The first keeps a baseline, the second sets every unit beside it and says which changed, and the third shows one set from small to large. Results go to `testcards/local/masks`; add `--build` after changing a shader.
