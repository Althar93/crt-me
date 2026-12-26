#include "platform/windows/user_settings.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <type_traits>

using winrt::Windows::Data::Json::JsonObject;
using winrt::Windows::Data::Json::JsonValue;
using winrt::Windows::Data::Json::JsonValueType;

namespace crt
{

namespace
{

// Walks the values that are saved, so that reading and writing cannot fall out of step.
template <class Flag, class Number, class Rect> void visit(UserState& s, Flag flag, Number number, Rect rect)
{
    crt::Settings& t = s.settings;
    flag(L"crtEffect", t.enabled);
    number(L"standard", t.standard, 0, 3); // PAL, NTSC, C64, native
    number(L"input", t.connection, 0, 3);  // RGB, S-Video, composite, aerial
    number(L"linesPerField", t.signalHeight, 16, 1280);
    flag(L"interlaced", t.interlaced);
    number(L"setCondition", t.condition, 0, 2);
    number(L"colourBleed", t.bleed, 0, 2);
    number(L"room", t.room, 0, 2);                        // dark, dim, lit
    number(L"toneMapExposure", t.toneExposure, 0, 65536); // up to 16 stops above 1
    flag(L"bloom", t.bloom);
    flag(L"whitePoint9300K", t.white9300K);
    number(L"redDrivePercent", t.drive[0], 50, 150);
    number(L"greenDrivePercent", t.drive[1], 50, 150);
    number(L"blueDrivePercent", t.drive[2], 50, 150);
    flag(L"curvedGlass", t.curved);
    flag(L"halation", t.halation);
    flag(L"overscan", t.overscan);
    flag(L"phosphorTrails", t.trails);
    flag(L"rollingScan", t.rollingScan);
    flag(L"softPictureEdge", t.softEdge);
    flag(L"phosphorSaturation", t.saturation);
    flag(L"electronScatter", t.scatter);
    flag(L"maskDoming", t.doming);
    flag(L"faintTail", t.faintTail);
    number(L"phosphorGrainStrength", t.grain, 0, 3); // off, low, medium, high
    flag(L"burnIn", t.burnIn);
    flag(L"lockAspect", s.lockAspect);
    flag(L"separateFrames", s.separateFrames);
    flag(L"trueSize", s.trueSize);
    flag(L"trueSizeFullScreen", s.trueFull);
    number(L"monitorWidthMm", s.monitorWidthMm, 0, 5000);
    flag(L"matchEnlargedPixels", s.matchPixels);
    flag(L"screenshotsAsJpg", s.jpeg);
    flag(L"realisticWarmUp", s.realWarmUp);
    flag(L"realisticShutDown", s.realShutDown);
    number(L"backgroundDimPercent", s.dimPercent, 0, 100);
    number(L"fullscreenDimPercent", s.fullscreenDimPercent, 0, 100);
    number(L"sourceScale", s.sourceScale, 1, 8);
    flag(L"sourceExact", s.sourceExact);
    rect(L"outputWindow", s.output);
    rect(L"sourceArea", s.source);
}

} // namespace

bool parseHotkey(const std::wstring& text, UINT& modifiers, UINT& key)
{
    modifiers = 0;
    key = 0;
    for (size_t from = 0; from <= text.size();)
    {
        const size_t to = std::min(text.find(L'+', from), text.size());
        std::wstring part = text.substr(from, to - from);
        for (wchar_t& c : part)
        {
            c = (c >= L'a' && c <= L'z') ? wchar_t(c - 32) : c;
        }
        const bool last = to == text.size();
        from = to + 1;
        if (!last)
        {
            if (part == L"CTRL")
            {
                modifiers |= MOD_CONTROL;
            }
            else if (part == L"ALT")
            {
                modifiers |= MOD_ALT;
            }
            else if (part == L"SHIFT")
            {
                modifiers |= MOD_SHIFT;
            }
            else if (part == L"WIN")
            {
                modifiers |= MOD_WIN;
            }
            else
            {
                return false;
            }
        }
        else if (part.size() == 1 && ((part[0] >= L'A' && part[0] <= L'Z') || (part[0] >= L'0' && part[0] <= L'9')))
        {
            key = part[0];
        }
        else if (part.size() >= 2 && part.size() <= 3 && part[0] == L'F' && part.find_first_not_of(L"0123456789", 1) == std::wstring::npos)
        {
            const int number = std::stoi(part.substr(1));
            if (number < 1 || number > 24)
            {
                return false;
            }
            key = VK_F1 + number - 1;
        }
        else
        {
            return false;
        }
    }
    return key >= VK_F1 || (key && (modifiers & (MOD_CONTROL | MOD_ALT | MOD_WIN)));
}

std::string toJson(const UserState& state)
{
    UserState s = state;
    std::wstring text = L"{";
    auto add = [&text](const wchar_t* name, const std::wstring& value)
    { text += (text.size() > 1 ? L",\n  \"" : L"\n  \"") + std::wstring(name) + L"\": " + value; };
    visit(
        s, [&](const wchar_t* name, bool& value) { add(name, value ? L"true" : L"false"); },
        [&](const wchar_t* name, auto& value, int, int)
        {
            if constexpr (std::is_floating_point_v<std::decay_t<decltype(value)>>)
            {
                add(name, std::to_wstring(value));
            }
            else
            {
                add(name, std::to_wstring(int(value)));
            }
        },
        [&](const wchar_t* name, RECT& r)
        {
            add(name,
                L"[" + std::to_wstring(r.left) + L", " + std::to_wstring(r.top) + L", " + std::to_wstring(r.right) + L", " + std::to_wstring(r.bottom) + L"]");
        });
    // A file name can hold neither a quote nor a backslash, so it needs no escaping.
    add(L"unit", L"\"" + s.unit + L"\"");
    add(L"lockHotkey", L"\"" + s.lockHotkey + L"\""); // only ever one that parsed
    add(L"lockHotkeyDefault", L"\"Ctrl+Alt+L\"");     // says which default the file was written under
    add(L"screenshotHotkey", L"\"" + s.screenshotHotkey + L"\"");
    return winrt::to_string(text + L"\n}\n");
}

bool fromJson(const std::string& text, UserState& state)
{
    JsonObject json{nullptr};
    if (!JsonObject::TryParse(winrt::to_hstring(text), json))
    {
        return false;
    }
    auto find = [&json](const wchar_t* name, JsonValueType type)
    {
        const bool there = json.HasKey(name) && json.GetNamedValue(name).ValueType() == type;
        return there ? json.GetNamedValue(name) : nullptr;
    };
    if (auto found = find(L"unit", JsonValueType::String))
    {
        const std::wstring name{found.GetString()};
        // Only a plain file name: the setting must not reach outside the units folder.
        if (name.find_first_of(L"\\/:") == std::wstring::npos)
        {
            state.unit = name;
        }
    }
    if (auto found = find(L"lockHotkey", JsonValueType::String))
    {
        const std::wstring wanted{found.GetString()};
        UINT modifiers = 0, key = 0;
        // Up to 0.4.0 the default, saved like any choice, was Lossless Scaling's shortcut. A
        // file from then moves on to the new one.
        const bool oldDefault = wanted == L"Ctrl+Alt+S" && !find(L"lockHotkeyDefault", JsonValueType::String);
        if (!oldDefault && parseHotkey(wanted, modifiers, key))
        {
            state.lockHotkey = wanted;
        }
    }
    if (auto found = find(L"screenshotHotkey", JsonValueType::String))
    {
        const std::wstring wanted{found.GetString()};
        UINT modifiers = 0, key = 0;
        if (parseHotkey(wanted, modifiers, key))
        {
            state.screenshotHotkey = wanted;
        }
    }
    visit(
        state,
        [&](const wchar_t* name, bool& value)
        {
            if (auto found = find(name, JsonValueType::Boolean))
            {
                value = found.GetBoolean();
            }
        },
        [&](const wchar_t* name, auto& value, int low, int high)
        {
            auto found = find(name, JsonValueType::Number);
            if (!found)
            {
                return;
            }
            using Value = std::decay_t<decltype(value)>;
            const double number = std::clamp(found.GetNumber(), double(low), double(high));
            if constexpr (std::is_floating_point_v<Value>)
            {
                value = Value(number);
            }
            else
            {
                value = static_cast<Value>(int(number));
            }
        },
        [&](const wchar_t* name, RECT& r)
        {
            auto found = find(name, JsonValueType::Array);
            if (!found || found.GetArray().Size() != 4)
            {
                return;
            }
            LONG edge[4];
            for (uint32_t i = 0; i < 4; ++i)
            {
                const auto part = found.GetArray().GetAt(i);
                if (part.ValueType() != JsonValueType::Number)
                {
                    return;
                }
                edge[i] = LONG(std::clamp(part.GetNumber(), -100000.0, 100000.0));
            }
            if (edge[2] > edge[0] && edge[3] > edge[1])
            {
                r = {edge[0], edge[1], edge[2], edge[3]};
            }
        });
    return true;
}

} // namespace crt
