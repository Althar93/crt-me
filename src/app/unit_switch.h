//! Changing over from one TV unit, input or signal to another.
#ifndef CRTME_APP_UNIT_SWITCH_H
#define CRTME_APP_UNIT_SWITCH_H
#include <string>

#include "core/unit.h"

namespace crt
{

    //! What the last unit picked switched by itself, to be put back after it.
    struct UnitSwitch
    {
        int m_inputBefore    = -1; //!< in use before a unit switched it
        int m_standardBefore = -1; //!< likewise
        int m_standardForced = -1; //!< and what the unit switched it to
    };

    //! The next of four choices that is offered, stepping by way (1 or -1) from the one chosen;
    //! -1 if none is offered.
    int nextOffered( unsigned offered, int chosen, int way );
    //! Which of the choices offered this one is, as "2/4".
    std::wstring placeAmong( unsigned offered, int chosen );

    //! The standard wanted when picking a new unit: the one in use, unless the last unit switched to it.
    Standard standardWanted( const UnitSwitch& switched, const Unit& last, Standard current );
    //! Once a new unit is in use: switches the input as it asks, or back, and returns the standard to
    //! use. lastPicks is the last unit's Unit::m_picks.
    Standard settleSwitch( UnitSwitch& switched, const Unit& unit, int lastPicks, Standard wanted, Connection& connection );

} // namespace crt

#endif // CRTME_APP_UNIT_SWITCH_H
