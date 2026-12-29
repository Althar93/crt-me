// What is kept in files beside the program: the settings and the screenshots.
#include "platform/windows/app.h"

#include <functional>

namespace crt
{
    namespace overlay
    {

        namespace
        {

            // The settings file's rectangles, to and from Windows' own.
            Rect toRect( const RECT& r )
            {
                return { r.left, r.top, r.right, r.bottom };
            }

            RECT toWindows( const Rect& r )
            {
                return { r.m_left, r.m_top, r.m_right, r.m_bottom };
            }

        } // namespace

        std::filesystem::path programFolder()
        {
            wchar_t exe[MAX_PATH];
            GetModuleFileNameW( nullptr, exe, MAX_PATH );
            return std::filesystem::path( exe ).parent_path();
        }

        // Screenshots go beside the program.
        std::wstring screenshotFolder()
        {
            return programFolder().wstring();
        }

        std::filesystem::path settingsFile()
        {
            return programFolder() / L"crt-me.settings.json";
        }

        // The dimming and the monitor's width have no menu entry, so a change saved to the file by hand is taken up.
        void rereadDim()
        {
            std::error_code gone;
            const std::filesystem::file_time_type stamp = std::filesystem::last_write_time( settingsFile(), gone );
            if ( gone || stamp == app.m_settingsStamp )
            {
                return;
            }
            app.m_settingsStamp = stamp;
            std::ifstream in( settingsFile(), std::ios::binary );
            std::string   text( 64 * 1024, '\0' );
            in.read( text.data(), std::streamsize( text.size() ) );
            text.resize( size_t( in.gcount() ) );
            UserState state;
            state.m_dimPercent           = app.m_dimPercent;
            state.m_fullscreenDimPercent = app.m_fullDimPercent;
            state.m_lockHotkey           = app.m_lockHotkey;
            state.m_screenshotHotkey     = app.m_screenshotHotkey;
            state.m_monitorWidthMm       = app.m_monitorWidthMm;
            if ( fromJson( text, state ) )
            {
                if ( state.m_lockHotkey != app.m_lockHotkey || state.m_screenshotHotkey != app.m_screenshotHotkey )
                {
                    app.m_lockHotkey       = state.m_lockHotkey;
                    app.m_screenshotHotkey = state.m_screenshotHotkey;
                    registerHotkeys();
                }
                app.m_dimPercent     = state.m_dimPercent;
                app.m_fullDimPercent = state.m_fullscreenDimPercent;
                app.m_monitorWidthMm = state.m_monitorWidthMm;
            }
        }

        // Writes the settings file if anything has changed since it was last written.
        void saveState()
        {
            if ( !app.m_remember )
            {
                return;
            }
            rereadDim(); // before it could be written over
            UserState state;
            state.m_settings             = app.m_settings;
            state.m_lockAspect           = app.m_lockAspect;
            state.m_separateFrames       = app.m_separateFrames;
            state.m_trueSize             = app.m_trueSize;
            state.m_trueFull             = app.m_trueFull;
            state.m_monitorWidthMm       = app.m_monitorWidthMm;
            state.m_matchPixels          = app.m_matchPixels;
            state.m_jpeg                 = app.m_shotJpeg;
            state.m_realWarmUp           = app.m_realWarmUp;
            state.m_realShutDown         = app.m_realShutDown;
            state.m_dimPercent           = app.m_dimPercent;
            state.m_fullscreenDimPercent = app.m_fullDimPercent;
            state.m_lockHotkey           = app.m_lockHotkey;
            state.m_screenshotHotkey     = app.m_screenshotHotkey;
            RECT output{};
            GetWindowRect( app.m_hwnd, &output );
            state.m_output = toRect( output );
            if ( app.m_separateFrames )
            {
                state.m_source = toRect( app.m_source.sourceRect() );
            }
            state.m_sourceScale    = app.m_source.scale();
            state.m_sourceExact    = app.m_source.exact();
            state.m_unit           = app.m_unitFile;
            const std::string text = toJson( state );
            if ( text == app.m_savedState )
            {
                return;
            }
            // Written aside and then renamed, so that a crash cannot leave half a file.
            const std::filesystem::path file  = settingsFile();
            const std::filesystem::path aside = file.wstring() + L".new";
            const std::function<bool( const std::filesystem::path& )> write = [&text]( const std::filesystem::path& to )
            {
                std::ofstream out( to, std::ios::binary | std::ios::trunc );
                out << text;
                out.close();
                return !out.fail();
            };
            bool saved = write( aside ) && MoveFileExW( aside.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING );
            // An editor with the file open can stop it being replaced but still let it be written to.
            if ( !saved && write( file ) )
            {
                saved = true;
                DeleteFileW( aside.c_str() );
            }
            if ( saved )
            {
                app.m_savedState = text;
                std::error_code ignored;
                app.m_settingsStamp = std::filesystem::last_write_time( file, ignored );
            }
            else if ( !app.m_saveFailed )
            {
                notify( L"Settings could not be saved. Is " + file.filename().wstring() + L" open or read-only?" );
            }
            app.m_saveFailed = !saved;
        }

        UserState loadState()
        {
            UserState     state;
            std::ifstream in( settingsFile(), std::ios::binary );
            if ( in )
            {
                app.m_savedState.assign( std::istreambuf_iterator<char>( in ), {} );
                fromJson( app.m_savedState, state ); // unreadable: the defaults, rewritten in a moment
            }
            return state;
        }

        // Saves the tube's picture at the overlay's size. The overlay hides itself from screen capture,
        // so ordinary screenshot tools cannot do this.
        bool saveScreenshot( const std::wstring& folder, std::wstring& path )
        {
            RECT client;
            GetClientRect( app.m_hwnd, &client );
            View view      = currentView();
            view.m_seconds = 0;                                   // leaves the supply and trails where they are
            std::copy( app.m_lens, app.m_lens + 3, view.m_lens ); // the magnifying glass, if it is out on the picture
            double gpuMs = 0;
            Image  image{ UINT( client.right ), UINT( client.bottom ), {} };
            if ( app.m_renderer.sourceWidth() <= 0 || !image.m_width || !image.m_height )
            {
                return false;
            }
            // The benchmark's panel is part of the picture while it is showing.
            view.m_readout = app.m_readout;
            if ( app.m_readout )
            {
                placeChart( app.m_renderer, view, client.right, client.bottom, view.m_uiScale );
            }
            const Signalled as = signalled( view, app.m_tube, app.m_settings, showingImage(), sourceEnlargement() );
            // As a camera would take it, with a shutter open over several fields: the colour carrier's
            // pattern, and an interlaced picture's two halves, blend as they do to the eye. Averaging them
            // stands in for the phosphor's trails, which would pile up over repeated draws.
            crt::Settings settings = as.m_settings;
            settings.m_trails = settings.m_faintTail = false;
            std::vector<std::vector<std::uint8_t>> fields;
            drawFields( app.m_renderer, image.m_width, image.m_height, view, as.m_tube, settings, kShotFields, false, 0, gpuMs,
                        [&]( std::vector<std::uint8_t>&& field ) { fields.push_back( std::move( field ) ); } );
            image.m_bgra = blendShot( fields, false );

            SYSTEMTIME now;
            GetLocalTime( &now );
            // The set and what it was fed (its unit file, input and signal), then when.
            constexpr const wchar_t* inputs[]{ L"rgb", L"svideo", L"composite", L"rf", L"vga" }; // as crt::Connection
            constexpr const wchar_t* signals[]{ L"pal", L"ntsc", L"c64", L"native" };    // as crt::Standard
            wchar_t                  taken[32];
            swprintf_s( taken, L"%04u%02u%02u-%02u%02u%02u-%03u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds );
            std::wstring name = app.m_unitFile.empty() ? std::wstring( L"built-in" ) : std::filesystem::path( app.m_unitFile ).stem().wstring();
            name += L"_" + std::wstring( inputs[int( app.m_settings.m_connection )] );
            name += L"_" + std::wstring( signals[int( app.m_settings.m_standard )] );
            if ( app.m_settings.interlacing() )
            {
                name += app.m_settings.m_standard == crt::Standard::Ntsc ? L"-480i" : L"-576i";
            }
            if ( !app.m_settings.m_enabled )
            {
                name += L"_effect-off";
            }
            name += L"_" + std::wstring( taken ) + ( app.m_shotJpeg ? L".jpg" : L".png" );
            path = ( std::filesystem::path( folder ) / name ).wstring();
            saveImage( path, image );
            return true;
        }

        void takeScreenshot()
        {
            try
            {
                std::wstring path;
                if ( saveScreenshot( screenshotFolder(), path ) )
                {
                    notify( L"Saved " + std::filesystem::path( path ).filename().wstring() + L". Click to open the folder." );
                }
                else
                {
                    notify( L"There is no picture to save yet." );
                }
            }
            catch ( const winrt::hresult_error& error )
            {
                notify( L"Screenshot failed: " + std::wstring( error.message() ) );
            }
            catch ( const std::exception& )
            {
                notify( L"Screenshot failed: the folder could not be used." );
            }
        }

        void openScreenshotFolder()
        {
            try
            {
                ShellExecuteW( nullptr, L"open", screenshotFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL );
            }
            catch ( const std::exception& )
            {
                notify( L"The screenshot folder could not be opened." );
            }
            catch ( const winrt::hresult_error& )
            {
                notify( L"The screenshot folder could not be opened." );
            }
        }

        // Everything the settings file remembers, back to how a first run has it. Screenshots and unit
        // files are not touched.
        void resetSettings()
        {
            setEditMode( false );
            setSeparateFrames( false );
            const UserState fresh;
            app.m_settings       = fresh.m_settings;
            app.m_lockAspect     = fresh.m_lockAspect;
            app.m_trueSize       = fresh.m_trueSize;
            app.m_trueFull       = fresh.m_trueFull;
            app.m_monitorWidthMm = fresh.m_monitorWidthMm;
            app.m_matchPixels    = fresh.m_matchPixels;
            app.m_shotJpeg       = fresh.m_jpeg;
            app.m_realWarmUp     = fresh.m_realWarmUp;
            app.m_realShutDown   = fresh.m_realShutDown;
            app.m_dimPercent     = fresh.m_dimPercent;
            app.m_fullDimPercent = fresh.m_fullscreenDimPercent;
            setLocked( false );
            setReadout( false );
            app.m_lockHotkey       = fresh.m_lockHotkey;
            app.m_screenshotHotkey = fresh.m_screenshotHotkey;
            registerHotkeys();
            app.m_detectedScale = 0;
            app.m_lookedAt      = {};
            app.m_beforeFull    = {};
            chooseUnit( fresh.m_unit );
            // The window as at a first start: in the middle of the main screen, 4:3, 60% of its height.
            const int screenW = GetSystemMetrics( SM_CXSCREEN );
            const int screenH = GetSystemMetrics( SM_CYSCREEN );
            const int height  = screenH * 3 / 5;
            const int width   = height * 4 / 3;
            SetWindowPos( app.m_hwnd, nullptr, ( screenW - width ) / 2, ( screenH - height ) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE );
            app.m_introUntil = GetTickCount64() + kIntroMs;
            followMonitor();
            redraw();
        }

        void restoreState()
        {
            const UserState state = loadState();
            app.m_settings        = state.m_settings;
            if ( app.m_settings.m_standard == crt::Standard::C64Pal )
            {
                app.m_settings.m_signalWidth = 410; // the green frame moves in multiples of this
            }
            // A set that is saved but can no longer be read, or none, gives the default.
            chooseUnit( state.m_unit );
            if ( state.m_unit.empty() || app.m_unitFile != state.m_unit )
            {
                chooseUnit( kDefaultUnit );
            }
            app.m_lockAspect       = state.m_lockAspect;
            app.m_trueSize         = state.m_trueSize;
            app.m_trueFull         = state.m_trueFull;
            app.m_monitorWidthMm   = state.m_monitorWidthMm;
            app.m_matchPixels      = state.m_matchPixels;
            app.m_shotJpeg         = state.m_jpeg;
            app.m_realWarmUp       = state.m_realWarmUp;
            app.m_realShutDown     = state.m_realShutDown;
            app.m_dimPercent       = state.m_dimPercent;
            app.m_fullDimPercent   = state.m_fullscreenDimPercent;
            app.m_lockHotkey       = state.m_lockHotkey;
            app.m_screenshotHotkey = state.m_screenshotHotkey;
            // A position is only used if a monitor is still there.
            const std::function<bool( const RECT& )> onScreen = []( const RECT& r )
            { return !IsRectEmpty( &r ) && MonitorFromRect( &r, MONITOR_DEFAULTTONULL ); };
            const std::function<void()> moveOutput = [&]
            {
                const RECT r = toWindows( state.m_output );
                if ( onScreen( r ) )
                {
                    SetWindowPos( app.m_hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE );
                }
            };
            moveOutput();
            if ( state.m_separateFrames )
            {
                setSeparateFrames( true );
                const RECT source = toWindows( state.m_source );
                if ( onScreen( source ) )
                {
                    if ( state.m_sourceExact )
                    {
                        app.m_source.setArea( source );
                    }
                    else
                    {
                        app.m_source.place( state.m_source.m_left, state.m_source.m_top, state.m_sourceScale );
                    }
                }
            }
            app.m_remember = true;
        }

    } // namespace overlay
} // namespace crt
