# Changelog

CRT-me was built with Claude, Anthropic's AI: code, design, testing, documents and its own artwork.

## 0.1.0 (22 December 2026)

First release. Windows 10 (2004 or later) and Windows 11.

### Picture

- A consumer slot-mask TV: electron beam and scanlines, curved glass with refraction, halation and room reflections.
- PAL, NTSC and Commodore 64 PAL timing, over RGB, S-Video, composite or aerial.
- Set condition (faultless, typical, worn), overscan, degauss and power on / off.
- Colour bleed and phosphor trails (on by default), and an optional rolling scan. The bleed strengths are assumed values; the rolling scan and trails are emulated, not simulated.
- Brightness boost (emulated, on by default) brings the picture close to the source's brightness.
- A photographed room is reflected in the dim and lit room settings.

### Using it

- A movable, resizable overlay, or a separate green source frame and yellow output.
- Shift while dragging snaps a frame to a window, or to a video inside it.
- A selected output darkens the rest of the screen and hides the frames. The keyboard stays with your program, or goes to the one the green frame is snapped to.
- Screenshots as PNG or JPG, saved beside the program.
- Settings and window positions are remembered.

### For development

- Regression test over emulator screenshots (`tools/regress.py`).
- Benchmark of delay, CPU, memory and GPU time (`crt-me --bench`); first figures in `docs/04-performance.md`.

### Known limits

- Not compared with a real CRT: the figures for the reference set are assumed.
- No interlace or HDR.
- About 20 ms behind the screen on a 60 Hz display, and not yet tuned.
- With a single frame, dragging the overlay takes the focus until you let go.
