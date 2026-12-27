#include "app/set.h"

#include <algorithm>
#include <cmath>

namespace crt
{

PowerState powerState(const SetState& set, double now)
{
    const double since = now - set.switchedAt;
    PowerState state = set.powered ? poweringOn(since)
                                   // Without the shut-down the set is simply already off.
                                   : poweringOff(set.realShutDown ? since : std::max(since, kPowerOffSeconds + 0.01));
    const double ringing = now - set.degaussedAt;
    if (set.powered && ringing < 2.0)
    {
        state.degauss = std::max(state.degauss, float(std::exp(-ringing / 0.4)));
    }
    // Knocked about, by being dragged or going to or from full screen, the scan is thrown off and
    // settles again, rippling, much as at warm-up (emulated: a real set knows nothing of its window).
    const double jolted = now - set.disturbedAt;
    if (set.powered && jolted < kJoltSeconds)
    {
        const float fading = set.disturbance * float(std::exp(-jolted / 0.18));
        // By the clock, so that it goes on swinging while the knocks keep coming.
        const float swing = fading * float(std::cos(now * 30.0));
        state.height *= 1.0f - 0.12f * swing;
        state.width *= 1.0f + 0.05f * swing;
        state.brightness *= 1.0f - 0.35f * fading;
        state.degauss = std::max(state.degauss, 0.8f * fading);
    }
    return state;
}

bool stillChanging(const SetState& set, const Settings& settings, double now)
{
    if (now - set.retunedAt < kSnowSeconds + 0.1)
    {
        return true;
    }
    if (now - set.switchedAt < (set.powered ? kPowerOnSeconds : kPowerOffSeconds) + 0.2)
    {
        return true;
    }
    if (!set.powered)
    {
        return false;
    }
    if (now - set.disturbedAt < kJoltSeconds + 0.1)
    {
        return true;
    }
    return settings.interlacing() // the other field is due even on a still picture
           || settings.connection == Connection::Composite || settings.connection == Connection::Rf || settings.condition != Condition::Ideal ||
           settings.trails || settings.wearPercent || settings.faintTail || settings.doming || settings.burnIn || settings.rollingScan ||
           now - set.degaussedAt < 2.2;
}

// The tube keeps its heat for a while, so the set comes back sooner than from cold.
void switchSet(SetState& set, bool on, double now)
{
    if (on && !set.powered)
    {
        set.switchedAt = now - (set.realWarmUp ? warmthLeft(set.warmedFor, now - set.switchedAt) : kPowerOnSeconds);
    }
    else if (!on && set.powered)
    {
        set.warmedFor = now - set.switchedAt;
        set.switchedAt = now;
    }
    set.powered = on;
}

void knock(SetState& set, float strength, float most, double now)
{
    const float left = set.disturbance * float(std::exp(-(now - set.disturbedAt) / 0.18));
    set.disturbance = std::min(left + strength, std::max(left, most));
    set.disturbedAt = now;
}

void retune(SetState& set, const Settings& settings, const std::wstring& unit, double now, View& view)
{
    const int tuned = int(settings.connection) * 8 + int(settings.standard);
    const bool otherUnit = unit != set.tunedUnit;
    if (set.tunedTo >= 0 && (tuned != set.tunedTo || otherUnit))
    {
        set.retunedAt = now;
        // Only a tuner makes static: another input is just blank while the set changes over.
        set.showsStatic = otherUnit || settings.connection == Connection::Rf;
    }
    set.tunedTo = tuned;
    set.tunedUnit = unit;
    // Full at first, the picture coming back through it over the last third.
    const double since = now - set.retunedAt;
    const float changing = float(std::clamp((kSnowSeconds - since) / (kSnowSeconds / 3), 0.0, 1.0));
    (set.showsStatic ? view.snow : view.muted) = changing;
}

} // namespace crt
