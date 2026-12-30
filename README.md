<p align="center">
  <img src="docs/images/logo.png" width="128" alt="The CRT-me icon: a small television showing colour bars">
</p>

<h1 align="center">CRT-me</h1>

<p align="center"><b>Turn your modern high-resolution display back into a vintage CRT television.</b></p>

<p align="center">
  <a href="https://github.com/Althar93/crt-me/releases"><b>Download for Windows</b></a> ·
  <a href="docs/03-guide.md">Guide</a> ·
  <a href="docs/05-units.md">Units</a> ·
  <a href="docs/04-masks.md">Masks</a> ·
  <a href="docs/01-crt-physics.md">How a CRT works</a>
</p>

![CRT-me full screen: a Commodore 64 test card on a Commodore 1702 monitor, with the buttons along the top and the TV unit's name on the screen](docs/images/hero.jpg)

CRT-me is a Windows overlay that lets you turn your modern high-resolution display back into a vintage CRT television, warts and all. Put it over your favourite emulator, application or video, or use it in pass-through mode (with no separate source, it shows whatever is behind it), and relive your childhood.

Rather than acting as a mere layering of post-process filters & scanlines over the picture, CRT-me attempts to simulate the full pipeline from signal processing & encoding coming into the set, to the connection into the TV, the electron beam, the slot mask and phosphors, and finally the interactions within the curved glass. In rare cases where effects cannot be accurately simulated due to performance or technical constraints, some concessions are made to emulate them as authentically as possible (e.g. LDR display/tone-mapping).

## Disclaimer: made with AI

CRT-me was built with help from Claude, Anthropic's AI, as a way for me to learn & explore AI-use in software development. I appreciate the fact that not everyone wants to engage with AI or believes in its merits & that is a perfectly fine opinion to have.

For clarity, my use case for this particular project has been as follows:

1. **Code.** Used to write and refactor the code, under heavy human orchestration & code reviews
2. **Documents and diagrams.** Used to author & maintain the documentation, and to draw diagrams, both to show what the program does and as learning material, such as [How a CRT works](docs/01-crt-physics.md).
3. **Testing.** Used to conduct comprehensive A/B comparisons ([`tools/ab.py`](tools/ab.py), and [`tools/shader_ab.py`](tools/shader_ab.py) for the compiled shaders), performance measurements with the built-in [benchmark](#test-card-and-benchmark) and regression tests ([`tools/regress.py`](tools/regress.py)).
4. **TV units.** Used to iterate on unit parameters against reference footage (e.g. photographs) to converge on an authentic image. [TV units](docs/05-units.md) indicates where each figure comes from, including those that are only assumed.
5. **Artwork.** Used to generate the artwork such as the UI overlay icons & test cards.

All other assets, such as the demo/game screenshots & room panorama are other people's work & credited accordingly.

## At true size

Each picture here is as large as the set's own 13-inch screen, when viewed at 100% on the screen named: 1080p is a 24-inch monitor, 1440p a 27-inch (or 34-inch ultrawide) and 4K a 27-inch.

<table><tr>
<td align="center">
  <a href="docs/images/true-size/commodore-1702-1440p.jpg"><img src="docs/images/true-size/commodore-1702-thumb.jpg" width="440" alt="Commodore 1702, S-Video"></a><br>
  <b>Commodore 1702, S-Video</b><br>
  <a href="docs/images/true-size/commodore-1702-1080p.jpg">1080p</a> · <a href="docs/images/true-size/commodore-1702-1440p.jpg">1440p</a> · <a href="docs/images/true-size/commodore-1702-4k.jpg">4K</a>
</td>
<td align="center">
  <a href="docs/images/true-size/sony-pvm-14m4u-1440p.jpg"><img src="docs/images/true-size/sony-pvm-14m4u-thumb.jpg" width="440" alt="Sony PVM-14M4U, RGB"></a><br>
  <b>Sony PVM-14M4U, RGB</b><br>
  <a href="docs/images/true-size/sony-pvm-14m4u-1080p.jpg">1080p</a> · <a href="docs/images/true-size/sony-pvm-14m4u-1440p.jpg">1440p</a> · <a href="docs/images/true-size/sony-pvm-14m4u-4k.jpg">4K</a>
</td>
</tr></table>

## As soft or as sharp as the set

A home TV fed by composite is soft, because real ones were. For a sharp picture, pick a better set: the Sony PVM-14M4U broadcast monitor over RGB, with *Set condition* on *Faultless*.

![The same test card full screen on a Sony PVM-14M4U monitor over RGB, much sharper](docs/images/hero-sharp.jpg)

Close up, beside a home TV:

![The same part of the test card on a home TV over composite and on a Sony PVM-14M4U over RGB](docs/images/sharpness.jpg)

## A demo, three connections

The intro screen of *Camel Park*'s "Bobby Border" part, a Commodore 64 demo by Camelot.

![The Camel Park intro screen without CRT-me, and over S-Video, composite and aerial](docs/images/camelpark-compare.jpg)

Close up, the hard pixels soften and the dithered sky blends. Composite and aerial also put coloured fringes on the text.

![Close-up of the text and sky over each connection](docs/images/camelpark-detail.jpg)

Demo by Camelot (the screen credits Glasnost, Duck LaRock, Dan Dare and Rob). [Screenshot](https://commons.wikimedia.org/wiki/File:CamelPark_part9_bobbyborder1.png) by Rasmus Wernersson (Raz/Camelot), released as public domain on Wikimedia Commons.

## A test card, three connections

A Commodore 64 test card as it is, and through CRT-me over S-Video, composite and aerial (RF), with the C64's PAL timing.

![The C64 test card without CRT-me, and over S-Video, composite and aerial](docs/images/testcard-compare.jpg)

Close up, composite and aerial turn fine black and white stripes into false colour, because the set cannot tell detail from colour in one signal. S-Video carries the two apart. Aerial adds noise.

![Close-up of the stripes and checkerboards over each connection](docs/images/testcard-detail.jpg)

These are stills from the program's own renderer. On screen the noise and dot patterns also move as they would (the C64's dot pattern stands still). Open a picture at full size: scaling it down can add patterns of its own.

## A game, three connections

[*Zyron*](https://github.com/wagiminator/C64-Games/tree/main/C64_Zyron), a Commodore 64 shoot-'em-up, as it is and through CRT-me over S-Video, composite and aerial.

![A scene from Zyron without CRT-me, and over S-Video, composite and aerial](docs/images/zyron-compare.jpg)

![Close-up of the same over each connection](docs/images/zyron-detail.jpg)

## Different sets

The same moment of [*Sunrush*](https://github.com/wagiminator/C64-Games/tree/main/C64_Sunrush) on four TV units. Each has its own mask, pitch and glass.

![Sunrush on the Default unit, the Commodore 1702 and Sony PVM monitors and a Sony Trinitron](docs/images/units-detail.jpg)

See [the masks of every unit, close up and at true size](docs/04-masks.md), and how to give your own unit one.

## Changing channel, and wear

Changing channel on the aerial input, or changing TV unit, brings a moment of static; the other inputs blank briefly. A set can also be worn: pick *Worn* in the tray, or shake the window hard to build up wear until you close the program. The static is simulated from tuner noise; the shaking is emulated.

![Static while the input changes, the picture returning, a worn set over aerial, and a Commodore 1702 over composite](docs/images/features.jpg)

[*Zyron*](https://github.com/wagiminator/C64-Games/tree/main/C64_Zyron) and [*Sunrush*](https://github.com/wagiminator/C64-Games/tree/main/C64_Sunrush) are by wagiminator, from [wagiminator/C64-Games](https://github.com/wagiminator/C64-Games) (made with a lot of help by Claude, its README says), under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/). The pictures above that show them are changed versions under the same licence, not this project's GPL.

## What it does

- A movable, resizable overlay, or a separate source frame and output window.
- PAL, NTSC and Commodore 64 PAL over RGB, S-Video, composite, aerial or VGA, or a *Native* signal at the source's own resolution (not a broadcast standard).
- Scanlines, slot mask, curvature, halation, reflections, colour bleed, phosphor trails, and the faults of a typical or worn set.
- The set's own picture controls: contrast, colour, tint and the drive of each gun. Colour and tint do nothing on RGB, and tint has an effect only on NTSC.
- Profiles of particular sets, as [JSON files you can write](units/README.md), including *Default*, a made-up flat one that takes the source's shape, whatever that is; double-clicked with no separate source, it filters the whole screen.
- Snaps to a window or video, screenshots, and remembered settings.
- A lock that leaves the mouse to your game, static on the aerial input, and wear you can shake into the set.

## The buttons

Move the mouse over the picture and buttons fade in at its top corners, in the single window and with separate frames alike. Rest the pointer on one to see its name. Right-click the TV unit, signal or input button to step backwards.

<img src="docs/images/buttons-corner.png" alt="The buttons at the top corners of the picture: screenshot, its folder, the magnifying glass and the bug on the left; TV unit; source, signal and input; help, true size, full screen and close on the right">

| | Button | What it does |
|---|---|---|
| <img src="docs/images/button-screenshot.png" width="32" alt="Camera"> | Screenshot | Saves the picture beside `crt-me.exe`, as PNG or JPG. So does `Ctrl+Alt+P`, which can be changed in the settings file. |
| <img src="docs/images/button-folder.png" width="32" alt="Folder"> | Screenshot folder | Opens the folder screenshots are saved in. |
| <img src="docs/images/button-magnifier.png" width="32" alt="Magnifying glass"> | Magnifying glass | On or off: a lens, 4 cm in radius on the monitor, follows the pointer and shows the CRT picture six times as large. |
| <img src="docs/images/button-bug.png" width="32" alt="Bug"> | Benchmark | Shows or hides the frame rate, latency, and GPU and CPU cost. |
| <img src="docs/images/button-unit.png" width="32" alt="Monitor"> | TV unit | Steps through the sets in the `units` folder, showing each name on the screen for a moment. |
| <img src="docs/images/button-source.png" width="32" alt="Arrow into a box"> | Source | Drag it onto a window or video to show that in the picture. A plain click goes back to showing what is behind the window. |
| <img src="docs/images/button-signal.png" width="32" alt="Square wave"> | Signal | Steps through the signal standards the set takes (PAL, NTSC, C64, Native), showing each on the screen for a moment. |
| <img src="docs/images/button-input.png" width="32" alt="S-Video socket"> | Input | Steps through the inputs the set has (RGB, S-Video, composite, aerial, VGA), showing each on the screen for a moment. |
| <img src="docs/images/button-help.png" width="32" alt="Question mark"> | Help | Shows the version and controls on the screen itself; Esc or a click closes it. |
| <img src="docs/images/button-true.png" width="32" alt="1:1 in brackets"> | True size | Shows the picture as large on your monitor as it was on the set. Lit a brighter yellow while on, grey for a unit with no size of its own. |
| <img src="docs/images/button-full.png" width="32" alt="Corner brackets"> | Full screen | Fills the screen, keeping the shape; the same button then leaves full screen. |
| <img src="docs/images/button-close.png" width="32" alt="Power symbol"> | Close | Switches the set off and quits. |

The magnifying glass shows what the picture is made of, here the Commodore 1702's slots and scanlines under the lettering:

<img src="docs/images/magnifier.jpg" width="640" alt="The C64 test card with a round lens over some lettering, showing it six times as large with its phosphor slots and scanlines">

## Playing with the mouse

Press `Ctrl+Alt+L` to lock: CRT-me stops reacting to the mouse, so nothing pops up and your game keeps the focus. Press it again to unlock. The key can be changed in the settings file.

## Test card and benchmark

Both are under *Debug* on the tray icon. *Test card* puts SMPTE colour bars (NTSC) or a PAL card through the set in place of the source.

The bug button, or *Benchmark: show FPS, latency and costs* in the tray menu, shows them updated twice a second at the bottom left of the window, over the picture but not part of it.

- **FPS:** frames the overlay draws each second. It can fall when nothing changes.
- **Latency:** from a change on the screen being captured to it showing in the overlay. Your display's own delay is not included, and a still screen shows `--`.
- **CPU cost:** milliseconds a frame, as one bar divided among the stages, with each listed below, the dearest first. It runs from taking a captured frame to presenting it, and is part of the latency.
- **GPU cost:** the same for the graphics card, beneath it.

<img src="docs/images/benchmark.jpg" width="640" alt="The PAL test card on a Commodore 1702 monitor, with the benchmark panel at the bottom left listing frame rate, latency, video memory and the CPU and GPU cost of each stage">

*The PAL test card on the Commodore 1702 over S-Video, with the benchmark shown. Drawn by the offline renderer: the figures are made up to show the layout, not measured.*

For a longer report from the command line, see the [guide](docs/03-guide.md#benchmark).

## Get it

Download the Windows build from [Releases](https://github.com/Althar93/crt-me/releases), unzip it and run `crt-me.exe`. It needs Windows 10 (2004 or later) or Windows 11, and a graphics card and driver with Vulkan 1.3. Settings are on its tray icon.

To build it yourself, and for every control, see the [guide](docs/03-guide.md).

## How close is it?

I do not own a CRT yet, so I have only been able to calibrate the units against reference images, not against a real set, and many figures are still assumed. It does not yet do HDR.

- **Colour accuracy.** It is not yet modelled. Every unit uses the same assumed phosphor colours, and no set's own colour decoder is simulated, so hues and saturation may differ from the real set's.
- **Latency on Windows.** CRT-me can only process a frame once Windows has drawn it: it captures the screen, puts the picture through the set, and hands the result back to Windows to be composited and shown at the next refresh. So what you see in the overlay runs behind the program underneath, which you can feel in games that need quick reactions. It was about 17 ms on average, and 23 ms at the 95th percentile, on one PC with a 60 Hz display, not counting the display's own delay (measured before the move to Vulkan). Most of it is spent waiting on Windows and the refresh, not drawing. The [benchmark](#test-card-and-benchmark) shows the figure on your machine.

## Read more

- [Guide: using and building](docs/03-guide.md)
- [Masks: every pattern, and how to set one](docs/04-masks.md)
- [TV units: every figure and where it comes from](docs/05-units.md)
- [How a CRT works](docs/01-crt-physics.md)
- [The path of the signal, as a diagram](docs/images/pipeline.svg)
- [Overlay architecture](docs/02-architecture.md)

## Licence

Copyright (C) 2026 Craig Hupin (Althar93).

CRT-me is free software under the [GNU General Public License, version 3](LICENSE) only. It comes with no warranty. Versions 0.1.0 to 0.6.0 were released under the MIT licence.

The room panorama (CC0, from [Poly Haven](assets/room/README.md)), the Camel Park screenshot (public domain, [details](testcards/camelpark/README.md)) and the [*Zyron*](https://github.com/wagiminator/C64-Games/tree/main/C64_Zyron) and [*Sunrush*](https://github.com/wagiminator/C64-Games/tree/main/C64_Sunrush) screenshots and pictures made from them (CC BY-SA 3.0, [details](testcards/zyron/README.md)) are not the author's work.

Unit and settings files are read with [JSON for Modern C++](https://github.com/nlohmann/json), copyright (c) 2013-2022 Niels Lohmann, under the [MIT licence](third_party/nlohmann/LICENSE.MIT).
