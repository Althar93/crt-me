#include "app/settings.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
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
        template <class Flag, class Number, class Rect> void visit( UserState& s, Flag flag, Number number, Rect rect )
        {
            crt::Settings& t = s.m_settings;
            flag( "crtEffect", t.m_enabled );
            number( "standard", t.m_standard, 0, 3 ); // PAL, NTSC, C64, native
            number( "input", t.m_connection, 0, 3 );  // RGB, S-Video, composite, aerial
            number( "linesPerField", t.m_signalHeight, 16, 1280 );
            flag( "interlaced", t.m_interlaced );
            number( "setCondition", t.m_condition, 0, 2 );
            number( "colourBleed", t.m_bleed, 0, 2 );
            number( "room", t.m_room, 0, 2 );                        // dark, dim, lit
            number( "toneMapExposure", t.m_toneExposure, 0, 65536 ); // up to 16 stops above 1
            flag( "bloom", t.m_bloom );
            flag( "whitePoint9300K", t.m_white9300K );
            number( "contrastPercent", t.m_contrast, 50, 150 );
            number( "redDrivePercent", t.m_drive[0], 50, 150 );
            number( "greenDrivePercent", t.m_drive[1], 50, 150 );
            number( "blueDrivePercent", t.m_drive[2], 50, 150 );
            flag( "curvedGlass", t.m_curved );
            flag( "halation", t.m_halation );
            flag( "highQualityTargets", t.m_highQuality );
            flag( "overscan", t.m_overscan );
            flag( "phosphorTrails", t.m_trails );
            flag( "rollingScan", t.m_rollingScan );
            flag( "softPictureEdge", t.m_softEdge );
            flag( "phosphorSaturation", t.m_saturation );
            flag( "electronScatter", t.m_scatter );
            flag( "maskDoming", t.m_doming );
            flag( "faintTail", t.m_faintTail );
            number( "phosphorGrainStrength", t.m_grain, 0, 3 ); // off, low, medium, high
            flag( "burnIn", t.m_burnIn );
            flag( "lockAspect", s.m_lockAspect );
            flag( "separateFrames", s.m_separateFrames );
            flag( "trueSize", s.m_trueSize );
            flag( "trueSizeFullScreen", s.m_trueFull );
            number( "monitorWidthMm", s.m_monitorWidthMm, 0, 5000 );
            flag( "matchEnlargedPixels", s.m_matchPixels );
            flag( "screenshotsAsJpg", s.m_jpeg );
            flag( "realisticWarmUp", s.m_realWarmUp );
            flag( "realisticShutDown", s.m_realShutDown );
            number( "backgroundDimPercent", s.m_dimPercent, 0, 100 );
            number( "fullscreenDimPercent", s.m_fullscreenDimPercent, 0, 100 );
            number( "sourceScale", s.m_sourceScale, 1, 8 );
            flag( "sourceExact", s.m_sourceExact );
            rect( "outputWindow", s.m_output );
            rect( "sourceArea", s.m_source );
        }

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
        std::string text = "{";
        auto        add  = [&text]( const char* name, const std::string& value )
        { text += ( text.size() > 1 ? ",\n  \"" : "\n  \"" ) + std::string( name ) + "\": " + value; };
        visit(
            s, [&]( const char* name, bool& value ) { add( name, value ? "true" : "false" ); },
            [&]( const char* name, auto& value, int, int )
            {
                if constexpr ( std::is_floating_point_v<std::decay_t<decltype( value )>> )
                {
                    add( name, std::to_string( value ) );
                }
                else
                {
                    add( name, std::to_string( int( value ) ) );
                }
            },
            [&]( const char* name, Rect& r )
            {
                add( name, "[" + std::to_string( r.m_left ) + ", " + std::to_string( r.m_top ) + ", " + std::to_string( r.m_right ) + ", " +
                               std::to_string( r.m_bottom ) + "]" );
            } );
        const auto quoted = []( const std::wstring& value ) { return Json( narrow( value ) ).dump(); };
        add( "unit", quoted( s.m_unit ) );
        add( "lockHotkey", quoted( s.m_lockHotkey ) );
        add( "lockHotkeyDefault", "\"Ctrl+Alt+L\"" ); // says which default the file was written under
        add( "screenshotHotkey", quoted( s.m_screenshotHotkey ) );
        return text + "\n}\n";
    }

    bool fromJson( const std::string& text, UserState& state )
    {
        const Json json = Json::parse( text, nullptr, false );
        if ( !json.is_object() )
        {
            return false;
        }
        // The value of that name if it is of that type, else null. Type::number_float: any number.
        auto find = [&json]( const char* name, Type type ) -> const Json*
        {
            const auto found = json.find( name );
            const bool there = found != json.end() && ( type == Type::number_float ? found->is_number() : found->type() == type );
            return there ? &*found : nullptr;
        };
        if ( auto found = find( "unit", Type::string ) )
        {
            const std::wstring name = wide( found->get<std::string>() );
            // Only a plain file name: the setting must not reach outside the units folder.
            if ( name.find_first_of( L"\\/:" ) == std::wstring::npos )
            {
                state.m_unit = name;
            }
        }
        if ( auto found = find( "lockHotkey", Type::string ) )
        {
            const std::wstring wanted    = wide( found->get<std::string>() );
            unsigned           modifiers = 0;
            unsigned           key       = 0;
            // Up to 0.4.0 the default, saved like any choice, was Lossless Scaling's shortcut. A
            // file from then moves on to the new one.
            const bool oldDefault = wanted == L"Ctrl+Alt+S" && !find( "lockHotkeyDefault", Type::string );
            if ( !oldDefault && parseHotkey( wanted, modifiers, key ) )
            {
                state.m_lockHotkey = wanted;
            }
        }
        if ( auto found = find( "screenshotHotkey", Type::string ) )
        {
            const std::wstring wanted    = wide( found->get<std::string>() );
            unsigned           modifiers = 0;
            unsigned           key       = 0;
            if ( parseHotkey( wanted, modifiers, key ) )
            {
                state.m_screenshotHotkey = wanted;
            }
        }
        visit(
            state,
            [&]( const char* name, bool& value )
            {
                if ( auto found = find( name, Type::boolean ) )
                {
                    value = found->get<bool>();
                }
            },
            [&]( const char* name, auto& value, int low, int high )
            {
                auto found = find( name, Type::number_float );
                if ( !found )
                {
                    return;
                }
                using Value         = std::decay_t<decltype( value )>;
                const double number = std::clamp( found->template get<double>(), double( low ), double( high ) );
                if constexpr ( std::is_floating_point_v<Value> )
                {
                    value = Value( number );
                }
                else
                {
                    value = static_cast<Value>( int( number ) );
                }
            },
            [&]( const char* name, Rect& r )
            {
                auto found = find( name, Type::array );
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
            } );
        return true;
    }

} // namespace crt
