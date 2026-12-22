#include "platform/windows/about.h"

#include <windows.h>

#include <cstring>
#include <cwchar>

std::vector<std::uint8_t> drawAboutCard(int width, int height)
{
    std::vector<std::uint8_t> pixels(size_t(width) * size_t(height) * 4);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap) {
        HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        const RECT all{0, 0, width, height};
        HBRUSH blue = CreateSolidBrush(RGB(48, 44, 160));
        FillRect(dc, &all, blue);
        DeleteObject(blue);
        HFONT font = CreateFontW(8, 8, 0, 0, FW_NORMAL, 0, 0, 0, OEM_CHARSET, OUT_RASTER_PRECIS,
            CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH, L"Terminal");
        HGDIOBJ oldFont = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);

        const wchar_t* lines[]{
            L"CRT-ME " CRTME_VERSION,
            L"BY CRAIG HUPIN (ALTHAR93)",
            L"",
            L"CTRL+ALT+C  MOVE / RESIZE",
            L"SHIFT+DRAG  SNAP TO WINDOW",
            L"DBL CLICK   FULL SCREEN",
            L"ESC         LEAVE OUTPUT OR",
            L"            MOVE MODE",
            L"TRAY ICON   ALL SETTINGS",
            L"",
            L"MADE WITH CLAUDE (AI)",
            L"",
            L"ESC OR CLICK TO CLOSE",
        };
        // Set as one block in the middle, clear of anything overscan would cut off.
        constexpr int rows = int(std::size(lines)), spacing = 14, columns = 27;
        const int left = (width - columns * 8) / 2, top = (height - rows * spacing) / 2;
        for (int i = 0; i < rows; ++i) {
            SetTextColor(dc, i == 0 ? RGB(255, 255, 110) : RGB(235, 235, 255));
            TextOutW(dc, left, top + i * spacing, lines[i], int(wcslen(lines[i])));
        }
        GdiFlush();
        std::memcpy(pixels.data(), bits, pixels.size());
        for (size_t i = 3; i < pixels.size(); i += 4)
            pixels[i] = 255;
        SelectObject(dc, oldFont);
        SelectObject(dc, oldBitmap);
        DeleteObject(font);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    return pixels;
}
