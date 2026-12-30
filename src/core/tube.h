//! The simulated tube. No OS or GPU code here.
//! Values are assumptions for a generic 14" slot-mask TV (docs/05-units.md).
#ifndef CRTME_CORE_TUBE_H
#define CRTME_CORE_TUBE_H
#include <algorithm>
#include <array>

#include "core/defects.h"

namespace crt
{

    struct Chromaticity
    {
        double m_x;
        double m_y;
    };

    inline constexpr Chromaticity kWhiteD65   = { 0.3127, 0.3290 };
    inline constexpr Chromaticity kWhite9300K = { 0.2831, 0.2971 };

    inline constexpr Chromaticity kSmpteC[3] = { { 0.630, 0.340 }, { 0.310, 0.595 }, { 0.155, 0.070 } };
    enum class Mask
    {
        Slot,
        Grille,
        Dot
    };
    enum class Fit
    {
        Auto,
        Keep,
        Stretch,
        Match
    }; // for a source of another shape; match: the screen takes its shape
    enum class Faceplate
    {
        Spherical,
        Cylindrical,
        Flat
    }; // cylindrical: curved across, straight down

    //! The white a set is adjusted to.
    enum class WhitePoint
    {
        D65,
        K9300
    };
    //! The white in use: the set's own, or one the viewer asks for.
    enum class WhiteChoice
    {
        Unit,
        D65,
        K9300
    };

    struct Tube
    {
        float m_widthMm  = 270.0f;
        float m_heightMm = 203.0f;
        Fit   m_fit      = Fit::Auto; //!< auto: a 4:3 set stretches it to fill, any other keeps its shape
        Mask  m_mask     = Mask::Slot;
        //! Per cent of the picture hidden at each side, and at the top and bottom, when overscan is on.
        float m_overscanAcross = 5;
        float m_overscanDown   = 5;
        int   m_damperWires    = 0; //!< the fine wires whose shadows cross an aperture grille
        float m_triadPitchMm   = 0.6f;
        float m_slotPitchMm    = 0.7f;
        //! Round the triad pitch to a whole number of screen pixels, against moire. For made-up sets only.
        bool  m_wholePixelTriads = false;
        float m_stripeFill     = 0.70f; //!< lit part of each colour stripe's third of a triad
        float m_slotFill       = 0.85f; //!< lit part of each slot period
        float m_slotRound      = 0.0f;  //!< ends of the slots: 0 square, 1 half circles

        //! Spot widths (Gaussian sigma). Vertical in scanlines of a 240-line picture, growing
        //! with beam current; the renderer rescales them for other line counts.
        float m_spotDark   = 0.14f;
        float m_spotBright = 0.21f;
        //! Horizontal, as a fraction of the picture width.
        float m_spotHorizontal = 0.35f / 320.0f;
        float m_videoAmp       = 0.30f / 320.0f; //!< RGB input bandwidth

        //! Faceplate: two concentric surfaces.
        Faceplate m_faceplate         = Faceplate::Spherical;
        float     m_faceRadiusMm      = 600.0f;
        float     m_cornerRadiusMm    = 0.0f; //!< rounding of the visible picture's corners by the bezel
        float     m_edgeBowMm         = 0.0f; //!< how far the bezel's opening draws in from each edge's middle to its ends
        float     m_thicknessMm       = 11.0f;
        float     m_index             = 1.53f;
        float     m_transmission      = 0.60f; //!< tint, straight through
        float     m_phosphorAlbedo    = 0.35f; //!< light the screen scatters back (stripes and black matrix)
        float     m_viewingDistanceMm = 700.0f;
        //! Light from the whole screen showing white, cd/m2. Assumed: no figure was found for any set
        //! here. 100 sits between studio aims of about 80 (EBU) and 120 (SMPTE RP 166).
        float m_whiteNits = 100.0f;

        Chromaticity m_phosphor[3] = { kSmpteC[0], kSmpteC[1], kSmpteC[2] };
        WhitePoint   m_whitePoint  = WhitePoint::K9300;
        //! Emulated trails: light left over from one field to the next, red, green, blue.
        float m_persistence[3] = { kTrail[0], kTrail[1], kTrail[2] };
    };

    //! The share of the screen that glows, for one colour.
    inline float maskOpen( const Tube& t )
    {
        if ( t.m_mask == Mask::Grille )
        {
            return t.m_stripeFill / 3.0f;
        }
        if ( t.m_mask == Mask::Dot )
        {
            return 0.3023f * t.m_stripeFill * t.m_stripeFill; // round dots, touching at a fill of 1
        }
        // Less the corners that rounding takes off: (4 - pi) times the radius squared.
        const float corner = t.m_slotRound * t.m_stripeFill / 6.0f;
        return t.m_stripeFill / 3.0f * t.m_slotFill - 0.8584f * corner * corner * t.m_triadPitchMm / t.m_slotPitchMm;
    }

    inline Chromaticity chromaticityOf( WhitePoint white )
    {
        return white == WhitePoint::D65 ? kWhiteD65 : kWhite9300K;
    }

    using Matrix3 = std::array<std::array<double, 3>, 3>;

    inline double det( const Matrix3& m )
    {
        return m[0][0] * ( m[1][1] * m[2][2] - m[1][2] * m[2][1] ) - m[0][1] * ( m[1][0] * m[2][2] - m[1][2] * m[2][0] ) +
               m[0][2] * ( m[1][0] * m[2][1] - m[1][1] * m[2][0] );
    }

    //! Each primary's XYZ for one unit of luminance, one to a column.
    inline Matrix3 primariesXyz( const Chromaticity ( &primary )[3] )
    {
        Matrix3 p{};
        for ( int c = 0; c < 3; ++c )
        {
            p[0][c] = primary[c].m_x / primary[c].m_y;
            p[1][c] = 1.0;
            p[2][c] = ( 1.0 - primary[c].m_x - primary[c].m_y ) / primary[c].m_y;
        }
        return p;
    }

    //! The luminance each primary gives to make the white point (Cramer's rule).
    inline std::array<double, 3> primaryScales( const Matrix3& p, Chromaticity white )
    {
        const double w[3] = { white.m_x / white.m_y, 1.0, ( 1.0 - white.m_x - white.m_y ) / white.m_y };
        std::array<double, 3> scale{};
        for ( int c = 0; c < 3; ++c )
        {
            Matrix3 replaced = p;
            for ( int r = 0; r < 3; ++r )
            {
                replaced[r][c] = w[r];
            }
            scale[c] = det( replaced ) / det( p );
        }
        return scale;
    }

    //! The current each gun takes at the set's white, the largest being 1. No figure is to hand for
    //! how much light each phosphor gives for its current, so D65 is taken as equal currents.
    inline std::array<double, 3> gunBalance( const Chromaticity ( &primary )[3], Chromaticity white )
    {
        const Matrix3               p         = primariesXyz( primary );
        const std::array<double, 3> wanted    = primaryScales( p, white );
        const std::array<double, 3> reference = primaryScales( p, chromaticityOf( WhitePoint::D65 ) );
        std::array<double, 3>       balance{};
        for ( int c = 0; c < 3; ++c )
        {
            balance[c] = wanted[c] / reference[c];
        }
        const double largest = std::max( { balance[0], balance[1], balance[2] } );
        for ( double& v : balance )
        {
            v /= largest;
        }
        return balance;
    }

    //! Linear phosphor light to linear sRGB, scaled so tube white just fits the display.
    inline Matrix3 phosphorToSrgb( const Chromaticity ( &primary )[3], Chromaticity white )
    {
        const Matrix3               p     = primariesXyz( primary );
        const std::array<double, 3> scale = primaryScales( p, white );

        constexpr Matrix3 xyzToSrgb{ { { 3.2406, -1.5372, -0.4986 }, { -0.9689, 1.8758, 0.0415 }, { 0.0557, -0.2040, 1.0570 } } };
        Matrix3           out{};
        double            peak = 0.0;
        for ( int r = 0; r < 3; ++r )
        {
            double sum = 0.0;
            for ( int c = 0; c < 3; ++c )
            {
                for ( int k = 0; k < 3; ++k )
                {
                    out[r][c] += xyzToSrgb[r][k] * p[k][c] * scale[c];
                }
                sum += out[r][c];
            }
            peak = std::max( peak, sum );
        }
        for ( std::array<double, 3>& row : out )
        {
            for ( double& v : row )
            {
                v /= peak;
            }
        }
        return out;
    }

    enum class Connection
    {
        Rgb,
        SVideo,
        Composite,
        Rf,
        Vga //!< RGB at a VGA card's scan rates: a low-resolution source has each line sent twice
    };
    //! C64Pal: PAL colour with the VIC-II's timing. Native: not a broadcast standard, the source's own
    //! resolution, with NTSC's timing and colour for everything else.
    enum class Standard
    {
        Pal,
        Ntsc,
        C64Pal,
        Native
    };

    struct Settings
    {
        bool       m_enabled      = true;
        Connection m_connection   = Connection::Composite;
        Standard   m_standard     = Standard::Pal;
        int        m_signalWidth  = 320;
        int        m_signalHeight = 288;   //!< NTSC has 240 lines
        bool       m_interlaced   = false; //!< two fields of signalHeight lines, half a line apart: 480i, 576i
        //! Only broadcast PAL and NTSC interlace: whatever was chosen, the rest are progressive.
        bool interlacing() const
        {
            return m_interlaced && ( m_standard == Standard::Pal || m_standard == Standard::Ntsc );
        }
        int pictureLines() const
        {
            return interlacing() ? 2 * m_signalHeight : m_signalHeight;
        }
        //! The set's own white, or one asked for in its place.
        WhiteChoice m_white = WhiteChoice::Unit;
        int       m_contrast     = 100;               //!< the video voltage at all three guns, per cent
        int       m_colour       = 100;               //!< the colour control: the size of the decoded colour, per cent
        int       m_tint         = 0;                 //!< the tint control, degrees of hue: above 0 towards green. NTSC only in effect
        int       m_drive[3]     = { 100, 100, 100 }; //!< the video voltage at the red, green and blue guns, per cent
        int       m_wearPercent  = 0;                 //!< emulated: built up by shaking the window; not saved
        bool      m_softEdge     = true;              //!< emulated: the black around the picture fades out onto the desktop
        bool      m_screenGlow   = true;              //!< emulated: full screen, the picture's light cast on what is around it
        bool      m_saturation   = true;              //!< green and blue give a little less at high beam current
        bool      m_scatter      = true;              //!< stray electrons lift the whole screen
        bool      m_doming       = true;              //!< the mask warms and bulges under bright areas, shifting colour
        bool      m_faintTail    = true;              //!< a dim glow that lingers after the light has gone
        int       m_grain        = 2;                 //!< emulated: uneven phosphor coating; off, low, medium, high
        bool      m_burnIn       = false;             //!< emulated and sped up: what stays on screen wears the phosphor
        bool      m_bloom        = true;              //!< emulated: with the tone map, a glow around bright spots
        float     m_toneExposure = 8;                 //!< emulated: above 0; the light is scaled by this and tone mapped to suit the monitor
        float     m_exposure     = 1.0f;              //!< the light, scaled as a camera would, for matching photographs
        bool      m_curved       = true;
        bool      m_halation     = true;
        bool      m_highQuality  = false; //!< keeps the large images in 16-bit floats, at twice the video memory
        //! Cheaper shortcuts that change the picture a little. Off here, so that offline renders are the
        //! full simulation; the program itself starts with it on.
        bool      m_performanceMode = false;
        int       m_room         = 0; //!< 0 dark, 1 dim, 2 lit
        Condition m_condition    = Condition::Typical;
        bool      m_overscan     = false;
        int       m_bleed        = 1;     //!< colour bleed: 0 off, 1 typical, 2 heavy (crt::kColourCircuits)
        bool      m_rollingScan  = false; //!< emulated: a slow visible sweep, not the real scan
        bool      m_trails       = true;  //!< emulated: real phosphors have faded before the next field
    };

    //! The white the picture is drawn with.
    inline WhitePoint whitePointFor( const Tube& tube, const Settings& settings )
    {
        if ( settings.m_white == WhiteChoice::Unit )
        {
            return tube.m_whitePoint;
        }
        return settings.m_white == WhiteChoice::D65 ? WhitePoint::D65 : WhitePoint::K9300;
    }

} // namespace crt

#endif // CRTME_CORE_TUBE_H
