// The set as it goes on in time: power, degauss, knocks and changing over.
#pragma once
#include <string>

#include "app/view.h"
#include "core/defects.h"

namespace crt
{

constexpr double kJoltSeconds = 0.8;
constexpr double kSnowSeconds = 0.35; // of static or blank when the set changes over

// Times are in seconds, on whatever clock the caller keeps.
struct SetState
{
    bool powered = true;
    bool realWarmUp = true;
    bool realShutDown = true;
    double switchedAt = 0; // when the power last changed
    double warmedFor = 0;  // how long the cathode had been heating when it was switched off
    double degaussedAt = -100;
    double disturbedAt = -100; // when the picture was last knocked: moved, or full screen
    float disturbance = 0;     // how hard, then, 0 to 1
    double retunedAt = -10;    // when the input, standard or unit last changed
    int tunedTo = -1;          // input and standard last drawn
    std::wstring tunedUnit;    // and the TV unit
    bool showsStatic = false;  // the change in hand brings static, not a blank
};

PowerState powerState(const SetState& set, double now);
// Dots, noise, hum, the supply and switching all change while the source is still.
bool stillChanging(const SetState& set, const Settings& settings, double now);
void switchSet(SetState& set, bool on, double now);
// Adds a knock to whatever is left of the last.
void knock(SetState& set, float strength, float most, double now);
// Notes a change of input, standard or unit, and puts the static or blank it brings in the view.
void retune(SetState& set, const Settings& settings, const std::wstring& unit, double now, View& view);

} // namespace crt
