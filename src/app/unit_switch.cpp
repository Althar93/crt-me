#include "app/unit_switch.h"

#include <bit>

namespace crt
{

int nextOffered(unsigned offered, int chosen, int way)
{
    for (int step = 1; step <= 4; ++step)
    {
        const int next = (chosen + way * step + 4) % 4;
        if (offered & (1u << next))
        {
            return next;
        }
    }
    return -1;
}

std::wstring placeAmong(unsigned offered, int chosen)
{
    return std::to_wstring(std::popcount(offered & ((2u << chosen) - 1))) + L"/" + std::to_wstring(std::popcount(offered & 15u));
}

Standard standardWanted(const UnitSwitch& switched, const Unit& last, Standard current)
{
    if (int(current) == switched.standardForced || (last.native && current == Standard::Native))
    {
        return switched.standardBefore >= 0 ? Standard(switched.standardBefore) : Standard::Pal;
    }
    return current;
}

Standard settleSwitch(UnitSwitch& switched, const Unit& unit, int lastPicks, Standard wanted, Connection& connection)
{
    if (unit.picks >= 0)
    {
        if (lastPicks < 0)
        {
            switched.inputBefore = int(connection);
        }
        connection = Connection(unit.picks);
    }
    else if (lastPicks >= 0 && switched.inputBefore >= 0 && int(connection) == lastPicks && (unit.inputs & (1u << switched.inputBefore)))
    {
        connection = Connection(switched.inputBefore);
    }
    // What the unit takes: its own choice, else what was wanted, else the first it has.
    const Standard taken = unit.native ? Standard::Native : takenStandard(unit, wanted);
    switched.standardForced = taken == wanted ? -1 : int(taken);
    if (switched.standardForced >= 0)
    {
        switched.standardBefore = int(wanted);
    }
    return taken;
}

} // namespace crt
