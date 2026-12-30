//! What one frame of the tube is told: the constants handed to every shader pass, worked out from
//! the settings, the set and the moment. No OS or GPU code here.
#ifndef CRTME_CORE_FRAME_PARAMS_H
#define CRTME_CORE_FRAME_PARAMS_H
#include <algorithm>
#include <cmath>

#include "core/chroma.h"
#include "core/glass.h"
#include "core/signal.h"

namespace crt
{

    //! What to draw of the source, and the moment to draw it at.
    struct TubeInput
    {
        float m_cropOrigin[2]{}; //!< region of the source behind the output, in source pixels
        float m_cropSize[2]{};
        float m_kept[2]{ 1, 1 };      //!< share of that region, about its centre, that is source; the rest is black
        float m_enlarged  = 1;        //!< source pixels to one of the original picture, where it was found enlarged
        bool  m_linear    = false;    //!< a reference render: linear light, as four floats a pixel
        float      m_lens[3]{};       //!< magnified part of the picture: centre and radius (0: none)
        float      m_snow    = 0;     //!< how much of the picture is tuner static, which only the aerial input has
        float      m_muted   = 0;     //!< how far the set blanks the picture while it changes over
        bool       m_shadow  = false; //!< lets the black around the picture clear with distance
        bool       m_glowing = false; //!< the glow around the screen lies beneath: the black clears just past the face
        double     m_seconds = 1.0;   //!< since the previous draw, for the supply and trails
        double     m_time    = 0;     //!< running clock, for hum and degauss
        PowerState m_power;
        long long  m_field = 0; //!< counts signal fields, for the moving parts of the signal
    };

    //! Halation is computed on a coarse grid over the picture: it is wide and soft.
    inline constexpr unsigned kHaloWidth  = 160;
    inline constexpr unsigned kHaloHeight = 120;
    //! In texels: 36 at 160 across, and the same reach over the glass at any other width.
    inline constexpr int kHaloRadius = kHaloWidth * 9 / 40;
    //! With the glow around the screen, how far past the face the tube's dark rim reaches. Assumed.
    inline constexpr float kGlowRimMm = 4.0f;

    //! The patches the picture is divided into to light its surround; surroundPatches in
    //! shaders/12_surround.slang. Ten of the halation image's texels to a patch each way.
    inline constexpr unsigned kSurroundColumns = 16;
    inline constexpr unsigned kSurroundRows    = 12;
    //! What the kernel is multiplied by as it is stored; HALO_KERNEL_SCALE in shaders/08_halation.slang.
    inline constexpr float kHaloKernelScale = 1024.0f;

    //! A game has a number of lines of its own, whether or not it has been enlarged. Like the console,
    //! give each a scanline and leave the rest black, where they are about as many as the set's:
    //! rescaling would mix rows. Gives the source pixels to a row when so, and 0 when the source is
    //! scaled to fill the lines.
    inline float sourceRowsPerLine( const TubeInput& view, const Settings& settings )
    {
        const float rows = view.m_cropSize[1] * view.m_kept[1] / view.m_enlarged;
        const bool  fits = view.m_kept[1] == 1 && settings.m_standard != Standard::Native && !settings.interlacing() && rows <= settings.m_signalHeight &&
                           rows >= settings.m_signalHeight * 2 / 3;
        return fits ? view.m_enlarged : 0.0f;
    }

    //! How far the coating's mottle swings the light: off, low, medium, high.
    inline constexpr float kGrain[] = { 0.0f, 0.015f, 0.03f, 0.06f };

    // The constants of every shader pass, grouped by what they are about. Layout must match
    // shaders/params.slang, which says what each channel holds: the same groups, fields and order.

    //! Where things are, and how the output is handed back.
    struct FrameLayoutParams
    {
        float m_crop[4];
        float m_sizes[4];
        float m_target[4];
        float m_edge[4];
        float m_overscan[4];
        float m_lens[4];
        float m_tone[4];
        float m_surround[4];
    };

    //! The signal on the cable, and the set's circuits that decode it.
    struct VideoParams
    {
        float m_carrier[4];
        float m_standard[4];
        float m_bands[4];
        float m_rf[4];
        float m_tuning[4];
        float m_colourError[4];
        float m_colourFilter[4];
        float m_chromaTaps[ChromaTaps::kMost];
    };

    //! The electron gun: its beam, its deflection, its supply and their faults.
    struct GunParams
    {
        float m_spot[4];
        float m_drive[4];
        float m_light[4];
        float m_supply[4];
        float m_faults[4];
        float m_faults2[4];
        float m_power[4];
        float m_collapse[4];
        float m_white[4];
    };

    //! The mask and the phosphors behind it.
    struct ScreenParams
    {
        float m_mask[4];
        float m_slotEnds[4];
        float m_unit[4];
        float m_phosphor[4];
        float m_wear[4];
        float m_trail[4];
        float m_colour[3][4]; //!< toRed, toGreen, toBlue
    };

    //! The glass in front, the viewer and the room.
    struct OpticsParams
    {
        float m_view[4];
        float m_glass[4];
        float m_halation[4];
        float m_picture[4];
        float m_room[4];
    };

    struct FrameParams
    {
        FrameLayoutParams m_frame;
        VideoParams       m_video;
        GunParams         m_gun;
        ScreenParams      m_screen;
        OpticsParams      m_optics;
    };

    //! The source picture as it is handed to the tube, and the room it stands in.
    struct FrameSources
    {
        float m_width    = 0;
        float m_height   = 0; //!< of the source picture
        float m_roomMean = 1; //!< the room panorama's average light
    };

    //! The triad pitch as drawn. A flat mask of a pitch that is not a whole number of screen pixels beats
    //! with them in broad vertical bands, so a set may ask for the nearest whole number. Below three
    //! pixels a triad cannot be drawn and the mask fades out, so its own pitch is kept.
    inline float triadPitchMm( const Tube& tube, unsigned width )
    {
        const float pixelsPerMm = float( width ) / tube.m_widthMm;
        const float pixels      = std::round( tube.m_triadPitchMm * pixelsPerMm );
        return tube.m_wholePixelTriads && pixels >= 3.0f ? pixels / pixelsPerMm : tube.m_triadPitchMm;
    }

    //! width and height are the output's, in pixels.
    inline FrameParams frameParams( const TubeInput& view, const Tube& tube, const Settings& settings, const FrameSources& source, unsigned width,
                                    unsigned height )
    {
        const float signalWidth = float( settings.m_signalWidth );
        // Static comes out of the tuner, so while there is any the set is on its aerial input.
        // To the set's circuits VGA is RGB; what differs is the lines it is sent.
        const Connection wired      = settings.m_connection == Connection::Vga ? Connection::Rgb : settings.m_connection;
        const Connection connection = view.m_snow > 0 ? Connection::Rf : wired;
        const bool       encoded    = connection != Connection::Rgb;
        // Samples along each line as they reach the video amplifier.
        Signal signal = signalFor( settings.m_standard );
        // Interlaced PAL has 312.5 lines a field, which moves its colour phase on differently.
        if ( settings.interlacing() && signal.m_pal )
        {
            signal.m_fieldPhaseStep = 0.375;
        }
        const unsigned    lineSamples = encoded ? signal.m_samplesPerLine : settings.m_signalWidth;
        const float       lineScale   = float( settings.m_signalHeight ) / 240.0f;
        const Rf          rf;
        const Defects     faults = withWear( defectsFor( settings.m_condition ), settings.m_wearPercent / 100.0f );
        const PowerState& power  = view.m_power;
        // The supply answers over some tens of milliseconds; trails fade once per field.
        const float  smoothing = float( 1.0 - std::exp( -view.m_seconds / 0.06 ) );
        const float  fields    = float( view.m_seconds * signal.m_fieldsPerSecond );
        const double lumaHz    = connection == Connection::Rf ? signal.m_rfLumaHz : signal.m_lumaHz;
        // Bloom goes with the tone map, so a reference render has neither. Its sigma is 0.3 of a scanline, in output pixels.
        const bool  bloomed    = settings.m_bloom && !view.m_linear && settings.m_enabled;
        const float bloomSigma = bloomed ? 0.3f * float( height ) / float( settings.m_signalHeight ) : 0.0f;
        const bool  rowToLine  = sourceRowsPerLine( view, settings ) > 0;
        // Radiance of the room's light, relative to the tube's white.
        const float ambient = settings.m_room == 2   ? 0.25f
                              : settings.m_room == 1 ? 0.01f
                                                     : 0.0f;
        const float triadPitch = triadPitchMm( tube, width );
        // How far from the face the black around the picture takes to clear; 0 keeps it solid.
        const float reach = view.m_glowing ? kGlowRimMm : view.m_shadow && settings.m_softEdge ? shadowWidthMm( tube ) : 0.0f;
        FrameParams p{};

        p.m_frame = {
            .m_crop   = { view.m_cropOrigin[0], view.m_cropOrigin[1], view.m_cropSize[0], view.m_cropSize[1] },
            .m_sizes  = { source.m_width, source.m_height, signalWidth, float( settings.m_signalHeight ) },
            .m_target = { float( width ), float( height ) },
            // Only a window can be seen through; a saved picture is black to its edges.
            .m_edge     = { reach, 0.0f, view.m_kept[0], view.m_kept[1] },
            .m_overscan = { settings.m_overscan ? tube.m_overscanAcross / 100 : 0.0f, settings.m_overscan ? tube.m_overscanDown / 100 : 0.0f },
            .m_lens     = { view.m_lens[0], view.m_lens[1], view.m_lens[2] },
            .m_tone     = { view.m_linear ? 1.0f : 0.0f, 0.0f, 0.0f, bloomSigma },
        };

        p.m_video = {
            .m_carrier  = { float( signal.m_subcarrierHz / signal.sampleHz() ), float( signal.fieldPhase( view.m_field ) ), float( connection ),
                            float( view.m_field % 997 ) },
            .m_standard = { float( signal.m_linePhase ), signal.m_pal ? 1.0f : 0.0f, float( signal.m_encodeFirstHz / signal.sampleHz() ),
                            float( signal.m_encodeSecondHz / signal.sampleHz() ) },
            .m_bands    = { float( lumaHz / signal.sampleHz() ), float( signal.m_decodeChromaHz / signal.sampleHz() ) },
            .m_rf       = { rf.m_noise, rf.m_ghost, float( rf.m_ghostSeconds * signal.sampleHz() ), rf.m_soundBeat },
            // The IF passes the video band and the 0.75 MHz left of the other sideband; each of
            // the two parts of the noise is low-passed at half of that.
            .m_tuning      = { view.m_snow, view.m_muted, float( 0.5 * ( signal.m_rfLumaHz + 0.75e6 ) / signal.sampleHz() ) },
            .m_colourError = { faults.m_phaseError - settings.m_tint * 0.0174533f, 1.0f - faults.m_delayLoss, faults.m_delayPhase, settings.m_colour / 100.0f },
        };

        p.m_gun = {
            .m_spot  = { tube.m_spotDark * lineScale, tube.m_spotBright * lineScale, tube.m_spotHorizontal * lineSamples, tube.m_videoAmp * lineSamples },
            // Contrast turns the three guns' video up or down together.
            .m_drive = { settings.m_contrast * settings.m_drive[0] / 10000.0f, settings.m_contrast * settings.m_drive[1] / 10000.0f,
                         settings.m_contrast * settings.m_drive[2] / 10000.0f },
            // The tone map's exposure was chosen by eye for a set of 100 nits; others go by their own.
            .m_light = { settings.m_exposure * ( view.m_linear ? 1.0f : settings.m_toneExposure * tube.m_whiteNits / 100.0f ),
                         // Interlaced: how far this field's lines lie below where progressive ones would.
                         settings.interlacing() ? ( view.m_field % 2 ? 0.25f : -0.25f ) : 0.0f,
                         // Rolling scan (emulated): depth, and one sweep every two seconds. Kept far below the
                         // 3 flashes a second that can trouble people with photosensitive epilepsy.
                         settings.m_rollingScan ? 0.35f : 0.0f, float( std::fmod( view.m_time * 0.5, 1.0 ) ) },
            .m_supply   = { smoothing, 0.0f, float( signal.m_soundBeatHz / signal.m_subcarrierHz ), rowToLine ? view.m_enlarged : 0.0f },
            .m_faults   = { faults.m_convergenceMm / tube.m_widthMm, faults.m_defocus, faults.m_breathing, faults.m_limiter },
            .m_faults2  = { faults.m_pincushion, faults.m_tilt, faults.m_hum, faults.m_jitterPixels / signalWidth },
            .m_power    = { power.m_width, power.m_height, power.m_brightness, power.m_degauss },
            .m_collapse = { power.m_glow, power.m_radius, power.m_split, float( std::fmod( view.m_time, 1000.0 ) * signal.m_mainsHz / 50.0 ) },
        };

        // How hard each gun is driven to make the set's white.
        const Chromaticity          white = chromaticityOf( whitePointFor( tube, settings ) );
        const std::array<double, 3> gun   = gunBalance( tube.m_phosphor, white );
        for ( int c = 0; c < 3; ++c )
        {
            p.m_gun.m_white[c] = float( gun[c] );
        }

        p.m_screen = {
            // Dots are on a triangular lattice, so both directions are counted in the same pitch.
            .m_mask     = { tube.m_widthMm / triadPitch, tube.m_heightMm / ( tube.m_mask == Mask::Dot ? triadPitch : tube.m_slotPitchMm ),
                            tube.m_stripeFill, tube.m_slotFill },
            .m_slotEnds = { tube.m_slotRound, triadPitch / tube.m_slotPitchMm },
            .m_unit     = { float( tube.m_mask ), float( tube.m_faceplate ), float( tube.m_damperWires ), tube.m_edgeBowMm },
            // Strengths are assumed: none of these has a measured figure for a particular set.
            .m_phosphor = { settings.m_saturation ? 0.06f : 0.0f, settings.m_saturation ? 0.12f : 0.0f, settings.m_scatter ? 0.02f : 0.0f,
                            kGrain[std::clamp( settings.m_grain, 0, 3 )] },
            // Doming: how far the colour strays. Burn-in: light lost after long use. The tail: the
            // level it starts from, and what is left of it after this frame.
            .m_wear  = { settings.m_doming ? 0.3f : 0.0f, settings.m_burnIn ? 0.3f : 0.0f, settings.m_faintTail ? 0.0015f : 0.0f,
                         float( std::exp( -view.m_seconds / 0.4 ) ) },
            .m_trail = { settings.m_trails ? std::pow( tube.m_persistence[0], fields ) : 0.0f,
                         settings.m_trails ? std::pow( tube.m_persistence[1], fields ) : 0.0f,
                         settings.m_trails ? std::pow( tube.m_persistence[2], fields ) : 0.0f },
        };

        // How much of the light striking the glass head on it mirrors (Fresnel's f0).
        const float glassRatio  = ( tube.m_index - 1.0f ) / ( tube.m_index + 1.0f );
        const float glassMirror = glassRatio * glassRatio;

        p.m_optics = {
            .m_view     = { float( 2.0 * apparentHalfSize( tube, tube.m_widthMm / 2, tube.m_faceplate == Faceplate::Flat ) ),
                            float( 2.0 * apparentHalfSize( tube, tube.m_heightMm / 2, tube.m_faceplate != Faceplate::Spherical ) ),
                            tube.m_viewingDistanceMm, tube.m_faceRadiusMm },
            .m_glass    = { tube.m_thicknessMm, tube.m_index, settings.m_curved ? 1.0f : 0.0f, glassMirror },
            .m_halation = { float( kHaloWidth ), float( kHaloHeight ), float( kHaloRadius ), settings.m_halation ? 1.0f : 0.0f },
            .m_picture  = { tube.m_widthMm, tube.m_heightMm, tube.m_cornerRadiusMm, float( lineSamples ) },
            // The second scales the panorama so that its average light is the room's.
            .m_room = { ambient, ambient / source.m_roomMean, tube.m_transmission, tube.m_phosphorAlbedo },
        };

        if ( settings.m_bleed )
        {
            const ChromaTaps taps = chromaTaps( kColourCircuits[settings.m_bleed - 1], signal.sampleHz() );
            p.m_video.m_colourFilter[0] = float( taps.m_first );
            p.m_video.m_colourFilter[1] = float( taps.m_count );
            std::copy( taps.m_weight.begin(), taps.m_weight.end(), p.m_video.m_chromaTaps );
        }
        const Matrix3 matrix = phosphorToSrgb( tube.m_phosphor, white );
        for ( int row = 0; row < 3; ++row )
        {
            for ( int column = 0; column < 3; ++column )
            {
                p.m_screen.m_colour[row][column] = float( matrix[row][column] / gun[column] );
            }
        }
        return p;
    }

} // namespace crt

#endif // CRTME_CORE_FRAME_PARAMS_H
