#pragma once
#include <windows.h>

#include <string>

#include "core/tube.h"

// What is remembered from one run to the next, kept as JSON beside the program.
struct UserState {
    crt::Settings settings;
    bool lockAspect = true;
    bool separateFrames = false;
    bool matchPixels = true;
    bool jpeg = false;    // screenshots
    int dimPercent = 75;  // how dark the screen goes around a selected output; 0 for not at all
    int fullscreenDimPercent = 100; // ... and in full screen, once the pointer and frames have gone
    RECT output{};        // the overlay window; empty if not recorded
    RECT source{};        // the area inside the green frame; empty if not recorded
    int sourceScale = 2;  // its whole multiple of the signal ...
    bool sourceExact = false; // ... unless it was snapped to an exact size
    std::wstring unit;    // file name in the units folder; empty for the built-in set
};

std::string toJson(const UserState& state);
// Changes only what the text holds, within sensible limits. False if it is not JSON.
bool fromJson(const std::string& text, UserState& state);
