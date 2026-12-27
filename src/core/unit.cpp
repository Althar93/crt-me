#include "core/unit.h"

#include <cmath>

namespace crt
{

    double aspectOf( const Tube& tube )
    {
        const double shape = double( tube.m_widthMm ) / tube.m_heightMm;
        return std::abs( shape - 4.0 / 3.0 ) < 0.02 ? 4.0 / 3.0 : shape;
    }

    void applyStandard( Settings& settings, Standard standard )
    {
        settings.m_standard = standard;
        if ( standard == Standard::C64Pal )
        {
            settings.m_signalHeight = 288;
            settings.m_signalWidth  = 410; // the VIC-II's pixels across the active line
        }
        else if ( standard != Standard::Native )
        {
            settings.m_signalWidth  = 320;
            settings.m_signalHeight = standard == Standard::Ntsc ? 240 : 288;
        }
    }

    Connection takenConnection( const Unit& unit, Connection wanted )
    {
        if ( unit.m_inputs & ( 1u << int( wanted ) ) )
        {
            return wanted;
        }
        for ( const Connection input : { Connection::Composite, Connection::SVideo, Connection::Rgb, Connection::Rf } )
        {
            if ( unit.m_inputs & ( 1u << int( input ) ) )
            {
                return input;
            }
        }
        return wanted;
    }

    Standard takenStandard( const Unit& unit, Standard wanted )
    {
        if ( unit.m_signals & ( 1u << int( wanted ) ) )
        {
            return wanted;
        }
        int standard = 0;
        while ( standard < 3 && !( unit.m_signals & ( 1u << standard ) ) )
        {
            ++standard;
        }
        return Standard( standard );
    }

} // namespace crt
