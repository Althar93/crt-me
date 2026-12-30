# Architecture

CRT-me simulates the whole chain: signal encoding, the electron beam, the phosphor, and the light's path through the glass to the viewer. Electrons are modelled up to the phosphor; optics start there.

## Accurate first, emulation as an option

Where the monitor cannot physically reproduce an effect, or a real set would take months, the program offers an emulated version. It is kept separate from the accurate path, which never changes to make room for it. Settings marked *emulated* in [`tube.h`](../src/core/tube.h) are of this kind: the tone map and bloom, the rolling scan, phosphor trails, grain, burn-in, wear from shaking, the soft edge around the picture and the glow around a full screen.

## Pipeline

```
source -> signal -> cable (PAL or NTSC) -> electron beam -> phosphor -> glass -> screen
```

Everything is drawn with shaders: each pass is one full-screen triangle and a fragment shader, written in [Slang](https://shader-slang.org/) and compiled to SPIR-V. Nothing is ray traced by the GPU: a faceplate is a smooth surface that a formula can intersect.

The passes, in the order they run. Their entry points are pulled together by [`crt.slang`](../src/shaders/crt.slang) and recorded by [`tube_renderer.cpp`](../src/renderer/tube_renderer.cpp).

| Pass | Shader | What it works out | Runs |
|---|---|---|---|
| Source | `01_source` | the picture resampled to the signal's samples and lines | always |
| Encode, decode | `02_encode`, `03_decode` | the composite, S-Video or aerial signal, and the set's decoding of it | not on RGB or VGA |
| Lines | `04_beam` | each scanline's beam current across the output's width: blanking, the set's lettering, the guns' white balance, brightness, the limiter and mains hum | always |
| Supply | `06_supply` | how much current the picture draws, which swells it and sets the limiter for the next frame | always |
| Trails | `06_supply` | light left from earlier fields | with trails or the faint tail |
| Doming | `06_supply` | heat in the mask | with doming |
| Burn-in | `06_supply` | phosphor wear, once a second | with burn-in |
| Halation | `08_halation` | light reflected inside the glass and back to the phosphor | with halation |
| Stored mask | `11_output` | the mask, grain and screen edges at each output pixel | when the set or the window changes |
| Screen glow | `12_surround` | the light the picture casts on the black around a full screen, at an eighth of the monitor's size | full screen, with screen glow |
| Face, bloom | `11_output` | the lit face, and a glow around its bright spots | with bloom |
| Tube | `11_output` | what reaches the eye: the mask (`05`), deflection (`07`), glass (`09`), screen (`10`) and the glow of switching off | always |

The signal passes work at the signal's size, so their cost does not grow with the window. The lines, face and bloom images grow with it. They and the small halation images are packed into 32 bits a pixel where the card allows, or 16-bit floats a channel with *High quality target*. Light is added and filtered in linear light. In *Performance mode* `linesMain`, `faceMain` and `tubeMain` are built with `ENABLE_PERFORMANCE_MODE`, with which `phi`, the Gaussian's running total, is a logistic curve: for the beam's blur along each line and its spread between lines.

The program's own marks (frames, buttons, the benchmark chart) are drawn over the finished picture by [`overlay.slang`](../src/shaders/ui/overlay.slang), and are not part of the set.

The source matters most. A desktop is high resolution, but a set takes a signal of a few hundred lines, so the size of the signal and any whole-number enlargement in the source have to be right, or source pixels are sampled between each other and shimmer.

## Layers

```
src/
  core/            the CRT model, settings, TV unit files and the shader constants (no OS or GPU code)
  shaders/         Slang: the tube; ui/ holds what the program draws over it
  renderer/        the tube on the GPU, in Vulkan: an image in, an image out
  app/             what the program does on any platform (no OS code)
  platform/        windows/  (capture, overlay window, tray)
tools/             regression tests, A/B comparison, measurement and documentation pictures
assets/, units/, testcards/   data
```

Each layer uses only those above it in this list. CMake builds `core` and `renderer` as a library, `crt-me-lib`, and the program, `crt-me-app` (`crt-me.exe`), on top of it. Nothing stops a file in `app` including a Windows header.

## Files

### `core/`

| File | What is in it |
|---|---|
| `tube.h` | the set's measurements and the user's settings |
| `unit.cpp`, `unit_file.cpp` | TV units, and the JSON files that describe them |
| `frame_params.h` | the constants every shader pass is handed, mirrored by `params.slang` |
| `signal.h`, `chroma.h` | PAL, NTSC and aerial signals, and the set's colour filters |
| `glass.h` | the faceplate's optics |
| `defects.h` | faults by condition, power on and off, shaking |
| `testcard.h`, `pixel_grid.h` | test cards, and finding enlarged pixels |
| `hdr_image.h`, `text.h` | the room panorama, and UTF-8 |

### `renderer/`

| File | What is in it |
|---|---|
| `tube_renderer.cpp` | one screen: the passes, and what lasts from frame to frame |
| `vulkan_device.cpp` | the little of Vulkan it is built from, and a device of its own for a program that has none to lend |

### `app/`

| File | What is in it |
|---|---|
| `view.h` | what to draw: the tube's input and the program's marks |
| `picture.cpp` | the shape a source is shown in and the signal it is sent as |
| `set.cpp` | power, degauss, knocks and changing over |
| `unit_switch.cpp` | changing over from one TV unit, input or signal to another |
| `settings.cpp` | the settings file and its shortcuts |
| `ui_pass.cpp` | the program's marks over the picture |

### `platform/windows/`

These share one `App`, declared in `app.h`.

| File | What is in it |
|---|---|
| `main.cpp` | window messages, the main loop, start-up |
| `picture.cpp` | what is drawn and when, power and lettering |
| `controls.cpp` | pointer, frames, corner buttons, dragging |
| `window.cpp` | focus, lock, full screen, dimming |
| `source_frame.cpp`, `window_snap.cpp` | the green source frame, and snapping it to a window |
| `truesize.cpp` | the set's picture at the size it was in life |
| `shadow.cpp` | the black around the tube, fading out onto the desktop |
| `units.cpp` | TV unit, inputs, signals |
| `tray.cpp`, `sliders.cpp`, `about.cpp` | tray icon and menu, sliders, the About card |
| `state.cpp` | settings and screenshot files |
| `image_io.cpp` | reading and writing picture files |
| `tests.cpp`, `cli.cpp` | command line checks, benchmark and still rendering |
| `capture.cpp` | the screen, as Direct3D textures |
| `screen_renderer.cpp` | the captured screen or a still through the tube, to the window or to memory |
| `bridge.cpp` | textures and a fence shared between Direct3D 11 and Vulkan |
| `presenter.cpp` | the see-through swap chain |

## A frame on Windows

1. Windows.Graphics.Capture hands over the monitor as a Direct3D 11 texture, with no copy through the processor.
2. The bridge lets Vulkan see that texture. A shared fence says whose turn it is.
3. The tube renderer draws the part behind the window, and the overlay draws the program's marks.
4. The finished texture goes back to Direct3D, and a DirectComposition swap chain puts it on a click-through window.

The program's windows are excluded from capture (`WDA_EXCLUDEFROMCAPTURE`), so it does not see itself. The same setting keeps them out of other programs' screenshots and recordings, so the program has its own screenshot command.

Direct3D is there only to capture and to present. The renderer knows nothing of windows, capture or files, and still images go through the same renderer as the live screen.
