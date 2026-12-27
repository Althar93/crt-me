#include "app/set.h"

#include <algorithm>
#include <cmath>

namespace crt
{

    PowerState powerState( const SetState& set, double now )
    {
        const double since   = now - set.m_switchedAt;
        PowerState   state   = set.m_powered ? poweringOn( since )
                                             // Without the shut-down the set is simply already off.
                                             : poweringOff( set.m_realShutDown ? since : std::max( since, kPowerOffSeconds + 0.01 ) );
        const double ringing = now - set.m_degaussedAt;
        if ( set.m_powered && ringing < 2.0 )
        {
            state.m_degauss = std::max( state.m_degauss, float( std::exp( -ringing / 0.4 ) ) );
        }
        // Knocked about, by being dragged or going to or from full screen, the scan is thrown off and
        // settles again, rippling, much as at warm-up (emulated: a real set knows nothing of its window).
        const double jolted = now - set.m_disturbedAt;
        if ( set.m_powered && jolted < kJoltSeconds )
        {
            const float fading = set.m_disturbance * float( std::exp( -jolted / 0.18 ) );
            // By the clock, so that it goes on swinging while the knocks keep coming.
            const float swing = fading * float( std::cos( now * 30.0 ) );
            state.m_height *= 1.0f - 0.12f * swing;
            state.m_width *= 1.0f + 0.05f * swing;
            state.m_brightness *= 1.0f - 0.35f * fading;
            state.m_degauss = std::max( state.m_degauss, 0.8f * fading );
        }
        return state;
    }

    bool stillChanging( const SetState& set, const Settings& settings, double now )
    {
        if ( now - set.m_retunedAt < kSnowSeconds + 0.1 )
        {
            return true;
        }
        if ( now - set.m_switchedAt < ( set.m_powered ? kPowerOnSeconds : kPowerOffSeconds ) + 0.2 )
        {
            return true;
        }
        if ( !set.m_powered )
        {
            return false;
        }
        if ( now - set.m_disturbedAt < kJoltSeconds + 0.1 )
        {
            return true;
        }
        return settings.interlacing() // the other field is due even on a still picture
               || settings.m_connection == Connection::Composite || settings.m_connection == Connection::Rf || settings.m_condition != Condition::Ideal ||
               settings.m_trails || settings.m_wearPercent || settings.m_faintTail || settings.m_doming || settings.m_burnIn || settings.m_rollingScan ||
               now - set.m_degaussedAt < 2.2;
    }

    // The tube keeps its heat for a while, so the set comes back sooner than from cold.
    void switchSet( SetState& set, bool on, double now )
    {
        if ( on && !set.m_powered )
        {
            set.m_switchedAt = now - ( set.m_realWarmUp ? warmthLeft( set.m_warmedFor, now - set.m_switchedAt ) : kPowerOnSeconds );
        }
        else if ( !on && set.m_powered )
        {
            set.m_warmedFor  = now - set.m_switchedAt;
            set.m_switchedAt = now;
        }
        set.m_powered = on;
    }

    void knock( SetState& set, float strength, float most, double now )
    {
        const float left  = set.m_disturbance * float( std::exp( -( now - set.m_disturbedAt ) / 0.18 ) );
        set.m_disturbance = std::min( left + strength, std::max( left, most ) );
        set.m_disturbedAt = now;
    }

    void retune( SetState& set, const Settings& settings, const std::wstring& unit, double now, View& view )
    {
        const int  tuned     = int( settings.m_connection ) * 8 + int( settings.m_standard );
        const bool otherUnit = unit != set.m_tunedUnit;
        if ( set.m_tunedTo >= 0 && ( tuned != set.m_tunedTo || otherUnit ) )
        {
            set.m_retunedAt = now;
            // Only a tuner makes static: another input is just blank while the set changes over.
            set.m_showsStatic = otherUnit || settings.m_connection == Connection::Rf;
        }
        set.m_tunedTo   = tuned;
        set.m_tunedUnit = unit;
        // Full at first, the picture coming back through it over the last third.
        const double since                                 = now - set.m_retunedAt;
        const float  changing                              = float( std::clamp( ( kSnowSeconds - since ) / ( kSnowSeconds / 3 ), 0.0, 1.0 ) );
        ( set.m_showsStatic ? view.m_snow : view.m_muted ) = changing;
    }

} // namespace crt
