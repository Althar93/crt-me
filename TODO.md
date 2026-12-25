# TODO

Anything worth a look. Add a line; tick it or delete it when done.

## To look at

- [ ] Review shader implementation.
- [ ] Profile and optimise performance in full screen.
- [ ] Add and test HDR output.
- [ ] Formalise the unit tests.
- [ ] Headless API, for Godot or another host.
- [ ] Vulkan support.
- [ ] Linux support.
- [ ] RGB and hue controls for the set.
- [ ] Screen glow outside the set.
- [ ] Revisit `"source"` in unit files: `match` is a confusing name, and `keep` and `stretch` are unused. A `"followSource": true` flag may be enough.

## Left open

- [ ] White brightness in nits per unit, peak and average in the offline renderer, the LDR exposure derived from them, then HDR output.
- [ ] Run the unit test with the mouse left alone: `crt-me.exe --unittest report.txt`, ending `result=PASS`.
- [ ] Try in the running app: dropping a picture file, *Open image...*, and 480i flicker.
