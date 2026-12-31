# Using and building CRT-me

## Build and run (Windows)

Needs Visual Studio 2026 with C++, CMake and the Vulkan SDK. Running it needs a graphics card and driver with Vulkan 1.3.

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
```

```powershell
cmake --build build --config Release
```

```powershell
.\build\Release\crt-me.exe
```

At start the picture names the TV unit, signal and input in use. It starts as a 4:3 window in the middle of the primary monitor; *Lock picture shape* in the tray keeps it the shape of the TV unit in use, or the source's for the *Default* one, whose single window can be any shape. Its controls show for a few seconds at start, and again whenever the cursor comes near an edge.

A first run uses the *Default* TV unit, with RGB input and the *Native* signal: the source's own resolution. For the look of a real set, pick another unit, signal or input, with the buttons or the tray icon. Pointing at the source button letters the signal's size along the bottom of the picture, and the input size it was rescaled from if that differs; with *Native* the tray's line choices are greyed. PAL reduces the source to 288 lines and NTSC to 240, so ordinary text is hard to read: that is what the tube would receive. Composite input adds colour smear and crawling dots. VGA, which the IBM 8513 takes, is RGB from a VGA card: on *Native*, a source of up to 240 lines has each line drawn twice, as the card sends it, so the gaps between lines are narrow.

## The buttons

Move the pointer over the picture to show them, and rest it on one to see its name.

| Where | Button | What it does |
|---|---|---|
| Top left | Screenshot (camera) | Saves the picture beside `crt-me.exe`, as PNG or JPG |
| Top left | Screenshot folder | Opens where they are saved |
| Top left | Magnifying glass | On or off: a lens 4 cm in radius follows the pointer and shows the picture six times as large, phosphors and lines drawn afresh. It hides over the buttons and while locked, and is lit while on |
| Top left | Benchmark (bug) | Shows or hides the frame rate, latency, and GPU and CPU cost; lit while on |
| Top right | TV unit (monitor) | The next set |
| Top right | Source (arrow into a box) | Drag it onto a window or video; a plain click drops the source |
| Top right | Signal (square wave) | The next signal standard the set takes |
| Top right | Input (S-Video socket) | The next input the set has |
| Top right | Help (**?**) | Version and shortcuts, shown on the tube |
| Top right | Full screen | Fills the screen, blacking out the rest of it; the same button then goes back |
| Top right | Close (power) | Switches the set off and quits |

![The magnifying glass over the test card's lettering](images/magnifier.jpg)

With PAL or NTSC, *Signal* in the tray menu also offers interlaced lines (576i, 480i): twice the lines, drawn as alternate fields, so thin horizontal edges flicker as on a real set.

Pointing at the TV unit, input or signal button also letters the choice in use at the bottom of the picture, as pressing it does.

## Separate source and output

Tray: *Frame and snapping*, then *Separate source (green) and output (yellow)*. Other windows can then cover the output. Click it to select it (when it fills the screen, everything around it is darkened), while the program you were using keeps the keyboard. Esc, a click outside both frames, or switching program ends the selection. If the green frame was Shift-snapped to an application, clicking the output, its taskbar button or the tray hands the keyboard to that application (this is not remembered after a restart). The green frame is half see-through, solid with the pointer at it, and hidden while the output is selected. The yellow frame and its buttons fade in when the pointer moves over the output (anywhere, while it is selected), stay while the pointer is at its edge (in full screen, only while it is moving), and otherwise fade away shortly after. Over a selected output, and the darkened screen around it, the mouse cursor hides once it has been still for two seconds.

- The **green frame** marks what is fed to the tube. Drag its border to move it and a corner to resize it. It snaps to whole multiples of the signal size (320x288, 640x576, ...). Clicks inside it pass through.
- The **yellow window** shows the result, and can be any size, anywhere.

Snapping gives a frame the exact size of its target. In a browser or app, holding `Shift` over a video or picture takes that element, not the whole window, where the program reports its contents to Windows accessibility. A target that is not 4:3 is stretched into the 4:3 picture.

With PAL or NTSC the signal is as wide as the source: nothing sets the width but the picture itself. *Auto-detect source scaling*, under *Signal* in the tray and on by default, finds enlarged pixels (an emulator at 2x, 3x and so on, without smoothing) and sends the picture at its original size. It looks whenever the frame has been moved or resized, and when a picture file is opened, and a notification says what it found on the screen. A plain picture, such as a loading screen, gives it nothing to measure, so what it found stands until the frame changes size. Smoothed or compressed pictures, and ones scaled by a fraction, cannot be measured this way and go in at the size they are; scale the source by a whole number, or not at all. Commodore 64 is always 410 across.

For pixel art, set the line count to match the game (usually 240), then line the green frame up with its picture at a whole-number scale.

| Action | How |
|---|---|
| Move | Drag the grip at the top centre. The picture wobbles as it moves, more the faster it goes, up to a limit (emulated) |
| Resize | Drag an edge or corner (the outer 12 px) |
| Show a picture file | Drag it onto the output from outside it, or *Open image...* in the tray menu. It goes through the set in place of the screen, as the signal it is given: it fills the set as the live source does, so add any letterboxing to the file itself. The *Default* unit keeps the picture's shape. `Esc`, *Back to the screen* or the source button returns |
| Save a screenshot | `Ctrl+Alt+P` (from any program; [`screenshotHotkey`](#settings) changes it), the tray menu or the camera button at the output's top left; the folder button beside it opens where they go; each name gives the TV unit, input, signal and time, as in `sony-kv-13tr28_composite_ntsc_20261224-153000-000.png`; each is four fields blended, as a camera with a slow shutter would record them; files go beside `crt-me.exe` (so in `build\Release`: copy out any you want to keep before deleting the build folder), as PNG or JPG |
| Fill the screen, and back | The full screen button, or double-click the output. The picture ripples as it settles (emulated). In the single window, double-click its top grip (not shown in full screen), or anywhere in move / resize mode |
| Close the program | The power button at the output's top right, shown when the pointer moves over it; *Exit* in the tray menu, or *Close window* on its taskbar button. The set switches off before the window goes; asking twice closes at once |
| Documentation | Tray: *Documentation* opens the project page in your browser |
| Version and shortcuts | Tray: *About*, or the **?** button at the output's top right; shown on the tube, `Esc` or a click closes it |
| Play with the mouse | `Ctrl+Alt+L` or *Lock* in the tray: no frames or buttons, and every click goes to what is beneath. The same again unlocks |
| Change the TV unit, input or signal | The buttons above (right-click steps backwards), or *TV unit*, *Signal* and *Input* in the tray menu. Switching to the aerial input, or changing signal on it or the TV unit, brings a moment of static; other changes blank the picture briefly |
| Show a test card | *Debug > Test card* in the tray menu: SMPTE bars on NTSC, otherwise a PAL card with bars, grey steps, a circle, a grid and gratings |
| Show FPS, latency and costs | The bug button, or *Debug > Benchmark* in the tray menu; see [Benchmark](#benchmark) |
| Wear the set | Drag the window and shake it hard, in wide swings. Each good shake adds 20% wear (emulated), shown on screen. At 100% the screen also reads *Shake to reset*, and another shake brings it back to 0%. It is not saved: closing the program clears it. *Wear from shaking* in the tray repairs it |
| Pick the source | Drag the source button (arrow into a box, top right) onto a window or video and let go; from the single window this switches to separate frames. A plain click drops the source: the window shows what is behind it again, and lets clicks through |
| Snap to a window | Hold `Shift` while moving either frame: over a title bar or border it takes the whole window, over the inside its content |
| Keep controls up and drag from anywhere | `Ctrl+Alt+C` or the tray icon; `Esc` to leave |
| CRT effect on/off, input, lines, source scaling detection, separate frames, unlock the picture shape, exit | Tray icon |
| PAL (50 Hz, 288 or 240 lines), NTSC (60 Hz, 240 lines), Commodore 64 PAL or Native | Tray icon |
| Contrast, colour, tint and colour drive: the set's own controls. Colour and tint not on RGB | Tray: *Contrast, colour, tint and drive…* |
| Colour bleed: off, typical (default), heavy. S-Video, composite and aerial only | Tray: *Effects* |
| Rolling scan (**emulated, not simulated**), off by default | Tray: *Effects* |
| Performance mode, on by default: optimisations and closely fitted curves that take less work from the graphics card, giving up some accuracy for a loss of quality you should not notice at normal viewing size | Tray: *Quality / Performance* |
| Sharper large images, for twice their video memory | Tray: *Quality / Performance*, *High quality target (large VRAM cost)* |
| Curved faceplate, halation, white point, glare (dark, dim or lit room) | Tray: *Effects* |
| Faultless / typical / worn set, overscan (on by default), degauss | Tray: *Effects* |
| Phosphor trails | Tray: *Effects* |

A **typical** set (the default) has slight convergence error and corner blur, swells a little and dims on bright pictures. Off RGB, its colour decoder is also slightly off phase: a tint on NTSC, faint Hanover bars on PAL. A **worn** one has more of all of these, plus tilt, hum and line jitter. When the program starts the set warms up as a cold tube does (simulated, with assumed figures): dark for about 4 s, a picture by 5 s and full brightness by 9 s. Switched back on soon after, it returns sooner. Untick *Realistic warm-up* or *Realistic shut-down* in the tray menu to have the picture appear, or go, at once. The set and *TV power* switches it off and on. *Phosphor trails* is emulated: real phosphors have faded before the next field.

With the curved faceplate on, what you see is bent inward toward the edges, but clicks are not: near the edges the pointer can miss what it appears to be over. Turn curvature off when you need to click accurately.

**Brightness:** a real mask blocks most of the light, so the physical picture comes out at about 16% of your display's peak (linear). So by default the light is scaled by 8 and brought within your display's range with the [Khronos PBR Neutral](https://github.com/KhronosGroup/ToneMapping) curve, which keeps the gaps of the mask dark. That is something done for your monitor, not by the tube. *Effects*, then *Brightness (emulated)*, opens a slider for the exposure, from 16 stops below 1 to 16 above (the default, 8, is 3 stops above). *Reset to default* puts the slider back. *Bloom (emulated)*, on by default, adds the glow a camera lens or an eye would put around bright spots: half the light is spread by 0.3 of a scanline before the curve, which keeps colours from washing out. The amounts are assumed.

The tray's *Effects* menu has two parts, *Simulated* and *Emulated*.

**Phosphor effects** (the first four under *Effects*, *Phosphor and tube*; grain and burn-in under *Emulated*). The strengths are assumed, not measured from any set.

- *Phosphor saturation:* green and blue fall behind at high beam current, so mid tones shift slightly.
- *Electron scatter:* stray electrons lift blacks, more when the screen is bright.
- *Mask doming:* a bright patch heats the mask, and over a few seconds colours there drift.
- *Long faint tail:* a dim glow that lingers, best seen on black.
- *Phosphor grain (emulated):* a fixed mottle in the coating, *Off*, *Low*, *Medium* (the default) or *High*.
- *Burn-in (emulated, off):* what stays on screen leaves a ghost. It builds over a minute or two, not months, and is forgotten when the program closes.

**Shadow:** *Shadow around the set (emulated)*, on by default, lets the black around the picture fade out onto the desktop, following the curve of the glass. It reaches a little beyond the window. Saved screenshots stay black to their edges.

**Glow:** *Glow around a full screen (emulated)*, on by default, lets the picture light the black around it when it fills the screen, in the picture's colours and changing with it. It takes the place of the shadow there, and needs that black: `fullscreenDimPercent` in the settings file must be above 0. Saved screenshots do not include it.

## Still images

Runs the same tube on a picture file, without any capture, and writes the GPU time to `out.png.txt`:

```powershell
.\build\Release\crt-me.exe --render in.png out.png 1920 1440
```

Options: `--standard pal|ntsc|c64|native`, `--unit file.json`, `--snow`, `--frame`, `--buttons`, `--full`, `--lens X Y RADIUS`, `--hover N`, `--caption text`, `--bleed 0|1|2`, `--condition faultless|typical|worn`, `--overscan`, `--trails`, `--no-trails`, `--rolling`, `--after earlier.png`, `--power-on s`, `--power-off s`, `--input rgb|svideo|composite|rf`, `--enlarged N` (the source is enlarged N times), `--lines 240|288`, `--interlaced` (480i or 576i, both fields averaged; `--one-field` for one), `--field N`, `--fields N` and `--separate` (below), `--no-bloom`, `--grain 0|1|2|3`, `--exposure 2.5` (scales the light, to match a photograph), `--drive R G B` (each gun's drive, 50 to 150 per cent), `--nits 200` (adds the set's brightness in nits to the report, for a monitor whose white is 200), `--d65`, `--off`, `--signal 256`, `--flat`, `--no-halation`, `--room 0|1|2`, `--high-quality`, `--performance` (the app's performance mode, which a render otherwise leaves off).

**Several fields:** `--fields N` draws `N` fields one after another and averages their light, as a screenshot does with four, so what changes from field to field (colour patterns, noise, interlace) blends as it does to the eye. Trails are left out of an average of more than one, which stands in for them; `N` is at most 64. With `--separate` each field is instead written to its own file, `out-000.png`, `out-001.png` and so on, with the clock, supply load and trails moving on a field at a time; `N` is then at most 600. An interlaced picture is an average of two fields unless told otherwise. A power-on or power-off moment stays where `--power-on` or `--power-off` puts it.

**Reference render:** name the output `.exr` (OpenEXR, uncompressed) and it holds the set's light as it is, to measure or to set against photographs: linear, red green and blue as floats, nothing clipped, encoded or tone mapped. `--exposure` scales it; at 1, a fully lit phosphor is about the monitor's white. Buttons, frame and shadow are left out.

The overlay is left out of screenshots and of screen or window capture, so that it does not film itself. To record it, use OBS's *Game Capture* source, set to capture a specific window, and pick `crt-me.exe`.

`crt-me.exe --selftest report.txt` checks capture, self-exclusion, click-through, moving and resizing, the source frame and Shift-snapping. It flashes magenta, takes over the mouse for a few seconds (leave it and the keyboard alone) and saves no screen content.

## C64 test card

`testcards/c64-pal.png` holds the 16 VIC-II colours, brightness-ordered bars, one-pixel stripes, checkerboards and text, with the border. Colours follow [Pepto's VIC-II model](https://www.pepto.de/projects/colorvic/). Regenerate it with `python tools/make_c64_card.py`.

The picture is at the machine's own resolution, 410 x 288. Enlarge it in an image viewer by a whole number without smoothing, Shift-snap the green frame onto it, and choose *Commodore 64, PAL* (which sets 288 lines and 410 pixels across). S-Video corresponds to a monitor with separate luma and chroma inputs; composite to the single-cable connection.

The *Commodore 64* option uses the machine's own timing: 283.5 colour cycles per line and about 50.12 Hz, so its dot pattern stands still instead of crawling. Still approximated: the chip's colour waveform is treated as an ideal PAL encoder's, and quirks that differ between chip revisions and boards are not modelled.

## Regression test

Fetch the game screenshots once (NES, SNES, Mega Drive, PlayStation). They show commercial games, so git ignores them.

```powershell
python tools/fetch_testcards.py
```

Before a change, store how the pictures look now:

```powershell
python tools/regress.py --update
```

After it, compare. Any difference is listed:

```powershell
python tools/regress.py
```

## Before and after

For a change that should look the same, or whose effect you want to see, `tools/ab.py` renders a few hundred cases with the old build and the new: window sizes up to 4K, signal widths, every signal, standard and TV unit, the magnifying glass and the set's condition. It needs NumPy and Pillow.

Keep a copy of the current build, make the change and build it, then compare:

```powershell
python tools/ab.py before
```

```powershell
python tools/ab.py compare
```

Open `testcards/local/ab/index.html` to look through the results, largest change first. It swaps between before and after, shows them side by side or their difference, and zooms to the pixel that changed most. All of it is drawn by the offline renderer, so it says nothing about capture, presenting or timing.

For a change to a shader, `tools/shader_ab.py` compares what the graphics driver makes of it: for each fragment shader, the registers it takes and its instructions, with the disassembly of those that differ. The driver has to hand these over, which only AMD's do.

```powershell
python tools/shader_ab.py before
```

Make the change and build it, then:

```powershell
python tools/shader_ab.py compare
```

The differences are written to `testcards/local/shader_ab/diff`. Fewer instructions or registers do not prove a shader faster: time it for that. Run `tools/ab.py` too, to see that the picture is as intended.

## Settings

`lockHotkey`, `Ctrl+Alt+L` by default, locks and unlocks. Use any of `Ctrl`, `Alt`, `Shift` and `Win` with a letter, digit or `F1`-`F24`.

`screenshotHotkey`, `Ctrl+Alt+P` by default, saves a screenshot, and is written the same way. If both are set to one key, it locks.

`fullscreenDimPercent`, 100 by default, is how dark the rest of the screen goes in full screen. It darkens as soon as the output fills the screen and stays so until you leave, with the full screen button or a double-click; the mouse does not reach anything behind, on the black or on the picture (lock, `Ctrl+Alt+L`, to let it through). The keyboard stays with the program you were using. Move the mouse to bring up the buttons. 0 leaves the screen as it was. With *Default* over its source the picture covers the whole screen, so there is nothing to darken.

*Frame and snapping*, then *True size*, or the **1:1** button beside full screen (lit a brighter yellow while on, grey for the *Default* unit, which is always true size), sizes the output so that the picture is as large on your monitor as it was on the set, and keeps it so when you change TV unit or monitor. A set bigger than the screen is shrunk to 95% of it, and the menu says what share of true size that is. While it is on there are no resize handles: turn it off to size the window by hand. Full screen (the button or a double-click) keeps the true size and centres it on the monitor, the rest going black as usual. The *Default* unit is always at true size: its set is as large as its picture, whatever size you make the window. Seen at true size the mask is fine, often under three screen pixels to a repeat, so it shows faintly. The monitor's size is what the monitor reports; if a ruler disagrees, put the width of your main monitor's picture in millimetres as `monitorWidthMm` in `crt-me.settings.json`.

`backgroundDimPercent` in `crt-me.settings.json` sets how dark the screen goes around a selected full-screen output: 0 to 100, 75 by default. It has no menu entry; save the file and it applies within a second or so.

*Reset settings to default...* in the tray menu asks first, then puts the settings, the TV unit and the window back to how a first run has them. Screenshots and unit files are left alone.

Tray choices and window positions are saved in `crt-me.settings.json` beside `crt-me.exe` and restored at the next start. Delete the file to go back to the defaults.

## Locked pointer

Locked, a pointer resting on the picture is hidden after two seconds and returns as soon as it moves. Clicks still pass through. If it ever stays hidden after CRT-me has stopped, start CRT-me again, which shows it.

## Benchmark

The bug button at the top left, or *Debug > Benchmark: show FPS, latency and costs* in the tray menu, shows a panel at the bottom left of the window: FPS, latency and video memory, then the CPU cost, then the GPU cost. FPS is the frames the overlay draws a second, which falls when nothing changes. Latency is from a change on the screen being captured to its being shown, without the display's own delay; a still screen has none to measure. VRAM is the graphics card's own memory that Windows counts against CRT-me: its pictures, its shaders and what it shows them with.

The CPU cost is what a frame costs the processor in milliseconds, as one bar divided among the stages, with each stage's time and share listed below, the dearest first. It is CRT-me's own work on each captured frame, up to handing it to Windows. It covers only the frames the latency is measured on, and is part of that latency. Most of the latency is neither chart's: a finished picture waits for the compositor to take it and for the monitor's next refresh (16.7 ms apart at 60 Hz). The stages:

| Stage | What the time goes on |
| --- | --- |
| CAPTURE | Taking the frame from Windows and copying it |
| SETUP | Working out what to draw |
| GPU WAIT | Not work: held until the graphics card has finished the frame before |
| RECORD | Writing the graphics card's commands |
| SUBMIT | Handing them over |
| PRESENT | Handing the finished picture to Windows |

These are averages, and the latency is a median.

The GPU cost is the same for the graphics card. The times are averages over half a second. A card that is not busy slows its clock, so they can be longer than under load; compare the shares.

![The PAL test card on a Commodore 1702 monitor, with the benchmark panel at the bottom left listing frame rate, latency, video memory and the CPU and GPU cost of each stage](images/benchmark.jpg)

*The PAL test card on the Commodore 1702 over S-Video, with the benchmark shown. Drawn by the offline renderer: the figures are made up to show the layout, not measured.*

For a fuller report:

With no other copy running:

```powershell
.\build\Release\crt-me.exe --bench bench.txt
```

It takes about a minute and reports the delay from screen to overlay by stage, the CPU time within it, CPU use, memory and GPU time per frame, whole and by stage. A small grey patch changes behind the overlay while it runs.

The reflected room is a CC0 panorama from Poly Haven (see [assets/room](../assets/room/README.md)).
