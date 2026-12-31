# TODO

Anything worth a look. Add a line; tick it or delete it when done.

## To look at

- [ ] Review shader implementation.
- [ ] Review the runtime.
- [ ] Learn the difference between scan lines and resolution in a video signal.
- [ ] Console signal timing, starting with the SNES on NTSC, much as the C64 has its own: the picture's width within the line (256 pixels take about 47.7 µs of 52.6) and the composite colour timing. Check the figures first.
- [ ] Profile and optimise performance in full screen.
- [x] Detailed benchmark mode: measure each stage of the pipeline and show a bar diagram of each stage's cost and share of the total.
- [ ] Add and test HDR output.
- [ ] Formalise the unit tests.
- [ ] The video amplifier's blur is cut off at 8 samples each side (`04_beam.slang`), short of three sigma once sigma passes 8/3 samples. Revisit before widening the blur.
- [ ] Headless API, for Godot or another host.
- [ ] Embed the compiled shaders in the program, so neither it nor a host needs a `shaders` folder beside it (`slangc -source-embed-style u32` writes each as a C array).
- [ ] Capture a single window: when the green frame is snapped to one, take that window's own contents (`CreateForWindow` in place of `CreateForMonitor`, `capture.cpp`), so that windows over it do not show. Check first how a fully covered browser behaves: it may stop drawing.
- [x] Vulkan support.
- [ ] Measure the latency again on Vulkan: the figure on the front page was taken before the move.
- [ ] Linux support.
- [ ] Metal renderer, for macOS. Not anytime soon.
- [x] RGB and hue controls for the set.
- [x] Smaller render targets: scanline, face and bloom images packed as `VK_FORMAT_B10G11R11_UFLOAT_PACK32`, with *High quality target (large VRAM cost)* in the tray for 16-bit floats. Signal and decoded images stay 16-bit: packing them changed up to 152 of 255 and saved almost nothing.
- [x] Remove Reinhard.
- [ ] Revisit `"source"` in unit files: `match` is a confusing name, and `keep` and `stretch` are unused. A `"followSource": true` flag may be enough.
- [ ] Colour accuracy: model each unit's phosphor colours and the set's own colour decoder. Every unit now uses the same assumed phosphors, so hues and saturation may differ from the real set's.
- [ ] Measure a real set, and replace the assumed figures in its unit file with measured ones ([what to collect](docs/01-crt-physics.md#11-data-worth-collecting-from-a-real-tube)). The units are now calibrated against reference images only.

## Ideas

Not yet planned in detail.

- [x] Screen glow outside the set, in full screen: the picture's light on the black around it (`12_surround.slang`). Not yet done: the same around a window on the desktop.
- [ ] Hue drift: colours wander slowly, and by line, as the set's colour circuits drift, most visibly on NTSC. Now a typical or worn set has a fixed phase error, and *Tint* turns every hue by a fixed amount.
- [ ] Sync loss: a weak or noisy signal makes the picture tear sideways or roll vertically. The timebases are not modelled, even on static.
- [ ] C64 signal from the chip: the VIC-II makes luma and colour straight from its 16 colour numbers. Now we encode the emulator's RGB picture as an ideal PAL encoder would, with C64 timing only, so colours follow the emulator's palette and the chip's waveform, colour bandwidth and revision quirks are missing. A fix would match each pixel to one of the 16 colours and build the chip's signal from that.

## Left open

- [ ] White brightness in nits per unit, peak and average in the offline renderer, the LDR exposure derived from them, then HDR output.
- [x] Run the unit test with the mouse left alone: `crt-me.exe --unittest report.txt`, ending `result=PASS`.
- [x] Try in the running app: dropping a picture file, *Open image...*, and 480i flicker.
