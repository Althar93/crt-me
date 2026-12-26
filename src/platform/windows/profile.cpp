#include "platform/windows/profile.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <cstdio>
#include <set>

using winrt::Windows::Data::Json::JsonObject;
using winrt::Windows::Data::Json::JsonValueType;

namespace crt
{

namespace
{

// Reads one object, and remembers what was asked for so that a misspelt name can be reported.
class Section
{
  public:
    Section(JsonObject object, std::wstring path, std::wstring& error) : object_(object), path_(std::move(path)), error_(error)
    {}

    template <class T> void number(const wchar_t* name, T& value, double low, double high)
    {
        if (!take(name, JsonValueType::Number, L"a number"))
        {
            return;
        }
        const double found = object_.GetNamedNumber(name);
        if (found < low || found > high)
        {
            wchar_t range[64];
            swprintf_s(range, L" must be between %g and %g", low, high);
            fail(path_ + name + range);
            return;
        }
        value = T(found);
    }

    // A list of exactly count numbers.
    template <class T> bool numbers(const wchar_t* name, T* values, unsigned count, double low, double high)
    {
        if (!take(name, JsonValueType::Array, L"a list of numbers"))
        {
            return false;
        }
        const auto list = object_.GetNamedArray(name);
        bool good = list.Size() == count;
        for (unsigned i = 0; good && i < count; ++i)
        {
            const auto part = list.GetAt(i);
            good = part.ValueType() == JsonValueType::Number && part.GetNumber() >= low && part.GetNumber() <= high;
            if (good)
            {
                values[i] = T(part.GetNumber());
            }
        }
        if (!good)
        {
            fail(path_ + name + L" must be " + std::to_wstring(count) + L" numbers in range");
        }
        return good;
    }

    void text(const wchar_t* name, std::wstring& value)
    {
        if (take(name, JsonValueType::String, L"text"))
        {
            value = object_.GetNamedString(name);
        }
    }

    // One of the words; value becomes its position.
    template <class Enum> void choice(const wchar_t* name, Enum& value, std::initializer_list<const wchar_t*> words)
    {
        std::wstring found;
        text(name, found);
        if (found.empty())
        {
            return;
        }
        int index = 0;
        std::wstring all;
        for (const wchar_t* word : words)
        {
            if (found == word)
            {
                value = Enum(index);
                return;
            }
            all += (index++ ? L", " : L"") + std::wstring(word);
        }
        fail(path_ + name + L" must be one of: " + all);
    }

    template <class Body> void section(const wchar_t* name, Body body)
    {
        if (!take(name, JsonValueType::Object, L"a { } group"))
        {
            return;
        }
        Section inner(object_.GetNamedObject(name), path_ + name + L".", error_);
        body(inner);
        inner.finish();
    }

    void ignore(const wchar_t* name)
    {
        known_.insert(name);
    }

    void finish()
    {
        for (const auto& pair : object_)
        {
            if (!known_.count(std::wstring(pair.Key())))
            {
                fail(L"unknown setting " + path_ + std::wstring(pair.Key()));
            }
        }
    }

    void fail(const std::wstring& why)
    {
        if (error_.empty())
        {
            error_ = why;
        }
    }

    JsonObject object_;

  private:
    bool take(const wchar_t* name, JsonValueType type, const wchar_t* what)
    {
        known_.insert(name);
        if (!object_.HasKey(name))
        {
            return false;
        }
        if (object_.GetNamedValue(name).ValueType() == type)
        {
            return true;
        }
        fail(path_ + name + L" must be " + what);
        return false;
    }

    std::wstring path_;
    std::wstring& error_;
    std::set<std::wstring> known_;
};

} // namespace

bool parseUnit(const std::string& text, Unit& unit, std::wstring& error)
{
    error.clear();
    // Editors on Windows may begin a file with a byte order mark.
    const std::string body = text.rfind("\xEF\xBB\xBF", 0) == 0 ? text.substr(3) : text;
    JsonObject json{nullptr};
    if (!JsonObject::TryParse(winrt::to_hstring(body), json))
    {
        error = L"not valid JSON (look for a missing or extra comma or bracket)";
        return false;
    }

    Unit read;
    crt::Tube& t = read.tube;
    Section top(json, L"", error);
    top.text(L"name", read.name);
    top.ignore(L"notes");
    top.ignore(L"sources");
    top.section(L"screen",
                [&](Section& s)
                {
                    s.number(L"widthMm", t.widthMm, 50, 1000);
                    s.number(L"heightMm", t.heightMm, 40, 800);
                    s.choice(L"source", t.fit, {L"auto", L"keep", L"stretch", L"match"});
                    s.number(L"overscanAcrossPercent", t.overscanAcross, 0.0, 15.0);
                    s.number(L"overscanDownPercent", t.overscanDown, 0.0, 15.0);
                });
    top.section(L"mask",
                [&](Section& s)
                {
                    s.choice(L"type", t.mask, {L"slot", L"grille", L"dot"});
                    s.number(L"pitchMm", t.triadPitchMm, 0.15, 2.0);
                    s.number(L"slotPitchMm", t.slotPitchMm, 0.15, 3.0);
                    s.number(L"stripeFill", t.stripeFill, 0.2, 1.0);
                    s.number(L"slotFill", t.slotFill, 0.2, 1.0);
                    s.number(L"slotRound", t.slotRound, 0.0, 1.0);
                    s.number(L"damperWires", t.damperWires, 0, 3);
                });
    top.section(L"beam",
                [&](Section& s)
                {
                    s.number(L"spotDark", t.spotDark, 0.05, 1.0);
                    s.number(L"spotBright", t.spotBright, 0.05, 1.5);
                    // Given in pixels of a 320-wide picture, held as a share of the width.
                    float spot = t.spotHorizontal * 320, amp = t.videoAmp * 320;
                    s.number(L"horizontalSpot", spot, 0.05, 3.0);
                    s.number(L"videoAmp", amp, 0.05, 3.0);
                    t.spotHorizontal = spot / 320;
                    t.videoAmp = amp / 320;
                });
    top.section(L"glass",
                [&](Section& s)
                {
                    s.choice(L"shape", t.faceplate, {L"spherical", L"cylindrical", L"flat"});
                    s.number(L"radiusMm", t.faceRadiusMm, 250, 10000);
                    s.number(L"thicknessMm", t.thicknessMm, 1, 40);
                    s.number(L"index", t.index, 1.3, 1.8);
                    s.number(L"transmission", t.transmission, 0.1, 1.0);
                    s.number(L"viewingDistanceMm", t.viewingDistanceMm, 200, 5000);
                });
    top.section(L"phosphor",
                [&](Section& s)
                {
                    const wchar_t* names[3]{L"red", L"green", L"blue"};
                    for (int c = 0; c < 3; ++c)
                    {
                        double xy[2];
                        if (s.numbers(names[c], xy, 2, 0.01, 0.8))
                        {
                            t.phosphor[c] = {xy[0], xy[1]};
                        }
                    }
                    s.number(L"reflectance", t.phosphorAlbedo, 0.0, 0.9);
                    s.number(L"whiteNits", t.whiteNits, 30, 500);
                    s.numbers(L"persistence", t.persistence, 3, 0.0, 0.95);
                });
    if (json.HasKey(L"inputs"))
    {
        top.ignore(L"inputs");
        read.inputs = 0;
        const wchar_t* words[4]{L"rgb", L"svideo", L"composite", L"rf"};
        if (json.GetNamedValue(L"inputs").ValueType() == JsonValueType::Array)
        {
            for (const auto& item : json.GetNamedArray(L"inputs"))
            {
                unsigned bit = 0;
                for (int i = 0; i < 4; ++i)
                {
                    if (item.ValueType() == JsonValueType::String && item.GetString() == words[i])
                    {
                        bit = 1u << i;
                    }
                }
                if (!bit)
                {
                    top.fail(L"inputs may only list: rgb, svideo, composite, rf");
                }
                read.inputs |= bit;
            }
        }
        if (!read.inputs)
        {
            top.fail(L"inputs must list at least one of: rgb, svideo, composite, rf");
        }
    }
    std::wstring picks;
    top.text(L"input", picks);
    if (!picks.empty())
    {
        const wchar_t* words[4]{L"rgb", L"svideo", L"composite", L"rf"};
        for (int i = 0; i < 4; ++i)
        {
            if (picks == words[i])
            {
                read.picks = i;
            }
        }
        if (read.picks < 0 || !(read.inputs & (1u << read.picks)))
        {
            top.fail(L"input must be one of the set's inputs: rgb, svideo, composite, rf");
        }
    }
    if (json.HasKey(L"signals"))
    {
        top.ignore(L"signals");
        read.signals = 0;
        const wchar_t* words[4]{L"pal", L"ntsc", L"c64", L"native"}; // as crt::Standard
        if (json.GetNamedValue(L"signals").ValueType() == JsonValueType::Array)
        {
            for (const auto& item : json.GetNamedArray(L"signals"))
            {
                unsigned bit = 0;
                for (int i = 0; i < 4; ++i)
                {
                    if (item.ValueType() == JsonValueType::String && item.GetString() == words[i])
                    {
                        bit = 1u << i;
                    }
                }
                if (!bit)
                {
                    top.fail(L"signals may only list: pal, ntsc, c64, native");
                }
                read.signals |= bit;
            }
        }
        if (!read.signals)
        {
            top.fail(L"signals must list at least one of: pal, ntsc, c64, native");
        }
    }
    std::wstring signal;
    top.text(L"signal", signal);
    if (signal == L"native" && (read.signals & 8))
    {
        read.native = true;
    }
    else if (!signal.empty())
    {
        top.fail(L"signal can only be: native, and signals must allow it");
    }
    top.finish();
    if (!error.empty())
    {
        return false;
    }
    if (read.name.empty())
    {
        error = L"name is missing";
        return false;
    }
    // Three primaries in a line cannot make white.
    const auto* p = t.phosphor;
    const double area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
    if (area < 0.02 && area > -0.02)
    {
        error = L"the phosphor colours are too close to make white";
        return false;
    }
    unit = read;
    return true;
}

} // namespace crt
