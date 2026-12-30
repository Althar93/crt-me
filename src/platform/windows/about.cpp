#include "platform/windows/about.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <cstring>
#include <cwchar>

namespace crt
{

    std::vector<std::uint8_t> drawAboutCard( int width, int height, const std::wstring& lockHotkey, const std::wstring& screenshotHotkey )
    {
        // A shortcut from the settings, in capitals and padded to line up with the rest.
        const std::function<std::wstring( std::wstring, const wchar_t* )> row = []( std::wstring keys, const wchar_t* does )
        {
            CharUpperBuffW( keys.data(), DWORD( keys.size() ) );
            keys.resize( std::max<size_t>( keys.size() + 1, 12 ), L' ' );
            return keys + does;
        };

        const std::wstring        lock = row( lockHotkey, L"LOCK MOUSE" );
        const std::wstring        shot = row( screenshotHotkey, L"SCREENSHOT" );
        std::vector<std::uint8_t> pixels( size_t( width ) * size_t( height ) * 4 );
        BITMAPINFO                info{};
        info.bmiHeader = { sizeof( BITMAPINFOHEADER ), width, -height, 1, 32, BI_RGB };

        void* bits = nullptr;

        HDC     dc     = CreateCompatibleDC( nullptr );
        HBITMAP bitmap = CreateDIBSection( dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );

        if ( bitmap )
        {
            HGDIOBJ    oldBitmap = SelectObject( dc, bitmap );
            const RECT all{ 0, 0, width, height };
            HBRUSH     blue = CreateSolidBrush( RGB( 48, 44, 160 ) );
            FillRect( dc, &all, blue );
            DeleteObject( blue );
            HFONT font = CreateFontW( 8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH,
                                      L"Terminal" );
            HGDIOBJ oldFont = SelectObject( dc, font );
            SetBkMode( dc, TRANSPARENT );

            const wchar_t* lines[]{
                L"CRT-ME " CRTME_VERSION,
                L"BY CRAIG HUPIN (ALTHAR93)",
                L"WITH CLAUDE (AI)",
                L"",
                L"CTRL+ALT+C  MOVE / RESIZE",
                shot.c_str(),
                lock.c_str(),
                L"",
                L"SHIFT+DRAG  SNAP TO WINDOW",
                L"DBL CLICK   FULL SCREEN",
                L"ESC         LEAVE OUTPUT OR",
                L"            MOVE MODE",
                L"TRAY ICON   ALL SETTINGS",
                L"",
                L"ESC OR CLICK TO CLOSE",
            };

            // Set as one block in the middle, clear of anything overscan would cut off.
            constexpr int rows    = int( std::size( lines ) );
            constexpr int spacing = 13;
            constexpr int columns = 27;
            const int     left    = ( width - columns * 8 ) / 2;
            const int     top     = ( height - rows * spacing ) / 2;

            for ( int i = 0; i < rows; ++i )
            {
                SetTextColor( dc, i == 0 ? RGB( 255, 255, 110 ) : RGB( 235, 235, 255 ) );
                TextOutW( dc, left, top + i * spacing, lines[i], int( wcslen( lines[i] ) ) );
            }

            GdiFlush();
            std::memcpy( pixels.data(), bits, pixels.size() );
            for ( size_t i = 3; i < pixels.size(); i += 4 )
            {
                pixels[i] = 255;
            }

            SelectObject( dc, oldFont );
            SelectObject( dc, oldBitmap );
            DeleteObject( font );
            DeleteObject( bitmap );
        }
        DeleteDC( dc );
        return pixels;
    }

    int captionWidth( int cardWidth, double pictureAspect )
    {
        return int( std::lround( cardWidth * pictureAspect / ( 4.0 / 3.0 ) ) );
    }

    std::vector<std::uint8_t> drawCaption( int width, int height, const std::wstring& text )
    {
        // Capitals, broken between words to what fits across.
        std::wstring rest = text;
        CharUpperBuffW( rest.data(), DWORD( rest.size() ) );
        const size_t              across = size_t( std::max( width / 8 - 4, 8 ) );
        std::vector<std::wstring> lines;
        while ( !rest.empty() && lines.size() < 4 )
        {
            // A new line in the text always starts one here.
            const size_t whole = std::min( rest.find( L'\n' ), rest.size() );
            size_t       cut   = whole <= across ? whole : rest.rfind( L' ', across );
            if ( cut == std::wstring::npos || cut == 0 )
            {
                cut = std::min( across, whole );
            }
            lines.push_back( rest.substr( 0, cut ) );
            rest.erase( 0, cut );
            rest.erase( 0, rest.find_first_not_of( L" \n" ) );
        }

        std::vector<std::uint8_t> pixels( size_t( width ) * size_t( height ) * 4 );
        BITMAPINFO                info{};
        info.bmiHeader = { sizeof( BITMAPINFOHEADER ), width, -height, 1, 32, BI_RGB };
        void*   bits   = nullptr;
        HDC     dc     = CreateCompatibleDC( nullptr );
        HBITMAP bitmap = CreateDIBSection( dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );
        if ( bitmap )
        {
            HGDIOBJ oldBitmap = SelectObject( dc, bitmap );
            HFONT font = CreateFontW( 8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH,
                                      L"Terminal" );
            HGDIOBJ oldFont = SelectObject( dc, font );
            SetBkColor( dc, RGB( 1, 1, 1 ) ); // not quite black, to be told from the clear surround
            SetTextColor( dc, RGB( 120, 255, 120 ) );
            int top = height * 5 / 6 - int( lines.size() ) * 12;
            for ( const std::wstring& line : lines )
            {
                const std::wstring padded = L" " + line + L" ";
                TextOutW( dc, ( width - int( padded.size() ) * 8 ) / 2, top, padded.c_str(), int( padded.size() ) );
                top += 12;
            }
            GdiFlush();
            std::memcpy( pixels.data(), bits, pixels.size() );
            for ( size_t i = 0; i < pixels.size(); i += 4 )
            {
                pixels[i + 3] = pixels[i] || pixels[i + 1] || pixels[i + 2] ? 255 : 0;
            }
            SelectObject( dc, oldFont );
            SelectObject( dc, oldBitmap );
            DeleteObject( font );
            DeleteObject( bitmap );
        }
        DeleteDC( dc );
        return pixels;
    }

    namespace
    {

        struct Look
        {
            const wchar_t* m_name;
            COLORREF       m_colour;
        };

        constexpr int kEdge   = 6;
        constexpr int kBarTop = 15;
        constexpr int kBar    = 12;
        constexpr int kKeyTop = kBarTop + kBar + 5;
        constexpr int kRow    = 9;
        constexpr int kGap    = 4; // between the panel's parts

        // One processor's part of the panel.
        struct Cost
        {
            const wchar_t*           m_title;
            const Look*              m_looks;
            const double*            m_ms;  // a figure for each look
            std::vector<std::size_t> m_ran; // those that cost something, the dearest first
            double                   m_total = 0;

            Cost( const wchar_t* title, const Look* looks, const double* ms, std::size_t count )
                : m_title( title )
                , m_looks( looks )
                , m_ms( ms )
            {
                for ( std::size_t i = 0; i < count; ++i )
                {
                    if ( ms[i] > 0 )
                    {
                        m_ran.push_back( i );
                        m_total += ms[i];
                    }
                }
                std::stable_sort( m_ran.begin(), m_ran.end(), [&]( std::size_t a, std::size_t b ) { return ms[a] > ms[b]; } );
            }

            int height() const
            {
                return kKeyTop + int( m_ran.size() ) * kRow + 3;
            }
        };

        void fill( HDC dc, int left, int top, int width, int tall, COLORREF colour )
        {
            const RECT area{ left, top, left + width, top + tall };
            HBRUSH     brush = CreateSolidBrush( colour );
            FillRect( dc, &area, brush );
            DeleteObject( brush );
        }

        void write( HDC dc, int left, int top, COLORREF colour, const wchar_t* text )
        {
            SetTextColor( dc, colour );
            TextOutW( dc, left, top, text, int( wcslen( text ) ) );
        }

        void drawCost( HDC dc, int y, const Cost& cost )
        {
            constexpr int kAcross = kChartWidth - 2 * kEdge;
            fill( dc, 0, y, kChartWidth, cost.height(), RGB( 15, 15, 15 ) );
            wchar_t text[48];
            swprintf_s( text, L"%s %.2f MS", cost.m_title, cost.m_total );
            write( dc, kEdge, y + 4, RGB( 255, 230, 0 ), text );

            // One bar for the whole cost, divided as the stages share it; and the key in the same order.
            double before = 0;
            for ( std::size_t n = 0; n < cost.m_ran.size(); ++n )
            {
                const std::size_t i    = cost.m_ran[n];
                const int         left = int( std::lround( before / cost.m_total * kAcross ) );
                before += cost.m_ms[i];
                const int right = int( std::lround( before / cost.m_total * kAcross ) );
                fill( dc, kEdge + left, y + kBarTop, right - left, kBar, cost.m_looks[i].m_colour );

                const int top = y + kKeyTop + int( n ) * kRow;
                fill( dc, kEdge, top, 7, 7, cost.m_looks[i].m_colour );
                swprintf_s( text, L"%-9s%5.2f %3.0f%%", cost.m_looks[i].m_name, cost.m_ms[i], 100 * cost.m_ms[i] / cost.m_total );
                write( dc, kEdge + 11, top, cost.m_looks[i].m_colour, text );
            }
        }

    } // namespace

    std::vector<std::uint8_t> drawChart( const CpuTimes& cpu, const StageTimes& gpu, const std::wstring& figures, int& height )
    {
        static constexpr Look kCpuLooks[]{ { L"CAPTURE", RGB( 230, 60, 60 ) }, { L"SETUP", RGB( 245, 130, 48 ) },  { L"GPU WAIT", RGB( 255, 240, 80 ) },
                                           { L"RECORD", RGB( 70, 190, 75 ) },  { L"SUBMIT", RGB( 60, 150, 240 ) }, { L"PRESENT", RGB( 215, 80, 220 ) } };
        static_assert( std::size( kCpuLooks ) == kCpuStages );
        static constexpr Look kGpuLooks[]{ { L"SOURCE", RGB( 230, 60, 60 ) },    { L"ENCODE", RGB( 245, 130, 48 ) },  { L"DECODE", RGB( 255, 190, 40 ) },
                                           { L"LINES", RGB( 255, 240, 80 ) },    { L"TRAILS", RGB( 175, 230, 50 ) },  { L"SUPPLY", RGB( 70, 190, 75 ) },
                                           { L"DOMING", RGB( 40, 200, 160 ) },   { L"BURN-IN", RGB( 70, 220, 240 ) }, { L"HALO IN", RGB( 60, 150, 240 ) },
                                           { L"HALO BLUR", RGB( 80, 90, 230 ) }, { L"GLOW", RGB( 180, 160, 255 ) },  { L"FACE", RGB( 145, 80, 230 ) },    { L"BLOOM X", RGB( 215, 80, 220 ) },
                                           { L"BLOOM Y", RGB( 245, 110, 170 ) }, { L"TUBE", RGB( 235, 235, 235 ) },   { L"OVERLAY", RGB( 150, 130, 110 ) } };
        static_assert( std::size( kGpuLooks ) == kStages );
        const Cost costs[]{ { L"CPU", kCpuLooks, cpu.data(), kCpuStages }, { L"GPU", kGpuLooks, gpu.m_ms.data(), kStages } };

        std::vector<std::wstring> lines;
        for ( std::size_t start = 0; start < figures.size(); )
        {
            const std::size_t end = std::min( figures.find( L'\n', start ), figures.size() );
            lines.push_back( figures.substr( start, end - start ) );
            CharUpperBuffW( lines.back().data(), DWORD( lines.back().size() ) );
            start = end + 1;
        }
        const int figuresTall = 5 + int( lines.size() ) * kRow;
        height                = figuresTall;
        for ( const Cost& cost : costs )
        {
            height += cost.m_ran.empty() ? 0 : kGap + cost.height();
        }

        std::vector<std::uint8_t> pixels( size_t( kChartWidth ) * height * 4 );
        BITMAPINFO                info{};
        info.bmiHeader = { sizeof( BITMAPINFOHEADER ), kChartWidth, -height, 1, 32, BI_RGB };
        void*   bits   = nullptr;
        HDC     dc     = CreateCompatibleDC( nullptr );
        HBITMAP bitmap = CreateDIBSection( dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );
        if ( bitmap )
        {
            HGDIOBJ oldBitmap = SelectObject( dc, bitmap );
            HFONT font = CreateFontW( 8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH,
                                      L"Terminal" );
            HGDIOBJ oldFont = SelectObject( dc, font );
            SetBkMode( dc, TRANSPARENT );
            // The bitmap starts all black, which is what is left clear.
            fill( dc, 0, 0, kChartWidth, figuresTall, RGB( 15, 15, 15 ) );
            for ( std::size_t n = 0; n < lines.size(); ++n )
            {
                write( dc, kEdge, 3 + int( n ) * kRow, RGB( 255, 230, 0 ), lines[n].c_str() );
            }
            int y = figuresTall;
            for ( const Cost& cost : costs )
            {
                if ( !cost.m_ran.empty() )
                {
                    y += kGap;
                    drawCost( dc, y, cost );
                    y += cost.height();
                }
            }

            GdiFlush();
            std::memcpy( pixels.data(), bits, pixels.size() );
            for ( size_t i = 0; i < pixels.size(); i += 4 )
            {
                pixels[i + 3] = pixels[i] || pixels[i + 1] || pixels[i + 2] ? 255 : 0;
            }
            SelectObject( dc, oldFont );
            SelectObject( dc, oldBitmap );
            DeleteObject( font );
            DeleteObject( bitmap );
        }
        DeleteDC( dc );
        return pixels;
    }

    int labelWidth( const std::wstring& text )
    {
        return ( int( text.size() ) + 1 ) * 8;
    }

    std::vector<std::uint8_t> drawLabel( const std::wstring& text )
    {
        const int    width    = labelWidth( text );
        std::wstring capitals = text;
        CharUpperBuffW( capitals.data(), DWORD( capitals.size() ) );

        std::vector<std::uint8_t> pixels( size_t( width ) * kLabelHeight * 4 );
        BITMAPINFO                info{};
        info.bmiHeader = { sizeof( BITMAPINFOHEADER ), width, -kLabelHeight, 1, 32, BI_RGB };
        void*   bits   = nullptr;
        HDC     dc     = CreateCompatibleDC( nullptr );
        HBITMAP bitmap = CreateDIBSection( dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );

        if ( bitmap )
        {
            HGDIOBJ oldBitmap = SelectObject( dc, bitmap );
            HFONT font = CreateFontW( 8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH,
                                      L"Terminal" );
            HGDIOBJ    oldFont = SelectObject( dc, font );
            const RECT all{ 0, 0, width, kLabelHeight };
            HBRUSH     plate = CreateSolidBrush( RGB( 15, 15, 15 ) );
            FillRect( dc, &all, plate );
            DeleteObject( plate );
            SetBkMode( dc, TRANSPARENT );
            SetTextColor( dc, RGB( 255, 230, 0 ) );
            TextOutW( dc, 4, 2, capitals.c_str(), int( capitals.size() ) );
            GdiFlush();
            std::memcpy( pixels.data(), bits, pixels.size() );
            for ( size_t i = 3; i < pixels.size(); i += 4 )
            {
                pixels[i] = 255;
            }
            SelectObject( dc, oldFont );
            SelectObject( dc, oldBitmap );
            DeleteObject( font );
            DeleteObject( bitmap );
        }

        DeleteDC( dc );
        return pixels;
    }

} // namespace crt
