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
- [ ] Vulkan support.
- [ ] D3D11 against Vulkan performance: record D3D11's GPU time per frame (1080p and 4K) and latency before porting, and compare once Vulkan runs the whole tube.
- [ ] Linux support.
- [ ] Metal renderer, for macOS. Not anytime soon.
- [ ] RGB and hue controls for the set.
- [x] Smaller render targets: scanline, face and bloom images packed as `VK_FORMAT_B10G11R11_UFLOAT_PACK32`, with *High quality target (large VRAM cost)* in the tray for 16-bit floats. Signal and decoded images stay 16-bit: packing them changed up to 152 of 255 and saved almost nothing.
- [ ] Screen glow outside the set.
- [ ] Remove Reinhard.
- [ ] Revisit `"source"` in unit files: `match` is a confusing name, and `keep` and `stretch` are unused. A `"followSource": true` flag may be enough.

## Left open

- [ ] White brightness in nits per unit, peak and average in the offline renderer, the LDR exposure derived from them, then HDR output.
- [ ] Run the unit test with the mouse left alone: `crt-me.exe --unittest report.txt`, ending `result=PASS`.
- [ ] Try in the running app: dropping a picture file, *Open image...*, and 480i flicker.
