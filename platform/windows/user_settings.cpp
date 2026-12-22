#include "platform/windows/user_settings.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <cmath>

using winrt::Windows::Data::Json::JsonObject;
using winrt::Windows::Data::Json::JsonValue;
using winrt::Windows::Data::Json::JsonValueType;

namespace {

// Walks the values that are saved, so that reading and writing cannot fall out of step.
template <class Flag, class Number, class Rect>
void visit(UserState& s, Flag flag, Number number, Rect rect)
{
    crt::Settings& t = s.settings;
    flag(L"crtEffect", t.enabled);
    number(L"standard", t.standard, 0, 2);     // PAL, NTSC, C64
    number(L"input", t.connection, 0, 3);      // RGB, S-Video, composite, aerial
    number(L"linesPerField", t.signalHeight, 16, 1280);
    number(L"pixelsAcross", t.signalWidth, 64, 1280);
    number(L"setCondition", t.condition, 0, 2);
    number(L"colourBleed", t.bleed, 0, 2);
    number(L"room", t.room, 0, 2);             // dark, dim, lit
    flag(L"brightnessBoost", t.brightnessBoost);
    flag(L"whitePoint9300K", t.white9300K);
    flag(L"curvedGlass", t.curved);
    flag(L"halation", t.halation);
    flag(L"overscan", t.overscan);
    flag(L"phosphorTrails", t.trails);
    flag(L"rollingScan", t.rollingScan);
    flag(L"pixelExactMask", t.exactMask);
    flag(L"softPictureEdge", t.softEdge);
    flag(L"phosphorSaturation", t.saturation);
    flag(L"electronScatter", t.scatter);
    flag(L"maskDoming", t.doming);
    flag(L"faintTail", t.faintTail);
    flag(L"phosphorGrain", t.grain);
    flag(L"burnIn", t.burnIn);
    flag(L"lockAspect", s.lockAspect);
    flag(L"separateFrames", s.separateFrames);
    flag(L"matchEnlargedPixels", s.matchPixels);
    flag(L"screenshotsAsJpg", s.jpeg);
    number(L"backgroundDimPercent", s.dimPercent, 0, 100);
    number(L"fullscreenDimPercent", s.fullscreenDimPercent, 0, 100);
    number(L"sourceScale", s.sourceScale, 1, 8);
    flag(L"sourceExact", s.sourceExact);
    rect(L"outputWindow", s.output);
    rect(L"sourceArea", s.source);
}

} // namespace

std::string toJson(const UserState& state)
{
    UserState s = state;
    std::wstring text = L"{";
    auto add = [&text](const wchar_t* name, const std::wstring& value) {
        text += (text.size() > 1 ? L",\n  \"" : L"\n  \"") + std::wstring(name) + L"\": " + value;
    };
    visit(s,
        [&](const wchar_t* name, bool& value) { add(name, value ? L"true" : L"false"); },
        [&](const wchar_t* name, auto& value, int, int) { add(name, std::to_wstring(int(value))); },
        [&](const wchar_t* name, RECT& r) {
            add(name, L"[" + std::to_wstring(r.left) + L", " + std::to_wstring(r.top) + L", "
                + std::to_wstring(r.right) + L", " + std::to_wstring(r.bottom) + L"]");
        });
    // A file name can hold neither a quote nor a backslash, so it needs no escaping.
    add(L"unit", L"\"" + s.unit + L"\"");
    return winrt::to_string(text + L"\n}\n");
}

bool fromJson(const std::string& text, UserState& state)
{
    JsonObject json{nullptr};
    if (!JsonObject::TryParse(winrt::to_hstring(text), json))
        return false;
    auto find = [&json](const wchar_t* name, JsonValueType type) {
        const bool there = json.HasKey(name) && json.GetNamedValue(name).ValueType() == type;
        return there ? json.GetNamedValue(name) : nullptr;
    };
    if (auto found = find(L"unit", JsonValueType::String)) {
        const std::wstring name{found.GetString()};
        // Only a plain file name: the setting must not reach outside the units folder.
        if (name.find_first_of(L"\\/:") == std::wstring::npos)
            state.unit = name;
    }
    visit(state,
        [&](const wchar_t* name, bool& value) {
            if (auto found = find(name, JsonValueType::Boolean))
                value = found.GetBoolean();
        },
        [&](const wchar_t* name, auto& value, int low, int high) {
            if (auto found = find(name, JsonValueType::Number))
                value = static_cast<std::decay_t<decltype(value)>>(
                    int(std::clamp(found.GetNumber(), double(low), double(high))));
        },
        [&](const wchar_t* name, RECT& r) {
            auto found = find(name, JsonValueType::Array);
            if (!found || found.GetArray().Size() != 4)
                return;
            LONG edge[4];
            for (uint32_t i = 0; i < 4; ++i) {
                const auto part = found.GetArray().GetAt(i);
                if (part.ValueType() != JsonValueType::Number)
                    return;
                edge[i] = LONG(std::clamp(part.GetNumber(), -100000.0, 100000.0));
            }
            if (edge[2] > edge[0] && edge[3] > edge[1])
                r = {edge[0], edge[1], edge[2], edge[3]};
        });
    return true;
}
