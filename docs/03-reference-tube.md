# Reference tube: consumer slot-mask TV

Chosen as the first model. These are **assumed starting values** for a generic 14" set, to be replaced by measurements if a real one is available.

| Parameter | Starting value |
|---|---|
| Visible picture | about 270 x 203 mm, 4:3 |
| Mask | slot mask, horizontal triad pitch 0.6 mm (about 450 triads across) |
| Slot vertical pitch | about 0.7 mm, staggered half a period between columns |
| Faceplate | spherical, outer radius about 600 mm, 11 mm thick, n = 1.53, tinted (60% transmission) |
| Phosphors | SMPTE C primaries, P22-like decay (decay not yet simulated) |
| Mask open area | stripes 70% of their third, slots 85% of their period |
| Spot, vertical (Gaussian sigma) | 0.20 scanline when dark, 0.30 at full drive |
| Spot and video amplifier, horizontal | sigma 0.35 and 0.30 of a 320-wide signal pixel |
| Phosphor screen reflectance | 0.35 (sets halation strength and how grey an unlit screen looks) |
| Viewing distance | 700 mm, head on |
| Room (dim / lit, relative to tube white) | ambient 0.03 / 0.25, window 0.6 / 4 |
| White point | 9300 K, with D65 as an option |
| Signal | PAL progressive: 288 lines, 50 fields/s (240 lines selectable); NTSC and interlace later |
| PAL | subcarrier 4.43361875 MHz, 52 us active line, delay-line decoder, chroma 1.3 MHz, luma 5 MHz |
| Colour separation | second-order notch at the subcarrier, Q 1.5 (assumed; no comb filter) |
| Aerial input (approximation) | noise 0.02, ghost 7% at 0.5 us, sound beat 0.012, luma 4.2 MHz |
| Overscan | 5% per edge, off by default so the whole source stays visible |

At 1920x1440 this gives about 4.3 display pixels per mask triad and 6 per scanline.

## Faults by condition

All assumed. A faultless set has none of them.

| Fault | Typical | Worn |
|---|---|---|
| Red to blue convergence error at the corners | 0.5 mm | 1.2 mm |
| Extra spot size at the corners | 35% | 80% |
| Picture growth, black to full white | 1.5% | 3.5% |
| Brightness limiter, dimming at full white | 20% | 31% |
| Pincushion | 0.5% | 1.4% |
| Tilt | none | 0.008 rad |
| Mains hum ripple | none | 3.5% |
| Line jitter | none | 0.35 signal pixel |

## NTSC

| Parameter | Value |
|---|---|
| Colour subcarrier | 3.579545 MHz, 227.5 cycles per line |
| Active line | 52.6 µs, 754 samples |
| Field rate | 59.94 Hz, four-field colour sequence (broadcast timing; consoles differed) |
| Encoder colour bandwidth | I 1.3 MHz, Q 0.4 MHz |
| Set's colour filter | 0.6 MHz, the same on both axes (assumed, typical of consumer sets) |
| Luma bandwidth | 4.2 MHz, 3.5 MHz on aerial (assumed) |
| Sound carrier | 4.5 MHz |

NTSC has no alternating phase or delay line, so a ghost on an aerial signal shifts hues. No tint control is modelled yet.

## Commodore 64 (PAL, VIC-II 6569)

| Parameter | Value |
|---|---|
| Colour crystal | 17.734475 MHz (4 x subcarrier, 18 x CPU clock) |
| CPU clock | 985.248 kHz |
| Line | 63 CPU cycles, 504 pixels, 283.5 subcarrier cycles |
| Frame | 312 lines, progressive, 88,452 subcarrier cycles |
| Frame rate | 50.12 Hz |
| Signal width used | 410 pixels across the 52 µs active line |

Source: Christian Bauer, [The MOS 6567/6569 video controller](https://www.cebix.net/VIC-Article.txt). The NTSC machine is not modelled.

## Colour bleed

The set's colour circuits, modelled as analogue filters in the decoder and applied to colour only: a tuned band-pass ahead of the demodulator, a second-order low-pass behind it, and a brightness delay line that does not quite make up for their delay. Their combined response is worked out in `src/core/chroma.h`. All values are assumed.

| Setting | Band-pass, either side of the subcarrier (-3 dB) | Low-pass | Low-pass Q | Colour behind brightness |
|---|---|---|---|---|
| Typical | 1.0 MHz | 1.3 MHz | 0.7 | 0.25 µs |
| Heavy | 0.6 MHz | 0.8 MHz | 0.9 | 0.60 µs |

Off is an ideal decoder: a sharp filter with no delay.

## Rolling scan (emulated, not simulated)

A visual effect, not a model of the beam. A real scan crosses the screen once a field, which a 60 Hz display cannot show. Here a bright front sweeps down the picture once every two seconds with a fade behind it, taking at most 35% of the light (linear). It does not sharpen motion. The sweep is far below the 3 flashes a second that can trouble people with photosensitive epilepsy.
