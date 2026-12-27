#include "core/unit.h"

#include <cmath>

namespace crt
{

double aspectOf(const Tube& tube)
{
    const double shape = double(tube.widthMm) / tube.heightMm;
    return std::abs(shape - 4.0 / 3.0) < 0.02 ? 4.0 / 3.0 : shape;
}

void applyStandard(Settings& settings, Standard standard)
{
    settings.standard = standard;
    if (standard == Standard::C64Pal)
    {
        settings.signalHeight = 288;
        settings.signalWidth = 410; // the VIC-II's pixels across the active line
    }
    else if (standard != Standard::Native)
    {
        settings.signalWidth = 320;
        settings.signalHeight = standard == Standard::Ntsc ? 240 : 288;
    }
}

Connection takenConnection(const Unit& unit, Connection wanted)
{
    if (unit.inputs & (1u << int(wanted)))
    {
        return wanted;
    }
    for (const Connection input : {Connection::Composite, Connection::SVideo, Connection::Rgb, Connection::Rf})
    {
        if (unit.inputs & (1u << int(input)))
        {
            return input;
        }
    }
    return wanted;
}

Standard takenStandard(const Unit& unit, Standard wanted)
{
    if (unit.signals & (1u << int(wanted)))
    {
        return wanted;
    }
    int standard = 0;
    while (standard < 3 && !(unit.signals & (1u << standard)))
    {
        ++standard;
    }
    return Standard(standard);
}

} // namespace crt
