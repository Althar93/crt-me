#include "core/unit_file.h"

#include <nlohmann/json.hpp>

#include <cwchar>
#include <set>

#include "core/text.h"

using Json = nlohmann::json;
using Type = nlohmann::json::value_t;

namespace crt
{

    namespace
    {

        // Reads one object, and remembers what was asked for so that a misspelt name can be reported.
        class Section
        {
          public:
            Section( const Json& object, std::wstring path, std::wstring& error )
                : m_object( object )
                , m_path( std::move( path ) )
                , m_error( error )
            {}

            template <class T> void number( const char* name, T& value, double low, double high )
            {
                if ( !take( name, Type::number_float, L"a number" ) )
                {
                    return;
                }
                const double found = m_object[name].get<double>();
                if ( found < low || found > high )
                {
                    wchar_t range[64];
                    std::swprintf( range, 64, L" must be between %g and %g", low, high );
                    fail( m_path + wide( name ) + range );
                    return;
                }
                value = T( found );
            }

            // A list of exactly count numbers.
            template <class T> bool numbers( const char* name, T* values, unsigned count, double low, double high )
            {
                if ( !take( name, Type::array, L"a list of numbers" ) )
                {
                    return false;
                }
                const Json& list = m_object[name];
                bool        good = list.size() == count;
                for ( unsigned i = 0; good && i < count; ++i )
                {
                    const Json& part = list[i];
                    good             = part.is_number() && part.get<double>() >= low && part.get<double>() <= high;
                    if ( good )
                    {
                        values[i] = T( part.get<double>() );
                    }
                }
                if ( !good )
                {
                    fail( m_path + wide( name ) + L" must be " + std::to_wstring( count ) + L" numbers in range" );
                }
                return good;
            }

            void text( const char* name, std::wstring& value )
            {
                if ( take( name, Type::string, L"text" ) )
                {
                    value = wide( m_object[name].get<std::string>() );
                }
            }

            void flag( const char* name, bool& value )
            {
                if ( take( name, Type::boolean, L"true or false" ) )
                {
                    value = m_object[name].get<bool>();
                }
            }

            // One of the words; value becomes its position.
            template <class Enum> void choice( const char* name, Enum& value, std::initializer_list<const wchar_t*> words )
            {
                std::wstring found;
                text( name, found );
                if ( found.empty() )
                {
                    return;
                }
                int          index = 0;
                std::wstring all;
                for ( const wchar_t* word : words )
                {
                    if ( found == word )
                    {
                        value = Enum( index );
                        return;
                    }
                    all += ( index++ ? L", " : L"" ) + std::wstring( word );
                }
                fail( m_path + wide( name ) + L" must be one of: " + all );
            }

            template <class Body> void section( const char* name, Body body )
            {
                if ( !take( name, Type::object, L"a { } group" ) )
                {
                    return;
                }
                Section inner( m_object[name], m_path + wide( name ) + L".", m_error );
                body( inner );
                inner.finish();
            }

            void ignore( const char* name )
            {
                m_known.insert( name );
            }

            void finish()
            {
                for ( const nlohmann::detail::iteration_proxy_value<Json::const_iterator>& item : m_object.items() )
                {
                    if ( !m_known.count( item.key() ) )
                    {
                        fail( L"unknown setting " + m_path + wide( item.key() ) );
                    }
                }
            }

            void fail( const std::wstring& why )
            {
                if ( m_error.empty() )
                {
                    m_error = why;
                }
            }

            const Json& m_object;

          private:
            // Type::number_float stands for a number of any kind.
            bool take( const char* name, Type type, const wchar_t* what )
            {
                m_known.insert( name );
                if ( !m_object.contains( name ) )
                {
                    return false;
                }
                const Json& value = m_object[name];
                if ( type == Type::number_float ? value.is_number() : value.type() == type )
                {
                    return true;
                }
                fail( m_path + wide( name ) + L" must be " + what );
                return false;
            }

            std::wstring          m_path;
            std::wstring&         m_error;
            std::set<std::string> m_known;
        };

    } // namespace

    bool parseUnit( const std::string& text, Unit& unit, std::wstring& error )
    {
        error.clear();
        // A byte order mark, which editors on Windows may put first, is passed over.
        const Json json = Json::parse( text, nullptr, false );
        if ( !json.is_object() )
        {
            error = L"not valid JSON (look for a missing or extra comma or bracket, and save it as UTF-8)";
            return false;
        }

        Unit    read;
        Tube&   t = read.m_tube;
        Section top( json, L"", error );
        top.text( "name", read.m_name );
        top.ignore( "notes" );
        top.ignore( "sources" );
        top.section( "screen",
                     [&]( Section& s )
                     {
                         s.number( "widthMm", t.m_widthMm, 50, 1000 );
                         s.number( "heightMm", t.m_heightMm, 40, 800 );
                         s.number( "cornerRadiusMm", t.m_cornerRadiusMm, 0, 80 );
                         s.number( "edgeBowMm", t.m_edgeBowMm, 0, 20 );
                         s.choice( "source", t.m_fit, { L"auto", L"keep", L"stretch", L"match" } );
                         s.number( "overscanAcrossPercent", t.m_overscanAcross, 0.0, 15.0 );
                         s.number( "overscanDownPercent", t.m_overscanDown, 0.0, 15.0 );
                     } );
        top.section( "mask",
                     [&]( Section& s )
                     {
                         s.choice( "type", t.m_mask, { L"slot", L"grille", L"dot" } );
                         s.number( "pitchMm", t.m_triadPitchMm, 0.15, 2.0 );
                         s.number( "slotPitchMm", t.m_slotPitchMm, 0.15, 3.0 );
                         s.number( "stripeFill", t.m_stripeFill, 0.2, 1.0 );
                         s.number( "slotFill", t.m_slotFill, 0.2, 1.0 );
                         s.number( "slotRound", t.m_slotRound, 0.0, 1.0 );
                         s.number( "damperWires", t.m_damperWires, 0, 3 );
                         s.flag( "wholePixels", t.m_wholePixelTriads );
                     } );
        top.section( "beam",
                     [&]( Section& s )
                     {
                         s.number( "spotDark", t.m_spotDark, 0.05, 1.0 );
                         s.number( "spotBright", t.m_spotBright, 0.05, 1.5 );
                         // Given in pixels of a 320-wide picture, held as a share of the width.
                         float spot = t.m_spotHorizontal * 320;
                         float amp  = t.m_videoAmp * 320;
                         s.number( "horizontalSpot", spot, 0.05, 3.0 );
                         s.number( "videoAmp", amp, 0.05, 3.0 );
                         t.m_spotHorizontal = spot / 320;
                         t.m_videoAmp       = amp / 320;
                     } );
        top.section( "glass",
                     [&]( Section& s )
                     {
                         s.choice( "shape", t.m_faceplate, { L"spherical", L"cylindrical", L"flat" } );
                         s.number( "radiusMm", t.m_faceRadiusMm, 250, 10000 );
                         s.number( "thicknessMm", t.m_thicknessMm, 1, 40 );
                         s.number( "index", t.m_index, 1.3, 1.8 );
                         s.number( "transmission", t.m_transmission, 0.1, 1.0 );
                         s.number( "viewingDistanceMm", t.m_viewingDistanceMm, 200, 5000 );
                     } );
        top.section( "phosphor",
                     [&]( Section& s )
                     {
                         const char* names[3]{ "red", "green", "blue" };
                         for ( int c = 0; c < 3; ++c )
                         {
                             double xy[2];
                             if ( s.numbers( names[c], xy, 2, 0.01, 0.8 ) )
                             {
                                 t.m_phosphor[c] = { xy[0], xy[1] };
                             }
                         }
                         s.number( "reflectance", t.m_phosphorAlbedo, 0.0, 0.9 );
                         s.number( "whiteNits", t.m_whiteNits, 30, 500 );
                         s.choice( "whitePoint", t.m_whitePoint, { L"d65", L"9300k" } );
                         s.numbers( "persistence", t.m_persistence, 3, 0.0, 0.95 );
                     } );
        if ( json.contains( "inputs" ) )
        {
            top.ignore( "inputs" );
            read.m_inputs = 0;
            const wchar_t* words[4]{ L"rgb", L"svideo", L"composite", L"rf" };
            if ( json["inputs"].is_array() )
            {
                for ( const Json& item : json["inputs"] )
                {
                    unsigned bit = 0;
                    for ( int i = 0; i < 4; ++i )
                    {
                        if ( item.is_string() && wide( item.get<std::string>() ) == words[i] )
                        {
                            bit = 1u << i;
                        }
                    }
                    if ( !bit )
                    {
                        top.fail( L"inputs may only list: rgb, svideo, composite, rf" );
                    }
                    read.m_inputs |= bit;
                }
            }
            if ( !read.m_inputs )
            {
                top.fail( L"inputs must list at least one of: rgb, svideo, composite, rf" );
            }
        }
        std::wstring picks;
        top.text( "input", picks );
        if ( !picks.empty() )
        {
            const wchar_t* words[4]{ L"rgb", L"svideo", L"composite", L"rf" };
            for ( int i = 0; i < 4; ++i )
            {
                if ( picks == words[i] )
                {
                    read.m_picks = i;
                }
            }
            if ( read.m_picks < 0 || !( read.m_inputs & ( 1u << read.m_picks ) ) )
            {
                top.fail( L"input must be one of the set's inputs: rgb, svideo, composite, rf" );
            }
        }
        if ( json.contains( "signals" ) )
        {
            top.ignore( "signals" );
            read.m_signals = 0;
            const wchar_t* words[4]{ L"pal", L"ntsc", L"c64", L"native" }; // as crt::Standard
            if ( json["signals"].is_array() )
            {
                for ( const Json& item : json["signals"] )
                {
                    unsigned bit = 0;
                    for ( int i = 0; i < 4; ++i )
                    {
                        if ( item.is_string() && wide( item.get<std::string>() ) == words[i] )
                        {
                            bit = 1u << i;
                        }
                    }
                    if ( !bit )
                    {
                        top.fail( L"signals may only list: pal, ntsc, c64, native" );
                    }
                    read.m_signals |= bit;
                }
            }
            if ( !read.m_signals )
            {
                top.fail( L"signals must list at least one of: pal, ntsc, c64, native" );
            }
        }
        std::wstring signal;
        top.text( "signal", signal );
        if ( signal == L"native" && ( read.m_signals & 8 ) )
        {
            read.m_native = true;
        }
        else if ( !signal.empty() )
        {
            top.fail( L"signal can only be: native, and signals must allow it" );
        }
        top.finish();
        if ( !error.empty() )
        {
            return false;
        }
        if ( read.m_name.empty() )
        {
            error = L"name is missing";
            return false;
        }
        // Three primaries in a line cannot make white.
        const Chromaticity* p    = t.m_phosphor;
        const double area = ( p[1].m_x - p[0].m_x ) * ( p[2].m_y - p[0].m_y ) - ( p[2].m_x - p[0].m_x ) * ( p[1].m_y - p[0].m_y );
        if ( area < 0.02 && area > -0.02 )
        {
            error = L"the phosphor colours are too close to make white";
            return false;
        }
        unit = read;
        return true;
    }

} // namespace crt
