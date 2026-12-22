# Changelog

CRT-me was built with Claude, Anthropic's AI: code, design, testing, documents and its own artwork.

## 0.3.0 (22 December 2026)

- The damper wire's shadow on aperture grille sets is much fainter; it looked like a black line. Its strength is assumed.
- Phosphor trails are weaker still: 0.8%, 0.3% and 0.2% of red, green and blue carry into the next field, and the long faint tail starts about five times lower.
- The corner buttons are in the single window too. Dragging the source button from it switches to separate frames; with separate frames, a click on it goes back to showing what is behind the window.
- Full screen: a selected output darkens the rest of the screen, which fades to black once the cursor and frames have gone. A smaller output no longer darkens anything, and nor does a minimised one.
- The settings file has `backgroundDimPercent` (75) and `fullscreenDimPercent` (100) for those two levels.
- *Reset settings to default* in the tray menu, after asking.
- The About card credits the author.
- Removed the `Ctrl+Alt+S` screenshot shortcut; use the tray menu or the camera button.

## 0.2.0 (22 December 2026)

- Phosphor trails are much weaker by default: 5%, 2% and 1.2% of red, green and blue carry into the next field, down from 45%, 30% and 22%.
- Closing the program switches the set off first.
- Close, help, source and screenshot buttons at the output's top right (separate frames), shown with the yellow frame. Drag the source button onto a window or video to use it.
- Phosphor and tube effects, each with a switch: phosphor saturation, electron scatter, mask doming and a long faint tail (on by default); phosphor grain and sped-up burn-in (emulated, off). Their strengths are assumed.
- Double-click the output to fill the screen, and again to put it back.
- The mouse cursor hides after two seconds without moving, over a selected output and the darkened screen around it.
- About in the tray menu: the version, and the shortcuts shown on the tube itself.
- The black around the picture fades out onto the desktop, following the curve of the tube (emulated, on by default).
- The yellow output frame and its buttons fade in when the mouse moves over the output, and fade away after, including while the output is selected.
- Pixel-exact mask option (emulated): the mask repeats in whole screen pixels, so every triad looks alike.
- Fixed: position and settings were silently not saved while another program had the settings file open.
- TV units: JSON profiles in a `units` folder, picked from the tray and reloaded when saved. Aperture grille and dot masks, and cylindrical and flat glass.
- Less delay: about 17 ms behind a 60 Hz screen, down from about 25. The overlay now draws 60 times a second rather than 50.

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
