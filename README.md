# CRT-me

CRT-me is a Windows overlay that redraws whatever is behind it as it would look on a consumer CRT television. Put it over an emulator, a video or any other window.

Rather than laying a filter of scanlines over the picture, it follows the signal through the set: encoding (PAL or NTSC), the connection into the TV, the electron beam, the slot mask and phosphors, and the curved glass in front of them. A few effects are emulated instead, and are labelled as such.

> **Made with AI.** CRT-me was built with Claude, Anthropic's AI, under the direction of its author. That includes the code, the design, the testing, the documents and the artwork made for it (the icon and test card). The demo screenshot and the room panorama are other people's work, credited where they appear.

## Why

I wanted to replicate the look and feel of old CRTs, warts and all. Plenty of emulators have CRT filters, and there are tools such as ShaderGlass, but to me they all give a pristine, artificial look rather than something that feels authentic. By simulating the signal and the tube, and emulating where that is not possible, the artefacts happen more organically, which I find particularly convincing.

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

## What it does

- A movable, resizable overlay, or a separate source frame and output window.
- PAL, NTSC and Commodore 64 PAL over RGB, S-Video, composite or aerial.
- Scanlines, slot mask, curvature, halation, reflections, colour bleed, phosphor trails, and the faults of a typical or worn set.
- Profiles of particular sets, as [JSON files you can write](units/README.md).
- Snaps to a window or video, screenshots, and remembered settings.

## The buttons

Move the mouse over the picture and four buttons fade in at its top right.

<img src="docs/images/buttons-corner.png" width="340" alt="The four buttons at the top right of the picture">

| | Button | What it does |
|---|---|---|
| <img src="docs/images/button-screenshot.png" width="32" alt="Camera"> | Screenshot | Saves the picture beside `crt-me.exe`, as PNG or JPG. |
| <img src="docs/images/button-source.png" width="32" alt="Arrow into a box"> | Source | Drag it onto a window or video to show that in the picture. A plain click goes back to showing what is behind the window. |
| <img src="docs/images/button-help.png" width="32" alt="Question mark"> | Help | Shows the version and controls on the screen itself; Esc or a click closes it. |
| <img src="docs/images/button-close.png" width="32" alt="Power symbol"> | Close | Switches the set off and quits. |

## Get it

Download the Windows build from [Releases](https://github.com/Althar93/crt-me/releases), unzip it and run `crt-me.exe`. It needs Windows 10 (2004 or later) or Windows 11. Settings are on its tray icon.

To build it yourself, and for every control, see the [guide](docs/05-guide.md).

## How close is it?

It has not been compared with a real CRT: the figures for the reference set are assumed. It does not yet do interlace or HDR. See [known limits](CHANGELOG.md).

## Read more

- [Guide: using and building](docs/05-guide.md)
- [How a CRT works](docs/01-crt-physics.md)
- [Overlay architecture](docs/02-architecture.md)
- [Reference tube](docs/03-reference-tube.md)
- [Performance figures](docs/04-performance.md)

The room reflected in the screen is a CC0 panorama from Poly Haven (see [assets/room](assets/room/README.md)).
