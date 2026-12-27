#pragma once
#include <cstdint>
#include <string>

#include "core/tube.h"

namespace crt
{

// What is remembered from one run to the next, kept as JSON beside the program.
// The set a first run starts with, and the first in the menu: the one that takes the source's shape.
inline constexpr const wchar_t* kDefaultUnit = L"default.json";
inline constexpr const wchar_t* kGenericUnit = L"generic-14-slot.json";
// What the program's own fallback values are called, should no unit file be read.
inline constexpr const wchar_t* kGenericName = L"Generic 14-inch slot mask";

// A window's place on the screens, in pixels.
struct Rect
{
    std::int32_t left = 0, top = 0, right = 0, bottom = 0;
};

// The modifiers and keys a shortcut is made of. The numbers are those of Windows, which takes them
// as they are; letters and digits are their own characters, and F2 and on follow kKeyF1.
constexpr unsigned kModAlt = 1, kModControl = 2, kModShift = 4, kModWin = 8;
constexpr unsigned kKeyF1 = 0x70;

struct UserState
{
    // A first run starts on the default set, with the signal picking it would choose.
    crt::Settings settings = []
    {
        crt::Settings s;
        s.connection = crt::Connection::Rgb;
        s.standard = crt::Standard::Native;
        return s;
    }();
    bool lockAspect = true;
    bool separateFrames = false;
    bool trueSize = true;   // the output as large as the set was in life
    bool trueFull = false;  // full screen at true size
    int monitorWidthMm = 0; // of the main monitor, where it says it wrongly; 0 to believe it
    bool matchPixels = true;
    bool jpeg = false;                       // screenshots
    bool realWarmUp = true;                  // off: the picture is there as soon as the set is switched on
    bool realShutDown = true;                // off: the picture goes as soon as it is switched off
    int dimPercent = 75;                     // how dark the screen goes around a selected output; 0 for not at all
    int fullscreenDimPercent = 100;          // ... and in full screen, once the pointer and frames have gone
    Rect output{};                           // the overlay window; empty if not recorded
    Rect source{};                           // the area inside the green frame; empty if not recorded
    int sourceScale = 2;                     // its whole multiple of the signal ...
    bool sourceExact = false;                // ... unless it was snapped to an exact size
    std::wstring unit = kDefaultUnit;        // file name in the units folder; empty: the generic set
    std::wstring lockHotkey = L"Ctrl+Alt+L"; // locks out the mouse and unlocks again
    std::wstring screenshotHotkey = L"Ctrl+Alt+P";
};

// Reads "Ctrl+Alt+L" and the like: any of Ctrl, Alt, Shift and Win, then A-Z, 0-9 or F1-F24.
// At least one of Ctrl, Alt or Win is needed, or a function key, so that typing cannot set it off.
bool parseHotkey(const std::wstring& text, unsigned& modifiers, unsigned& key);

std::string toJson(const UserState& state);
// Changes only what the text holds, within sensible limits. False if it is not JSON.
bool fromJson(const std::string& text, UserState& state);

} // namespace crt
