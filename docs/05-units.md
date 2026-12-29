# TV units: values and where they come from

Every set CRT-me ships with, each figure it uses, and how far to trust it. The values are those of the files in [`units`](../units). Sources are those recorded in the files; most pages were not re-read when this table was made.

**Where the figures come from:** a number of sources: the sets' user manuals and other maker documents, public databases, and public photographs and footage. The measurements have been reviewed by hand. AI has been used primarily to converge on figures that would otherwise be assumed, using photographs and footage, for instance for the overscan, the face shape and the slot dimensions. The table below says how far to trust each figure, and many are still assumptions.

| Confidence | Meaning |
|---|---|
| Sourced | a public page states it for this model |
| Measured from photos | read off public photographs of this set |
| Fitted to photos | chosen so that the render matches photographs of this set |
| Inferred from a specification | a figure chosen to fit what a public specification claims; the reasoning is ours |
| From a related model | stated for a sibling model |
| Weak: general or second-hand | stated for the design in general, or read only as a search summary, or only part of the value is supported |
| Arbitrary (assumed) | no source: a plausible figure that may well be wrong |

A value marked *default* is not in the set's file and is the program's fallback: the built-in generic slot-mask set's, except that slot ends are square.

**Units of the beam figures:** spot height is a Gaussian sigma in lines of a 240-line picture, spot width and amplifier softness in pixels of a 320-wide picture. They are shares of the screen, so the beam is the same size in millimetres whatever signal or source resolution is used. The exception is *Default*, an invented set taken to be built for the source: with *Native*, its beam figures count the source's own pixels and lines, except that on a slot mask the spot height is never under 0.15 of the slot pitch (assumed), so that lines much finer than the slots run together instead of beating with them.

## What is measured

The names are the settings in a unit file. The drawings are not to scale.

![Where the screen size, face shape, radius, thickness and viewing distance are measured](images/units-glass.svg)

![Where the mask pitch, slot sizes and beam spot are measured](images/units-mask.svg)

## Units

- [Default](#default)
- [Commodore 1702 monitor](#commodore-1702-monitor)
- [IBM 8513 VGA monitor](#ibm-8513-vga-monitor)
- [Roadstar CTV-1020](#roadstar-ctv-1020)
- [Sony Trinitron KV-13M51](#sony-trinitron-kv-13m51)
- [Sony PVM-14M4U monitor](#sony-pvm-14m4u-monitor)

## Default

[`default.json`](../units/default.json). Not a real set: a flat-faced tube exactly as large as its picture is on your monitor, built for whatever resolution it is fed, and the source's shape, so nothing is stretched or barred. Every figure is assumed; the 13-inch size written here is arbitrary and used only where the monitor's size is not known, and by the offline render.

![The PAL test card over RGB on the Default](images/units/default.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Arbitrary (assumed) | none |
| Corner radius | 0 mm *(default)* | Arbitrary (assumed) | none |
| Edge bow | 0 mm *(default)* | Arbitrary (assumed) | none |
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
| White point | 9300 K | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, VGA, S-Video, composite, aerial | Arbitrary (assumed) | none |
| Signals | Native, PAL, NTSC, C64 | Arbitrary (assumed) | none |

## Commodore 1702 monitor

[`commodore-1702.json`](../units/commodore-1702.json). Pitch, mask, size and inputs are sourced; its service manual lists the tube as a 370FVB22(E), or a Toshiba 370NVB22-AB in sets marked T. The outline of the picture, its corners and bowed edges, is estimated from a photograph and drawings; the glass, beam and phosphor figures are assumed. The source lists the NTSC model; a PAL one was sold in Europe.

![The C64 test card over S-Video on the Commodore 1702 monitor](images/units/commodore-1702.jpg)

*The C64 test card over S-Video, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Sourced | [CRT Database: Commodore 1702A page](https://crtdatabase.com/crts/commodore/commodore-1702a); diagonal; millimetres computed at 4:3 |
| Corner radius | 10 mm | Measured from photos | a photograph of this set and two drawings of it; the photograph gives 14 mm, the drawings 8 to 12 |
| Edge bow | 4 mm | Measured from photos | a photograph of this set and two drawings of it; rough: they differ |
| Overscan (across, down) | 0%, 2% at each edge | Measured from photos | a photograph of a 1702 showing an NES; measured against the game's own picture; one set, with its controls as found |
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
| White point | 9300 K | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | S-Video, composite | Sourced | [CRT Database: Commodore 1702A page](https://crtdatabase.com/crts/commodore/commodore-1702a) |
| Signals | NTSC, PAL, C64 | Arbitrary (assumed) | none |

## IBM 8513 VGA monitor

[`ibm-8513.json`](../units/ibm-8513.json). A 12-inch IBM PS/2 colour monitor of 1987 with a dot mask. Pitch, viewing area, faceplate curvature and phosphor type come from an archived IBM specification sheet; the mask is listed as a shadow mask by CRT Database. It takes VGA, so it draws the source's own pixels and lines, with each line twice for a source of up to 240 lines, as a VGA card sends its low-resolution modes; the 350-line modes, and VGA's 70 Hz refresh, are not treated apart. The dot size, beam and glass are assumed.

![The Native test card over VGA on the IBM 8513 VGA monitor](images/units/ibm-8513.jpg)

*The Native test card over VGA, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 212 × 155 mm | Sourced | [IBM specification sheet, archived](https://infania.net/misc/pcpartnerinfo/ctstips/3646.html) |
| Corner radius | 0 mm *(default)* | Arbitrary (assumed) | none |
| Edge bow | 0 mm *(default)* | Arbitrary (assumed) | none |
| Overscan (across, down) | 0%, 0% at each edge | Arbitrary (assumed) | nothing hidden: a computer monitor, or a made-up set |
| Mask type | dot | Sourced | [CRT Database: IBM 8513 page](https://crtdatabase.com/crts/ibm/ibm-8513); the specification sheet gives a dot pitch |
| Mask pitch | 0.28 mm | Sourced | [IBM specification sheet, archived](https://infania.net/misc/pcpartnerinfo/ctstips/3646.html); dot pitch |
| Dot size | 0.85 | Arbitrary (assumed) | none |
| Spot height, dim | 0.1 | Arbitrary (assumed) | none |
| Spot height, bright | 0.15 | Arbitrary (assumed) | none |
| Spot width | 0.2 | Arbitrary (assumed) | none |
| Amplifier softness | 0.15 | Arbitrary (assumed) | none |
| Face shape | spherical | Arbitrary (assumed) | none |
| Face radius | 635 mm | Sourced | [IBM specification sheet, archived](https://infania.net/misc/pcpartnerinfo/ctstips/3646.html); screen curvature |
| Glass thickness | 11 mm *(default)* | Arbitrary (assumed) | none |
| Refractive index | 1.53 *(default)* | Arbitrary (assumed) | none |
| Glass transmission | 0.6 *(default)* | Arbitrary (assumed) | none |
| Viewing distance | 700 mm *(default)* | Arbitrary (assumed) | none |
| Phosphor colours (CIE x, y) | red 0.63, 0.34; green 0.31, 0.595; blue 0.155, 0.07 *(default)* | Arbitrary (assumed) | none |
| White point | 9300 K | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | VGA | Sourced | [CRT Database: IBM 8513 page](https://crtdatabase.com/crts/ibm/ibm-8513); VGA is its only input |
| Signals | Native | Arbitrary (assumed) | none |

## Roadstar CTV-1020

[`roadstar-ctv-1020.json`](../units/roadstar-ctv-1020.json). A 10-inch portable PAL set. No manufacturer specification was found: the size, PAL and the SCART and aerial sockets come from a retailer's listing. That SCART carries composite only is assumed, as are the mask, pitch, glass and beam figures. The corners and bowed edges of the picture are fitted to a photograph.

![The PAL test card over composite on the Roadstar CTV-1020](images/units/roadstar-ctv-1020.jpg)

*The PAL test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 188 × 141 mm | Weak: general or second-hand | [retailer listing](https://www.ami64.com/product-page/roadstar-ctv-1020-10-crt-tv); diagonal; millimetres computed at 4:3 |
| Corner radius | 8 mm | Fitted to photos | a photograph of this set; taking the listed size as given |
| Edge bow | 2 mm | Fitted to photos | a photograph of this set |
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
| White point | 9300 K | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | Weak: general or second-hand | [retailer listing](https://www.ami64.com/product-page/roadstar-ctv-1020-10-crt-tv); SCART and aerial; that SCART has no RGB is assumed |
| Signals | PAL | Arbitrary (assumed) | none |

## Sony Trinitron KV-13M51

[`sony-kv-13m51.json`](../units/sony-kv-13m51.json). Curved aperture grille set. The pitch is measured from photographs; size and inputs are from the sibling KV-13M53. The face's radius, beam and phosphor figures are assumed. An NTSC set.

![The NTSC test card over composite on the Sony Trinitron KV-13M51](images/units/sony-kv-13m51.jpg)

*The NTSC test card over composite, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | From a related model | [CRT Database: Sony KV-13M53 page](https://crtdatabase.com/crts/sony/sony-kv-13m53) |
| Corner radius | 0 mm *(default)* | Arbitrary (assumed) | none |
| Edge bow | 0 mm *(default)* | Arbitrary (assumed) | none |
| Overscan (across, down) | 2%, 5% at each edge | Measured from photos | photographs of the sibling KV-13M53; estimated by eye; checked against screenshots, which put across about 1 point high |
| Mask type | aperture grille | From a related model | [CRT Database: Sony KV-13M53 page](https://crtdatabase.com/crts/sony/sony-kv-13m53) |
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
| White point | 9300 K | Arbitrary (assumed) | none |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | composite, aerial | From a related model | [CRT Database: Sony KV-13M53 page](https://crtdatabase.com/crts/sony/sony-kv-13m53) |
| Signals | NTSC | Arbitrary (assumed) | none |

## Sony PVM-14M4U monitor

[`sony-pvm-14m4u.json`](../units/sony-pvm-14m4u.json). A broadcast monitor, much sharper than a home set. Pitch, mask, size, inputs and white point are sourced; component input is not modelled. The curve of the face, the beam, the glass, the phosphors and the damper wire are assumed.

![The PAL test card over RGB on the Sony PVM-14M4U monitor](images/units/sony-pvm-14m4u.jpg)

*The PAL test card over RGB, as simulated: not a photograph of the set.*

| Measurement | Value | Confidence | Public source |
|---|---|---|---|
| Picture size | 264 × 198 mm | Sourced | [CRT Database: Sony PVM-14M4U page](https://crtdatabase.com/crts/sony/sony-pvm-14m4u); diagonal; millimetres computed at 4:3 |
| Corner radius | 0 mm *(default)* | Arbitrary (assumed) | none |
| Edge bow | 0 mm *(default)* | Arbitrary (assumed) | none |
| Overscan (across, down) | 5%, 5% at each edge | Arbitrary (assumed) | a usual figure for a set of the time, not measured on this one |
| Mask type | aperture grille | Sourced | [CRT Database: Sony PVM-14M4U page](https://crtdatabase.com/crts/sony/sony-pvm-14m4u) |
| Mask pitch | 0.25 mm | Sourced | [CRT Database: Sony PVM-14M4U page](https://crtdatabase.com/crts/sony/sony-pvm-14m4u) |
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
| White point | D65 | Sourced | [Sony PVM-14M4U operation manual, archived](https://archive.org/stream/SonyPVM14M2ManualWithServiceMENUPvm20m4a/Sony%20PVM-14M2%20-%20Manual%20with%20Service%20MENU%20-%20pvm20m4a_djvu.txt); factory setting |
| Screen reflectance | 0.35 *(default)* | Arbitrary (assumed) | none |
| White brightness, whole screen | 100 cd/m² *(default)* | Arbitrary (assumed) | none |
| Phosphor trail (R, G, B) | 0.008, 0.003, 0.002 *(default)* | Arbitrary (assumed) | none |
| Inputs | RGB, S-Video, composite | Sourced | [CRT Database: Sony PVM-14M4U page](https://crtdatabase.com/crts/sony/sony-pvm-14m4u) |
| Signals | PAL, NTSC, C64, Native *(default)* | Arbitrary (assumed) | none |
## Shared by every unit

These come with the signal, the set's condition or an effect, not with a unit file. The fault, aerial and colour figures are all assumed.

### Faults by condition

A faultless set has none of them.

| Fault | Typical | Worn |
|---|---|---|
| Red to blue convergence error at the corners | 0.5 mm | 1.2 mm |
| Extra spot size at the corners | 35% | 80% |
| Picture growth, black to full white | 1.5% | 3.5% |
| Brightness limiter, dimming at full white | 25% | 45% |
| Pincushion | 0.5% | 1.4% |
| Tilt | none | 0.008 rad |
| Mains hum ripple | none | 3.5% |
| Line jitter | none | 0.35 signal pixel |
| Decoder phase error (a tint on NTSC) | 0.07 rad | 0.17 rad |
| PAL delay line: colour lost, phase error | 5%, 0.05 rad | 15%, 0.17 rad |

### Signals

| | PAL | NTSC |
|---|---|---|
| Colour subcarrier | 4.43361875 MHz | 3.579545 MHz |
| Active line | 52 µs | 52.6 µs |
| Field rate | 50 Hz | 59.94 Hz (broadcast timing; consoles differed) |
| Encoder colour bandwidth | U and V 1.3 MHz | I 1.3 MHz, Q 0.4 MHz |
| Set's colour filter | 1.3 MHz | 0.6 MHz |
| Luma bandwidth, and on aerial | 5 MHz, 4.2 MHz | 4.2 MHz, 3.5 MHz |

Over an aerial the signal also has noise of 0.02 of peak white, a 7% ghost 0.5 µs late and a sound carrier beat of 0.012.

**Commodore 64 (PAL, VIC-II 6569):** colour crystal 17.734475 MHz, 63 CPU cycles a line, 312 lines, progressive, 50.12 frames a second, 410 signal pixels across the active line. Source: Christian Bauer, [The MOS 6567/6569 video controller](https://www.cebix.net/VIC-Article.txt). The NTSC machine is not modelled.

### Colour bleed

The set's colour circuits, modelled as analogue filters and applied to colour only; their combined response is worked out in [`chroma.h`](../src/core/chroma.h). *Off* is an ideal decoder.

| Setting | Band-pass, either side of the subcarrier | Low-pass | Low-pass Q | Colour behind brightness |
|---|---|---|---|---|
| Typical | 1.0 MHz | 1.3 MHz | 0.7 | 0.25 µs |
| Heavy | 0.6 MHz | 0.8 MHz | 0.9 | 0.60 µs |

### Room and rolling scan

The room's light, relative to the tube's white, is 0.01 when dim and 0.25 when lit. The rolling scan is emulated, not simulated: a bright front sweeps down once every two seconds, taking at most 35% of the light, well below the flash rate that can trouble people with photosensitive epilepsy.

