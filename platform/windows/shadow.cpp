#include "platform/windows/shadow.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "core/glass.h"

namespace crt
{

namespace
{

struct Size
{
    int width, height, margin;
};

// Black, with the alpha of each pixel outside the output worked out from where it falls on the
// face of the tube: the same trace as phosphorPoint() in shaders/09_glass.slang.
void paint(std::uint32_t* pixels, Size size, const crt::Tube& tube, bool curved)
{
    const bool flatX = tube.faceplate == crt::Faceplate::Flat;
    const bool flatY = tube.faceplate != crt::Faceplate::Spherical;
    const double viewW = 2 * crt::apparentHalfSize(tube, tube.widthMm / 2, flatX);
    const double viewH = 2 * crt::apparentHalfSize(tube, tube.heightMm / 2, flatY);
    const double reach = shadowWidthMm(tube);
    const int outputW = size.width - 2 * size.margin, outputH = size.height - 2 * size.margin;

    // One quarter is worked out and mirrored into the other three.
    for (int y = 0; y < (size.height + 1) / 2; ++y)
    {
        for (int x = 0; x < (size.width + 1) / 2; ++x)
        {
            const double px = x + 0.5 - size.margin, py = y + 0.5 - size.margin;
            std::uint32_t alpha = 0;
            if (px < 0 || py < 0)
            {
                double mmX, mmY; // from the middle of the picture
                if (curved)
                {
                    const double ax = std::abs(px / outputW - 0.5) * viewW;
                    const double ay = std::abs(py / outputH - 0.5) * viewH;
                    if (tube.faceplate == crt::Faceplate::Spherical)
                    {
                        const double r = std::hypot(ax, ay);
                        const double scale = r > 0 ? crt::phosphorOffset(tube, r) / r : 1;
                        mmX = ax * scale;
                        mmY = ay * scale;
                    }
                    else
                    {
                        mmX = crt::phosphorOffset(tube, ax, flatX);
                        mmY = crt::phosphorOffset(tube, ay, flatY);
                    }
                }
                else
                {
                    mmX = std::abs(px / outputW - 0.5) * tube.widthMm;
                    mmY = std::abs(py / outputH - 0.5) * tube.heightMm;
                }
                const double outside = std::hypot(std::max(mmX - tube.widthMm / 2, 0.0), std::max(mmY - tube.heightMm / 2, 0.0));
                const double t = std::clamp(outside / reach, 0.0, 1.0);
                alpha = std::uint32_t(std::lround(255 * (1 - t * t * (3 - 2 * t))));
            }
            const int mirrorX = size.width - 1 - x, mirrorY = size.height - 1 - y;
            const std::uint32_t value = alpha << 24; // premultiplied black
            pixels[y * size.width + x] = pixels[y * size.width + mirrorX] = value;
            pixels[mirrorY * size.width + x] = pixels[mirrorY * size.width + mirrorX] = value;
        }
    }
}

} // namespace

void Shadow::create(HINSTANCE instance)
{
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = instance;
    wc.lpszClassName = L"crt-me.shadow";
    RegisterClassExW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr,
                            nullptr, instance, nullptr);
    // It must not be captured, or it would darken a source that lies under it.
    if (hwnd_ && !SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE))
    {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void Shadow::follow(HWND output, const crt::Tube& tube, bool curved, bool wanted)
{
    if (!hwnd_)
    {
        return;
    }
    RECT r{};
    GetWindowRect(output, &r);
    const int outputW = r.right - r.left, outputH = r.bottom - r.top;
    if (!wanted || !IsWindowVisible(output) || IsIconic(output) || outputW < 16 || outputH < 16)
    {
        ShowWindow(hwnd_, SW_HIDE);
        return;
    }
    const std::array<float, 8> shape{float(outputW),
                                     float(outputH),
                                     tube.widthMm,
                                     tube.heightMm,
                                     float(tube.faceplate) + (curved ? 0.0f : 10.0f),
                                     tube.faceRadiusMm,
                                     tube.thicknessMm,
                                     tube.viewingDistanceMm + 10000 * tube.index};
    const int margin = int(std::ceil(shadowWidthMm(tube) / tube.heightMm * outputH)) + 2;
    const Size size{outputW + 2 * margin, outputH + 2 * margin, margin};
    const RECT at{r.left - margin, r.top - margin, r.right + margin, r.bottom + margin};

    if (shape != shape_)
    {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.width, -size.height, 1, 32, BI_RGB};
        void* bits = nullptr;
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap)
        {
            paint(static_cast<std::uint32_t*>(bits), size, tube, curved);
            HGDIOBJ old = SelectObject(dc, bitmap);
            POINT position{at.left, at.top}, origin{0, 0};
            SIZE extent{size.width, size.height};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            if (UpdateLayeredWindow(hwnd_, screen, &position, &extent, dc, &origin, 0, &blend, ULW_ALPHA))
            {
                shape_ = shape;
                at_ = at;
            }
            SelectObject(dc, old);
            DeleteObject(bitmap);
        }
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
    }
    // Directly under the output, wherever that now is in the stack.
    const bool moved = !EqualRect(&at, &at_);
    if (moved || !IsWindowVisible(hwnd_) || GetWindow(output, GW_HWNDNEXT) != hwnd_)
    {
        SetWindowPos(hwnd_, output, at.left, at.top, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        at_ = at;
    }
}

} // namespace crt
