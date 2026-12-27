// A TV unit: its tube, its inputs and the signals it takes.
#pragma once
#include <string>

#include "core/tube.h"

namespace crt
{

struct Unit
{
    std::wstring name;
    Tube tube;             // anything the file leaves out keeps the value in core/tube.h
    unsigned inputs = 15;  // a bit for each Connection the set has
    unsigned signals = 15; // a bit for each Standard the set takes
    int picks = -1;        // the Connection switched to when the set is picked; -1 for none
    bool native = false;   // picking it switches the signal to Native
};

// The shape of a tube's picture. Sizes within a whisker of 4:3 are exactly that.
double aspectOf(const Tube& tube);

// A signal standard brings its line count with it, and the C64's its pixels across.
void applyStandard(Settings& settings, Standard standard);

// The input or standard in use where the unit has it, else the first it has.
Connection takenConnection(const Unit& unit, Connection wanted);
Standard takenStandard(const Unit& unit, Standard wanted);

} // namespace crt
