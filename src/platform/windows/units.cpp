// The TV unit in use, its inputs and signals, and the size of the signal sent to it.
#include "platform/windows/app.h"

namespace crt
{
    namespace overlay
    {

        std::filesystem::path unitsFolder()
        {
            return programFolder() / L"units";
        }

        bool readUnit( const std::filesystem::path& file, Unit& unit, std::wstring& error )
        {
            std::ifstream in( file, std::ios::binary );
            std::string   text( 64 * 1024, '\0' );
            in.read( text.data(), std::streamsize( text.size() ) );
            if ( !in.eof() )
            {
                error = in.gcount() ? L"the file is too large for a unit" : L"the file cannot be read";
                return false;
            }
            text.resize( size_t( in.gcount() ) );
            return parseUnit( text, unit, error );
        }

        // The shape of the picture of the set in use.
        double pictureAspect()
        {
            return aspectOf( app.m_tube );
        }

        // Gives a locked window the shape of a newly chosen set: the same height about the same centre,
        // shrunk if that would be wider than its monitor.
        void shapeToSet()
        {
            const bool following = app.m_unit.m_tube.m_fit == crt::Fit::Match && app.m_separateFrames;
            if ( ( !app.m_lockAspect && !following ) || !app.m_hwnd || IsIconic( app.m_hwnd ) )
            {
                return;
            }
            RECT r;
            GetWindowRect( app.m_hwnd, &r );
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ), &info );
            int height = r.bottom - r.top;
            int width  = int( std::lround( height * pictureAspect() ) );
            if ( const int most = info.rcMonitor.right - info.rcMonitor.left; width > most )
            {
                width  = most;
                height = int( std::lround( width / pictureAspect() ) );
            }
            SetWindowPos( app.m_hwnd, nullptr, ( r.left + r.right - width ) / 2, ( r.top + r.bottom - height ) / 2, width, height,
                          SWP_NOZORDER | SWP_NOACTIVATE );
            app.m_beforeFull = {};
        }

        // A matching set has no size of its own: its screen is exactly as large as its picture is on the
        // monitor, so it is always at true size, and as the source's shape makes it. Where the monitor's
        // size is not known it is as tall as the file says. With separate frames the output window follows
        // the source's shape. Returns whether anything changed.
        bool matchSource()
        {
            if ( app.m_unit.m_tube.m_fit != crt::Fit::Match || !app.m_hwnd || IsIconic( app.m_hwnd ) )
            {
                return false;
            }
            RECT output;
            RECT r;
            GetWindowRect( app.m_hwnd, &output );
            r = output;
            if ( app.m_separateFrames )
            {
                r = app.m_source.sourceRect();
            }
            if ( r.right <= r.left || r.bottom <= r.top )
            {
                return false;
            }
            const double shape    = std::clamp( double( r.right - r.left ) / ( r.bottom - r.top ), 0.3, 4.0 );
            const bool   reshaped = std::abs( app.m_tube.m_widthMm / app.m_tube.m_heightMm - shape ) > 0.002;
            app.m_tube.m_widthMm  = float( app.m_tube.m_heightMm * shape );
            if ( reshaped && app.m_separateFrames )
            {
                shapeToSet();
                GetWindowRect( app.m_hwnd, &output );
            }
            const double scale = pixelsPerMm( MonitorFromWindow( app.m_hwnd, MONITOR_DEFAULTTONEAREST ) );
            // Full screen need not be the source's shape: the picture is then the largest that fits.
            const double tall    = std::min( double( output.bottom - output.top ), ( output.right - output.left ) / shape );
            const float  height  = scale > 0 ? float( tall / scale ) : app.m_unit.m_tube.m_heightMm;
            const bool   resized = std::abs( height - app.m_tube.m_heightMm ) >= 0.5f;
            if ( resized )
            {
                app.m_tube.m_heightMm = height;
            }
            app.m_tube.m_widthMm = float( app.m_tube.m_heightMm * shape );
            return reshaped || resized;
        }

        // The single window of a matching set is itself the source, so it can be any shape.
        bool freeShape()
        {
            return app.m_unit.m_tube.m_fit == crt::Fit::Match && !app.m_separateFrames;
        }

        void setStandard( crt::Standard standard )
        {
            applyStandard( app.m_settings, standard );
            // The enlargement found still holds; this standard's size is what to go back to.
            app.m_chosenWidth  = app.m_settings.m_signalWidth;
            app.m_chosenHeight = app.m_settings.m_signalHeight;
            app.m_lookedAt     = {};
        }

        // Puts a unit to work, moving to an input it has if it lacks the one in use.
        void applyUnit( const Unit& unit )
        {
            const double before         = pictureAspect();
            app.m_unit                  = unit;
            app.m_tube                  = unit.m_tube;
            app.m_settings.m_connection = takenConnection( unit, app.m_settings.m_connection );
            if ( const crt::Standard standard = takenStandard( unit, app.m_settings.m_standard ); standard != app.m_settings.m_standard )
            {
                setStandard( standard );
            }
            if ( !matchSource() && pictureAspect() != before && !freeShape() )
            {
                shapeToSet();
            }
        }

        // An empty name leaves the program's own fallback values. On failure the picture stays as it was.
        void chooseUnit( const std::wstring& file )
        {
            Unit         unit;
            std::wstring error;
            if ( !file.empty() && !readUnit( unitsFolder() / file, unit, error ) )
            {
                notify( file + L": " + error );
                return;
            }
            std::error_code ignored;
            app.m_unitFile  = file;
            app.m_unitStamp = file.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time( unitsFolder() / file, ignored );
            applyUnit( unit );
        }

        // The standard's name. Its lines are the source's business, and are told there.
        std::wstring signalName()
        {
            constexpr const wchar_t* signals[]{ L"PAL", L"NTSC", L"C64 PAL", L"Native" }; // as crt::Standard
            return signals[int( app.m_settings.m_standard )];
        }

        // What is chosen now, as the lettering on the picture puts it, for the button that changes it.
        // Empty for any other button.
        std::wstring choiceCaption( Button button )
        {
            constexpr const wchar_t* inputs[]{ L"RGB", L"S-Video", L"Composite", L"Aerial (RF)" }; // as crt::Connection
            const int                standard = int( app.m_settings.m_standard );
            const int                input    = int( app.m_settings.m_connection );
            if ( button == kSignalButton )
            {
                return L"Signal " + placeAmong( app.m_unit.m_signals, standard ) + L"\n" + signalName();
            }
            if ( button == kInputButton )
            {
                return L"Input " + placeAmong( app.m_unit.m_inputs, input ) + L"\n" + inputs[input];
            }
            if ( button == kSourceButton )
            {
                // The pixels the set is sent and, where the input has another number, what they came from.
                // With the effect off no signal is made, so the input's own are all there is.
                RECT in;
                if ( app.m_separateFrames )
                {
                    in = app.m_source.sourceRect();
                }
                else
                {
                    GetWindowRect( app.m_hwnd, &in );
                }
                const bool          file   = showingImage();
                const int           across = file ? int( app.m_image.m_width ) : in.right - in.left;
                const int           down   = file ? int( app.m_image.m_height ) : in.bottom - in.top;
                const std::wstring  input  = std::to_wstring( across ) + L" x " + std::to_wstring( down );
                const View          view   = currentView();
                const crt::Settings sent   = signalled( view, app.m_tube, app.m_settings, file, sourceEnlargement() ).m_settings;
                if ( !app.m_settings.m_enabled )
                {
                    return L"Source\n" + input;
                }
                // A game's rows each on a line of their own, with lines to spare: nothing is rescaled down the
                // screen, so say how many rows there are and how many lines they sit on.
                if ( const float each = sourceRowsPerLine( view, sent ); each > 0 )
                {
                    const int rows = int( std::lround( view.m_cropSize[1] / each ) );
                    if ( rows < sent.m_signalHeight )
                    {
                        return L"Source\n" + std::to_wstring( sent.m_signalWidth ) + L" x " + std::to_wstring( rows ) + L"\nOn " +
                               std::to_wstring( sent.m_signalHeight ) + L" lines";
                    }
                }
                // Interlaced lines are marked as such: 480i.
                std::wstring text =
                    L"Source\n" + std::to_wstring( sent.m_signalWidth ) + L" x " + std::to_wstring( sent.pictureLines() ) + ( sent.interlacing() ? L"i" : L"" );
                if ( sent.m_signalWidth != across || sent.pictureLines() != down )
                {
                    text += L"\nRescaled from " + input;
                }
                return text;
            }
            if ( button != kUnitButton )
            {
                return {};
            }
            // Counted among the files offered, one that will not read keeping its number.
            const std::vector<std::wstring> choices = unitChoices();
            const size_t                    at      = size_t( std::find( choices.begin(), choices.end(), app.m_unitFile ) - choices.begin() );
            return L"Unit " + std::to_wstring( at + 1 ) + L"/" + std::to_wstring( std::max( choices.size(), at + 1 ) ) + L"\n" +
                   ( app.m_unitFile.empty() ? std::wstring( kGenericName ) : app.m_unit.m_name );
        }

        // The signal button: on to the next standard the set in use takes, saying which.
        void nextSignal( int way )
        {
            const int standard = nextOffered( app.m_unit.m_signals, int( app.m_settings.m_standard ), way );
            if ( standard < 0 )
            {
                return;
            }
            if ( standard != int( app.m_settings.m_standard ) )
            {
                setStandard( crt::Standard( standard ) );
            }
            showCaption( choiceCaption( kSignalButton ) );
            redraw();
        }

        // Choosing a set by hand, which may switch the input too: unlike chooseUnit, which also serves to
        // restore what was saved.
        void pickUnit( const std::wstring& file )
        {
            const int           lastPicks = app.m_unit.m_picks;
            const crt::Standard wanted    = standardWanted( app.m_switched, app.m_unit, app.m_settings.m_standard );
            chooseUnit( file );
            if ( app.m_unitFile != file )
            {
                return; // it would not read
            }
            const crt::Standard standard = settleSwitch( app.m_switched, app.m_unit, lastPicks, wanted, app.m_settings.m_connection );
            if ( standard != app.m_settings.m_standard )
            {
                setStandard( standard );
            }
            redraw();
        }

        // The cable button: on to the next input the set in use has, saying which.
        void nextInput( int way )
        {
            const int input = nextOffered( app.m_unit.m_inputs, int( app.m_settings.m_connection ), way );
            if ( input < 0 )
            {
                return;
            }
            app.m_settings.m_connection = crt::Connection( input );
            showCaption( choiceCaption( kInputButton ) );
            redraw();
        }

        // Every set in the order it is offered: the default, and then the other files by name.
        std::vector<std::wstring> unitChoices()
        {
            std::vector<std::wstring> files;
            std::error_code           ignored;
            for ( const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator( unitsFolder(), ignored ) )
            {
                if ( entry.path().extension() == L".json" && files.size() < 200 )
                {
                    files.push_back( entry.path().filename().wstring() );
                }
            }
            std::sort( files.begin(), files.end() );
            if ( const std::vector<std::wstring>::iterator first = std::find( files.begin(), files.end(), kDefaultUnit ); first != files.end() )
            {
                std::rotate( files.begin(), first, first + 1 );
            }
            return files;
        }

        // The monitor button: on to the next set that reads, saying which it is.
        void nextUnit( int way )
        {
            const std::vector<std::wstring> choices = unitChoices();
            const std::vector<std::wstring>::const_iterator found   = std::find( choices.begin(), choices.end(), app.m_unitFile );
            const size_t                    at      = found == choices.end() ? 0 : size_t( found - choices.begin() );
            for ( size_t step = 1; step <= choices.size(); ++step )
            {
                const size_t        ahead = way > 0 ? step : choices.size() - step;
                const std::wstring& file  = choices[( at + ahead ) % choices.size()];
                Unit                unit;
                std::wstring        error;
                if ( readUnit( unitsFolder() / file, unit, error ) )
                {
                    pickUnit( file );
                    showCaption( choiceCaption( kUnitButton ) );
                    redraw();
                    return;
                }
            }
        }

        // Takes up changes saved to the file of the set in use.
        void reloadUnit()
        {
            if ( app.m_unitFile.empty() )
            {
                return;
            }
            std::error_code gone;
            const std::filesystem::file_time_type stamp = std::filesystem::last_write_time( unitsFolder() / app.m_unitFile, gone );
            if ( gone || stamp == app.m_unitStamp )
            {
                return;
            }
            app.m_unitStamp = stamp;
            Unit         unit;
            std::wstring error;
            if ( readUnit( unitsFolder() / app.m_unitFile, unit, error ) )
            {
                applyUnit( unit );
                redraw();
            }
            else
            {
                notify( app.m_unitFile + L": " + error );
            }
        }

        // Puts the signal size back to the user's choice after a detection.
        void forgetDetection()
        {
            if ( app.m_detectedScale )
            {
                app.m_settings.m_signalWidth  = app.m_chosenWidth;
                app.m_settings.m_signalHeight = app.m_chosenHeight;
                app.m_detectedScale           = 0;
            }
        }

        // The part of the screen fed to the set.
        static RECT sourceArea( bool fromFrame )
        {
            if ( fromFrame )
            {
                return app.m_source.sourceRect();
            }
            RECT area;
            GetWindowRect( app.m_hwnd, &area );
            return area;
        }

        // If the source area holds enlarged pixels, sends the picture at its real size.
        void matchSourcePixels( bool fromFrame )
        {
            if ( !app.m_matchPixels )
            {
                return;
            }
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( app.m_monitor, &info );
            const RECT area = sourceArea( fromFrame );
            app.m_lookedAt  = area;
            RECT onMonitor  = area;
            OffsetRect( &onMonitor, -info.rcMonitor.left, -info.rcMonitor.top );
            const crt::PixelGrid grid = app.m_renderer.pixelGrid( onMonitor );
            const SIZE           size{ area.right - area.left, area.bottom - area.top };
            // A plain picture, such as a loading screen, has no pixels to measure: while the area keeps its
            // size, what was found before stands.
            if ( grid.m_scale <= 1 && app.m_detectedScale && size.cx == app.m_detectedSize.cx && size.cy == app.m_detectedSize.cy )
            {
                return;
            }

            const int scaleBefore = app.m_detectedScale;
            const int widthBefore = app.m_settings.m_signalWidth;
            forgetDetection();
            if ( grid.m_scale > 1 )
            {
                const int width  = ( size.cx - grid.m_offsetX ) / grid.m_scale;
                const int height = ( size.cy - grid.m_offsetY ) / grid.m_scale;
                // A set of this kind draws between about 160 and 300 lines, twice that interlaced.
                int lines = app.m_settings.interlacing() ? height / 2 : height;
                if ( lines < 160 || lines > 300 )
                {
                    lines = app.m_settings.m_signalHeight;
                }
                app.m_chosenWidth             = app.m_settings.m_signalWidth;
                app.m_chosenHeight            = app.m_settings.m_signalHeight;
                app.m_detectedScale           = grid.m_scale;
                app.m_detectedSize            = size;
                app.m_settings.m_signalWidth  = std::max( width, 64 );
                app.m_settings.m_signalHeight = lines;
                if ( fromFrame )
                {
                    const int left = area.left + grid.m_offsetX;
                    const int top  = area.top + grid.m_offsetY;
                    app.m_source.setSignal( app.m_settings.m_signalWidth, app.m_settings.pictureLines() );
                    app.m_source.setArea( { left, top, left + width * grid.m_scale, top + height * grid.m_scale } );
                    app.m_lookedAt     = app.m_source.sourceRect();
                    app.m_detectedSize = { width * grid.m_scale, height * grid.m_scale };
                }
                if ( grid.m_scale != scaleBefore || app.m_settings.m_signalWidth != widthBefore )
                {
                    notify( L"Source detected: " + std::to_wstring( width ) + L" x " + std::to_wstring( height ) + L" (" + std::to_wstring( grid.m_scale ) +
                            L"x pixels)" );
                }
            }
            else if ( fromFrame )
            {
                // The frame stays where it was put.
                app.m_source.setSignal( app.m_settings.m_signalWidth, app.m_settings.pictureLines() );
                app.m_source.setArea( area );
            }
            redraw();
        }

        // Looks again once the source area has moved or changed size, and stayed so.
        void watchSourcePixels()
        {
            if ( !app.m_matchPixels || app.m_sizing || app.m_held || app.m_exiting || !app.m_frames || app.m_image.m_width )
            {
                return;
            }
            const RECT area = sourceArea( app.m_separateFrames );
            if ( !EqualRect( &area, &app.m_lookedAt ) )
            {
                matchSourcePixels( app.m_separateFrames );
            }
        }

    } // namespace overlay
} // namespace crt
