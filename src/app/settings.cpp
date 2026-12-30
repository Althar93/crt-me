#include "app/settings.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <type_traits>

#include "core/text.h"

using Json = nlohmann::json;
using Type = nlohmann::json::value_t;

namespace crt
{

    namespace
    {

        // Walks the values that are saved, so that reading and writing cannot fall out of step.
        template <class Visitor> void visit( UserState& s, Visitor& visitor )
        {
            crt::Settings& t = s.m_settings;
            visitor.flag( "crtEffect", t.m_enabled );
            visitor.number( "standard", t.m_standard, 0, 3 ); // PAL, NTSC, C64, native
            visitor.number( "input", t.m_connection, 0, 4 );  // RGB, S-Video, composite, aerial, VGA
            visitor.number( "linesPerField", t.m_signalHeight, 16, 1280 );
            visitor.flag( "interlaced", t.m_interlaced );
            visitor.number( "setCondition", t.m_condition, 0, 2 );
            visitor.number( "colourBleed", t.m_bleed, 0, 2 );
            visitor.number( "room", t.m_room, 0, 2 );                        // dark, dim, lit
            visitor.number( "toneMapExposure", t.m_toneExposure, 0, 65536 ); // up to 16 stops above 1
            visitor.flag( "bloom", t.m_bloom );
            visitor.number( "whitePoint", t.m_white, 0, 2 ); // the set's own, D65, 9300 K
            visitor.number( "contrastPercent", t.m_contrast, 50, 150 );
            visitor.number( "colourPercent", t.m_colour, 0, 200 );
            visitor.number( "tintDegrees", t.m_tint, -45, 45 );
            visitor.number( "redDrivePercent", t.m_drive[0], 50, 150 );
            visitor.number( "greenDrivePercent", t.m_drive[1], 50, 150 );
            visitor.number( "blueDrivePercent", t.m_drive[2], 50, 150 );
            visitor.flag( "curvedGlass", t.m_curved );
            visitor.flag( "halation", t.m_halation );
            visitor.flag( "highQualityTargets", t.m_highQuality );
            visitor.flag( "overscan", t.m_overscan );
            visitor.flag( "performanceMode", t.m_performanceMode );
            visitor.flag( "phosphorTrails", t.m_trails );
            visitor.flag( "rollingScan", t.m_rollingScan );
            visitor.flag( "softPictureEdge", t.m_softEdge );
            visitor.flag( "screenGlow", t.m_screenGlow );
            visitor.flag( "phosphorSaturation", t.m_saturation );
            visitor.flag( "electronScatter", t.m_scatter );
            visitor.flag( "maskDoming", t.m_doming );
            visitor.flag( "faintTail", t.m_faintTail );
            visitor.number( "phosphorGrainStrength", t.m_grain, 0, 3 ); // off, low, medium, high
            visitor.flag( "burnIn", t.m_burnIn );
            visitor.flag( "lockAspect", s.m_lockAspect );
            visitor.flag( "separateFrames", s.m_separateFrames );
            visitor.flag( "trueSize", s.m_trueSize );
            visitor.flag( "trueSizeFullScreen", s.m_trueFull );
            visitor.number( "monitorWidthMm", s.m_monitorWidthMm, 0, 5000 );
            visitor.flag( "matchEnlargedPixels", s.m_matchPixels );
            visitor.flag( "screenshotsAsJpg", s.m_jpeg );
            visitor.flag( "realisticWarmUp", s.m_realWarmUp );
            visitor.flag( "realisticShutDown", s.m_realShutDown );
            visitor.number( "backgroundDimPercent", s.m_dimPercent, 0, 100 );
            visitor.number( "fullscreenDimPercent", s.m_fullscreenDimPercent, 0, 100 );
            visitor.number( "sourceScale", s.m_sourceScale, 1, 8 );
            visitor.flag( "sourceExact", s.m_sourceExact );
            visitor.rect( "outputWindow", s.m_output );
            visitor.rect( "sourceArea", s.m_source );
        }

        //! Writes each saved value as a line of the settings file.
        struct JsonWriter
        {
            std::string m_text = "{";

            void add( const char* name, const std::string& value )
            {
                m_text += ( m_text.size() > 1 ? ",\n  \"" : "\n  \"" ) + std::string( name ) + "\": " + value;
            }

            void flag( const char* name, bool& value )
            {
                add( name, value ? "true" : "false" );
            }

            template <class Value> void number( const char* name, Value& value, int, int )
            {
                if constexpr ( std::is_floating_point_v<Value> )
                {
                    add( name, std::to_string( value ) );
                }
                else
                {
                    add( name, std::to_string( int( value ) ) );
                }
            }

            void rect( const char* name, Rect& r )
            {
                add( name, "[" + std::to_string( r.m_left ) + ", " + std::to_string( r.m_top ) + ", " + std::to_string( r.m_right ) + ", " +
                               std::to_string( r.m_bottom ) + "]" );
            }
        };

        //! Reads each saved value back, leaving it as it was where the file has none that fits.
        struct JsonReader
        {
            const Json& m_json;

            //! The value of that name if it is of that type, else null. Type::number_float: any number.
            const Json* find( const char* name, Json::value_t type ) const
            {
                const Json::const_iterator found = m_json.find( name );
                const bool there = found != m_json.end() && ( type == Json::value_t::number_float ? found->is_number() : found->type() == type );
                return there ? &*found : nullptr;
            }

            void flag( const char* name, bool& value ) const
            {
                if ( const Json* found = find( name, Json::value_t::boolean ) )
                {
                    value = found->get<bool>();
                }
            }

            template <class Value> void number( const char* name, Value& value, int low, int high ) const
            {
                const Json* found = find( name, Json::value_t::number_float );
                if ( !found )
                {
                    return;
                }
                const double number = std::clamp( found->get<double>(), double( low ), double( high ) );
                if constexpr ( std::is_floating_point_v<Value> )
                {
                    value = Value( number );
                }
                else
                {
                    value = static_cast<Value>( int( number ) );
                }
            }

            void rect( const char* name, Rect& r ) const
            {
                const Json* found = find( name, Json::value_t::array );
                if ( !found || found->size() != 4 )
                {
                    return;
                }
                std::int32_t edge[4];
                for ( std::size_t i = 0; i < 4; ++i )
                {
                    const Json& part = ( *found )[i];
                    if ( !part.is_number() )
                    {
                        return;
                    }
                    edge[i] = std::int32_t( std::clamp( part.get<double>(), -100000.0, 100000.0 ) );
                }
                if ( edge[2] > edge[0] && edge[3] > edge[1] )
                {
                    r = { edge[0], edge[1], edge[2], edge[3] };
                }
            }
        };

    } // namespace

    bool parseHotkey( const std::wstring& text, unsigned& modifiers, unsigned& key )
    {
        modifiers = 0;
        key       = 0;
        for ( size_t from = 0; from <= text.size(); )
        {
            const size_t to   = std::min( text.find( L'+', from ), text.size() );
            std::wstring part = text.substr( from, to - from );
            for ( wchar_t& c : part )
            {
                c = ( c >= L'a' && c <= L'z' ) ? wchar_t( c - 32 ) : c;
            }
            const bool last = to == text.size();
            from            = to + 1;
            if ( !last )
            {
                if ( part == L"CTRL" )
                {
                    modifiers |= kModControl;
                }
                else if ( part == L"ALT" )
                {
                    modifiers |= kModAlt;
                }
                else if ( part == L"SHIFT" )
                {
                    modifiers |= kModShift;
                }
                else if ( part == L"WIN" )
                {
                    modifiers |= kModWin;
                }
                else
                {
                    return false;
                }
            }
            else if ( part.size() == 1 && ( ( part[0] >= L'A' && part[0] <= L'Z' ) || ( part[0] >= L'0' && part[0] <= L'9' ) ) )
            {
                key = part[0];
            }
            else if ( part.size() >= 2 && part.size() <= 3 && part[0] == L'F' && part.find_first_not_of( L"0123456789", 1 ) == std::wstring::npos )
            {
                const int number = std::stoi( part.substr( 1 ) );
                if ( number < 1 || number > 24 )
                {
                    return false;
                }
                key = kKeyF1 + unsigned( number ) - 1;
            }
            else
            {
                return false;
            }
        }
        return key >= kKeyF1 || ( key && ( modifiers & ( kModControl | kModAlt | kModWin ) ) );
    }

    std::string toJson( const UserState& state )
    {
        UserState   s    = state;
        JsonWriter  writer;
        visit( s, writer );
        const std::function<std::string( const std::wstring& )> quoted = []( const std::wstring& value ) { return Json( narrow( value ) ).dump(); };
        writer.add( "unit", quoted( s.m_unit ) );
        writer.add( "lockHotkey", quoted( s.m_lockHotkey ) );
        writer.add( "lockHotkeyDefault", "\"Ctrl+Alt+L\"" ); // says which default the file was written under
        writer.add( "screenshotHotkey", quoted( s.m_screenshotHotkey ) );
        return writer.m_text + "\n}\n";
    }

    bool fromJson( const std::string& text, UserState& state )
    {
        const Json json = Json::parse( text, nullptr, false );
        if ( !json.is_object() )
        {
            return false;
        }
        const JsonReader reader{ json };
        if ( const Json* found = reader.find( "unit", Json::value_t::string ) )
        {
            const std::wstring name = wide( found->get<std::string>() );
            // Only a plain file name: the setting must not reach outside the units folder.
            if ( name.find_first_of( L"\\/:" ) == std::wstring::npos )
            {
                state.m_unit = name;
            }
        }
        if ( const Json* found = reader.find( "lockHotkey", Json::value_t::string ) )
        {
            const std::wstring wanted    = wide( found->get<std::string>() );
            unsigned           modifiers = 0;
            unsigned           key       = 0;
            // Up to 0.4.0 the default, saved like any choice, was Lossless Scaling's shortcut. A
            // file from then moves on to the new one.
            const bool oldDefault = wanted == L"Ctrl+Alt+S" && !reader.find( "lockHotkeyDefault", Json::value_t::string );
            if ( !oldDefault && parseHotkey( wanted, modifiers, key ) )
            {
                state.m_lockHotkey = wanted;
            }
        }
        if ( const Json* found = reader.find( "screenshotHotkey", Json::value_t::string ) )
        {
            const std::wstring wanted    = wide( found->get<std::string>() );
            unsigned           modifiers = 0;
            unsigned           key       = 0;
            if ( parseHotkey( wanted, modifiers, key ) )
            {
                state.m_screenshotHotkey = wanted;
            }
        }
        // Up to 0.8.0 a flag chose between the two whites, and was saved as true unless D65 had
        // been asked for.
        bool old9300K = true;
        reader.flag( "whitePoint9300K", old9300K );
        if ( !old9300K )
        {
            state.m_settings.m_white = WhiteChoice::D65;
        }
        visit( state, reader );
        // Earlier versions could turn the tone map off, saved as no exposure.
        if ( state.m_settings.m_toneExposure <= 0 )
        {
            state.m_settings.m_toneExposure = Settings{}.m_toneExposure;
        }
        return true;
    }

} // namespace crt
