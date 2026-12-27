//! Test cards, drawn at the signal's own size so that every sample is as meant: SMPTE colour bars
//! for NTSC, and for PAL a card of our own with EBU bars, a circle, a grid and gratings.
#ifndef CRTME_CORE_TESTCARD_H
#define CRTME_CORE_TESTCARD_H

#include <cmath>
#include <cstdint>
#include <vector>

namespace crt
{

    struct CardColour
    {
        int m_r;
        int m_g;
        int m_b;
    };

    //! The SMPTE bars (ECR 1-1978). x and y run from 0 to 1. RGB has nothing below black, so of the
    //! three black-level strips the one meant to be below it is plain black.
    inline CardColour smpteBars( float x, float y )
    {
        constexpr CardColour grey{ 191, 191, 191 };
        constexpr CardColour yellow{ 191, 191, 0 };
        constexpr CardColour cyan{ 0, 191, 191 };
        constexpr CardColour green{ 0, 191, 0 };
        constexpr CardColour magenta{ 191, 0, 191 };
        constexpr CardColour red{ 191, 0, 0 };
        constexpr CardColour blue{ 0, 0, 191 };
        constexpr CardColour black{ 0, 0, 0 };
        const int            bar = int( x * 7 );
        if ( y < 0.67f )
        {
            constexpr CardColour top[7]{ grey, yellow, cyan, green, magenta, red, blue };
            return top[bar];
        }
        if ( y < 0.75f )
        {
            constexpr CardColour middle[7]{ blue, black, magenta, black, cyan, black, grey };
            return middle[bar];
        }
        const float along = x * 7;
        if ( along < 1.25f )
        {
            return { 0, 33, 76 }; // -I
        }
        if ( along < 2.5f )
        {
            return { 255, 255, 255 };
        }
        if ( along < 3.75f )
        {
            return { 50, 0, 106 }; // +Q
        }
        if ( along >= 5 && along < 6 )
        {
            return along < 5 + 2.0f / 3 ? black : CardColour{ 10, 10, 10 };
        }
        return black;
    }

    //! x and y run from 0 to 1 over a 4:3 picture; column is the signal's own pixel, for the gratings.
    inline CardColour palCard( float x, float y, int column )
    {
        constexpr CardColour white{ 255, 255, 255 };
        constexpr CardColour black{ 0, 0, 0 };
        const float          fromX = ( x - 0.5f ) * 4 / 3;
        const float          fromY = y - 0.5f; // in picture heights
        if ( std::sqrt( fromX * fromX + fromY * fromY ) > 0.45f )
        {
            // A grid of squares, 16 by 12, on grey.
            const float cellX = x * 16;
            const float cellY = y * 12;
            const bool  line  = std::abs( cellX - std::round( cellX ) ) < 0.05f || std::abs( cellY - std::round( cellY ) ) < 0.05f;
            return line ? white : CardColour{ 110, 110, 110 };
        }
        const float across = ( fromX + 0.45f ) / 0.9f; // 0 to 1 over the circle's width
        if ( y < 0.2f )
        {
            return std::abs( x - 0.5f ) < 0.004f ? black : white;
        }
        if ( y < 0.45f )
        {
            constexpr CardColour bars[8]{ { 255, 255, 255 }, { 191, 191, 0 }, { 0, 191, 191 }, { 0, 191, 0 },
                                          { 191, 0, 191 },   { 191, 0, 0 },   { 0, 0, 191 },   { 0, 0, 0 } };
            return bars[int( across * 8 ) & 7];
        }
        if ( y < 0.6f )
        {
            const int level = int( across * 6 ) * 51;
            return { level, level, level };
        }
        if ( y < 0.76f )
        {
            // Stripes ever finer, to show what the input still resolves.
            constexpr int periods[5]{ 8, 6, 4, 3, 2 };
            const int     period = periods[int( across * 5 ) % 5];
            return column % period < period / 2 ? white : black;
        }
        return std::abs( x - 0.5f ) < 0.08f ? white : black; // a bright block, to show streaking
    }

    //! BGRA, width by height.
    inline std::vector<std::uint8_t> testCard( int width, int height, bool ntsc )
    {
        std::vector<std::uint8_t> pixels( size_t( width ) * height * 4, 255 );
        for ( int row = 0; row < height; ++row )
        {
            for ( int column = 0; column < width; ++column )
            {
                const float      x  = ( column + 0.5f ) / width;
                const float      y  = ( row + 0.5f ) / height;
                const CardColour c  = ntsc ? smpteBars( x, y ) : palCard( x, y, column );
                std::uint8_t*    at = &pixels[( size_t( row ) * width + column ) * 4];
                at[0]               = std::uint8_t( c.m_b );
                at[1]               = std::uint8_t( c.m_g );
                at[2]               = std::uint8_t( c.m_r );
            }
        }
        return pixels;
    }

} // namespace crt

#endif // CRTME_CORE_TESTCARD_H
