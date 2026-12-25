# Features to explore

Not yet built or planned in detail.

| Feature | What a set does | Where CRT-me is now |
|---|---|---|
| Screen glow outside the frame | In a dim room the lit screen casts light on what is around it, in the picture's colours and changing with it. | Light scatters only within the tube. Outside the picture there is black, which can fade out onto the desktop (*Shadow around the set*), but no light from the screen. |
| Hue drift | Colours wander slowly and by line as the set's colour circuits drift. Most visible on NTSC, which usually has a tint control to correct it. | A typical or worn set has a fixed phase error, but it does not wander, and there is no tint control. |
| Sync loss: tearing and rolling | A weak or noisy signal makes the set lose line sync (the picture tears sideways) or field sync (it rolls vertically). | The timebases are not modelled, even on static. |
| C64 signal from the chip | The VIC-II makes luma and colour itself, straight from its 16 colour numbers, with no RGB stage. | **Limitation:** we take the RGB picture the emulator drew and encode it as an ideal PAL encoder would, with C64 timing only. So colours follow the emulator's palette, and the chip's own waveform, colour bandwidth and revision quirks are missing. A fix would match each pixel back to one of the 16 colours and build the chip's signal from that. |
