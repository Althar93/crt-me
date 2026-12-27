// What is drawn and when: the view, the tube's power and knocks, and the lettering on it.
#include "platform/windows/app.h"

namespace crt
{
    namespace overlay
    {

        double seconds()
        {
            LARGE_INTEGER now;
            LARGE_INTEGER frequency;
            QueryPerformanceCounter( &now );
            QueryPerformanceFrequency( &frequency );
            return double( now.QuadPart ) / double( frequency.QuadPart );
        }

        long long currentField()
        {
            return static_cast<long long>( seconds() * crt::signalFor( app.m_settings.m_standard ).m_fieldsPerSecond );
        }

        bool animating()
        {
            return app.m_ready && app.m_settings.m_enabled && IsWindowVisible( app.m_hwnd ) && stillChanging( app, app.m_settings, seconds() );
        }

        // How many times the source's pixels are enlarged, as far as it has been found out.
        float sourceEnlargement()
        {
            // The enlargement found on the screen is not that of a picture file.
            return app.m_matchPixels ? float( std::max( showingImage() ? app.m_imageScale : app.m_detectedScale, 1 ) ) : 1.0f;
        }

        // What the overlay is showing, without the frames and controls drawn around it.
        View currentView()
        {
            MONITORINFO info{ sizeof( info ) };
            GetMonitorInfoW( app.m_monitor, &info );
            RECT crop;
            if ( app.m_separateFrames )
            {
                crop = app.m_source.sourceRect();
            }
            else
            {
                GetWindowRect( app.m_hwnd, &crop );
            }

            View view;
            view.m_cropOrigin[0] = float( crop.left - info.rcMonitor.left );
            view.m_cropOrigin[1] = float( crop.top - info.rcMonitor.top );
            view.m_cropSize[0]   = float( crop.right - crop.left );
            view.m_cropSize[1]   = float( crop.bottom - crop.top );
            if ( view.m_cropSize[1] > 0 )
            {
                keepProportions( view, view.m_cropSize[0] / view.m_cropSize[1], app.m_tube );
            }
            view.m_uiScale = float( GetDpiForWindow( app.m_hwnd ) ) / 96.0f;
            view.m_field   = currentField();
            view.m_time    = seconds();
            view.m_power   = powerState( app, view.m_time );
            // A picture file goes through the set in place of the screen. It is the signal as it arrives, so
            // it fills the screen as the live source does.
            if ( showingImage() )
            {
                if ( !app.m_imageHeld )
                {
                    app.m_renderer.setCard( app.m_image.m_bgra, app.m_image.m_width, app.m_image.m_height );
                    app.m_imageHeld    = true;
                    app.m_testCardHeld = {};
                }
                view.m_card          = true;
                view.m_cropOrigin[0] = view.m_cropOrigin[1] = 0;
                view.m_cropSize[0]                          = float( app.m_image.m_width );
                view.m_cropSize[1]                          = float( app.m_image.m_height );
                // The Default set is imagined to suit its source, so there the picture's shape is kept.
                crt::Tube drawn = app.m_tube;
                if ( drawn.m_fit == crt::Fit::Match )
                {
                    drawn.m_fit = crt::Fit::Keep;
                }
                keepProportions( view, double( app.m_image.m_width ) / app.m_image.m_height, drawn );
            }
            view.m_enlarged = sourceEnlargement();
            return view;
        }

        // The About and test cards come first: they share the renderer's card with the picture file.
        bool showingImage()
        {
            return app.m_image.m_width && !app.m_aboutSince && !app.m_testCard;
        }

        void openImage( const std::wstring& path )
        {
            try
            {
                Image image = loadImage( path );
                if ( !image.m_width || !image.m_height )
                {
                    return;
                }
                app.m_image = std::move( image );
                app.m_imageScale =
                    crt::findPixelGrid( app.m_image.m_bgra.data(), int( app.m_image.m_width ), int( app.m_image.m_height ), int( app.m_image.m_width ) * 4 )
                        .m_scale;
                app.m_imageHeld = false;
                app.m_testCard  = false;
                redraw();
            }
            catch ( const winrt::hresult_error& )
            {
                notify( L"That file could not be opened as a picture." );
            }
            catch ( const std::exception& )
            {
                notify( L"That file could not be opened as a picture." );
            }
        }

        void closeImage()
        {
            app.m_image     = {};
            app.m_imageHeld = false;
            redraw();
        }

        // The card is drawn dot for dot at the signal's width where its text fits that way.
        int aboutWidth()
        {
            return app.m_settings.m_signalWidth <= 410 ? std::max( app.m_settings.m_signalWidth, 256 ) : 320;
        }

        // Draws the card for the standard and signal size in use, unless the renderer already has it.
        void holdTestCard( int width, int height )
        {
            const bool               ntsc = app.m_settings.m_standard == crt::Standard::Ntsc;
            const std::array<int, 3> wanted{ width, height, ntsc };
            if ( app.m_testCardHeld == wanted )
            {
                return;
            }
            app.m_renderer.setCard( crt::testCard( width, height, ntsc ), UINT( width ), UINT( height ) );
            app.m_testCardHeld = wanted;
            app.m_imageHeld    = false;
        }

        void redraw()
        {
            if ( !app.m_ready || !IsWindowVisible( app.m_hwnd ) )
            {
                return;
            }
            // Never wait here: this runs inside Windows' drag loop. If the screen is not ready, the
            // request stays and is drawn from the latest state a moment later.
            app.m_dirty = !app.m_renderer.readyForFrame();
            if ( app.m_dirty )
            {
                return;
            }

            const double setupStart = seconds();
            View         view       = currentView();
            view.m_separateFrames   = app.m_separateFrames;
            view.m_frameOpacity     = app.m_outputFrame;
            view.m_buttons          = app.m_outputFrame;
            view.m_full             = isFullScreen();
            view.m_readout          = app.m_readout;
            view.m_magnify          = app.m_magnify;
            moveLens();
            std::copy( app.m_lens, app.m_lens + 3, view.m_lens );
            view.m_trueSize = !trueSizeAvailable() ? 0 : app.m_trueSize ? 2 : 1;
            {
                RECT r;
                GetWindowRect( app.m_hwnd, &r );
                nameButton( app.m_renderer, view, app.m_hovered, r.right - r.left, view.m_uiScale );
                if ( app.m_readout )
                {
                    placeChart( app.m_renderer, view, r.right - r.left, r.bottom - r.top, view.m_uiScale );
                }
            }
            view.m_borderWidth = app.m_editMode ? 6.0f : 0.0f;
            view.m_shadow      = true;
            view.m_testPattern = app.m_testPattern;
            view.m_outline     = app.m_dimmed ? 0.0f : app.m_outline; // a selected output is just the picture
            if ( app.m_testCard && !app.m_aboutSince )
            {
                holdTestCard( aboutWidth(), app.m_settings.m_signalHeight );
            }
            // Both cards go through the set in place of the source.
            if ( app.m_aboutSince || app.m_testCard )
            {
                view.m_card          = true;
                view.m_enlarged      = 1;
                view.m_cropOrigin[0] = view.m_cropOrigin[1] = 0;
                view.m_cropSize[0]                          = float( aboutWidth() );
                view.m_cropSize[1]                          = float( app.m_settings.m_signalHeight );
                crt::Tube drawn                             = app.m_tube;
                drawn.m_fit                                 = crt::Fit::Keep; // the card is drawn for a 4:3 screen, whatever the set
                keepProportions( view, 4.0 / 3.0, drawn );
            }
            view.m_caption = !app.m_aboutSince && app.m_captionUntil != 0;
            retune( app, app.m_settings, app.m_unitFile, seconds(), view );
            view.m_activeZone         = app.m_zone;
            view.m_seconds            = view.m_time - app.m_drawnAt;
            app.m_drawnAt             = view.m_time;
            app.m_drawnField          = view.m_field;
            const double    drawStart = seconds();
            const Signalled as        = signalled( view, app.m_tube, app.m_settings, showingImage(), sourceEnlargement() );
            const double    drawCall  = seconds();
            app.m_renderer.draw( view, as.m_tube, as.m_settings );
            if ( app.m_measuring || app.m_readout )
            {
                ++app.m_draws;
                ++app.m_readoutDraws;
                // Only the first draw of each captured frame says how late the screen's content is.
                if ( app.m_capture.frameTime() != app.m_sampledCapture )
                {
                    app.m_sampledCapture                  = app.m_capture.frameTime();
                    CpuTimes cpu                          = app.m_renderer.drawTimes();
                    cpu[std::size_t( CpuStage::Capture )] = app.m_captureMs;
                    cpu[std::size_t( CpuStage::Setup )]   = ( drawCall - setupStart ) * 1000;
                    app.m_samples.push_back( { app.m_sampledCapture, app.m_arrivedAt, drawStart, seconds(), 0, app.m_renderer.lastPresentId(), cpu } );
                }
            }
        }

        void followMonitor()
        {
            HMONITOR   current = MonitorFromWindow( app.m_separateFrames ? app.m_source.hwnd() : app.m_hwnd, MONITOR_DEFAULTTONEAREST );
            const bool moved   = current != app.m_monitor;
            app.m_monitor      = current;
            // With nothing on show there is nothing to capture for.
            const bool shown = IsWindowVisible( app.m_hwnd ) && !IsIconic( app.m_hwnd );
            if ( !shown )
            {
                app.m_capture.stop();
            }
            else if ( moved || !app.m_capture.running() )
            {
                app.m_capture.start( current, app.m_renderer.device(), app.m_frameEvent );
            }
        }

        void pumpCapture()
        {
            const double start = seconds();
            if ( app.m_ready && app.m_capture.poll( app.m_renderer ) )
            {
                ++app.m_frames;
                app.m_arrivedAt = seconds();
                app.m_captureMs = ( app.m_arrivedAt - start ) * 1000;
                redraw(); // at once: waiting for the next field would add up to 20 ms
            }
        }

        void animate()
        {
            // While new pictures are arriving they set the pace; fields fill the gaps.
            const bool arriving = seconds() - app.m_arrivedAt < 0.022;
            if ( moveLens() )
            {
                app.m_dirty = true; // drawn now, or as soon as the screen can take it
            }
            if ( app.m_dirty || ( !arriving && animating() && currentField() != app.m_drawnField ) )
            {
                redraw();
            }
        }

        void switchPower( bool on )
        {
            switchSet( app, on, seconds() );
        }

        void showAbout( bool show )
        {
            if ( show )
            {
                app.m_renderer.setCard( drawAboutCard( aboutWidth(), app.m_settings.m_signalHeight, app.m_lockHotkey, app.m_screenshotHotkey ),
                                        UINT( aboutWidth() ), UINT( app.m_settings.m_signalHeight ) );
                app.m_testCardHeld = {}; // the two share the renderer's card
                app.m_imageHeld    = false;
                app.m_aboutSince   = GetTickCount64();
                app.m_aboutButton  = true; // the click that chose it does not count
                if ( !app.m_powered )
                {
                    switchPower( true );
                }
                ShowWindow( app.m_hwnd, SW_SHOWNA );
                SetWindowPos( app.m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
            }
            else
            {
                app.m_aboutSince = 0;
            }
            redraw();
        }

        // Esc, any click, or a minute takes the card down.
        void updateAbout()
        {
            if ( !app.m_aboutSince )
            {
                return;
            }
            const bool down    = GetAsyncKeyState( VK_LBUTTON ) < 0 || GetAsyncKeyState( VK_RBUTTON ) < 0;
            const bool clicked = down && !app.m_aboutButton;
            app.m_aboutButton  = down;
            const ULONGLONG up = GetTickCount64() - app.m_aboutSince;
            if ( GetAsyncKeyState( VK_ESCAPE ) < 0 || ( clicked && up > 500 && !app.m_menuOpen ) || up > 60000 )
            {
                showAbout( false );
            }
        }

        // What is lettered on the picture: the message of the moment.
        void drawLettering()
        {
            app.m_renderer.setCaption( drawCaption( aboutWidth(), app.m_settings.m_signalHeight, app.m_captionUntil ? app.m_captionText : std::wstring() ),
                                       UINT( aboutWidth() ), UINT( app.m_settings.m_signalHeight ) );
        }

        // The benchmark's panel, beside the picture: the costs and the figures as they stand.
        static void drawPanel()
        {
            int        height = 0;
            const auto chart  = drawChart( app.m_cpuTimes, app.m_gpuTimes, app.m_readoutText, height );
            app.m_renderer.setChart( chart, UINT( kChartWidth ), UINT( height ) );
        }

        // Twice a second: what each stage costs the GPU and the CPU, the frames drawn a second, the video memory in use, and the middle delay from a change on the screen
        // being captured to its being shown here. A still screen captures nothing, so has no delay.
        void updateReadout()
        {
            const double now    = seconds();
            const double length = now - app.m_readoutSince;
            if ( !app.m_readout || length < 0.5 )
            {
                return;
            }
            std::vector<double> delays;
            CpuTimes            cpu{}; // of the same frames the delay is of
            for ( const Sample& s : app.m_samples )
            {
                if ( s.m_shown > s.m_captured && s.m_captured > 0 )
                {
                    delays.push_back( s.m_shown - s.m_captured );
                    for ( std::size_t i = 0; i < kCpuStages; ++i )
                    {
                        cpu[i] += s.m_cpu[i];
                    }
                }
            }
            wchar_t      text[64];
            const double fps = app.m_readoutDraws / length;
            if ( delays.empty() )
            {
                swprintf_s( text, L"FPS %.0f\nLatency -- ms", fps );
            }
            else
            {
                std::nth_element( delays.begin(), delays.begin() + delays.size() / 2, delays.end() );
                swprintf_s( text, L"FPS %.0f\nLatency %.1f ms", fps, delays[delays.size() / 2] * 1000 );
            }
            // What the graphics card holds for the whole program, Vulkan's and Direct3D's alike.
            wchar_t memory[32];
            swprintf_s( memory, L"\nVRAM %.0f MB", app.m_renderer.videoMemoryBytes() / 1048576.0 );
            app.m_readoutText  = std::wstring( text ) + memory;
            app.m_readoutSince = now;
            app.m_readoutDraws = 0;
            // With nothing drawn, the last costs stand.
            if ( const StageTimes times = app.m_renderer.takeStageTimes(); times.m_frames )
            {
                app.m_gpuTimes = times;
            }
            if ( !delays.empty() )
            {
                for ( double& ms : cpu )
                {
                    ms /= double( delays.size() );
                }
                app.m_cpuTimes = cpu;
            }
            if ( !app.m_measuring )
            {
                app.m_samples.clear();
            }
            drawPanel();
            redraw();
        }

        void setReadout( bool on )
        {
            app.m_readout      = on;
            app.m_readoutText  = L"FPS --\nLatency -- ms\nVRAM -- MB";
            app.m_readoutSince = seconds();
            app.m_readoutDraws = 0;
            app.m_samples.clear();
            app.m_renderer.takeStageTimes(); // forget what was timed before
            app.m_cpuTimes = {};
            app.m_gpuTimes = {};
            if ( on )
            {
                drawPanel();
            }
            else
            {
                app.m_renderer.setChart( {}, 0, 0 );
            }
            redraw();
        }

        // Puts a set's name on the picture for a moment.
        void showCaption( const std::wstring& text )
        {
            app.m_captionText  = text;
            app.m_captionUntil = GetTickCount64() + 2000;
            drawLettering();
        }

        // As the program starts: the set in use, and what is feeding it, for long enough to be read once
        // the tube has warmed up.
        void showStartup()
        {
            constexpr const wchar_t* inputs[]{ L"RGB", L"S-Video", L"Composite", L"Aerial (RF)" }; // as crt::Connection
            showCaption( ( app.m_unitFile.empty() ? std::wstring( kGenericName ) : app.m_unit.m_name ) + L"\n" + signalName() + L", " +
                         inputs[int( app.m_settings.m_connection )] );
            // Without the warm-up there is nothing to wait for.
            if ( !app.m_realWarmUp )
            {
                app.m_switchedAt = seconds() - crt::kPowerOnSeconds;
            }
            app.m_captionUntil = GetTickCount64() + ( app.m_realWarmUp ? ULONGLONG( crt::kPowerOnSeconds * 1000 ) : 0 ) + 3000;
        }

        void jolt( float strength, float most )
        {
            knock( app, strength, most, seconds() );
        }

        // The picture wobbles as the window is dragged, in step with its speed, up to a limit well short of
        // the knock of going full screen. The speed is averaged over about a tenth of a second, as the
        // moves arrive unevenly.
        void sway( float moved )
        {
            constexpr double kSmoothSeconds = 0.1;
            constexpr float  kFullSpeed     = 3000; //!< pixels a second, at 100% scaling, for the most wobble
            constexpr float  kMost          = 0.3f;
            const double     now            = seconds();
            app.m_dragSpeed                 = float( app.m_dragSpeed * std::exp( -( now - app.m_draggedAt ) / kSmoothSeconds ) + moved / kSmoothSeconds );
            app.m_draggedAt                 = now;
            const float level               = kMost * std::min( app.m_dragSpeed / float( scaled( int( kFullSpeed ) ) ), 1.0f );
            jolt( level, level ); // the wobble is raised to this level, not added to
        }

        void noteShownFrames()
        {
            UINT      id  = 0;
            long long qpc = 0;
            if ( !app.m_renderer.shownFrame( id, qpc ) )
            {
                return;
            }
            LARGE_INTEGER frequency;
            QueryPerformanceFrequency( &frequency );
            for ( auto sample = app.m_samples.rbegin(); sample != app.m_samples.rend(); ++sample )
            {
                if ( sample->m_present == id && sample->m_shown == 0 )
                {
                    sample->m_shown = double( qpc ) / double( frequency.QuadPart );
                }
            }
        }

    } // namespace overlay
} // namespace crt
