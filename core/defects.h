// Faults of the set, and what happens at power on and off. No OS or GPU code here.
// All magnitudes are assumptions, chosen to look like sets in the stated condition.
#pragma once
#include <algorithm>
#include <cmath>

namespace crt {

enum class Condition { Ideal, Typical, Worn };

struct Defects {
    float convergenceMm = 0;   // red against blue, at the corners
    float defocus = 0;         // spot growth at the corners, as a fraction
    float breathing = 0;       // picture growth from black to full white (supply sag)
    float limiter = 0;         // automatic brightness limiter: dimming at full white
    float pincushion = 0;      // bowing of straight lines, fraction of picture size
    float tilt = 0;            // raster rotation, radians
    float hum = 0;             // mains ripple rolling down the picture
    float jitterPixels = 0;    // line timing error, in signal pixels
};

inline Defects defectsFor(Condition condition)
{
    switch (condition) {
    case Condition::Typical: return {0.5f, 0.35f, 0.015f, 0.25f, 0.005f, 0.0f, 0.0f, 0.0f};
    case Condition::Worn: return {1.2f, 0.8f, 0.035f, 0.45f, 0.014f, 0.008f, 0.035f, 0.35f};
    default: return {};
    }
}

inline constexpr float kOverscan = 0.05f; // hidden at each edge
// Emulated phosphor trails: light left over from one field to the next, red lingering most.
inline constexpr float kTrail[3] = {0.008f, 0.003f, 0.002f};

// What the supply and deflection are doing at a moment after the power switch.
struct PowerState {
    float width = 1, height = 1; // raster size
    float brightness = 1;
    float degauss = 0;           // strength of the degaussing coil's field
    float line = 0;              // collapsed raster: intensity of the line
    float lineHalfWidth = 0.5f;  // in picture widths
    float dot = 0;               // intensity of the last spot
};

inline float ramp(double from, double to, double t)
{
    const double x = std::clamp((t - from) / (to - from), 0.0, 1.0);
    return float(x * x * (3.0 - 2.0 * x));
}

// Heaters warm, the high voltage and picture grow, the degaussing coil rings down.
inline PowerState poweringOn(double t)
{
    PowerState s;
    s.brightness = ramp(0.4, 2.5, t);
    s.width = s.height = 0.9f + 0.1f * ramp(0.4, 2.0, t);
    s.degauss = t < 3.0 ? float(std::exp(-std::max(t - 0.8, 0.0) / 0.4)) : 0.0f;
    return s;
}

// Deflection dies before the tube discharges: the picture folds to a line, then a dot.
inline PowerState poweringOff(double t)
{
    PowerState s;
    s.brightness = 0;
    if (t < 0.08) {
        s.height = float(std::max(1.0 - t / 0.08, 0.0));
        s.brightness = s.height > 0.15f ? 1.0f : 0.0f;
        s.line = s.brightness > 0 ? 0.0f : 1.0f;
    } else if (t < 0.22) {
        s.line = 1;
        s.lineHalfWidth = 0.5f * (1.0f - ramp(0.08, 0.22, t));
        s.dot = ramp(0.14, 0.22, t);
    } else if (t < 1.6) {
        s.dot = float(std::exp(-(t - 0.22) / 0.3));
    }
    return s;
}

inline constexpr double kPowerOnSeconds = 3.0;
inline constexpr double kPowerOffSeconds = 1.6;

} // namespace crt
