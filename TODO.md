# TODO

Anything worth a look. Add a line; tick it or delete it when done.

## To look at

- [ ] Review shader implementation.
- [ ] Learn the difference between scan lines and resolution in a video signal.
- [ ] Console signal timing, starting with the SNES on NTSC, much as the C64 has its own: the picture's width within the line (256 pixels take about 47.7 µs of 52.6) and the composite colour timing. Check the figures first.
- [ ] Profile and optimise performance in full screen.
- [ ] Detailed benchmark mode: measure each stage of the pipeline and show a bar diagram of each stage's cost and share of the total.
- [ ] Add and test HDR output.
- [ ] Formalise the unit tests.
- [ ] Headless API, for Godot or another host.
- [ ] Vulkan support.
- [ ] D3D11 against Vulkan performance: record D3D11's GPU time per frame (1080p and 4K) and latency before porting, and compare once Vulkan runs the whole tube.
- [ ] Linux support.
- [ ] Metal renderer, for macOS. Not anytime soon.
- [ ] RGB and hue controls for the set.
- [ ] Screen glow outside the set.
- [ ] Revisit `"source"` in unit files: `match` is a confusing name, and `keep` and `stretch` are unused. A `"followSource": true` flag may be enough.

## Left open

- [ ] White brightness in nits per unit, peak and average in the offline renderer, the LDR exposure derived from them, then HDR output.
- [ ] Run the unit test with the mouse left alone: `crt-me.exe --unittest report.txt`, ending `result=PASS`.
- [ ] Try in the running app: dropping a picture file, *Open image...*, and 480i flicker.
