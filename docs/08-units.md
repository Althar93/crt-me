# TV units: values and where they come from

Every set CRT-me ships with, each figure it uses, and how far to trust it. The values are those of the files in [`units`](../units). Sources are those recorded in the files; most pages were not re-read when this table was made.

| Confidence | Meaning |
|---|---|
| Sourced | a public page states it for this model |
| Measured from photos | read off public photographs of this set |
| Fitted to photos | chosen so that the render matches photographs of this set |
| Inferred from a specification | a figure chosen to fit what a public specification claims; the reasoning is ours |
| From a related model | stated for a sibling model |
| Weak: general or second-hand | stated for the design in general, or read only as a search summary, or only part of the value is supported |
| Arbitrary (assumed) | no source: a plausible figure that may well be wrong |

A value marked *default* is not in the set's file and is the program's fallback: the generic slot-mask set's, except that slot ends are square.

**Units of the beam figures:** spot height is a Gaussian sigma in lines of a 240-line picture, spot width and amplifier softness in pixels of a 320-wide picture. They are shares of the screen, so the beam is the same size in millimetres whatever signal or source resolution is used. The exception is *Default*, an invented set taken to be built for the source: with *Native*, its beam figures count the source's own pixels and lines.

## What is measured

The names are the settings in a unit file. The drawings are not to scale.

![Where the screen size, face shape, radius, thickness and viewing distance are measured](images/units-glass.svg)

![Where the mask pitch, slot sizes and beam spot are measured](images/units-mask.svg)

## Units

- [Default](#default)
- [Generic 14-inch dot mask](#generic-14-inch-dot-mask)
- [Generic 14-inch slot mask](#generic-14-inch-slot-mask)
- [Brandt 55170 RH](#brandt-55170-rh)
- [Commodore 1084S monitor](#commodore-1084s-monitor)
- [Commodore 1702 monitor](#commodore-1702-monitor)
- [Philips 17PT1565](#philips-17pt1565)
- [Philips 21PT4457](#philips-21pt4457)
- [Roadstar CTV-1020](#roadstar-ctv-1020)
- [Sanyo DS13320](#sanyo-ds13320)
- [Sony CPD-G420 PC monitor](#sony-cpd-g420-pc-monitor)
- [Sony Trinitron KV-1395](#sony-trinitron-kv-1395)
- [Sony Trinitron KV-13M51](#sony-trinitron-kv-13m51)
- [Sony Trinitron KV-13TR28](#sony-trinitron-kv-13tr28)
- [Sony FD Trinitron KV-14AF1](#sony-fd-trinitron-kv-14af1)
- [Sony FD Trinitron KV-20FS100](#sony-fd-trinitron-kv-20fs100)
- [Sony FD Trinitron KV-27FS100](#sony-fd-trinitron-kv-27fs100)
- [Sony Trinitron KV-27S42](#sony-trinitron-kv-27s42)
- [Sony PVM-14M4U monitor](#sony-pvm-14m4u-monitor)

## Default

[`default.json`](../units/default.json). Not a real set: a flat-faced tube exactly as large as its picture is on your monitor, built for whatever resolution it is fed, and the source's shape, so nothing is stretched or barred. Every figure is assumed; the 13-inch size written here is arbitrary and used only where the monitor's size is not known, and by the offline render.

![The PAL test card over RGB on the Default](images/units/default.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Arbitrary (assumed) | none |
| Overscan (across, down) | 0%, 0% at each edge | Arbitrary (assumed) | nothing hidden: a computer monitor, or a made-up set |
| Mask type | slot | Arbitrary (assumed) | none |
| Mask pitch | 0.75 mm | Arbitrary (assumed) | none |
| Slot pitch | 0.8 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Slot fill | 0.85 | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | flat | Arbitrary (assumed) | none |
| Glass thickness | 14 mm | Arbitrary (assumed) | none |
| Refractive index | 1.53 | Arbitrary (assumed) | none |
| Glass transmission | 0.55 | Arbitrary (assumed) | none |
| Viewing distance | 1000 mm | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, S-Video, composite, aerial | Arbitrary (assumed) | none |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |

## Generic 14-inch dot mask

[`generic-14-dot.json`](../units/generic-14-dot.json). Not a real model: it shows the dot mask. Every figure is invented.

![The PAL test card over RGB on the Generic 14-inch dot mask](images/units/generic-14-dot.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Arbitrary (assumed) | none |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | dot | Arbitrary (assumed) | none |
| Mask pitch | 0.5 mm | Arbitrary (assumed) | none |
| Dot size | 0.85 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 700 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, composite | Arbitrary (assumed) | none |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |

## Generic 14-inch slot mask

[`generic-14-slot.json`](../units/generic-14-slot.json). Not a real set: an ordinary slot-mask TV, and a starting point for your own. Every figure is assumed.

![The PAL test card over RGB on the Generic 14-inch slot mask](images/units/generic-14-slot.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 270 × 203 mm | Arbitrary (assumed) | none |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | Arbitrary (assumed) | none |
| Mask pitch | 0.6 mm | Arbitrary (assumed) | none |
| Slot pitch | 0.7 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Slot fill | 0.85 | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 | Arbitrary (assumed) | none |
| Spot width | 0.35 | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 600 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm | Arbitrary (assumed) | none |
| Refractive index | 1.53 | Arbitrary (assumed) | none |
| Glass transmission | 0.6 | Arbitrary (assumed) | none |
| Viewing distance | 700 mm | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 | Arbitrary (assumed) | none |
| Inputs | RGB, S-Video, composite, aerial | Arbitrary (assumed) | none |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |

## Brandt 55170 RH

[`brandt-55170rh.json`](../units/brandt-55170rh.json). 21-inch European set (Thomson TX807 chassis), RGB through SCART. The beam's width and the video amplifier's softness are fitted to photographs of the 240p Test Suite's grid on this set; the two cannot be told apart that way, and the grid was rebuilt from the photographs. The size in millimetres, mask, glass, spot height and phosphors are assumed. A SECAM set; SECAM is not simulated.

![The PAL test card over RGB on the Brandt 55170 RH](images/units/brandt-55170rh.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 406 × 305 mm | Weak: general or second-hand | [khaz's post](https://www.retrogameboards.com/t/project-help-crt-4-3-circles-photo-gallery/708); 21-inch tube stated; the visible millimetres are assumed |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | Arbitrary (assumed) | none |
| Mask pitch | 0.75 mm | Arbitrary (assumed) | none |
| Slot pitch | 0.82 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Slot fill | 0.85 | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.25 | Fitted to photos | [khaz's post](https://www.retrogameboards.com/t/project-help-crt-4-3-circles-photo-gallery/708); 240p Test Suite grid; one set |
| Amplifier softness | 0.18 | Fitted to photos | [khaz's post](https://www.retrogameboards.com/t/project-help-crt-4-3-circles-photo-gallery/708); cannot be told apart from the spot |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 850 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, composite, aerial | Weak: general or second-hand | [khaz's post](https://www.retrogameboards.com/t/project-help-crt-4-3-circles-photo-gallery/708); RGB stated; composite and aerial assumed |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |

## Commodore 1084S monitor

[`commodore-1084s.json`](../units/commodore-1084s.json). Pitch, mask and size are sourced. The video amplifier's softness is chosen so that the 640 columns its manual claims over RGB can still be told apart; the spot, glass and phosphor figures are assumed. Sources disagree on the mask: one manual says in-line dot, another slotted triplet, and a database lists the 1084S-P as a shadow mask.

![The C64 test card over RGB on the Commodore 1084S monitor](images/units/commodore-1084s.jpg)

*The C64 test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Sourced | [Big Book of Amiga Hardware](https://bigbookofamigahardware.com/bboah/Product.aspx?id=850); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | Sourced | [Big Book of Amiga Hardware](https://bigbookofamigahardware.com/bboah/Product.aspx?id=850) |
| Mask pitch | 0.42 mm | Sourced | [Big Book of Amiga Hardware](https://bigbookofamigahardware.com/bboah/Product.aspx?id=850) |
| Slot pitch | 0.6 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 *(default)* | Arbitrary (assumed) | none |
| Slot fill | 0.85 *(default)* | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.18 | Arbitrary (assumed) | none |
| Spot height, bright | 0.27 | Arbitrary (assumed) | none |
| Spot width | 0.3 | Arbitrary (assumed) | none |
| Amplifier softness | 0.15 | Inferred from a specification | [1084S manual](https://www.manualslib.com/manual/1301572/Commodore-1084s.html?page=18); 640 lines claimed over RGB |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 600 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, S-Video, composite | Sourced | [Big Book of Amiga Hardware](https://bigbookofamigahardware.com/bboah/Product.aspx?id=850) |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |

## Commodore 1702 monitor

[`commodore-1702.json`](../units/commodore-1702.json). Pitch, mask, size and inputs are sourced; its service manual lists the tube as a 370FVB22(E), or a Toshiba 370NVB22-AB in sets marked T. The glass, beam and phosphor figures are assumed. The source lists the NTSC model; a PAL one was sold in Europe.

![The C64 test card over S-Video on the Commodore 1702 monitor](images/units/commodore-1702.jpg)

*The C64 test card over S-Video, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/commodore/commodore-1702a); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | Sourced | [1702 user manual](https://www.manualslib.com/manual/896391/Commodore-1702.html?page=9); vertical stripe |
| Mask pitch | 0.64 mm | Sourced | [1702 user manual](https://www.manualslib.com/manual/896391/Commodore-1702.html?page=9) |
| Slot pitch | 0.75 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 *(default)* | Arbitrary (assumed) | none |
| Slot fill | 0.85 *(default)* | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 550 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | S-Video, composite | Sourced | [CRT Database](https://crtdatabase.com/crts/commodore/commodore-1702a) |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |

## Philips 17PT1565

[`philips-17pt1565.json`](../units/philips-17pt1565.json). 17-inch European set. The shape of its slot mask is read off a close-up photograph, too small to be exact; the pitch in millimetres, the picture size, glass and inputs are assumed.

![The PAL test card over RGB on the Philips 17PT1565](images/units/philips-17pt1565.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 325 × 244 mm | Arbitrary (assumed) | none |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | Measured from photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593) |
| Mask pitch | 0.65 mm | Arbitrary (assumed) | none |
| Slot pitch | 0.64 mm | Measured from photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593); ratio to the pitch; rough |
| Stripe fill | 0.75 | Measured from photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593); rough |
| Slot fill | 0.82 | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 700 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, composite, aerial | Arbitrary (assumed) | none |
| Signals | PAL, C64 | Arbitrary (assumed) | none |

## Philips 21PT4457

[`philips-21pt4457.json`](../units/philips-21pt4457.json). 21-inch European set. The shape of its slot mask is fitted to a close-up photograph; the pitch in millimetres, the picture size, glass and inputs are assumed.

![The PAL test card over RGB on the Philips 21PT4457](images/units/philips-21pt4457.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 406 × 305 mm | Arbitrary (assumed) | none |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | Measured from photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593) |
| Mask pitch | 0.75 mm | Arbitrary (assumed) | none |
| Slot pitch | 0.82 mm | Measured from photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593); ratio to the pitch |
| Stripe fill | 0.76 | Fitted to photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593) |
| Slot fill | 0.89 | Fitted to photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593) |
| Slot end rounding | 0.7 | Measured from photos | [libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593); seen, not measured |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 850 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, composite, aerial | Arbitrary (assumed) | none |
| Signals | PAL, C64 | Arbitrary (assumed) | none |

## Roadstar CTV-1020

[`roadstar-ctv-1020.json`](../units/roadstar-ctv-1020.json). A 10-inch portable PAL set. No manufacturer specification was found: the size, PAL and the SCART and aerial sockets come from a retailer's listing. That SCART carries composite only is assumed, as are the mask, pitch, glass and beam figures.

![The PAL test card over composite on the Roadstar CTV-1020](images/units/roadstar-ctv-1020.jpg)

*The PAL test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 188 × 141 mm | Weak: general or second-hand | [retailer listing](https://www.ami64.com/product-page/roadstar-ctv-1020-10-crt-tv); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | Arbitrary (assumed) | none |
| Mask pitch | 0.6 mm | Arbitrary (assumed) | none |
| Slot pitch | 0.7 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 *(default)* | Arbitrary (assumed) | none |
| Slot fill | 0.85 *(default)* | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 400 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | Weak: general or second-hand | [retailer listing](https://www.ami64.com/product-page/roadstar-ctv-1020-10-crt-tv); SCART and aerial; that SCART has no RGB is assumed |
| Signals | PAL | Arbitrary (assumed) | none |

## Sanyo DS13320

[`sanyo-ds13320.json`](../units/sanyo-ds13320.json). 13-inch set. The stripe pitch is measured from a photograph. The slot mask is taken from related Sanyo DS models; its slot pitch, the glass, beam and phosphor figures are assumed. An NTSC set.

![The NTSC test card over composite on the Sanyo DS13320](images/units/sanyo-ds13320.jpg)

*The NTSC test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Sourced | [manual (read as a search summary)](https://www.manualslib.com/manual/148557/Sanyo-Ds13320-Ds19310.html); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | slot | From a related model | [CRT Database](https://crtdatabase.com/crts/sanyo/sanyo-ds13380) |
| Mask pitch | 0.57 mm | Measured from photos | [wackoid photos](https://wackoid.com/game/10-pictures-that-show-why-crt-tvs-are-better-for-gaming/) |
| Slot pitch | 0.7 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Slot fill | 0.85 | Arbitrary (assumed) | none |
| Slot end rounding | 0.7 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 550 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | Weak: general or second-hand | [manual (read as a search summary)](https://www.manualslib.com/manual/148557/Sanyo-Ds13320-Ds19310.html) |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony CPD-G420 PC monitor

[`sony-cpd-g420.json`](../units/sony-cpd-g420.json). A 19-inch FD Trinitron computer monitor. It draws the source's own lines and pixels; low VGA modes, which the real monitor draws with every line twice, are not doubled here. Size and mask pitch are sourced. The beam, glass, phosphors and damper wires are assumed. At window sizes the grille is too fine to see without magnifying.

![The Native test card over RGB on the Sony CPD-G420 PC monitor](images/units/sony-cpd-g420.jpg)

*The Native test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 352 × 264 mm | Sourced | [Sony specification page](https://www.sony.jp/cat/products/CPD-G420/spec.html) |
| Overscan (across, down) | 0%, 0% at each edge | Arbitrary (assumed) | nothing hidden: a computer monitor, or a made-up set |
| Mask type | aperture grille | Sourced | [Sony specification page](https://www.sony.jp/cat/products/CPD-G420/spec.html) |
| Mask pitch | 0.24 mm | Sourced | [Sony specification page](https://www.sony.jp/cat/products/CPD-G420/spec.html); page gives 0.24-0.25 mm |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 2 | Arbitrary (assumed) | none |
| Spot height, dim | 0.1 | Arbitrary (assumed) | none |
| Spot height, bright | 0.15 | Arbitrary (assumed) | none |
| Spot width | 0.1 | Arbitrary (assumed) | none |
| Amplifier softness | 0.06 | Arbitrary (assumed) | none |
| Face shape | flat | From a related model | [CRT Database](https://crtdatabase.com/crts/sony/sony-cpd-g420s); the G420S variant |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB | Sourced | [Sony specification page](https://www.sony.jp/cat/products/CPD-G420/spec.html) |
| Signals | Native | Arbitrary (assumed) | none |

## Sony Trinitron KV-1395

[`sony-kv-1395.json`](../units/sony-kv-1395.json). No specification for this model was found. CRT Database calls the 13-inch KV-1367 (1986) similar to it, but without its remote control and A/V inputs: the grille, size and inputs come from that remark. The mask pitch, face radius, beam, phosphor and damper wire figures are assumed. An NTSC set.

![The NTSC test card over composite on the Sony Trinitron KV-1395](images/units/sony-kv-1395.jpg)

*The NTSC test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | From a related model | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-1367); the KV-1367; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | From a related model | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-1367); the KV-1367 |
| Mask pitch | 0.6 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 1 | Weak: general or second-hand | [Wikipedia: Trinitron](https://en.wikipedia.org/wiki/Trinitron); one wire at 15 inches and below |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | cylindrical | Weak: general or second-hand | [Wikipedia: Aperture grille](https://en.wikipedia.org/wiki/Aperture_grille); the Trinitron design in general |
| Face radius | 500 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | From a related model | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-1367); implied: it says the KV-1367 lacks them |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony Trinitron KV-13M51

[`sony-kv-13m51.json`](../units/sony-kv-13m51.json). Curved aperture grille set. The pitch is measured from photographs; size and inputs are from the sibling KV-13M53. The face's radius, beam and phosphor figures are assumed. An NTSC set.

![The NTSC test card over composite on the Sony Trinitron KV-13M51](images/units/sony-kv-13m51.jpg)

*The NTSC test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | From a related model | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-13m53) |
| Overscan (across, down) | 2%, 5% at each edge | Measured from photos | photographs of the sibling KV-13M53; estimated by eye; checked against screenshots, which put across about 1 point high |
| Mask type | aperture grille | From a related model | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-13m53) |
| Mask pitch | 0.56 mm | Measured from photos | [wackoid photos](https://wackoid.com/game/10-pictures-that-show-why-crt-tvs-are-better-for-gaming/) |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 1 | Arbitrary (assumed) | none |
| Spot height, dim | 0.23 | Fitted to photos | two photographs of the sibling KV-13M53; fitted to scanline depth |
| Spot height, bright | 0.35 | Fitted to photos | two photographs of the sibling KV-13M53; fitted to scanline depth |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | cylindrical | Arbitrary (assumed) | none |
| Face radius | 500 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | From a related model | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-13m53) |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony Trinitron KV-13TR28

[`sony-kv-13tr28.json`](../units/sony-kv-13tr28.json). Aperture grille, pitch, size and inputs are sourced. That the face is curved across and straight down comes from the Trinitron design in general; its radius is assumed, as are the beam and phosphor figures and the damper wire's position. An NTSC set.

![The NTSC test card over composite on the Sony Trinitron KV-13TR28](images/units/sony-kv-13tr28.jpg)

*The NTSC test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-13tr28); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-13tr28) |
| Mask pitch | 0.6 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-13tr28) |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 1 | Weak: general or second-hand | [Wikipedia: Trinitron](https://en.wikipedia.org/wiki/Trinitron); one wire at 15 inches and below |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | cylindrical | Weak: general or second-hand | [Wikipedia: Aperture grille](https://en.wikipedia.org/wiki/Aperture_grille); the Trinitron design in general |
| Face radius | 500 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-13tr28) |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony FD Trinitron KV-14AF1

[`sony-kv-14af1.json`](../units/sony-kv-14af1.json). Flat 14-inch WEGA sold in Japan in 1999. The pitch is measured from photographs. The visible size is taken as 13 inches, and RGB comes through its AV Multi socket. Glass thickness, beam and phosphor figures are assumed. An NTSC set.

![The NTSC test card over RGB on the Sony FD Trinitron KV-14AF1](images/units/sony-kv-14af1.jpg)

*The NTSC test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Arbitrary (assumed) | none |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | Arbitrary (assumed) | none |
| Mask pitch | 0.55 mm | Measured from photos | [wackoid photos](https://wackoid.com/game/10-pictures-that-show-why-crt-tvs-are-better-for-gaming/) |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 1 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | flat | Weak: general or second-hand | [Sony press release (read as a search summary)](https://www.sony.co.jp/SonyInfo/News/Press_Archive/199903/99-032/) |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, S-Video, composite, aerial | Weak: general or second-hand | [Sony press release (read as a search summary)](https://www.sony.co.jp/SonyInfo/News/Press_Archive/199903/99-032/) |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony FD Trinitron KV-20FS100

[`sony-kv-20fs100.json`](../units/sony-kv-20fs100.json). Flat aperture grille set. Size, mask and inputs are sourced; its component input is not simulated. The pitch could not be found or measured and is assumed, as are the beam and phosphor figures. An NTSC set.

![The NTSC test card over composite on the Sony FD Trinitron KV-20FS100](images/units/sony-kv-20fs100.jpg)

*The NTSC test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 406 × 305 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-20fs100); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-20fs100) |
| Mask pitch | 0.6 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 2 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | flat | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-20fs100) |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony FD Trinitron KV-27FS100

[`sony-kv-27fs100.json`](../units/sony-kv-27fs100.json). Aperture grille and flat glass are sourced. The pitch, visible size, thickness, inputs, beam and phosphor figures are all assumed: no published values were found. An NTSC set.

![The NTSC test card over S-Video on the Sony FD Trinitron KV-27FS100](images/units/sony-kv-27fs100.jpg)

*The NTSC test card over S-Video, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 528 × 396 mm | Arbitrary (assumed) | none |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | Weak: general or second-hand | [Wikipedia: WEGA](https://en.wikipedia.org/wiki/FD_Trinitron/WEGA); the model line |
| Mask pitch | 0.7 mm | Arbitrary (assumed) | none |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 2 | Weak: general or second-hand | [Wikipedia: Trinitron](https://en.wikipedia.org/wiki/Trinitron); two wires above 15 inches |
| Spot height, dim | 0.18 | Arbitrary (assumed) | none |
| Spot height, bright | 0.28 | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | flat | Weak: general or second-hand | [Wikipedia: WEGA](https://en.wikipedia.org/wiki/FD_Trinitron/WEGA); the model line |
| Glass thickness | 16 mm | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.5 | Arbitrary (assumed) | none |
| Viewing distance | 1600 mm | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | S-Video, composite, aerial | Arbitrary (assumed) | none |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony Trinitron KV-27S42

[`sony-kv-27s42.json`](../units/sony-kv-27s42.json). Curved aperture grille set. Pitch, size and inputs are sourced. The face's radius, beam and phosphor figures are assumed. An NTSC set.

![The NTSC test card over S-Video on the Sony Trinitron KV-27S42](images/units/sony-kv-27s42.jpg)

*The NTSC test card over S-Video, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 549 × 411 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-27s42); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-27s42) |
| Mask pitch | 0.75 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-27s42) |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 2 | Arbitrary (assumed) | none |
| Spot height, dim | 0.14 *(default)* | Arbitrary (assumed) | none |
| Spot height, bright | 0.21 *(default)* | Arbitrary (assumed) | none |
| Spot width | 0.35 *(default)* | Arbitrary (assumed) | none |
| Amplifier softness | 0.3 *(default)* | Arbitrary (assumed) | none |
| Face shape | cylindrical | Arbitrary (assumed) | none |
| Face radius | 1000 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | S-Video, composite, aerial | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-kv-27s42) |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony PVM-14M4U monitor

[`sony-pvm-14m4u.json`](../units/sony-pvm-14m4u.json). A broadcast monitor, much sharper than a home set. Pitch, mask, size and inputs are sourced; component input is not modelled. The curve of the face, the beam, the glass, the phosphors and the damper wire are assumed. Picking it switches to RGB.

![The PAL test card over RGB on the Sony PVM-14M4U monitor](images/units/sony-pvm-14m4u.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-pvm-14m4u); diagonal; millimetres computed at 4:3 |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-pvm-14m4u) |
| Mask pitch | 0.25 mm | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-pvm-14m4u) |
| Stripe fill | 0.7 | Arbitrary (assumed) | none |
| Damper wires | 1 | Arbitrary (assumed) | none |
| Spot height, dim | 0.13 | Arbitrary (assumed) | none |
| Spot height, bright | 0.2 | Arbitrary (assumed) | none |
| Spot width | 0.2 | Arbitrary (assumed) | none |
| Amplifier softness | 0.12 | Arbitrary (assumed) | none |
| Face shape | cylindrical | Arbitrary (assumed) | none |
| Face radius | 1000 mm | Arbitrary (assumed) | none |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, S-Video, composite | Sourced | [CRT Database](https://crtdatabase.com/crts/sony/sony-pvm-14m4u) |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |
