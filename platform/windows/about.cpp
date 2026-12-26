#include "platform/windows/about.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <cwchar>

namespace crt
{

std::vector<std::uint8_t> drawAboutCard(int width, int height, const std::wstring& lockHotkey, const std::wstring& screenshotHotkey)
{
    // A shortcut from the settings, in capitals and padded to line up with the rest.
    auto row = [](std::wstring keys, const wchar_t* does)
    {
        CharUpperBuffW(keys.data(), DWORD(keys.size()));
        keys.resize(std::max<size_t>(keys.size() + 1, 12), L' ');
        return keys + does;
    };

    const std::wstring lock = row(lockHotkey, L"LOCK MOUSE"), shot = row(screenshotHotkey, L"SCREENSHOT");
    std::vector<std::uint8_t> pixels(size_t(width) * size_t(height) * 4);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};

    void* bits = nullptr;

    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);

    if (bitmap)
    {
        HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        const RECT all{0, 0, width, height};
        HBRUSH blue = CreateSolidBrush(RGB(48, 44, 160));
        FillRect(dc, &all, blue);
        DeleteObject(blue);
        HFONT font =
            CreateFontW(8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH, L"Terminal");
        HGDIOBJ oldFont = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);

        const wchar_t* lines[]{
            L"CRT-ME " CRTME_VERSION,
            L"BY CRAIG HUPIN (ALTHAR93)",
            L"WITH CLAUDE (AI)",
            L"",
            L"CTRL+ALT+C  MOVE / RESIZE",
            shot.c_str(),
            lock.c_str(),
            L"",
            L"SHIFT+DRAG  SNAP TO WINDOW",
            L"DBL CLICK   FULL SCREEN",
            L"ESC         LEAVE OUTPUT OR",
            L"            MOVE MODE",
            L"TRAY ICON   ALL SETTINGS",
            L"",
            L"ESC OR CLICK TO CLOSE",
        };

        // Set as one block in the middle, clear of anything overscan would cut off.
        constexpr int rows = int(std::size(lines)), spacing = 13, columns = 27;
        const int left = (width - columns * 8) / 2, top = (height - rows * spacing) / 2;

        for (int i = 0; i < rows; ++i)
        {
            SetTextColor(dc, i == 0 ? RGB(255, 255, 110) : RGB(235, 235, 255));
            TextOutW(dc, left, top + i * spacing, lines[i], int(wcslen(lines[i])));
        }

        GdiFlush();
        std::memcpy(pixels.data(), bits, pixels.size());
        for (size_t i = 3; i < pixels.size(); i += 4)
        {
            pixels[i] = 255;
        }

        SelectObject(dc, oldFont);
        SelectObject(dc, oldBitmap);
        DeleteObject(font);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    return pixels;
}

std::vector<std::uint8_t> drawCaption(int width, int height, const std::wstring& text, const std::wstring& corner)
{
    // Capitals, broken between words to what fits across.
    std::wstring rest = text;
    CharUpperBuffW(rest.data(), DWORD(rest.size()));
    const size_t across = size_t(std::max(width / 8 - 4, 8));
    std::vector<std::wstring> lines;
    while (!rest.empty() && lines.size() < 4)
    {
        // A new line in the text always starts one here.
        const size_t whole = std::min(rest.find(L'\n'), rest.size());
        size_t cut = whole <= across ? whole : rest.rfind(L' ', across);
        if (cut == std::wstring::npos || cut == 0)
        {
            cut = std::min(across, whole);
        }
        lines.push_back(rest.substr(0, cut));
        rest.erase(0, cut);
        rest.erase(0, rest.find_first_not_of(L" \n"));
    }

    std::vector<std::uint8_t> pixels(size_t(width) * size_t(height) * 4);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap)
    {
        HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        HFONT font =
            CreateFontW(8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH, L"Terminal");
        HGDIOBJ oldFont = SelectObject(dc, font);
        SetBkColor(dc, RGB(1, 1, 1)); // not quite black, to be told from the clear surround
        SetTextColor(dc, RGB(120, 255, 120));
        int top = height * 5 / 6 - int(lines.size()) * 12;
        for (const std::wstring& line : lines)
        {
            const std::wstring padded = L" " + line + L" ";
            TextOutW(dc, (width - int(padded.size()) * 8) / 2, top, padded.c_str(), int(padded.size()));
            top += 12;
        }
        // In from the edges, clear of the tube's rounded corner and overscan.
        std::wstring rest_of_corner = corner;
        CharUpperBuffW(rest_of_corner.data(), DWORD(rest_of_corner.size()));
        top = height * 5 / 6 + 4;
        while (!rest_of_corner.empty())
        {
            const size_t end = std::min(rest_of_corner.find(L'\n'), rest_of_corner.size());
            const std::wstring padded = L" " + rest_of_corner.substr(0, end) + L" ";
            TextOutW(dc, width - width / 10 - int(padded.size()) * 8, top, padded.c_str(), int(padded.size()));
            rest_of_corner.erase(0, end + 1);
            top += 10;
        }
        GdiFlush();
        std::memcpy(pixels.data(), bits, pixels.size());
        for (size_t i = 0; i < pixels.size(); i += 4)
        {
            pixels[i + 3] = pixels[i] || pixels[i + 1] || pixels[i + 2] ? 255 : 0;
        }
        SelectObject(dc, oldFont);
        SelectObject(dc, oldBitmap);
        DeleteObject(font);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    return pixels;
}

int labelWidth(const std::wstring& text)
{
    return (int(text.size()) + 1) * 8;
}

std::vector<std::uint8_t> drawLabel(const std::wstring& text)
{
    const int width = labelWidth(text);
    std::wstring capitals = text;
    CharUpperBuffW(capitals.data(), DWORD(capitals.size()));

    std::vector<std::uint8_t> pixels(size_t(width) * kLabelHeight * 4);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -kLabelHeight, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);

    if (bitmap)
    {
        HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        HFONT font =
            CreateFontW(8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH, L"Terminal");
        HGDIOBJ oldFont = SelectObject(dc, font);
        const RECT all{0, 0, width, kLabelHeight};
        HBRUSH plate = CreateSolidBrush(RGB(15, 15, 15));
        FillRect(dc, &all, plate);
        DeleteObject(plate);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 230, 0));
        TextOutW(dc, 4, 2, capitals.c_str(), int(capitals.size()));
        GdiFlush();
        std::memcpy(pixels.data(), bits, pixels.size());
        for (size_t i = 3; i < pixels.size(); i += 4)
        {
            pixels[i] = 255;
        }
        SelectObject(dc, oldFont);
        SelectObject(dc, oldBitmap);
        DeleteObject(font);
        DeleteObject(bitmap);
    }

    DeleteDC(dc);
    return pixels;
}

} // namespace crt
