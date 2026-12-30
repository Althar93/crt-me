// The tray icon, its menu and notices.
#include "platform/windows/app.h"

#include <functional>

namespace crt
{
    namespace overlay
    {

        void notify( const std::wstring& text )
        {
            NOTIFYICONDATAW data{ sizeof( data ) };
            data.hWnd        = app.m_hwnd;
            data.uID         = 1;
            data.uFlags      = NIF_INFO;
            data.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
            wcscpy_s( data.szInfoTitle, L"crt-me" );
            wcsncpy_s( data.szInfo, text.c_str(), _TRUNCATE );
            Shell_NotifyIconW( NIM_MODIFY, &data );
        }

        void trayIcon( DWORD action )
        {
            NOTIFYICONDATAW data{ sizeof( data ) };
            data.hWnd             = app.m_hwnd;
            data.uID              = 1;
            data.uFlags           = NIF_MESSAGE | NIF_ICON | NIF_TIP;
            data.uCallbackMessage = kTrayMessage;
            // At the tray's own size, so that the small drawing is used and not a shrunken large one.
            data.hIcon = static_cast<HICON>( LoadImageW( GetModuleHandleW( nullptr ), MAKEINTRESOURCEW( 1 ), IMAGE_ICON, GetSystemMetrics( SM_CXSMICON ),
                                                         GetSystemMetrics( SM_CYSMICON ), LR_SHARED ) );
            wcscpy_s( data.szTip, L"crt-me (Ctrl+Alt+C: move/resize; Shift while moving: snap)" );
            Shell_NotifyIconW( action, &data );
        }

        namespace
        {

            //! Adds to a popup menu, or to the submenu that group() is filling.
            struct TrayMenu
            {
                HMENU m_into;

                void item( UINT id, const wchar_t* text, bool checked, bool usable = true ) const
                {
                    AppendMenuW( m_into, MF_STRING | ( checked ? MF_CHECKED : 0u ) | ( usable ? 0u : MF_GRAYED ), id, text );
                }

                void line() const
                {
                    AppendMenuW( m_into, MF_SEPARATOR, 0, nullptr );
                }

                //! Fills a submenu and hangs it on the current one. DestroyMenu of the whole menu frees it too.
                void group( const wchar_t* text, const std::function<void()>& fill, bool usable = true )
                {
                    const HMENU parent = m_into;
                    const HMENU child  = CreatePopupMenu();
                    m_into             = child;
                    fill();
                    m_into = parent;
                    AppendMenuW( parent, MF_POPUP | ( usable ? 0u : MF_GRAYED ), reinterpret_cast<UINT_PTR>( child ), text );
                }
            };

        } // namespace

        void showTrayMenu()
        {
            HMENU                menu = CreatePopupMenu();
            TrayMenu             tray{ menu };
            const crt::Settings& s    = app.m_settings;
            const bool           ntsc = s.m_standard == crt::Standard::Ntsc;
            const bool           rgb  = s.m_connection == crt::Connection::Rgb || s.m_connection == crt::Connection::Vga;

            tray.item( kMenuEdit, L"Move / resize\tCtrl+Alt+C", app.m_editMode );
            tray.item( kMenuCrt, L"CRT effect", s.m_enabled );
            tray.line();
            // Read afresh each time, so that files added or removed show without a restart.
            app.m_unitList.clear();
            tray.group( L"TV unit",
                        [&]
                        {
                            for ( const std::wstring& file : unitChoices() )
                            {
                                Unit         unit;
                                std::wstring error;
                                std::wstring label;
                                const bool   good = readUnit( unitsFolder() / file, unit, error );
                                label             = good ? unit.m_name : file + L" (has a mistake: choose to see it)";
                                for ( size_t at = label.find( L'&' ); at != std::wstring::npos; at = label.find( L'&', at + 2 ) )
                                {
                                    label.insert( at, 1, L'&' ); // a single & would underline the next letter
                                }
                                tray.item( kMenuUnitFirst + UINT( app.m_unitList.size() ), label.c_str(), app.m_unitFile == file );
                                app.m_unitList.push_back( file );
                            }
                            tray.line();
                            tray.item( kMenuUnitFolder, L"Open units folder", false );
                        } );
            tray.group( L"Signal",
                        [&]
                        {
                            tray.item( kMenuPal, L"PAL (50 Hz)", s.m_standard == crt::Standard::Pal, ( app.m_unit.m_signals & 1 ) != 0 );
                            tray.item( kMenuNtsc, L"NTSC (60 Hz)", ntsc, ( app.m_unit.m_signals & 2 ) != 0 );
                            tray.item( kMenuC64, L"Commodore 64, PAL (50.12 Hz)", s.m_standard == crt::Standard::C64Pal, ( app.m_unit.m_signals & 4 ) != 0 );
                            tray.item( kMenuNative, L"Native: the source's resolution (not a broadcast signal)", s.m_standard == crt::Standard::Native,
                                       ( app.m_unit.m_signals & 8 ) != 0 );
                            tray.line();
                            // Native takes its line count from the source, so there is none to choose.
                            const bool sized = s.m_standard != crt::Standard::Native;
                            const bool pal   = s.m_standard == crt::Standard::Pal;
                            const bool woven = s.interlacing();
                            tray.item( kMenuLines240, L"240 lines (progressive)", sized && !woven && s.m_signalHeight == 240, sized );
                            tray.item( kMenuLines288, L"288 lines (PAL, progressive)", sized && !woven && s.m_signalHeight == 288, sized && !ntsc );
                            tray.item( kMenuLines480, L"480 lines (NTSC, interlaced)", woven && ntsc, ntsc );
                            tray.item( kMenuLines576, L"576 lines (PAL, interlaced)", woven && pal, pal );
                            tray.line();
                            tray.item( kMenuMatchPixels, L"Auto-detect source scaling (2x, 3x, 4x\u2026)", app.m_matchPixels );
                            const int found = app.m_image.m_width ? app.m_imageScale : app.m_detectedScale;
                            if ( app.m_matchPixels && found > 1 )
                            {
                                const std::wstring text = L"Detected: " + std::to_wstring( found ) + L"x pixels";
                                tray.item( 0, text.c_str(), false, false );
                            }
                        } );
            tray.group( L"Input",
                        [&]
                        {
                            tray.item( kMenuRgb, L"RGB", s.m_connection == crt::Connection::Rgb, ( app.m_unit.m_inputs & 1 ) != 0 );
                            tray.item( kMenuSVideo, L"S-Video", s.m_connection == crt::Connection::SVideo, ( app.m_unit.m_inputs & 2 ) != 0 );
                            tray.item( kMenuComposite, L"Composite", s.m_connection == crt::Connection::Composite, ( app.m_unit.m_inputs & 4 ) != 0 );
                            tray.item( kMenuRf, L"Aerial / RF", s.m_connection == crt::Connection::Rf, ( app.m_unit.m_inputs & 8 ) != 0 );
                            tray.item( kMenuVga, L"VGA", s.m_connection == crt::Connection::Vga, ( app.m_unit.m_inputs & 16 ) != 0 );
                        } );
            tray.line();
            tray.item( kMenuDrive, L"Contrast, colour, tint and drive\u2026",
                       s.m_contrast != 100 || s.m_colour != 100 || s.m_tint != 0 || s.m_drive[0] != 100 || s.m_drive[1] != 100 || s.m_drive[2] != 100 );
            tray.group( L"Effects",
                        [&]
                        {
                            tray.item( 0, L"Simulated", false, false ); // a heading
                            // RGB has no separate colour signal to bleed.
                            tray.group(
                                rgb ? L"Colour bleed (not on RGB)" : L"Colour bleed",
                                [&]
                                {
                                    tray.item( kMenuBleedOff, L"Off", s.m_bleed == 0 );
                                    tray.item( kMenuBleedTypical, L"Typical", s.m_bleed == 1 );
                                    tray.item( kMenuBleedHeavy, L"Heavy", s.m_bleed == 2 );
                                },
                                !rgb );
                            tray.group( L"Phosphor and tube",
                                        [&]
                                        {
                                            tray.item( kMenuSaturation, L"Phosphor saturation", s.m_saturation );
                                            tray.item( kMenuScatter, L"Electron scatter", s.m_scatter );
                                            tray.item( kMenuDoming, L"Mask doming", s.m_doming );
                                            tray.item( kMenuTail, L"Long faint tail", s.m_faintTail );
                                        } );
                            tray.group( L"Set condition",
                                        [&]
                                        {
                                            tray.item( kMenuIdeal, L"Faultless", s.m_condition == crt::Condition::Ideal );
                                            tray.item( kMenuTypical, L"Typical", s.m_condition == crt::Condition::Typical );
                                            tray.item( kMenuWorn, L"Worn", s.m_condition == crt::Condition::Worn );
                                        } );
                            tray.group( L"White point",
                                        [&]
                                        {
                                            const bool   own9300K = app.m_tube.m_whitePoint == crt::WhitePoint::K9300;
                                            const WCHAR* ownLabel = own9300K ? L"Set's own (9300 K)" : L"Set's own (D65)";
                                            tray.item( kMenuWhiteUnit, ownLabel, s.m_white == crt::WhiteChoice::Unit );
                                            tray.item( kMenuWhite9300, L"9300 K", s.m_white == crt::WhiteChoice::K9300 );
                                            tray.item( kMenuWhiteD65, L"D65", s.m_white == crt::WhiteChoice::D65 );
                                        } );
                            tray.group( L"Glare",
                                        [&]
                                        {
                                            tray.item( kMenuRoomDark, L"Dark", s.m_room == 0 );
                                            tray.item( kMenuRoomDim, L"Dim", s.m_room == 1 );
                                            tray.item( kMenuRoomLit, L"Lit", s.m_room == 2 );
                                        } );
                            tray.item( kMenuCurved, L"Curved faceplate", s.m_curved );
                            tray.item( kMenuHalation, L"Halation", s.m_halation );
                            tray.item( kMenuOverscan, L"Overscan (as much as the set's)", s.m_overscan );
                            tray.item( kMenuWarmUp, L"Realistic warm-up", app.m_realWarmUp );
                            tray.item( kMenuShutDown, L"Realistic shut-down", app.m_realShutDown );
                            tray.item( kMenuDegauss, L"Degauss", false );
                            tray.line();
                            tray.item( 0, L"Emulated", false, false );
                            tray.item( kMenuTrails, L"Phosphor trails (emulated)", s.m_trails );
                            tray.group( L"Phosphor grain (emulated)",
                                        [&]
                                        {
                                            tray.item( kMenuGrainOff, L"Off", s.m_grain == 0 );
                                            tray.item( kMenuGrainLow, L"Low", s.m_grain == 1 );
                                            tray.item( kMenuGrainMedium, L"Medium", s.m_grain == 2 );
                                            tray.item( kMenuGrainHigh, L"High", s.m_grain == 3 );
                                        } );
                            tray.item( kMenuBurnIn, L"Burn-in (emulated, sped up)", s.m_burnIn );
                            tray.item( kMenuRollingScan, L"Rolling scan (emulated)", s.m_rollingScan );
                            tray.item( kMenuExposure, L"Brightness (emulated)\u2026", false );
                            tray.item( kMenuBloom, L"Bloom (emulated)", s.m_bloom );
                            tray.item( kMenuSoftEdge, L"Shadow around the set (emulated)", s.m_softEdge );
                            tray.item( kMenuScreenGlow, L"Glow around a full screen (emulated)", s.m_screenGlow );
                        } );
            tray.group( L"Quality / Performance",
                        [&]
                        {
                            tray.item( kMenuPerformance, L"Performance mode", s.m_performanceMode );
                            tray.item( kMenuHighQuality, L"High quality target (large VRAM cost)", s.m_highQuality );
                        } );
            tray.group( L"Frame and snapping",
                        [&]
                        {
                            tray.item( kMenuAspect, L"Lock picture shape", app.m_lockAspect );
                            tray.item( kMenuTrueSize, trueSizeLabel().c_str(), app.m_trueSize, app.m_unit.m_tube.m_fit != crt::Fit::Match );
                            tray.item( kMenuFrames, L"Separate source (green) and output (yellow)", app.m_separateFrames );
                        } );
            tray.line();
            tray.item( kMenuLock, ( L"Lock: leave the mouse alone\t" + app.m_lockHotkey ).c_str(), app.m_locked );
            if ( app.m_settings.m_wearPercent )
            {
                tray.item( kMenuRepair, ( L"Wear from shaking (emulated): " + std::to_wstring( app.m_settings.m_wearPercent ) + L"% (repair)" ).c_str(),
                           false );
            }
            tray.item( kMenuReset, L"Reset settings to default...", false );
            tray.item( kMenuDocs, L"Documentation", false );
            tray.item( kMenuAbout, L"About", app.m_aboutSince != 0 );
            tray.line();
            tray.item( kMenuOpenImage, L"Open image...", false );
            if ( app.m_image.m_width )
            {
                tray.item( kMenuCloseImage, L"Back to the screen\tEsc", false );
            }
            tray.group( L"Screenshots",
                        [&]
                        {
                            tray.item( kMenuShot, ( L"Save screenshot\t" + app.m_screenshotHotkey ).c_str(), false );
                            tray.item( kMenuShotFolder, L"Open screenshots folder", false );
                            tray.line();
                            tray.item( kMenuShotPng, L"Save as PNG", !app.m_shotJpeg );
                            tray.item( kMenuShotJpg, L"Save as JPG", app.m_shotJpeg );
                        } );
            tray.group( L"Debug",
                        [&]
                        {
                            tray.item( kMenuReadout, L"Benchmark: show FPS, latency and costs", app.m_readout );
                            tray.item( kMenuTestCard, L"Test card", app.m_testCard );
                        } );
            tray.line();
            tray.item( kMenuExit, L"Exit", false );

            POINT cursor;
            GetCursorPos( &cursor );
            app.m_menuOpen = true;
            SetForegroundWindow( app.m_hwnd );
            const UINT chosen = UINT( TrackPopupMenu( menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, cursor.x, cursor.y, 0, app.m_hwnd, nullptr ) );
            DestroyMenu( menu );
            // Sliders are opened before the focus goes back, which would bring its program over the output
            // only for the output to come straight forward again.
            const bool sliders = chosen == kMenuDrive || chosen == kMenuExposure;
            if ( sliders )
            {
                menuCommand( chosen );
            }
            returnFocus();
            if ( chosen && !sliders )
            {
                PostMessageW( app.m_hwnd, WM_COMMAND, chosen, 0 );
            }
            app.m_menuOpen = false;
        }

        // What a choice from the menu, or a button that stands for one, does.
        void menuCommand( UINT id )
        {
            if ( id >= kMenuUnitFirst && id - kMenuUnitFirst < app.m_unitList.size() )
            {
                chooseUnit( app.m_unitList[id - kMenuUnitFirst] );
                redraw();
            }
            switch ( id )
            {
            case kMenuUnitFolder:
                ShellExecuteW( nullptr, L"open", unitsFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL );
                break;
            case kMenuBleedOff:
                app.m_settings.m_bleed = 0;
                break;
            case kMenuBleedTypical:
                app.m_settings.m_bleed = 1;
                break;
            case kMenuBleedHeavy:
                app.m_settings.m_bleed = 2;
                break;
            case kMenuShot:
                takeScreenshot();
                break;
            case kMenuShotFolder:
                openScreenshotFolder();
                break;
            case kMenuShotPng:
                app.m_shotJpeg = false;
                break;
            case kMenuShotJpg:
                app.m_shotJpeg = true;
                break;
            case kMenuMatchPixels:
                app.m_matchPixels = !app.m_matchPixels;
                if ( !app.m_matchPixels )
                {
                    forgetDetection();
                }
                app.m_lookedAt = {};
                break;
            case kMenuEdit:
                setEditMode( !app.m_editMode );
                break;
            case kMenuLock:
                setLocked( !app.m_locked );
                break;
            case kMenuRepair:
                app.m_settings.m_wearPercent = 0;
                showCaption( L"Repaired" );
                break;
            case kMenuAspect:
                app.m_lockAspect = !app.m_lockAspect;
                shapeToSet();
                break;
            case kMenuExit:
                beginExit();
                break;
            case kMenuTrueSize:
                app.m_trueSize = !app.m_trueSize;
                if ( app.m_trueSize )
                {
                    keepTrueSize();
                    showCaption( trueSizeLabel() );
                }
                else if ( app.m_trueFull )
                { // still full screen, now filling it
                    app.m_trueFull = false;
                    RECT now;
                    GetWindowRect( app.m_hwnd, &now );
                    const RECT full = fullScreenRect( now );
                    SetWindowPos( app.m_hwnd, nullptr, full.left, full.top, full.right - full.left, full.bottom - full.top, SWP_NOZORDER | SWP_NOACTIVATE );
                }
                break;
            case kMenuCrt:
                app.m_settings.m_enabled = !app.m_settings.m_enabled;
                break;
            case kMenuExposure:
                showExposureSlider();
                break;
            case kMenuDrive:
                showDriveSliders();
                break;
            case kMenuBloom:
                app.m_settings.m_bloom = !app.m_settings.m_bloom;
                break;
            case kMenuSoftEdge:
                app.m_settings.m_softEdge = !app.m_settings.m_softEdge;
                break;
            case kMenuScreenGlow:
                app.m_settings.m_screenGlow = !app.m_settings.m_screenGlow;
                break;
            case kMenuSaturation:
                app.m_settings.m_saturation = !app.m_settings.m_saturation;
                break;
            case kMenuScatter:
                app.m_settings.m_scatter = !app.m_settings.m_scatter;
                break;
            case kMenuDoming:
                app.m_settings.m_doming = !app.m_settings.m_doming;
                break;
            case kMenuTail:
                app.m_settings.m_faintTail = !app.m_settings.m_faintTail;
                break;
            case kMenuGrainOff:
                app.m_settings.m_grain = 0;
                break;
            case kMenuGrainLow:
                app.m_settings.m_grain = 1;
                break;
            case kMenuGrainMedium:
                app.m_settings.m_grain = 2;
                break;
            case kMenuGrainHigh:
                app.m_settings.m_grain = 3;
                break;
            case kMenuBurnIn:
                app.m_settings.m_burnIn = !app.m_settings.m_burnIn;
                break;
            case kMenuReadout:
                setReadout( !app.m_readout );
                break;
            case kMenuTestCard:
                app.m_testCard = !app.m_testCard;
                break;
            case kMenuOpenImage:
            {
                wchar_t       path[32768]{};
                OPENFILENAMEW open{ sizeof( open ) };
                open.hwndOwner   = app.m_hwnd;
                open.lpstrFilter = L"Pictures\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.webp\0All files\0*.*\0";
                open.lpstrFile   = path;
                open.nMaxFile    = DWORD( std::size( path ) );
                open.Flags       = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
                if ( GetOpenFileNameW( &open ) )
                {
                    openImage( path );
                }
                break;
            }
            case kMenuCloseImage:
                closeImage();
                break;
            case kMenuDocs:
                ShellExecuteW( nullptr, L"open", L"https://github.com/Althar93/crt-me", nullptr, nullptr, SW_SHOWNORMAL );
                break;
            case kMenuAbout:
                showAbout( !app.m_aboutSince );
                break;
            case kMenuReset:
                // Asked first: there is no undoing it.
                if ( MessageBoxW( nullptr, L"Put all settings, the TV unit and the window back to how they were at first?", L"CRT-me",
                                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST ) == IDYES )
                {
                    resetSettings();
                }
                break;
            case kMenuWhiteUnit:
                app.m_settings.m_white = crt::WhiteChoice::Unit;
                break;
            case kMenuWhite9300:
                app.m_settings.m_white = crt::WhiteChoice::K9300;
                break;
            case kMenuWhiteD65:
                app.m_settings.m_white = crt::WhiteChoice::D65;
                break;
            case kMenuCurved:
                app.m_settings.m_curved = !app.m_settings.m_curved;
                break;
            case kMenuHalation:
                app.m_settings.m_halation = !app.m_settings.m_halation;
                break;
            case kMenuRoomDark:
                app.m_settings.m_room = 0;
                break;
            case kMenuRoomDim:
                app.m_settings.m_room = 1;
                break;
            case kMenuRoomLit:
                app.m_settings.m_room = 2;
                break;
            case kMenuRgb:
                app.m_settings.m_connection = crt::Connection::Rgb;
                break;
            case kMenuSVideo:
                app.m_settings.m_connection = crt::Connection::SVideo;
                break;
            case kMenuComposite:
                app.m_settings.m_connection = crt::Connection::Composite;
                break;
            case kMenuRf:
                app.m_settings.m_connection = crt::Connection::Rf;
                break;
            case kMenuVga:
                app.m_settings.m_connection = crt::Connection::Vga;
                break;
            case kMenuLines240:
            case kMenuLines288:
            case kMenuLines480:
            case kMenuLines576:
                app.m_settings.m_interlaced   = id == kMenuLines480 || id == kMenuLines576;
                app.m_settings.m_signalHeight = id == kMenuLines240 || id == kMenuLines480 ? 240 : 288;
                showCaption( choiceCaption( kSourceButton ) );
                break;
            case kMenuC64:
                setStandard( crt::Standard::C64Pal );
                break;
            case kMenuNative:
                setStandard( crt::Standard::Native );
                break;
            case kMenuPal:
                setStandard( crt::Standard::Pal );
                break;
            case kMenuNtsc:
                setStandard( crt::Standard::Ntsc );
                break;
            case kMenuFrames:
                setSeparateFrames( !app.m_separateFrames );
                break;
            case kMenuIdeal:
                app.m_settings.m_condition = crt::Condition::Ideal;
                break;
            case kMenuTypical:
                app.m_settings.m_condition = crt::Condition::Typical;
                break;
            case kMenuWorn:
                app.m_settings.m_condition = crt::Condition::Worn;
                break;
            case kMenuPerformance:
                app.m_settings.m_performanceMode = !app.m_settings.m_performanceMode;
                break;
            case kMenuHighQuality:
                app.m_settings.m_highQuality = !app.m_settings.m_highQuality;
                break;
            case kMenuOverscan:
                app.m_settings.m_overscan = !app.m_settings.m_overscan;
                break;
            case kMenuTrails:
                app.m_settings.m_trails = !app.m_settings.m_trails;
                break;
            case kMenuRollingScan:
                app.m_settings.m_rollingScan = !app.m_settings.m_rollingScan;
                break;
            case kMenuDegauss:
                app.m_degaussedAt = seconds();
                break;
            case kMenuWarmUp:
                app.m_realWarmUp = !app.m_realWarmUp;
                break;
            case kMenuShutDown:
                app.m_realShutDown = !app.m_realShutDown;
                break;
            }
            if ( id == kMenuLines240 || id == kMenuLines288 || id == kMenuLines480 || id == kMenuLines576 )
            {
                app.m_chosenHeight = app.m_settings.m_signalHeight;
            }
            if ( app.m_separateFrames )
            {
                app.m_source.setSignal( app.m_settings.m_signalWidth, app.m_settings.pictureLines() );
            }
            redraw();
        }

    } // namespace overlay
} // namespace crt
