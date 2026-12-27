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
    Section(const Json& object, std::wstring path, std::wstring& error) : object_(object), path_(std::move(path)), error_(error)
    {}

    template <class T> void number(const char* name, T& value, double low, double high)
    {
        if (!take(name, Type::number_float, L"a number"))
        {
            return;
        }
        const double found = object_[name].get<double>();
        if (found < low || found > high)
        {
            wchar_t range[64];
            std::swprintf(range, 64, L" must be between %g and %g", low, high);
            fail(path_ + wide(name) + range);
            return;
        }
        value = T(found);
    }

    // A list of exactly count numbers.
    template <class T> bool numbers(const char* name, T* values, unsigned count, double low, double high)
    {
        if (!take(name, Type::array, L"a list of numbers"))
        {
            return false;
        }
        const Json& list = object_[name];
        bool good = list.size() == count;
        for (unsigned i = 0; good && i < count; ++i)
        {
            const Json& part = list[i];
            good = part.is_number() && part.get<double>() >= low && part.get<double>() <= high;
            if (good)
            {
                values[i] = T(part.get<double>());
            }
        }
        if (!good)
        {
            fail(path_ + wide(name) + L" must be " + std::to_wstring(count) + L" numbers in range");
        }
        return good;
    }

    void text(const char* name, std::wstring& value)
    {
        if (take(name, Type::string, L"text"))
        {
            value = wide(object_[name].get<std::string>());
        }
    }

    // One of the words; value becomes its position.
    template <class Enum> void choice(const char* name, Enum& value, std::initializer_list<const wchar_t*> words)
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
        fail(path_ + wide(name) + L" must be one of: " + all);
    }

    template <class Body> void section(const char* name, Body body)
    {
        if (!take(name, Type::object, L"a { } group"))
        {
            return;
        }
        Section inner(object_[name], path_ + wide(name) + L".", error_);
        body(inner);
        inner.finish();
    }

    void ignore(const char* name)
    {
        known_.insert(name);
    }

    void finish()
    {
        for (const auto& item : object_.items())
        {
            if (!known_.count(item.key()))
            {
                fail(L"unknown setting " + path_ + wide(item.key()));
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

    const Json& object_;

  private:
    // Type::number_float stands for a number of any kind.
    bool take(const char* name, Type type, const wchar_t* what)
    {
        known_.insert(name);
        if (!object_.contains(name))
        {
            return false;
        }
        const Json& value = object_[name];
        if (type == Type::number_float ? value.is_number() : value.type() == type)
        {
            return true;
        }
        fail(path_ + wide(name) + L" must be " + what);
        return false;
    }

    std::wstring path_;
    std::wstring& error_;
    std::set<std::string> known_;
};

} // namespace

bool parseUnit(const std::string& text, Unit& unit, std::wstring& error)
{
    error.clear();
    // A byte order mark, which editors on Windows may put first, is passed over.
    const Json json = Json::parse(text, nullptr, false);
    if (!json.is_object())
    {
        error = L"not valid JSON (look for a missing or extra comma or bracket, and save it as UTF-8)";
        return false;
    }

    Unit read;
    Tube& t = read.tube;
    Section top(json, L"", error);
    top.text("name", read.name);
    top.ignore("notes");
    top.ignore("sources");
    top.section("screen",
                [&](Section& s)
                {
                    s.number("widthMm", t.widthMm, 50, 1000);
                    s.number("heightMm", t.heightMm, 40, 800);
                    s.choice("source", t.fit, {L"auto", L"keep", L"stretch", L"match"});
                    s.number("overscanAcrossPercent", t.overscanAcross, 0.0, 15.0);
                    s.number("overscanDownPercent", t.overscanDown, 0.0, 15.0);
                });
    top.section("mask",
                [&](Section& s)
                {
                    s.choice("type", t.mask, {L"slot", L"grille", L"dot"});
                    s.number("pitchMm", t.triadPitchMm, 0.15, 2.0);
                    s.number("slotPitchMm", t.slotPitchMm, 0.15, 3.0);
                    s.number("stripeFill", t.stripeFill, 0.2, 1.0);
                    s.number("slotFill", t.slotFill, 0.2, 1.0);
                    s.number("slotRound", t.slotRound, 0.0, 1.0);
                    s.number("damperWires", t.damperWires, 0, 3);
                });
    top.section("beam",
                [&](Section& s)
                {
                    s.number("spotDark", t.spotDark, 0.05, 1.0);
                    s.number("spotBright", t.spotBright, 0.05, 1.5);
                    // Given in pixels of a 320-wide picture, held as a share of the width.
                    float spot = t.spotHorizontal * 320, amp = t.videoAmp * 320;
                    s.number("horizontalSpot", spot, 0.05, 3.0);
                    s.number("videoAmp", amp, 0.05, 3.0);
                    t.spotHorizontal = spot / 320;
                    t.videoAmp = amp / 320;
                });
    top.section("glass",
                [&](Section& s)
                {
                    s.choice("shape", t.faceplate, {L"spherical", L"cylindrical", L"flat"});
                    s.number("radiusMm", t.faceRadiusMm, 250, 10000);
                    s.number("thicknessMm", t.thicknessMm, 1, 40);
                    s.number("index", t.index, 1.3, 1.8);
                    s.number("transmission", t.transmission, 0.1, 1.0);
                    s.number("viewingDistanceMm", t.viewingDistanceMm, 200, 5000);
                });
    top.section("phosphor",
                [&](Section& s)
                {
                    const char* names[3]{"red", "green", "blue"};
                    for (int c = 0; c < 3; ++c)
                    {
                        double xy[2];
                        if (s.numbers(names[c], xy, 2, 0.01, 0.8))
                        {
                            t.phosphor[c] = {xy[0], xy[1]};
                        }
                    }
                    s.number("reflectance", t.phosphorAlbedo, 0.0, 0.9);
                    s.number("whiteNits", t.whiteNits, 30, 500);
                    s.numbers("persistence", t.persistence, 3, 0.0, 0.95);
                });
    if (json.contains("inputs"))
    {
        top.ignore("inputs");
        read.inputs = 0;
        const wchar_t* words[4]{L"rgb", L"svideo", L"composite", L"rf"};
        if (json["inputs"].is_array())
        {
            for (const auto& item : json["inputs"])
            {
                unsigned bit = 0;
                for (int i = 0; i < 4; ++i)
                {
                    if (item.is_string() && wide(item.get<std::string>()) == words[i])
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
    top.text("input", picks);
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
    if (json.contains("signals"))
    {
        top.ignore("signals");
        read.signals = 0;
        const wchar_t* words[4]{L"pal", L"ntsc", L"c64", L"native"}; // as crt::Standard
        if (json["signals"].is_array())
        {
            for (const auto& item : json["signals"])
            {
                unsigned bit = 0;
                for (int i = 0; i < 4; ++i)
                {
                    if (item.is_string() && wide(item.get<std::string>()) == words[i])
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
    top.text("signal", signal);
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
