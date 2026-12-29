// The pointer: the frames and corner buttons, and dragging and resizing by hand.
#include "platform/windows/app.h"

#include <functional>

namespace crt
{
    namespace overlay
    {

        int scaled( int value )
        {
            return MulDiv( value, int( GetDpiForWindow( app.m_hwnd ) ), 96 );
        }

        int zoneAt( POINT p )
        {
            RECT r;
            GetWindowRect( app.m_hwnd, &r );
            if ( !PtInRect( &r, p ) )
            {
                return 0;
            }
            // A full screen, or a set at its true size, is not sized by hand: there are no edges to take.
            const bool sizable = !isFullScreen() && !( app.m_trueSize && trueSizeAvailable() );
            const int  band    = sizable ? scaled( kGrabBand ) : 0;
            int        zone    = 0;
            if ( p.x < r.left + band )
            {
                zone |= kZoneLeft;
            }
            if ( p.x >= r.right - band )
            {
                zone |= kZoneRight;
            }
            if ( p.y < r.top + band )
            {
                zone |= kZoneTop;
            }
            if ( p.y >= r.bottom - band )
            {
                zone |= kZoneBottom;
            }
            if ( !zone && !isFullScreen() && std::abs( p.x - ( r.left + r.right ) / 2 ) < scaled( kGripHalfWidth ) && p.y >= r.top + scaled( kGripTop ) &&
                 p.y < r.top + scaled( kGripBottom ) )
            {
                zone = kZoneMove;
            }
            return zone;
        }

        void setClickThrough( bool through )
        {
            LONG_PTR style = GetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE );
            style          = through ? ( style | WS_EX_TRANSPARENT ) : ( style & ~LONG_PTR( WS_EX_TRANSPARENT ) );
            SetWindowLongPtrW( app.m_hwnd, GWL_EXSTYLE, style );
        }

        // Names the button under the pointer, but not while one is held.
        void updateNaming()
        {
            POINT      cursor{};
            const bool may =
                app.m_ready && !app.m_locked && !app.m_pressed && !app.m_sizing && app.m_outputFrame > 0.1f && !app.m_ignorePointer && GetCursorPos( &cursor );
            const Button on = may ? buttonAt( cursor ) : kNoButton;
            // What a button steps through, or the source button takes in, is lettered on the picture.
            const bool chooses = on == kUnitButton || on == kInputButton || on == kSignalButton || on == kSourceButton;
            if ( on != app.m_hovered )
            {
                const bool chose =
                    app.m_hovered == kUnitButton || app.m_hovered == kInputButton || app.m_hovered == kSignalButton || app.m_hovered == kSourceButton;
                app.m_hovered = on;
                if ( chooses )
                {
                    showCaption( choiceCaption( on ) );
                }
                else if ( chose && app.m_captionUntil )
                {
                    app.m_captionUntil = GetTickCount64() + 500; // and soon gone once it is left
                }
                redraw();
            }
            else if ( chooses )
            {
                app.m_captionUntil = GetTickCount64() + 2000; // up for as long as the pointer stays
            }
        }

        // A click-through window gets no mouse messages, so the cursor is polled instead.
        void updateHover()
        {
            if ( !app.m_ready || app.m_sizing || app.m_locked || !IsWindowVisible( app.m_hwnd ) )
            {
                return;
            }

            POINT cursor;
            RECT  window;
            if ( !GetCursorPos( &cursor ) || !GetWindowRect( app.m_hwnd, &window ) )
            {
                return;
            }

            int  zone  = zoneAt( cursor );
            RECT outer = window;
            RECT inner = window;
            InflateRect( &outer, scaled( kRevealDistance ), scaled( kRevealDistance ) );
            InflateRect( &inner, -scaled( kRevealDistance ), -scaled( kRevealDistance ) );
            const bool nearEdge = PtInRect( &outer, cursor ) && !PtInRect( &inner, cursor );

            if ( !app.m_editMode && !app.m_separateFrames )
            {
                // Do not grab a drag that started in the window underneath.
                const bool buttonDown = GetAsyncKeyState( VK_LBUTTON ) < 0 || GetAsyncKeyState( VK_RBUTTON ) < 0;
                const bool onButton   = app.m_outputFrame > 0.1f && buttonAt( cursor );
                // A drag from elsewhere is taken, so that a picture file can be dropped on the output.
                if ( buttonDown && !app.m_buttonHeld )
                {
                    app.m_heldFromOutside = !PtInRect( &window, cursor );
                }
                app.m_buttonHeld       = buttonDown;
                const bool arriving    = buttonDown && app.m_heldFromOutside && PtInRect( &window, cursor );
                const bool interactive = app.m_pressed || arriving || ( ( zone || onButton ) && ( app.m_interactive || !buttonDown ) );
                if ( interactive != app.m_interactive )
                {
                    app.m_interactive = interactive;
                    setClickThrough( !interactive );
                }
                if ( !interactive )
                {
                    zone = 0;
                }
            }

            // Full screen, the edge is where a pointer pushed out of the way ends up: lying still there, it
            // holds nothing up.
            const bool moving    = GetTickCount64() - app.m_cursorMoved < 100;
            const bool highlight = app.m_editMode || ( nearEdge && ( moving || !isFullScreen() ) ) || GetTickCount64() < app.m_introUntil;
            if ( highlight != app.m_highlight || zone != app.m_zone )
            {
                app.m_highlight = highlight;
                app.m_zone      = zone;
                redraw();
            }
        }

        // The buttons in the output's top right corner, where tubeMain() draws them.
        // Where each button's middle is, across a window so wide. From the right, in groups set apart:
        // close, full screen, true size and help; signal, input and source; TV unit. From the left, screenshot, its folder,
        // the magnifying glass and the bug.
        int buttonAcross( Button button, int width, float scale )
        {
            const std::function<int( int )> left  = [&]( int in ) { return int( std::lround( in * scale ) ); };
            const std::function<int( int )> right = [&]( int in ) { return width - left( in ); };
            switch ( button )
            {
            case kPowerButton:
                return right( 28 );
            case kFullButton:
                return right( 62 );
            case kTrueButton:
                return right( 96 );
            case kHelpButton:
                return right( 130 );
            case kInputButton:
                return right( 176 );
            case kSignalButton:
                return right( 210 );
            case kSourceButton:
                return right( 244 );
            case kUnitButton:
                return right( 290 );
            case kShotButton:
                return left( 28 );
            case kLensButton:
                return left( 96 );
            case kBugButton:
                return left( 130 );
            default:
                return left( 62 );
            }
        }

        Button buttonAt( POINT p )
        {
            RECT r;
            GetWindowRect( app.m_hwnd, &r );
            const float scale = scaled( 1000 ) / 1000.0f;
            for ( int i = kPowerButton; i <= kBugButton; ++i )
            {
                if ( std::hypot( p.x - ( r.left + buttonAcross( Button( i ), r.right - r.left, scale ) ), p.y - ( r.top + scaled( 28 ) ) ) <= scaled( 15 ) )
                {
                    return Button( i );
                }
            }
            return kNoButton;
        }

        void placeChart( const Renderer& renderer, View& view, int width, int height, float scale )
        {
            const int across = int( renderer.chartWidth() );
            const int tall   = int( renderer.chartHeight() );
            if ( !across )
            {
                return;
            }
            const int edge  = int( std::lround( 8 * scale ) );
            const int below = int( std::lround( 76 * scale ) ); // clear of the buttons and their names
            // Whole pixels to each dot, smaller than the names of the buttons, no more than half the window
            // across and no taller than the room under those, if that can be helped.
            const int room  = std::max( height - below - edge, 0 );
            const int dot   = std::clamp( std::min( width / 2 / across, room / tall ), 1, std::max( int( std::lround( scale ) ), 1 ) );
            view.m_chart[0] = float( edge );
            view.m_chart[1] = float( height - edge - tall * dot );
            view.m_chart[2] = float( across * dot );
            view.m_chart[3] = float( tall * dot );
        }

        // Puts a button's name under it, held within the window.
        void nameButton( Renderer& renderer, View& view, Button button, int width, float scale )
        {
            constexpr const wchar_t* names[]{ L"",
                                              L"Close",
                                              L"Help",
                                              L"Source: drag onto a window",
                                              L"Screenshot",
                                              L"TV unit",
                                              L"Input",
                                              L"Signal",
                                              L"Screenshot folder",
                                              L"Full screen",
                                              L"True size",
                                              L"Magnifying glass",
                                              L"Benchmark" }; // as Button
            if ( button == kNoButton )
            {
                return;
            }
            const std::wstring name = button == kFullButton && view.m_full ? L"Exit full screen" : names[button];
            if ( name != renderer.labelName() ) // drawn every frame while the pointer is on the button
            {
                renderer.setLabel( name, drawLabel( name ), UINT( labelWidth( name ) ), UINT( kLabelHeight ) );
            }
            const int dot    = std::max( int( std::lround( scale * 1.5f ) ), 1 ); // whole pixels to each dot
            const int across = labelWidth( name ) * dot;
            const int edge   = int( std::lround( 8 * scale ) );
            view.m_label[0]  = float( std::clamp( buttonAcross( button, width, scale ) - across / 2, edge, std::max( width - edge - across, edge ) ) );
            view.m_label[1]  = float( std::lround( 48 * scale ) );
            view.m_label[2]  = float( across );
            view.m_label[3]  = float( kLabelHeight * dot );
        }

        void noteCursor()
        {
            POINT at{};
            if ( GetCursorPos( &at ) && ( at.x != app.m_cursorAt.x || at.y != app.m_cursorAt.y ) )
            {
                app.m_cursorAt    = at;
                app.m_cursorMoved = GetTickCount64();
            }
        }

        // The magnifying glass lies under the pointer wherever that is over the picture, but not over a
        // button, which has to be seen to be pressed, and not while locked, when nothing could put it away.
        bool moveLens()
        {
            float lens[3]{};
            POINT cursor{};
            RECT  r;
            GetWindowRect( app.m_hwnd, &r );
            if ( app.m_magnify && !app.m_locked && !app.m_pressed && IsWindowVisible( app.m_hwnd ) && GetCursorPos( &cursor ) && PtInRect( &r, cursor ) &&
                 !( app.m_outputFrame > 0.1f && buttonAt( cursor ) ) )
            {
                const double perMm = pixelsPerMm( app.m_monitor );
                lens[0]            = float( cursor.x - r.left );
                lens[1]            = float( cursor.y - r.top );
                lens[2]            = float( perMm > 0 ? kLensRadiusMm * perMm : scaled( 152 ) ); // 4 cm at Windows' 96 dpi
            }
            if ( std::equal( lens, lens + 3, app.m_lens ) )
            {
                return false;
            }
            std::copy( lens, lens + 3, app.m_lens );
            return true;
        }

        // The yellow frame and its buttons come up when the pointer moves over the output (anywhere, while
        // the output is selected) or rests at its edge, then fade away. The green one
        // is half see-through, solid with the pointer at it, and gone while the output is selected.
        void updateFrames()
        {
            noteCursor();
            if ( app.m_locked )
            {
                if ( app.m_outputFrame != 0 || app.m_outline != 0 )
                {
                    app.m_outputFrame = app.m_outline = 0;
                    redraw();
                }
                return;
            }
            POINT cursor{};
            GetCursorPos( &cursor );
            const std::function<bool( HWND )> atEdge = [&cursor]( HWND window )
            {
                RECT outer;
                GetWindowRect( window, &outer );
                RECT      inner = outer;
                const int reach = scaled( kRevealDistance );
                InflateRect( &outer, reach, reach );
                InflateRect( &inner, -reach, -reach );
                return PtInRect( &outer, cursor ) && !PtInRect( &inner, cursor );
            };
            const bool aiming = app.m_pressed == kSourceButton;
            if ( app.m_separateFrames || aiming )
            {
                app.m_source.setOpacity( aiming ? 255 : app.m_dimmed ? 0 : atEdge( app.m_source.hwnd() ) ? 255 : 128 );
            }
            const ULONGLONG now = GetTickCount64();
            RECT            outputRect;
            GetWindowRect( app.m_hwnd, &outputRect );
            const bool stirred = now - app.m_cursorMoved < 100 && ( app.m_dimmed || PtInRect( &outputRect, cursor ) );
            // The buttons lie further in than the edge band, so they count too.
            // Resting at the edge holds them up only in a window: see updateHover().
            const bool pointed = !app.m_ignorePointer && ( stirred || ( atEdge( app.m_hwnd ) && !isFullScreen() ) || buttonAt( cursor ) );
            if ( app.m_editMode || pointed || app.m_pressed || now < app.m_introUntil )
            {
                app.m_frameWanted = now;
            }
            if ( app.m_highlight )
            {
                app.m_outlineWanted = now;
            }
            // The yellow frame with its buttons and the orange outline come and go alike: up in about a
            // sixth of a second, held a while once no longer wanted, then faded.
            const std::function<float( float, ULONGLONG )> faded = [now]( float shown, ULONGLONG wantedAt )
            {
                constexpr float kHoldMs = 1500;
                constexpr float kFadeMs = 333;
                return std::min( std::clamp( 1.0f - ( float( now - wantedAt ) - kHoldMs ) / kFadeMs, 0.0f, 1.0f ), shown + 0.3f );
            };
            const float output  = faded( app.m_outputFrame, app.m_frameWanted );
            const float outline = faded( app.m_outline, app.m_outlineWanted );
            if ( output != app.m_outputFrame || outline != app.m_outline )
            {
                app.m_outputFrame = output;
                app.m_outline     = outline;
                redraw();
            }
        }

        bool pointerStill()
        {
            return !app.m_editMode && !app.m_menuOpen && GetTickCount64() - app.m_cursorMoved > 2000;
        }

        // Something being watched, so a pointer left lying on it is put away.
        bool cursorIdle()
        {
            return pointerStill() && ( app.m_selected || watchingFullScreen() );
        }

        // Locked, the pointer is over another program's window, as far as Windows is concerned, and only
        // the magnifier's call can put it away without taking its clicks. It hides it everywhere, so it is
        // shown again as soon as it moves, and on the way out.
        void hidePointer( bool hide )
        {
            if ( hide != app.m_pointerHidden && MagShowSystemCursor( !hide ) )
            {
                app.m_pointerHidden = hide;
            }
        }

        bool restingOnLockedPicture()
        {
            if ( !app.m_locked || !pointerStill() || !IsWindowVisible( app.m_hwnd ) || IsIconic( app.m_hwnd ) )
            {
                return false;
            }
            RECT area;
            GetWindowRect( app.m_hwnd, &area );
            if ( isFullScreen() )
            { // the black around the picture too
                MONITORINFO info{ sizeof( info ) };
                GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &info );
                area = info.rcMonitor;
            }
            return PtInRect( &area, app.m_cursorAt ) != FALSE;
        }

        // The darkened surround lets clicks through, except where the screen is blacked out around the
        // picture: there it takes them, as a full-screen program would. It also takes the pointer while that
        // rests, as Windows lets a program hide it only over its own windows. Locked, everything passes.
        void updateCursor()
        {
            noteCursor();
            hidePointer( restingOnLockedPicture() );
            const bool hide = cursorIdle();
            if ( app.m_dim )
            {
                RECT picture;
                GetWindowRect( app.m_hwnd, &picture );
                const bool     blocks = app.m_dimmed && !app.m_locked && ( hide || ( app.m_blacked && !PtInRect( &picture, app.m_cursorAt ) ) );
                const LONG_PTR style  = GetWindowLongPtrW( app.m_dim, GWL_EXSTYLE );
                const LONG_PTR wanted = blocks ? style & ~LONG_PTR( WS_EX_TRANSPARENT ) : style | WS_EX_TRANSPARENT;
                if ( wanted != style )
                {
                    SetWindowLongPtrW( app.m_dim, GWL_EXSTYLE, wanted );
                    // Where it is already: this only makes Windows ask again whose pointer it is.
                    SetCursorPos( app.m_cursorAt.x, app.m_cursorAt.y );
                }
            }
            const HWND under = WindowFromPoint( app.m_cursorAt );
            if ( hide && ( under == app.m_hwnd || under == app.m_dim ) )
            {
                SetCursor( nullptr );
            }
        }

        // Each good shake of the dragged window wears the set a tenth further, and says how far.
        void noteShake( int left, int top, double now )
        {
            if ( !app.m_shake.moved( left, top, now, scaled( 150 ) ) )
            {
                return;
            }
            // One more shake of a set already wrecked knocks it right again.
            app.m_settings.m_wearPercent = app.m_settings.m_wearPercent >= 100 ? 0 : std::min( app.m_settings.m_wearPercent + 20, 100 );
            showCaption( L"Wear " + std::to_wstring( app.m_settings.m_wearPercent ) + L"%" + ( app.m_settings.m_wearPercent >= 100 ? L"\nShake to reset" : L"" ) );
            redraw();
        }

        LRESULT hitTest( LPARAM lparam )
        {
            switch ( zoneAt( { GET_X_LPARAM( lparam ), GET_Y_LPARAM( lparam ) } ) )
            {
            case kZoneTop | kZoneLeft:
                return HTTOPLEFT;
            case kZoneTop | kZoneRight:
                return HTTOPRIGHT;
            case kZoneBottom | kZoneLeft:
                return HTBOTTOMLEFT;
            case kZoneBottom | kZoneRight:
                return HTBOTTOMRIGHT;
            case kZoneLeft:
                return HTLEFT;
            case kZoneRight:
                return HTRIGHT;
            case kZoneTop:
                return HTTOP;
            case kZoneBottom:
                return HTBOTTOM;
            case kZoneMove:
                return HTCAPTION;
            }
            // In move / resize mode the whole window can be dragged.
            return app.m_editMode ? HTCAPTION : HTTRANSPARENT;
        }

        // The separate output does its own dragging and resizing. Windows' own would give it the keyboard.
        void holdOutput()
        {
            GetCursorPos( &app.m_heldFrom );
            const ULONGLONG now   = GetTickCount64();
            const bool      twice = now - app.m_pressedAt <= GetDoubleClickTime() &&
                                    std::abs( app.m_heldFrom.x - app.m_pressedWhere.x ) <= GetSystemMetrics( SM_CXDOUBLECLK ) &&
                                    std::abs( app.m_heldFrom.y - app.m_pressedWhere.y ) <= GetSystemMetrics( SM_CYDOUBLECLK );
            app.m_pressedAt       = twice ? 0 : now;
            app.m_pressedWhere    = app.m_heldFrom;
            if ( twice )
            {
                toggleFullscreen();
                selectOutput();
                return;
            }
            GetWindowRect( app.m_hwnd, &app.m_heldRect );
            app.m_heldZone = zoneAt( app.m_heldFrom );
            app.m_shake    = {};
            app.m_held = app.m_sizing = true;
            SetCapture( app.m_hwnd );
            app.m_drag.press( app.m_hwnd, app.m_heldFrom );
            // Clicking the picture goes to the program in it, so that it can be used straight away.
            if ( const HWND window = snappedApplication() )
            {
                SetForegroundWindow( window );
            }
            selectOutput();
        }

        void moveHeldOutput()
        {
            POINT cursor{};
            GetCursorPos( &cursor );
            const int dx   = cursor.x - app.m_heldFrom.x;
            const int dy   = cursor.y - app.m_heldFrom.y;
            RECT      r    = app.m_heldRect;
            const int zone = app.m_heldZone;
            if ( !zone || ( zone & kZoneMove ) )
            {
                OffsetRect( &r, dx, dy );
                app.m_drag.moving( app.m_hwnd, r, []( const RECT& target ) { return target; } );
                if ( std::abs( dx ) > GetSystemMetrics( SM_CXDRAG ) || std::abs( dy ) > GetSystemMetrics( SM_CYDRAG ) )
                {
                    app.m_trueFull = false; // dragged away
                }
                if ( app.m_drag.snapped() )
                {
                    dropTrueSize();
                }
            }
            else
            {
                if ( dx || dy )
                {
                    dropTrueSize();
                }
                if ( zone & kZoneLeft )
                {
                    r.left = std::min( r.left + dx, r.right - kSmallestWidth );
                }
                if ( zone & kZoneRight )
                {
                    r.right = std::max( r.right + dx, r.left + kSmallestWidth );
                }
                if ( zone & kZoneTop )
                {
                    r.top = std::min( r.top + dy, r.bottom - 240 );
                }
                if ( zone & kZoneBottom )
                {
                    r.bottom = std::max( r.bottom + dy, r.top + 240 );
                }
                if ( app.m_lockAspect && !freeShape() )
                {
                    const bool   left   = zone & kZoneLeft;
                    const bool   right  = zone & kZoneRight;
                    const bool   top    = zone & kZoneTop;
                    const bool   bottom = zone & kZoneBottom;
                    const WPARAM edge   = top      ? ( left    ? WMSZ_TOPLEFT
                                                       : right ? WMSZ_TOPRIGHT
                                                               : WMSZ_TOP )
                                          : bottom ? ( left    ? WMSZ_BOTTOMLEFT
                                                       : right ? WMSZ_BOTTOMRIGHT
                                                               : WMSZ_BOTTOM )
                                          : left   ? WMSZ_LEFT
                                                   : WMSZ_RIGHT;
                    keepAspect( edge, r );
                }
            }
            SetWindowPos( app.m_hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE );
        }

        void releaseOutput()
        {
            if ( !app.m_held )
            {
                return;
            }
            app.m_held = app.m_sizing = false; // first: releasing the capture calls back here
            app.m_drag.end( app.m_hwnd );
            ReleaseCapture();
        }

    } // namespace overlay
} // namespace crt
