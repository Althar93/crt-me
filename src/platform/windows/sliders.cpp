// Sliders, opened from the tray menu: a menu cannot hold one.
#include "platform/windows/app.h"

#include <commctrl.h>

#include <cmath>
#include <cwchar>
#include <functional>

namespace crt
{
    namespace overlay
    {

        namespace
        {

            struct Slider
            {
                int                           m_low;
                int                           m_high;
                int                           m_page;
                int                           m_tick;
                int                           m_usual; // usual: where Reset puts it
                std::function<int()>          m_read;
                std::function<void( int )>    m_write;
                std::function<std::wstring()> m_describe;
                HWND                          m_bar   = nullptr;
                HWND                          m_label = nullptr;
            };

            constexpr int kRow   = 68; // height of a slider with its label, at 100% scaling
            constexpr int kReset = 1;

            HWND                window = nullptr;
            std::vector<Slider> sliders;

            LRESULT CALLBACK proc( HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam )
            {
                switch ( message )
                {
                case WM_COMMAND:
                    if ( LOWORD( wparam ) != kReset )
                    {
                        break;
                    }
                    for ( const Slider& slider : sliders )
                    {
                        SendMessageW( slider.m_bar, TBM_SETPOS, TRUE, slider.m_usual );
                        slider.m_write( slider.m_usual );
                        SetWindowTextW( slider.m_label, slider.m_describe().c_str() );
                    }
                    redraw();
                    return 0;
                case WM_HSCROLL:
                    for ( const Slider& slider : sliders )
                    {
                        if ( slider.m_bar == reinterpret_cast<HWND>( lparam ) )
                        {
                            slider.m_write( int( SendMessageW( slider.m_bar, TBM_GETPOS, 0, 0 ) ) );
                            SetWindowTextW( slider.m_label, slider.m_describe().c_str() );
                            redraw();
                        }
                    }
                    return 0;
                case WM_ACTIVATE: // gone as soon as something else is clicked
                    if ( LOWORD( wparam ) == WA_INACTIVE )
                    {
                        PostMessageW( hwnd, WM_CLOSE, 0, 0 );
                    }
                    break;
                case WM_CLOSE:
                    // Closed from itself, not by a click elsewhere: the output it was adjusting stays up, as
                    // if selected, and the focus goes back.
                    if ( GetForegroundWindow() == hwnd )
                    {
                        if ( IsWindow( app.m_lastOther ) )
                        {
                            SetForegroundWindow( app.m_lastOther );
                        }
                        selectOutput();
                    }
                    break;
                case WM_DESTROY:
                    window = nullptr;
                    return 0;
                }
                return DefWindowProcW( hwnd, message, wparam, lparam );
            }

            void open( const wchar_t* title, std::vector<Slider> wanted )
            {
                if ( window )
                {
                    DestroyWindow( window );
                }
                sliders = std::move( wanted );

                const HINSTANCE   instance   = GetModuleHandleW( nullptr );
                static const bool registered = [instance]
                {
                    const INITCOMMONCONTROLSEX controls{ sizeof( controls ), ICC_BAR_CLASSES };
                    InitCommonControlsEx( &controls );
                    WNDCLASSEXW wc{ sizeof( wc ) };
                    wc.lpfnWndProc   = proc;
                    wc.hInstance     = instance;
                    wc.hCursor       = LoadCursorW( nullptr, IDC_ARROW );
                    wc.hbrBackground = reinterpret_cast<HBRUSH>( COLOR_BTNFACE + 1 );
                    wc.lpszClassName = L"crt-me sliders";
                    return RegisterClassExW( &wc ) != 0;
                }();
                if ( !registered )
                {
                    return;
                }

                // By the pointer, which is where the menu was, and wholly on that monitor.
                const int width  = scaled( 360 );
                const int height = scaled( 80 + kRow * int( sliders.size() ) );
                POINT     at;
                GetCursorPos( &at );
                MONITORINFO monitor{ sizeof( monitor ) };
                GetMonitorInfoW( MonitorFromPoint( at, MONITOR_DEFAULTTONEAREST ), &monitor );
                const RECT& work = monitor.rcWork;
                window =
                    CreateWindowExW( WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"crt-me sliders", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                                     std::clamp<LONG>( at.x - width / 2, work.left, work.right - width ),
                                     std::clamp<LONG>( at.y - height, work.top, work.bottom - height ), width, height, nullptr, nullptr, instance, nullptr );
                if ( !window )
                {
                    return;
                }
                // Like the output, it must not be part of what is captured.
                SetWindowDisplayAffinity( window, WDA_EXCLUDEFROMCAPTURE );
                RECT inside;
                GetClientRect( window, &inside );
                for ( size_t i = 0; i < sliders.size(); ++i )
                {
                    Slider&   slider = sliders[i];
                    const int top    = scaled( kRow * int( i ) );
                    slider.m_label   = CreateWindowExW( 0, L"STATIC", slider.m_describe().c_str(), WS_CHILD | WS_VISIBLE | SS_CENTER, 0, top + scaled( 8 ),
                                                        inside.right, scaled( 20 ), window, nullptr, instance, nullptr );
                    slider.m_bar     = CreateWindowExW( 0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_AUTOTICKS, scaled( 8 ),
                                                        top + scaled( 30 ), inside.right - scaled( 16 ), scaled( 36 ), window, nullptr, instance, nullptr );
                    SendMessageW( slider.m_label, WM_SETFONT, reinterpret_cast<WPARAM>( GetStockObject( DEFAULT_GUI_FONT ) ), FALSE );
                    SendMessageW( slider.m_bar, TBM_SETRANGEMIN, FALSE, slider.m_low ); // one by one: a range may go below 0
                    SendMessageW( slider.m_bar, TBM_SETRANGEMAX, FALSE, slider.m_high );
                    SendMessageW( slider.m_bar, TBM_SETTICFREQ, slider.m_tick, 0 );
                    SendMessageW( slider.m_bar, TBM_SETPAGESIZE, 0, slider.m_page );
                    SendMessageW( slider.m_bar, TBM_SETPOS, TRUE, slider.m_read() );
                }
                const HWND reset = CreateWindowExW( 0, L"BUTTON", L"Reset to default", WS_CHILD | WS_VISIBLE | WS_TABSTOP, ( inside.right - scaled( 130 ) ) / 2,
                                                    scaled( kRow * int( sliders.size() ) + 8 ), scaled( 130 ), scaled( 26 ), window,
                                                    reinterpret_cast<HMENU>( INT_PTR( kReset ) ), instance, nullptr );
                SendMessageW( reset, WM_SETFONT, reinterpret_cast<WPARAM>( GetStockObject( DEFAULT_GUI_FONT ) ), FALSE );
                ShowWindow( window, SW_SHOW );
                SetForegroundWindow( window );
                SetFocus( sliders.front().m_bar );
                updateRaise(); // now, not on the next tick
                redraw();
            }

        } // namespace

        HWND slidersWindow()
        {
            return window;
        }

        void showExposureSlider()
        {
            constexpr int kStops   = 16;
            constexpr int kPerStop = 10; // either way; slider positions
            const int     usual    = int( std::lround( std::log2( crt::Settings{}.m_toneExposure ) * kPerStop ) );
            open( L"CRT-me: brightness", { { -kStops * kPerStop, kStops * kPerStop, kPerStop, 4 * kPerStop, usual,
                                             [] { return int( std::lround( std::log2( app.m_settings.m_toneExposure ) * kPerStop ) ); },
                                             []( int position ) { app.m_settings.m_toneExposure = std::exp2( float( position ) / kPerStop ); },
                                             []
                                             {
                                                 wchar_t text[64];
                                                 swprintf_s( text, L"Exposure %+.1f stops (\u00d7%.4g)", std::log2( app.m_settings.m_toneExposure ),
                                                             app.m_settings.m_toneExposure );
                                                 return std::wstring( text );
                                             } } } );
        }

        void showDriveSliders()
        {
            std::vector<Slider>  wanted;
            const wchar_t* const names[]{ L"Red", L"Green", L"Blue" };
            wanted.push_back( { 50, 150, 5, 25, 100, [] { return app.m_settings.m_contrast; }, []( int percent ) { app.m_settings.m_contrast = percent; },
                                [] { return L"Contrast " + std::to_wstring( app.m_settings.m_contrast ) + L"%"; } } );
            wanted.push_back( { 0, 200, 5, 25, 100, [] { return app.m_settings.m_colour; }, []( int percent ) { app.m_settings.m_colour = percent; },
                                [] { return L"Colour " + std::to_wstring( app.m_settings.m_colour ) + L"% (not on RGB)"; } } );
            wanted.push_back( { -45, 45, 5, 15, 0, [] { return app.m_settings.m_tint; }, []( int degrees ) { app.m_settings.m_tint = degrees; },
                                [] { return L"Tint " + std::to_wstring( app.m_settings.m_tint ) + L"\u00B0 (NTSC)"; } } );
            for ( int gun = 0; gun < 3; ++gun )
            {
                wanted.push_back( { 50, 150, 5, 25, 100, [gun] { return app.m_settings.m_drive[gun]; },
                                    [gun]( int percent ) { app.m_settings.m_drive[gun] = percent; }, [gun, name = names[gun]]
                                    { return std::wstring( name ) + L" drive " + std::to_wstring( app.m_settings.m_drive[gun] ) + L"%"; } } );
            }
            open( L"CRT-me: picture controls and drive", std::move( wanted ) );
        }

    } // namespace overlay
} // namespace crt
