// Sliders, opened from the tray menu: a menu cannot hold one.
#include "platform/windows/app.h"

#include <commctrl.h>

#include <cmath>
#include <cwchar>
#include <functional>

namespace crt::overlay
{

namespace
{

struct Slider
{
    int low, high, page, tick, usual; // usual: where Reset puts it
    std::function<int()> read;
    std::function<void(int)> write;
    std::function<std::wstring()> describe;
    HWND bar = nullptr, label = nullptr;
};

constexpr int kRow = 68; // height of a slider with its label, at 100% scaling
constexpr int kReset = 1;

HWND window = nullptr;
std::vector<Slider> sliders;

LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case WM_COMMAND:
        if (LOWORD(wparam) != kReset)
        {
            break;
        }
        for (const Slider& slider : sliders)
        {
            SendMessageW(slider.bar, TBM_SETPOS, TRUE, slider.usual);
            slider.write(slider.usual);
            SetWindowTextW(slider.label, slider.describe().c_str());
        }
        redraw();
        return 0;
    case WM_HSCROLL:
        for (const Slider& slider : sliders)
        {
            if (slider.bar == reinterpret_cast<HWND>(lparam))
            {
                slider.write(int(SendMessageW(slider.bar, TBM_GETPOS, 0, 0)));
                SetWindowTextW(slider.label, slider.describe().c_str());
                redraw();
            }
        }
        return 0;
    case WM_ACTIVATE: // gone as soon as something else is clicked
        if (LOWORD(wparam) == WA_INACTIVE)
        {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        break;
    case WM_DESTROY:
        window = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void open(const wchar_t* title, std::vector<Slider> wanted)
{
    if (window)
    {
        DestroyWindow(window);
    }
    sliders = std::move(wanted);

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    static const bool registered = [instance]
    {
        const INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES};
        InitCommonControlsEx(&controls);
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = proc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"crt-me sliders";
        return RegisterClassExW(&wc) != 0;
    }();
    if (!registered)
    {
        return;
    }

    // By the pointer, which is where the menu was, and wholly on that monitor.
    const int width = scaled(360), height = scaled(80 + kRow * int(sliders.size()));
    POINT at;
    GetCursorPos(&at);
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
    window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"crt-me sliders", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                             std::clamp<LONG>(at.x - width / 2, work.left, work.right - width), std::clamp<LONG>(at.y - height, work.top, work.bottom - height),
                             width, height, nullptr, nullptr, instance, nullptr);
    if (!window)
    {
        return;
    }
    // Like the output, it must not be part of what is captured.
    SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE);
    RECT inside;
    GetClientRect(window, &inside);
    for (size_t i = 0; i < sliders.size(); ++i)
    {
        Slider& slider = sliders[i];
        const int top = scaled(kRow * int(i));
        slider.label = CreateWindowExW(0, L"STATIC", slider.describe().c_str(), WS_CHILD | WS_VISIBLE | SS_CENTER, 0, top + scaled(8), inside.right, scaled(20),
                                       window, nullptr, instance, nullptr);
        slider.bar = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_AUTOTICKS, scaled(8), top + scaled(30),
                                     inside.right - scaled(16), scaled(36), window, nullptr, instance, nullptr);
        SendMessageW(slider.label, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
        SendMessageW(slider.bar, TBM_SETRANGE, FALSE, MAKELPARAM(slider.low, slider.high));
        SendMessageW(slider.bar, TBM_SETTICFREQ, slider.tick, 0);
        SendMessageW(slider.bar, TBM_SETPAGESIZE, 0, slider.page);
        SendMessageW(slider.bar, TBM_SETPOS, TRUE, slider.read());
    }
    const HWND reset =
        CreateWindowExW(0, L"BUTTON", L"Reset to default", WS_CHILD | WS_VISIBLE | WS_TABSTOP, (inside.right - scaled(130)) / 2,
                        scaled(kRow * int(sliders.size()) + 8), scaled(130), scaled(26), window, reinterpret_cast<HMENU>(INT_PTR(kReset)), instance, nullptr);
    SendMessageW(reset, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(sliders.front().bar);
    redraw();
}

} // namespace

void showExposureSlider()
{
    if (app.settings.toneExposure <= 0) // it was off
    {
        app.settings.toneExposure = crt::Settings{}.toneExposure;
    }
    constexpr int kStops = 16, kPerStop = 10; // either way; slider positions
    const int usual = int(std::lround(std::log2(crt::Settings{}.toneExposure) * kPerStop));
    open(L"CRT-me: brightness", {{-kStops * kPerStop, kStops * kPerStop, kPerStop, 4 * kPerStop, usual,
                                  [] { return int(std::lround(std::log2(app.settings.toneExposure) * kPerStop)); },
                                  [](int position) { app.settings.toneExposure = std::exp2(float(position) / kPerStop); },
                                  []
                                  {
                                      wchar_t text[64];
                                      swprintf_s(text, L"Exposure %+.1f stops (\u00d7%.4g)", std::log2(app.settings.toneExposure), app.settings.toneExposure);
                                      return std::wstring(text);
                                  }}});
}

void showDriveSliders()
{
    std::vector<Slider> wanted;
    const wchar_t* const names[]{L"Red", L"Green", L"Blue"};
    for (int gun = 0; gun < 3; ++gun)
    {
        wanted.push_back({50, 150, 5, 25, 100, [gun] { return app.settings.drive[gun]; }, [gun](int percent) { app.settings.drive[gun] = percent; },
                          [gun, name = names[gun]] { return std::wstring(name) + L" drive " + std::to_wstring(app.settings.drive[gun]) + L"%"; }});
    }
    open(L"CRT-me: red, green and blue", std::move(wanted));
}

} // namespace crt::overlay
