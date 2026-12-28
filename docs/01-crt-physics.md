# How a CRT makes a picture

Reference for the simulation. Figures are typical values from general engineering knowledge, not measurements of a specific set. Treat them as starting points and replace them with measurements of the reference tube.

## 1. The chain

```
source -> encoding -> cable -> decoder -> video amp -> electron guns -> deflection
       -> mask -> phosphor -> faceplate glass -> room -> eye
```

Each stage distorts the picture in its own way, so each is a separate module in the model.

The diagram shows where each part sits in a set, then follows the signal through CRT-me's shaders, with what each one simulates or emulates.

![A side-on cutaway of a CRT, then a timeline of CRT-me's shader stages from source to eye, each with a drawing and its effects](images/pipeline.svg)

## 2. Signal

| Connection | What is lost | Visible result |
|---|---|---|
| RGB / VGA | Little; finite bandwidth | Slight horizontal softness, ringing on hard edges |
| Component (YPbPr) | Chroma bandwidth | Mild colour softness |
| S-Video | Chroma modulated on a subcarrier | Colour smear |
| Composite | Luma and chroma share one wire | Dot crawl, rainbowing, colour bleed, softness |
| RF | Composite on a radio carrier | Noise, ghosting, herringbone interference |

- **NTSC:** 525 lines, about 59.94 fields/s, line rate 15.734 kHz, subcarrier 3.579545 MHz, broadcast luma about 4.2 MHz. I and Q chroma are about 1.3 and 0.4 MHz; many sets decode both much narrower than I.
- **PAL:** 625 lines, 50 fields/s, line rate 15.625 kHz, subcarrier 4.43361875 MHz. V phase alternates each line, which trades hue errors for saturation loss and reduced vertical colour resolution.
- **VGA 640x480:** 31.469 kHz, 25.175 MHz pixel clock, progressive.
- **240p:** consoles send fields without the half-line offset, so every field lands on the same lines and dark gaps appear between them. **480i** offsets alternate fields, giving interline flicker on fine horizontal detail.

Composite artefacts should come from actually encoding to a sampled waveform and decoding it (comb, notch or low-pass filter), not from painted-on effects.

## 3. Electron guns

A heated cathode emits electrons. Grid G1 controls beam current, G2 accelerates, a focus electrode shapes the beam, and the anode (about 20 to 32 kV in colour tubes) gives the final energy. There are three guns, one per colour.

- **Transfer curve:** light output follows drive voltage as roughly V^2.2 to V^2.5 (BT.1886 uses 2.4). This is a property of the gun.
- **Brightness** moves the black level. **Contrast** scales the drive.
- **Spot shape:** roughly Gaussian. Bright beams are wider (space-charge repulsion and a larger emitting area), so bright scanlines fatten and dark ones are thin.
- **Video amplifier:** finite bandwidth and slew rate soften and overshoot edges, horizontally only. "Velocity modulation" and sharpness circuits add more overshoot.

## 4. Deflection and power

Magnetic coils in the yoke sweep the beam left to right, top to bottom, then blank and retrace.

- **Geometry errors:** pincushion, barrel, trapezoid, tilt, non-linearity.
- **Convergence errors:** the three beams miss each other, worst in corners, giving colour fringes.
- **Deflection defocus:** the spot becomes elliptical and larger away from the centre.
- **Overscan:** consumer TVs hide several percent of each edge.
- **High-voltage sag:** bright content lowers anode voltage, so the picture swells ("breathing") and defocuses.
- **Automatic brightness limiter (ABL):** dims the whole picture when average current is high.
- **Line pulling:** a very bright line can bend the lines after it.
- **Interference:** hum bars, sync jitter, the Earth's field or a magnet bending beams (purity errors), degauss wobble.

## 5. Mask

A thin metal sheet just behind the screen. Each gun approaches at a slightly different angle, so it can only hit its own colour.

| Type | Pattern | Found in |
|---|---|---|
| Delta shadow mask | Triangles of round dots | PC monitors, early TVs |
| Slot mask | Vertical slots, staggered like brickwork | Most consumer TVs, arcade monitors |
| Aperture grille | Continuous vertical wires, plus 1 or 2 thin horizontal damper wires | Sony Trinitron, Mitsubishi Diamondtron |

Pitch is roughly 0.22 to 0.3 mm on PC monitors and 0.5 to 1 mm on consumer TVs. The mask stops most of the beam (on the order of 75 to 85%), heats up and can bulge ("doming"), shifting colours. The mask is fixed to the glass and is unrelated to the signal's pixels.

## 6. Phosphor

Electrons pass through a thin aluminium film (which reflects light forward) and excite phosphor stripes or dots, often separated by a black matrix.

- **Colour TV set "P22":** blue is usually ZnS:Ag, green ZnS:Cu (co-doped), red a europium-doped rare-earth compound.
- **Decay:** blue and green fall off within tens of microseconds, with a faint long tail. Red lasts longer, on the order of a millisecond. So almost all light from a spot is emitted well within one frame. Persistence of vision builds the picture, and red can trail slightly.
- **Primaries (CIE xy):**

| Standard | Red | Green | Blue |
|---|---|---|---|
| SMPTE C | .630 .340 | .310 .595 | .155 .070 |
| EBU | .640 .330 | .290 .600 | .150 .060 |

- **White point:** D65 in Western broadcast; about 9300 K (bluish) on Japanese and many consumer sets. A set gets its white by how hard it drives each of the three guns.
- **Saturation:** output stops rising linearly at high current density.
- **Burn-in and wear:** uneven ageing leaves ghost images.

## 7. Faceplate glass

About 1 to 2 cm thick, refractive index about 1.5 to 1.57, often tinted to improve contrast. Spherical, cylindrical (Trinitron) or flat on the outside.

- **Parallax and refraction:** the image sits behind the front surface and shifts with viewing angle.
- **Halation:** phosphor light hitting the front surface beyond the critical angle (asin(1/n), about 41 degrees at n = 1.53) reflects totally back to the phosphor layer and scatters again. For a flat slab of thickness t it first returns at radius 2t·tan(41°), about 1.7t. This gives a wide, soft glow around bright areas. Tinted glass suppresses it, because reflected light crosses the glass several times.
- **Scatter inside the tube:** backscattered electrons land elsewhere, on all three phosphors alike, and lift the black level.
- **Front reflections:** the room reflects off the glass (about 4% uncoated), and ambient light also reflects diffusely off the phosphor, so an "off" screen looks grey, not black.

## 8. Transient behaviour

Warm-up fade-in and focus drift, the collapse to a line and dot at power-off, static, degauss on power-on. Audible line-rate whine is optional.

## 9. The model in one expression

For colour c, at position p on the phosphor:

```
E_c(p, t) = M_c(p) * ∫ I_c(τ) * G(p - beam(τ); σ(I_c, p)) * D_c(t - τ) dτ
screen    = glassPSF ⊛ E  +  reflections
pixel     = ∫ screen over the area of one display pixel, through the curved glass
```

`I` beam current (after signal and gamma), `G` spot shape, `M` mask transmission, `D` phosphor decay. Horizontally this is a convolution along the scanline, vertically a sum of nearby scanline Gaussians, then the mask, then the glass.

## 10. What a flat panel cannot reproduce

- **Fine pitch.** One mask triad needs several display pixels. In a 1920x1440 picture, a 0.6 mm pitch on a 14" tube (about 470 triads across) gets about 4 pixels per triad. A 0.25 mm pitch (about 1100) gets under 2 and cannot be shown. The correct fallback is to average over the pixel, so the mask fades out instead of producing moiré.
- **Subpixel layout.** Display pixels have their own RGB stripes (or an OLED layout), which interact with the simulated mask.
- **Brightness.** Mask plus scanline gaps remove most of the light. HDR output recovers much of it. SDR must trade brightness against mask strength.
- **Motion.** A real CRT flashes each spot briefly. A sample-and-hold panel needs 120 Hz or more (240 Hz is much better) for a rolling-scan approximation, at the cost of brightness. At 60 Hz it is not possible.

## 11. Data worth collecting from a real tube

Macro photos of the mask; fixed-exposure photos of test patterns (white dot, lines at several levels, grid, colour bars); high-frame-rate video of the scan; the tube and set model; any colorimeter readings.
