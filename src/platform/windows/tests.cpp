// The checks and measurements run from the command line.
#include "platform/windows/app.h"

#include <functional>
#include "core/chroma.h"

namespace crt
{
    namespace overlay
    {

        namespace
        {

            void sendLeftButton( bool down )
            {
                const bool swapped = GetSystemMetrics( SM_SWAPBUTTON ) != 0;
                INPUT      input{};
                input.type       = INPUT_MOUSE;
                input.mi.dwFlags = down ? ( swapped ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN ) : ( swapped ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP );
                SendInput( 1, &input, sizeof( input ) );
            }

            void sendShift( bool down )
            {
                INPUT input{};
                input.type       = INPUT_KEYBOARD;
                input.ki.wVk     = VK_SHIFT;
                input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
                SendInput( 1, &input, sizeof( input ) );
            }

            // Drags with the real mouse. Presses only if our own window is what would receive the click.
            bool drag( HWND window, POINT from, int dx, int dy, bool shift = false )
            {
                SetCursorPos( from.x, from.y );
                Sleep( 300 );
                if ( WindowFromPoint( from ) != window )
                {
                    return false;
                }
                sendLeftButton( true );
                Sleep( 100 );
                if ( shift )
                {
                    sendShift( true );
                }
                Sleep( 50 );
                for ( int step = 1; step <= 10; ++step )
                {
                    SetCursorPos( from.x + dx * step / 10, from.y + dy * step / 10 );
                    Sleep( 30 );
                }
                sendLeftButton( false );
                Sleep( 400 );
                if ( shift )
                {
                    sendShift( false );
                }
                return true;
            }

            // Moves by the grip, then widens by the right edge, without the hotkey.
            void dragTest( bool& moved, bool& resized )
            {
                std::atomic<bool> done = false;
                std::thread       mouse(
                    [&]
                    {
                        POINT original;
                        GetCursorPos( &original );
                        RECT before;
                        RECT after;

                        GetWindowRect( app.m_hwnd, &before );
                        const POINT grip{ ( before.left + before.right ) / 2, before.top + scaled( ( kGripTop + kGripBottom ) / 2 ) };
                        const bool  gripped = drag( app.m_hwnd, grip, -80, 50 );
                        GetWindowRect( app.m_hwnd, &after );
                        moved = gripped && std::abs( after.left - before.left + 80 ) <= 2 && std::abs( after.top - before.top - 50 ) <= 2 &&
                                after.right - after.left == before.right - before.left;

                        GetWindowRect( app.m_hwnd, &before );
                        const POINT edge{ before.right - scaled( kGrabBand ) / 2, ( before.top + before.bottom ) / 2 };
                        const bool  grabbed = drag( app.m_hwnd, edge, 80, 0 );
                        GetWindowRect( app.m_hwnd, &after );
                        const int width = after.right - after.left;
                        resized         = grabbed && std::abs( width - ( before.right - before.left ) - 80 ) <= 2 &&
                                          std::abs( after.bottom - after.top - MulDiv( width, 3, 4 ) ) <= 1;

                        SetCursorPos( original.x, original.y );
                        done = true;
                    } );
                // Keep pumping: the drags are handled on this thread.
                while ( !done )
                {
                    run( 100 );
                }
                mouse.join();
            }

            // The green frame: clicks pass through its inside, it drags by the border, it resizes in
            // whole multiples, and the output window stays put.
            void framesTest( bool& through, bool& moved, bool& snapped )
            {
                setSeparateFrames( true );
                app.m_source.place( 100, 100, 1 );
                run( 500 );
                RECT output;
                GetWindowRect( app.m_hwnd, &output );

                std::atomic<bool> done = false;
                std::thread       mouse(
                    [&]
                    {
                        POINT original;
                        GetCursorPos( &original );
                        const HWND frame  = app.m_source.hwnd();
                        const RECT before = app.m_source.sourceRect();
                        const int  width  = before.right - before.left;
                        const int  b      = app.m_source.border();
                        through           = WindowFromPoint( { ( before.left + before.right ) / 2, ( before.top + before.bottom ) / 2 } ) != frame;

                        const bool dragged = drag( frame, { ( before.left + before.right ) / 2, before.top - b / 2 }, 60, 40 );
                        RECT       after   = app.m_source.sourceRect();
                        moved              = dragged && std::abs( after.left - before.left - 60 ) <= 2 && std::abs( after.top - before.top - 40 ) <= 2;

                        const bool pulled = drag( frame, { after.right + b / 2, after.bottom + b / 2 }, width - 20, 0 );
                        after             = app.m_source.sourceRect();
                        snapped           = pulled && after.right - after.left == 2 * width && app.m_source.scale() == 2;

                        SetCursorPos( original.x, original.y );
                        done = true;
                    } );
                while ( !done )
                {
                    run( 100 );
                }
                mouse.join();

                RECT unchanged;
                GetWindowRect( app.m_hwnd, &unchanged );
                moved = moved && EqualRect( &output, &unchanged );
                setSeparateFrames( false );
            }

            // A test picture of 240 x 200 pixels, each drawn 4 x 4.
            LRESULT CALLBACK enlargedPixels( HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam )
            {
                if ( message != WM_PAINT )
                {
                    return DefWindowProcW( hwnd, message, wparam, lparam );
                }
                PAINTSTRUCT ps;
                HDC         dc    = BeginPaint( hwnd, &ps );
                unsigned    state = 1;
                for ( int y = 0; y < 200; ++y )
                {
                    for ( int x = 0; x < 240; ++x )
                    {
                        state = state * 1103515245u + 12345u;
                        SetDCBrushColor( dc, ( state & 0x10000 ) ? RGB( 230, 230, 230 ) : RGB( 30, 60, 90 ) );
                        const RECT cell{ x * 4, y * 4, x * 4 + 4, y * 4 + 4 };
                        FillRect( dc, &cell, static_cast<HBRUSH>( GetStockObject( DC_BRUSH ) ) );
                    }
                }
                EndPaint( hwnd, &ps );
                return 0;
            }

            // Shift-drags both frames onto a window and checks where they land.
            std::string snapNote; // where the output ended up, for the report

            void snapDragTest( bool& outputSnapped, bool& sourceSnapped, bool& pixelsMatched )
            {
                const HINSTANCE instance = GetModuleHandleW( nullptr );
                WNDCLASSEXW     wc{ sizeof( wc ) };
                wc.lpfnWndProc   = enlargedPixels;
                wc.hInstance     = instance;
                wc.lpszClassName = L"snap-test-target";
                RegisterClassExW( &wc );
                RECT frame{ 0, 0, 960, 800 };
                AdjustWindowRectExForDpi( &frame, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_TOPMOST, GetDpiForWindow( app.m_hwnd ) );
                HWND target = CreateWindowExW( WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"snap test", WS_OVERLAPPEDWINDOW, 200, 200,
                                               frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr, instance, nullptr );
                if ( !target )
                {
                    return;
                }
                ShowWindow( target, SW_SHOWNOACTIVATE );
                RECT client;
                GetClientRect( target, &client );
                MapWindowPoints( target, nullptr, reinterpret_cast<POINT*>( &client ), 2 );
                const POINT middle{ ( client.left + client.right ) / 2, ( client.top + client.bottom ) / 2 };

                const std::function<bool( HWND, POINT )> dragOnto = [&]( HWND window, POINT from )
                {
                    std::atomic<bool> done    = false;
                    bool              dragged = false;
                    std::thread       mouse(
                        [&]
                        {
                            POINT original;
                            GetCursorPos( &original );
                            dragged = drag( window, from, middle.x - from.x, middle.y - from.y, true );
                            SetCursorPos( original.x, original.y );
                            done = true;
                        } );
                    while ( !done )
                    {
                        run( 100 );
                    }
                    mouse.join();
                    return dragged;
                };

                SetWindowPos( app.m_hwnd, HWND_TOPMOST, 1800, 300, 640, 480, SWP_NOACTIVATE );
                run( 500 );
                RECT output;
                GetWindowRect( app.m_hwnd, &output );
                bool dragged = dragOnto( app.m_hwnd, { ( output.left + output.right ) / 2, output.top + scaled( ( kGripTop + kGripBottom ) / 2 ) } );
                GetWindowRect( app.m_hwnd, &output );
                outputSnapped = dragged && EqualRect( &output, &client );
                snapNote      = "dragged=" + std::to_string( dragged ) + " output=" + std::to_string( output.left ) + "," + std::to_string( output.top ) + " " +
                                std::to_string( output.right - output.left ) + "x" + std::to_string( output.bottom - output.top ) +
                                " wanted=" + std::to_string( client.left ) + "," + std::to_string( client.top ) + " " +
                                std::to_string( client.right - client.left ) + "x" + std::to_string( client.bottom - client.top );

                // Move the output clear, then do the same with the green frame.
                SetWindowPos( app.m_hwnd, nullptr, 2400, 900, 400, 300, SWP_NOZORDER | SWP_NOACTIVATE );
                setSeparateFrames( true );
                app.m_source.place( 1800, 300, 1 );
                run( 500 );
                RECT before       = app.m_source.sourceRect();
                dragged           = dragOnto( app.m_source.hwnd(), { ( before.left + before.right ) / 2, before.top - app.m_source.border() / 2 } );
                const RECT source = app.m_source.sourceRect();
                sourceSnapped     = dragged && EqualRect( &source, &client );
                pixelsMatched     = app.m_detectedScale == 4 && app.m_settings.m_signalWidth == 240 && app.m_settings.m_signalHeight == 200;
                forgetDetection();
                setSeparateFrames( false );
                DestroyWindow( target );
            }

            // A small window behind the overlay that changes every so many screen refreshes, so that there
            // is a new frame to capture, as with a game (1) or a video at half the rate (2). The two greys
            // are close: it is not seen to flash.
            void changeSource( RECT at, int every, const std::atomic<bool>& stop )
            {
                WNDCLASSEXW wc{ sizeof( wc ) };
                wc.lpfnWndProc   = DefWindowProcW;
                wc.hInstance     = GetModuleHandleW( nullptr );
                wc.lpszClassName = L"crt-me.bench-source";
                RegisterClassExW( &wc );
                HWND window = CreateWindowExW( WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP | WS_VISIBLE, at.left,
                                               at.top, at.right - at.left, at.bottom - at.top, nullptr, nullptr, wc.hInstance, nullptr );
                if ( !window )
                {
                    return;
                }
                SetWindowPos( app.m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS );
                HBRUSH brushes[]{ CreateSolidBrush( RGB( 100, 100, 100 ) ), CreateSolidBrush( RGB( 104, 104, 104 ) ) };
                for ( int i = 0; !stop; ++i )
                {
                    MSG msg;
                    while ( PeekMessageW( &msg, nullptr, 0, 0, PM_REMOVE ) )
                    {
                        DispatchMessageW( &msg );
                    }
                    HDC  dc = GetDC( window );
                    RECT client;
                    GetClientRect( window, &client );
                    FillRect( dc, &client, brushes[i & 1] );
                    ReleaseDC( window, dc );
                    for ( int refresh = 0; refresh < every; ++refresh )
                    {
                        DwmFlush();
                    }
                }
                for ( HBRUSH brush : brushes )
                {
                    DeleteObject( brush );
                }
                DestroyWindow( window );
            }

            double processCpuSeconds()
            {
                FILETIME created;
                FILETIME exited;
                FILETIME kernel;
                FILETIME user;
                GetProcessTimes( GetCurrentProcess(), &created, &exited, &kernel, &user );
                const std::function<double( FILETIME )> value = []( FILETIME t )
                { return double( ( ULONGLONG( t.dwHighDateTime ) << 32 ) | t.dwLowDateTime ) * 1e-7; };
                return value( kernel ) + value( user );
            }

            // "median / 95th percentile" in milliseconds of one stage, over the frames that reached the screen.
            template <class Stage> std::string spread( const std::vector<Sample>& samples, Stage stage )
            {
                std::vector<double> ms;
                for ( const Sample& sample : samples )
                {
                    if ( sample.m_shown > 0 )
                    {
                        ms.push_back( 1000.0 * stage( sample ) );
                    }
                }
                if ( ms.empty() )
                {
                    return "no data";
                }
                std::sort( ms.begin(), ms.end() );
                double total = 0;
                for ( double value : ms )
                {
                    total += value;
                }
                char text[96];
                sprintf_s( text, "%6.2f / %6.2f  mean %6.2f  (%zu frames)", ms[ms.size() / 2], ms[ms.size() * 95 / 100], total / double( ms.size() ),
                           ms.size() );
                return text;
            }

            // Clicks and drags a frame with the real mouse while another window has the keyboard.
            void clickAndDrag( FILE* report, const char* name, HWND frame, POINT at, HWND other )
            {
                SetForegroundWindow( other );
                run( 300 );
                const bool hadFocus = GetForegroundWindow() == other;
                RECT       before;
                RECT       after;
                GetWindowRect( frame, &before );
                SetCursorPos( at.x, at.y );
                run( 100 );
                sendLeftButton( true );
                run( 200 );
                const bool keptOnPress = GetForegroundWindow() == other;
                for ( int i = 1; i <= 8; ++i )
                {
                    SetCursorPos( at.x + i * 5, at.y + i * 4 );
                    run( 30 );
                }
                sendLeftButton( false );
                run( 500 );
                GetWindowRect( frame, &after );
                fprintf( report, "%s: other_had_focus=%d focus_kept_on_press=%d focus_kept_after_drag=%d moved=%ld,%ld resized=%ld,%ld selected=%d\n", name,
                         hadFocus ? 1 : 0, keptOnPress ? 1 : 0, GetForegroundWindow() == other ? 1 : 0, after.left - before.left, after.top - before.top,
                         ( after.right - after.left ) - ( before.right - before.left ), ( after.bottom - after.top ) - ( before.bottom - before.top ),
                         app.m_selected ? 1 : 0 );
            }

        } // namespace

        // Checks that a saved unit file is taken up while the program runs, and that a broken one is
        // not. Touches neither mouse nor keyboard: crt-me --unittest report.txt
        int unitTest( const std::wstring& reportPath )
        {
            FILE* report = nullptr;
            if ( _wfopen_s( &report, reportPath.c_str(), L"w" ) != 0 || !report )
            {
                return 2;
            }
            const std::wstring          file  = L"zz-unit-test.json";
            const std::filesystem::path path  = unitsFolder() / file;
            const std::function<void( const char* )> write = [&path]( const char* text ) { std::ofstream( path, std::ios::binary | std::ios::trunc ) << text; };
            write( R"({"name": "test", "mask": {"type": "grille", "pitchMm": 0.8}, "inputs": ["rf"]})" );
            chooseUnit( file );
            run( 500 );
            const bool chosen = app.m_tube.m_mask == crt::Mask::Grille && app.m_settings.m_connection == crt::Connection::Rf;
            run( 1100 );
            write( R"({"name": "test", "mask": {"type": "dot", "pitchMm": 0.5}})" );
            run( 2500 );
            const bool reloaded = app.m_tube.m_mask == crt::Mask::Dot && app.m_tube.m_triadPitchMm == 0.5f;
            write( R"({"name": "test", "mask": {"type": )" );
            run( 2500 );
            const bool kept = app.m_tube.m_mask == crt::Mask::Dot;
            chooseUnit( kBuiltInUnit );
            const bool      genericAgain = app.m_tube.m_mask == crt::Mask::Slot;
            std::error_code ignored;
            std::filesystem::remove( path, ignored );
            // The yellow frame shows when the frames are separated and is gone a few seconds later,
            // wherever the pointer is.
            app.m_ignorePointer = true;
            setSeparateFrames( true );
            run( 300 );
            const float shown = app.m_outputFrame;
            app.m_introUntil  = 0;
            run( 2600 );
            const float later = app.m_outputFrame;
            setSeparateFrames( false );
            // The About card goes up and comes down (Esc or a click would take it down sooner).
            showAbout( true );
            run( 300 );
            const bool aboutUp = app.m_aboutSince != 0;
            showAbout( false );
            run( 100 );
            // With true size off, a double-click fills the screen in the same shape; another puts it back.
            // (With it on, the set stays its real size: see true_size_full_screen below.)
            const bool trueSizeWas = app.m_trueSize;
            app.m_trueSize         = false;
            RECT before;
            RECT full;
            RECT back;
            GetWindowRect( app.m_hwnd, &before );
            toggleFullscreen();
            GetWindowRect( app.m_hwnd, &full );
            toggleFullscreen();
            GetWindowRect( app.m_hwnd, &back );
            app.m_trueSize = trueSizeWas;
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( MonitorFromRect( &full, MONITOR_DEFAULTTONEAREST ), &info );
            const bool filled =
                full.bottom - full.top == info.rcMonitor.bottom - info.rcMonitor.top || full.right - full.left == info.rcMonitor.right - info.rcMonitor.left;
            const bool restored = EqualRect( &before, &back ) != FALSE;
            fprintf( report, "fills_screen=%d\nrestored=%d\n", filled, restored );
            bool pass = chosen && reloaded && kept && genericAgain && shown == 1.0f && later == 0.0f && aboutUp && filled && restored;
            // A matching set takes the shape of the source: the green frame's with separate frames, and
            // otherwise whatever the window is made. The generic set puts the window back to 4:3.
            const std::function<double()> shapeNow = []
            {
                RECT r;
                GetWindowRect( app.m_hwnd, &r );
                return double( r.right - r.left ) / ( r.bottom - r.top );
            };
            const std::function<double()> screenShape = [] { return double( app.m_tube.m_widthMm ) / app.m_tube.m_heightMm; };
            app.m_lockAspect = true;
            setSeparateFrames( true );
            chooseUnit( L"default.json" );
            app.m_source.setArea( { 100, 100, 100 + 640, 100 + 360 } );
            run( 300 );
            const bool wide = std::abs( shapeNow() - 16.0 / 9.0 ) < 0.01 && std::abs( screenShape() - 16.0 / 9.0 ) < 0.01;
            app.m_source.setArea( { 100, 100, 100 + 400, 100 + 500 } );
            run( 300 );
            const bool tall = std::abs( shapeNow() - 0.8 ) < 0.01 && std::abs( screenShape() - 0.8 ) < 0.01;
            setSeparateFrames( false );
            SetWindowPos( app.m_hwnd, nullptr, 0, 0, 900, 450, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );
            run( 300 );
            const bool free = std::abs( screenShape() - 2.0 ) < 0.01 && std::abs( shapeNow() - 2.0 ) < 0.01;
            toggleFullscreen();
            app.m_introUntil  = 0;
            app.m_cursorMoved = 0;
            run( 3000 );
            RECT whole;
            GetWindowRect( app.m_hwnd, &whole );
            MONITORINFO screen{ sizeof( screen ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &screen );
            const bool filter = EqualRect( &whole, &screen.rcMonitor ) && app.m_dimNow == 0 && !cursorIdle();
            toggleFullscreen();
            fprintf( report, "filters_whole_screen=%d\n", filter );
            pass = pass && filter;
            chooseUnit( kBuiltInUnit );
            const bool narrow = std::abs( shapeNow() - 4.0 / 3.0 ) < 0.01;
            fprintf( report, "follows_green_frame=%d\nfollows_window=%d\nshape_restored=%d\n", wide && tall, free, narrow );
            pass = pass && wide && tall && free && narrow;
            // The monitor button goes through every set and comes round to the default, naming each.
            chooseUnit( kDefaultUnit );
            int sets = 0;
            do
            {
                nextUnit();
                ++sets;
            } while ( app.m_unitFile != kDefaultUnit && sets < 50 );
            const bool named = app.m_captionUntil != 0;
            run( 2600 );
            const bool cycled = sets == 6 && app.m_tube.m_mask == crt::Mask::Slot && named && app.m_captionUntil == 0;
            fprintf( report, "sets_cycled=%d\ncycle_and_name=%d\n", sets, cycled );
            pass = pass && cycled;
            // Reset puts changed settings and the default set back.
            app.m_settings.m_room = 2;
            app.m_lockAspect      = false;
            resetSettings();
            run( 100 );
            const bool reset = app.m_settings.m_room == 0 && app.m_lockAspect && !app.m_separateFrames && app.m_unitFile == kDefaultUnit;
            chooseUnit( kBuiltInUnit ); // what follows is about a set that keeps its shape
            fprintf( report, "reset_to_default=%d\n", reset );
            pass = pass && reset;
            // Full screen, the surround goes black at once, though the pointer is in use.
            toggleFullscreen();
            app.m_introUntil  = 0;
            app.m_cursorMoved = GetTickCount64();
            run( 2000 );
            const bool blacked = app.m_dimNow == float( app.m_fullDimPercent ) && IsWindowVisible( app.m_dim );
            app.m_cursorMoved  = 0;
            run( 3000 );
            // So is the frame when the pointer is left at the screen's edge.
            POINT pointerWas{};
            GetCursorPos( &pointerWas );
            RECT screenful;
            GetWindowRect( app.m_hwnd, &screenful );
            app.m_ignorePointer = false;
            SetCursorPos( screenful.left + 2, ( screenful.top + screenful.bottom ) / 2 );
            run( 5000 );
            const bool fadesAtEdge = app.m_outputFrame == 0 && app.m_outline == 0;
            // The magnifying glass lies under the pointer only while it is out.
            SetCursorPos( ( screenful.left + screenful.right ) / 2, ( screenful.top + screenful.bottom ) / 2 );
            app.m_magnify = true;
            run( 300 );
            const bool magnified = app.m_lens[2] > 0 && app.m_lens[0] == float( ( screenful.right - screenful.left ) / 2 );
            app.m_magnify        = false;
            run( 300 );
            const bool put      = app.m_lens[2] == 0;
            app.m_ignorePointer = true;
            SetCursorPos( pointerWas.x, pointerWas.y );
            fprintf( report, "fades_with_pointer_at_edge=%d\nmagnifier_follows=%d\n", fadesAtEdge, magnified && put );
            pass              = pass && fadesAtEdge && magnified && put;
            app.m_cursorMoved = GetTickCount64();
            run( 600 );
            const bool stayed = app.m_dimNow == float( app.m_fullDimPercent ) && IsWindowVisible( app.m_dim );
            // The black takes the mouse; the picture lets it through to what is beneath.
            RECT around;
            GetWindowRect( app.m_hwnd, &around );
            const POINT onBlack{ around.left > app.m_dimOver.left ? app.m_dimOver.left + 2 : ( around.left + around.right ) / 2,
                                 around.left > app.m_dimOver.left ? ( around.top + around.bottom ) / 2 : app.m_dimOver.top + 2 };
            SetCursorPos( onBlack.x, onBlack.y );
            run( 300 );
            const bool caught = WindowFromPoint( onBlack ) == app.m_dim;
            const POINT onPicture{ ( around.left + around.right ) / 2, ( around.top + around.bottom ) / 2 };
            SetCursorPos( onPicture.x, onPicture.y );
            run( 300 );
            const bool passed = WindowFromPoint( onPicture ) != app.m_dim;
            SetCursorPos( pointerWas.x, pointerWas.y );
            // Minimised, nothing is darkened, however long it is left.
            app.m_cursorMoved = 0;
            run( 2500 );
            ShowWindow( app.m_hwnd, SW_SHOWMINNOACTIVE );
            run( 300 );
            const bool clear = app.m_dimNow == 0 && !IsWindowVisible( app.m_dim );
            const bool rests = !app.m_capture.running();
            ShowWindow( app.m_hwnd, SW_SHOWNOACTIVATE );
            run( 300 );
            fprintf( report, "minimised_leaves_screen_alone=%d\n", clear );
            pass = pass && clear;
            // Nothing is captured while there is nothing to show, and pictures arrive again after.
            ShowWindow( app.m_hwnd, SW_HIDE );
            run( 300 );
            const bool stopped      = !app.m_capture.running();
            const int  framesBefore = app.m_frames;
            ShowWindow( app.m_hwnd, SW_SHOWNA );
            run( 1000 );
            const bool resumed = app.m_capture.running() && app.m_frames > framesBefore;
            fprintf( report, "minimised_stops_capture=%d\nhidden_stops_capture=%d\nshowing_resumes_it=%d\n", rests, stopped, resumed );
            pass = pass && rests && stopped && resumed;
            toggleFullscreen();
            run( 600 );
            const bool lifted = app.m_dimNow == 0 && !IsWindowVisible( app.m_dim );
            // Selected but not full screen, the desktop is left alone; full screen, it darkens.
            setSeparateFrames( true );
            selectOutput();
            run( 500 );
            const bool smallClear  = app.m_selected && app.m_dimNow == 0 && !IsWindowVisible( app.m_dim );
            const bool cameForward = ( GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE ) & WS_EX_TOPMOST ) != 0;
            app.m_selected         = false;
            run( 300 );
            const bool letGo = ( GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE ) & WS_EX_TOPMOST ) == 0;
            fprintf( report, "selected_comes_forward=%d\ndeselected_lets_go=%d\n", cameForward, letGo );
            pass = pass && cameForward && letGo;
            toggleFullscreen();
            selectOutput();
            app.m_cursorMoved = GetTickCount64();
            run( 500 );
            RECT dimmedArea{};
            GetWindowRect( app.m_dim, &dimmedArea );
            MONITORINFO outputMonitor{ sizeof( outputMonitor ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &outputMonitor );
            const bool oneMonitor = EqualRect( &dimmedArea, &outputMonitor.rcMonitor );
            fprintf( report, "dim_on_its_monitor_only=%d\n", oneMonitor );
            pass                = pass && oneMonitor;
            const bool fullDims = app.m_dimNow > 0 && IsWindowVisible( app.m_dim );
            toggleFullscreen();
            setSeparateFrames( false );
            run( 300 );
            fprintf( report, "selected_small_no_dim=%d\nselected_full_dims=%d\n", smallClear, fullDims );
            pass = pass && smallClear && fullDims;
            fprintf( report, "full_screen_goes_black=%d\nmovement_keeps_it_black=%d\n", blacked, stayed );
            fprintf( report, "black_takes_clicks=%d\npicture_passes_them=%d\nleaving_lifts_it=%d\n", caught, passed, lifted );
            pass = pass && blacked && stayed && caught && passed && lifted;
            // Locked in full screen, the surround stays black and still lets the pointer through.
            setSeparateFrames( true );
            toggleFullscreen();
            selectOutput();
            run( 500 );
            RECT wasFull{};
            RECT isNow{};
            GetWindowRect( app.m_hwnd, &wasFull );
            setLocked( true );
            app.m_cursorMoved = GetTickCount64();
            run( 1500 );
            GetWindowRect( app.m_hwnd, &isNow );
            // The pointer resting on the locked picture is put away, and comes back as it moves.
            POINT was{};
            GetCursorPos( &was );
            SetCursorPos( ( isNow.left + isNow.right ) / 2, ( isNow.top + isNow.bottom ) / 2 );
            run( 2800 );
            const bool putAway = app.m_pointerHidden;
            SetCursorPos( ( isNow.left + isNow.right ) / 2 + 20, ( isNow.top + isNow.bottom ) / 2 );
            run( 300 );
            const bool backAgain = !app.m_pointerHidden;
            SetCursorPos( was.x, was.y );
            fprintf( report, "locked_still_hides_pointer=%d\nmoving_shows_it=%d\n", putAway, backAgain );
            pass             = pass && putAway && backAgain;
            const bool stays = EqualRect( &wasFull, &isNow ) && IsWindowVisible( app.m_dim ) && app.m_dimNow == float( app.m_fullDimPercent ) &&
                               ( GetWindowLongPtrW( app.m_dim, GWL_EXSTYLE ) & WS_EX_TRANSPARENT );
            setLocked( false );
            run( 500 );
            const bool after = app.m_selected && IsWindowVisible( app.m_dim ) && app.m_dimNow > 0;
            fprintf( report, "locking_keeps_full_screen=%d\nunlocking_keeps_it=%d\n", stays, after );
            pass           = pass && stays && after;
            app.m_selected = false;
            toggleFullscreen();
            setSeparateFrames( false );
            run( 300 );
            // Locked, the pointer passes through and nothing comes up; unlocked, as before.
            setSeparateFrames( true );
            setLocked( true );
            app.m_cursorMoved = GetTickCount64();
            run( 300 );
            const bool locked = ( GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE ) & WS_EX_TRANSPARENT ) &&
                                ( GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE ) & WS_EX_TOPMOST ) && app.m_outputFrame == 0 &&
                                !IsWindowVisible( app.m_source.hwnd() ) && !app.m_selected;
            setLocked( false );
            run( 300 );
            const bool unlocked = !( GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE ) & WS_EX_TRANSPARENT ) && IsWindowVisible( app.m_source.hwnd() );
            setSeparateFrames( false );
            unsigned   modifiers = 0;
            unsigned   key       = 0;
            const bool parsed    = parseHotkey( L"ctrl+shift+F12", modifiers, key ) && key == VK_F12 && !parseHotkey( L"S", modifiers, key ) &&
                                   !parseHotkey( L"Shift+S", modifiers, key ) && !parseHotkey( L"Ctrl+", modifiers, key );
            fprintf( report, "locks=%d\nunlocks=%d\nhotkeys_parse=%d\n", locked, unlocked, parsed );
            pass = pass && locked && unlocked && parsed;
            // The cable button goes round the inputs of the set in use, and no others.
            chooseUnit( kBuiltInUnit );
            app.m_settings.m_connection = crt::Connection::Rgb;
            int seen                    = 0;
            for ( int i = 0; i < 4; ++i )
            {
                nextInput();
                seen |= 1 << int( app.m_settings.m_connection );
            }
            app.m_unit.m_inputs = 1u << int( crt::Connection::Composite );
            nextInput();
            nextInput();
            const bool inputs = seen == 15 && app.m_settings.m_connection == crt::Connection::Composite;
            fprintf( report, "inputs_cycle=%d\n", inputs );
            pass = pass && inputs;
            // The signal button keeps to what the set takes; picking a set that lacks the standard in use
            // switches to its first, which is then kept by a set that takes it too.
            chooseUnit( kBuiltInUnit );
            setStandard( crt::Standard::Pal );
            chooseUnit( L"sony-kv-13m51.json" );
            const bool forced = app.m_settings.m_standard == crt::Standard::Ntsc;
            nextSignal();
            const bool only = app.m_settings.m_standard == crt::Standard::Ntsc;
            chooseUnit( kBuiltInUnit );
            const bool standardKept = app.m_settings.m_standard == crt::Standard::Ntsc;
            int        met          = 0;
            for ( int i = 0; i < 4; ++i )
            {
                nextSignal();
                met |= 1 << int( app.m_settings.m_standard );
            }
            fprintf( report, "signals_limited=%d\nsignals_cycle=%d\n", forced && only && standardKept, met == 15 );
            pass = pass && forced && only && standardKept && met == 15;
            // Changing the input brings static; leaving it alone does not.
            chooseUnit( kBuiltInUnit );
            run( 300 ); // a draw may wait for the screen
            app.m_retunedAt = -10;
            run( 300 );
            const bool calm = seconds() - app.m_retunedAt > 1;
            nextInput();
            run( 100 );
            const bool snowed = seconds() - app.m_retunedAt < 0.3 && animating();
            fprintf( report, "static_on_change=%d\n", calm && snowed );
            pass = pass && calm && snowed;
            // The figures come up on the picture, and go again.
            setReadout( true );
            run( 1500 );
            const bool figures = app.m_readoutText.find( L"FPS " ) == 0 && app.m_readoutText != L"FPS --\nLatency -- ms\nVRAM -- MB";
            fprintf( report, "readout=%d (%ls)\n", figures, app.m_readoutText.substr( 0, app.m_readoutText.find( L'\n' ) ).c_str() );
            pass = pass && figures;
            setReadout( false );
            // The test card stands in for the source, and follows the signal.
            menuCommand( kMenuTestCard );
            menuCommand( kMenuPal );
            run( 100 );
            const bool palCard = app.m_testCardHeld[0] > 0 && app.m_testCardHeld[2] == 0;
            menuCommand( kMenuNtsc );
            run( 100 );
            const bool ntscCard = app.m_testCardHeld[2] == 1;
            menuCommand( kMenuTestCard );
            fprintf( report, "test_card_follows_signal=%d\n", palCard && ntscCard );
            pass = pass && palCard && ntscCard;
            // The colour filters pass flat colour unchanged and deliver it late by what was asked.
            bool late = true;
            for ( const crt::ColourCircuit& circuit : crt::kColourCircuits )
            {
                const double          sampleHz = crt::signalFor( crt::Standard::Pal ).sampleHz();
                const crt::ChromaTaps taps     = crt::chromaTaps( circuit, sampleHz );
                double                sum      = 0;
                double                centre   = 0;
                for ( int i = 0; i < taps.m_count; ++i )
                {
                    sum += taps.m_weight[i];
                    centre += double( taps.m_first + i ) * taps.m_weight[i];
                }
                late = late && std::abs( sum - 1 ) < 1e-4 && std::abs( centre + circuit.m_lateSeconds * sampleHz ) < 0.3;
            }
            fprintf( report, "colour_filter_delay=%d\n", late );
            pass = pass && late;
            // A choice the next set has is kept; one it lacks gives way to the first it lists.
            chooseUnit( kBuiltInUnit );
            app.m_settings.m_standard   = crt::Standard::C64Pal;
            app.m_settings.m_connection = crt::Connection::Composite;
            chooseUnit( kDefaultUnit );
            const bool choiceKept = app.m_settings.m_connection == crt::Connection::Composite && app.m_settings.m_standard == crt::Standard::C64Pal;
            chooseUnit( L"ibm-8513.json" );
            const bool vga = app.m_settings.m_connection == crt::Connection::Vga && app.m_settings.m_standard == crt::Standard::Native;
            nextInput();
            const bool vgaOnly = app.m_settings.m_connection == crt::Connection::Vga && nextOffered( 1u << 4, 0, 1 ) == 4 && placeAmong( 1u << 4, 4 ) == L"1/1";
            chooseUnit( L"commodore-1702.json" );
            const bool first = app.m_settings.m_connection == crt::Connection::SVideo && app.m_settings.m_standard == crt::Standard::Ntsc;
            chooseUnit( kBuiltInUnit );
            app.m_settings.m_connection = crt::Connection::Composite;
            app.m_settings.m_standard   = crt::Standard::Pal;
            fprintf( report, "choice_kept=%d\nfirst_listed=%d\nvga_input=%d\n", choiceKept, first, vga && vgaOnly );
            pass = pass && choiceKept && first && vga && vgaOnly;
            // Shaking wears the set; carrying it steadily across does not; a reset mends it. The window
            // is really moved, as if dragged.
            const std::function<void( int, int )> carry = []( int x, int y )
            { SetWindowPos( app.m_hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE ); };
            app.m_sizing = true;
            app.m_shake  = {};
            // A faster drag wobbles the picture more.
            const std::function<float( int )> wobbleAt = [&carry]( int step )
            {
                app.m_disturbance = app.m_dragSpeed = 0;
                for ( int i = 0; i < 10; ++i )
                {
                    carry( 100 + i * step, 100 );
                    run( 50 );
                }
                return app.m_disturbance;
            };
            const float slow   = wobbleAt( 10 );
            const float fast   = wobbleAt( 150 );
            const bool  scales = slow > 0 && fast > 4 * slow && fast <= 0.3f;
            fprintf( report, "wobble_scales_with_speed=%d (%.3f, %.3f)\n", scales, slow, fast );
            pass         = pass && scales;
            app.m_shake  = {};
            for ( int i = 0; i < 30; ++i )
            {
                carry( 100 + i * 20, 100 );
            }
            const bool steady = app.m_settings.m_wearPercent == 0;
            for ( int i = 0; i < 40; ++i )
            {
                carry( 200 + ( i / 4 % 2 ? 4 - i % 4 : i % 4 ) * 80, 100 );
            }
            const int  worn    = app.m_settings.m_wearPercent;
            const bool knocked = app.m_disturbance > 0.005f && seconds() - app.m_disturbedAt < 0.2;
            fprintf( report, "moving_disturbs=%d\n", knocked );
            pass = pass && knocked;
            // At the most, the next shake mends it.
            app.m_settings.m_wearPercent = 100;
            app.m_shake                  = {};
            for ( int i = 0; i < 40 && app.m_settings.m_wearPercent == 100; ++i )
            {
                carry( 200 + ( i / 4 % 2 ? 4 - i % 4 : i % 4 ) * 80, 100 );
            }
            const bool wrapped           = app.m_settings.m_wearPercent == 0;
            app.m_settings.m_wearPercent = worn;
            fprintf( report, "shake_at_full_mends=%d\n", wrapped );
            pass         = pass && wrapped;
            app.m_sizing = false;
            resetSettings();
            fprintf( report, "steady_no_wear=%d\nwear_after_shaking=%d\nrepaired_by_reset=%d\n", steady, worn, app.m_settings.m_wearPercent == 0 );
            pass = pass && steady && worn > 0 && app.m_settings.m_wearPercent == 0;
            // The Default set is as large as its own window on the monitor, and follows it when resized.
            app.m_monitorWidthMm = 800;
            chooseUnit( kDefaultUnit );
            MONITORINFO mine{ sizeof( mine ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &mine );
            const long longer      = std::max( mine.rcMonitor.right - mine.rcMonitor.left, mine.rcMonitor.bottom - mine.rcMonitor.top );
            bool       outputSized = true;
            for ( const SIZE size : { SIZE{ 640, 480 }, SIZE{ 900, 450 } } )
            {
                SetWindowPos( app.m_hwnd, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );
                matchSource();
                RECT now;
                GetWindowRect( app.m_hwnd, &now );
                outputSized = outputSized && ( !( mine.dwFlags & MONITORINFOF_PRIMARY ) ||
                                               ( std::abs( app.m_tube.m_widthMm - ( now.right - now.left ) * 800.0 / longer ) < 1 &&
                                                 std::abs( app.m_tube.m_heightMm - ( now.bottom - now.top ) * 800.0 / longer ) < 1 ) );
            }
            app.m_monitorWidthMm = 0;
            fprintf( report, "default_output_sized=%d\n", outputSized );
            pass = pass && outputSized;
            chooseUnit( kBuiltInUnit );
            // True size sizes the window from the set and the monitor, and can be dropped.
            chooseUnit( L"sony-kv-13m51.json" );
            app.m_monitorWidthMm = 800; // so that the result does not hang on the monitor here
            app.m_trueSize       = true;
            keepTrueSize();
            MONITORINFO desk{ sizeof( desk ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &desk );
            RECT sized;
            GetWindowRect( app.m_hwnd, &sized );
            const long across = std::max( desk.rcMonitor.right - desk.rcMonitor.left, desk.rcMonitor.bottom - desk.rcMonitor.top );
            const bool trueSized =
                !( desk.dwFlags & MONITORINFOF_PRIMARY ) || std::abs( sized.right - sized.left - std::lround( app.m_tube.m_widthMm * across / 800.0 ) ) <= 1;
            // No resize handle at true size.
            const std::function<int()> leftEdge = []
            {
                RECT r;
                GetWindowRect( app.m_hwnd, &r );
                return zoneAt( { r.left + 2, ( r.top + r.bottom ) / 2 } );
            };
            const bool noHandles = leftEdge() == 0;
            // Full screen keeps that size and centres it; leaving puts it back where it was.
            SetWindowPos( app.m_hwnd, nullptr, desk.rcMonitor.left, desk.rcMonitor.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE );
            RECT windowed;
            RECT centred;
            RECT returned;
            GetWindowRect( app.m_hwnd, &windowed );
            toggleFullscreen();
            keepTrueSize();
            GetWindowRect( app.m_hwnd, &centred );
            const bool fullCentred = isFullScreen() && centred.right - centred.left == windowed.right - windowed.left &&
                                     std::abs( ( centred.left + centred.right ) - ( desk.rcMonitor.left + desk.rcMonitor.right ) ) <= 2 &&
                                     std::abs( ( centred.top + centred.bottom ) - ( desk.rcMonitor.top + desk.rcMonitor.bottom ) ) <= 2;
            toggleFullscreen();
            keepTrueSize();
            GetWindowRect( app.m_hwnd, &returned );
            const bool fullLeft = !isFullScreen() && EqualRect( &windowed, &returned );
            fprintf( report, "true_size_full_screen=%d\ntrue_size_windowed_again=%d\n", fullCentred, fullLeft );
            pass = pass && fullCentred && fullLeft;
            dropTrueSize();
            const bool dropped   = !app.m_trueSize;
            // Sized by hand again, the edges are back; full screen has none either.
            const bool handlesBack = leftEdge() == kZoneLeft;
            toggleFullscreen();
            const bool noneInFull = leftEdge() == 0;
            toggleFullscreen();
            fprintf( report, "true_size_no_handles=%d\nhandles_back=%d\nfull_screen_no_handles=%d\n", noHandles, handlesBack, noneInFull );
            pass = pass && noHandles && handlesBack && noneInFull;
            app.m_monitorWidthMm = 0;
            fprintf( report, "true_size=%d\ntrue_size_dropped=%d\n", trueSized, dropped );
            pass = pass && trueSized && dropped;
            chooseUnit( kBuiltInUnit );
            // Closing switches the set off first: the window is still there part way, and gone after.
            beginExit();
            run( DWORD( crt::kPowerOffSeconds * 500 ) ); // half way
            const bool switching = IsWindow( app.m_hwnd ) && !app.m_powered;
            run( DWORD( crt::kPowerOffSeconds * 1000 ) );
            const bool closed = !IsWindow( app.m_hwnd );
            fprintf( report, "switches_off_before_closing=%d\nthen_closes=%d\n", switching, closed );
            pass = pass && switching && closed;
            fprintf( report, "about_card_shown=%d\n", aboutUp );
            fprintf( report, "yellow_frame_at_first=%.2f\nyellow_frame_later=%.2f\n", shown, later );
            fprintf( report, "unit_chosen=%d\nreloaded_on_save=%d\nbroken_file_keeps_picture=%d\ngeneric_again=%d\nresult=%s\n", chosen, reloaded, kept,
                     genericAgain, pass ? "PASS" : "FAIL" );
            fclose( report );
            return pass ? 0 : 1;
        }

        // Times what dragging the frames costs, without touching the mouse.
        int perfTest( const std::wstring& reportPath )
        {
            setSeparateFrames( true );
            app.m_source.place( 300, 200, 2 );
            run( 4000 ); // past the warm-up
            LARGE_INTEGER frequency;
            LARGE_INTEGER start;
            LARGE_INTEGER stop;
            QueryPerformanceFrequency( &frequency );
            const std::function<std::pair<double, double>( HWND )> timeMoves = [&]( HWND window )
            {
                RECT r;
                GetWindowRect( window, &r );
                double total = 0;
                double worst = 0;
                for ( int i = 1; i <= 120; ++i )
                {
                    QueryPerformanceCounter( &start );
                    SetWindowPos( window, nullptr, r.left + i % 60 * 3, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE );
                    QueryPerformanceCounter( &stop );
                    const double ms = 1000.0 * double( stop.QuadPart - start.QuadPart ) / double( frequency.QuadPart );
                    total += ms;
                    worst = std::max( worst, ms );
                    run( 1 );
                }
                return std::pair<double, double>{ total / 120, worst };
            };
            const std::wstring beside = std::filesystem::path( reportPath ).parent_path().wstring();
            std::wstring       png;
            std::wstring       jpg;
            bool               saved = saveScreenshot( beside, png );
            app.m_shotJpeg           = true;
            saved                    = saveScreenshot( beside, jpg ) && saved;
            app.m_shotJpeg           = false;
            const std::pair<double, double> source        = timeMoves( app.m_source.hwnd() );
            const std::pair<double, double> output        = timeMoves( app.m_hwnd );
            FILE*      report        = nullptr;
            if ( _wfopen_s( &report, reportPath.c_str(), L"w" ) != 0 || !report )
            {
                return 2;
            }
            fwprintf( report, L"screenshots=%d\n%ls\n%ls\n", saved ? 1 : 0, png.c_str(), jpg.c_str() );
            fprintf( report, "green_move_ms mean=%.2f worst=%.2f\n", source.first, source.second );
            fprintf( report, "yellow_move_ms mean=%.2f worst=%.2f\n", output.first, output.second );
            fclose( report );
            return 0;
        }

        // Measures what the overlay costs and how late it is: crt-me --bench report.txt
        int benchTest( const std::wstring& reportPath )
        {
            FILE* report = nullptr;
            if ( _wfopen_s( &report, reportPath.c_str(), L"w" ) != 0 || !report )
            {
                return 2;
            }
            run( 5000 ); // past the warm-up and the controls shown at start

            struct Mode
            {
                const char*     m_name;
                crt::Connection m_connection;
                crt::Condition  m_condition;
            };
            const Mode          modes[]{ { "default (composite, typical set)", crt::Connection::Composite, crt::Condition::Typical },
                                         { "RGB, faultless set", crt::Connection::Rgb, crt::Condition::Ideal } };
            const crt::Settings defaults = app.m_settings;

            RECT overlay;
            GetWindowRect( app.m_hwnd, &overlay );
            MONITORINFOEXW monitor{};
            monitor.cbSize = sizeof( monitor );
            GetMonitorInfoW( app.m_monitor, &monitor );
            DEVMODEW display{};
            display.dmSize = sizeof( display );
            EnumDisplaySettingsW( monitor.szDevice, ENUM_CURRENT_SETTINGS, &display );
            fprintf( report, "display %ld x %ld at %lu Hz, overlay %ld x %ld\n\n", monitor.rcMonitor.right - monitor.rcMonitor.left,
                     monitor.rcMonitor.bottom - monitor.rcMonitor.top, display.dmDisplayFrequency, overlay.right - overlay.left, overlay.bottom - overlay.top );

            fprintf( report, "Live. Times are median / 95th percentile in ms. Windows stamps a captured frame with the\n"
                             "time it is due on screen, so the app can get it early: a negative first stage.\n" );
            for ( const Mode& mode : modes )
            {
                for ( const int every : { 1, 2, 0 } )
                { // 0: nothing on the screen changes
                    const bool moving           = every != 0;
                    app.m_settings              = defaults;
                    app.m_settings.m_connection = mode.m_connection;
                    app.m_settings.m_condition  = mode.m_condition;
                    std::atomic<bool> stop{ false };
                    RECT              patch = overlay;
                    InflateRect( &patch, -( overlay.right - overlay.left ) / 4, -( overlay.bottom - overlay.top ) / 4 );
                    std::thread source;
                    if ( moving )
                    {
                        source = std::thread( changeSource, patch, every, std::cref( stop ) );
                    }
                    redraw();
                    run( 1500 );
                    app.m_samples.clear();
                    app.m_draws               = 0;
                    const int    framesBefore = app.m_frames;
                    const double start        = seconds();
                    const double cpu          = processCpuSeconds();
                    app.m_measuring           = true;
                    run( 12000 );
                    app.m_measuring     = false;
                    const double length = seconds() - start;
                    const double busy   = processCpuSeconds() - cpu;
                    stop                = true;
                    if ( source.joinable() )
                    {
                        source.join();
                    }

                    fprintf( report, "\n%s, screen %s\n", mode.m_name,
                             every == 1   ? "changing every refresh"
                             : every == 2 ? "changing every other refresh"
                                          : "left alone" );
                    fprintf( report, "  captured %.1f/s, drawn %.1f/s, CPU %.1f%% of one core\n", ( app.m_frames - framesBefore ) / length,
                             app.m_draws / length, 100.0 * busy / length );
                    if ( !moving )
                    {
                        continue;
                    }
                    const std::vector<Sample>& s = app.m_samples;
                    fprintf( report, "  reaches the app    %s\n", spread( s, []( const Sample& a ) { return a.m_arrived - a.m_captured; } ).c_str() );
                    fprintf( report, "  wait before draw   %s\n", spread( s, []( const Sample& a ) { return a.m_drawStart - a.m_arrived; } ).c_str() );
                    fprintf( report, "  draw (CPU)         %s\n", spread( s, []( const Sample& a ) { return a.m_drawEnd - a.m_drawStart; } ).c_str() );
                    static constexpr const char* kCpuNames[]{ "capture", "setup", "GPU wait", "record", "submit", "present" }; // as CpuStage
                    static_assert( std::size( kCpuNames ) == kCpuStages );
                    for ( std::size_t i = 0; i < kCpuStages; ++i )
                    {
                        fprintf( report, "    CPU %-12s %s\n", kCpuNames[i], spread( s, [i]( const Sample& a ) { return a.m_cpu[i] / 1000; } ).c_str() );
                    }
                    fprintf( report, "  present to screen  %s\n", spread( s, []( const Sample& a ) { return a.m_shown - a.m_drawEnd; } ).c_str() );
                    fprintf( report, "  behind the screen  %s\n", spread( s, []( const Sample& a ) { return a.m_shown - a.m_captured; } ).c_str() );
                }
            }

            PROCESS_MEMORY_COUNTERS memory{};
            GetProcessMemoryInfo( GetCurrentProcess(), &memory, sizeof( memory ) );
            fprintf( report, "\nmemory: %.0f MB working set, %.0f MB video\n", memory.WorkingSetSize / 1048576.0,
                     app.m_renderer.videoMemoryBytes() / 1048576.0 );

            fprintf( report, "\nGPU ms per frame, off screen:\n" );
            struct Case
            {
                const char*     m_name;
                crt::Standard   m_standard;
                crt::Connection m_connection;
                int             m_height;
            };
            const Case cases[]{ { "PAL composite (default)", crt::Standard::Pal, crt::Connection::Composite, 288 },
                                { "PAL aerial", crt::Standard::Pal, crt::Connection::Rf, 288 },
                                { "NTSC composite", crt::Standard::Ntsc, crt::Connection::Composite, 240 },
                                { "RGB", crt::Standard::Pal, crt::Connection::Rgb, 288 } };
            for ( const Case& c : cases )
            {
                crt::Settings settings  = defaults;
                settings.m_standard     = c.m_standard;
                settings.m_connection   = c.m_connection;
                settings.m_signalHeight = c.m_height;
                fprintf( report, "  %-26s", c.m_name );
                for ( const UINT height : { 864u, 1440u } )
                {
                    View view;
                    view.m_cropSize[0] = app.m_renderer.sourceWidth();
                    view.m_cropSize[1] = app.m_renderer.sourceHeight();
                    double gpu         = 0;
                    app.m_renderer.drawImage( height * 4 / 3, height, view, app.m_tube, settings, gpu );
                    fprintf( report, "  %u x %u: %5.2f", height * 4 / 3, height, gpu );
                }
                fprintf( report, "\n" );
            }

            // The same broken down, each frame recorded on its own as when live.
            fprintf( report, "\nGPU ms per stage, PAL composite, 1152 x 864:\n" );
            View view;
            view.m_cropSize[0]     = app.m_renderer.sourceWidth();
            view.m_cropSize[1]     = app.m_renderer.sourceHeight();
            const StageTimes times = app.m_renderer.timeStages( 1152, 864, view, app.m_tube, defaults );
            double           total = 0;
            for ( std::size_t i = 0; i < kStages; ++i )
            {
                if ( times.m_ms[i] > 0 )
                {
                    fprintf( report, "  stage %2zu: %6.3f\n", i, times.m_ms[i] );
                    total += times.m_ms[i];
                }
            }
            fprintf( report, "  total    %6.3f\n", total );
            fclose( report );
            return 0;
        }

        // Selects a separate output and reports what the windows around it did. Uses no mouse or keys.
        int dimTest( const std::wstring& reportPath )
        {
            run( 3000 );
            setSeparateFrames( true );
            run( 500 );
            const HWND before = GetForegroundWindow();
            selectOutput();
            run( 1000 );
            const bool focusKept = GetForegroundWindow() == before && before != app.m_hwnd;
            FILE*      report    = nullptr;
            if ( _wfopen_s( &report, reportPath.c_str(), L"w" ) != 0 || !report )
            {
                return 2;
            }
            BYTE  alpha    = 0;
            DWORD affinity = 0;
            const std::function<int( HWND )> opacity  = [&alpha]( HWND window )
            {
                alpha = 0;
                GetLayeredWindowAttributes( window, nullptr, &alpha, nullptr );
                return int( alpha );
            };
            fprintf( report, "output_selected=%d focus_left_alone=%d\n", app.m_selected ? 1 : 0, focusKept ? 1 : 0 );
            fprintf( report, "dim_shown=%d\n", app.m_dim && IsWindowVisible( app.m_dim ) ? 1 : 0 );
            if ( app.m_dim )
            {
                GetWindowDisplayAffinity( app.m_dim, &affinity );
                fprintf( report, "dim_opacity=%d excluded_from_capture=%d\n", opacity( app.m_dim ), affinity == WDA_EXCLUDEFROMCAPTURE ? 1 : 0 );
                fprintf( report, "dim_directly_behind_output=%d\n", GetWindow( app.m_hwnd, GW_HWNDNEXT ) == app.m_dim ? 1 : 0 );
            }
            fprintf( report, "green_frame_opacity=%d output_frame_percent=%d\n", opacity( app.m_source.hwnd() ), int( app.m_outputFrame * 100 ) );
            app.m_selected = false; // as Esc or a click elsewhere would
            run( 1000 );
            fprintf( report, "after_deselect_dim_shown=%d output_topmost=%d output_frame_percent=%d\n", app.m_dim && IsWindowVisible( app.m_dim ) ? 1 : 0,
                     ( GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE ) & WS_EX_TOPMOST ) ? 1 : 0, int( app.m_outputFrame * 100 ) );
            setSeparateFrames( false );
            run( 500 );
            setSeparateFrames( true );
            run( 500 );
            HWND  other = CreateWindowExW( 0, L"STATIC", L"focus test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 320, 200, nullptr, nullptr,
                                           GetModuleHandleW( nullptr ), nullptr );
            POINT cursor{};
            GetCursorPos( &cursor );
            RECT output;
            RECT source;
            GetWindowRect( app.m_hwnd, &output );
            GetWindowRect( app.m_source.hwnd(), &source );
            clickAndDrag( report, "output", app.m_hwnd, { ( output.left + output.right ) / 2, ( output.top + output.bottom ) / 2 }, other );
            app.m_selected = false; // a selected output hides the green frame
            run( 300 );
            clickAndDrag( report, "green_frame", app.m_source.hwnd(), { ( source.left + source.right ) / 2, source.top + app.m_source.border() / 2 }, other );
            GetWindowRect( app.m_hwnd, &output );
            clickAndDrag( report, "output_corner", app.m_hwnd, { output.right - 4, output.bottom - 4 }, other );
            GetWindowRect( app.m_hwnd, &output );
            clickAndDrag( report, "output_again", app.m_hwnd, { ( output.left + output.right ) / 2, ( output.top + output.bottom ) / 2 }, other );
            SetCursorPos( cursor.x, cursor.y );
            DestroyWindow( other );
            setSeparateFrames( false );
            run( 500 );
            setSeparateFrames( true );
            run( 500 );
            other = CreateWindowExW( 0, L"STATIC", L"focus test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 320, 200, nullptr, nullptr,
                                     GetModuleHandleW( nullptr ), nullptr );
            SetForegroundWindow( other );
            run( 500 );
            const bool had = GetForegroundWindow() == other;
            SetForegroundWindow( app.m_hwnd );
            run( 500 );
            fprintf( report, "activated_like_taskbar: other_had_focus=%d focus_returned=%d selected=%d\n", had ? 1 : 0, GetForegroundWindow() == other ? 1 : 0,
                     app.m_selected ? 1 : 0 );
            fprintf( report, "taskbar_counts_as_application=%d\n", isApplication( FindWindowW( L"Shell_TrayWnd", nullptr ) ) ? 1 : 0 );
            HWND snapped = CreateWindowExW( 0, L"STATIC", L"snapped app", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 380, 40, 320, 200, nullptr, nullptr,
                                            GetModuleHandleW( nullptr ), nullptr );
            app.m_source.attach( snapped );
            const std::function<void( const char*, const std::function<void()>& )> check = [&]( const char* name, const std::function<void()>& act )
            {
                SetForegroundWindow( other );
                run( 500 );
                const bool otherFirst = GetForegroundWindow() == other;
                act();
                run( 500 );
                fprintf( report, "%s: other_had_focus=%d snapped_app_has_focus=%d selected=%d\n", name, otherFirst ? 1 : 0,
                         GetForegroundWindow() == snapped ? 1 : 0, app.m_selected ? 1 : 0 );
            };
            check( "snapped_click_output",
                   [&]
                   {
                       GetCursorPos( &cursor );
                       GetWindowRect( app.m_hwnd, &output );
                       SetCursorPos( ( output.left + output.right ) / 2, ( output.top + output.bottom ) / 2 );
                       run( 100 );
                       sendLeftButton( true );
                       run( 150 );
                       sendLeftButton( false );
                       SetCursorPos( cursor.x, cursor.y );
                   } );
            check( "snapped_activate_like_taskbar", [&] { SetForegroundWindow( app.m_hwnd ); } );
            DestroyWindow( snapped );
            DestroyWindow( other );
            setSeparateFrames( false );
            run( 500 );
            fprintf( report, "single_frame_topmost=%d\n", ( GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE ) & WS_EX_TOPMOST ) ? 1 : 0 );
            fclose( report );
            return 0;
        }

        // Checks the things that are easy to get silently wrong. Saves no screen content.
        int selfTest( const std::wstring& reportPath )
        {
            FILE* report = nullptr;
            if ( _wfopen_s( &report, reportPath.c_str(), L"w" ) != 0 || !report )
            {
                return 2;
            }

            RECT window;
            GetWindowRect( app.m_hwnd, &window );
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( app.m_monitor, &info );
            RECT region = window;
            OffsetRect( &region, -info.rcMonitor.left, -info.rcMonitor.top );
            InflateRect( &region, -20, -20 );

            run( 3000 );
            const int frames = app.m_frames;

            DWORD affinity = 0;
            GetWindowDisplayAffinity( app.m_hwnd, &affinity );

            app.m_testPattern = true;
            redraw();
            run( 1000 );
            const double excluded = app.m_renderer.magentaFraction( region );

            // Positive control: without exclusion the capture must see the magenta.
            SetWindowDisplayAffinity( app.m_hwnd, WDA_NONE );
            redraw();
            run( 1000 );
            const double included = app.m_renderer.magentaFraction( region );
            // Resizing must resize what is drawn, too: check a larger window is filled.
            SetWindowPos( app.m_hwnd, nullptr, 0, 0, window.right - window.left + 200, window.bottom - window.top + 150,
                          SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );
            run( 1000 );
            RECT grown;
            GetWindowRect( app.m_hwnd, &grown );
            OffsetRect( &grown, -info.rcMonitor.left, -info.rcMonitor.top );
            InflateRect( &grown, -20, -20 );
            const double resized = app.m_renderer.magentaFraction( grown );

            SetWindowDisplayAffinity( app.m_hwnd, WDA_EXCLUDEFROMCAPTURE );
            app.m_testPattern = false;
            redraw();

            const POINT centre{ ( window.left + window.right ) / 2, ( window.top + window.bottom ) / 2 };
            const bool  clickThrough = WindowFromPoint( centre ) != app.m_hwnd;

            bool moved = false;
            bool sized = false;
            app.m_trueSize = false; // at true size there are no edges to resize by
            dragTest( moved, sized );

            bool through      = false;
            bool frameMoved   = false;
            bool frameSnapped = false;
            framesTest( through, frameMoved, frameSnapped );

            bool outputSnapped = false;
            bool sourceSnapped = false;
            bool pixelsMatched = false;
            snapDragTest( outputSnapped, sourceSnapped, pixelsMatched );

            const bool pass = pixelsMatched && outputSnapped && sourceSnapped && through && frameMoved && frameSnapped && moved && sized && frames > 0 &&
                              affinity == WDA_EXCLUDEFROMCAPTURE && excluded >= 0 && excluded < 0.05 && included > 0.9 && resized > 0.9 && clickThrough;

            fprintf( report, "monitor=%.0fx%.0f window=%ldx%ld\n", app.m_renderer.sourceWidth(), app.m_renderer.sourceHeight(), window.right - window.left,
                     window.bottom - window.top );
            fprintf( report, "frames_in_3s=%d\n", frames );
            fprintf( report, "affinity=0x%lx\n", affinity );
            fprintf( report, "own_pixels_in_capture_excluded=%.3f\n", excluded );
            fprintf( report, "own_pixels_in_capture_not_excluded=%.3f\n", included );
            fprintf( report, "own_pixels_after_resize=%.3f\n", resized );
            fprintf( report, "click_through=%d\n", clickThrough ? 1 : 0 );
            fprintf( report, "drag_to_move=%d\n", moved ? 1 : 0 );
            fprintf( report, "drag_to_resize=%d\n", sized ? 1 : 0 );
            fprintf( report, "source_frame_click_through=%d\n", through ? 1 : 0 );
            fprintf( report, "source_frame_move=%d\n", frameMoved ? 1 : 0 );
            fprintf( report, "source_frame_snap=%d\n", frameSnapped ? 1 : 0 );
            fprintf( report, "shift_snap_output=%d\n", outputSnapped ? 1 : 0 );
            fprintf( report, "shift_snap_output_detail: %s\n", snapNote.c_str() );
            fprintf( report, "shift_snap_source=%d\n", sourceSnapped ? 1 : 0 );
            fprintf( report, "enlarged_pixels_matched=%d\n", pixelsMatched ? 1 : 0 );
            fprintf( report, "result=%s\n", pass ? "PASS" : "FAIL" );
            fclose( report );
            return pass ? 0 : 1;
        }

        // Puts up a small window for a moment and asks what Shift-snapping would find on it.
        int snapTest( HINSTANCE instance, const std::wstring& reportPath )
        {
            WNDCLASSEXW wc{ sizeof( wc ) };
            wc.lpfnWndProc   = DefWindowProcW;
            wc.hInstance     = instance;
            wc.lpszClassName = L"snap-test-target";
            RegisterClassExW( &wc );
            HWND window = CreateWindowExW( WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"snap test", WS_OVERLAPPEDWINDOW, 200, 200, 700, 500, nullptr,
                                           nullptr, instance, nullptr );
            if ( !window )
            {
                return 2;
            }
            ShowWindow( window, SW_SHOWNOACTIVATE );
            MSG msg;
            for ( const ULONGLONG end = GetTickCount64() + 600; GetTickCount64() < end; )
            {
                while ( PeekMessageW( &msg, nullptr, 0, 0, PM_REMOVE ) )
                {
                    DispatchMessageW( &msg );
                }
                Sleep( 10 );
            }

            RECT client;
            GetClientRect( window, &client );
            MapWindowPoints( window, nullptr, reinterpret_cast<POINT*>( &client ), 2 );
            const POINT inside{ ( client.left + client.right ) / 2, ( client.top + client.bottom ) / 2 };
            const POINT title{ inside.x, client.top - 10 };
            HWND        named   = nullptr;
            const std::optional<RECT> content = snapTargetAt( inside, &named );
            const std::optional<RECT> whole   = snapTargetAt( title );
            DestroyWindow( window );

            const bool contentOk = content && EqualRect( &*content, &client ) && named == window;
            const bool wholeOk =
                whole && whole->top < client.top && whole->left <= client.left && whole->right >= client.right && whole->bottom >= client.bottom;
            FILE* report = nullptr;
            if ( _wfopen_s( &report, reportPath.c_str(), L"w" ) != 0 || !report )
            {
                return 2;
            }
            fprintf( report, "inside_gives_content=%d\n", contentOk ? 1 : 0 );
            fprintf( report, "title_bar_gives_window=%d\n", wholeOk ? 1 : 0 );
            fprintf( report, "result=%s\n", contentOk && wholeOk ? "PASS" : "FAIL" );
            fclose( report );
            return contentOk && wholeOk ? 0 : 1;
        }

    } // namespace overlay
} // namespace crt
