#ifndef CRTME_APP_SETTINGS_H
#define CRTME_APP_SETTINGS_H
#include <cstdint>
#include <string>

#include "core/tube.h"

namespace crt
{

    //! What is remembered from one run to the next, kept as JSON beside the program.
    //! The set a first run starts with, and the first in the menu: the one that takes the source's shape.
    inline constexpr const wchar_t* kDefaultUnit = L"default.json";
    inline constexpr const wchar_t* kBuiltInUnit = L""; // the generic slot-mask set, which needs no file
    //! What the program's own fallback values are called, should no unit file be read.
    inline constexpr const wchar_t* kGenericName = L"Generic 14-inch slot mask";

    //! A window's place on the screens, in pixels.
    struct Rect
    {
        std::int32_t m_left   = 0;
        std::int32_t m_top    = 0;
        std::int32_t m_right  = 0;
        std::int32_t m_bottom = 0;
    };

    //! The modifiers and keys a shortcut is made of. The numbers are those of Windows, which takes them
    //! as they are; letters and digits are their own characters, and F2 and on follow kKeyF1.
    constexpr unsigned kModAlt     = 1;
    constexpr unsigned kModControl = 2;
    constexpr unsigned kModShift   = 4;
    constexpr unsigned kModWin     = 8;
    constexpr unsigned kKeyF1      = 0x70;

    struct UserState
    {
        //! A first run starts on the default set, with the signal picking it would choose.
        crt::Settings m_settings = []
        {
            crt::Settings s;
            s.m_connection = crt::Connection::Rgb;
            s.m_standard   = crt::Standard::Native;
            s.m_performanceMode = true;
            s.m_overscan        = true;
            return s;
        }();
        bool         m_lockAspect           = true;
        bool         m_separateFrames       = false;
        bool         m_trueSize             = true;  //!< the output as large as the set was in life
        bool         m_trueFull             = false; //!< full screen at true size
        int          m_monitorWidthMm       = 0;     //!< of the main monitor, where it says it wrongly; 0 to believe it
        bool         m_matchPixels          = true;
        bool         m_jpeg                 = false;     //!< screenshots
        bool         m_realWarmUp           = true;      //!< off: the picture is there as soon as the set is switched on
        bool         m_realShutDown         = true;      //!< off: the picture goes as soon as it is switched off
        int          m_dimPercent           = 75;        //!< how dark the screen goes around a selected output; 0 for not at all
        int          m_fullscreenDimPercent = 100;       //!< ... and in full screen, once the pointer and frames have gone
        Rect         m_output{};                         //!< the overlay window; empty if not recorded
        Rect         m_source{};                         //!< the area inside the green frame; empty if not recorded
        int          m_sourceScale      = 2;             //!< its whole multiple of the signal ...
        bool         m_sourceExact      = false;         //!< ... unless it was snapped to an exact size
        std::wstring m_unit             = kDefaultUnit;  //!< file name in the units folder; empty: the generic set
        std::wstring m_lockHotkey       = L"Ctrl+Alt+L"; //!< locks out the mouse and unlocks again
        std::wstring m_screenshotHotkey = L"Ctrl+Alt+P";
    };

    //! Reads "Ctrl+Alt+L" and the like: any of Ctrl, Alt, Shift and Win, then A-Z, 0-9 or F1-F24.
    //! At least one of Ctrl, Alt or Win is needed, or a function key, so that typing cannot set it off.
    bool parseHotkey( const std::wstring& text, unsigned& modifiers, unsigned& key );

    std::string toJson( const UserState& state );
    //! Changes only what the text holds, within sensible limits. False if it is not JSON.
    bool fromJson( const std::string& text, UserState& state );

} // namespace crt

#endif // CRTME_APP_SETTINGS_H
