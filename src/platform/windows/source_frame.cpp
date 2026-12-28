#include "platform/windows/source_frame.h"

#include <windowsx.h>
#include <winrt/base.h>

#include <algorithm>
#include <functional>

namespace crt
{

    namespace
    {

        constexpr COLORREF kGreen  = RGB( 0, 220, 80 );
        constexpr int      kBorder = 8;
        constexpr int      kCorner = 36; // at 100% scaling
        // Drawn as the yellow frame is (shaders/12_controls.slang): a thin outline with a dark line
        // beside it, heavier at the corners and the middle of each side. It hugs the source.
        constexpr int kLine    = 2;
        constexpr int kDark    = 1;
        constexpr int kHeavy   = 6;
        constexpr int kHalfBar = 24;

        void fill( HDC dc, RECT r, COLORREF colour )
        {
            SetDCBrushColor( dc, colour );
            FillRect( dc, &r, static_cast<HBRUSH>( GetStockObject( DC_BRUSH ) ) );
        }

    } // namespace

    namespace
    {

        // The parts of a window of this size, with a border b wide, that are drawn: each handed to f.
        // First the dark line, then the green over it.
        template <class F> void framing( int width, int height, int b, int dpi, F f )
        {
            const std::function<int( int )> px = [dpi]( int value ) { return MulDiv( value, dpi, 96 ); };
            // A band of the given thickness just outside the source.
            const std::function<void( int, int, bool )> ring = [&]( int inner, int outer, bool dark )
            {
                const int a = b - outer;
                const int z = b - inner;
                f( RECT{ a, a, width - a, z }, dark );
                f( RECT{ a, height - z, width - a, height - a }, dark );
                f( RECT{ a, a, z, height - a }, dark );
                f( RECT{ width - z, a, width - a, height - a }, dark );
            };
            ring( px( kLine ), px( kLine ) + px( kDark ), true );
            ring( 0, px( kLine ), false );
            const int heavy  = px( kHeavy );
            const int corner = px( kCorner );
            const int half   = px( kHalfBar );
            const int a      = b - heavy;
            for ( int right = 0; right < 2; ++right )
            {
                for ( int bottom = 0; bottom < 2; ++bottom )
                {
                    const int x = right ? width - b : a;
                    const int y = bottom ? height - b : a;
                    f( RECT{ right ? width - corner : a, y, right ? width - a : corner, y + heavy }, false );
                    f( RECT{ x, bottom ? height - corner : a, x + heavy, bottom ? height - a : corner }, false );
                }
            }
            for ( int side = 0; side < 2; ++side )
            {
                const int x = side ? width - b : a;
                const int y = side ? height - b : a;
                f( RECT{ width / 2 - half, y, width / 2 + half, y + heavy }, false );
                f( RECT{ x, height / 2 - half, x + heavy, height / 2 + half }, false );
            }
        }

    } // namespace

    void SourceFrame::create( HINSTANCE instance, HWND listener )
    {
        m_listener = listener;
        WNDCLASSEXW wc{ sizeof( wc ) };
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = wndProc;
        wc.hInstance     = instance;
        wc.hCursor       = LoadCursorW( nullptr, IDC_ARROW );
        wc.lpszClassName = L"crt-me.source";
        RegisterClassExW( &wc );
        m_hwnd = CreateWindowExW( WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, wc.lpszClassName, L"crt-me source", WS_POPUP, 0, 0, 100,
                                  100, nullptr, nullptr, instance, this );
        winrt::check_bool( m_hwnd != nullptr );
        winrt::check_bool( SetLayeredWindowAttributes( m_hwnd, 0, 255, LWA_ALPHA ) ); // a layered window shows nothing without
        winrt::check_bool( SetWindowDisplayAffinity( m_hwnd, WDA_EXCLUDEFROMCAPTURE ) );
    }

    void SourceFrame::show( bool visible )
    {
        ShowWindow( m_hwnd, visible ? SW_SHOWNA : SW_HIDE );
    }

    int SourceFrame::border() const
    {
        return MulDiv( kBorder, int( GetDpiForWindow( m_hwnd ) ), 96 );
    }

    RECT SourceFrame::sourceRect() const
    {
        RECT r;
        GetWindowRect( m_hwnd, &r );
        InflateRect( &r, -border(), -border() );
        return r;
    }

    void SourceFrame::place( int x, int y, int scale )
    {
        m_scale     = std::max( scale, 1 );
        m_exact     = false;
        const int b = border();
        SetWindowPos( m_hwnd, nullptr, x - b, y - b, m_signalWidth * m_scale + 2 * b, m_signalHeight * m_scale + 2 * b, SWP_NOZORDER | SWP_NOACTIVATE );
    }

    void SourceFrame::setArea( const RECT& source )
    {
        const RECT r = fitted( source );
        SetWindowPos( m_hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE );
    }

    void SourceFrame::setSignal( int width, int height )
    {
        if ( width == m_signalWidth && height == m_signalHeight )
        {
            return;
        }
        const RECT r   = sourceRect();
        m_signalWidth  = width;
        m_signalHeight = height;
        if ( !m_exact ) // a snapped area stays on its target
        {
            place( r.left, r.top, m_scale );
        }
    }

    void SourceFrame::aim( POINT at )
    {
        // Asking another program what is under the cursor takes a while.
        if ( GetTickCount64() - m_aimedWhen < 60 )
        {
            return;
        }
        m_aimedWhen = GetTickCount64();
        HWND window = nullptr;
        if ( const std::optional<RECT> target = snapTargetAt( at, &window ) )
        {
            m_aimed = window;
            setArea( *target );
        }
    }

    void SourceFrame::drop()
    {
        if ( !m_aimed )
        {
            return;
        }
        m_attached = m_aimed;
        m_aimed    = nullptr;
        PostMessageW( m_listener, kSnapped, 0, 0 );
    }

    // Resizing moves in whole multiples of the signal, anchored at the opposite side.
    void SourceFrame::snap( WPARAM edge, RECT& r )
    {
        m_exact             = false;
        const int  b        = 2 * border();
        const bool vertical = edge == WMSZ_TOP || edge == WMSZ_BOTTOM;
        const int  wanted   = vertical ? r.bottom - r.top - b : r.right - r.left - b;
        const int  unit     = vertical ? m_signalHeight : m_signalWidth;
        m_scale             = std::clamp( ( wanted + unit / 2 ) / unit, 1, 8 );
        const int width     = m_signalWidth * m_scale + b;
        const int height    = m_signalHeight * m_scale + b;

        if ( edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT )
        {
            r.left = r.right - width;
        }
        else
        {
            r.right = r.left + width;
        }
        if ( edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT )
        {
            r.top = r.bottom - height;
        }
        else
        {
            r.bottom = r.top + height;
        }
    }

    RECT SourceFrame::fitted( const RECT& target )
    {
        m_exact = true;
        RECT r  = target;
        InflateRect( &r, border(), border() );
        return r;
    }

    // Cuts the window down to what is drawn: only that exists for the mouse.
    void SourceFrame::shape()
    {
        RECT r;
        GetWindowRect( m_hwnd, &r );
        const int width  = r.right - r.left;
        const int height = r.bottom - r.top;
        // Moving keeps the shape. Setting it again makes Windows rebuild and repaint the window.
        if ( width == m_shaped.cx && height == m_shaped.cy )
        {
            return;
        }
        m_shaped   = { width, height };
        HRGN whole = CreateRectRgn( 0, 0, 0, 0 );
        framing( width, height, border(), int( GetDpiForWindow( m_hwnd ) ),
                 [whole]( const RECT& part, bool )
                 {
                     HRGN piece = CreateRectRgnIndirect( &part );
                     CombineRgn( whole, whole, piece, RGN_OR );
                     DeleteObject( piece );
                 } );
        SetWindowRgn( m_hwnd, whole, TRUE ); // the system now owns the region
    }

    void SourceFrame::setOpacity( int opacity )
    {
        if ( opacity == m_opacity )
        {
            return;
        }
        m_opacity = opacity;
        SetLayeredWindowAttributes( m_hwnd, 0, BYTE( opacity ), LWA_ALPHA );
    }

    void SourceFrame::paint()
    {
        PAINTSTRUCT ps;
        HDC         dc = BeginPaint( m_hwnd, &ps );
        RECT        client;
        GetClientRect( m_hwnd, &client );

        framing( client.right, client.bottom, border(), int( GetDpiForWindow( m_hwnd ) ),
                 [dc]( const RECT& part, bool dark ) { fill( dc, part, dark ? RGB( 0, 0, 0 ) : kGreen ); } );
        EndPaint( m_hwnd, &ps );
    }

    int SourceFrame::zoneAt( POINT p ) const
    {
        RECT r;
        GetWindowRect( m_hwnd, &r );
        const int  c      = MulDiv( kCorner, int( GetDpiForWindow( m_hwnd ) ), 96 );
        const bool left   = p.x < r.left + c;
        const bool right  = p.x >= r.right - c;
        const bool top    = p.y < r.top + c;
        const bool bottom = p.y >= r.bottom - c;
        if ( top && left )
        {
            return HTTOPLEFT;
        }
        if ( top && right )
        {
            return HTTOPRIGHT;
        }
        if ( bottom && left )
        {
            return HTBOTTOMLEFT;
        }
        if ( bottom && right )
        {
            return HTBOTTOMRIGHT;
        }
        return HTCAPTION; // the rest of the border moves the frame
    }

    void SourceFrame::hold()
    {
        GetCursorPos( &m_heldFrom );
        GetWindowRect( m_hwnd, &m_heldRect );
        m_held            = zoneAt( m_heldFrom );
        m_scaleBeforeDrag = m_scale;
        m_exactBeforeDrag = m_exact;
        m_drag.press( m_hwnd, m_heldFrom );
        SetCapture( m_hwnd );
        SendMessageW( m_listener, kDragging, 1, 0 );
    }

    void SourceFrame::dragHeld()
    {
        POINT cursor{};
        GetCursorPos( &cursor );
        const int dx = cursor.x - m_heldFrom.x;
        const int dy = cursor.y - m_heldFrom.y;
        RECT      r  = m_heldRect;
        if ( m_held == HTCAPTION )
        {
            OffsetRect( &r, dx, dy );
            m_scale = m_scaleBeforeDrag;
            m_exact = m_exactBeforeDrag;
            m_drag.moving( m_hwnd, r, [this]( const RECT& target ) { return fitted( target ); } );
        }
        else
        {
            const bool left = m_held == HTTOPLEFT || m_held == HTBOTTOMLEFT;
            const bool top  = m_held == HTTOPLEFT || m_held == HTTOPRIGHT;
            ( left ? r.left : r.right ) += dx;
            ( top ? r.top : r.bottom ) += dy;
            snap( top ? ( left ? WMSZ_TOPLEFT : WMSZ_TOPRIGHT ) : ( left ? WMSZ_BOTTOMLEFT : WMSZ_BOTTOMRIGHT ), r );
        }
        SetWindowPos( m_hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE );
    }

    void SourceFrame::release()
    {
        if ( !m_held )
        {
            return;
        }
        m_held = 0; // first: releasing the capture calls back here
        RECT now;
        GetWindowRect( m_hwnd, &now );
        if ( m_drag.snapped() )
        {
            m_attached = m_drag.window();
        }
        else if ( !EqualRect( &now, &m_heldRect ) )
        {
            m_attached = nullptr; // a click alone changes nothing
        }
        if ( m_drag.snapped() )
        {
            PostMessageW( m_listener, kSnapped, 0, 0 );
        }
        m_drag.end( m_hwnd );
        ReleaseCapture();
        SendMessageW( m_listener, kDragging, 0, 0 );
    }

    LRESULT SourceFrame::handle( UINT message, WPARAM wparam, LPARAM lparam )
    {
        switch ( message )
        {
        case WM_PAINT:
            paint();
            return 0;
        case WM_NCHITTEST:
            return HTCLIENT; // never a "title bar" or sizing border
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_SETCURSOR:
        {
            POINT cursor{};
            GetCursorPos( &cursor );
            const int zone = m_held ? m_held : zoneAt( cursor );
            SetCursor( LoadCursorW( nullptr, zone == HTCAPTION ? IDC_SIZEALL : zone == HTTOPLEFT || zone == HTBOTTOMRIGHT ? IDC_SIZENWSE : IDC_SIZENESW ) );
            return TRUE;
        }
        case WM_GETMINMAXINFO:
        {
            // Small enough for any snapped target; resizing by hand has its own minimum.
            const int smallest                                      = m_hwnd ? 2 * border() + 16 : 16;
            reinterpret_cast<MINMAXINFO*>( lparam )->ptMinTrackSize = { smallest, smallest };
            return 0;
        }
        case WM_LBUTTONDOWN:
            hold();
            return 0;
        case WM_MOUSEMOVE:
            if ( m_held )
            {
                dragHeld();
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            release();
            return 0;
        case WM_WINDOWPOSCHANGED:
            shape();
            SendMessageW( m_listener, kChanged, 0, 0 );
            break;
        }
        return DefWindowProcW( m_hwnd, message, wparam, lparam );
    }

    LRESULT CALLBACK SourceFrame::wndProc( HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam )
    {
        if ( message == WM_NCCREATE )
        {
            SourceFrame* self = static_cast<SourceFrame*>( reinterpret_cast<CREATESTRUCTW*>( lparam )->lpCreateParams );
            self->m_hwnd = hwnd;
            SetWindowLongPtrW( hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>( self ) );
        }
        SourceFrame* self = reinterpret_cast<SourceFrame*>( GetWindowLongPtrW( hwnd, GWLP_USERDATA ) );
        return self ? self->handle( message, wparam, lparam ) : DefWindowProcW( hwnd, message, wparam, lparam );
    }

} // namespace crt
