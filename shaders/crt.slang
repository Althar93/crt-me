// The CRT simulation. This file only pulls the parts together: they are compiled as one unit,
// once for each entry point, and each part is in the order the signal travels.
//
//   desktop -> signal -> cable (PAL/NTSC) -> electron beam -> phosphor screen -> glass -> you
//
// Passes, in the order the program runs them (gpu/d3d11/renderer.cpp):
//   signalMain                  01_source
//   encodeMain, decodeMain      02_encode, 03_decode   (not on RGB input)
//   bleedMain                   03b_bleed              (when colour bleed is on)
//   linesMain                   04_beam
//   trailMain, supplyMain, domeMain, burnMain       06_supply
//   haloEmissionMain, haloMain  08_halation
//   tubeMain                    13_output, which calls 05, 07, 09, 10, 11 and 12
// A part may only use what is included above it.

#include "params.slang"
#include "common.slang"
#include "01_source.slang"
#include "02_encode.slang"
#include "03_decode.slang"
#include "03b_bleed.slang"
#include "04_beam.slang"
#include "05_mask.slang"
#include "06_supply.slang"
#include "07_deflection.slang"
#include "08_halation.slang"
#include "09_glass.slang"
#include "10_screen.slang"
#include "11_effects.slang"
#include "12_controls.slang"
#include "13_output.slang"
