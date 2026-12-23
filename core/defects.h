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
    float phaseError = 0;      // the colour decoder's reference off the burst, radians: a tint on NTSC
    float delayLoss = 0;       // PAL delay line: share of the delayed colour's size lost
    float delayPhase = 0;      // and its phase error, radians. With it, lines differ: Hanover bars
};

inline Defects defectsFor(Condition condition)
{
    switch (condition) {
    case Condition::Typical: return {0.5f, 0.35f, 0.015f, 0.25f, 0.005f, 0.0f, 0.0f, 0.0f, 0.07f, 0.05f, 0.05f};
    case Condition::Worn: return {1.2f, 0.8f, 0.035f, 0.45f, 0.014f, 0.008f, 0.035f, 0.35f, 0.17f, 0.15f, 0.17f};
    default: return {};
    }
}

// Emulated: a real set does not age by being shaken about on a screen. On top of its condition,
// this much of the way to a set in far worse shape than a merely worn one.
inline Defects withWear(Defects d, float wear)
{
    const Defects wrecked{2.4f, 1.4f, 0.05f, 0.55f, 0.022f, 0.018f, 0.08f, 1.2f, 0.35f, 0.3f, 0.35f};
    auto toward = [wear](float from, float to) { return from + wear * std::max(to - from, 0.0f); };
    d.convergenceMm = toward(d.convergenceMm, wrecked.convergenceMm);
    d.defocus = toward(d.defocus, wrecked.defocus);
    d.breathing = toward(d.breathing, wrecked.breathing);
    d.limiter = toward(d.limiter, wrecked.limiter);
    d.pincushion = toward(d.pincushion, wrecked.pincushion);
    d.tilt = toward(d.tilt, wrecked.tilt);
    d.hum = toward(d.hum, wrecked.hum);
    d.jitterPixels = toward(d.jitterPixels, wrecked.jitterPixels);
    d.phaseError = toward(d.phaseError, wrecked.phaseError);
    d.delayLoss = toward(d.delayLoss, wrecked.delayLoss);
    d.delayPhase = toward(d.delayPhase, wrecked.delayPhase);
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
    float glow = 0;              // switching off: light from the current no signal asks for
    float radius = 0;            // how far the unfocused beam spreads it, mm
    float split = 0;             // how far the outer beams have strayed from the middle one, mm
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

// Switching off, from the set's voltages and currents as each lets go:
//  - the signal stops driving the gun almost at once;
//  - the bias that holds the gun off drains away, so it passes current with nothing to show;
//  - the scans run on briefly and then die, leaving the beam to land in one place;
//  - that current drains the high voltage, and with it the focus: the spot swells and, the lens
//    that brought the three beams together having lost its voltage too, they come apart;
//  - the gun's own supply gives out, the current dies and the spot closes to a dot.
// The behaviour follows from these; the constants are chosen to match a video of one set, none
// being measured, and other sets would have their own. The video is in slow motion, so the
// times are half what it shows.
inline constexpr double kVideoSeconds = 0.02;       // decay of the signal's drive
inline constexpr double kBiasSeconds = 0.075;        // and of the grid bias
inline constexpr double kScanHoldSeconds = 0.045;    // the scans carry on this long, then decay:
inline constexpr double kLineSeconds = 0.006;       // across
inline constexpr double kFieldSeconds = 0.011;      // and down
inline constexpr double kGunHoldSeconds = 0.18;     // the gun's accelerating supply holds this long
inline constexpr double kGunSeconds = 0.03;         // then decays
inline constexpr double kDrainSeconds = 0.08;       // high voltage, run down by the full current
inline constexpr double kBleedSeconds = 1.0;        // and by its bleed resistor
inline constexpr double kPowerOffSeconds = 0.55;     // by then nothing is left to see
inline PowerState poweringOff(double t)
{
    PowerState s;
    s.brightness = 0;
    s.width = s.height = 0;
    t = std::max(t, 0.0);
    if (t >= kPowerOffSeconds)
        return s;
    // The gun's current, 1 being all it can pass: space-charge limited, so it rises faster than
    // the bias falls.
    auto current = [](double at) {
        return std::pow(1.0 - std::exp(-at / kBiasSeconds), 2.4)
            * std::exp(-std::max(at - kGunHoldSeconds, 0.0) / kGunSeconds);
    };
    // The high voltage is the charge left on the tube, so it has to be followed step by step.
    double anode = 1.0;
    constexpr double step = 0.001;
    for (double at = 0; at < t; at += step)
        anode -= step * anode * (current(at) / kDrainSeconds + 1.0 / kBleedSeconds);
    const double voltage = std::max(anode, 0.1), beam = current(t);
    // A scan coil's deflection is its current, over the root of the voltage the beam was given.
    auto scan = [&](double seconds) {
        return float(std::exp(-std::max(t - kScanHoldSeconds, 0.0) / seconds) / std::sqrt(voltage));
    };
    s.width = scan(kLineSeconds);
    s.height = scan(kFieldSeconds);
    s.brightness = float(std::exp(-t / kVideoSeconds));
    s.glow = float(2.0 * beam * anode);
    s.radius = float(0.8 + 45.0 * beam * (1.0 / voltage - 1.0));
    s.split = 0.35f * (s.radius - 0.8f);
    return s;
}

inline constexpr double kPowerOnSeconds = 10.0;

} // namespace crt
