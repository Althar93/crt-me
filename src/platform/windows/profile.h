// TV units: JSON files in the units folder beside the program, each describing one set.
// The format is in units/README.md.
#pragma once
#include <string>

#include "core/tube.h"

namespace crt
{

struct Unit
{
    std::wstring name;
    crt::Tube tube;        // anything the file leaves out keeps the value in core/tube.h
    unsigned inputs = 15;  // a bit for each crt::Connection the set has
    unsigned signals = 15; // a bit for each crt::Standard the set takes
    int picks = -1;        // the crt::Connection switched to when the set is picked; -1 for none
    bool native = false;   // picking it switches the signal to Native
};

// False if the text is not a valid unit; error then says what is wrong and where.
bool parseUnit(const std::string& text, Unit& unit, std::wstring& error);

} // namespace crt
