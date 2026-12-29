#include "app/picture.h"

#include <algorithm>
#include <cmath>

namespace crt
{

    //! The most lines a source may have and still have each sent twice over VGA.
    constexpr int kDoubleScanUpTo = 240;

    //! The smallest beam spot of a set built for its source, as a share of its slot pitch: a spot has a
    //! size of its own, however fine the source. Assumed.
    constexpr float kLeastSpotPerSlot = 0.15f;

    void keepProportions( View& view, double sourceShape, const Tube& tube )
    {
        const double screen = double( tube.m_widthMm ) / tube.m_heightMm;
        view.m_kept[0] = view.m_kept[1] = 1;
        const bool keep                 = tube.m_fit == Fit::Keep || ( tube.m_fit == Fit::Auto && std::abs( screen - 4.0 / 3.0 ) >= 0.02 );
        if ( !keep || std::abs( sourceShape - screen ) < 0.01 )
        {
            return;
        }
        const int axis    = sourceShape < screen ? 0 : 1;
        view.m_kept[axis] = float( axis == 0 ? sourceShape / screen : screen / sourceShape );
        const float grown = view.m_cropSize[axis] / view.m_kept[axis];
        view.m_cropOrigin[axis] -= ( grown - view.m_cropSize[axis] ) / 2;
        view.m_cropSize[axis] = grown;
    }

    void fitPictureFile( View& view, double width, double height, const Tube& tube )
    {
        Tube drawn = tube;
        if ( drawn.m_fit == Fit::Match )
        {
            drawn.m_fit = Fit::Keep;
        }
        keepProportions( view, width / height, drawn );
    }

    void fitCard( View& view, const Tube& tube )
    {
        Tube drawn  = tube;
        drawn.m_fit = Fit::Keep;
        keepProportions( view, 4.0 / 3.0, drawn );
    }

    Signalled signalled( const View& view, const Tube& tube, const Settings& settings, bool pictureFile, float enlargement )
    {
        Signalled s{ settings, tube };
        if ( settings.m_standard != Standard::Native && view.m_widthGiven )
        {
            return s;
        }
        if ( settings.m_standard == Standard::C64Pal )
        {
            s.m_settings.m_signalWidth = 410; // the VIC-II's pixels across the active line
        }
        if ( settings.m_standard == Standard::C64Pal || ( view.m_card && !pictureFile ) || view.m_cropSize[0] < 1 || view.m_cropSize[1] < 1 )
        {
            return s;
        }
        // PAL and NTSC set the line count, but their width is the source's own.
        if ( settings.m_standard != Standard::Native )
        {
            s.m_settings.m_signalWidth = int( std::lround( std::max( view.m_cropSize[0] / enlargement, 64.0f ) ) );
            return s;
        }
        s.m_settings.m_signalWidth  = std::max( int( std::lround( view.m_cropSize[0] / enlargement ) ), 64 );
        s.m_settings.m_signalHeight = std::max( int( std::lround( view.m_cropSize[1] / enlargement ) ), 16 );
        // A VGA card sends each line of its low-resolution modes twice.
        if ( settings.m_connection == Connection::Vga && s.m_settings.m_signalHeight <= kDoubleScanUpTo )
        {
            s.m_settings.m_signalHeight *= 2;
            s.m_doubled = true;
        }
        // A real set's beam is the size it is, whatever it is fed. A matching set is imagined as built
        // for the source, so its beam is as fine as the source's pixels and lines.
        if ( tube.m_fit == Fit::Match )
        {
            const float across = 320.0f / s.m_settings.m_signalWidth;
            const float down   = 240.0f / s.m_settings.m_signalHeight;
            s.m_tube.m_spotHorizontal *= across;
            s.m_tube.m_videoAmp *= across;
            // Lines much finer than the slots run together, where they would beat with them.
            // Only a slot mask has gaps across it to beat with.
            const float leastSpot = tube.m_mask == Mask::Slot ? kLeastSpotPerSlot * tube.m_slotPitchMm * 240.0f / tube.m_heightMm : 0.0f; // in lines of 240
            s.m_tube.m_spotDark   = std::max( s.m_tube.m_spotDark * down, leastSpot );
            s.m_tube.m_spotBright = std::max( s.m_tube.m_spotBright * down, leastSpot );
        }
        return s;
    }

} // namespace crt
