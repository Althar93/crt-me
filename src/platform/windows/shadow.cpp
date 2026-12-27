#include "platform/windows/shadow.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "core/glass.h"

namespace crt
{

    namespace
    {

        struct Size
        {
            int m_width;
            int m_height;
            int m_margin;
        };

        // Black, with the alpha of each pixel outside the output worked out from where it falls on the
        // face of the tube: the same trace as phosphorPoint() in shaders/09_glass.slang.
        void paint( std::uint32_t* pixels, Size size, const crt::Tube& tube, bool curved )
        {
            const bool   flatX   = tube.m_faceplate == crt::Faceplate::Flat;
            const bool   flatY   = tube.m_faceplate != crt::Faceplate::Spherical;
            const double viewW   = 2 * crt::apparentHalfSize( tube, tube.m_widthMm / 2, flatX );
            const double viewH   = 2 * crt::apparentHalfSize( tube, tube.m_heightMm / 2, flatY );
            const double reach   = shadowWidthMm( tube );
            const int    outputW = size.m_width - 2 * size.m_margin;
            const int    outputH = size.m_height - 2 * size.m_margin;

            // One quarter is worked out and mirrored into the other three.
            for ( int y = 0; y < ( size.m_height + 1 ) / 2; ++y )
            {
                for ( int x = 0; x < ( size.m_width + 1 ) / 2; ++x )
                {
                    const double  px    = x + 0.5 - size.m_margin;
                    const double  py    = y + 0.5 - size.m_margin;
                    std::uint32_t alpha = 0;
                    if ( px < 0 || py < 0 )
                    {
                        double mmX;
                        double mmY; // from the middle of the picture
                        if ( curved )
                        {
                            const double ax = std::abs( px / outputW - 0.5 ) * viewW;
                            const double ay = std::abs( py / outputH - 0.5 ) * viewH;
                            if ( tube.m_faceplate == crt::Faceplate::Spherical )
                            {
                                const double r     = std::hypot( ax, ay );
                                const double scale = r > 0 ? crt::phosphorOffset( tube, r ) / r : 1;
                                mmX                = ax * scale;
                                mmY                = ay * scale;
                            }
                            else
                            {
                                mmX = crt::phosphorOffset( tube, ax, flatX );
                                mmY = crt::phosphorOffset( tube, ay, flatY );
                            }
                        }
                        else
                        {
                            mmX = std::abs( px / outputW - 0.5 ) * tube.m_widthMm;
                            mmY = std::abs( py / outputH - 0.5 ) * tube.m_heightMm;
                        }
                        // As outsidePicture() in shaders/params.slang: the corners may be rounded.
                        const double corner = tube.m_cornerRadiusMm;
                        const double alongX = std::min( mmX / ( tube.m_widthMm / 2 ), 1.0 );
                        const double alongY = std::min( mmY / ( tube.m_heightMm / 2 ), 1.0 );
                        const double qx     = mmX - ( tube.m_widthMm / 2 - tube.m_edgeBowMm * alongY * alongY ) + corner;
                        const double qy     = mmY - ( tube.m_heightMm / 2 - tube.m_edgeBowMm * alongX * alongX ) + corner;
                        const double edge   = std::hypot( std::max( qx, 0.0 ), std::max( qy, 0.0 ) ) + std::min( std::max( qx, qy ), 0.0 ) - corner;
                        const double outside = std::max( edge, 0.0 );
                        const double t       = std::clamp( outside / reach, 0.0, 1.0 );
                        alpha                = std::uint32_t( std::lround( 255 * ( 1 - t * t * ( 3 - 2 * t ) ) ) );
                    }
                    const int           mirrorX  = size.m_width - 1 - x;
                    const int           mirrorY  = size.m_height - 1 - y;
                    const std::uint32_t value    = alpha << 24; // premultiplied black
                    pixels[y * size.m_width + x] = pixels[y * size.m_width + mirrorX] = value;
                    pixels[mirrorY * size.m_width + x] = pixels[mirrorY * size.m_width + mirrorX] = value;
                }
            }
        }

    } // namespace

    void Shadow::create( HINSTANCE instance )
    {
        WNDCLASSEXW wc{ sizeof( wc ) };
        wc.lpfnWndProc   = DefWindowProcW;
        wc.hInstance     = instance;
        wc.lpszClassName = L"crt-me.shadow";
        RegisterClassExW( &wc );
        m_hwnd = CreateWindowExW( WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr,
                                  nullptr, instance, nullptr );
        // It must not be captured, or it would darken a source that lies under it.
        if ( m_hwnd && !SetWindowDisplayAffinity( m_hwnd, WDA_EXCLUDEFROMCAPTURE ) )
        {
            DestroyWindow( m_hwnd );
            m_hwnd = nullptr;
        }
    }

    void Shadow::follow( HWND output, const crt::Tube& tube, bool curved, bool wanted )
    {
        if ( !m_hwnd )
        {
            return;
        }
        RECT r{};
        GetWindowRect( output, &r );
        const int outputW = r.right - r.left;
        const int outputH = r.bottom - r.top;
        if ( !wanted || !IsWindowVisible( output ) || IsIconic( output ) || outputW < 16 || outputH < 16 )
        {
            ShowWindow( m_hwnd, SW_HIDE );
            return;
        }
        const std::array<float, 10> shape{ float( outputW ),
                                          float( outputH ),
                                          tube.m_widthMm,
                                          tube.m_heightMm,
                                          float( tube.m_faceplate ) + ( curved ? 0.0f : 10.0f ),
                                          tube.m_faceRadiusMm,
                                          tube.m_thicknessMm,
                                          tube.m_viewingDistanceMm + 10000 * tube.m_index,
                                          tube.m_cornerRadiusMm, tube.m_edgeBowMm };
        const int                  margin = int( std::ceil( shadowWidthMm( tube ) / tube.m_heightMm * outputH ) ) + 2;
        const Size                 size{ outputW + 2 * margin, outputH + 2 * margin, margin };
        const RECT                 at{ r.left - margin, r.top - margin, r.right + margin, r.bottom + margin };

        if ( shape != m_shape )
        {
            BITMAPINFO info{};
            info.bmiHeader = { sizeof( BITMAPINFOHEADER ), size.m_width, -size.m_height, 1, 32, BI_RGB };
            void*   bits   = nullptr;
            HDC     screen = GetDC( nullptr );
            HDC     dc     = CreateCompatibleDC( screen );
            HBITMAP bitmap = CreateDIBSection( dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0 );
            if ( bitmap )
            {
                paint( static_cast<std::uint32_t*>( bits ), size, tube, curved );
                HGDIOBJ       old = SelectObject( dc, bitmap );
                POINT         position{ at.left, at.top };
                POINT         origin{ 0, 0 };
                SIZE          extent{ size.m_width, size.m_height };
                BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                if ( UpdateLayeredWindow( m_hwnd, screen, &position, &extent, dc, &origin, 0, &blend, ULW_ALPHA ) )
                {
                    m_shape = shape;
                    m_at    = at;
                }
                SelectObject( dc, old );
                DeleteObject( bitmap );
            }
            DeleteDC( dc );
            ReleaseDC( nullptr, screen );
        }
        // Directly under the output, wherever that now is in the stack.
        const bool moved = !EqualRect( &at, &m_at );
        if ( moved || !IsWindowVisible( m_hwnd ) || GetWindow( output, GW_HWNDNEXT ) != m_hwnd )
        {
            SetWindowPos( m_hwnd, output, at.left, at.top, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW );
            m_at = at;
        }
    }

} // namespace crt
