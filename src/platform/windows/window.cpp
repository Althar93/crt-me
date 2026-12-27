// How the output sits on the desktop: focus and selection, lock, full screen and dimming.
#include "platform/windows/app.h"

namespace crt::overlay
{

// Whether a window is a program the keyboard should go back to. The taskbar, the tray and the
// desktop take the focus on the way to us, and must not be mistaken for one.
bool isApplication(HWND window)
{
    wchar_t name[64]{};
    if (!window || !GetClassNameW(window, name, 64))
    {
        return false;
    }
    for (const wchar_t* other : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"NotifyIconOverflowWindow", L"TopLevelWindowForOverflowXamlIsland",
                                 L"XamlExplorerHostIslandWindow", L"ForegroundStaging", L"Windows.UI.Core.CoreWindow", L"Progman", L"WorkerW", L"#32768",
                                 L"crt-me.overlay", L"crt-me.source", L"crt-me.dim", L"crt-me.shadow"})
    {
        if (!wcscmp(name, other))
        {
            return false;
        }
    }
    return true;
}

// The application the green frame was snapped to, if it is there to be given the keyboard.
HWND snappedApplication()
{
    const HWND window = app.separateFrames ? app.source.attached() : nullptr;
    return isApplication(window) && IsWindowVisible(window) && !IsIconic(window) ? window : nullptr;
}

// Gives the keyboard, if it has come to us, to the program the picture is taken from, or failing
// that to the one that had it.
void returnFocus()
{
    if (GetForegroundWindow() != app.hwnd)
    {
        return;
    }
    const HWND window = snappedApplication() ? snappedApplication() : app.lastOther;
    if (IsWindow(window))
    {
        SetForegroundWindow(window);
    }
}

void setEditMode(bool edit)
{
    if (edit && app.locked)
    {
        setLocked(false);
    }
    app.editMode = edit;
    app.interactive = false;
    setClickThrough(!edit && !app.separateFrames);
    if (edit)
    {
        ShowWindow(app.hwnd, app.separateFrames ? SW_SHOWNA : SW_SHOW);
        if (!app.separateFrames)
        {
            SetForegroundWindow(app.hwnd);
        }
    }
    else
    {
        returnFocus();
    }
    redraw();
}

// With separate frames the output is an ordinary window: it can be selected, covered and
// brought back from the taskbar. Otherwise it floats over everything and lets clicks through.
void setOutputWindowed(bool windowed)
{
    const bool visible = IsWindowVisible(app.hwnd) != FALSE;
    ShowWindow(app.hwnd, SW_HIDE); // the taskbar only notices a style change on showing
    LONG_PTR style = GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE);
    // The window has a hidden owner, so only this gives it a taskbar button.
    style = windowed ? style | WS_EX_APPWINDOW : style & ~LONG_PTR(WS_EX_APPWINDOW);
    style = windowed ? style | WS_EX_NOACTIVATE : style & ~LONG_PTR(WS_EX_NOACTIVATE);
    SetWindowLongPtrW(app.hwnd, GWL_EXSTYLE, style);
    app.interactive = false;
    setClickThrough(!windowed && !app.editMode);
    SetWindowPos(app.hwnd, windowed ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (visible)
    {
        ShowWindow(app.hwnd, SW_SHOWNA);
    }
}

bool isDesktop(HWND window)
{
    wchar_t className[32]{};
    GetClassNameW(window, className, 32);
    return window == GetShellWindow() || !wcscmp(className, L"WorkerW");
}

void selectOutput()
{
    app.selected = true;
    app.insideClickAt = GetTickCount64();
    app.selectedOver = GetForegroundWindow();
}

// Decides, from what the user does elsewhere, whether a separate output is still selected. The
// window never has the keyboard, so Esc and clicks are watched rather than received.
void updateSelection()
{
    HWND front = GetForegroundWindow();
    if (front == app.hwnd && app.separateFrames && !app.menuOpen)
    {
        // Chosen on the taskbar: select it, and hand the keyboard back.
        returnFocus();
        front = GetForegroundWindow();
        selectOutput();
        app.selectedOver = front;
    }
    else if (isApplication(front))
    {
        app.lastOther = front;
    }

    const bool down = GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0;
    const bool clicked = down && !app.buttonWasDown;
    app.buttonWasDown = down;
    if (!app.separateFrames || !IsWindowVisible(app.hwnd) || IsIconic(app.hwnd))
    {
        app.selected = false;
        return;
    }
    if (app.locked)
    {
        app.selected = false;
        return;
    }
    if (app.ignorePointer)
    {
        return; // the unit test selects for itself, whatever else is going on
    }
    if (GetAsyncKeyState(VK_ESCAPE) < 0)
    {
        app.selected = false; // the running program gets the Esc as well
        return;
    }
    if (clicked)
    {
        POINT cursor{};
        GetCursorPos(&cursor);
        RECT output, source;
        GetWindowRect(app.hwnd, &output);
        GetWindowRect(app.source.hwnd(), &source);
        // Using the picture, or what it shows, keeps the selection; a click elsewhere ends it.
        if (PtInRect(&output, cursor) || PtInRect(&source, cursor))
        {
            app.insideClickAt = GetTickCount64();
        }
        else
        {
            app.selected = false;
        }
    }
    // Switching program by keyboard ends it too.
    if (app.selected && GetTickCount64() - app.insideClickAt < 500)
    {
        app.selectedOver = front;
    }
    else if (app.selected && front != app.selectedOver)
    {
        app.selected = false;
    }
}

// A separate output is an ordinary window, which clicking does not bring forward, as it never
// takes the keyboard. So while it is selected (or dimming around it) it is held over the others,
// and let go behind whichever window has been chosen instead.
void updateRaise()
{
    // Alone or locked, it is kept on top elsewhere.
    if (!app.separateFrames || app.locked)
    {
        app.raised = false;
        return;
    }
    const bool up = (app.selected || app.dimmed) && IsWindowVisible(app.hwnd) && !IsIconic(app.hwnd);
    if (up == app.raised)
    {
        return;
    }
    app.raised = up;
    constexpr UINT still = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    if (up)
    {
        SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, still);
        SetWindowPos(app.source.hwnd(), HWND_TOPMOST, 0, 0, 0, 0, still);
        return;
    }
    const HWND front = GetForegroundWindow();
    SetWindowPos(app.hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, still);
    // But never behind the desktop, which would hide the output altogether.
    if (front && front != app.hwnd && !isDesktop(front) && !(GetWindowLongPtrW(front, GWL_EXSTYLE) & WS_EX_TOPMOST))
    {
        SetWindowPos(app.hwnd, front, 0, 0, 0, 0, still);
    }
}

// Darkens the rest of the screen around a full-screen output: partly while a separate one is
// selected, blacked out once it is just being watched. Only in full screen, and only on its monitor.
void updateDim()
{
    // Locked in full screen it stays black, though the pointer is in use: it is being played.
    const bool lockedFull = app.locked && !freeShape() && IsWindowVisible(app.hwnd) && isFullScreen();
    const bool full = app.dim && (watchingFullScreen() || lockedFull) && app.fullDimPercent > 0;
    const bool minimised = IsIconic(app.hwnd) != FALSE;
    const bool wanted = !minimised && (full || (app.dim && app.selected && app.separateFrames && IsWindowVisible(app.hwnd) && isFullScreen()));
    const float target = !wanted ? 0.0f : float(full ? app.fullDimPercent : app.dimPercent);
    // Into black over a second or so, back quickly. A separate output drops behind other windows
    // when it is let go, so there the dimming goes at once rather than fade over it.
    // Percent per tick of the hover timer: eased all the way into black when just being watched.
    const float rise = !full ? 37.5f : app.dimNow < app.dimPercent ? 5.0f : 1.0f;
    float next = target > app.dimNow ? std::min(target, app.dimNow + rise) : std::max(target, app.dimNow - 37.5f);
    if (!wanted && (app.separateFrames || minimised))
    {
        next = 0;
    }
    const bool changed = next != app.dimNow;
    app.dimNow = next;
    if (changed)
    {
        applyDim();
    }
    // The monitor the output is on, which it can be sent from while full (Win+Shift+arrow).
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    const RECT over = info.rcMonitor;
    if (wanted == app.dimmed && (!wanted || EqualRect(&over, &app.dimOver)))
    {
        if (!wanted && changed && next <= 0)
        {
            ShowWindow(app.dim, SW_HIDE);
        }
        return;
    }
    app.dimmed = wanted;
    constexpr UINT still = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    if (wanted)
    {
        // Over everything, the taskbar too; the green frame stays on top to be used.
        SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, still);
        SetWindowPos(app.source.hwnd(), HWND_TOPMOST, 0, 0, 0, 0, still);
        app.dimOver = over;
        SetWindowPos(app.dim, app.hwnd, over.left, over.top, over.right - over.left, over.bottom - over.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    else
    {
        if (app.dimNow <= 0)
        {
            ShowWindow(app.dim, SW_HIDE);
        }
    }
}

// Filling its screen in one direction or the other, as a double-click leaves it.
bool fillsScreen()
{
    RECT r;
    GetWindowRect(app.hwnd, &r);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    return r.right - r.left >= info.rcMonitor.right - info.rcMonitor.left - 1 || r.bottom - r.top >= info.rcMonitor.bottom - info.rcMonitor.top - 1;
}

// Full screen with nothing but the picture to look at: the surround may go black. A separate
// output has to be selected, or another program may be in use beside it.
bool watchingFullScreen()
{
    // Filtering the whole screen, the desktop beneath is still in use: nothing may catch its clicks.
    return !app.locked && !freeShape() && pointerStill() && app.outputFrame <= 0.0f && (app.selected || !app.separateFrames) && IsWindowVisible(app.hwnd) &&
           !IsIconic(app.hwnd) && isFullScreen();
}

LRESULT CALLBACK dimProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    // It is only ever hit while the pointer is resting, or in the moment it starts to move again.
    if (message == WM_SETCURSOR)
    {
        noteCursor();
        SetCursor(cursorIdle() ? nullptr : LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
    }
    if (message == WM_MOUSEACTIVATE)
    {
        return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void updateShadow()
{
    app.shadow.follow(app.hwnd, app.tube, app.settings.curved, app.settings.softEdge && app.settings.enabled);
}

// Closes the program, letting the set switch off first where that can be seen. Asking again
// while it does closes at once.
void beginExit()
{
    if (app.exiting || !app.ready || !app.powered || !app.settings.enabled || !IsWindowVisible(app.hwnd))
    {
        DestroyWindow(app.hwnd);
        return;
    }
    app.exiting = true;
    // Only the set is left on screen while it goes.
    app.aboutSince = 0;
    app.selected = false;
    updateDim();
    app.source.show(false);
    app.highlight = false;
    app.outputFrame = app.outline = 0;
    app.powered = false;
    app.switchedAt = seconds();
    redraw();
    SetTimer(app.hwnd, kExitTimer, app.realShutDown ? UINT(crt::kPowerOffSeconds * 1000) + 100 : 1, nullptr);
}

void createDim(HINSTANCE instance)
{
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = dimProc;
    wc.hInstance = instance;
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = L"crt-me.dim";
    RegisterClassExW(&wc);
    app.dim = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0,
                              0, nullptr, nullptr, instance, nullptr);
    // Black at 75%. It must not be captured, or the picture would be darkened with the screen.
    if (app.dim && !(SetLayeredWindowAttributes(app.dim, 0, 191, LWA_ALPHA) && SetWindowDisplayAffinity(app.dim, WDA_EXCLUDEFROMCAPTURE)))
    {
        DestroyWindow(app.dim);
        app.dim = nullptr;
    }
}

void setSeparateFrames(bool separate)
{
    const bool changed = separate != app.separateFrames;
    app.separateFrames = separate;
    if (changed)
    {
        app.source.attach(nullptr);
    }
    if (changed)
    {
        setOutputWindowed(separate);
    }
    if (separate)
    {
        RECT output;
        GetWindowRect(app.hwnd, &output);
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
        app.source.setSignal(app.settings.signalWidth, app.settings.pictureLines());
        // Beside the output if there is room, otherwise in the monitor's top-left corner.
        const int width = app.settings.signalWidth * 2, margin = scaled(32);
        const bool beside = output.left - info.rcWork.left >= width + 2 * margin;
        app.source.place(beside ? output.left - width - margin : info.rcWork.left + margin, beside ? output.top : info.rcWork.top + margin, 2);
        app.frameWanted = GetTickCount64(); // show where the output is
    }
    app.source.show(separate && IsWindowVisible(app.hwnd));
    updateDim();
    followMonitor();
    redraw();
}

// Locked, CRT-me only shows the picture: the mouse passes straight through, with no frames,
// buttons or hidden pointer, so a game played with it is left alone. A separate output stays on
// top meanwhile.
void setLocked(bool locked)
{
    if (locked == app.locked)
    {
        return;
    }
    if (locked)
    {
        setEditMode(false);
        if (app.aboutSince)
        {
            showAbout(false);
        }
    }
    // Unlocked in full screen, a separate output is taken up again, so that it stays as it was.
    const bool stayFull = !locked && app.separateFrames && !freeShape() && IsWindowVisible(app.hwnd) && isFullScreen();
    app.locked = locked;
    app.pressed = kNoButton;
    ReleaseCapture();
    app.selected = app.highlight = app.interactive = false;
    app.zone = 0;
    app.outputFrame = app.outline = 0;
    app.introUntil = 0;
    setClickThrough(locked || !app.separateFrames);
    if (app.separateFrames)
    {
        SetWindowPos(app.hwnd, locked ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    app.source.show(!locked && app.separateFrames && IsWindowVisible(app.hwnd));
    if (stayFull)
    {
        selectOutput();
    }
    updateDim();
    showCaption(locked ? L"Locked: " + app.lockHotkey + L" to unlock" : L"Unlocked");
    redraw();
}

// The settings file's shortcuts are in Windows' numbers, so they go to it as they are.
static_assert(kModAlt == MOD_ALT && kModControl == MOD_CONTROL && kModShift == MOD_SHIFT && kModWin == MOD_WIN && kKeyF1 == VK_F1);

// Claims the hotkeys in the settings, saying so if another program has one already. The lock's
// goes first, so that it wins if both are set to the same.
void registerHotkeys()
{
    auto claim = [](int id, const std::wstring& hotkey, const wchar_t* setting, const wchar_t* instead)
    {
        UnregisterHotKey(app.hwnd, id);
        unsigned modifiers = 0, key = 0;
        if (parseHotkey(hotkey, modifiers, key) && !RegisterHotKey(app.hwnd, id, modifiers | MOD_NOREPEAT, key))
        {
            notify(hotkey + L" is in use. Set " + setting + L" in the settings file to another; " + instead);
        }
    };
    UnregisterHotKey(app.hwnd, kHotkeyShot); // so that the lock can take its old key
    claim(kHotkeyLock, app.lockHotkey, L"lockHotkey", L"the tray menu locks and unlocks too.");
    claim(kHotkeyShot, app.screenshotHotkey, L"screenshotHotkey", L"the camera button saves too.");
}

void applyDim()
{
    if (app.dim)
    {
        SetLayeredWindowAttributes(app.dim, 0, BYTE(std::lround(app.dimNow * 2.55f)), LWA_ALPHA);
    }
}

void keepAspect(WPARAM edge, RECT& r)
{
    const int width = r.right - r.left, height = r.bottom - r.top;
    if (edge == WMSZ_TOP || edge == WMSZ_BOTTOM)
    {
        r.right = r.left + int(std::lround(height * pictureAspect()));
        return;
    }
    const int wanted = int(std::lround(width / pictureAspect()));
    if (edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
    {
        r.top = r.bottom - wanted;
    }
    else
    {
        r.bottom = r.top + wanted;
    }
}

// Where the output goes to fill the screen it is on, from where it is now.
RECT fullScreenRect(const RECT& now)
{
    if (RECT centred{}; trueSizeFullRect(centred))
    {
        return centred;
    }
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    const RECT screen = info.rcMonitor;
    const int screenW = screen.right - screen.left, screenH = screen.bottom - screen.top;
    const int width = now.right - now.left, height = now.bottom - now.top;
    const double scale = std::min(double(screenW) / width, double(screenH) / height);
    // A matching set with no source of its own takes the whole monitor: a filter over all of it.
    const int fullW = freeShape() ? screenW : int(std::lround(width * scale));
    const int fullH = freeShape() ? screenH : int(std::lround(height * scale));
    const int left = screen.left + (screenW - fullW) / 2, top = screen.top + (screenH - fullH) / 2;
    return {left, top, left + fullW, top + fullH};
}

// Within a pixel of it already. At true size a window in the middle of the screen is not thereby
// full screen, so there it is what was asked for that counts.
bool isFullScreen()
{
    if (RECT centred{}; trueSizeFullRect(centred))
    {
        return app.trueFull;
    }
    RECT now;
    GetWindowRect(app.hwnd, &now);
    const RECT full = fullScreenRect(now);
    return std::abs(now.left - full.left) <= 1 && std::abs(now.top - full.top) <= 1 && std::abs(now.right - full.right) <= 1 &&
           std::abs(now.bottom - full.bottom) <= 1;
}

// Grows the output to fill its monitor in the same shape, as far as the shorter side allows,
// and puts it back the next time.
void toggleFullscreen()
{
    RECT now;
    GetWindowRect(app.hwnd, &now);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    const RECT screen = info.rcMonitor;
    const int screenW = screen.right - screen.left, screenH = screen.bottom - screen.top;
    const int width = now.right - now.left, height = now.bottom - now.top;
    RECT to = fullScreenRect(now);
    const bool wasFull = isFullScreen();
    app.trueFull = app.trueSize && !wasFull;
    if (wasFull)
    { // go back
        to = app.beforeFull;
        if (IsRectEmpty(&to))
        { // it was already full when the program started
            const int h = screenH * 3 / 5, w = h * width / height;
            to = {screen.left + (screenW - w) / 2, screen.top + (screenH - h) / 2, 0, 0};
            to.right = to.left + w;
            to.bottom = to.top + h;
        }
    }
    else
    {
        app.beforeFull = now;
    }
    SetWindowPos(app.hwnd, nullptr, to.left, to.top, to.right - to.left, to.bottom - to.top, SWP_NOZORDER | SWP_NOACTIVATE);
    app.buttonWasDown = true; // the press that did this is not also a click outside
    jolt(1);
    redraw();
}

} // namespace crt::overlay
