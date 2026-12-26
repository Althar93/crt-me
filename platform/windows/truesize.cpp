// True size: the output drawn as large on the monitor as the set's picture was in life.
#include "platform/windows/app.h"

namespace crt::overlay
{

namespace
{

// The size of a monitor's picture in millimetres, from the description (EDID) it gives Windows.
// Zero if it gives none, as some projectors and remote desktops do.
SIZE reportedSizeMm(HMONITOR monitor)
{
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    DISPLAY_DEVICEW device{sizeof(device)};
    if (!GetMonitorInfoW(monitor, &info) || !EnumDisplayDevicesW(info.szDevice, 0, &device, EDD_GET_DEVICE_INTERFACE_NAME))
    {
        return {};
    }
    // \\?\DISPLAY#<model>#<instance>#{class} names the registry key that holds the description.
    const std::wstring name = device.DeviceID;
    const size_t model = name.find(L'#'), instance = name.find(L'#', model + 1), end = name.find(L'#', instance + 1);
    if (model == std::wstring::npos || instance == std::wstring::npos || end == std::wstring::npos)
    {
        return {};
    }
    const std::wstring key = L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY\\" + name.substr(model + 1, instance - model - 1) + L"\\" +
                             name.substr(instance + 1, end - instance - 1) + L"\\Device Parameters";
    BYTE edid[512];
    DWORD bytes = sizeof(edid);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"EDID", RRF_RT_REG_BINARY, nullptr, edid, &bytes) != ERROR_SUCCESS || bytes < 128)
    {
        return {};
    }
    // Whole centimetres, and, in the first timing block, the same to the millimetre.
    const SIZE rough{edid[21] * 10, edid[22] * 10};
    const SIZE fine{edid[66] | (edid[68] & 0xF0) << 4, edid[67] | (edid[68] & 0x0F) << 8};
    const bool timing = edid[54] || edid[55];
    // Some televisions put their shape (160 x 90) where the size belongs.
    const bool agrees = !rough.cx || (std::abs(fine.cx - rough.cx) <= 15 && std::abs(fine.cy - rough.cy) <= 15);
    return timing && fine.cx && fine.cy && agrees ? fine : rough;
}

// The window that shows the set in use at its own size on its monitor, shrunk if that would not
// fit. Share is how much of true size it is. False if there is no true size to be had.
bool trueSizeWindow(SIZE& window, double& share)
{
    // A set that takes the source's shape is not a real one, and has no size.
    if (app.unit.tube.fit == crt::Fit::Match)
    {
        return false;
    }
    const HMONITOR monitor = MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST);
    const double scale = pixelsPerMm(monitor);
    if (scale <= 0)
    {
        return false;
    }
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const double width = app.tube.widthMm * scale, height = width / pictureAspect();
    // Short of the whole screen, which would count as full screen.
    share = std::min({1.0, 0.95 * (info.rcMonitor.right - info.rcMonitor.left) / width, 0.95 * (info.rcMonitor.bottom - info.rcMonitor.top) / height});
    window = {LONG(std::lround(width * share)), LONG(std::lround(height * share))};
    return true;
}

} // namespace

// Screen pixels to a millimetre; 0 if the monitor's size is not known.
double pixelsPerMm(HMONITOR monitor)
{
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const double width = info.rcMonitor.right - info.rcMonitor.left;
    const double height = info.rcMonitor.bottom - info.rcMonitor.top;
    // A width given in the settings file overrides what the main monitor says.
    if (app.monitorWidthMm > 0 && (info.dwFlags & MONITORINFOF_PRIMARY))
    {
        return std::max(width, height) / app.monitorWidthMm;
    }
    static HMONITOR asked = nullptr; // this is called many times a second
    static SIZE size{};
    if (monitor != asked)
    {
        asked = monitor;
        size = reportedSizeMm(monitor);
    }
    // By the diagonals, which holds however the monitor is turned.
    return size.cx && size.cy ? std::hypot(width, height) / std::hypot(double(size.cx), double(size.cy)) : 0.0;
}

// Whether there is a true size to be had: the set has one, and the monitor's is known.
bool trueSizeAvailable()
{
    SIZE window{};
    double share = 1;
    return trueSizeWindow(window, share);
}

// Full screen at true size: the same window in the middle of its monitor, with the rest of the
// screen left to go black around it. False if true size is off or there is none to be had.
bool trueSizeFullRect(RECT& full)
{
    SIZE window{};
    double share = 1;
    if (!app.trueSize || !trueSizeWindow(window, share))
    {
        return false;
    }
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    const int left = (info.rcMonitor.left + info.rcMonitor.right - window.cx) / 2;
    const int top = (info.rcMonitor.top + info.rcMonitor.bottom - window.cy) / 2;
    full = {left, top, left + window.cx, top + window.cy};
    return true;
}

std::wstring trueSizeLabel()
{
    SIZE window{};
    double share = 1;
    if (app.unit.tube.fit == crt::Fit::Match)
    {
        return L"True size (this unit is always true size)";
    }
    if (!trueSizeWindow(window, share))
    {
        return L"True size (the monitor's size is not known)";
    }
    if (share < 1)
    {
        return L"True size (" + std::to_wstring(int(share * 100)) + L"%: the set is bigger than the screen)";
    }
    return L"True size";
}

// Called often: sizes the output afresh after a change of set, monitor or setting. Full screen
// is left alone, as is a window being dragged.
void keepTrueSize()
{
    if (!app.trueSize || app.sizing || app.held || app.exiting || IsIconic(app.hwnd))
    {
        return;
    }
    RECT r;
    GetWindowRect(app.hwnd, &r);
    SIZE wanted{};
    double share = 1;
    if (!trueSizeWindow(wanted, share))
    {
        // Full screen carries over to a set with no size of its own, which fills the screen.
        if (!app.trueFull)
        {
            return;
        }
        app.trueFull = false;
        r = fullScreenRect(r);
    }
    else
    {
        // Already filling the screen, as it was before true size or with another set: that is
        // full screen still, now at the true size.
        if (fillsScreen())
        {
            app.trueFull = true;
        }
        RECT to{};
        if (app.trueFull)
        {
            trueSizeFullRect(to);
        }
        else
        {
            if (std::abs(r.right - r.left - wanted.cx) <= 1 && std::abs(r.bottom - r.top - wanted.cy) <= 1)
            {
                return;
            }
            MONITORINFO info{sizeof(info)};
            GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
            // About the same centre, but all of it on the monitor.
            to.left =
                std::clamp<int>((r.left + r.right - wanted.cx) / 2, info.rcMonitor.left, std::max<int>(info.rcMonitor.left, info.rcMonitor.right - wanted.cx));
            to.top =
                std::clamp<int>((r.top + r.bottom - wanted.cy) / 2, info.rcMonitor.top, std::max<int>(info.rcMonitor.top, info.rcMonitor.bottom - wanted.cy));
            to.right = to.left + wanted.cx;
            to.bottom = to.top + wanted.cy;
            app.beforeFull = {};
        }
        if (std::abs(r.left - to.left) <= 1 && std::abs(r.top - to.top) <= 1 && std::abs(r.right - to.right) <= 1 && std::abs(r.bottom - to.bottom) <= 1)
        {
            return;
        }
        r = to;
    }
    SetWindowPos(app.hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Sizing the output by hand ends it.
void dropTrueSize()
{
    if (!app.trueSize)
    {
        return;
    }
    app.trueSize = app.trueFull = false;
    showCaption(L"True size off");
}

} // namespace crt::overlay
