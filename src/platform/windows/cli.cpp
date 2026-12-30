// Running the tube on a still picture, without a window.
#include "platform/windows/app.h"

#include <functional>

namespace crt
{
    namespace overlay
    {

        namespace
        {

            //! Appends a value's bytes as they lie in memory.
            template <class Value> void appendBytes( std::string& to, Value value )
            {
                to.append( reinterpret_cast<const char*>( &value ), sizeof( value ) );
            }

            // An OpenEXR file, the plain kind: red, green and blue as 32-bit floats, a line at a time, not
            // compressed. Written here rather than with the library, which is large for so little.
            void saveLinear( const wchar_t* path, const Image& image )
            {
                std::string head;
                const std::function<void( const char*, const char*, const std::string& )> attribute =
                    [&]( const char* name, const char* type, const std::string& value )
                {
                    head.append( name ).push_back( '\0' );
                    head.append( type ).push_back( '\0' );
                    appendBytes( head, std::int32_t( value.size() ) );
                    head += value;
                };
                appendBytes( head, std::int32_t( 20000630 ) ); // says it is an EXR
                appendBytes( head, std::int32_t( 2 ) );        // of version 2, in scanlines
                std::string channels;
                std::string window;
                std::string centre;
                std::string one;
                std::string zero( 1, '\0' );
                for ( const char name : { 'B', 'G', 'R' } )
                { // in the order of their names, as the format asks
                    channels += { name, '\0' };
                    appendBytes( channels, std::int32_t( 2 ) ); // float
                    appendBytes( channels, std::int32_t( 0 ) );
                    appendBytes( channels, std::int32_t( 1 ) ); // a value for every pixel, across and down
                    appendBytes( channels, std::int32_t( 1 ) );
                }
                channels.push_back( '\0' );
                for ( const std::int32_t corner : { 0, 0, std::int32_t( image.m_width ) - 1, std::int32_t( image.m_height ) - 1 } )
                {
                    appendBytes( window, corner );
                }
                appendBytes( centre, 0.0f );
                appendBytes( centre, 0.0f );
                appendBytes( one, 1.0f );
                attribute( "channels", "chlist", channels );
                attribute( "compression", "compression", zero );
                attribute( "dataWindow", "box2i", window );
                attribute( "displayWindow", "box2i", window );
                attribute( "lineOrder", "lineOrder", zero ); // top first
                attribute( "pixelAspectRatio", "float", one );
                attribute( "screenWindowCenter", "v2f", centre );
                attribute( "screenWindowWidth", "float", one );
                head.push_back( '\0' );

                // Then where each line starts, and the lines: its number, its size, its channels in turn.
                const std::int32_t  bytes = std::int32_t( image.m_width * 3 * sizeof( float ) );
                const std::uint64_t first = head.size() + std::uint64_t( image.m_height ) * 8;
                for ( UINT y = 0; y < image.m_height; ++y )
                {
                    appendBytes( head, first + std::uint64_t( y ) * ( 8 + bytes ) );
                }

                FILE* file = nullptr;
                if ( _wfopen_s( &file, path, L"wb" ) != 0 || !file )
                {
                    throw winrt::hresult_error( E_FAIL );
                }
                bool               whole  = fwrite( head.data(), 1, head.size(), file ) == head.size();
                const float*       pixels = reinterpret_cast<const float*>( image.m_bgra.data() ); // here RGBA, in floats
                std::vector<float> line( size_t( image.m_width ) * 3 );
                for ( UINT y = 0; y < image.m_height; ++y )
                {
                    for ( UINT x = 0; x < image.m_width; ++x )
                    {
                        for ( int channel = 0; channel < 3; ++channel ) // blue, green, red
                        {
                            line[size_t( channel ) * image.m_width + x] = pixels[( size_t( y ) * image.m_width + x ) * 4 + 2 - channel];
                        }
                    }
                    const std::int32_t at[]{ std::int32_t( y ), bytes };
                    whole = fwrite( at, sizeof( at ), 1, file ) == 1 && fwrite( line.data(), sizeof( float ), line.size(), file ) == line.size() && whole;
                }
                if ( fclose( file ) != 0 || !whole )
                {
                    throw winrt::hresult_error( E_FAIL );
                }
            }

            // The average and the brightest (all but one in a thousand) luminance over the middle half of a
            // picture, across and down: of floats from a reference render, else of sRGB bytes.
            std::pair<double, double> luminance( const Image& image, bool linear )
            {
                const std::function<double( std::uint8_t )> light = []( std::uint8_t v )
                {
                    const double s = v / 255.0;
                    return s <= 0.04045 ? s / 12.92 : std::pow( ( s + 0.055 ) / 1.055, 2.4 );
                };
                std::vector<float> all;
                double             sum = 0;
                for ( UINT y = image.m_height / 4; y < image.m_height * 3 / 4; ++y )
                {
                    for ( UINT x = image.m_width / 4; x < image.m_width * 3 / 4; ++x )
                    {
                        const size_t at = ( size_t( y ) * image.m_width + x ) * 4;
                        double       r;
                        double       g;
                        double       b;
                        if ( linear )
                        {
                            const float* p = reinterpret_cast<const float*>( image.m_bgra.data() ) + at;
                            r = p[0], g = p[1], b = p[2];
                        }
                        else
                        {
                            b = light( image.m_bgra[at] ), g = light( image.m_bgra[at + 1] ), r = light( image.m_bgra[at + 2] );
                        }
                        all.push_back( float( 0.2126 * r + 0.7152 * g + 0.0722 * b ) );
                        sum += all.back();
                    }
                }
                const size_t nearTop = all.size() * 999 / 1000;
                std::nth_element( all.begin(), all.begin() + nearTop, all.end() );
                return { sum / all.size(), all[nearTop] };
            }

            // What the set's light comes to in nits, from a white screen rendered both ways: as it is, and as
            // the tone map shows it on a monitor whose white is displayNits.
            void reportNits( FILE* report, Renderer& renderer, View view, const crt::Tube& tube, crt::Settings settings, UINT width, UINT height,
                             double displayNits, double& gpuMs )
            {
                constexpr UINT kAcross = 64;
                constexpr UINT kDown   = 48;
                renderer.setCard( std::vector<std::uint8_t>( size_t( kAcross ) * kDown * 4, 255 ), kAcross, kDown );
                view.m_card          = true;
                view.m_caption       = false;
                view.m_cropOrigin[0] = view.m_cropOrigin[1] = 0;
                view.m_cropSize[0]                          = float( kAcross );
                view.m_cropSize[1]                          = float( kDown );
                view.m_kept[0] = view.m_kept[1] = 1;
                settings.m_room                 = 0;
                const Image shown{ width, height, renderer.drawImage( width, height, view, tube, settings, gpuMs, true ) };
                view.m_linear           = true;
                settings.m_exposure     = 1;
                const Image raw{ width, height, renderer.drawImage( width, height, view, tube, settings, gpuMs, true ) };

                const std::pair<double, double> measured = luminance( raw, true );
                const double                    average  = measured.first;
                const double                    peak     = measured.second;
                if ( average <= 0 )
                {
                    return;
                }
                fprintf( report, "set_white_nits=%.0f\n", tube.m_whiteNits );
                fprintf( report, "set_white_peak_nits=%.0f\n", tube.m_whiteNits * peak / average );
                fprintf( report, "display_white_nits=%.0f\n", displayNits );
                fprintf( report, "tonemapped_white_nits=%.0f\n", displayNits * luminance( shown, false ).first );
                // Without any compression, the exposure at which the monitor would give the set's own nits.
                fprintf( report, "matching_exposure=%.2f\n", tube.m_whiteNits / ( displayNits * average ) );
            }

        } // namespace

        // The average of two fields' light, which is what the eye makes of them: floats in a reference
        // render, sRGB bytes otherwise.
        std::vector<std::uint8_t> blendFields( const std::vector<std::vector<std::uint8_t>>& fields, bool linear )
        {
            std::vector<std::uint8_t> out( fields.front().size() );
            const double              share = 1.0 / double( fields.size() );
            if ( linear )
            {
                float* into = reinterpret_cast<float*>( out.data() );
                for ( size_t i = 0; i < out.size() / sizeof( float ); ++i )
                {
                    double sum = 0;
                    for ( const std::vector<std::uint8_t>& field : fields )
                    {
                        sum += reinterpret_cast<const float*>( field.data() )[i];
                    }
                    into[i] = float( sum * share );
                }
                return out;
            }
            double light[256];
            for ( int v = 0; v < 256; ++v )
            {
                const double s = v / 255.0;
                light[v]       = s <= 0.04045 ? s / 12.92 : std::pow( ( s + 0.055 ) / 1.055, 2.4 );
            }
            for ( size_t i = 0; i < out.size(); ++i )
            {
                const bool alpha = i % 4 == 3;
                double     sum   = 0;
                for ( const std::vector<std::uint8_t>& field : fields )
                {
                    sum += alpha ? double( field[i] ) : light[field[i]];
                }
                sum *= share;
                const double s = sum <= 0.0031308 ? sum * 12.92 : 1.055 * std::pow( sum, 1 / 2.4 ) - 0.055;
                out[i]         = std::uint8_t( std::lround( alpha ? sum : s * 255 ) );
            }
            return out;
        }

        std::vector<std::uint8_t> blendShot( const std::vector<std::vector<std::uint8_t>>& fields, bool linear )
        {
            std::vector<std::uint8_t> shot = blendFields( fields, linear );
            if ( !linear )
            {
                for ( std::size_t i = 3; i < shot.size(); i += 4 )
                {
                    shot[i] = 255;
                }
            }
            return shot;
        }

        void drawFields( Renderer& renderer, UINT width, UINT height, View view, const crt::Tube& tube, const crt::Settings& settings, int count, bool settle,
                         double fieldSeconds, double& gpuMs, const std::function<void( std::vector<std::uint8_t>&& )>& take )
        {
            for ( int i = 0; i < count; ++i )
            {
                if ( i > 0 )
                {
                    ++view.m_field;
                    view.m_time += fieldSeconds;
                    view.m_seconds = fieldSeconds;
                }
                double ms = 0;
                take( renderer.drawImage( width, height, view, tube, settings, ms, i > 0 || !settle ) );
                if ( i == 0 )
                {
                    gpuMs = ms;
                }
            }
        }

        // A picture in the middle of a monitor, with the glow stretched over the rest as the screen
        // stretches it.
        static Image onScreen( const Image& picture, const SurroundShot& glow, int width, int height )
        {
            Image      screen{ UINT( width ), UINT( height ), std::vector<std::uint8_t>( std::size_t( width ) * height * 4, 0 ) };
            const int  left = ( width - int( picture.m_width ) ) / 2;
            const int  top  = ( height - int( picture.m_height ) ) / 2;
            const bool lit  = !glow.m_bgra.empty();
            for ( int y = 0; y < height; ++y )
            {
                for ( int x = 0; x < width; ++x )
                {
                    std::uint8_t* out = &screen.m_bgra[( std::size_t( y ) * width + x ) * 4];
                    const int     px  = x - left;
                    const int     py  = y - top;
                    out[3]            = 255;
                    const std::uint8_t* over    = nullptr;
                    float               through = 1.0f; // how much of what lies beneath the picture shows
                    if ( px >= 0 && py >= 0 && px < int( picture.m_width ) && py < int( picture.m_height ) )
                    {
                        over    = &picture.m_bgra[( std::size_t( py ) * picture.m_width + px ) * 4];
                        through = 1.0f - over[3] / 255.0f;
                        std::copy_n( over, 3, out );
                    }
                    if ( !lit || through <= 0.0f )
                    {
                        continue;
                    }
                    const float gx = std::clamp( ( x + 0.5f ) / kSurroundShrink - 0.5f, 0.0f, float( glow.m_width - 1 ) );
                    const float gy = std::clamp( ( y + 0.5f ) / kSurroundShrink - 0.5f, 0.0f, float( glow.m_height - 1 ) );
                    const UINT  x0 = UINT( gx );
                    const UINT  y0 = UINT( gy );
                    const UINT  x1 = std::min( x0 + 1, glow.m_width - 1 );
                    const UINT  y1 = std::min( y0 + 1, glow.m_height - 1 );
                    const float fx = gx - x0;
                    const float fy = gy - y0;
                    for ( int c = 0; c < 3; ++c )
                    {
                        const std::function<float( UINT, UINT )> at = [&glow, c]( UINT column, UINT row ) -> float
                        { return glow.m_bgra[( std::size_t( row ) * glow.m_width + column ) * 4 + c]; };
                        const float above = at( x0, y0 ) + fx * ( at( x1, y0 ) - at( x0, y0 ) );
                        const float below = at( x0, y1 ) + fx * ( at( x1, y1 ) - at( x0, y1 ) );
                        const float under = through * ( above + fy * ( below - above ) );
                        out[c]            = std::uint8_t( std::min( 255L, std::lround( ( over ? over[c] : 0 ) + under ) ) );
                    }
                }
            }
            return screen;
        }

        // Runs the tube on a still image: crt-me --render in.png out.png width height [options]
        // An out.exr instead gets the reference render, in linear light.
        int renderStill( int argc, wchar_t** argv )
        {
            crt::Settings   settings;
            long long       field = 0;
            crt::PowerState power;
            std::wstring    previous;
            int             lines    = 0;
            int             across   = 0;
            bool            about    = false;
            bool            testCard = false;
            bool            framed   = false; // framed: with the yellow frame and close button
            std::wstring    caption;
            Unit            unit; // the program's fallback values unless --unit names a file
            bool            snow    = false;
            bool            readout = false; // the benchmark's panel
            int             hovered = 0;
            int             sized   = 1;
            bool            buttons = false;  // the corner buttons without the yellow frame
            bool            full    = false;  // drawn as when filling the screen
            int             screenWidth  = 0;  // --surround: the monitor the picture stands in the middle of
            int             screenHeight = 0;
            float           lens[3]{};        // magnifying glass: centre and radius in pixels
            bool            oneField    = false;
            int             fieldCount  = 0;     // --fields; 0: one, or an interlaced picture's two
            bool            separate    = false; // each field to a file of its own, not averaged
            float           enlarged    = 0; // --enlarged; 0: found from the picture, as the app does
            double          displayNits = 0; // the monitor's white, to report nits against; 0 for no report
            for ( int i = 6; i < argc; ++i )
            {
                const std::wstring option = argv[i];
                if ( option == L"--exposure" && i + 1 < argc )
                {
                    settings.m_exposure = float( _wtof( argv[++i] ) );
                }
                else if ( option == L"--about" )
                {
                    about = true;
                }
                else if ( option == L"--test-card" )
                {
                    testCard = true;
                }
                else if ( option == L"--no-bloom" )
                {
                    settings.m_bloom = false;
                }
                else if ( option == L"--no-soft-edge" )
                {
                    settings.m_softEdge = false;
                }
                else if ( option == L"--no-saturation" )
                {
                    settings.m_saturation = false;
                }
                else if ( option == L"--no-scatter" )
                {
                    settings.m_scatter = false;
                }
                else if ( option == L"--no-doming" )
                {
                    settings.m_doming = false;
                }
                else if ( option == L"--no-tail" )
                {
                    settings.m_faintTail = false;
                }
                else if ( option == L"--grain" && i + 1 < argc )
                {
                    settings.m_grain = std::clamp( _wtoi( argv[++i] ), 0, 3 );
                }
                else if ( option == L"--burn-in" )
                {
                    settings.m_burnIn = true;
                }
                else if ( option == L"--frame" )
                {
                    framed = true;
                }
                else if ( option == L"--buttons" )
                {
                    buttons = true;
                }
                else if ( option == L"--full" )
                {
                    full = true;
                }
                else if ( option == L"--surround" && i + 2 < argc )
                {
                    screenWidth  = _wtoi( argv[++i] );
                    screenHeight = _wtoi( argv[++i] );
                }
                else if ( option == L"--no-screen-glow" )
                {
                    settings.m_screenGlow = false;
                }
                else if ( option == L"--lens" && i + 3 < argc )
                {
                    for ( float& value : lens )
                    {
                        value = float( _wtof( argv[++i] ) );
                    }
                }
                else if ( option == L"--true-size" && i + 1 < argc )
                {
                    sized = std::clamp( _wtoi( argv[++i] ), 0, 2 ); // with --frame, the state of its button
                }
                else if ( option == L"--hover" && i + 1 < argc )
                {
                    hovered = _wtoi( argv[++i] ); // with --frame, the button to name: 1 is close
                }
                else if ( option == L"--readout" )
                {
                    readout = true;
                }
                else if ( option == L"--snow" )
                {
                    snow = true; // as just after the input is changed
                }
                else if ( option == L"--caption" && i + 1 < argc )
                {
                    caption = argv[++i];
                    std::replace( caption.begin(), caption.end(), L'|', L'\n' ); // further lines
                }
                else if ( option == L"--interlaced" )
                {
                    settings.m_interlaced = true; // both fields, as the eye adds them
                }
                else if ( option == L"--one-field" )
                {
                    oneField = true; // only the one --field names
                }
                else if ( option == L"--nits" && i + 1 < argc )
                {
                    displayNits = std::max( _wtof( argv[++i] ), 1.0 );
                }
                else if ( option == L"--d65" )
                {
                    settings.m_white = crt::WhiteChoice::D65;
                }
                else if ( option == L"--drive" && i + 3 < argc ) // red, green and blue, per cent
                {
                    for ( int& percent : settings.m_drive )
                    {
                        percent = std::clamp( _wtoi( argv[++i] ), 50, 150 );
                    }
                }
                else if ( option == L"--contrast" && i + 1 < argc ) // per cent
                {
                    settings.m_contrast = std::clamp( _wtoi( argv[++i] ), 50, 150 );
                }
                else if ( option == L"--colour" && i + 1 < argc ) // per cent; not on RGB, which has no decoder
                {
                    settings.m_colour = std::clamp( _wtoi( argv[++i] ), 0, 200 );
                }
                else if ( option == L"--tint" && i + 1 < argc ) // degrees, above 0 towards green
                {
                    settings.m_tint = std::clamp( _wtoi( argv[++i] ), -45, 45 );
                }
                else if ( option == L"--off" )
                {
                    settings.m_enabled = false;
                }
                else if ( option == L"--input" && i + 1 < argc )
                {
                    const std::wstring name = argv[++i];
                    if ( name == L"rgb" )
                    {
                        settings.m_connection = crt::Connection::Rgb;
                    }
                    else if ( name == L"svideo" )
                    {
                        settings.m_connection = crt::Connection::SVideo;
                    }
                    else if ( name == L"vga" )
                    {
                        settings.m_connection = crt::Connection::Vga;
                    }
                    else if ( name == L"composite" )
                    {
                        settings.m_connection = crt::Connection::Composite;
                    }
                    else if ( name == L"rf" )
                    {
                        settings.m_connection = crt::Connection::Rf;
                    }
                    else
                    {
                        return 2;
                    }
                }
                else if ( option == L"--lines" && i + 1 < argc )
                {
                    lines = _wtoi( argv[++i] );
                }
                else if ( option == L"--standard" && i + 1 < argc )
                {
                    const std::wstring name = argv[++i];
                    if ( name == L"pal" )
                    {
                        settings.m_standard = crt::Standard::Pal;
                    }
                    else if ( name == L"ntsc" )
                    {
                        settings.m_standard = crt::Standard::Ntsc;
                    }
                    else if ( name == L"c64" )
                    {
                        settings.m_standard = crt::Standard::C64Pal;
                    }
                    else if ( name == L"native" )
                    {
                        settings.m_standard = crt::Standard::Native;
                    }
                    else
                    {
                        return 2;
                    }
                }
                else if ( option == L"--field" && i + 1 < argc )
                {
                    field = _wtoi( argv[++i] );
                }
                else if ( option == L"--condition" && i + 1 < argc )
                {
                    const std::wstring name = argv[++i];
                    if ( name == L"faultless" )
                    {
                        settings.m_condition = crt::Condition::Ideal;
                    }
                    else if ( name == L"typical" )
                    {
                        settings.m_condition = crt::Condition::Typical;
                    }
                    else if ( name == L"worn" )
                    {
                        settings.m_condition = crt::Condition::Worn;
                    }
                    else
                    {
                        return 2;
                    }
                }
                else if ( option == L"--bleed" && i + 1 < argc )
                {
                    settings.m_bleed = std::clamp( _wtoi( argv[++i] ), 0, 2 );
                }
                else if ( option == L"--high-quality" )
                {
                    settings.m_highQuality = true;
                }
                else if ( option == L"--performance" )
                {
                    settings.m_performanceMode = true;
                }
                else if ( option == L"--overscan" )
                {
                    settings.m_overscan = true;
                }
                else if ( option == L"--trails" )
                {
                    settings.m_trails = true;
                }
                else if ( option == L"--no-trails" )
                {
                    settings.m_trails = false;
                }
                else if ( option == L"--rolling" )
                {
                    settings.m_rollingScan = true;
                }
                else if ( option == L"--power-on" && i + 1 < argc )
                {
                    power = crt::poweringOn( _wtof( argv[++i] ) );
                }
                else if ( option == L"--power-off" && i + 1 < argc )
                {
                    power = crt::poweringOff( _wtof( argv[++i] ) );
                }
                else if ( option == L"--after" && i + 1 < argc )
                {
                    previous = argv[++i];
                }
                else if ( option == L"--flat" )
                {
                    settings.m_curved = false;
                }
                else if ( option == L"--no-halation" )
                {
                    settings.m_halation = false;
                }
                else if ( option == L"--room" && i + 1 < argc )
                {
                    settings.m_room = _wtoi( argv[++i] );
                }
                else if ( option == L"--signal" && i + 1 < argc )
                {
                    across = _wtoi( argv[++i] );
                }
                else if ( option == L"--enlarged" && i + 1 < argc ) // the source's pixels to an original one
                {
                    enlarged = std::clamp( float( _wtof( argv[++i] ) ), 1.0f, 16.0f );
                }
                else if ( option == L"--fields" && i + 1 < argc )
                {
                    fieldCount = _wtoi( argv[++i] );
                    if ( fieldCount < 1 )
                    {
                        return 2;
                    }
                }
                else if ( option == L"--separate" )
                {
                    separate = true;
                }
                else if ( option == L"--unit" && i + 1 < argc )
                {
                    std::wstring error;
                    if ( !readUnit( argv[++i], unit, error ) )
                    {
                        fwprintf( stderr, L"%ls: %ls\n", argv[i], error.c_str() );
                        return 2;
                    }
                }
                else
                {
                    return 2;
                }
            }
            const bool ntsc         = settings.m_standard == crt::Standard::Ntsc;
            settings.m_signalHeight = lines ? lines : ntsc ? 240 : 288;
            settings.m_signalWidth  = across ? across : settings.m_standard == crt::Standard::C64Pal ? 410 : settings.m_signalWidth;
            const int width         = _wtoi( argv[4] );
            const int height        = _wtoi( argv[5] );
            if ( width < 16 || height < 16 || width > 8192 || height > 8192 || settings.m_signalWidth < 64 || settings.m_signalWidth > 8192 ||
                 ( settings.m_signalHeight != 240 && ( ntsc || settings.m_signalHeight != 288 ) ) )
            {
                return 2;
            }

            const Image input = loadImage( argv[2] );
            Renderer    renderer;
            renderer.initDevice();
            renderer.setSourcePixels( input.m_bgra, input.m_width, input.m_height );

            View view;
            view.m_widthGiven  = across != 0; // --signal; otherwise the signal follows the source, as in the app
            view.m_snow        = snow ? 1.0f : 0.0f;
            view.m_cropSize[0] = float( input.m_width );
            view.m_cropSize[1] = float( input.m_height );
            if ( about || testCard )
            {
                const int cardAcross = settings.m_signalWidth <= 410 ? std::max( settings.m_signalWidth, 256 ) : 320;
                renderer.setCard( about ? drawAboutCard( cardAcross, settings.m_signalHeight, L"Ctrl+Alt+L", L"Ctrl+Alt+P" )
                                        : crt::testCard( cardAcross, settings.m_signalHeight, ntsc ),
                                  UINT( cardAcross ), UINT( settings.m_signalHeight ) );
                view.m_card        = true;
                view.m_cropSize[0] = float( cardAcross );
                view.m_cropSize[1] = float( settings.m_signalHeight );
            }
            if ( unit.m_tube.m_fit == crt::Fit::Match && !view.m_card )
            {
                unit.m_tube.m_widthMm = unit.m_tube.m_heightMm * view.m_cropSize[0] / view.m_cropSize[1];
            }
            if ( view.m_card )
            {
                fitCard( view, unit.m_tube );
            }
            else
            {
                keepProportions( view, view.m_cropSize[0] / view.m_cropSize[1], unit.m_tube );
            }
            if ( enlarged == 0 )
            {
                const int stride = int( input.m_width ) * 4;
                enlarged         = view.m_card ? 1.0f
                                               : float( std::max( crt::findPixelGrid( input.m_bgra.data(), int( input.m_width ), int( input.m_height ), stride ).m_scale, 1 ) );
            }
            view.m_field          = field;
            view.m_enlarged       = enlarged;
            view.m_power          = power;
            view.m_separateFrames = framed;
            view.m_buttons        = framed || buttons ? 1.0f : 0.0f;
            view.m_trueSize       = sized;
            view.m_full           = full;
            view.m_readout        = readout;
            view.m_magnify        = lens[2] > 0;
            std::copy( lens, lens + 3, view.m_lens );
            if ( readout )
            {
                StageTimes made; // made-up figures, to see the panel
                for ( std::size_t i = 0; i < kStages; ++i )
                {
                    made.m_ms[i] = 0.05 + 0.04 * double( ( i * 7 ) % kStages );
                }
                CpuTimes spent{};
                for ( std::size_t i = 0; i < kCpuStages; ++i )
                {
                    spent[i] = 0.05 + 0.1 * double( ( i * 5 ) % kCpuStages );
                }
                int        tall  = 0;
                const std::vector<std::uint8_t> chart = drawChart( spent, made, L"FPS 60\nLatency 12.3 ms\nVRAM 123 MB", tall );
                renderer.setChart( chart, UINT( kChartWidth ), UINT( tall ) );
            }
            if ( !caption.empty() )
            {
                const int card = settings.m_signalWidth <= 410 ? std::max( settings.m_signalWidth, 256 ) : 320;
                const int wide = captionWidth( card, aspectOf( unit.m_tube ) );
                renderer.setCaption( drawCaption( wide, settings.m_signalHeight, caption ), UINT( wide ), UINT( settings.m_signalHeight ) );
                view.m_caption = true;
            }
            // An .exr is a reference render: the set's light as it is, to measure and to compare with
            // photographs. So nothing that is only there to suit a monitor goes into it.
            const std::wstring out = argv[3];
            if ( out.size() > 4 && _wcsicmp( out.c_str() + out.size() - 4, L".exr" ) == 0 )
            {
                view.m_linear           = true;
                settings.m_enabled      = true;
                settings.m_softEdge     = false;
                view.m_separateFrames   = false;
                view.m_buttons          = 0;
            }
            view.m_time  = double( field ) / crt::signalFor( settings.m_standard ).m_fieldsPerSecond;
            double gpuMs         = 0;
            double surroundedMs  = 0; // a frame with the glow around the screen
            // --after: one field of another picture first, then this one a field later.
            if ( !previous.empty() )
            {
                const Image before = loadImage( previous );
                renderer.setSourcePixels( before.m_bgra, before.m_width, before.m_height );
                View earlier          = view;
                earlier.m_cropSize[0] = float( before.m_width );
                earlier.m_cropSize[1] = float( before.m_height );
                const Signalled then  = signalled( earlier, unit.m_tube, settings, false, enlarged );
                renderer.drawImage( UINT( width ), UINT( height ), earlier, then.m_tube, then.m_settings, gpuMs, true );
                renderer.setSourcePixels( input.m_bgra, input.m_width, input.m_height );
                view.m_seconds = 1.0 / crt::signalFor( settings.m_standard ).m_fieldsPerSecond;
            }
            Image output{ UINT( width ), UINT( height ), {} };
            if ( view.m_buttons > 0 && hovered > 0 && hovered <= kTrueButton )
            {
                nameButton( renderer, view, Button( hovered ), int( output.m_width ), view.m_uiScale );
            }
            placeChart( renderer, view, int( output.m_width ), height, view.m_uiScale );
            // Only broadcast PAL and NTSC interlace.
            if ( settings.m_interlaced && settings.m_standard != crt::Standard::Pal && !ntsc )
            {
                return 2;
            }
            const Signalled as    = signalled( view, unit.m_tube, settings, false, enlarged );
            const int       count = fieldCount ? fieldCount : oneField ? 1 : kShotFields;
            // An average is held in memory; a sequence is written as it goes.
            if ( ( separate && !fieldCount ) || count > ( separate ? 600 : 64 ) )
            {
                return 2;
            }
            const std::function<void( const std::wstring& )> save = [&]( const std::wstring& path )
            {
                if ( view.m_linear )
                {
                    saveLinear( path.c_str(), output );
                }
                else
                {
                    saveImage( path, output );
                }
            };
            crt::Settings shot = as.m_settings;
            // Averaging the fields stands in for the trails, which would count the light twice.
            if ( !separate && count > 1 )
            {
                shot.m_trails = shot.m_faintTail = false;
            }
            const double                           fieldSeconds = separate ? 1.0 / crt::signalFor( settings.m_standard ).m_fieldsPerSecond : 0;
            std::vector<std::vector<std::uint8_t>> drawn;
            int                                    number = 0;
            drawFields( renderer, output.m_width, output.m_height, view, as.m_tube, shot, count, previous.empty(), fieldSeconds, gpuMs,
                        [&]( std::vector<std::uint8_t>&& pixels )
                        {
                            if ( !separate )
                            {
                                drawn.push_back( std::move( pixels ) );
                                return;
                            }
                            // out.png gives out-000.png, out-001.png and so on.
                            std::filesystem::path path = out;
                            wchar_t               suffix[8];
                            swprintf_s( suffix, L"-%03d", number++ );
                            path.replace_filename( path.stem().wstring() + suffix + path.extension().wstring() );
                            output.m_bgra = std::move( pixels );
                            save( path.wstring() );
                        } );
            if ( !separate )
            {
                const bool surrounded = screenWidth >= width && screenHeight >= height && !view.m_linear;
                output.m_bgra         = blendShot( drawn, view.m_linear );
                // The picture as it stands on a full screen, with the glow around it.
                if ( surrounded )
                {
                    SurroundShot glow;
                    glow.m_width    = ( UINT( screenWidth ) + kSurroundShrink - 1 ) / kSurroundShrink;
                    glow.m_height   = ( UINT( screenHeight ) + kSurroundShrink - 1 ) / kSurroundShrink;
                    const int left  = ( screenWidth - width ) / 2;
                    const int top   = ( screenHeight - height ) / 2;
                    glow.m_place[0] = -float( left ) / width;
                    glow.m_place[1] = -float( top ) / height;
                    glow.m_place[2] = float( kSurroundShrink ) / width;
                    glow.m_place[3] = float( kSurroundShrink ) / height;
                    // Drawn once more, settled, with the black clearing to show the glow.
                    view.m_glowing = shot.m_screenGlow && shot.m_enabled;
                    output.m_bgra  = renderer.drawImage( output.m_width, output.m_height, view, as.m_tube, shot, surroundedMs, false, &glow );
                    output = onScreen( output, glow, screenWidth, screenHeight );
                }
                save( out );
            }

            FILE* report = nullptr;
            if ( _wfopen_s( &report, ( std::wstring( argv[3] ) + L".txt" ).c_str(), L"w" ) == 0 && report )
            {
                fprintf( report, "gpu_ms_per_frame=%.3f\n", gpuMs );
                if ( surroundedMs > 0 )
                {
                    fprintf( report, "gpu_ms_per_frame_with_screen_glow=%.3f\n", surroundedMs );
                }
                fprintf( report, "halation_fraction=%.4f\n", renderer.halationTotal() );
                fprintf( report, "halation_beyond_kernel=%.4f\n", renderer.halationTruncated() );
                if ( displayNits > 0 )
                {
                    reportNits( report, renderer, view, as.m_tube, as.m_settings, output.m_width, output.m_height, displayNits, gpuMs );
                }
                fclose( report );
            }
            return 0;
        }

    } // namespace overlay
} // namespace crt
