// The tray icon, its menu and notices.
#include "platform/windows/app.h"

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

        void showTrayMenu()
        {
            HMENU menu = CreatePopupMenu();
            HMENU into = menu; // the menu that item() and line() add to
            auto  item = [&into]( UINT id, const wchar_t* text, bool checked, bool usable = true )
            { AppendMenuW( into, MF_STRING | ( checked ? MF_CHECKED : 0u ) | ( usable ? 0u : MF_GRAYED ), id, text ); };
            auto line = [&into] { AppendMenuW( into, MF_SEPARATOR, 0, nullptr ); };
            // Fills a submenu and hangs it on the current one. DestroyMenu(menu) frees it too.
            auto group = [&into]( const wchar_t* text, auto fill, bool usable = true )
            {
                const HMENU parent = into;
                const HMENU child  = CreatePopupMenu();
                into               = child;
                fill();
                into = parent;
                AppendMenuW( parent, MF_POPUP | ( usable ? 0u : MF_GRAYED ), reinterpret_cast<UINT_PTR>( child ), text );
            };
            const crt::Settings& s    = app.m_settings;
            const bool           ntsc = s.m_standard == crt::Standard::Ntsc;
            const bool           rgb  = s.m_connection == crt::Connection::Rgb;

            item( kMenuEdit, L"Move / resize\tCtrl+Alt+C", app.m_editMode );
            item( kMenuCrt, L"CRT effect", s.m_enabled );
            line();
            // Read afresh each time, so that files added or removed show without a restart.
            app.m_unitList.clear();
            group( L"TV unit",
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
                           item( kMenuUnitFirst + UINT( app.m_unitList.size() ), label.c_str(), app.m_unitFile == file );
                           app.m_unitList.push_back( file );
                       }
                       line();
                       item( kMenuUnitFolder, L"Open units folder", false );
                   } );
            group( L"Signal",
                   [&]
                   {
                       item( kMenuPal, L"PAL (50 Hz)", s.m_standard == crt::Standard::Pal, ( app.m_unit.m_signals & 1 ) != 0 );
                       item( kMenuNtsc, L"NTSC (60 Hz)", ntsc, ( app.m_unit.m_signals & 2 ) != 0 );
                       item( kMenuC64, L"Commodore 64, PAL (50.12 Hz)", s.m_standard == crt::Standard::C64Pal, ( app.m_unit.m_signals & 4 ) != 0 );
                       item( kMenuNative, L"Native: the source's resolution (not a broadcast signal)", s.m_standard == crt::Standard::Native,
                             ( app.m_unit.m_signals & 8 ) != 0 );
                       line();
                       // Native takes its line count from the source, so there is none to choose.
                       const bool sized = s.m_standard != crt::Standard::Native;
                       const bool pal   = s.m_standard == crt::Standard::Pal;
                       const bool woven = s.interlacing();
                       item( kMenuLines240, L"240 lines (progressive)", sized && !woven && s.m_signalHeight == 240, sized );
                       item( kMenuLines288, L"288 lines (PAL, progressive)", sized && !woven && s.m_signalHeight == 288, sized && !ntsc );
                       item( kMenuLines480, L"480 lines (NTSC, interlaced)", woven && ntsc, ntsc );
                       item( kMenuLines576, L"576 lines (PAL, interlaced)", woven && pal, pal );
                       line();
                       item( kMenuMatchPixels, L"Auto-detect source scaling (2x, 3x, 4x\u2026)", app.m_matchPixels );
                       const int found = app.m_image.m_width ? app.m_imageScale : app.m_detectedScale;
                       if ( app.m_matchPixels && found > 1 )
                       {
                           const std::wstring text = L"Detected: " + std::to_wstring( found ) + L"x pixels";
                           item( 0, text.c_str(), false, false );
                       }
                   } );
            group( L"Input",
                   [&]
                   {
                       item( kMenuRgb, L"RGB", rgb, ( app.m_unit.m_inputs & 1 ) != 0 );
                       item( kMenuSVideo, L"S-Video", s.m_connection == crt::Connection::SVideo, ( app.m_unit.m_inputs & 2 ) != 0 );
                       item( kMenuComposite, L"Composite", s.m_connection == crt::Connection::Composite, ( app.m_unit.m_inputs & 4 ) != 0 );
                       item( kMenuRf, L"Aerial / RF", s.m_connection == crt::Connection::Rf, ( app.m_unit.m_inputs & 8 ) != 0 );
                   } );
            line();
            group( L"Effects",
                   [&]
                   {
                       item( 0, L"Simulated", false, false ); // a heading
                       // RGB has no separate colour signal to bleed.
                       group(
                           rgb ? L"Colour bleed (not on RGB)" : L"Colour bleed",
                           [&]
                           {
                               item( kMenuBleedOff, L"Off", s.m_bleed == 0 );
                               item( kMenuBleedTypical, L"Typical", s.m_bleed == 1 );
                               item( kMenuBleedHeavy, L"Heavy", s.m_bleed == 2 );
                           },
                           !rgb );
                       group( L"Phosphor and tube",
                              [&]
                              {
                                  item( kMenuSaturation, L"Phosphor saturation", s.m_saturation );
                                  item( kMenuScatter, L"Electron scatter", s.m_scatter );
                                  item( kMenuDoming, L"Mask doming", s.m_doming );
                                  item( kMenuTail, L"Long faint tail", s.m_faintTail );
                              } );
                       group( L"Set condition",
                              [&]
                              {
                                  item( kMenuIdeal, L"Faultless", s.m_condition == crt::Condition::Ideal );
                                  item( kMenuTypical, L"Typical", s.m_condition == crt::Condition::Typical );
                                  item( kMenuWorn, L"Worn", s.m_condition == crt::Condition::Worn );
                              } );
                       group( L"White point",
                              [&]
                              {
                                  item( kMenuWhite9300, L"9300 K", s.m_white9300K );
                                  item( kMenuWhiteD65, L"D65", !s.m_white9300K );
                              } );
                       item( kMenuDrive, L"Contrast and colour drive\u2026",
                             s.m_contrast != 100 || s.m_drive[0] != 100 || s.m_drive[1] != 100 || s.m_drive[2] != 100 );
                       group( L"Glare",
                              [&]
                              {
                                  item( kMenuRoomDark, L"Dark", s.m_room == 0 );
                                  item( kMenuRoomDim, L"Dim", s.m_room == 1 );
                                  item( kMenuRoomLit, L"Lit", s.m_room == 2 );
                              } );
                       item( kMenuCurved, L"Curved faceplate", s.m_curved );
                       item( kMenuHalation, L"Halation", s.m_halation );
                       item( kMenuOverscan, L"Overscan (as much as the set's)", s.m_overscan );
                       item( kMenuHighQuality, L"High quality target (large VRAM cost)", s.m_highQuality );
                       item( kMenuWarmUp, L"Realistic warm-up", app.m_realWarmUp );
                       item( kMenuShutDown, L"Realistic shut-down", app.m_realShutDown );
                       item( kMenuDegauss, L"Degauss", false );
                       line();
                       item( 0, L"Emulated", false, false );
                       item( kMenuTrails, L"Phosphor trails (emulated)", s.m_trails );
                       group( L"Phosphor grain (emulated)",
                              [&]
                              {
                                  item( kMenuGrainOff, L"Off", s.m_grain == 0 );
                                  item( kMenuGrainLow, L"Low", s.m_grain == 1 );
                                  item( kMenuGrainMedium, L"Medium", s.m_grain == 2 );
                                  item( kMenuGrainHigh, L"High", s.m_grain == 3 );
                              } );
                       item( kMenuBurnIn, L"Burn-in (emulated, sped up)", s.m_burnIn );
                       item( kMenuRollingScan, L"Rolling scan (emulated)", s.m_rollingScan );
                       group( L"Brightness (emulated)",
                              [&]
                              {
                                  item( kMenuExposure, L"Tone mapped, exposure slider\u2026", s.m_toneExposure > 0 );
                                  item( kMenuBrightOff, L"Off: the tube's own light", s.m_toneExposure == 0 );
                              } );
                       item( kMenuBloom, L"Bloom, with the tone map (emulated)", s.m_bloom, s.m_toneExposure > 0 );
                       item( kMenuSoftEdge, L"Shadow around the set (emulated)", s.m_softEdge );
                   } );
            group( L"Frame and snapping",
                   [&]
                   {
                       item( kMenuAspect, L"Lock picture shape", app.m_lockAspect );
                       item( kMenuTrueSize, trueSizeLabel().c_str(), app.m_trueSize, app.m_unit.m_tube.m_fit != crt::Fit::Match );
                       item( kMenuFrames, L"Separate source (green) and output (yellow)", app.m_separateFrames );
                   } );
            line();
            item( kMenuLock, ( L"Lock: leave the mouse alone\t" + app.m_lockHotkey ).c_str(), app.m_locked );
            if ( app.m_settings.m_wearPercent )
            {
                item( kMenuRepair, ( L"Wear from shaking (emulated): " + std::to_wstring( app.m_settings.m_wearPercent ) + L"% (repair)" ).c_str(), false );
            }
            item( kMenuReset, L"Reset settings to default...", false );
            item( kMenuDocs, L"Documentation", false );
            item( kMenuAbout, L"About", app.m_aboutSince != 0 );
            line();
            item( kMenuOpenImage, L"Open image...", false );
            if ( app.m_image.m_width )
            {
                item( kMenuCloseImage, L"Back to the screen\tEsc", false );
            }
            group( L"Screenshots",
                   [&]
                   {
                       item( kMenuShot, ( L"Save screenshot\t" + app.m_screenshotHotkey ).c_str(), false );
                       item( kMenuShotFolder, L"Open screenshots folder", false );
                       line();
                       item( kMenuShotPng, L"Save as PNG", !app.m_shotJpeg );
                       item( kMenuShotJpg, L"Save as JPG", app.m_shotJpeg );
                   } );
            group( L"Debug",
                   [&]
                   {
                       item( kMenuReadout, L"Benchmark: show FPS, latency and costs", app.m_readout );
                       item( kMenuTestCard, L"Test card", app.m_testCard );
                   } );
            line();
            item( kMenuExit, L"Exit", false );

            POINT cursor;
            GetCursorPos( &cursor );
            app.m_menuOpen = true;
            SetForegroundWindow( app.m_hwnd );
            TrackPopupMenu( menu, TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, app.m_hwnd, nullptr );
            DestroyMenu( menu );
            returnFocus();
            app.m_menuOpen = false;
        }

        // What a choice from the menu, or a button that stands for one, does.
        void menuCommand( UINT id )
        {
            if ( id >= kMenuUnitFirst && id - kMenuUnitFirst < app.m_unitList.size() )
            {
                pickUnit( app.m_unitList[id - kMenuUnitFirst] );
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
            case kMenuBrightOff:
                app.m_settings.m_toneExposure = 0;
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
            case kMenuWhite9300:
                app.m_settings.m_white9300K = true;
                break;
            case kMenuWhiteD65:
                app.m_settings.m_white9300K = false;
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
