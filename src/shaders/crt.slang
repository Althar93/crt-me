// The CRT-me simulation. This file only pulls the parts together: they are compiled as one unit,
// once for each entry point, and each part is in the order the signal travels.
//
//   desktop -> signal -> cable (PAL/NTSC) -> electron beam -> phosphor screen -> glass -> you
//
// Passes, in the order the program runs them (renderer/tube_renderer.cpp):
//   signalMain                  01_source
//   encodeMain, decodeMain      02_encode, 03_decode   (not on RGB input)
//   linesMain                   04_beam
//   trailMain, supplyMain, domeMain, burnMain       06_supply
//   haloEmissionMain, haloMain  08_halation
//   surroundGridMain, surroundMain   12_surround   (full screen, with screen glow)
//   fixedMaskMain               11_output   (only when the set or the window changes)
//   faceMain, bloomAcrossMain, bloomDownMain    11_output   (with bloom only)
//   tubeMain                    11_output, which calls 05, 07, 09 and 10
//   tubeMainDisabled            11_output, in its place with the CRT effect off
// A part may only use what is included above it.

#include "params.slang"
#include "common.slang"
#include "01_source.slang"
#include "02_encode.slang"
#include "03_decode.slang"
#include "04_beam.slang"
#include "05_mask.slang"
#include "06_supply.slang"
#include "07_deflection.slang"
#include "08_halation.slang"
#include "09_glass.slang"
#include "10_screen.slang"
#include "11_output.slang"
#include "12_surround.slang"
