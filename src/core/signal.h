//! Broadcast colour standards and receiver defects. No OS or GPU code here.
#ifndef CRTME_CORE_SIGNAL_H
#define CRTME_CORE_SIGNAL_H

#include <cmath>

#include "core/tube.h"

namespace crt
{

    //! Aerial input. Assumed values for a fair but imperfect signal.
    struct Rf
    {
        float m_noise        = 0.02f; //!< rms, relative to peak white
        float m_ghost        = 0.07f; //!< reflected copy of the signal
        float m_ghostSeconds = 0.5e-6f;
        float m_soundBeat    = 0.012f; //!< sound carrier beating with colour
    };

    //! Colour circuits of a consumer set, as analogue filters: a tuned band-pass ahead of the
    //! demodulator, a second-order low-pass behind it, and a brightness delay line that does not quite
    //! make up for the time they take. Assumed values, not from any set's parts list.
    struct ColourCircuit
    {
        double m_bandpassHz; //!< either side of the subcarrier, -3 dB
        double m_lowpassHz;
        double m_lowpassQ;    //!< above 0.7 it overshoots, ringing after an edge
        double m_lateSeconds; //!< colour arriving after brightness
    };

    //! For Settings::m_bleed 1 and 2; 0 is an ideal decoder.
    inline constexpr ColourCircuit kColourCircuits[] = { { 1.0e6, 1.3e6, 0.7, 0.25e-6 }, { 0.6e6, 0.8e6, 0.9, 0.60e-6 } };

    struct Signal
    {
        double m_subcarrierHz;
        double m_activeLineSeconds;
        double m_fieldsPerSecond;
        double m_mainsHz;
        int    m_samplesPerLine; //!< about four per subcarrier cycle
        double m_linePhase;      //!< subcarrier advance from one line to the next, in cycles
        double m_fieldPhaseStep;
        //! Encoder colour bandwidths: U and V for PAL, I and Q for NTSC.
        double m_encodeFirstHz;
        double m_encodeSecondHz;
        double m_decodeChromaHz; //!< the set's colour filter
        double m_lumaHz;
        double m_rfLumaHz;
        double m_soundBeatHz; //!< sound carrier minus subcarrier
        bool   m_pal;         //!< V alternates by line, and the set averages lines in a delay line

        double sampleHz() const
        {
            return m_samplesPerLine / m_activeLineSeconds;
        }
        double fieldPhase( long long field ) const
        {
            const double cycles = double( field % 10000 ) * m_fieldPhaseStep;
            return cycles - std::floor( cycles );
        }
    };

    inline Signal signalFor( Standard standard )
    {
        if ( standard == Standard::Ntsc || standard == Standard::Native )
        {
            // fsc = 227.5 x line rate. The field step is that of broadcast timing (262.5 lines
            // a field), a four-field sequence. Consoles each had their own.
            return { 3579545.0, 52.6e-6, 60000.0 / 1001.0, 60.0, 754, 0.5, 0.75, 1.3e6, 0.4e6, 0.6e6, 4.2e6, 3.5e6, 4.5e6 - 3579545.0, false };
        }
        // fsc / line rate = 1135/4 + 1/625; a progressive field here is 312 lines.
        const double perField = 312.0 * ( 1135.0 / 4.0 + 1.0 / 625.0 );
        Signal       pal{ 4433618.75,         52e-6, 50.0, 50.0, 922, 0.7516, perField - std::floor( perField ), 1.3e6, 1.3e6, 1.3e6, 5.0e6, 4.2e6,
                          6.0e6 - 4433618.75, true };
        if ( standard == Standard::C64Pal )
        {
            // The VIC-II 6569 runs from the colour crystal: 4.5 subcarrier cycles per CPU cycle,
            // 63 cycles a line and 312 lines. So 283.5 cycles a line and a whole number a frame,
            // which makes its dot pattern stand still.
            pal.m_fieldsPerSecond = 17734475.0 / 18.0 / ( 63.0 * 312.0 );
            pal.m_linePhase       = 0.5;
            pal.m_fieldPhaseStep  = 0.0;
        }
        return pal;
    }

} // namespace crt

#endif // CRTME_CORE_SIGNAL_H
