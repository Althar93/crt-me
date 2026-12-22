// Faults of the set, and what happens at power on and off. No OS or GPU code here.
// All magnitudes are assumptions, chosen to look like sets in the stated condition.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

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

// Emulated: a real set does not age by being shaken about on a screen. On top of its condition,
// this much of the way to a set in far worse shape than a merely worn one.
inline Defects withWear(Defects d, float wear)
{
    const Defects wrecked{2.4f, 1.4f, 0.05f, 0.55f, 0.022f, 0.018f, 0.08f, 1.2f};
    auto toward = [wear](float from, float to) { return from + wear * std::max(to - from, 0.0f); };
    d.convergenceMm = toward(d.convergenceMm, wrecked.convergenceMm);
    d.defocus = toward(d.defocus, wrecked.defocus);
    d.breathing = toward(d.breathing, wrecked.breathing);
    d.limiter = toward(d.limiter, wrecked.limiter);
    d.pincushion = toward(d.pincushion, wrecked.pincushion);
    d.tilt = toward(d.tilt, wrecked.tilt);
    d.hum = toward(d.hum, wrecked.hum);
    d.jitterPixels = toward(d.jitterPixels, wrecked.jitterPixels);
    return d;
}

// Watches a window being dragged about for vigorous shaking: quick reversals of a good length.
struct ShakeMeter {
    struct Axis { int at = 0, turn = 0, way = 0; } x, y;
    double first = 0;
    int reversals = 0;
    bool started = false;

    // Takes the window's new position; true once it has been shaken enough to do some harm.
    bool moved(int left, int top, double seconds, int reach)
    {
        if (!started) {
            x = {left, left, 0};
            y = {top, top, 0};
            started = true;
            return false;
        }
        for (auto [axis, now] : {std::pair<Axis*, int>{&x, left}, {&y, top}}) {
            const int step = now - axis->at, way = step > 0 ? 1 : step < 0 ? -1 : 0;
            if (way && axis->way && way != axis->way) {
                if (std::abs(axis->at - axis->turn) >= reach) {
                    if (!reversals || seconds - first > 1.5) {
                        reversals = 0;
                        first = seconds;
                    }
                    ++reversals;
                }
                axis->turn = axis->at;
            }
            if (way)
                axis->way = way;
            axis->at = now;
        }
        if (reversals < 5 || seconds - first > 1.5)
            return false;
        reversals = 0;
        return true;
    }
};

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

// Warm-up is set by the cathode. The deflection and high voltage are up within a second, long
// before it can emit, so nothing is seen of the picture growing or of the degaussing at switch-on.
// The heating is taken as exponential towards the working temperature, and the emission then
// follows the Richardson-Dushman law until there is more than the gun needs. The figures are
// assumed, chosen so that a picture can be made out at about 5 s, as quoted for a quick-heating tube.
inline constexpr double kRoomKelvin = 300.0, kCathodeKelvin = 1100.0;
inline constexpr double kWorkFunctionKelvin = 17400.0; // 1.5 eV over Boltzmann's constant
inline constexpr double kEmissionReserve = 3.0;        // emission to spare when fully hot
inline constexpr double kHeatingSeconds = 3.4;         // time constant of the cathode warming
inline constexpr double kCoolingSeconds = 12.0;        // and of it cooling

inline PowerState poweringOn(double t)
{
    PowerState s;
    const double warmed = 1.0 - std::exp(-std::max(t, 0.0) / kHeatingSeconds);
    const double kelvin = kRoomKelvin + (kCathodeKelvin - kRoomKelvin) * warmed;
    const double share = kelvin / kCathodeKelvin;
    const double emission = share * share
        * std::exp(-kWorkFunctionKelvin * (1.0 / kelvin - 1.0 / kCathodeKelvin));
    s.brightness = float(std::min(kEmissionReserve * emission, 1.0));
    s.degauss = t < 3.0 ? float(std::exp(-std::max(t, 0.0) / 0.4)) : 0.0f;
    return s;
}

// A set switched back on soon after is still warm: how far into the warm-up it starts, given how
// long it had been warming and then how long it was off.
inline double warmthLeft(double onFor, double offFor)
{
    const double warmed = (1.0 - std::exp(-std::max(onFor, 0.0) / kHeatingSeconds))
        * std::exp(-std::max(offFor, 0.0) / kCoolingSeconds);
    return -kHeatingSeconds * std::log(1.0 - warmed);
}

// Deflection dies before the tube discharges: the picture folds to a line, then a dot.
// Played faster than the 1.6 s it was first drawn at: a matter of taste, not of the tube.
inline constexpr double kPowerOffHurry = 1.5;
inline PowerState poweringOff(double t)
{
    t *= kPowerOffHurry;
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

inline constexpr double kPowerOnSeconds = 10.0;
inline constexpr double kPowerOffSeconds = 1.6 / kPowerOffHurry;

} // namespace crt
