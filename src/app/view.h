#pragma once
#include "renderer/tube_renderer.h"

namespace crt
{

// What to draw, in the window's terms: the tube's input, and what the program puts around it.
struct View : TubeInput
{
    float borderWidth = 0;
    bool testPattern = false; // solid magenta, for the self-test
    float outline = 0;        // opacity of the move and resize outline
    int activeZone = 0;
    float uiScale = 1;
    bool separateFrames = false; // draws the yellow output frame
    bool card = false;           // shows the card instead of the captured screen
    bool caption = false;        // lays the caption over it
    bool widthGiven = false;     // the signal is as wide as the settings say, whatever the source
    int trueSize = 1;            // its button: 0 not to be had (grey), 1 off, 2 on
    bool full = false;           // fills the screen, so its button offers the way back
    bool magnify = false;        // the magnifying glass is out, so its button is lit
    bool readout = false;        // the benchmark figures are up, so the bug is lit
    float label[4]{};            // where the hovered button's name goes: left, top, width, height
    float chart[4]{};            // where the benchmark's panel goes, the same way
    float frameOpacity = 1;      // of that frame
    float buttons = 0;           // opacity of the buttons at the top right
};

} // namespace crt
