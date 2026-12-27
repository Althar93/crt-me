#include "app/unit_switch.h"

#include <bit>

namespace crt
{

    int nextOffered( unsigned offered, int chosen, int way )
    {
        for ( int step = 1; step <= 4; ++step )
        {
            const int next = ( chosen + way * step + 4 ) % 4;
            if ( offered & ( 1u << next ) )
            {
                return next;
            }
        }
        return -1;
    }

    std::wstring placeAmong( unsigned offered, int chosen )
    {
        return std::to_wstring( std::popcount( offered & ( ( 2u << chosen ) - 1 ) ) ) + L"/" + std::to_wstring( std::popcount( offered & 15u ) );
    }

    Standard standardWanted( const UnitSwitch& switched, const Unit& last, Standard current )
    {
        if ( int( current ) == switched.m_standardForced || ( last.m_native && current == Standard::Native ) )
        {
            return switched.m_standardBefore >= 0 ? Standard( switched.m_standardBefore ) : Standard::Pal;
        }
        return current;
    }

    Standard settleSwitch( UnitSwitch& switched, const Unit& unit, int lastPicks, Standard wanted, Connection& connection )
    {
        if ( unit.m_picks >= 0 )
        {
            if ( lastPicks < 0 )
            {
                switched.m_inputBefore = int( connection );
            }
            connection = Connection( unit.m_picks );
        }
        else if ( lastPicks >= 0 && switched.m_inputBefore >= 0 && int( connection ) == lastPicks && ( unit.m_inputs & ( 1u << switched.m_inputBefore ) ) )
        {
            connection = Connection( switched.m_inputBefore );
        }
        // What the unit takes: its own choice, else what was wanted, else the first it has.
        const Standard taken      = unit.m_native ? Standard::Native : takenStandard( unit, wanted );
        switched.m_standardForced = taken == wanted ? -1 : int( taken );
        if ( switched.m_standardForced >= 0 )
        {
            switched.m_standardBefore = int( wanted );
        }
        return taken;
    }

} // namespace crt
