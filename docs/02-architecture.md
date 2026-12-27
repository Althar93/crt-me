# Overlay architecture

## Goal

A physical simulation of the whole chain: signal encoding, the electron beam in the gun and deflection, the phosphor, and the light's path through the glass (shape, thickness, refraction, internal reflections) to the viewer. Electrons are modelled up to the phosphor; optics start there.

## 1. Ray tracing or shaders?

Shaders. Hardware ray tracing is for searching complex geometry. A CRT faceplate is two smooth surfaces that can be intersected with a formula, and most of the physics (beam, phosphor, mask, signal) is integration and filtering, not light transport.

| Effect | Method |
|---|---|
| Signal encode/decode | Compute shader, 1D filters along each line |
| Beam spot and scanlines | Analytic Gaussian integrals |
| Phosphor decay | Persistence buffer, per-colour decay |
| Mask | Procedural pattern, band-limited by a Gaussian pixel aperture to avoid moiré |
| Curvature and refraction | Analytic ray/surface intersection per pixel |
| Halation | Exact first-bounce kernel of the glass, integrated at startup, convolved at low resolution |
| Room reflections | Environment map sampled along the reflected ray |

The faceplate is nearly flat across the distance halation travels, so its light spread is a one-dimensional integral over emission angle. That replaces the offline Monte Carlo tracer planned earlier. Electron backscatter glare is not modelled.

### Design rule: accurate first, emulation as an option

Where the display cannot physically reproduce an effect, offer an emulated version as a clearly labelled setting, kept separate from the accurate path. The accurate path never changes to make room for it.

| Cannot reproduce | Emulated option |
|---|---|
| Rolling scan and flicker at 60 Hz | Visible scan band, phosphor trail and flicker (a look, without the motion clarity) |
| Very fine mask pitch | Enlarged or subpixel-aligned mask that stays visible |
| Peak brightness in SDR | Tone map and bloom |

## 2. Pipeline

```
capture -> crop to window -> resample to signal resolution -> [composite encode/decode]
  -> gamma / guns -> beam + scanlines -> phosphor persistence -> mask
  -> glass (halation, curvature, reflections) -> output transform (SDR or HDR) -> present
```

Work in linear light, in 16-bit float.

**The resample step matters most.** The desktop behind the window is high resolution, but a CRT needs a 240p, 480i or 480p signal. The user picks a signal mode. For pixel art, the integer scale and offset must also be set or detected, otherwise source pixels are sampled between each other and shimmer.

## 3. Windows

- **Capture:** Windows.Graphics.Capture on the monitor, cropped to the overlay's rectangle. Frames arrive as D3D11 textures with no CPU copy.
- **Not capturing ourselves:** `SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE)` (Windows 10 2004 or later). Side effect: the overlay is also missing from screenshots and recordings, so provide a screenshot command and a toggle.
- **Click-through:** layered plus transparent window styles. A hotkey or tray item switches to "edit mode" for moving and resizing.
- **Border:** disable the yellow capture border where the OS allows it.
- **Tray:** `Shell_NotifyIcon`, with a settings window.
- **Second mode:** capture one chosen window and show it in a normal window (ShaderGlass calls this Clone). No self-capture problem, and it works on every platform.

Open issues to prototype early: the real mouse cursor is drawn on top of the overlay, undistorted; curvature and overscan mean clicks do not land exactly where things appear; capture plus composition adds latency, to be measured; multiple monitors, DPI scaling and HDR desktops.

## 4. Linux and macOS

- **macOS:** ScreenCaptureKit has a content filter that excludes chosen windows, so the same overlay design should work. It needs the Screen Recording permission.
- **Linux (Wayland):** there is no standard way to leave your own window out of a screen capture. Some compositors have their own mechanisms. Plan on window capture through the desktop portal and PipeWire (Clone mode), not a see-through overlay.
- **Linux (X11):** overlay is possible with extra compositing work; treat as optional.

## 5. Technology

| Piece | Choice | Why |
|---|---|---|
| Language, build | C++20, CMake | Your preference; direct access to every capture API |
| Shaders | Slang | One source, output for D3D, Vulkan and Metal; `slangc` is in the installed Vulkan SDK |
| GPU API | Vulkan; D3D11 on Windows only to capture and present; Metal (macOS) perhaps later | One renderer for Windows and Linux, usable without a window |
| Settings UI | Dear ImGui | Small and portable |
| Tray, windows, capture | Native code per platform | These differ too much for a toolkit to hide |

Vulkan everywhere means one renderer. On Windows, captured frames are D3D11 textures and a see-through window needs DirectComposition, so the two share textures and a fence (`bridge.cpp`); macOS would need MoltenVK or a Metal renderer. Qt covers tray and UI but not the hard parts. SDL3 GPU and Rust/wgpu are pleasant renderers, but importing capture textures into them is extra work.

```
src/
  core/            CRT model, parameters, TV unit files and the shader constants (no OS or GPU code)
  shaders/         Slang: the tube; ui/ holds what the program draws over it
  renderer/        the tube on the GPU, in Vulkan: an image in, an image out
  app/             what the program does on any platform (no OS code)
  platform/        windows/  (capture, overlay window, tray)
tools/             glass ray tracer, calibration, regression tests
assets/, units/, testcards/   data
```

Each layer uses only those above it in this list. CMake builds `core` and `renderer` as a library of their own, `crt-me-lib`, and the program, `crt-me-app` (`crt-me.exe`), on top of it. Nothing stops a file in `app` including a Windows header. A plain C API (`src/api/`) is to make the renderer a library.

`src/app/` holds what any platform would share. More of the program is to move there as it is freed from Windows.

| File | What is in it |
|---|---|
| `view.h` | what to draw: the tube's input and the program's marks |
| `picture.cpp` | the shape a source is shown in and the signal it is sent as |
| `set.cpp` | power, degauss, knocks and changing over |
| `unit_switch.cpp` | changing over from one TV unit, input or signal to another |
| `settings.cpp` | the settings file and its shortcuts |
| `ui_pass.cpp` | the program's marks over the picture |

The Windows program, in `src/platform/windows/`, shares one `App` (`app.h`) between these files:

| File | What is in it |
|---|---|
| `main.cpp` | window messages, the main loop, start-up |
| `picture.cpp` | what is drawn and when, power and lettering |
| `controls.cpp` | pointer, frames, corner buttons, dragging |
| `window.cpp` | focus, lock, full screen, dimming |
| `units.cpp` | TV unit, inputs, signals |
| `state.cpp` | settings and screenshot files |
| `tray.cpp` | tray icon and menu |
| `tests.cpp`, `cli.cpp` | command line checks and still rendering |
| `screen_renderer.cpp` | the captured screen through the tube, to the window or to memory |
| `bridge.cpp` | textures and a fence shared between D3D11 and Vulkan |
| `presenter.cpp` | the see-through swap chain |

The renderer must run on a still image without any capture, so accuracy can be tested against photos.

Licensing: several well-known CRT shaders are GPL. Check licences before copying code.

## 6. Milestones

1. **Overlay plumbing:** capture, exclusion, click-through, move/resize, tray, pass-through shader. Measure latency.
2. **Core tube:** signal resolution, gamma, beam, scanlines, one mask, correct at any window size.
3. **Glass:** curvature, halation, reflections.
4. **Signal:** composite, S-Video and RF.
5. **Defects:** geometry, convergence, ABL, breathing, noise, power on/off, presets.
6. **HDR output and high-refresh rolling scan.**
7. **macOS, then Linux.**

## 7. References

- [ShaderGlass](https://github.com/mausimus/ShaderGlass): the overlay this resembles
- [ShaderBeam](https://github.com/mausimus/ShaderBeam) and the [Blur Busters CRT beam simulator](https://github.com/blurbusters/crt-beam-simulator): rolling-scan simulation
- [Sony Megatron](https://github.com/MajorPainTheCactus/SonyMegatron-ReShade): HDR mask rendering
- [SCContentFilter](https://developer.apple.com/documentation/screencapturekit/sccontentfilter): macOS window exclusion
