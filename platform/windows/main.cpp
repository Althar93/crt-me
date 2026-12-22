#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winrt/base.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>

#include "core/signal.h"
#include "gpu/d3d11/renderer.h"
#include "platform/windows/capture.h"
#include "platform/windows/image_io.h"
#include "platform/windows/source_frame.h"
#include "platform/windows/window_snap.h"

namespace {

constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kModalTimer = 1;
constexpr UINT kHoverTimer = 2;
constexpr int kHotkeyEdit = 1;
constexpr int kHotkeyShot = 2;
constexpr UINT kOutputSnapped = WM_APP + 5;

// Parts of the window that can be grabbed.
enum Zone : int { kZoneLeft = 1, kZoneRight = 2, kZoneTop = 4, kZoneBottom = 8, kZoneMove = 16 };

// Sizes at 100% scaling. The grip position must match the shader.
constexpr int kGrabBand = 12;       // grabbable strip inside each edge
constexpr int kRevealDistance = 48; // controls appear this close to an edge
constexpr int kGripHalfWidth = 48, kGripTop = 14, kGripBottom = 38;
constexpr ULONGLONG kIntroMs = 4000; // controls stay up this long after showing

enum MenuId : UINT {
    kMenuEdit = 100, kMenuVisible, kMenuAspect, kMenuExit,
    kMenuCrt, kMenuBoost, kMenuWhite9300, kMenuWhiteD65, kMenuSignal256, kMenuSignal320, kMenuSignal410, kMenuSignal640,
    kMenuCurved, kMenuHalation, kMenuRoomDark, kMenuRoomDim, kMenuRoomLit,
    kMenuRgb, kMenuSVideo, kMenuComposite, kMenuRf, kMenuLines240, kMenuLines288, kMenuFrames,
    kMenuPal, kMenuNtsc, kMenuC64,
    kMenuIdeal, kMenuTypical, kMenuWorn, kMenuOverscan, kMenuTrails, kMenuPower, kMenuDegauss,
    kMenuMatchPixels, kMenuShot, kMenuShotFolder, kMenuShotPng, kMenuShotJpg,
    kMenuBleedOff, kMenuBleedTypical, kMenuBleedHeavy, kMenuRollingScan
};

struct App {
    HWND hwnd = nullptr;
    Renderer renderer;
    MonitorCapture capture;
    SourceFrame source;
    DragSnap drag;
    bool separateFrames = false;
    crt::Tube tube;
    crt::Settings settings;
    HMONITOR monitor = nullptr;
    HANDLE frameEvent = nullptr;
    UINT taskbarCreated = 0;
    bool editMode = false;
    bool lockAspect = true;
    bool testPattern = false;
    bool ready = false;
    bool dirty = false; // a redraw is waiting for the screen
    long long drawnField = -1;
    double drawnAt = 0;
    bool powered = true;
    double switchedAt = 0;  // when the power last changed
    double degaussedAt = -100;

    // Signal size taken from enlarged pixels under a snapped frame.
    bool matchPixels = true;
    bool shotJpeg = false;
    int detectedScale = 0;              // 0 while the signal size is the user's own choice
    int chosenWidth = 0, chosenHeight = 0; // what to go back to

    // Hover controls.
    bool interactive = false; // temporarily not click-through
    bool sizing = false;      // inside the Windows move / size loop
    bool highlight = false;
    int zone = 0;
    ULONGLONG introUntil = 0;

    // Self-test statistics.
    int frames = 0;
} app;

int scaled(int value)
{
    return MulDiv(value, int(GetDpiForWindow(app.hwnd)), 96);
}

int zoneAt(POINT p)
{
    RECT r;
    GetWindowRect(app.hwnd, &r);
    if (!PtInRect(&r, p))
        return 0;
    const int band = scaled(kGrabBand);
    int zone = 0;
    if (p.x < r.left + band) zone |= kZoneLeft;
    if (p.x >= r.right - band) zone |= kZoneRight;
    if (p.y < r.top + band) zone |= kZoneTop;
    if (p.y >= r.bottom - band) zone |= kZoneBottom;
    if (!zone && std::abs(p.x - (r.left + r.right) / 2) < scaled(kGripHalfWidth)
        && p.y >= r.top + scaled(kGripTop) && p.y < r.top + scaled(kGripBottom))
        zone = kZoneMove;
    return zone;
}

double seconds()
{
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return double(now.QuadPart) / double(frequency.QuadPart);
}

long long currentField()
{
    return static_cast<long long>(seconds() * crt::signalFor(app.settings.standard).fieldsPerSecond);
}

crt::PowerState powerState(double now)
{
    const double since = now - app.switchedAt;
    crt::PowerState state = app.powered ? crt::poweringOn(since) : crt::poweringOff(since);
    const double ringing = now - app.degaussedAt;
    if (app.powered && ringing < 2.0)
        state.degauss = std::max(state.degauss, float(std::exp(-ringing / 0.4)));
    return state;
}

// Dots, noise, hum, the supply and switching all change while the screen is still.
bool animating()
{
    if (!app.ready || !app.settings.enabled || !IsWindowVisible(app.hwnd))
        return false;
    const double now = seconds();
    if (now - app.switchedAt < (app.powered ? crt::kPowerOnSeconds : crt::kPowerOffSeconds) + 0.2)
        return true;
    if (!app.powered)
        return false;
    return app.settings.connection == crt::Connection::Composite
        || app.settings.connection == crt::Connection::Rf
        || app.settings.condition != crt::Condition::Ideal || app.settings.trails
        || app.settings.rollingScan
        || now - app.degaussedAt < 2.2;
}

// What the overlay is showing, without the frames and controls drawn around it.
View currentView()
{
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(app.monitor, &info);
    RECT crop;
    if (app.separateFrames)
        crop = app.source.sourceRect();
    else
        GetWindowRect(app.hwnd, &crop);

    View view;
    view.cropOrigin[0] = float(crop.left - info.rcMonitor.left);
    view.cropOrigin[1] = float(crop.top - info.rcMonitor.top);
    view.cropSize[0] = float(crop.right - crop.left);
    view.cropSize[1] = float(crop.bottom - crop.top);
    view.uiScale = float(GetDpiForWindow(app.hwnd)) / 96.0f;
    view.field = currentField();
    view.time = seconds();
    view.power = powerState(view.time);
    return view;
}

void redraw()
{
    if (!app.ready || !IsWindowVisible(app.hwnd))
        return;
    // Never wait here: this runs inside Windows' drag loop. If the screen is not ready, the
    // request stays and is drawn from the latest state a moment later.
    app.dirty = !app.renderer.readyForFrame();
    if (app.dirty)
        return;

    View view = currentView();
    view.separateFrames = app.separateFrames;
    view.borderWidth = app.editMode ? 6.0f : 0.0f;
    view.testPattern = app.testPattern;
    view.showControls = app.highlight;
    view.activeZone = app.zone;
    view.seconds = view.time - app.drawnAt;
    app.drawnAt = view.time;
    app.drawnField = view.field;
    app.renderer.draw(view, app.tube, app.settings);
}

void followMonitor()
{
    HMONITOR current = MonitorFromWindow(app.separateFrames ? app.source.hwnd() : app.hwnd,
        MONITOR_DEFAULTTONEAREST);
    if (current != app.monitor) {
        app.monitor = current;
        app.capture.start(current, app.renderer.device(), app.frameEvent);
    }
}

void pumpCapture()
{
    if (app.ready && app.capture.poll(app.renderer)) {
        ++app.frames;
        // While the signal is animating, the next field picks the new picture up.
        if (!animating())
            redraw();
    }
}

void animate()
{
    if (app.dirty || (animating() && currentField() != app.drawnField))
        redraw();
}

void setClickThrough(bool through)
{
    LONG_PTR style = GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE);
    style = through ? (style | WS_EX_TRANSPARENT) : (style & ~LONG_PTR(WS_EX_TRANSPARENT));
    SetWindowLongPtrW(app.hwnd, GWL_EXSTYLE, style);
}

// A click-through window gets no mouse messages, so the cursor is polled instead.
void updateHover()
{
    if (!app.ready || app.sizing || !IsWindowVisible(app.hwnd))
        return;

    POINT cursor;
    RECT window;
    if (!GetCursorPos(&cursor) || !GetWindowRect(app.hwnd, &window))
        return;

    int zone = zoneAt(cursor);
    RECT outer = window, inner = window;
    InflateRect(&outer, scaled(kRevealDistance), scaled(kRevealDistance));
    InflateRect(&inner, -scaled(kRevealDistance), -scaled(kRevealDistance));
    const bool nearEdge = PtInRect(&outer, cursor) && !PtInRect(&inner, cursor);

    if (!app.editMode) {
        // Do not grab a drag that started in the window underneath.
        const bool buttonDown = GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0;
        const bool interactive = zone && (app.interactive || !buttonDown);
        if (interactive != app.interactive) {
            app.interactive = interactive;
            setClickThrough(!interactive);
        }
        if (!interactive)
            zone = 0;
    }

    const bool highlight = app.editMode || nearEdge || GetTickCount64() < app.introUntil;
    if (highlight != app.highlight || zone != app.zone) {
        app.highlight = highlight;
        app.zone = zone;
        redraw();
    }
}

void setEditMode(bool edit)
{
    app.editMode = edit;
    app.interactive = false;
    setClickThrough(!edit);
    if (edit) {
        ShowWindow(app.hwnd, SW_SHOW);
        SetForegroundWindow(app.hwnd);
    }
    redraw();
}

void setSeparateFrames(bool separate)
{
    app.separateFrames = separate;
    if (separate) {
        RECT output;
        GetWindowRect(app.hwnd, &output);
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
        app.source.setSignal(app.settings.signalWidth, app.settings.signalHeight);
        // Beside the output if there is room, otherwise in the monitor's top-left corner.
        const int width = app.settings.signalWidth * 2, margin = scaled(32);
        const bool beside = output.left - info.rcWork.left >= width + 2 * margin;
        app.source.place(beside ? output.left - width - margin : info.rcWork.left + margin,
            beside ? output.top : info.rcWork.top + margin, 2);
    }
    app.source.show(separate && IsWindowVisible(app.hwnd));
    followMonitor();
    redraw();
}

void notify(const std::wstring& text)
{
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = app.hwnd;
    data.uID = 1;
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    wcscpy_s(data.szInfoTitle, L"crt-me");
    wcsncpy_s(data.szInfo, text.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

// Pictures\crt-me, made if need be.
std::wstring screenshotFolder()
{
    PWSTR pictures = nullptr;
    const HRESULT found = SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_CREATE, nullptr, &pictures);
    const std::wstring base = SUCCEEDED(found) ? pictures : L"";
    CoTaskMemFree(pictures);
    winrt::check_hresult(found);
    const std::filesystem::path folder = std::filesystem::path(base) / L"crt-me";
    std::filesystem::create_directories(folder);
    return folder.wstring();
}

// Saves the tube's picture at the overlay's size. The overlay hides itself from screen capture,
// so ordinary screenshot tools cannot do this.
bool saveScreenshot(const std::wstring& folder, std::wstring& path)
{
    RECT client;
    GetClientRect(app.hwnd, &client);
    View view = currentView();
    view.seconds = 0; // leaves the supply and trails where they are
    double gpuMs = 0;
    Image image{UINT(client.right), UINT(client.bottom), {}};
    if (app.renderer.sourceWidth() <= 0 || !image.width || !image.height)
        return false;
    image.bgra = app.renderer.drawImage(image.width, image.height, view, app.tube, app.settings, gpuMs, true);
    for (size_t i = 3; i < image.bgra.size(); i += 4)
        image.bgra[i] = 255; // as it looks over black

    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t name[64];
    swprintf_s(name, L"crt-%04u%02u%02u-%02u%02u%02u-%03u.%ls", now.wYear, now.wMonth, now.wDay,
        now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, app.shotJpeg ? L"jpg" : L"png");
    path = (std::filesystem::path(folder) / name).wstring();
    saveImage(path, image);
    return true;
}

void takeScreenshot()
{
    try {
        std::wstring path;
        if (saveScreenshot(screenshotFolder(), path))
            notify(L"Saved " + std::filesystem::path(path).filename().wstring() + L". Click to open the folder.");
        else
            notify(L"There is no picture to save yet.");
    } catch (const winrt::hresult_error& error) {
        notify(L"Screenshot failed: " + std::wstring(error.message()));
    } catch (const std::exception&) {
        notify(L"Screenshot failed: the folder could not be used.");
    }
}

void openScreenshotFolder()
{
    try {
        ShellExecuteW(nullptr, L"open", screenshotFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } catch (const std::exception&) {
        notify(L"The screenshot folder could not be opened.");
    } catch (const winrt::hresult_error&) {
        notify(L"The screenshot folder could not be opened.");
    }
}

// Puts the signal size back to the user's choice after a detection.
void forgetDetection()
{
    if (app.detectedScale) {
        app.settings.signalWidth = app.chosenWidth;
        app.settings.signalHeight = app.chosenHeight;
        app.detectedScale = 0;
    }
}

// After a Shift-snap: if the picture there has enlarged pixels, sends it at its real size.
void matchSourcePixels(bool fromFrame)
{
    if (!app.matchPixels)
        return;
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(app.monitor, &info);
    RECT area;
    if (fromFrame)
        area = app.source.sourceRect();
    else
        GetWindowRect(app.hwnd, &area);
    RECT onMonitor = area;
    OffsetRect(&onMonitor, -info.rcMonitor.left, -info.rcMonitor.top);
    const crt::PixelGrid grid = app.renderer.pixelGrid(onMonitor);

    forgetDetection();
    if (grid.scale > 1) {
        const int width = (area.right - area.left - grid.offsetX) / grid.scale;
        const int height = (area.bottom - area.top - grid.offsetY) / grid.scale;
        const std::wstring size = std::to_wstring(width) + L" x " + std::to_wstring(height) + L" ("
            + std::to_wstring(grid.scale) + L"x pixels)";
        // A set of this kind draws between about 160 and 300 lines.
        if (width >= 64 && width <= 1280 && height >= 160 && height <= 300) {
            app.chosenWidth = app.settings.signalWidth;
            app.chosenHeight = app.settings.signalHeight;
            app.detectedScale = grid.scale;
            app.settings.signalWidth = width;
            app.settings.signalHeight = height;
            if (fromFrame) {
                app.source.setSignal(width, height);
                const int left = area.left + grid.offsetX, top = area.top + grid.offsetY;
                app.source.setArea({left, top, left + width * grid.scale, top + height * grid.scale});
            }
            notify(L"Source detected: " + size);
        } else {
            notify(L"Found " + size + L", which is not a size this set can show. Keeping your setting.");
        }
    }
    if (app.separateFrames)
        app.source.setSignal(app.settings.signalWidth, app.settings.signalHeight);
    redraw();
}

void trayIcon(DWORD action)
{
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = app.hwnd;
    data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = kTrayMessage;
    // At the tray's own size, so that the small drawing is used and not a shrunken large one.
    data.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wcscpy_s(data.szTip, L"crt-me (Ctrl+Alt+C: move/resize; Shift while moving: snap)");
    Shell_NotifyIconW(action, &data);
}

void showTrayMenu()
{
    HMENU menu = CreatePopupMenu();
    HMENU into = menu; // the menu that item() and line() add to
    auto item = [&into](UINT id, const wchar_t* text, bool checked, bool usable = true) {
        AppendMenuW(into, MF_STRING | (checked ? MF_CHECKED : 0u) | (usable ? 0u : MF_GRAYED), id, text);
    };
    auto line = [&into] { AppendMenuW(into, MF_SEPARATOR, 0, nullptr); };
    // Fills a submenu and hangs it on the current one. DestroyMenu(menu) frees it too.
    auto group = [&into](const wchar_t* text, auto fill, bool usable = true) {
        const HMENU parent = into, child = CreatePopupMenu();
        into = child;
        fill();
        into = parent;
        AppendMenuW(parent, MF_POPUP | (usable ? 0u : MF_GRAYED), reinterpret_cast<UINT_PTR>(child), text);
    };
    const crt::Settings& s = app.settings;
    const bool ntsc = s.standard == crt::Standard::Ntsc;
    const bool rgb = s.connection == crt::Connection::Rgb;

    item(kMenuEdit, L"Move / resize\tCtrl+Alt+C", app.editMode);
    item(kMenuVisible, L"Show overlay", IsWindowVisible(app.hwnd) != FALSE);
    item(kMenuCrt, L"CRT effect", s.enabled);
    item(kMenuPower, L"TV power", app.powered);
    line();
    group(L"Frame and snapping", [&] {
        item(kMenuAspect, L"Lock 4:3", app.lockAspect);
        item(kMenuFrames, L"Separate source (green) and output (yellow)", app.separateFrames);
        item(kMenuMatchPixels, L"Match enlarged pixels when snapping", app.matchPixels);
        if (app.detectedScale) {
            const std::wstring found = L"Detected: " + std::to_wstring(s.signalWidth) + L" x "
                + std::to_wstring(s.signalHeight) + L" (" + std::to_wstring(app.detectedScale) + L"x)";
            item(0, found.c_str(), false, false);
        }
    });
    group(L"Signal and input", [&] {
        item(kMenuPal, L"PAL (50 Hz)", s.standard == crt::Standard::Pal);
        item(kMenuNtsc, L"NTSC (60 Hz)", ntsc);
        item(kMenuC64, L"Commodore 64, PAL (50.12 Hz)", s.standard == crt::Standard::C64Pal);
        line();
        item(kMenuRgb, L"Input: RGB", rgb);
        item(kMenuSVideo, L"Input: S-Video", s.connection == crt::Connection::SVideo);
        item(kMenuComposite, L"Input: composite", s.connection == crt::Connection::Composite);
        item(kMenuRf, L"Input: aerial / RF", s.connection == crt::Connection::Rf);
        line();
        item(kMenuLines240, L"240 lines", s.signalHeight == 240);
        item(kMenuLines288, L"288 lines (PAL)", s.signalHeight == 288, !ntsc);
        line();
        item(kMenuSignal256, L"256 pixels across", s.signalWidth == 256);
        item(kMenuSignal320, L"320 pixels across", s.signalWidth == 320);
        item(kMenuSignal410, L"410 pixels across (C64 PAL with border)", s.signalWidth == 410);
        item(kMenuSignal640, L"640 pixels across", s.signalWidth == 640);
    });
    group(L"Effects", [&] {
        // RGB has no separate colour signal to bleed.
        group(rgb ? L"Colour bleed (not on RGB)" : L"Colour bleed", [&] {
            item(kMenuBleedOff, L"Off", s.bleed == 0);
            item(kMenuBleedTypical, L"Typical", s.bleed == 1);
            item(kMenuBleedHeavy, L"Heavy", s.bleed == 2);
        }, !rgb);
        item(kMenuTrails, L"Phosphor trails (emulated)", s.trails);
        item(kMenuRollingScan, L"Rolling scan (emulated)", s.rollingScan);
        item(kMenuBoost, L"Brightness boost (emulated)", s.brightnessBoost);
    });
    group(L"TV set and room", [&] {
        item(kMenuIdeal, L"Set: faultless", s.condition == crt::Condition::Ideal);
        item(kMenuTypical, L"Set: typical", s.condition == crt::Condition::Typical);
        item(kMenuWorn, L"Set: worn", s.condition == crt::Condition::Worn);
        item(kMenuDegauss, L"Degauss", false);
        line();
        item(kMenuCurved, L"Curved faceplate", s.curved);
        item(kMenuHalation, L"Halation", s.halation);
        item(kMenuOverscan, L"Overscan (5%)", s.overscan);
        item(kMenuWhite9300, L"White 9300 K", s.white9300K);
        item(kMenuWhiteD65, L"White D65", !s.white9300K);
        line();
        item(kMenuRoomDark, L"Dark room", s.room == 0);
        item(kMenuRoomDim, L"Dim room", s.room == 1);
        item(kMenuRoomLit, L"Lit room", s.room == 2);
    });
    group(L"Screenshots", [&] {
        item(kMenuShot, L"Save screenshot\tCtrl+Alt+S", false);
        item(kMenuShotFolder, L"Open screenshots folder", false);
        line();
        item(kMenuShotPng, L"Save as PNG", !app.shotJpeg);
        item(kMenuShotJpg, L"Save as JPG", app.shotJpeg);
    });
    line();
    item(kMenuExit, L"Exit", false);

    POINT cursor;
    GetCursorPos(&cursor);
    SetForegroundWindow(app.hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, app.hwnd, nullptr);
    DestroyMenu(menu);
}

LRESULT hitTest(LPARAM lparam)
{
    switch (zoneAt({GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)})) {
    case kZoneTop | kZoneLeft: return HTTOPLEFT;
    case kZoneTop | kZoneRight: return HTTOPRIGHT;
    case kZoneBottom | kZoneLeft: return HTBOTTOMLEFT;
    case kZoneBottom | kZoneRight: return HTBOTTOMRIGHT;
    case kZoneLeft: return HTLEFT;
    case kZoneRight: return HTRIGHT;
    case kZoneTop: return HTTOP;
    case kZoneBottom: return HTBOTTOM;
    case kZoneMove: return HTCAPTION;
    }
    // In move / resize mode the whole window can be dragged.
    return app.editMode ? HTCAPTION : HTTRANSPARENT;
}

void keepAspect(WPARAM edge, RECT& r)
{
    const int width = r.right - r.left, height = r.bottom - r.top;
    if (edge == WMSZ_TOP || edge == WMSZ_BOTTOM) {
        r.right = r.left + MulDiv(height, 4, 3);
        return;
    }
    const int wanted = MulDiv(width, 3, 4);
    if (edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
        r.top = r.bottom - wanted;
    else
        r.bottom = r.top + wanted;
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (app.taskbarCreated && message == app.taskbarCreated) {
        trayIcon(NIM_ADD); // Explorer restarted.
        return 0;
    }
    switch (message) {
    case WM_NCHITTEST:
        return (app.editMode || app.interactive) ? hitTest(lparam) : HTTRANSPARENT;
    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCAPTION) {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            return TRUE;
        }
        break;
    case WM_SIZING:
        if (app.lockAspect) {
            keepAspect(wparam, *reinterpret_cast<RECT*>(lparam));
            return TRUE;
        }
        break;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize = {320, 240};
        return 0;
    case WM_WINDOWPOSCHANGED:
        if (app.ready) {
            auto pos = reinterpret_cast<WINDOWPOS*>(lparam);
            if (!(pos->flags & SWP_NOSIZE))
                app.renderer.resize(pos->cx, pos->cy);
            followMonitor();
            redraw();
        }
        return 0;
    // Dragging runs a modal loop inside Windows, so a timer keeps frames flowing.
    case WM_ENTERSIZEMOVE:
        app.sizing = true;
        SetTimer(hwnd, kModalTimer, 10, nullptr);
        return 0;
    case WM_NCLBUTTONDOWN:
        app.drag.press(hwnd, {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)});
        break; // Windows runs the drag from here
    case WM_MOVING:
        // Shift gives the window exactly its target's size, whatever the 4:3 lock says.
        app.drag.moving(hwnd, *reinterpret_cast<RECT*>(lparam), [](const RECT& target) { return target; });
        return TRUE;
    case WM_EXITSIZEMOVE:
        if (app.drag.snapped() && !app.separateFrames)
            PostMessageW(hwnd, kOutputSnapped, 0, 0);
        app.drag.end(hwnd);
        app.sizing = false;
        KillTimer(hwnd, kModalTimer);
        return 0;
    case WM_TIMER:
        if (wparam == kHoverTimer)
            updateHover();
        else {
            pumpCapture();
            animate();
        }
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE && app.editMode)
            setEditMode(false);
        return 0;
    case WM_HOTKEY:
        if (wparam == kHotkeyEdit)
            setEditMode(!app.editMode);
        else if (wparam == kHotkeyShot)
            takeScreenshot();
        return 0;
    case kTrayMessage:
        if (LOWORD(lparam) == NIN_BALLOONUSERCLICK)
            openScreenshotFolder();
        if (LOWORD(lparam) == WM_RBUTTONUP || LOWORD(lparam) == WM_LBUTTONUP)
            showTrayMenu();
        return 0;
    case SourceFrame::kSnapped:
        if (app.ready)
            matchSourcePixels(true);
        return 0;
    case kOutputSnapped:
        if (app.ready)
            matchSourcePixels(false);
        return 0;
    case WM_COMMAND:
        // Choosing a size or standard by hand ends the detected one.
        if ((LOWORD(wparam) >= kMenuSignal256 && LOWORD(wparam) <= kMenuSignal640)
            || (LOWORD(wparam) >= kMenuLines240 && LOWORD(wparam) <= kMenuLines288)
            || (LOWORD(wparam) >= kMenuPal && LOWORD(wparam) <= kMenuC64))
            forgetDetection();
        switch (LOWORD(wparam)) {
        case kMenuBleedOff: app.settings.bleed = 0; break;
        case kMenuBleedTypical: app.settings.bleed = 1; break;
        case kMenuBleedHeavy: app.settings.bleed = 2; break;
        case kMenuShot: takeScreenshot(); break;
        case kMenuShotFolder: openScreenshotFolder(); break;
        case kMenuShotPng: app.shotJpeg = false; break;
        case kMenuShotJpg: app.shotJpeg = true; break;
        case kMenuMatchPixels:
            app.matchPixels = !app.matchPixels;
            if (!app.matchPixels)
                forgetDetection();
            break;
        case kMenuEdit: setEditMode(!app.editMode); break;
        case kMenuVisible:
            ShowWindow(hwnd, IsWindowVisible(hwnd) ? SW_HIDE : SW_SHOWNA);
            app.introUntil = GetTickCount64() + kIntroMs;
            app.source.show(app.separateFrames && IsWindowVisible(hwnd));
            redraw();
            break;
        case kMenuAspect: app.lockAspect = !app.lockAspect; break;
        case kMenuExit: DestroyWindow(hwnd); break;
        case kMenuCrt: app.settings.enabled = !app.settings.enabled; break;
        case kMenuBoost: app.settings.brightnessBoost = !app.settings.brightnessBoost; break;
        case kMenuWhite9300: app.settings.white9300K = true; break;
        case kMenuWhiteD65: app.settings.white9300K = false; break;
        case kMenuSignal256: app.settings.signalWidth = 256; break;
        case kMenuSignal320: app.settings.signalWidth = 320; break;
        case kMenuSignal410: app.settings.signalWidth = 410; break;
        case kMenuSignal640: app.settings.signalWidth = 640; break;
        case kMenuCurved: app.settings.curved = !app.settings.curved; break;
        case kMenuHalation: app.settings.halation = !app.settings.halation; break;
        case kMenuRoomDark: app.settings.room = 0; break;
        case kMenuRoomDim: app.settings.room = 1; break;
        case kMenuRoomLit: app.settings.room = 2; break;
        case kMenuRgb: app.settings.connection = crt::Connection::Rgb; break;
        case kMenuSVideo: app.settings.connection = crt::Connection::SVideo; break;
        case kMenuComposite: app.settings.connection = crt::Connection::Composite; break;
        case kMenuRf: app.settings.connection = crt::Connection::Rf; break;
        case kMenuLines240: app.settings.signalHeight = 240; break;
        case kMenuLines288: app.settings.signalHeight = 288; break;
        case kMenuC64:
            app.settings.standard = crt::Standard::C64Pal;
            app.settings.signalHeight = 288;
            app.settings.signalWidth = 410; // the VIC-II's pixels across the active line
            break;
        case kMenuPal:
            app.settings.standard = crt::Standard::Pal;
            if (app.settings.signalWidth == 410)
                app.settings.signalWidth = 320;
            app.settings.signalHeight = 288;
            break;
        case kMenuNtsc:
            app.settings.standard = crt::Standard::Ntsc;
            if (app.settings.signalWidth == 410)
                app.settings.signalWidth = 320;
            app.settings.signalHeight = 240;
            break;
        case kMenuFrames: setSeparateFrames(!app.separateFrames); break;
        case kMenuIdeal: app.settings.condition = crt::Condition::Ideal; break;
        case kMenuTypical: app.settings.condition = crt::Condition::Typical; break;
        case kMenuWorn: app.settings.condition = crt::Condition::Worn; break;
        case kMenuOverscan: app.settings.overscan = !app.settings.overscan; break;
        case kMenuTrails: app.settings.trails = !app.settings.trails; break;
        case kMenuRollingScan: app.settings.rollingScan = !app.settings.rollingScan; break;
        case kMenuDegauss: app.degaussedAt = seconds(); break;
        case kMenuPower:
            app.powered = !app.powered;
            app.switchedAt = seconds();
            break;
        }
        if (app.separateFrames)
            app.source.setSignal(app.settings.signalWidth, app.settings.signalHeight);
        redraw();
        return 0;
    case SourceFrame::kChanged:
        if (app.ready && app.separateFrames) {
            followMonitor();
            redraw();
        }
        return 0;
    case SourceFrame::kDragging:
        app.sizing = wparam != 0;
        if (app.sizing)
            SetTimer(hwnd, kModalTimer, 10, nullptr);
        else
            KillTimer(hwnd, kModalTimer);
        return 0;
    case WM_DESTROY:
        trayIcon(NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

// Processes messages and frames for a while. Returns false once the app should quit.
bool run(DWORD durationMs)
{
    const ULONGLONG end = GetTickCount64() + durationMs;
    for (;;) {
        DWORD wait = INFINITE;
        if (durationMs != INFINITE) {
            const ULONGLONG now = GetTickCount64();
            if (now >= end)
                return true;
            wait = DWORD(end - now);
        }
        if (app.dirty)
            wait = std::min(wait, DWORD(2));
        else if (animating())
            wait = std::min(wait, DWORD(4));
        MsgWaitForMultipleObjects(1, &app.frameEvent, FALSE, wait, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                return false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        pumpCapture();
        animate();
    }
}

void sendLeftButton(bool down)
{
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? (swapped ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN)
                            : (swapped ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP);
    SendInput(1, &input, sizeof(input));
}

void sendShift(bool down)
{
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = VK_SHIFT;
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(input));
}

// Drags with the real mouse. Presses only if our own window is what would receive the click.
bool drag(HWND window, POINT from, int dx, int dy, bool shift = false)
{
    SetCursorPos(from.x, from.y);
    Sleep(300);
    if (WindowFromPoint(from) != window)
        return false;
    sendLeftButton(true);
    Sleep(100);
    if (shift)
        sendShift(true);
    Sleep(50);
    for (int step = 1; step <= 10; ++step) {
        SetCursorPos(from.x + dx * step / 10, from.y + dy * step / 10);
        Sleep(30);
    }
    sendLeftButton(false);
    Sleep(400);
    if (shift)
        sendShift(false);
    return true;
}

// Moves by the grip, then widens by the right edge, without the hotkey.
void dragTest(bool& moved, bool& resized)
{
    std::atomic<bool> done = false;
    std::thread mouse([&] {
        POINT original;
        GetCursorPos(&original);
        RECT before, after;

        GetWindowRect(app.hwnd, &before);
        const POINT grip{(before.left + before.right) / 2, before.top + scaled((kGripTop + kGripBottom) / 2)};
        const bool gripped = drag(app.hwnd, grip, -80, 50);
        GetWindowRect(app.hwnd, &after);
        moved = gripped && std::abs(after.left - before.left + 80) <= 2 && std::abs(after.top - before.top - 50) <= 2
            && after.right - after.left == before.right - before.left;

        GetWindowRect(app.hwnd, &before);
        const POINT edge{before.right - scaled(kGrabBand) / 2, (before.top + before.bottom) / 2};
        const bool grabbed = drag(app.hwnd, edge, 80, 0);
        GetWindowRect(app.hwnd, &after);
        const int width = after.right - after.left;
        resized = grabbed && std::abs(width - (before.right - before.left) - 80) <= 2
            && std::abs(after.bottom - after.top - MulDiv(width, 3, 4)) <= 1;

        SetCursorPos(original.x, original.y);
        done = true;
    });
    // Keep pumping: the drags are handled on this thread.
    while (!done)
        run(100);
    mouse.join();
}

// The green frame: clicks pass through its inside, it drags by the border, it resizes in
// whole multiples, and the output window stays put.
void framesTest(bool& through, bool& moved, bool& snapped)
{
    setSeparateFrames(true);
    app.source.place(100, 100, 1);
    run(500);
    RECT output;
    GetWindowRect(app.hwnd, &output);

    std::atomic<bool> done = false;
    std::thread mouse([&] {
        POINT original;
        GetCursorPos(&original);
        const HWND frame = app.source.hwnd();
        const RECT before = app.source.sourceRect();
        const int width = before.right - before.left, b = app.source.border();
        through = WindowFromPoint({(before.left + before.right) / 2, (before.top + before.bottom) / 2}) != frame;

        const bool dragged = drag(frame, {(before.left + before.right) / 2, before.top - b / 2}, 60, 40);
        RECT after = app.source.sourceRect();
        moved = dragged && std::abs(after.left - before.left - 60) <= 2 && std::abs(after.top - before.top - 40) <= 2;

        const bool pulled = drag(frame, {after.right + b / 2, after.bottom + b / 2}, width - 20, 0);
        after = app.source.sourceRect();
        snapped = pulled && after.right - after.left == 2 * width && app.source.scale() == 2;

        SetCursorPos(original.x, original.y);
        done = true;
    });
    while (!done)
        run(100);
    mouse.join();

    RECT unchanged;
    GetWindowRect(app.hwnd, &unchanged);
    moved = moved && EqualRect(&output, &unchanged);
    setSeparateFrames(false);
}

// A test picture of 240 x 200 pixels, each drawn 4 x 4.
LRESULT CALLBACK enlargedPixels(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message != WM_PAINT)
        return DefWindowProcW(hwnd, message, wparam, lparam);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    unsigned state = 1;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 240; ++x) {
            state = state * 1103515245u + 12345u;
            SetDCBrushColor(dc, (state & 0x10000) ? RGB(230, 230, 230) : RGB(30, 60, 90));
            const RECT cell{x * 4, y * 4, x * 4 + 4, y * 4 + 4};
            FillRect(dc, &cell, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
    EndPaint(hwnd, &ps);
    return 0;
}

// Shift-drags both frames onto a window and checks where they land.
void snapDragTest(bool& outputSnapped, bool& sourceSnapped, bool& pixelsMatched)
{
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = enlargedPixels;
    wc.hInstance = instance;
    wc.lpszClassName = L"snap-test-target";
    RegisterClassExW(&wc);
    RECT frame{0, 0, 960, 800};
    AdjustWindowRectExForDpi(&frame, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_TOPMOST, GetDpiForWindow(app.hwnd));
    HWND target = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"snap test",
        WS_OVERLAPPEDWINDOW, 200, 200, frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr,
        instance, nullptr);
    if (!target)
        return;
    ShowWindow(target, SW_SHOWNOACTIVATE);
    RECT client;
    GetClientRect(target, &client);
    MapWindowPoints(target, nullptr, reinterpret_cast<POINT*>(&client), 2);
    const POINT middle{(client.left + client.right) / 2, (client.top + client.bottom) / 2};

    auto dragOnto = [&](HWND window, POINT from) {
        std::atomic<bool> done = false;
        bool dragged = false;
        std::thread mouse([&] {
            POINT original;
            GetCursorPos(&original);
            dragged = drag(window, from, middle.x - from.x, middle.y - from.y, true);
            SetCursorPos(original.x, original.y);
            done = true;
        });
        while (!done)
            run(100);
        mouse.join();
        return dragged;
    };

    SetWindowPos(app.hwnd, HWND_TOPMOST, 1800, 300, 640, 480, SWP_NOACTIVATE);
    run(500);
    RECT output;
    GetWindowRect(app.hwnd, &output);
    bool dragged = dragOnto(app.hwnd,
        {(output.left + output.right) / 2, output.top + scaled((kGripTop + kGripBottom) / 2)});
    GetWindowRect(app.hwnd, &output);
    outputSnapped = dragged && EqualRect(&output, &client);

    // Move the output clear, then do the same with the green frame.
    SetWindowPos(app.hwnd, nullptr, 2400, 900, 400, 300, SWP_NOZORDER | SWP_NOACTIVATE);
    setSeparateFrames(true);
    app.source.place(1800, 300, 1);
    run(500);
    RECT before = app.source.sourceRect();
    dragged = dragOnto(app.source.hwnd(),
        {(before.left + before.right) / 2, before.top - app.source.border() / 2});
    const RECT source = app.source.sourceRect();
    sourceSnapped = dragged && EqualRect(&source, &client);
    pixelsMatched = app.detectedScale == 4 && app.settings.signalWidth == 240 && app.settings.signalHeight == 200;
    forgetDetection();
    setSeparateFrames(false);
    DestroyWindow(target);
}

// Times what dragging the frames costs, without touching the mouse.
int perfTest(const std::wstring& reportPath)
{
    setSeparateFrames(true);
    app.source.place(300, 200, 2);
    run(4000); // past the warm-up
    LARGE_INTEGER frequency, start, stop;
    QueryPerformanceFrequency(&frequency);
    auto timeMoves = [&](HWND window) {
        RECT r;
        GetWindowRect(window, &r);
        double total = 0, worst = 0;
        for (int i = 1; i <= 120; ++i) {
            QueryPerformanceCounter(&start);
            SetWindowPos(window, nullptr, r.left + i % 60 * 3, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            QueryPerformanceCounter(&stop);
            const double ms = 1000.0 * double(stop.QuadPart - start.QuadPart) / double(frequency.QuadPart);
            total += ms;
            worst = std::max(worst, ms);
            run(1);
        }
        return std::pair<double, double>{total / 120, worst};
    };
    const std::wstring beside = std::filesystem::path(reportPath).parent_path().wstring();
    std::wstring png, jpg;
    bool saved = saveScreenshot(beside, png);
    app.shotJpeg = true;
    saved = saveScreenshot(beside, jpg) && saved;
    app.shotJpeg = false;
    const auto source = timeMoves(app.source.hwnd());
    const auto output = timeMoves(app.hwnd);
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
        return 2;
    fwprintf(report, L"screenshots=%d\n%ls\n%ls\n", saved ? 1 : 0, png.c_str(), jpg.c_str());
    fprintf(report, "green_move_ms mean=%.2f worst=%.2f\n", source.first, source.second);
    fprintf(report, "yellow_move_ms mean=%.2f worst=%.2f\n", output.first, output.second);
    fclose(report);
    return 0;
}

// Checks the things that are easy to get silently wrong. Saves no screen content.
int selfTest(const std::wstring& reportPath)
{
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
        return 2;

    RECT window;
    GetWindowRect(app.hwnd, &window);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(app.monitor, &info);
    RECT region = window;
    OffsetRect(&region, -info.rcMonitor.left, -info.rcMonitor.top);
    InflateRect(&region, -20, -20);

    run(3000);
    const int frames = app.frames;

    DWORD affinity = 0;
    GetWindowDisplayAffinity(app.hwnd, &affinity);

    app.testPattern = true;
    redraw();
    run(1000);
    const double excluded = app.renderer.magentaFraction(region);

    // Positive control: without exclusion the capture must see the magenta.
    SetWindowDisplayAffinity(app.hwnd, WDA_NONE);
    redraw();
    run(1000);
    const double included = app.renderer.magentaFraction(region);
    // Resizing must resize what is drawn, too: check a larger window is filled.
    SetWindowPos(app.hwnd, nullptr, 0, 0, window.right - window.left + 200,
        window.bottom - window.top + 150, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    run(1000);
    RECT grown;
    GetWindowRect(app.hwnd, &grown);
    OffsetRect(&grown, -info.rcMonitor.left, -info.rcMonitor.top);
    InflateRect(&grown, -20, -20);
    const double resized = app.renderer.magentaFraction(grown);

    SetWindowDisplayAffinity(app.hwnd, WDA_EXCLUDEFROMCAPTURE);
    app.testPattern = false;
    redraw();

    const POINT centre{(window.left + window.right) / 2, (window.top + window.bottom) / 2};
    const bool clickThrough = WindowFromPoint(centre) != app.hwnd;

    bool moved = false, sized = false;
    dragTest(moved, sized);

    bool through = false, frameMoved = false, frameSnapped = false;
    framesTest(through, frameMoved, frameSnapped);

    bool outputSnapped = false, sourceSnapped = false, pixelsMatched = false;
    snapDragTest(outputSnapped, sourceSnapped, pixelsMatched);

    const bool pass = pixelsMatched && outputSnapped && sourceSnapped && through && frameMoved && frameSnapped && moved && sized && frames > 0 && affinity == WDA_EXCLUDEFROMCAPTURE
        && excluded >= 0 && excluded < 0.05 && included > 0.9 && resized > 0.9 && clickThrough;

    fprintf(report, "monitor=%.0fx%.0f window=%ldx%ld\n",
        app.renderer.sourceWidth(), app.renderer.sourceHeight(),
        window.right - window.left, window.bottom - window.top);
    fprintf(report, "frames_in_3s=%d\n", frames);
    fprintf(report, "affinity=0x%lx\n", affinity);
    fprintf(report, "own_pixels_in_capture_excluded=%.3f\n", excluded);
    fprintf(report, "own_pixels_in_capture_not_excluded=%.3f\n", included);
    fprintf(report, "own_pixels_after_resize=%.3f\n", resized);
    fprintf(report, "click_through=%d\n", clickThrough ? 1 : 0);
    fprintf(report, "drag_to_move=%d\n", moved ? 1 : 0);
    fprintf(report, "drag_to_resize=%d\n", sized ? 1 : 0);
    fprintf(report, "source_frame_click_through=%d\n", through ? 1 : 0);
    fprintf(report, "source_frame_move=%d\n", frameMoved ? 1 : 0);
    fprintf(report, "source_frame_snap=%d\n", frameSnapped ? 1 : 0);
    fprintf(report, "shift_snap_output=%d\n", outputSnapped ? 1 : 0);
    fprintf(report, "shift_snap_source=%d\n", sourceSnapped ? 1 : 0);
    fprintf(report, "enlarged_pixels_matched=%d\n", pixelsMatched ? 1 : 0);
    fprintf(report, "result=%s\n", pass ? "PASS" : "FAIL");
    fclose(report);
    return pass ? 0 : 1;
}

// Runs the tube on a still image: crt-me --render in.png out.png width height [options]
int renderStill(int argc, wchar_t** argv)
{
    crt::Settings settings;
    long long field = 0;
    crt::PowerState power;
    std::wstring previous;
    int lines = 0, across = 0;
    for (int i = 6; i < argc; ++i) {
        const std::wstring option = argv[i];
        if (option == L"--boost") settings.brightnessBoost = true;
        else if (option == L"--no-boost") settings.brightnessBoost = false;
        else if (option == L"--d65") settings.white9300K = false;
        else if (option == L"--off") settings.enabled = false;
        else if (option == L"--input" && i + 1 < argc) {
            const std::wstring name = argv[++i];
            if (name == L"rgb") settings.connection = crt::Connection::Rgb;
            else if (name == L"svideo") settings.connection = crt::Connection::SVideo;
            else if (name == L"composite") settings.connection = crt::Connection::Composite;
            else if (name == L"rf") settings.connection = crt::Connection::Rf;
            else return 2;
        }
        else if (option == L"--lines" && i + 1 < argc) lines = _wtoi(argv[++i]);
        else if (option == L"--standard" && i + 1 < argc) {
            const std::wstring name = argv[++i];
            if (name == L"pal") settings.standard = crt::Standard::Pal;
            else if (name == L"ntsc") settings.standard = crt::Standard::Ntsc;
            else if (name == L"c64") settings.standard = crt::Standard::C64Pal;
            else return 2;
        }
        else if (option == L"--field" && i + 1 < argc) field = _wtoi(argv[++i]);
        else if (option == L"--condition" && i + 1 < argc) {
            const std::wstring name = argv[++i];
            if (name == L"faultless") settings.condition = crt::Condition::Ideal;
            else if (name == L"typical") settings.condition = crt::Condition::Typical;
            else if (name == L"worn") settings.condition = crt::Condition::Worn;
            else return 2;
        }
        else if (option == L"--bleed" && i + 1 < argc) settings.bleed = std::clamp(_wtoi(argv[++i]), 0, 2);
        else if (option == L"--overscan") settings.overscan = true;
        else if (option == L"--trails") settings.trails = true;
        else if (option == L"--rolling") settings.rollingScan = true;
        else if (option == L"--power-on" && i + 1 < argc) power = crt::poweringOn(_wtof(argv[++i]));
        else if (option == L"--power-off" && i + 1 < argc) power = crt::poweringOff(_wtof(argv[++i]));
        else if (option == L"--after" && i + 1 < argc) previous = argv[++i];
        else if (option == L"--flat") settings.curved = false;
        else if (option == L"--no-halation") settings.halation = false;
        else if (option == L"--room" && i + 1 < argc) settings.room = _wtoi(argv[++i]);
        else if (option == L"--signal" && i + 1 < argc) across = _wtoi(argv[++i]);
        else return 2;
    }
    const bool ntsc = settings.standard == crt::Standard::Ntsc;
    settings.signalHeight = lines ? lines : ntsc ? 240 : 288;
    settings.signalWidth = across ? across : settings.standard == crt::Standard::C64Pal ? 410 : settings.signalWidth;
    const int width = _wtoi(argv[4]), height = _wtoi(argv[5]);
    if (width < 16 || height < 16 || width > 8192 || height > 8192
        || settings.signalWidth < 64 || settings.signalWidth > 1280
        || (settings.signalHeight != 240 && (ntsc || settings.signalHeight != 288)))
        return 2;

    const Image input = loadImage(argv[2]);
    Renderer renderer;
    renderer.initDevice();
    renderer.setSourcePixels(input.bgra, input.width, input.height);

    View view;
    view.cropSize[0] = float(input.width);
    view.cropSize[1] = float(input.height);
    view.field = field;
    view.power = power;
    view.time = double(field) / crt::signalFor(settings.standard).fieldsPerSecond;
    double gpuMs = 0;
    // --after: one field of another picture first, then this one a field later.
    if (!previous.empty()) {
        const Image before = loadImage(previous);
        renderer.setSourcePixels(before.bgra, before.width, before.height);
        View earlier = view;
        earlier.cropSize[0] = float(before.width);
        earlier.cropSize[1] = float(before.height);
        renderer.drawImage(UINT(width), UINT(height), earlier, crt::Tube{}, settings, gpuMs, true);
        renderer.setSourcePixels(input.bgra, input.width, input.height);
        view.seconds = 1.0 / crt::signalFor(settings.standard).fieldsPerSecond;
    }
    Image output{UINT(width), UINT(height), {}};
    output.bgra = renderer.drawImage(output.width, output.height, view, crt::Tube{}, settings, gpuMs,
        !previous.empty());
    saveImage(argv[3], output);

    FILE* report = nullptr;
    if (_wfopen_s(&report, (std::wstring(argv[3]) + L".txt").c_str(), L"w") == 0 && report) {
        fprintf(report, "gpu_ms_per_frame=%.3f\n", gpuMs);
        fprintf(report, "halation_fraction=%.4f\n", renderer.halationTotal());
        fprintf(report, "halation_beyond_kernel=%.4f\n", renderer.halationTruncated());
        fclose(report);
    }
    return 0;
}

// Puts up a small window for a moment and asks what Shift-snapping would find on it.
int snapTest(HINSTANCE instance, const std::wstring& reportPath)
{
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = instance;
    wc.lpszClassName = L"snap-test-target";
    RegisterClassExW(&wc);
    HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"snap test",
        WS_OVERLAPPEDWINDOW, 200, 200, 700, 500, nullptr, nullptr, instance, nullptr);
    if (!window)
        return 2;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    MSG msg;
    for (const ULONGLONG end = GetTickCount64() + 600; GetTickCount64() < end;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        Sleep(10);
    }

    RECT client;
    GetClientRect(window, &client);
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
    const POINT inside{(client.left + client.right) / 2, (client.top + client.bottom) / 2};
    const POINT title{inside.x, client.top - 10};
    const auto content = snapTargetAt(inside);
    const auto whole = snapTargetAt(title);
    DestroyWindow(window);

    const bool contentOk = content && EqualRect(&*content, &client);
    const bool wholeOk = whole && whole->top < client.top && whole->left <= client.left
        && whole->right >= client.right && whole->bottom >= client.bottom;
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
        return 2;
    fprintf(report, "inside_gives_content=%d\n", contentOk ? 1 : 0);
    fprintf(report, "title_bar_gives_window=%d\n", wholeOk ? 1 : 0);
    fprintf(report, "result=%s\n", contentOk && wholeOk ? "PASS" : "FAIL");
    fclose(report);
    return contentOk && wholeOk ? 0 : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 6 && std::wstring(argv[1]) == L"--render") {
        try {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
            return renderStill(argc, argv);
        } catch (const winrt::hresult_error& error) {
            return int(error.code().value);
        }
    }
    // What Shift-snapping would take at a screen point: crt-me --pick x y report.txt
    if (argc == 5 && std::wstring(argv[1]) == L"--pick") {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        const POINT point{_wtoi(argv[2]), _wtoi(argv[3])};
        std::optional<RECT> found;
        // Browsers only build their accessibility tree once asked, so ask more than once.
        for (int i = 0; i < 4; ++i, Sleep(700))
            found = snapTargetAt(point);
        FILE* report = nullptr;
        if (!found || _wfopen_s(&report, argv[4], L"w") != 0 || !report)
            return 1;
        fprintf(report, "%ld %ld %ld %ld\n", found->left, found->top, found->right - found->left, found->bottom - found->top);
        fclose(report);
        return 0;
    }
    // What enlarged-pixel detection finds in a picture: crt-me --grid in.png report.txt
    if (argc == 4 && std::wstring(argv[1]) == L"--grid") {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        const Image image = loadImage(argv[2]);
        const auto grid = crt::findPixelGrid(image.bgra.data(), int(image.width), int(image.height),
            int(image.width) * 4);
        FILE* report = nullptr;
        if (_wfopen_s(&report, argv[3], L"w") != 0 || !report)
            return 2;
        fprintf(report, "%d %d %d\n", grid.scale, grid.offsetX, grid.offsetY);
        fclose(report);
        return 0;
    }
    if (argc == 3 && std::wstring(argv[1]) == L"--snaptest")
        return snapTest(instance, argv[2]);
    const std::wstring reportPath =
        (argc == 3 && std::wstring(argv[1]) == L"--selftest") ? argv[2] : L"";
    const std::wstring perfPath = (argc == 3 && std::wstring(argv[1]) == L"--perftest") ? argv[2] : L"";
    LocalFree(argv);
    const bool testing = !reportPath.empty();

    HANDLE single = CreateMutexW(nullptr, FALSE, L"crt-me.single-instance");
    // The timing test may run beside a copy in use.
    if (GetLastError() == ERROR_ALREADY_EXISTS && perfPath.empty())
        return 3;

    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        app.frameEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = wndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
        wc.lpszClassName = L"crt-me.overlay";
        wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);

        // Start centred on the primary monitor: 4:3, 60% of its height.
        const int screenW = GetSystemMetrics(SM_CXSCREEN), screenH = GetSystemMetrics(SM_CYSCREEN);
        const int height = screenH * 3 / 5, width = height * 4 / 3;

        app.hwnd = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT,
            wc.lpszClassName, L"crt-me", WS_POPUP,
            (screenW - width) / 2, (screenH - height) / 2, width, height,
            nullptr, nullptr, instance, nullptr);
        winrt::check_bool(app.hwnd != nullptr);
        winrt::check_bool(SetLayeredWindowAttributes(app.hwnd, 0, 255, LWA_ALPHA));
        // Without this the overlay would capture itself.
        winrt::check_bool(SetWindowDisplayAffinity(app.hwnd, WDA_EXCLUDEFROMCAPTURE));

        app.renderer.initDevice();
        app.renderer.attachWindow(app.hwnd);
        app.source.create(instance, app.hwnd);
        app.ready = true;
        app.switchedAt = seconds(); // the set warms up as the program starts
        followMonitor();
        ShowWindow(app.hwnd, SW_SHOWNA);

        app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        trayIcon(NIM_ADD);
        RegisterHotKey(app.hwnd, kHotkeyEdit, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'C');
        RegisterHotKey(app.hwnd, kHotkeyShot, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'S');
        app.introUntil = GetTickCount64() + kIntroMs;
        SetTimer(app.hwnd, kHoverTimer, 30, nullptr);

        int code = 0;
        if (!perfPath.empty()) {
            code = perfTest(perfPath);
            DestroyWindow(app.hwnd);
        } else if (testing) {
            code = selfTest(reportPath);
            DestroyWindow(app.hwnd);
        } else {
            run(INFINITE);
        }
        app.ready = false;
        app.capture.stop();
        CloseHandle(single);
        return code;
    } catch (const winrt::hresult_error& error) {
        const std::wstring text = L"crt-me failed: " + std::wstring(error.message());
        if (testing) {
            FILE* report = nullptr;
            if (_wfopen_s(&report, reportPath.c_str(), L"w") == 0 && report) {
                fwprintf(report, L"%ls (0x%08x)\n", text.c_str(), unsigned(error.code().value));
                fclose(report);
            }
        } else {
            MessageBoxW(nullptr, text.c_str(), L"crt-me", MB_ICONERROR);
        }
        return 1;
    }
}
