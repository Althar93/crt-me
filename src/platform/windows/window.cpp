// How the output sits on the desktop: focus and selection, lock, full screen and dimming.
#include "platform/windows/app.h"

#include <functional>

namespace crt
{
    namespace overlay
    {

        // Whether a window is a program the keyboard should go back to. The taskbar, the tray and the
        // desktop take the focus on the way to us, and must not be mistaken for one.
        bool isApplication( HWND window )
        {
            wchar_t name[64]{};
            if ( !window || !GetClassNameW( window, name, 64 ) )
            {
                return false;
            }
            for ( const wchar_t* other : { L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"NotifyIconOverflowWindow", L"TopLevelWindowForOverflowXamlIsland",
                                           L"XamlExplorerHostIslandWindow", L"ForegroundStaging", L"Windows.UI.Core.CoreWindow", L"Progman", L"WorkerW",
                                           L"#32768", L"crt-me.overlay", L"crt-me.source", L"crt-me.dim", L"crt-me.shadow" } )
            {
                if ( !wcscmp( name, other ) )
                {
                    return false;
                }
            }
            return true;
        }

        // The application the green frame was snapped to, if it is there to be given the keyboard.
        HWND snappedApplication()
        {
            const HWND window = app.m_separateFrames ? app.m_source.attached() : nullptr;
            return isApplication( window ) && IsWindowVisible( window ) && !IsIconic( window ) ? window : nullptr;
        }

        // Gives the keyboard, if it has come to us, to the program the picture is taken from, or failing
        // that to the one that had it.
        void returnFocus()
        {
            if ( GetForegroundWindow() != app.m_hwnd )
            {
                return;
            }
            const HWND window = snappedApplication() ? snappedApplication() : app.m_lastOther;
            if ( IsWindow( window ) )
            {
                SetForegroundWindow( window );
            }
        }

        void setEditMode( bool edit )
        {
            if ( edit && app.m_locked )
            {
                setLocked( false );
            }
            app.m_editMode    = edit;
            app.m_interactive = false;
            setClickThrough( !edit && !app.m_separateFrames );
            if ( edit )
            {
                ShowWindow( app.m_hwnd, app.m_separateFrames ? SW_SHOWNA : SW_SHOW );
                if ( !app.m_separateFrames )
                {
                    SetForegroundWindow( app.m_hwnd );
                }
            }
            else
            {
                returnFocus();
            }
            redraw();
        }

        // With separate frames the output is an ordinary window: it can be selected, covered and
        // brought back. Otherwise it floats over everything and lets clicks through.
        void setOutputWindowed( bool windowed )
        {
            const bool visible = IsWindowVisible( app.m_hwnd ) != FALSE;
            ShowWindow( app.m_hwnd, SW_HIDE ); // Windows only notices a style change on showing
            LONG_PTR style = GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE );
            style = windowed ? style | WS_EX_NOACTIVATE : style & ~LONG_PTR( WS_EX_NOACTIVATE );
            SetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE, style );
            app.m_interactive = false;
            setClickThrough( !windowed && !app.m_editMode );
            SetWindowPos( app.m_hwnd, windowed ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
            if ( visible )
            {
                ShowWindow( app.m_hwnd, SW_SHOWNA );
            }
        }

        bool isDesktop( HWND window )
        {
            wchar_t className[32]{};
            GetClassNameW( window, className, 32 );
            return window == GetShellWindow() || !wcscmp( className, L"WorkerW" );
        }

        // The taskbar, or the notification area's overflow: on the way to the tray menu.
        bool isTaskbar( HWND window )
        {
            wchar_t className[64]{};
            GetClassNameW( window, className, 64 );
            return !wcscmp( className, L"Shell_TrayWnd" ) || !wcscmp( className, L"Shell_SecondaryTrayWnd" ) ||
                   !wcscmp( className, L"NotifyIconOverflowWindow" ) || !wcscmp( className, L"TopLevelWindowForOverflowXamlIsland" );
        }

        void selectOutput()
        {
            app.m_selected      = true;
            app.m_insideClickAt = GetTickCount64();
            app.m_selectedOver  = GetForegroundWindow();
        }

        // Decides, from what the user does elsewhere, whether a separate output is still selected. The
        // window never has the keyboard, so Esc and clicks are watched rather than received.
        void updateSelection()
        {
            HWND front = GetForegroundWindow();
            if ( front == app.m_hwnd && app.m_separateFrames && !app.m_menuOpen )
            {
                // Chosen on the taskbar: select it, and hand the keyboard back.
                returnFocus();
                front = GetForegroundWindow();
                selectOutput();
                app.m_selectedOver = front;
            }
            else if ( isApplication( front ) )
            {
                app.m_lastOther = front;
            }

            const bool down     = GetAsyncKeyState( VK_LBUTTON ) < 0 || GetAsyncKeyState( VK_RBUTTON ) < 0;
            const bool clicked  = down && !app.m_buttonWasDown;
            app.m_buttonWasDown = down;
            if ( !app.m_separateFrames || !IsWindowVisible( app.m_hwnd ) || IsIconic( app.m_hwnd ) )
            {
                app.m_selected = false;
                return;
            }
            if ( app.m_locked )
            {
                app.m_selected = false;
                return;
            }
            if ( app.m_ignorePointer )
            {
                return; // the unit test selects for itself, whatever else is going on
            }
            if ( GetAsyncKeyState( VK_ESCAPE ) < 0 )
            {
                app.m_selected = false; // the running program gets the Esc as well
                return;
            }
            if ( clicked )
            {
                POINT cursor{};
                GetCursorPos( &cursor );
                RECT output;
                RECT source;
                GetWindowRect( app.m_hwnd, &output );
                GetWindowRect( app.m_source.hwnd(), &source );
                // Using the picture, or what it shows, keeps the selection, as does a click on the black around
                // it; a click elsewhere ends it.
                if ( PtInRect( &output, cursor ) || PtInRect( &source, cursor ) || ( app.m_blacked && PtInRect( &app.m_dimOver, cursor ) ) )
                {
                    app.m_insideClickAt = GetTickCount64();
                }
                else
                {
                    app.m_selected = false;
                }
            }
            // Switching program by keyboard ends it too.
            if ( app.m_selected && GetTickCount64() - app.m_insideClickAt < 500 )
            {
                app.m_selectedOver = front;
            }
            else if ( app.m_selected && front != app.m_selectedOver )
            {
                app.m_selected = false;
            }
        }

        // A separate output is an ordinary window, which clicking does not bring forward, as it never
        // takes the keyboard. So while it is selected (or dimming around it) it is held over the others,
        // and let go behind whichever window has been chosen instead. Sliders that are adjusting it hold it
        // up too, just below them.
        void updateRaise()
        {
            // Alone or locked, it is kept on top elsewhere.
            if ( !app.m_separateFrames || app.m_locked )
            {
                app.m_raised = false;
                return;
            }
            const HWND sliders = slidersWindow();
            const bool up      = ( app.m_selected || app.m_dimmed || sliders ) && IsWindowVisible( app.m_hwnd ) && !IsIconic( app.m_hwnd );
            if ( up == app.m_raised )
            {
                return;
            }
            // Not let go on the way to the menu, or it would drop and come straight back with the sliders.
            if ( !up && ( app.m_menuOpen || isTaskbar( GetForegroundWindow() ) ) )
            {
                return;
            }
            app.m_raised         = up;
            constexpr UINT still = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
            if ( up )
            {
                const HWND under = sliders ? sliders : HWND_TOPMOST; // after a topmost window is topmost too
                SetWindowPos( app.m_hwnd, under, 0, 0, 0, 0, still );
                SetWindowPos( app.m_source.hwnd(), under, 0, 0, 0, 0, still );
                return;
            }
            const HWND front = GetForegroundWindow();
            SetWindowPos( app.m_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, still );
            // But never behind the desktop, which would hide the output altogether.
            if ( front && front != app.m_hwnd && !isDesktop( front ) && !( GetWindowLongPtrW( front, GWL_EXSTYLE ) & WS_EX_TOPMOST ) )
            {
                SetWindowPos( app.m_hwnd, front, 0, 0, 0, 0, still );
            }
        }

        // Darkens the rest of the screen around a full-screen output, on its monitor only. It goes black as
        // soon as the output fills the screen and stays so until it no longer does.
        void updateDim()
        {
            const bool minimised = IsIconic( app.m_hwnd ) != FALSE;
            // While it closes, only the set is left on screen.
            const bool full = app.m_dim && app.m_fullDimPercent > 0 && !app.m_exiting && !freeShape() && !minimised && IsWindowVisible( app.m_hwnd ) &&
                              isFullScreen();
            if ( full != app.m_blacked )
            {
                app.m_blacked = full;
                app.m_dirty   = true; // the glow around the screen comes and goes with the black
            }
            const bool wanted =
                !minimised && ( full || ( app.m_dim && app.m_selected && app.m_separateFrames && IsWindowVisible( app.m_hwnd ) && isFullScreen() ) );
            const float target = !wanted ? 0.0f : float( full ? app.m_fullDimPercent : app.m_dimPercent );
            // Into black over a second, back quickly. A separate output drops behind other windows when it is
            // let go, so there the dimming goes at once rather than fade over it.
            // Timed by the clock, as the hover timer's ticks are uneven; a stall does not make it jump.
            const ULONGLONG now     = GetTickCount64();
            const float     seconds = float( std::min<ULONGLONG>( now - app.m_dimAt, 100 ) ) / 1000.0f;
            app.m_dimAt             = now;
            const float rise        = full ? float( app.m_fullDimPercent ) * seconds : 37.5f;
            float       next = target > app.m_dimNow ? std::min( target, app.m_dimNow + rise ) : std::max( target, app.m_dimNow - 37.5f );
            if ( !wanted && ( app.m_separateFrames || minimised ) )
            {
                next = 0;
            }
            const bool changed = next != app.m_dimNow;
            app.m_dimNow       = next;
            if ( changed )
            {
                applyDim();
            }
            // The monitor the output is on, which it can be sent from while full (Win+Shift+arrow).
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &info );
            const RECT over = info.rcMonitor;
            if ( wanted == app.m_dimmed && ( !wanted || EqualRect( &over, &app.m_dimOver ) ) )
            {
                if ( !wanted && changed && next <= 0 )
                {
                    ShowWindow( app.m_dim, SW_HIDE );
                }
                return;
            }
            app.m_dimmed         = wanted;
            constexpr UINT still = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
            if ( wanted )
            {
                // Over everything, the taskbar too; the green frame stays on top to be used.
                SetWindowPos( app.m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, still );
                SetWindowPos( app.m_source.hwnd(), HWND_TOPMOST, 0, 0, 0, 0, still );
                app.m_dimOver = over;
                SetWindowPos( app.m_dim, app.m_hwnd, over.left, over.top, over.right - over.left, over.bottom - over.top, SWP_NOACTIVATE | SWP_SHOWWINDOW );
            }
            else
            {
                if ( app.m_dimNow <= 0 )
                {
                    ShowWindow( app.m_dim, SW_HIDE );
                }
            }
        }

        // Filling its screen in one direction or the other, as a double-click leaves it.
        bool fillsScreen()
        {
            RECT r;
            GetWindowRect( app.m_hwnd, &r );
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &info );
            return r.right - r.left >= info.rcMonitor.right - info.rcMonitor.left - 1 || r.bottom - r.top >= info.rcMonitor.bottom - info.rcMonitor.top - 1;
        }

        // Full screen with nothing but the picture to look at: a pointer left lying there may be put away.
        // A separate output has to be selected, or another program may be in use beside it.
        bool watchingFullScreen()
        {
            // Filtering the whole screen, the desktop beneath is still in use.
            return !app.m_locked && !freeShape() && pointerStill() && app.m_outputFrame <= 0.0f && ( app.m_selected || !app.m_separateFrames ) &&
                   IsWindowVisible( app.m_hwnd ) && !IsIconic( app.m_hwnd ) && isFullScreen();
        }

        LRESULT CALLBACK dimProc( HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam )
        {
            // It is hit where the screen is blacked out around the picture, and while the pointer is resting.
            if ( message == WM_SETCURSOR )
            {
                noteCursor();
                SetCursor( cursorIdle() ? nullptr : LoadCursorW( nullptr, IDC_ARROW ) );
                return TRUE;
            }
            if ( message == WM_MOUSEACTIVATE )
            {
                return MA_NOACTIVATE;
            }
            return DefWindowProcW( hwnd, message, wparam, lparam );
        }

        void updateShadow()
        {
            // With the glow drawn on the black around the picture, the shadow would only lie over it.
            const bool glowing = app.m_blacked && app.m_settings.m_screenGlow;
            app.m_shadow.follow( app.m_hwnd, app.m_tube, app.m_settings.m_curved, app.m_settings.m_softEdge && app.m_settings.m_enabled && !glowing );
        }

        // Closes the program, letting the set switch off first where that can be seen. Asking again
        // while it does closes at once.
        void beginExit()
        {
            if ( app.m_exiting || !app.m_ready || !app.m_powered || !app.m_settings.m_enabled || !IsWindowVisible( app.m_hwnd ) )
            {
                DestroyWindow( app.m_hwnd );
                return;
            }
            app.m_exiting = true;
            // Only the set is left on screen while it goes.
            app.m_aboutSince = 0;
            app.m_selected   = false;
            updateDim();
            app.m_source.show( false );
            app.m_highlight   = false;
            app.m_outputFrame = app.m_outline = 0;
            app.m_powered                     = false;
            app.m_switchedAt                  = seconds();
            redraw();
            SetTimer( app.m_hwnd, kExitTimer, app.m_realShutDown ? UINT( crt::kPowerOffSeconds * 1000 ) + 100 : 1, nullptr );
        }

        void createDim( HINSTANCE instance )
        {
            WNDCLASSEXW wc{ sizeof( wc ) };
            wc.lpfnWndProc   = dimProc;
            wc.hInstance     = instance;
            wc.hbrBackground = static_cast<HBRUSH>( GetStockObject( BLACK_BRUSH ) );
            wc.lpszClassName = L"crt-me.dim";
            RegisterClassExW( &wc );
            app.m_dim = CreateWindowExW( WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, wc.lpszClassName, L"",
                                         WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr );
            // Black at 75%. It must not be captured, or the picture would be darkened with the screen.
            if ( app.m_dim && !( SetLayeredWindowAttributes( app.m_dim, 0, 191, LWA_ALPHA ) && SetWindowDisplayAffinity( app.m_dim, WDA_EXCLUDEFROMCAPTURE ) ) )
            {
                DestroyWindow( app.m_dim );
                app.m_dim = nullptr;
            }
        }

        void setSeparateFrames( bool separate )
        {
            const bool changed   = separate != app.m_separateFrames;
            app.m_separateFrames = separate;
            if ( changed )
            {
                app.m_source.attach( nullptr );
            }
            if ( changed )
            {
                setOutputWindowed( separate );
            }
            if ( separate )
            {
                RECT output;
                GetWindowRect( app.m_hwnd, &output );
                MONITORINFO info{ sizeof( info ) };
                GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &info );
                app.m_source.setSignal( app.m_settings.m_signalWidth, app.m_settings.pictureLines() );
                // Beside the output if there is room, otherwise in the monitor's top-left corner.
                const int  width  = app.m_settings.m_signalWidth * 2;
                const int  margin = scaled( 32 );
                const bool beside = output.left - info.rcWork.left >= width + 2 * margin;
                app.m_source.place( beside ? output.left - width - margin : info.rcWork.left + margin, beside ? output.top : info.rcWork.top + margin, 2 );
                app.m_frameWanted = GetTickCount64(); // show where the output is
            }
            app.m_source.show( separate && IsWindowVisible( app.m_hwnd ) );
            updateDim();
            followMonitor();
            redraw();
        }

        // Locked, CRT-me only shows the picture: the mouse passes straight through, with no frames,
        // buttons or hidden pointer, so a game played with it is left alone. A separate output stays on
        // top meanwhile.
        void setLocked( bool locked )
        {
            if ( locked == app.m_locked )
            {
                return;
            }
            if ( locked )
            {
                setEditMode( false );
                if ( app.m_aboutSince )
                {
                    showAbout( false );
                }
            }
            // Unlocked in full screen, a separate output is taken up again, so that it stays as it was.
            const bool stayFull = !locked && app.m_separateFrames && !freeShape() && IsWindowVisible( app.m_hwnd ) && isFullScreen();
            app.m_locked        = locked;
            app.m_pressed       = kNoButton;
            ReleaseCapture();
            app.m_selected = app.m_highlight = app.m_interactive = false;
            app.m_zone                                           = 0;
            app.m_outputFrame = app.m_outline = 0;
            app.m_introUntil                  = 0;
            setClickThrough( locked || !app.m_separateFrames );
            if ( app.m_separateFrames )
            {
                SetWindowPos( app.m_hwnd, locked ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
            }
            app.m_source.show( !locked && app.m_separateFrames && IsWindowVisible( app.m_hwnd ) );
            if ( stayFull )
            {
                selectOutput();
            }
            updateDim();
            showCaption( locked ? L"Locked: " + app.m_lockHotkey + L" to unlock" : L"Unlocked" );
            redraw();
        }

        // The settings file's shortcuts are in Windows' numbers, so they go to it as they are.
        static_assert( kModAlt == MOD_ALT && kModControl == MOD_CONTROL && kModShift == MOD_SHIFT && kModWin == MOD_WIN && kKeyF1 == VK_F1 );

        // Claims the hotkeys in the settings, saying so if another program has one already. The lock's
        // goes first, so that it wins if both are set to the same.
        void registerHotkeys()
        {
            const std::function<void( int, const std::wstring&, const wchar_t*, const wchar_t* )> claim =
                []( int id, const std::wstring& hotkey, const wchar_t* setting, const wchar_t* instead )
            {
                UnregisterHotKey( app.m_hwnd, id );
                unsigned modifiers = 0;
                unsigned key       = 0;
                if ( parseHotkey( hotkey, modifiers, key ) && !RegisterHotKey( app.m_hwnd, id, modifiers | MOD_NOREPEAT, key ) )
                {
                    notify( hotkey + L" is in use. Set " + setting + L" in the settings file to another; " + instead );
                }
            };
            UnregisterHotKey( app.m_hwnd, kHotkeyShot ); // so that the lock can take its old key
            claim( kHotkeyLock, app.m_lockHotkey, L"lockHotkey", L"the tray menu locks and unlocks too." );
            claim( kHotkeyShot, app.m_screenshotHotkey, L"screenshotHotkey", L"the camera button saves too." );
        }

        void applyDim()
        {
            if ( app.m_dim )
            {
                SetLayeredWindowAttributes( app.m_dim, 0, BYTE( std::lround( app.m_dimNow * 2.55f ) ), LWA_ALPHA );
            }
        }

        void keepAspect( WPARAM edge, RECT& r )
        {
            const int width  = r.right - r.left;
            const int height = r.bottom - r.top;
            if ( edge == WMSZ_TOP || edge == WMSZ_BOTTOM )
            {
                r.right = r.left + int( std::lround( height * pictureAspect() ) );
                return;
            }
            const int wanted = int( std::lround( width / pictureAspect() ) );
            if ( edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT )
            {
                r.top = r.bottom - wanted;
            }
            else
            {
                r.bottom = r.top + wanted;
            }
        }

        // Where the output goes to fill the screen it is on, from where it is now.
        RECT fullScreenRect( const RECT& now )
        {
            if ( RECT centred{}; trueSizeFullRect( centred ) )
            {
                return centred;
            }
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &info );
            const RECT   screen  = info.rcMonitor;
            const int    screenW = screen.right - screen.left;
            const int    screenH = screen.bottom - screen.top;
            const int    width   = now.right - now.left;
            const int    height  = now.bottom - now.top;
            const double scale   = std::min( double( screenW ) / width, double( screenH ) / height );
            // A matching set with no source of its own takes the whole monitor: a filter over all of it.
            const int fullW = freeShape() ? screenW : int( std::lround( width * scale ) );
            const int fullH = freeShape() ? screenH : int( std::lround( height * scale ) );
            const int left  = screen.left + ( screenW - fullW ) / 2;
            const int top   = screen.top + ( screenH - fullH ) / 2;
            return { left, top, left + fullW, top + fullH };
        }

        // Within a pixel of it already. At true size a window in the middle of the screen is not thereby
        // full screen, so there it is what was asked for that counts.
        bool isFullScreen()
        {
            if ( RECT centred{}; trueSizeFullRect( centred ) )
            {
                return app.m_trueFull;
            }
            RECT now;
            GetWindowRect( app.m_hwnd, &now );
            const RECT full = fullScreenRect( now );
            return std::abs( now.left - full.left ) <= 1 && std::abs( now.top - full.top ) <= 1 && std::abs( now.right - full.right ) <= 1 &&
                   std::abs( now.bottom - full.bottom ) <= 1;
        }

        // Grows the output to fill its monitor in the same shape, as far as the shorter side allows,
        // and puts it back the next time.
        void toggleFullscreen()
        {
            RECT now;
            GetWindowRect( app.m_hwnd, &now );
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &info );
            const RECT screen  = info.rcMonitor;
            const int  screenW = screen.right - screen.left;
            const int  screenH = screen.bottom - screen.top;
            const int  width   = now.right - now.left;
            const int  height  = now.bottom - now.top;
            RECT       to      = fullScreenRect( now );
            const bool wasFull = isFullScreen();
            app.m_trueFull     = app.m_trueSize && !wasFull;
            if ( wasFull )
            { // go back
                to = app.m_beforeFull;
                if ( IsRectEmpty( &to ) )
                { // it was already full when the program started
                    const int h = screenH * 3 / 5;
                    const int w = h * width / height;
                    to          = { screen.left + ( screenW - w ) / 2, screen.top + ( screenH - h ) / 2, 0, 0 };
                    to.right    = to.left + w;
                    to.bottom   = to.top + h;
                }
            }
            else
            {
                app.m_beforeFull = now;
            }
            SetWindowPos( app.m_hwnd, nullptr, to.left, to.top, to.right - to.left, to.bottom - to.top, SWP_NOZORDER | SWP_NOACTIVATE );
            app.m_buttonWasDown = true; // the press that did this is not also a click outside
            jolt( 1 );
            redraw();
        }

    } // namespace overlay
} // namespace crt
