# Changelog

CRT-me was built with Claude, Anthropic's AI: code, design, testing, documents and its own artwork. [How AI was used](README.md#disclaimer-made-with-ai).

## Unreleased

- In full screen the mouse no longer reaches what is behind the picture, as it already did not on the black around it. Lock (`Ctrl+Alt+L`) lets it through.
- Overscan is now on by default: each TV unit hides as much of the picture's edges as its set did. A saved settings file keeps its own choice.
- *Glow around a full screen (emulated)*, on by default: when the picture fills the screen, its light spills onto the black around it. It costs very little (about 0.02 ms of GPU time a frame on a Radeon RX 6700 XT, rendered offline).
- A new input, VGA, which the IBM 8513 now takes in place of RGB, and *Default* offers beside its others. It is RGB from a VGA card: on *Native*, a source of up to 240 lines has each line drawn twice, so low-resolution games no longer show wide gaps between lines. Unit files can list `vga` under `inputs`.
- Choosing a TV unit keeps the input and signal in use where it has them, and otherwise takes the first it lists. The `input` and `signal` settings of unit files are gone (old files still read), so choosing *Default* or the PVM no longer switches the input or signal by itself.
- A little less work for the graphics card in drawing the face: up to 3% less GPU time a frame on a Radeon RX 6700 XT, with the same picture.
- *Performance mode*, on by default, under the tray's new *Quality / Performance*: about 9% to 22% less GPU time a frame on a Radeon RX 6700 XT, from optimisations and closely fitted curves that give up some accuracy for a loss of quality you should not notice at normal viewing size. Turn it off for the full Gaussian beam. *High quality target* has moved there too.
- With *Separate source and output*, opening a set of sliders no longer leaves the output behind other windows: it stays up while they are open, and after they are closed from their own button.

## 0.8.3 (29 December 2026)

- Less work for the graphics card: the source is averaged with fewer reads and its sRGB decoding left to the card, and the halation and bloom blurs take their samples two by two. The picture differs very slightly.
- The halation blur's arithmetic is in half precision where the card supports it.
- *High quality target* now covers the halation images too: without it they are packed into 32 bits a pixel where the card allows.
- The magnifying glass is twice as wide, 4 cm in radius, and shows the picture six times as large rather than three.
- On the *Default* unit with *Native*, the beam spot no longer shrinks without limit as the source gets finer: it stays at least 0.15 of the slot pitch tall (assumed). Fine lines now run together instead of beating with the slot mask in repeating bands.

## 0.8.2 (29 December 2026)

- Effects now happen where a set would do them. White balance is how hard each gun is driven, so on 9300 K sets red and green run lower and stray light takes a slightly different colour; D65 sets look as before.
- The set's lettering and input blanking are added after the cable, the limiter, mains hum and warm-up act on the beam, and the rolling scan and degaussing patches come before halation.
- With *Curved faceplate* off, the glass's reflection strength now follows the flat face too.
- The picture is always tone mapped: *Off: the tube's own light* is gone from the menu, leaving the exposure slider, and a saved setting of off returns to the default.
- `--render` no longer has `--tonemap`; Reinhard's curve went with it. An `.exr` still holds the light as it is.
- The Roadstar CTV-1020's picture has rounded corners and slightly bowed edges, fitted to a photograph of the set.
- The picture is drawn to sRGB targets. The soft edges of the buttons and the magnifying glass's rim look a little bolder.
- Doming is worked out on a grid that follows the screen's shape.
- Halation uses a little less graphics card memory and bandwidth, with no visible difference expected.

## 0.8.1 (28 December 2026)

- *High quality target* is now under its own *Rendering quality* heading in the menu.
- CRT-me always has a taskbar button, so it can be closed from there, for instance from another screen. Before, it had one only with separate frames.
- Less graphics card work every frame: the mask and grain are worked out once and kept, not drawn afresh. It takes about 40 MB more video memory at 3440 x 1440.
- The picture is drawn no more often than the screen refreshes. Before, it could be drawn twice as often, to no effect.
- The *Default* TV unit no longer shows broad vertical moire bands: its mask pitch is rounded to a whole number of screen pixels (`mask.wholePixels`).
- The on-screen lettering is no longer stretched when the picture is wider than 4:3, as with the *Default* unit on a wide monitor.
- Screenshots include the benchmark panel while it is showing. Before, they left it out.
- Each TV unit has its own white point (`phosphor.whitePoint`), and *White point* in the menu gains *Set's own*, now the default. The Sony PVM-14M4U is D65, as it left the factory; the others stay at 9300 K. A saved choice of D65 is kept.
- The Commodore 1702's overscan is now 0% across and 2% down, measured from a photograph, instead of an assumed 5%.
- Colour and tint sliders (the set's own controls; not on RGB), and `--colour` and `--tint` for offline renders.
- Offline renders now come out as the app's screenshots do: the same signal width, pixel detection and four-field capture.
- A contrast slider, with the red, green and blue drive.
- Unit files can round the corners of the picture, as a bezel does (`screen.cornerRadiusMm`) and bow its edges (`screen.edgeBowMm`); the Commodore 1702 does both.
- The picture wobbles with any drag, in step with its speed. Before, slow movements left it still.
- Wear takes a harder shake: wider swings, and more of them. At 100% the screen says *Shake to reset*.
- No move handle or resize handles in full screen, and no resize handles while *True size* is on: turn it off to size the window by hand.
- Full screen fades the rest of the screen to black over a second, starting at once, and keeps it so until you leave, and clicks on the black go no further. Before, it waited for the mouse to rest and lifted when it moved.
- A new unit, the IBM 8513 VGA monitor, a real set with a dot mask.
- Fewer units are supplied, those better known: *Default*, the Sony KV-13M51 and PVM-14M4U, the Commodore 1702, the IBM 8513 and the Roadstar CTV-1020. A saved set that is no longer there gives *Default*.
- The scanline, face and bloom images are now packed into half the video memory, at some cost to fine detail. *Effects*, *High quality target (large VRAM cost)* keeps them as they were; `--high-quality` does the same for `--render`.
- The benchmark shows how much video memory the program is using, below the latency.
- The room's panorama is put on the graphics card only once the room is lit, and takes half the memory it did.

## 0.8.0 (27 December 2026)

- The CRT picture is now drawn with Vulkan rather than Direct3D 11, so the graphics card and its driver must support Vulkan 1.3. Direct3D is still used to capture the screen and show the result.
- A unit file holding an absurdly large number is now reported as an error, where it closed the program. A settings file saved with a byte order mark is now read, where it was replaced with the defaults. A unit file must now be saved as UTF-8.
- `--render` can average several fields (`--fields N`), or write each to its own file (`--separate`). An interlaced render, an average of two, now leaves trails out, as a screenshot does.
- The benchmark now charts what each stage of the picture costs the graphics card, the dearest first, and above that what the program's own work on a frame costs the processor, at the bottom left of the window. The frame rate and latency moved off the picture to above them.
- With no room light, the default, the glass's reflection of the room is no longer worked out, which saves a little of the graphics card's time with no change to the picture.
- Drawing the scanlines takes much less of the graphics card's time where the source is large and sharp, with no visible change.
- The KV-13M51 has a beam spot of its own, 0.23 to 0.35 lines, fitted to the scanlines in photographs of its sibling.
- Overscan is now a percentage that each TV unit sets for itself, across and down (5 where a unit gives none). The KV-13M51 has 2 and 5, from photographs; the other sets have an assumed 5, and the CPD-G420 and the Default unit 0.
- Each original row of the source, enlarged or not, now gets a scanline of its own, with black above and below, as a console draws it, instead of being rescaled to fill every line. It applies where the rows number between two thirds of the lines and all of them, and not to interlaced signals.
- Red, green and blue drive sliders, 50 to 150%, under *Effects*, as in a set's service or colour temperature controls.
- *Brightness (emulated)* now has an exposure slider, from -16 to +16 stops, in place of the exposures 2, 4 and 8, with a button back to the default.
- A screenshot now blends four fields, as a camera would, rather than holding one, so composite colours match what the eye sees.
- The tray's *Detect pixel size* is now called *Auto-detect source scaling*.
- With PAL or NTSC the signal is now as wide as the source however wide that is: it was held to 1280.
- The default beam spot is 0.7 times as tall (0.14 to 0.21 of a line, from 0.2 to 0.3), so scanline gaps show more. Units that give their own spot height keep it. The figure is still assumed.

## 0.7.0 (25 December 2026)

- *Native* now takes the input at its own size, however large: it is no longer held to 1920 x 1200.
- *True size* is now on by default, for units with a size of their own. Saved settings keep their own choice.
- A new unit, the Roadstar CTV-1020 10-inch PAL portable; most of its figures are assumed.
- The built-in set is merged into *Generic 14-inch slot mask*, with its rounded slots.
- Removed the tray's *pixels across* choices: with PAL or NTSC the signal is now as wide as the source (the C64 stays at 410).
- *Detect pixel size* is now under *Signal* in the tray menu, on by default. It looks whenever the frame is moved or resized, not only on a Shift-snap, and at picture files too.
- Units can give their white brightness, `phosphor.whiteNits` (100, assumed, if not given), and the tone map goes by it; `--render`'s `--nits` reports the figures.
- A picture file now fills the set as the live source does, rather than being letterboxed.
- Interlaced signals: *Signal* in the tray menu offers 480 lines on NTSC and 576 on PAL, drawn as two fields half a line apart. Progressive stays the default. The *Source* lettering says which, as in 320 x 480i.
- Pointing at the TV unit button letters the unit alone, without the signal.
- A picture file can be shown in place of the screen: drag it onto the output, or use *Open image...* in the tray menu.
- New TV unit, the Sony KV-1395: a 13-inch Trinitron of the mid-1980s, its figures mostly taken from a related model or assumed.
- The C64 test card is now saved at its own 410 x 288, not four times that.
- Lettering on the picture now shows with the CRT effect off too.
- Screenshot names now give the TV unit, input and signal, then the date and time.
- Pointing at the source button letters the signal's size along the bottom of the picture, and the input size it was rescaled from if that differs, and the tray's size choices are greyed with *Native*, which takes the source's.
- The About card lists the three shortcuts together.
- The Commodore 1084S is sharper over RGB, enough to show the 640 columns its manual claims.
- With the *Native* signal the electron beam now keeps its size on the screen, as with the other signals, and no longer shrinks with the source's resolution. High-resolution sources look much softer on a real set; the *Default* unit, imagined as built for the source, keeps its sharpness.
- The *Default* unit's screen is now as large as its window on your monitor, not a fixed 24-inch one, so it is always at true size.
- New TV unit, the Sony CPD-G420 PC monitor, and a page listing every unit's figures and where they come from.
- New TV unit, the Brandt 55170 RH: a 21-inch set whose sideways sharpness is fitted to photographs of a test grid on it.
- Removed the *Pixel-exact mask (emulated)* option and `--exact-mask`. The mask is always drawn at the set's own pitch, on the glass.
- The picture is now brightened with a tone map (Khronos PBR Neutral, exposure 8) by default, which keeps the gaps of the mask dark. *Effects*, *Brightness (emulated)* also offers exposures 2 and 4, and off.
- Brightness boost is gone, the tone map having taken its place, and with it `--render`'s `--boost` and `--no-boost`. `--tonemap off` renders the tube's own light.
- *Bloom (emulated)* spreads light around bright spots ahead of the tone map, so that colours keep their strength.
- A screenshot taken while the magnifying glass is on the picture, as with `Ctrl+Alt+P`, now includes it.
- OBS's *Game Capture* can now pick the single overlay window, not only a separate output.
- Now under the GNU General Public License, version 3 only. Versions 0.1.0 to 0.6.0 stay under the MIT licence.
- `Ctrl+Alt+P` saves a screenshot from any program. The key is `screenshotHotkey` in the settings file.
- `--render` writes a reference render to an OpenEXR (`.exr`) file: linear light as floats, unclipped.
- Experimental: `--render --tonemap W` brightens with a tone curve (Reinhard's, or `neutral` for Khronos PBR Neutral).
- The tray menu calls the *Room* setting *Glare*.
- A bug button beside the magnifying glass shows or hides the frame rate and latency. The window can now be no narrower than 480 pixels.
- A magnifying glass button beside the screenshot folder: a lens follows the pointer and shows the CRT picture three times as large.
- The orange move and resize outline fades in and out as the frame and buttons do.
- Full screen, the frame and buttons now fade when the pointer is left near the edge.
- The input button is drawn as an S-Video socket.
- The full screen button is lit while the picture fills the screen, as *1:1* is while on.
- A much sharper TV unit, the Sony PVM-14M4U broadcast monitor, which switches to RGB.
- A *1:1* button beside full screen turns *True size* on and off, and is lit a brighter yellow while on and grey when there is no true size.
- Right-clicking the TV unit, input or signal button steps back through the choices.
- The tray menu is tidied: *TV unit*, *Signal* and *Input* have their own menus, *Effects* is split into *Simulated* and *Emulated* and takes in the old *TV set and room* options, and *Screenshots* and *Debug* sit above *Exit*. *Show overlay* and *TV power* are gone, and *About CRT-me* is now *About*. A new *Documentation* item opens the project page in your browser.
- *Phosphor grain* (emulated) has finer blotches within each dash. It now comes in *Off*, *Low*, *Medium* and *High*, and *Medium* is the default, also where it was off before.
- Slot masks can have rounded ends (`slotRound`), and all the supplied ones now do. Magnified, the edges of every mask are sharper.
- Two more TV units, Philips 17PT1565 and 21PT4457, with mask shapes taken from close-up photographs.
- Pointing at the TV unit, input or signal button letters the choice in use on the picture, as pressing it does.
- *Frame and snapping*, then *True size* draws the output as large on your monitor as the set's picture was in life, going by the size the monitor reports. A set bigger than the screen is shrunk to fit, and the menu says by how much. Sizing the window by hand turns it off. Full screen keeps the true size, centred, with black around it.

## 0.6.0 (23 December 2026)

- Five more TV units, all NTSC: Sony KV-13M51, KV-14AF1, KV-20FS100 and KV-27S42, and Sanyo DS13320. Some of their figures are assumed; each file says which.
- A typical or worn set now decodes colour slightly off phase: a tint on NTSC, and on PAL, with an imperfect delay line, faint Hanover bars. Both happen in the decoder; the sizes are assumed. S-Video, composite and aerial only.
- On S-Video, composite and aerial input, equal source pixels now last equal times in the signal, which removes some false colour that came from uneven widths.
- On composite and aerial input, colour is now trapped out of brightness by a notch filter, as a set does it, in place of subtracting the decoded colour. Its sharpness is assumed.
- Colour bleed now comes from a model of a set's colour filters in the decoder, in place of a separate blur and shift. The filter figures are assumed.
- Static is now worked out from tuner noise through the IF filter and detector, with a finer grain that no longer depends on the source. It appears on the aerial input and when changing TV unit; changing to another input or signal blanks the picture instead.
- *Debug > Test card* in the tray menu puts a card through the set in place of the source: SMPTE bars on NTSC, otherwise a PAL card of CRT-me's own.
- The benchmark figures moved into the same *Debug* menu.
- Switching off is now worked out from the set's voltages and currents: the raster gathers into a spot that swells, splits into colours and closes to a dot. The constants are chosen to match a video of one set.
- Nothing is captured while the overlay is hidden or minimised.
- Locked, the pointer now disappears once it has rested on the picture for two seconds, and returns when moved.
- Locking, or unlocking, in full screen now leaves the black surround as it was.

## 0.5.0 (22 December 2026)

- The green source frame is drawn as the yellow one is: a thin outline with heavier corners and edge marks.
- A selected separate output now comes to the front, whatever its size, without taking the keyboard.
- *Realistic warm-up* and *Realistic shut-down* in the tray menu (both on by default, remembered); off, the picture appears or goes at once.
- The background now fades only in full screen (not merely as tall or wide as the screen), and only on the monitor CRT-me is on.
- Warm-up is now simulated from the cathode heating: dark, then the picture comes up over several seconds, sooner if the set was only just switched off. The figures are assumed.
- Dragging or shaking the output, and going to or from full screen, throws the picture off for a moment; it ripples back into place (emulated).
- At start, the TV unit, signal and input in use are shown on the picture for a few seconds.
- A full screen button beside close, which turns into the way back.
- *Benchmark: show FPS and latency* in the tray menu letters both at the bottom right of the picture.
- The lock shortcut is now `Ctrl+Alt+L`: `Ctrl+Alt+S` clashed with Lossless Scaling. A saved `Ctrl+Alt+S` from before moves to the new one.

## 0.4.0 (22 December 2026)

**Buttons**

- Along the top of the picture, coming with the mouse: screenshot and its folder (new) on the left; on the right the TV unit, then source, input and signal, then help and close.
- New buttons step through the TV units, the set's inputs and its signal standards. Each message says which choice of how many, such as 2/4.
- Each button is named when the pointer is on it.

**Sets and signals**

- A made-up flat set called *Default* (`units/default.json`) takes the source's shape, so nothing is stretched or barred. It is used on a first run and after a reset. With no separate source, a double-click then filters the whole monitor.
- A *Native* signal choice: the source's own resolution, up to 1920 x 1200, with NTSC timing. It is not a broadcast standard. Picking *Default* chooses it, and RGB.
- A unit can list the signals it takes (`signals`) and whether a source of another shape is kept or stretched (`screen.source`). The two Sony units take NTSC only.
- A locked window otherwise takes the shape of the set in use.

**Using it**

- Lock: `Ctrl+Alt+S` (or the tray menu) leaves the mouse entirely to what you are using, for games played with it. The hotkey is `lockHotkey` in the settings file.
- Changing the input or signal brings a moment of static, like changing channel (emulated).
- Shaking the window hard wears the set (emulated), a fifth at a time, with the level shown on screen. A shake at 100% brings it back to 0%, as does the tray. Closing the program clears it.
- The fades and the switch-off are 1.5 times faster.

**Project**

- Released under the MIT licence.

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
