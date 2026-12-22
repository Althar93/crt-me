#include <bit>
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <magnification.h>
#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winrt/base.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <thread>
#include <utility>

#include "core/signal.h"
#include "gpu/d3d11/renderer.h"
#include "platform/windows/about.h"
#include "platform/windows/profile.h"
#include "platform/windows/shadow.h"
#include "platform/windows/capture.h"
#include "platform/windows/image_io.h"
#include "platform/windows/source_frame.h"
#include "platform/windows/user_settings.h"
#include "platform/windows/window_snap.h"

namespace {

constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kModalTimer = 1;
constexpr UINT kHoverTimer = 2;
constexpr UINT kExitTimer = 3; // closes the program once the set has switched off
constexpr int kHotkeyEdit = 1;
constexpr int kHotkeyLock = 2;
constexpr UINT kOutputSnapped = WM_APP + 5;

// Parts of the window that can be grabbed.
// Narrow enough and the two ends of the row of buttons would meet.
constexpr int kSmallestWidth = 360;
enum Button { kNoButton, kPowerButton, kHelpButton, kSourceButton, kShotButton, kUnitButton, kInputButton, kSignalButton, kFolderButton, kFullButton }; // along the output's top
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
    kMenuPal, kMenuNtsc, kMenuC64, kMenuNative,
    kMenuIdeal, kMenuTypical, kMenuWorn, kMenuOverscan, kMenuTrails, kMenuPower, kMenuDegauss,
    kMenuMatchPixels, kMenuShot, kMenuShotFolder, kMenuShotPng, kMenuShotJpg,
    kMenuBleedOff, kMenuBleedTypical, kMenuBleedHeavy, kMenuRollingScan,
    kMenuUnitBuiltIn, kMenuUnitFolder, kMenuExactMask, kMenuSoftEdge, kMenuAbout, kMenuReadout, kMenuWarmUp, kMenuShutDown,
    kMenuReset, kMenuLock, kMenuRepair, kMenuSaturation, kMenuScatter, kMenuDoming, kMenuTail, kMenuGrain, kMenuBurnIn,
    kMenuUnitFirst = 1000, // one for each file in the units folder
};

// The times one captured frame passed each stage, in seconds on the performance counter.
struct Sample {
    double captured, arrived, drawStart, drawEnd, shown;
    UINT present;
};

struct App {
    Shadow shadow;
    HWND dim = nullptr;         // darkens everything behind a selected output (separate frames)
    RECT dimOver{};
    bool dimmed = false;
    bool raised = false;              // a selected separate output, held over other windows
    float outputFrame = 1;       // opacity of the yellow frame
    // The output is "selected" for the eye only: the keyboard stays with whatever had it.
    bool selected = false;
    bool menuOpen = false;       // the tray menu takes the focus for a moment
    bool buttonWasDown = false;
    ULONGLONG insideClickAt = 0; // last click on the output or in the source area
    HWND lastOther = nullptr;    // the last focused application: not us, not the taskbar
    HWND selectedOver = nullptr; // the focused window when the output was selected
    bool remember = false;       // a normal run: keep the settings file up to date
    std::string savedState;      // what that file holds
    ULONGLONG savedWhen = 0;
    bool held = false;           // the separate output is being dragged or resized by us
    int heldZone = 0;
    POINT heldFrom{};
    RECT heldRect{};
    bool measuring = false; // the benchmark is collecting samples
    double arrivedAt = 0, sampledCapture = 0;
    int draws = 0;
    std::vector<Sample> samples;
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
    ULONGLONG aboutSince = 0;         // when the About card went up; 0 while it is down
    crt::ShakeMeter shake;
    int inputBefore = -1;             // in use before a set switched it, to be put back
    int standardBefore = -1;          // likewise
    int standardForced = -1;          // and what the set switched it to
    int tunedTo = -1;                 // input and standard last drawn
    bool readout = false;             // frames a second and latency, on the picture
    std::wstring readoutText, captionText;
    double readoutSince = 0;          // when the figures now being gathered began
    int readoutDraws = 0;
    double retunedAt = -10;           // when they last changed, which brings static
    Button hovered = kNoButton;       // the button the pointer is on, which is named
    bool locked = false;              // the mouse is left to whatever is being used beneath
    std::wstring lockHotkey = L"Ctrl+Alt+L";
    ULONGLONG captionUntil = 0;       // on-screen lettering is up until then; 0 while there is none
    bool aboutButton = false;
    int dimPercent = 75;              // from the settings file, which may be edited while running
    std::filesystem::file_time_type settingsStamp{};
    int fullDimPercent = 100;
    float dimNow = 0;                 // how dark the surround is at this moment, in percent
    bool saveFailed = false;          // so that the failure is only reported once
    Unit unit;                       // the set in use
    std::wstring unitFile;           // its file in the units folder; empty for the built-in set
    std::filesystem::file_time_type unitStamp{}; // when that file was last read
    std::vector<std::wstring> unitList;          // the files offered by the open menu
    double drawnAt = 0;
    bool powered = true;
    double switchedAt = 0;  // when the power last changed
    double warmedFor = 0;   // how long the cathode had been heating when it was switched off
    double degaussedAt = -100;
    double disturbedAt = -100;        // when the picture was last knocked: moved, or full screen
    float disturbance = 0;            // how hard, then, 0 to 1
    POINT movedFrom{};                // where the output was at its last move

    // Signal size taken from enlarged pixels under a snapped frame.
    bool matchPixels = true;
    bool realWarmUp = true;
    bool realShutDown = true;
    bool shotJpeg = false;
    int detectedScale = 0;              // 0 while the signal size is the user's own choice
    int chosenWidth = 0, chosenHeight = 0; // what to go back to

    // Hover controls.
    bool interactive = false; // temporarily not click-through
    bool sizing = false;      // inside the Windows move / size loop
    bool highlight = false;
    int zone = 0;
    ULONGLONG introUntil = 0;
    Button pressed = kNoButton; // the corner button held down
    bool ignorePointer = false; // for the unit test: the frame must not depend on the mouse
    bool exiting = false;       // switching off before closing
    bool sourceDragged = false; // the source button was taken off the output
    bool helpWasUp = false;     // whether the card was up when help was pressed
    RECT beforeFull{};          // where the output was before a double-click filled the screen
    ULONGLONG pressedAt = 0;    // the last press on a separate output, to tell a double one
    POINT pressedWhere{};
    POINT cursorAt{};           // where the pointer last was, and when it got there
    bool pointerHidden = false;       // the system pointer, put away while locked
    ULONGLONG cursorMoved = 0;
    ULONGLONG frameWanted = 0;  // when the yellow frame was last asked for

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

constexpr double kJoltSeconds = 0.8;

crt::PowerState powerState(double now)
{
    const double since = now - app.switchedAt;
    crt::PowerState state = app.powered ? crt::poweringOn(since)
        // Without the shut-down the set is simply already off.
        : crt::poweringOff(app.realShutDown ? since : std::max(since, crt::kPowerOffSeconds + 0.01));
    const double ringing = now - app.degaussedAt;
    if (app.powered && ringing < 2.0)
        state.degauss = std::max(state.degauss, float(std::exp(-ringing / 0.4)));
    // Knocked about, by being dragged or going to or from full screen, the scan is thrown off and
    // settles again, rippling, much as at warm-up (emulated: a real set knows nothing of its window).
    const double jolted = now - app.disturbedAt;
    if (app.powered && jolted < kJoltSeconds) {
        const float fading = app.disturbance * float(std::exp(-jolted / 0.18));
        // By the clock, so that it goes on swinging while the knocks keep coming.
        const float swing = fading * float(std::cos(now * 30.0));
        state.height *= 1.0f - 0.12f * swing;
        state.width *= 1.0f + 0.05f * swing;
        state.brightness *= 1.0f - 0.35f * fading;
        state.degauss = std::max(state.degauss, 0.8f * fading);
    }
    return state;
}

constexpr double kSnowSeconds = 0.35; // of static when the input or signal is changed

// Dots, noise, hum, the supply and switching all change while the screen is still.
bool animating()
{
    if (!app.ready || !app.settings.enabled || !IsWindowVisible(app.hwnd))
        return false;
    const double now = seconds();
    if (now - app.retunedAt < kSnowSeconds + 0.1)
        return true;
    if (now - app.switchedAt < (app.powered ? crt::kPowerOnSeconds : crt::kPowerOffSeconds) + 0.2)
        return true;
    if (!app.powered)
        return false;
    if (now - app.disturbedAt < kJoltSeconds + 0.1)
        return true;
    return app.settings.connection == crt::Connection::Composite
        || app.settings.connection == crt::Connection::Rf
        || app.settings.condition != crt::Condition::Ideal || app.settings.trails || app.settings.wearPercent
        || app.settings.faintTail || app.settings.doming || app.settings.burnIn
        || app.settings.rollingScan
        || now - app.degaussedAt < 2.2;
}

// Where the set keeps the source's shape, black goes at its sides or above and below. Left to
// itself a 4:3 set takes whatever it is given and a widescreen one keeps the shape.
void keepProportions(View& view, double sourceShape, const crt::Tube& tube)
{
    const double screen = double(tube.widthMm) / tube.heightMm;
    view.kept[0] = view.kept[1] = 1;
    const bool keep = tube.fit == crt::Fit::Keep
        || (tube.fit == crt::Fit::Auto && std::abs(screen - 4.0 / 3.0) >= 0.02);
    if (!keep || std::abs(sourceShape - screen) < 0.01)
        return;
    const int axis = sourceShape < screen ? 0 : 1;
    view.kept[axis] = float(axis == 0 ? sourceShape / screen : screen / sourceShape);
    const float grown = view.cropSize[axis] / view.kept[axis];
    view.cropOrigin[axis] -= (grown - view.cropSize[axis]) / 2;
    view.cropSize[axis] = grown;
}

// The Native signal has the source's resolution: a pixel for each of the source's and a line for
// each of its lines (of the original ones, where it was found enlarged), up to a limit. The beam
// is scaled with it, so that spot and scanline keep their proportions.
struct Signalled {
    crt::Settings settings;
    crt::Tube tube;
};
Signalled signalled(const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    Signalled s{settings, tube};
    if (settings.standard != crt::Standard::Native || view.card || view.cropSize[0] < 1 || view.cropSize[1] < 1)
        return s;
    constexpr float kMostAcross = 1920, kMostDown = 1200; // beyond this the cost is not worth it
    const float enlarged = float(std::max(app.detectedScale, 1));
    const float shrink = std::min({1.0f / enlarged, kMostAcross / view.cropSize[0], kMostDown / view.cropSize[1]});
    s.settings.signalWidth = std::max(int(std::lround(view.cropSize[0] * shrink)), 64);
    s.settings.signalHeight = std::max(int(std::lround(view.cropSize[1] * shrink)), 16);
    // Held as shares of a 320-wide, 240-line picture; make them the same in the new pixels and lines.
    const float across = 320.0f / s.settings.signalWidth, down = 240.0f / s.settings.signalHeight;
    s.tube.spotHorizontal *= across;
    s.tube.videoAmp *= across;
    s.tube.spotDark *= down;
    s.tube.spotBright *= down;
    return s;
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
    if (view.cropSize[1] > 0)
        keepProportions(view, view.cropSize[0] / view.cropSize[1], app.tube);
    view.uiScale = float(GetDpiForWindow(app.hwnd)) / 96.0f;
    view.field = currentField();
    view.time = seconds();
    view.power = powerState(view.time);
    return view;
}

// The card is drawn dot for dot at the signal's width where its text fits that way.
int aboutWidth()
{
    return app.settings.signalWidth <= 410 ? std::max(app.settings.signalWidth, 256) : 320;
}

bool isFullScreen();
void nameButton(Renderer& renderer, View& view, Button button, int width, float scale);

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
    view.frameOpacity = app.outputFrame;
    view.buttons = app.outputFrame;
    view.full = isFullScreen();
    {
        RECT r;
        GetWindowRect(app.hwnd, &r);
        nameButton(app.renderer, view, app.hovered, r.right - r.left, view.uiScale);
    }
    view.borderWidth = app.editMode ? 6.0f : 0.0f;
    view.shadow = true;
    view.testPattern = app.testPattern;
    view.showControls = app.highlight && !app.dimmed; // a selected output is just the picture
    if (app.aboutSince) {
        view.card = true;
        view.cropOrigin[0] = view.cropOrigin[1] = 0;
        view.cropSize[0] = float(aboutWidth());
        view.cropSize[1] = float(app.settings.signalHeight);
        crt::Tube drawn = app.tube;
        drawn.fit = crt::Fit::Keep; // the card is drawn for a 4:3 screen, whatever the set
        keepProportions(view, 4.0 / 3.0, drawn);
    }
    view.caption = app.captionUntil != 0 || app.readout;
    const int tuned = int(app.settings.connection) * 8 + int(app.settings.standard);
    if (app.tunedTo >= 0 && tuned != app.tunedTo)
        app.retunedAt = seconds();
    app.tunedTo = tuned;
    // Full at first, the picture coming back through it over the last third.
    const double since = seconds() - app.retunedAt;
    view.snow = float(std::clamp((kSnowSeconds - since) / (kSnowSeconds / 3), 0.0, 1.0));
    view.activeZone = app.zone;
    view.seconds = view.time - app.drawnAt;
    app.drawnAt = view.time;
    app.drawnField = view.field;
    const double drawStart = seconds();
    const Signalled as = signalled(view, app.tube, app.settings);
    app.renderer.draw(view, as.tube, as.settings);
    if (app.measuring || app.readout) {
        ++app.draws;
        ++app.readoutDraws;
        // Only the first draw of each captured frame says how late the screen's content is.
        if (app.capture.frameTime() != app.sampledCapture) {
            app.sampledCapture = app.capture.frameTime();
            app.samples.push_back({app.sampledCapture, app.arrivedAt, drawStart, seconds(), 0,
                app.renderer.lastPresentId()});
        }
    }
}

void followMonitor()
{
    HMONITOR current = MonitorFromWindow(app.separateFrames ? app.source.hwnd() : app.hwnd,
        MONITOR_DEFAULTTONEAREST);
    const bool moved = current != app.monitor;
    app.monitor = current;
    // With nothing on show there is nothing to capture for.
    const bool shown = IsWindowVisible(app.hwnd) && !IsIconic(app.hwnd);
    if (!shown)
        app.capture.stop();
    else if (moved || !app.capture.running())
        app.capture.start(current, app.renderer.device(), app.frameEvent);
}

void pumpCapture()
{
    if (app.ready && app.capture.poll(app.renderer)) {
        ++app.frames;
        app.arrivedAt = seconds();
        redraw(); // at once: waiting for the next field would add up to 20 ms
    }
}

void animate()
{
    // While new pictures are arriving they set the pace; fields fill the gaps.
    const bool arriving = seconds() - app.arrivedAt < 0.022;
    if (app.dirty || (!arriving && animating() && currentField() != app.drawnField))
        redraw();
}

void setClickThrough(bool through)
{
    LONG_PTR style = GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE);
    style = through ? (style | WS_EX_TRANSPARENT) : (style & ~LONG_PTR(WS_EX_TRANSPARENT));
    SetWindowLongPtrW(app.hwnd, GWL_EXSTYLE, style);
}

// A click-through window gets no mouse messages, so the cursor is polled instead.
Button buttonAt(POINT p);

// Names the button under the pointer, but not while one is held.
void updateNaming()
{
    POINT cursor{};
    const bool may = app.ready && !app.locked && !app.pressed && !app.sizing && app.outputFrame > 0.1f
        && !app.ignorePointer && GetCursorPos(&cursor);
    const Button on = may ? buttonAt(cursor) : kNoButton;
    if (on != app.hovered) {
        app.hovered = on;
        redraw();
    }
}

void updateHover()
{
    if (!app.ready || app.sizing || app.locked || !IsWindowVisible(app.hwnd))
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

    if (!app.editMode && !app.separateFrames) {
        // Do not grab a drag that started in the window underneath.
        const bool buttonDown = GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0;
        const bool onButton = app.outputFrame > 0.1f && buttonAt(cursor);
        const bool interactive = app.pressed || ((zone || onButton) && (app.interactive || !buttonDown));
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

// Whether a window is a program the keyboard should go back to. The taskbar, the tray and the
// desktop take the focus on the way to us, and must not be mistaken for one.
bool isApplication(HWND window)
{
    wchar_t name[64]{};
    if (!window || !GetClassNameW(window, name, 64))
        return false;
    for (const wchar_t* other : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"NotifyIconOverflowWindow",
             L"TopLevelWindowForOverflowXamlIsland", L"XamlExplorerHostIslandWindow", L"ForegroundStaging",
             L"Windows.UI.Core.CoreWindow", L"Progman", L"WorkerW", L"#32768", L"crt-me.overlay",
             L"crt-me.source", L"crt-me.dim", L"crt-me.shadow"})
        if (!wcscmp(name, other))
            return false;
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
        return;
    const HWND window = snappedApplication() ? snappedApplication() : app.lastOther;
    if (IsWindow(window))
        SetForegroundWindow(window);
}

void setLocked(bool locked);

void setEditMode(bool edit)
{
    if (edit && app.locked)
        setLocked(false);
    app.editMode = edit;
    app.interactive = false;
    setClickThrough(!edit && !app.separateFrames);
    if (edit) {
        ShowWindow(app.hwnd, app.separateFrames ? SW_SHOWNA : SW_SHOW);
        if (!app.separateFrames)
            SetForegroundWindow(app.hwnd);
    } else {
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
    style = windowed ? (style & ~LONG_PTR(WS_EX_TOOLWINDOW)) | WS_EX_APPWINDOW
                     : (style & ~LONG_PTR(WS_EX_APPWINDOW)) | WS_EX_TOOLWINDOW;
    style = windowed ? style | WS_EX_NOACTIVATE : style & ~LONG_PTR(WS_EX_NOACTIVATE);
    SetWindowLongPtrW(app.hwnd, GWL_EXSTYLE, style);
    app.interactive = false;
    setClickThrough(!windowed && !app.editMode);
    SetWindowPos(app.hwnd, windowed ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (visible)
        ShowWindow(app.hwnd, SW_SHOWNA);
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
    if (front == app.hwnd && app.separateFrames && !app.menuOpen) {
        // Chosen on the taskbar: select it, and hand the keyboard back.
        returnFocus();
        front = GetForegroundWindow();
        selectOutput();
        app.selectedOver = front;
    } else if (isApplication(front)) {
        app.lastOther = front;
    }

    const bool down = GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0;
    const bool clicked = down && !app.buttonWasDown;
    app.buttonWasDown = down;
    if (!app.separateFrames || !IsWindowVisible(app.hwnd) || IsIconic(app.hwnd)) {
        app.selected = false;
        return;
    }
    if (app.locked) {
        app.selected = false;
        return;
    }
    if (app.ignorePointer)
        return; // the unit test selects for itself, whatever else is going on
    if (GetAsyncKeyState(VK_ESCAPE) < 0) {
        app.selected = false; // the running program gets the Esc as well
        return;
    }
    if (clicked) {
        POINT cursor{};
        GetCursorPos(&cursor);
        RECT output, source;
        GetWindowRect(app.hwnd, &output);
        GetWindowRect(app.source.hwnd(), &source);
        // Using the picture, or what it shows, keeps the selection; a click elsewhere ends it.
        if (PtInRect(&output, cursor) || PtInRect(&source, cursor))
            app.insideClickAt = GetTickCount64();
        else
            app.selected = false;
    }
    // Switching program by keyboard ends it too.
    if (app.selected && GetTickCount64() - app.insideClickAt < 500)
        app.selectedOver = front;
    else if (app.selected && front != app.selectedOver)
        app.selected = false;
}

bool watchingFullScreen();
bool fillsScreen();
bool isFullScreen();
bool freeShape();
void applyDim();

// A separate output is an ordinary window, which clicking does not bring forward, as it never
// takes the keyboard. So while it is selected (or dimming around it) it is held over the others,
// and let go behind whichever window has been chosen instead.
void updateRaise()
{
    // Alone or locked, it is kept on top elsewhere.
    if (!app.separateFrames || app.locked) {
        app.raised = false;
        return;
    }
    const bool up = (app.selected || app.dimmed) && IsWindowVisible(app.hwnd) && !IsIconic(app.hwnd);
    if (up == app.raised)
        return;
    app.raised = up;
    constexpr UINT still = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    if (up) {
        SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, still);
        SetWindowPos(app.source.hwnd(), HWND_TOPMOST, 0, 0, 0, 0, still);
        return;
    }
    const HWND front = GetForegroundWindow();
    SetWindowPos(app.hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, still);
    // But never behind the desktop, which would hide the output altogether.
    if (front && front != app.hwnd && !isDesktop(front)
        && !(GetWindowLongPtrW(front, GWL_EXSTYLE) & WS_EX_TOPMOST))
        SetWindowPos(app.hwnd, front, 0, 0, 0, 0, still);
}

// Darkens the rest of the screen around a full-screen output: partly while a separate one is
// selected, blacked out once it is just being watched. Only in full screen, and only on its monitor.
void updateDim()
{
    // Locked in full screen it stays black, though the pointer is in use: it is being played.
    const bool lockedFull = app.locked && !freeShape() && IsWindowVisible(app.hwnd) && isFullScreen();
    const bool full = app.dim && (watchingFullScreen() || lockedFull) && app.fullDimPercent > 0;
    const bool minimised = IsIconic(app.hwnd) != FALSE;
    const bool wanted = !minimised
        && (full || (app.dim && app.selected && app.separateFrames && IsWindowVisible(app.hwnd) && isFullScreen()));
    const float target = !wanted ? 0.0f : float(full ? app.fullDimPercent : app.dimPercent);
    // Into black over a second or so, back quickly. A separate output drops behind other windows
    // when it is let go, so there the dimming goes at once rather than fade over it.
    float next = target > app.dimNow ? std::min(target, app.dimNow + (app.dimNow < app.dimPercent ? 37.5f : 1.5f))
                                     : std::max(target, app.dimNow - 37.5f);
    if (!wanted && (app.separateFrames || minimised))
        next = 0;
    const bool changed = next != app.dimNow;
    app.dimNow = next;
    if (changed)
        applyDim();
    // The monitor the output is on, which it can be sent from while full (Win+Shift+arrow).
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    const RECT over = info.rcMonitor;
    if (wanted == app.dimmed && (!wanted || EqualRect(&over, &app.dimOver))) {
        if (!wanted && changed && next <= 0)
            ShowWindow(app.dim, SW_HIDE);
        return;
    }
    app.dimmed = wanted;
    constexpr UINT still = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    if (wanted) {
        // Over everything, the taskbar too; the green frame stays on top to be used.
        SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, still);
        SetWindowPos(app.source.hwnd(), HWND_TOPMOST, 0, 0, 0, 0, still);
        app.dimOver = over;
        SetWindowPos(app.dim, app.hwnd, over.left, over.top, over.right - over.left, over.bottom - over.top,
            SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        if (app.dimNow <= 0)
            ShowWindow(app.dim, SW_HIDE);
    }
}

// The buttons in the output's top right corner, where tubeMain() draws them.
// Where each button's middle is, across a window so wide. From the right, in groups set apart:
// close, full screen and help; signal, input and source; TV unit. From the left, screenshot and its folder.
int buttonAcross(Button button, int width, float scale)
{
    auto left = [&](int in) { return int(std::lround(in * scale)); };
    auto right = [&](int in) { return width - left(in); };
    switch (button) {
    case kPowerButton: return right(28);
    case kFullButton: return right(62);
    case kHelpButton: return right(96);
    case kSignalButton: return right(176);
    case kInputButton: return right(142);
    case kSourceButton: return right(210);
    case kUnitButton: return right(256);
    case kShotButton: return left(28);
    default: return left(62);
    }
}

Button buttonAt(POINT p)
{
    RECT r;
    GetWindowRect(app.hwnd, &r);
    const float scale = scaled(1000) / 1000.0f;
    for (int i = kPowerButton; i <= kFullButton; ++i)
        if (std::hypot(p.x - (r.left + buttonAcross(Button(i), r.right - r.left, scale)),
                p.y - (r.top + scaled(28))) <= scaled(15))
            return Button(i);
    return kNoButton;
}

// Puts a button's name under it, held within the window.
void nameButton(Renderer& renderer, View& view, Button button, int width, float scale)
{
    constexpr const wchar_t* names[]{L"", L"Close", L"Help", L"Source: drag onto a window", L"Screenshot",
        L"TV unit", L"Input", L"Signal", L"Screenshot folder", L"Full screen"}; // as Button
    if (button == kNoButton)
        return;
    const std::wstring name = button == kFullButton && view.full ? L"Exit full screen" : names[button];
    if (name != renderer.labelName()) // drawn every frame while the pointer is on the button
        renderer.setLabel(name, drawLabel(name), UINT(labelWidth(name)), UINT(kLabelHeight));
    const int dot = std::max(int(std::lround(scale * 1.5f)), 1); // whole pixels to each dot
    const int across = labelWidth(name) * dot, edge = int(std::lround(8 * scale));
    view.label[0] = float(std::clamp(buttonAcross(button, width, scale) - across / 2, edge,
        std::max(width - edge - across, edge)));
    view.label[1] = float(std::lround(48 * scale));
    view.label[2] = float(across);
    view.label[3] = float(kLabelHeight * dot);
}

void noteCursor()
{
    POINT at{};
    if (GetCursorPos(&at) && (at.x != app.cursorAt.x || at.y != app.cursorAt.y)) {
        app.cursorAt = at;
        app.cursorMoved = GetTickCount64();
    }
}

// The yellow frame and its buttons come up when the pointer moves over the output (anywhere, while
// the output is selected) or rests at its edge, then fade away. The green one
// is half see-through, solid with the pointer at it, and gone while the output is selected.
void updateFrames()
{
    noteCursor();
    if (app.locked) {
        if (app.outputFrame != 0) {
            app.outputFrame = 0;
            redraw();
        }
        return;
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    auto atEdge = [&cursor](HWND window) {
        RECT outer;
        GetWindowRect(window, &outer);
        RECT inner = outer;
        const int reach = scaled(kRevealDistance);
        InflateRect(&outer, reach, reach);
        InflateRect(&inner, -reach, -reach);
        return PtInRect(&outer, cursor) && !PtInRect(&inner, cursor);
    };
    const bool aiming = app.pressed == kSourceButton;
    if (app.separateFrames || aiming)
        app.source.setOpacity(aiming ? 255 : app.dimmed ? 0 : atEdge(app.source.hwnd()) ? 255 : 128);
    const ULONGLONG now = GetTickCount64();
    RECT outputRect;
    GetWindowRect(app.hwnd, &outputRect);
    const bool stirred = now - app.cursorMoved < 100 && (app.dimmed || PtInRect(&outputRect, cursor));
    // The buttons lie further in than the edge band, so they count too.
    const bool pointed = !app.ignorePointer && (stirred || atEdge(app.hwnd) || buttonAt(cursor));
    if (app.editMode || pointed || app.pressed || now < app.introUntil)
        app.frameWanted = now;
    constexpr float kHoldMs = 1500, kFadeMs = 333;
    const float wanted = std::clamp(1.0f - (float(now - app.frameWanted) - kHoldMs) / kFadeMs, 0.0f, 1.0f);
    // Coming up takes about a sixth of a second; going is timed above.
    const float output = std::min(wanted, app.outputFrame + 0.3f);
    if (output != app.outputFrame) {
        app.outputFrame = output;
        redraw();
    }
}

// The tube keeps its heat for a while, so the set comes back sooner than from cold.
void switchPower(bool on)
{
    const double now = seconds();
    if (on && !app.powered)
        app.switchedAt = now - (app.realWarmUp ? crt::warmthLeft(app.warmedFor, now - app.switchedAt) : crt::kPowerOnSeconds);
    else if (!on && app.powered) {
        app.warmedFor = now - app.switchedAt;
        app.switchedAt = now;
    }
    app.powered = on;
}

void showAbout(bool show)
{
    if (show) {
        app.renderer.setCard(drawAboutCard(aboutWidth(), app.settings.signalHeight, app.lockHotkey),
            UINT(aboutWidth()), UINT(app.settings.signalHeight));
        app.aboutSince = GetTickCount64();
        app.aboutButton = true; // the click that chose it does not count
        if (!app.powered) {
            switchPower(true);
        }
        ShowWindow(app.hwnd, SW_SHOWNA);
        SetWindowPos(app.hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        app.aboutSince = 0;
    }
    redraw();
}

// Esc, any click, or a minute takes the card down.
void updateAbout()
{
    if (!app.aboutSince)
        return;
    const bool down = GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0;
    const bool clicked = down && !app.aboutButton;
    app.aboutButton = down;
    const ULONGLONG up = GetTickCount64() - app.aboutSince;
    if (GetAsyncKeyState(VK_ESCAPE) < 0 || (clicked && up > 500 && !app.menuOpen) || up > 60000)
        showAbout(false);
}

bool pointerStill()
{
    return !app.editMode && !app.menuOpen && GetTickCount64() - app.cursorMoved > 2000;
}

// Filling its screen in one direction or the other, as a double-click leaves it.
bool fillsScreen()
{
    RECT r;
    GetWindowRect(app.hwnd, &r);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    return r.right - r.left >= info.rcMonitor.right - info.rcMonitor.left - 1
        || r.bottom - r.top >= info.rcMonitor.bottom - info.rcMonitor.top - 1;
}

// Full screen with nothing but the picture to look at: the surround may go black. A separate
// output has to be selected, or another program may be in use beside it.
bool watchingFullScreen()
{
    // Filtering the whole screen, the desktop beneath is still in use: nothing may catch its clicks.
    return !app.locked && !freeShape() && pointerStill() && app.outputFrame <= 0.0f && (app.selected || !app.separateFrames)
        && IsWindowVisible(app.hwnd) && !IsIconic(app.hwnd) && isFullScreen();
}

// Something being watched, so a pointer left lying on it is put away.
bool cursorIdle()
{
    return pointerStill() && (app.selected || watchingFullScreen());
}

// Locked, the pointer is over another program's window, as far as Windows is concerned, and only
// the magnifier's call can put it away without taking its clicks. It hides it everywhere, so it is
// shown again as soon as it moves, and on the way out.
void hidePointer(bool hide)
{
    if (hide != app.pointerHidden && MagShowSystemCursor(!hide))
        app.pointerHidden = hide;
}

bool restingOnLockedPicture()
{
    if (!app.locked || !pointerStill() || !IsWindowVisible(app.hwnd) || IsIconic(app.hwnd))
        return false;
    RECT area;
    GetWindowRect(app.hwnd, &area);
    if (isFullScreen()) { // the black around the picture too
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
        area = info.rcMonitor;
    }
    return PtInRect(&area, app.cursorAt) != FALSE;
}

// Windows lets a program hide the pointer only over its own windows. The darkened surround is one,
// but lets clicks through, so while the pointer rests it is made to take it.
void updateCursor()
{
    noteCursor();
    hidePointer(restingOnLockedPicture());
    const bool hide = cursorIdle();
    if (app.dim) {
        const LONG_PTR style = GetWindowLongPtrW(app.dim, GWL_EXSTYLE);
        const LONG_PTR wanted = hide && app.dimmed ? style & ~LONG_PTR(WS_EX_TRANSPARENT) : style | WS_EX_TRANSPARENT;
        if (wanted != style) {
            SetWindowLongPtrW(app.dim, GWL_EXSTYLE, wanted);
            // Where it is already: this only makes Windows ask again whose pointer it is.
            SetCursorPos(app.cursorAt.x, app.cursorAt.y);
        }
    }
    const HWND under = WindowFromPoint(app.cursorAt);
    if (hide && (under == app.hwnd || under == app.dim))
        SetCursor(nullptr);
}

LRESULT CALLBACK dimProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    // It is only ever hit while the pointer is resting, or in the moment it starts to move again.
    if (message == WM_SETCURSOR) {
        noteCursor();
        SetCursor(cursorIdle() ? nullptr : LoadCursorW(nullptr, IDC_ARROW));
        return TRUE;
    }
    if (message == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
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
    if (app.exiting || !app.ready || !app.powered || !app.settings.enabled || !IsWindowVisible(app.hwnd)) {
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
    app.outputFrame = 0;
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
    app.dim = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
        wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    // Black at 75%. It must not be captured, or the picture would be darkened with the screen.
    if (app.dim && !(SetLayeredWindowAttributes(app.dim, 0, 191, LWA_ALPHA)
            && SetWindowDisplayAffinity(app.dim, WDA_EXCLUDEFROMCAPTURE))) {
        DestroyWindow(app.dim);
        app.dim = nullptr;
    }
}

void setSeparateFrames(bool separate)
{
    const bool changed = separate != app.separateFrames;
    app.separateFrames = separate;
    if (changed)
        app.source.attach(nullptr);
    if (changed)
        setOutputWindowed(separate);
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
        app.frameWanted = GetTickCount64(); // show where the output is
    }
    app.source.show(separate && IsWindowVisible(app.hwnd));
    updateDim();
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

std::filesystem::path programFolder()
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return std::filesystem::path(exe).parent_path();
}

// Screenshots go beside the program.
std::wstring screenshotFolder()
{
    return programFolder().wstring();
}

std::filesystem::path settingsFile()
{
    return programFolder() / L"crt-me.settings.json";
}

std::filesystem::path unitsFolder()
{
    return programFolder() / L"units";
}

bool readUnit(const std::filesystem::path& file, Unit& unit, std::wstring& error)
{
    std::ifstream in(file, std::ios::binary);
    std::string text(64 * 1024, '\0');
    in.read(text.data(), std::streamsize(text.size()));
    if (!in.eof()) {
        error = in.gcount() ? L"the file is too large for a unit" : L"the file cannot be read";
        return false;
    }
    text.resize(size_t(in.gcount()));
    return parseUnit(text, unit, error);
}

// Puts a unit to work, moving to an input it has if it lacks the one in use.
// The shape of the picture of the set in use. Sizes within a whisker of 4:3 are exactly that.
double pictureAspect()
{
    const double shape = double(app.tube.widthMm) / app.tube.heightMm;
    return std::abs(shape - 4.0 / 3.0) < 0.02 ? 4.0 / 3.0 : shape;
}

// Gives a locked window the shape of a newly chosen set: the same height about the same centre,
// shrunk if that would be wider than its monitor.
void shapeToSet()
{
    const bool following = app.unit.tube.fit == crt::Fit::Match && app.separateFrames;
    if ((!app.lockAspect && !following) || !app.hwnd || IsIconic(app.hwnd))
        return;
    RECT r;
    GetWindowRect(app.hwnd, &r);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    int height = r.bottom - r.top, width = int(std::lround(height * pictureAspect()));
    if (const int most = info.rcMonitor.right - info.rcMonitor.left; width > most) {
        width = most;
        height = int(std::lround(width / pictureAspect()));
    }
    SetWindowPos(app.hwnd, nullptr, (r.left + r.right - width) / 2, (r.top + r.bottom - height) / 2, width, height,
        SWP_NOZORDER | SWP_NOACTIVATE);
    app.beforeFull = {};
}

// A matching set has no shape of its own: its screen is as tall as the file says and as wide as
// the source's shape makes that. With separate frames the output window follows too. Returns
// whether anything changed.
bool matchSource()
{
    if (app.unit.tube.fit != crt::Fit::Match || !app.hwnd || IsIconic(app.hwnd))
        return false;
    RECT r;
    if (app.separateFrames)
        r = app.source.sourceRect();
    else
        GetWindowRect(app.hwnd, &r);
    if (r.right <= r.left || r.bottom <= r.top)
        return false;
    const double shape = std::clamp(double(r.right - r.left) / (r.bottom - r.top), 0.3, 4.0);
    const float width = float(app.tube.heightMm * shape);
    if (std::abs(width - app.tube.widthMm) < 0.5f)
        return false;
    app.tube.widthMm = width;
    if (app.separateFrames)
        shapeToSet();
    return true;
}

// The single window of a matching set is itself the source, so it can be any shape.
bool freeShape()
{
    return app.unit.tube.fit == crt::Fit::Match && !app.separateFrames;
}

void forgetDetection();

// A signal standard brings its line count with it, and the C64's its pixels across.
void setStandard(crt::Standard standard)
{
    crt::Settings& s = app.settings;
    s.standard = standard;
    if (standard == crt::Standard::C64Pal) {
        s.signalHeight = 288;
        s.signalWidth = 410; // the VIC-II's pixels across the active line
    } else if (standard != crt::Standard::Native) {
        if (s.signalWidth == 410)
            s.signalWidth = 320;
        s.signalHeight = standard == crt::Standard::Ntsc ? 240 : 288;
    }
    forgetDetection();
}

void applyUnit(const Unit& unit)
{
    const double before = pictureAspect();
    app.unit = unit;
    app.tube = unit.tube;
    if (!(unit.inputs & (1u << int(app.settings.connection))))
        for (const crt::Connection input : {crt::Connection::Composite, crt::Connection::SVideo,
                 crt::Connection::Rgb, crt::Connection::Rf})
            if (unit.inputs & (1u << int(input))) {
                app.settings.connection = input;
                break;
            }
    if (!(unit.signals & (1u << int(app.settings.standard)))) {
        int standard = 0;
        while (standard < 3 && !(unit.signals & (1u << standard)))
            ++standard;
        setStandard(crt::Standard(standard));
    }
    if (!matchSource() && pictureAspect() != before && !freeShape())
        shapeToSet();
}

// An empty name is the built-in set. On failure the picture stays as it was.
void chooseUnit(const std::wstring& file)
{
    Unit unit;
    std::wstring error;
    if (!file.empty() && !readUnit(unitsFolder() / file, unit, error)) {
        notify(file + L": " + error);
        return;
    }
    std::error_code ignored;
    app.unitFile = file;
    app.unitStamp = file.empty() ? std::filesystem::file_time_type{}
                                 : std::filesystem::last_write_time(unitsFolder() / file, ignored);
    applyUnit(unit);
}

// Locked, CRT-me only shows the picture: the mouse passes straight through, with no frames,
// buttons or hidden pointer, so a game played with it is left alone. A separate output stays on
// top meanwhile.
void showCaption(const std::wstring& text);
void setLocked(bool locked)
{
    if (locked == app.locked)
        return;
    if (locked) {
        setEditMode(false);
        if (app.aboutSince)
            showAbout(false);
    }
    // Unlocked in full screen, a separate output is taken up again, so that it stays as it was.
    const bool stayFull = !locked && app.separateFrames && !freeShape() && IsWindowVisible(app.hwnd)
        && isFullScreen();
    app.locked = locked;
    app.pressed = kNoButton;
    ReleaseCapture();
    app.selected = app.highlight = app.interactive = false;
    app.zone = 0;
    app.outputFrame = 0;
    app.introUntil = 0;
    setClickThrough(locked || !app.separateFrames);
    if (app.separateFrames)
        SetWindowPos(app.hwnd, locked ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    app.source.show(!locked && app.separateFrames && IsWindowVisible(app.hwnd));
    if (stayFull)
        selectOutput();
    updateDim();
    showCaption(locked ? L"Locked: " + app.lockHotkey + L" to unlock" : L"Unlocked");
    redraw();
}

// Claims the hotkey in the settings, saying so if another program has it already.
void registerLockHotkey()
{
    UnregisterHotKey(app.hwnd, kHotkeyLock);
    UINT modifiers = 0, key = 0;
    if (parseHotkey(app.lockHotkey, modifiers, key)
        && !RegisterHotKey(app.hwnd, kHotkeyLock, modifiers | MOD_NOREPEAT, key))
        notify(app.lockHotkey + L" is in use by another program. Set lockHotkey in the settings file to another; "
               L"the tray menu locks and unlocks too.");
}

// What is lettered on the picture: the message of the moment, and the figures if asked for.
void drawLettering()
{
    app.renderer.setCaption(drawCaption(aboutWidth(), app.settings.signalHeight,
                                app.captionUntil ? app.captionText : std::wstring(),
                                app.readout ? app.readoutText : std::wstring()),
        UINT(aboutWidth()), UINT(app.settings.signalHeight));
}

// Twice a second: the frames drawn a second, and the middle delay from a change on the screen
// being captured to its being shown here. A still screen captures nothing, so has no delay.
void updateReadout()
{
    const double now = seconds(), length = now - app.readoutSince;
    if (!app.readout || length < 0.5)
        return;
    std::vector<double> delays;
    for (const Sample& s : app.samples)
        if (s.shown > s.captured && s.captured > 0)
            delays.push_back(s.shown - s.captured);
    wchar_t text[64];
    const double fps = app.readoutDraws / length;
    if (delays.empty())
        swprintf_s(text, L"FPS %.0f\nLatency -- ms", fps);
    else {
        std::nth_element(delays.begin(), delays.begin() + delays.size() / 2, delays.end());
        swprintf_s(text, L"FPS %.0f\nLatency %.1f ms", fps, delays[delays.size() / 2] * 1000);
    }
    app.readoutText = text;
    app.readoutSince = now;
    app.readoutDraws = 0;
    if (!app.measuring)
        app.samples.clear();
    drawLettering();
    redraw();
}

void setReadout(bool on)
{
    app.readout = on;
    app.readoutText = L"FPS --\nLatency -- ms";
    app.readoutSince = seconds();
    app.readoutDraws = 0;
    app.samples.clear();
    drawLettering();
    redraw();
}

// Puts a set's name on the picture for a moment.
void showCaption(const std::wstring& text)
{
    app.captionText = text;
    app.captionUntil = GetTickCount64() + 2000;
    drawLettering();
}

// As the program starts: the set in use, and what is feeding it, for long enough to be read once
// the tube has warmed up.
void showStartup()
{
    constexpr const wchar_t* signals[]{L"PAL", L"NTSC", L"C64 PAL", L"Native"};       // as crt::Standard
    constexpr const wchar_t* inputs[]{L"RGB", L"S-Video", L"Composite", L"Aerial (RF)"}; // as crt::Connection
    showCaption((app.unitFile.empty() ? std::wstring(L"Built-in 14-inch slot mask") : app.unit.name) + L"\n"
        + signals[int(app.settings.standard)] + L", " + inputs[int(app.settings.connection)]);
    // Without the warm-up there is nothing to wait for.
    if (!app.realWarmUp)
        app.switchedAt = seconds() - crt::kPowerOnSeconds;
    app.captionUntil = GetTickCount64() + (app.realWarmUp ? ULONGLONG(crt::kPowerOnSeconds * 1000) : 0) + 3000;
}

// Each good shake of the dragged window wears the set a tenth further, and says how far.
void noteShake(int left, int top, double now)
{
    if (!app.shake.moved(left, top, now, scaled(70)))
        return;
    // One more shake of a set already wrecked knocks it right again.
    app.settings.wearPercent = app.settings.wearPercent >= 100 ? 0 : std::min(app.settings.wearPercent + 20, 100);
    showCaption(L"Wear " + std::to_wstring(app.settings.wearPercent) + L"%");
    redraw();
}

void forgetDetection();

// Which of the choices a set has this one is, as "2/4".
std::wstring placeAmong(unsigned offered, int chosen)
{
    return std::to_wstring(std::popcount(offered & ((2u << chosen) - 1))) + L"/"
        + std::to_wstring(std::popcount(offered & 15u));
}

// The signal button: on to the next standard the set in use takes, saying which.
void nextSignal()
{
    constexpr const wchar_t* names[]{L"PAL", L"NTSC", L"C64 PAL", L"Native"}; // as crt::Standard
    for (int step = 1; step <= 4; ++step) {
        const int standard = (int(app.settings.standard) + step) % 4;
        if (app.unit.signals & (1u << standard)) {
            if (standard != int(app.settings.standard))
                setStandard(crt::Standard(standard));
            showCaption(L"Signal " + placeAmong(app.unit.signals, standard) + L"\n" + names[standard]);
            redraw();
            return;
        }
    }
}

// Choosing a set by hand, which may switch the input too: unlike chooseUnit, which also serves to
// restore what was saved.
void pickUnit(const std::wstring& file)
{
    const int was = app.unit.picks;
    const bool wasNative = app.unit.native;
    // The standard wanted is the one in use, unless the last set switched to it.
    crt::Standard wanted = app.settings.standard;
    if (int(wanted) == app.standardForced || (wasNative && wanted == crt::Standard::Native))
        wanted = app.standardBefore >= 0 ? crt::Standard(app.standardBefore) : crt::Standard::Pal;
    chooseUnit(file);
    if (app.unitFile != file)
        return; // it would not read
    const int picks = app.unit.picks;
    if (picks >= 0) {
        if (was < 0)
            app.inputBefore = int(app.settings.connection);
        app.settings.connection = crt::Connection(picks);
    } else if (was >= 0 && app.inputBefore >= 0 && int(app.settings.connection) == was
        && (app.unit.inputs & (1u << app.inputBefore))) {
        app.settings.connection = crt::Connection(app.inputBefore);
    }
    // What the set takes: its own choice, else what was wanted, else the first it has.
    int want = int(wanted);
    if (app.unit.native)
        want = int(crt::Standard::Native);
    else if (!(app.unit.signals & (1u << want)))
        for (want = 0; want < 3 && !(app.unit.signals & (1u << want));)
            ++want;
    app.standardForced = want == int(wanted) ? -1 : want;
    if (app.standardForced >= 0)
        app.standardBefore = int(wanted);
    if (want != int(app.settings.standard))
        setStandard(crt::Standard(want));
    redraw();
}

// The cable button: on to the next input the set in use has, saying which.
void nextInput()
{
    constexpr const wchar_t* names[]{L"RGB", L"S-Video", L"Composite", L"Aerial (RF)"}; // as crt::Connection
    for (int step = 1; step <= 4; ++step) {
        const int input = (int(app.settings.connection) + step) % 4;
        if (app.unit.inputs & (1u << input)) {
            app.settings.connection = crt::Connection(input);
            showCaption(L"Input " + placeAmong(app.unit.inputs, input) + L"\n" + names[input]);
            redraw();
            return;
        }
    }
}

// Every set in the order it is offered: the default, the built-in one (an empty name), and then
// the other files by name.
std::vector<std::wstring> unitChoices()
{
    std::vector<std::wstring> files;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(unitsFolder(), ignored))
        if (entry.path().extension() == L".json" && files.size() < 200)
            files.push_back(entry.path().filename().wstring());
    std::sort(files.begin(), files.end());
    files.insert(files.begin(), std::wstring());
    if (const auto first = std::find(files.begin(), files.end(), kDefaultUnit); first != files.end())
        std::rotate(files.begin(), first, first + 1);
    return files;
}

// The monitor button: on to the next set that reads, saying which it is.
void nextUnit()
{
    const std::vector<std::wstring> choices = unitChoices();
    const auto found = std::find(choices.begin(), choices.end(), app.unitFile);
    const size_t at = found == choices.end() ? 0 : size_t(found - choices.begin());
    for (size_t step = 1; step <= choices.size(); ++step) {
        const std::wstring& file = choices[(at + step) % choices.size()];
        Unit unit;
        std::wstring error;
        if (file.empty() || readUnit(unitsFolder() / file, unit, error)) {
            pickUnit(file);
            constexpr const wchar_t* signals[]{L"PAL", L"NTSC", L"C64 PAL", L"Native"}; // as crt::Standard
            // Counted among the files offered, one that will not read keeping its number.
            showCaption(L"Unit " + std::to_wstring((at + step) % choices.size() + 1) + L"/"
                + std::to_wstring(choices.size()) + L"\n"
                + (file.empty() ? std::wstring(L"Built-in 14-inch slot mask") : unit.name) + L"\n"
                + signals[int(app.settings.standard)]);
            redraw();
            return;
        }
    }
}

// Takes up changes saved to the file of the set in use.
void reloadUnit()
{
    if (app.unitFile.empty())
        return;
    std::error_code gone;
    const auto stamp = std::filesystem::last_write_time(unitsFolder() / app.unitFile, gone);
    if (gone || stamp == app.unitStamp)
        return;
    app.unitStamp = stamp;
    Unit unit;
    std::wstring error;
    if (readUnit(unitsFolder() / app.unitFile, unit, error)) {
        applyUnit(unit);
        redraw();
    } else {
        notify(app.unitFile + L": " + error);
    }
}

void applyDim()
{
    if (app.dim)
        SetLayeredWindowAttributes(app.dim, 0, BYTE(std::lround(app.dimNow * 2.55f)), LWA_ALPHA);
}

// The dimming has no menu entry, so a change saved to the file by hand is taken up.
void rereadDim()
{
    std::error_code gone;
    const auto stamp = std::filesystem::last_write_time(settingsFile(), gone);
    if (gone || stamp == app.settingsStamp)
        return;
    app.settingsStamp = stamp;
    std::ifstream in(settingsFile(), std::ios::binary);
    std::string text(64 * 1024, '\0');
    in.read(text.data(), std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    UserState state;
    state.dimPercent = app.dimPercent;
    state.fullscreenDimPercent = app.fullDimPercent;
    state.lockHotkey = app.lockHotkey;
    if (fromJson(text, state)) {
        if (state.lockHotkey != app.lockHotkey) {
            app.lockHotkey = state.lockHotkey;
            registerLockHotkey();
        }
        app.dimPercent = state.dimPercent;
        app.fullDimPercent = state.fullscreenDimPercent;
    }
}

// Writes the settings file if anything has changed since it was last written.
void saveState()
{
    if (!app.remember)
        return;
    rereadDim(); // before it could be written over
    UserState state;
    state.settings = app.settings;
    state.lockAspect = app.lockAspect;
    state.separateFrames = app.separateFrames;
    state.matchPixels = app.matchPixels;
    state.jpeg = app.shotJpeg;
    state.realWarmUp = app.realWarmUp;
    state.realShutDown = app.realShutDown;
    state.dimPercent = app.dimPercent;
    state.fullscreenDimPercent = app.fullDimPercent;
    state.lockHotkey = app.lockHotkey;
    GetWindowRect(app.hwnd, &state.output);
    if (app.separateFrames)
        state.source = app.source.sourceRect();
    state.sourceScale = app.source.scale();
    state.sourceExact = app.source.exact();
    state.unit = app.unitFile;
    const std::string text = toJson(state);
    if (text == app.savedState)
        return;
    // Written aside and then renamed, so that a crash cannot leave half a file.
    const std::filesystem::path file = settingsFile(), aside = file.wstring() + L".new";
    auto write = [&text](const std::filesystem::path& to) {
        std::ofstream out(to, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        return !out.fail();
    };
    bool saved = write(aside) && MoveFileExW(aside.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
    // An editor with the file open can stop it being replaced but still let it be written to.
    if (!saved && write(file)) {
        saved = true;
        DeleteFileW(aside.c_str());
    }
    if (saved) {
        app.savedState = text;
        std::error_code ignored;
        app.settingsStamp = std::filesystem::last_write_time(file, ignored);
    } else if (!app.saveFailed) {
        notify(L"Settings could not be saved. Is " + file.filename().wstring() + L" open or read-only?");
    }
    app.saveFailed = !saved;
}

UserState loadState()
{
    UserState state;
    std::ifstream in(settingsFile(), std::ios::binary);
    if (in) {
        app.savedState.assign(std::istreambuf_iterator<char>(in), {});
        fromJson(app.savedState, state); // unreadable: the defaults, rewritten in a moment
    }
    return state;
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
    const Signalled as = signalled(view, app.tube, app.settings);
    image.bgra = app.renderer.drawImage(image.width, image.height, view, as.tube, as.settings, gpuMs, true);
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

// Everything the settings file remembers, back to how a first run has it. Screenshots and unit
// files are not touched.
void resetSettings()
{
    setEditMode(false);
    setSeparateFrames(false);
    const UserState fresh;
    app.settings = fresh.settings;
    app.lockAspect = fresh.lockAspect;
    app.matchPixels = fresh.matchPixels;
    app.shotJpeg = fresh.jpeg;
    app.realWarmUp = fresh.realWarmUp;
    app.realShutDown = fresh.realShutDown;
    app.dimPercent = fresh.dimPercent;
    app.fullDimPercent = fresh.fullscreenDimPercent;
    setLocked(false);
    setReadout(false);
    app.lockHotkey = fresh.lockHotkey;
    registerLockHotkey();
    app.detectedScale = 0;
    app.beforeFull = {};
    chooseUnit(fresh.unit);
    // The window as at a first start: in the middle of the main screen, 4:3, 60% of its height.
    const int screenW = GetSystemMetrics(SM_CXSCREEN), screenH = GetSystemMetrics(SM_CYSCREEN);
    const int height = screenH * 3 / 5, width = height * 4 / 3;
    SetWindowPos(app.hwnd, nullptr, (screenW - width) / 2, (screenH - height) / 2, width, height,
        SWP_NOZORDER | SWP_NOACTIVATE);
    app.introUntil = GetTickCount64() + kIntroMs;
    followMonitor();
    redraw();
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
        item(kMenuAspect, L"Lock picture shape", app.lockAspect);
        item(kMenuFrames, L"Separate source (green) and output (yellow)", app.separateFrames);
        item(kMenuMatchPixels, L"Match enlarged pixels when snapping", app.matchPixels);
        if (app.detectedScale) {
            const std::wstring found = L"Detected: " + std::to_wstring(s.signalWidth) + L" x "
                + std::to_wstring(s.signalHeight) + L" (" + std::to_wstring(app.detectedScale) + L"x)";
            item(0, found.c_str(), false, false);
        }
    });
    group(L"Signal and input", [&] {
        item(kMenuPal, L"PAL (50 Hz)", s.standard == crt::Standard::Pal, (app.unit.signals & 1) != 0);
        item(kMenuNtsc, L"NTSC (60 Hz)", ntsc, (app.unit.signals & 2) != 0);
        item(kMenuC64, L"Commodore 64, PAL (50.12 Hz)", s.standard == crt::Standard::C64Pal, (app.unit.signals & 4) != 0);
        item(kMenuNative, L"Native: the source's resolution (not a broadcast signal)",
            s.standard == crt::Standard::Native, (app.unit.signals & 8) != 0);
        line();
        item(kMenuRgb, L"Input: RGB", rgb, (app.unit.inputs & 1) != 0);
        item(kMenuSVideo, L"Input: S-Video", s.connection == crt::Connection::SVideo, (app.unit.inputs & 2) != 0);
        item(kMenuComposite, L"Input: composite", s.connection == crt::Connection::Composite, (app.unit.inputs & 4) != 0);
        item(kMenuRf, L"Input: aerial / RF", s.connection == crt::Connection::Rf, (app.unit.inputs & 8) != 0);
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
        group(L"Phosphor and tube", [&] {
            item(kMenuSaturation, L"Phosphor saturation", s.saturation);
            item(kMenuScatter, L"Electron scatter", s.scatter);
            item(kMenuDoming, L"Mask doming", s.doming);
            item(kMenuTail, L"Long faint tail", s.faintTail);
            line();
            item(kMenuGrain, L"Phosphor grain (emulated)", s.grain);
            item(kMenuBurnIn, L"Burn-in (emulated, sped up)", s.burnIn);
        });
        item(kMenuRollingScan, L"Rolling scan (emulated)", s.rollingScan);
        item(kMenuBoost, L"Brightness boost (emulated)", s.brightnessBoost);
        item(kMenuExactMask, L"Pixel-exact mask (emulated)", s.exactMask);
        item(kMenuSoftEdge, L"Shadow around the set (emulated)", s.softEdge);
    });
    group(L"TV set and room", [&] {
        item(kMenuIdeal, L"Set: faultless", s.condition == crt::Condition::Ideal);
        item(kMenuTypical, L"Set: typical", s.condition == crt::Condition::Typical);
        item(kMenuWorn, L"Set: worn", s.condition == crt::Condition::Worn);
        item(kMenuDegauss, L"Degauss", false);
        item(kMenuWarmUp, L"Realistic warm-up", app.realWarmUp);
        item(kMenuShutDown, L"Realistic shut-down", app.realShutDown);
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
    // Read afresh each time, so that files added or removed show without a restart.
    app.unitList.clear();
    group(L"TV unit", [&] {
        for (const std::wstring& file : unitChoices()) {
            if (file.empty()) {
                item(kMenuUnitBuiltIn, L"Built-in 14-inch slot mask", app.unitFile.empty());
                continue;
            }
            Unit unit;
            std::wstring error, label;
            const bool good = readUnit(unitsFolder() / file, unit, error);
            label = good ? unit.name : file + L" (has a mistake: choose to see it)";
            for (size_t at = label.find(L'&'); at != std::wstring::npos; at = label.find(L'&', at + 2))
                label.insert(at, 1, L'&'); // a single & would underline the next letter
            item(kMenuUnitFirst + UINT(app.unitList.size()), label.c_str(), app.unitFile == file);
            app.unitList.push_back(file);
        }
        line();
        item(kMenuUnitFolder, L"Open units folder", false);
    });
    group(L"Screenshots", [&] {
        item(kMenuShot, L"Save screenshot", false);
        item(kMenuShotFolder, L"Open screenshots folder", false);
        line();
        item(kMenuShotPng, L"Save as PNG", !app.shotJpeg);
        item(kMenuShotJpg, L"Save as JPG", app.shotJpeg);
    });
    line();
    item(kMenuLock, (L"Lock: leave the mouse alone\t" + app.lockHotkey).c_str(), app.locked);
    if (app.settings.wearPercent)
        item(kMenuRepair, (L"Wear from shaking: " + std::to_wstring(app.settings.wearPercent) + L"% (repair)").c_str(), false);
    item(kMenuReset, L"Reset settings to default...", false);
    item(kMenuReadout, L"Benchmark: show FPS and latency", app.readout);
    item(kMenuAbout, L"About CRT-me " CRTME_VERSION, app.aboutSince != 0);
    item(kMenuExit, L"Exit", false);

    POINT cursor;
    GetCursorPos(&cursor);
    app.menuOpen = true;
    SetForegroundWindow(app.hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, app.hwnd, nullptr);
    DestroyMenu(menu);
    returnFocus();
    app.menuOpen = false;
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
        r.right = r.left + int(std::lround(height * pictureAspect()));
        return;
    }
    const int wanted = int(std::lround(width / pictureAspect()));
    if (edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
        r.top = r.bottom - wanted;
    else
        r.bottom = r.top + wanted;
}

// The separate output does its own dragging and resizing. Windows' own would give it the keyboard.
// Grows the output to fill its monitor in the same shape, as far as the shorter side allows,
// and puts it back the next time.
// Where the output goes to fill the screen it is on, from where it is now.
RECT fullScreenRect(const RECT& now)
{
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

// Within a pixel of it already.
bool isFullScreen()
{
    RECT now;
    GetWindowRect(app.hwnd, &now);
    const RECT full = fullScreenRect(now);
    return std::abs(now.left - full.left) <= 1 && std::abs(now.top - full.top) <= 1
        && std::abs(now.right - full.right) <= 1 && std::abs(now.bottom - full.bottom) <= 1;
}

// Adds a knock to whatever is left of the last.
void jolt(float strength, float most = 1)
{
    const double now = seconds();
    const float left = app.disturbance * float(std::exp(-(now - app.disturbedAt) / 0.18));
    app.disturbance = std::min(left + strength, std::max(left, most));
    app.disturbedAt = now;
}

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
    if (isFullScreen()) { // go back
        to = app.beforeFull;
        if (IsRectEmpty(&to)) { // it was already full when the program started
            const int h = screenH * 3 / 5, w = h * width / height;
            to = {screen.left + (screenW - w) / 2, screen.top + (screenH - h) / 2, 0, 0};
            to.right = to.left + w;
            to.bottom = to.top + h;
        }
    } else {
        app.beforeFull = now;
    }
    SetWindowPos(app.hwnd, nullptr, to.left, to.top, to.right - to.left, to.bottom - to.top,
        SWP_NOZORDER | SWP_NOACTIVATE);
    app.buttonWasDown = true; // the press that did this is not also a click outside
    jolt(1);
    redraw();
}

void holdOutput()
{
    GetCursorPos(&app.heldFrom);
    const ULONGLONG now = GetTickCount64();
    const bool twice = now - app.pressedAt <= GetDoubleClickTime()
        && std::abs(app.heldFrom.x - app.pressedWhere.x) <= GetSystemMetrics(SM_CXDOUBLECLK)
        && std::abs(app.heldFrom.y - app.pressedWhere.y) <= GetSystemMetrics(SM_CYDOUBLECLK);
    app.pressedAt = twice ? 0 : now;
    app.pressedWhere = app.heldFrom;
    if (twice) {
        toggleFullscreen();
        selectOutput();
        return;
    }
    GetWindowRect(app.hwnd, &app.heldRect);
    app.heldZone = zoneAt(app.heldFrom);
    app.shake = {};
    app.held = app.sizing = true;
    SetCapture(app.hwnd);
    app.drag.press(app.hwnd, app.heldFrom);
    // Clicking the picture goes to the program in it, so that it can be used straight away.
    if (const HWND window = snappedApplication())
        SetForegroundWindow(window);
    selectOutput();
}

void moveHeldOutput()
{
    POINT cursor{};
    GetCursorPos(&cursor);
    const int dx = cursor.x - app.heldFrom.x, dy = cursor.y - app.heldFrom.y;
    RECT r = app.heldRect;
    const int zone = app.heldZone;
    if (!zone || (zone & kZoneMove)) {
        OffsetRect(&r, dx, dy);
        app.drag.moving(app.hwnd, r, [](const RECT& target) { return target; });
    } else {
        if (zone & kZoneLeft) r.left = std::min(r.left + dx, r.right - kSmallestWidth);
        if (zone & kZoneRight) r.right = std::max(r.right + dx, r.left + kSmallestWidth);
        if (zone & kZoneTop) r.top = std::min(r.top + dy, r.bottom - 240);
        if (zone & kZoneBottom) r.bottom = std::max(r.bottom + dy, r.top + 240);
        if (app.lockAspect && !freeShape()) {
            const bool left = zone & kZoneLeft, right = zone & kZoneRight, top = zone & kZoneTop,
                bottom = zone & kZoneBottom;
            const WPARAM edge = top ? (left ? WMSZ_TOPLEFT : right ? WMSZ_TOPRIGHT : WMSZ_TOP)
                : bottom ? (left ? WMSZ_BOTTOMLEFT : right ? WMSZ_BOTTOMRIGHT : WMSZ_BOTTOM)
                : left ? WMSZ_LEFT : WMSZ_RIGHT;
            keepAspect(edge, r);
        }
    }
    SetWindowPos(app.hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
        SWP_NOZORDER | SWP_NOACTIVATE);
}

void releaseOutput()
{
    if (!app.held)
        return;
    app.held = app.sizing = false; // first: releasing the capture calls back here
    app.drag.end(app.hwnd);
    ReleaseCapture();
}

void noteShownFrames();

LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (app.taskbarCreated && message == app.taskbarCreated) {
        trayIcon(NIM_ADD); // Explorer restarted.
        return 0;
    }
    switch (message) {
    case WM_MOUSEACTIVATE: {
        POINT cursor{};
        GetCursorPos(&cursor);
        // The running program keeps the keyboard, and a button never takes it.
        if (app.separateFrames || (app.outputFrame > 0.1f && buttonAt(cursor)))
            return MA_NOACTIVATE;
        break;
    }
    case WM_LBUTTONDOWN: {
            POINT cursor{};
            GetCursorPos(&cursor);
            // Only a button that can be seen can be pressed.
            if (app.outputFrame > 0.1f && buttonAt(cursor)) {
                app.pressed = buttonAt(cursor);
                app.helpWasUp = app.aboutSince != 0; // the press itself takes the card down
                if (app.pressed == kSourceButton) {
                    app.sourceDragged = false;
                    app.selected = false; // the screen has to be seen to be aimed at
                    app.source.show(true); // the green frame shows what is being aimed at
                    SetCursor(LoadCursorW(nullptr, IDC_CROSS));
                }
                SetCapture(hwnd);
            } else if (app.separateFrames) {
                holdOutput();
            }
        }
        return 0;
    case WM_NCLBUTTONDBLCLK: // the single window: its grip, or anywhere in move / resize mode
        if (wparam == HTCAPTION) {
            toggleFullscreen();
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (app.pressed == kSourceButton) {
            POINT cursor{};
            RECT output;
            GetCursorPos(&cursor);
            GetWindowRect(hwnd, &output);
            SetCursor(LoadCursorW(nullptr, IDC_CROSS));
            // Not while still on the output: that would aim at whatever lies behind it.
            if (!PtInRect(&output, cursor)) {
                app.sourceDragged = true;
                app.source.aim(cursor);
            }
        }
        if (app.held)
            moveHeldOutput();
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (app.pressed) {
            const Button button = app.pressed;
            app.pressed = kNoButton; // first: releasing the capture calls back here
            POINT cursor{};
            GetCursorPos(&cursor);
            const bool chosen = message == WM_LBUTTONUP && buttonAt(cursor) == button;
            ReleaseCapture();
            if (button == kSourceButton) {
                // Just clicked: no source of its own, the window shows what is behind it again.
                if (chosen && !app.sourceDragged) {
                    if (app.separateFrames)
                        PostMessageW(hwnd, WM_COMMAND, kMenuFrames, 0);
                } else if (!app.separateFrames && app.source.aimed()) {
                    // Picked from the single window: it now needs a frame of its own.
                    const RECT target = app.source.sourceRect();
                    setSeparateFrames(true);
                    app.source.setArea(target);
                    app.source.drop();
                } else {
                    app.source.drop();
                }
                app.source.show(app.separateFrames && IsWindowVisible(hwnd));
            }
            if (chosen && button == kPowerButton)
                PostMessageW(hwnd, WM_COMMAND, kMenuExit, 0);
            if (chosen && button == kUnitButton)
                nextUnit();
            if (chosen && button == kInputButton)
                nextInput();
            if (chosen && button == kSignalButton)
                nextSignal();
            if (chosen && button == kFullButton) {
                toggleFullscreen();
                selectOutput();
            }
            if (chosen && button == kFolderButton)
                openScreenshotFolder();
            if (chosen && button == kShotButton)
                PostMessageW(hwnd, WM_COMMAND, kMenuShot, 0);
            if (chosen && button == kHelpButton)
                showAbout(!app.helpWasUp);
            return 0;
        }
        releaseOutput();
        return 0;
    case WM_NCHITTEST:
        if (app.separateFrames)
            return HTCLIENT; // never a "title bar": see holdOutput
        if (app.outputFrame > 0.1f && buttonAt({GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)}))
            return HTCLIENT;
        return (app.editMode || app.interactive) ? hitTest(lparam) : HTTRANSPARENT;
    case WM_SETCURSOR:
        if (hwnd == app.hwnd && LOWORD(lparam) == HTCLIENT && !cursorIdle() && app.outputFrame > 0.1f) {
            POINT cursor{};
            GetCursorPos(&cursor);
            if (buttonAt(cursor)) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        noteCursor(); // this arrives before the timer has seen the pointer move
        if (hwnd == app.hwnd && LOWORD(lparam) == HTCLIENT && cursorIdle()) {
            SetCursor(nullptr);
            return TRUE;
        }
        if (app.separateFrames && LOWORD(lparam) == HTCLIENT) {
            POINT cursor{};
            GetCursorPos(&cursor);
            const int zone = zoneAt(cursor);
            const bool across = zone & (kZoneLeft | kZoneRight), down = zone & (kZoneTop | kZoneBottom);
            const bool falling = !(zone & kZoneLeft) == !(zone & kZoneTop); // top-left or bottom-right
            SetCursor(LoadCursorW(nullptr, across && down ? (falling ? IDC_SIZENWSE : IDC_SIZENESW)
                : across ? IDC_SIZEWE : down ? IDC_SIZENS : IDC_SIZEALL));
            return TRUE;
        }
        if (LOWORD(lparam) == HTCAPTION) {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            return TRUE;
        }
        break;
    case WM_SIZING:
        if (app.lockAspect && !freeShape()) {
            keepAspect(wparam, *reinterpret_cast<RECT*>(lparam));
            return TRUE;
        }
        break;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize = {kSmallestWidth, 240};
        return 0;
    case WM_WINDOWPOSCHANGED:
        if (app.ready)
            updateShadow(); // at once while dragging, without waiting for the timer
        if (app.ready) {
            auto pos = reinterpret_cast<WINDOWPOS*>(lparam);
            if (!(pos->flags & SWP_NOSIZE))
                app.renderer.resize(pos->cx, pos->cy);
            // Only a drag by hand can shake the set: not a resize, nor the program moving itself.
            // Heard here because WM_MOVE is never sent when this message is kept from Windows.
            else if (app.sizing && !(pos->flags & SWP_NOMOVE)) {
                // The faster it is moved the harder the knock; a gentle drag leaves it alone.
                const float step = float(std::hypot(pos->x - app.movedFrom.x, pos->y - app.movedFrom.y)) - scaled(30);
                if (step > 0)
                    jolt(step / scaled(1500), 0.3f); // never as hard as going full screen
                noteShake(pos->x, pos->y, seconds());
            }
            if (!(pos->flags & SWP_NOMOVE))
                app.movedFrom = {pos->x, pos->y};
            followMonitor();
            redraw();
        }
        return 0;
    // Dragging runs a modal loop inside Windows, so a timer keeps frames flowing.
    case WM_ENTERSIZEMOVE:
        app.shake = {};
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
        if (!app.editMode)
            returnFocus();
        return 0;
    case WM_TIMER:
        if (wparam == kExitTimer) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (wparam == kHoverTimer && app.exiting)
            return 0; // nothing may bring the frames back
        if (wparam == kHoverTimer) {
            updateHover();
            updateNaming();
            updateReadout();
            updateSelection();
            updateDim();
            updateRaise();
            if (matchSource())
                redraw();
            updateFrames();
            updateAbout();
            if (app.captionUntil && GetTickCount64() >= app.captionUntil) {
                app.captionUntil = 0;
                drawLettering();
                redraw();
            }
            updateCursor();
            updateShadow();
            if (GetTickCount64() - app.savedWhen > 1000) {
                app.savedWhen = GetTickCount64();
                saveState();
                reloadUnit();
            }
        }
        else {
            pumpCapture();
            animate();
            if (app.readout)
                noteShownFrames();
        }
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE && app.editMode)
            setEditMode(false);
        return 0;
    case WM_HOTKEY:
        if (wparam == kHotkeyEdit)
            setEditMode(!app.editMode);
        if (wparam == kHotkeyLock)
            setLocked(!app.locked);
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
            || (LOWORD(wparam) >= kMenuPal && LOWORD(wparam) <= kMenuNative))
            forgetDetection();
        if (LOWORD(wparam) >= kMenuUnitFirst && LOWORD(wparam) - kMenuUnitFirst < app.unitList.size())
            pickUnit(app.unitList[LOWORD(wparam) - kMenuUnitFirst]);
        switch (LOWORD(wparam)) {
        case kMenuUnitBuiltIn: pickUnit(L""); break;
        case kMenuUnitFolder:
            ShellExecuteW(nullptr, L"open", unitsFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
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
        case kMenuLock: setLocked(!app.locked); break;
        case kMenuRepair: app.settings.wearPercent = 0; showCaption(L"Repaired"); break;
        case kMenuVisible:
            ShowWindow(hwnd, IsWindowVisible(hwnd) ? SW_HIDE : SW_SHOWNA);
            app.introUntil = GetTickCount64() + kIntroMs;
            app.source.show(app.separateFrames && IsWindowVisible(hwnd));
            redraw();
            break;
        case kMenuAspect: app.lockAspect = !app.lockAspect; shapeToSet(); break;
        case kMenuExit: beginExit(); break;
        case kMenuCrt: app.settings.enabled = !app.settings.enabled; break;
        case kMenuBoost: app.settings.brightnessBoost = !app.settings.brightnessBoost; break;
        case kMenuExactMask: app.settings.exactMask = !app.settings.exactMask; break;
        case kMenuSoftEdge: app.settings.softEdge = !app.settings.softEdge; break;
        case kMenuSaturation: app.settings.saturation = !app.settings.saturation; break;
        case kMenuScatter: app.settings.scatter = !app.settings.scatter; break;
        case kMenuDoming: app.settings.doming = !app.settings.doming; break;
        case kMenuTail: app.settings.faintTail = !app.settings.faintTail; break;
        case kMenuGrain: app.settings.grain = !app.settings.grain; break;
        case kMenuBurnIn: app.settings.burnIn = !app.settings.burnIn; break;
        case kMenuReadout: setReadout(!app.readout); break;
        case kMenuAbout: showAbout(!app.aboutSince); break;
        case kMenuReset:
            // Asked first: there is no undoing it.
            if (MessageBoxW(nullptr,
                    L"Put all settings, the TV unit and the window back to how they were at first?",
                    L"CRT-me", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) == IDYES)
                resetSettings();
            break;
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
        case kMenuC64: setStandard(crt::Standard::C64Pal); break;
        case kMenuNative: setStandard(crt::Standard::Native); break;
        case kMenuPal: setStandard(crt::Standard::Pal); break;
        case kMenuNtsc: setStandard(crt::Standard::Ntsc); break;
        case kMenuFrames: setSeparateFrames(!app.separateFrames); break;
        case kMenuIdeal: app.settings.condition = crt::Condition::Ideal; break;
        case kMenuTypical: app.settings.condition = crt::Condition::Typical; break;
        case kMenuWorn: app.settings.condition = crt::Condition::Worn; break;
        case kMenuOverscan: app.settings.overscan = !app.settings.overscan; break;
        case kMenuTrails: app.settings.trails = !app.settings.trails; break;
        case kMenuRollingScan: app.settings.rollingScan = !app.settings.rollingScan; break;
        case kMenuDegauss: app.degaussedAt = seconds(); break;
        case kMenuWarmUp: app.realWarmUp = !app.realWarmUp; break;
        case kMenuShutDown: app.realShutDown = !app.realShutDown; break;
        case kMenuPower:
            switchPower(!app.powered);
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
    case WM_CLOSE: // Alt+F4, or closing from the taskbar
        beginExit();
        return 0;
    case WM_DESTROY:
        saveState();
        trayIcon(NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void noteShownFrames()
{
    UINT id = 0;
    long long qpc = 0;
    if (!app.renderer.shownFrame(id, qpc))
        return;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    for (auto sample = app.samples.rbegin(); sample != app.samples.rend(); ++sample)
        if (sample->present == id && sample->shown == 0)
            sample->shown = double(qpc) / double(frequency.QuadPart);
}

void restoreState()
{
    const UserState state = loadState();
    app.settings = state.settings;
    chooseUnit(state.unit);
    app.lockAspect = state.lockAspect;
    app.matchPixels = state.matchPixels;
    app.shotJpeg = state.jpeg;
    app.realWarmUp = state.realWarmUp;
    app.realShutDown = state.realShutDown;
    app.dimPercent = state.dimPercent;
    app.fullDimPercent = state.fullscreenDimPercent;
    app.lockHotkey = state.lockHotkey;
    // A position is only used if a monitor is still there.
    auto onScreen = [](const RECT& r) { return !IsRectEmpty(&r) && MonitorFromRect(&r, MONITOR_DEFAULTTONULL); };
    auto moveOutput = [&] {
        if (onScreen(state.output))
            SetWindowPos(app.hwnd, nullptr, state.output.left, state.output.top,
                state.output.right - state.output.left, state.output.bottom - state.output.top,
                SWP_NOZORDER | SWP_NOACTIVATE);
    };
    moveOutput();
    if (state.separateFrames) {
        setSeparateFrames(true);
        if (onScreen(state.source)) {
            if (state.sourceExact)
                app.source.setArea(state.source);
            else
                app.source.place(state.source.left, state.source.top, state.sourceScale);
        }
    }
    app.remember = true;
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
        if (app.measuring || app.readout)
            noteShownFrames();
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
std::string snapNote; // where the output ended up, for the report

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
    snapNote = "dragged=" + std::to_string(dragged) + " output=" + std::to_string(output.left) + ","
        + std::to_string(output.top) + " " + std::to_string(output.right - output.left) + "x"
        + std::to_string(output.bottom - output.top) + " wanted=" + std::to_string(client.left) + ","
        + std::to_string(client.top) + " " + std::to_string(client.right - client.left) + "x"
        + std::to_string(client.bottom - client.top);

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

// Checks that a saved unit file is taken up while the program runs, and that a broken one is
// not. Touches neither mouse nor keyboard: crt-me --unittest report.txt
int unitTest(const std::wstring& reportPath)
{
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
        return 2;
    const std::wstring file = L"zz-unit-test.json";
    const std::filesystem::path path = unitsFolder() / file;
    auto write = [&path](const char* text) {
        std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
    };
    write(R"({"name": "test", "mask": {"type": "grille", "pitchMm": 0.8}, "inputs": ["rf"]})");
    chooseUnit(file);
    run(500);
    const bool chosen = app.tube.mask == crt::Mask::Grille && app.settings.connection == crt::Connection::Rf;
    run(1100);
    write(R"({"name": "test", "mask": {"type": "dot", "pitchMm": 0.5}})");
    run(2500);
    const bool reloaded = app.tube.mask == crt::Mask::Dot && app.tube.triadPitchMm == 0.5f;
    write(R"({"name": "test", "mask": {"type": )");
    run(2500);
    const bool kept = app.tube.mask == crt::Mask::Dot;
    chooseUnit(L"");
    const bool builtIn = app.tube.mask == crt::Mask::Slot;
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    // The yellow frame shows when the frames are separated and is gone a few seconds later,
    // wherever the pointer is.
    app.ignorePointer = true;
    setSeparateFrames(true);
    run(300);
    const float shown = app.outputFrame;
    app.introUntil = 0;
    run(2600);
    const float later = app.outputFrame;
    setSeparateFrames(false);
    // The About card goes up and comes down (Esc or a click would take it down sooner).
    showAbout(true);
    run(300);
    const bool aboutUp = app.aboutSince != 0;
    showAbout(false);
    run(100);
    // A double-click fills the screen in the same shape; another puts it back.
    RECT before, full, back;
    GetWindowRect(app.hwnd, &before);
    toggleFullscreen();
    GetWindowRect(app.hwnd, &full);
    toggleFullscreen();
    GetWindowRect(app.hwnd, &back);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromRect(&full, MONITOR_DEFAULTTONEAREST), &info);
    const bool filled = full.bottom - full.top == info.rcMonitor.bottom - info.rcMonitor.top
        || full.right - full.left == info.rcMonitor.right - info.rcMonitor.left;
    const bool restored = EqualRect(&before, &back) != FALSE;
    fprintf(report, "fills_screen=%d\nrestored=%d\n", filled, restored);
    bool pass = chosen && reloaded && kept && builtIn && shown == 1.0f && later == 0.0f && aboutUp
        && filled && restored;
    // A matching set takes the shape of the source: the green frame's with separate frames, and
    // otherwise whatever the window is made. The built-in set puts the window back to 4:3.
    auto shapeNow = [] {
        RECT r;
        GetWindowRect(app.hwnd, &r);
        return double(r.right - r.left) / (r.bottom - r.top);
    };
    auto screenShape = [] { return double(app.tube.widthMm) / app.tube.heightMm; };
    app.lockAspect = true;
    setSeparateFrames(true);
    chooseUnit(L"default.json");
    app.source.setArea({100, 100, 100 + 640, 100 + 360});
    run(300);
    const bool wide = std::abs(shapeNow() - 16.0 / 9.0) < 0.01 && std::abs(screenShape() - 16.0 / 9.0) < 0.01;
    app.source.setArea({100, 100, 100 + 400, 100 + 500});
    run(300);
    const bool tall = std::abs(shapeNow() - 0.8) < 0.01 && std::abs(screenShape() - 0.8) < 0.01;
    setSeparateFrames(false);
    SetWindowPos(app.hwnd, nullptr, 0, 0, 900, 450, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    run(300);
    const bool free = std::abs(screenShape() - 2.0) < 0.01 && std::abs(shapeNow() - 2.0) < 0.01;
    toggleFullscreen();
    app.introUntil = 0;
    app.cursorMoved = 0;
    run(3000);
    RECT whole;
    GetWindowRect(app.hwnd, &whole);
    MONITORINFO screen{sizeof(screen)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &screen);
    const bool filter = EqualRect(&whole, &screen.rcMonitor) && app.dimNow == 0 && !cursorIdle();
    toggleFullscreen();
    fprintf(report, "filters_whole_screen=%d\n", filter);
    pass = pass && filter;
    chooseUnit(L"");
    const bool narrow = std::abs(shapeNow() - 4.0 / 3.0) < 0.01;
    fprintf(report, "follows_green_frame=%d\nfollows_window=%d\nshape_restored=%d\n", wide && tall, free, narrow);
    pass = pass && wide && tall && free && narrow;
    // The monitor button goes through every set and comes round to the built-in one, naming each.
    int sets = 0;
    do {
        nextUnit();
        ++sets;
    } while (!app.unitFile.empty() && sets < 50);
    const bool named = app.captionUntil != 0;
    run(2600);
    const bool cycled = sets == 8 && app.tube.mask == crt::Mask::Slot && named && app.captionUntil == 0;
    fprintf(report, "sets_cycled=%d\ncycle_and_name=%d\n", sets, cycled);
    pass = pass && cycled;
    // Reset puts changed settings and the built-in set back.
    app.settings.exactMask = true;
    app.settings.room = 2;
    app.lockAspect = false;
    resetSettings();
    run(100);
    const bool reset = !app.settings.exactMask && app.settings.room == 0 && app.lockAspect && !app.separateFrames
        && app.unitFile == kDefaultUnit;
    chooseUnit(L""); // what follows is about a set that keeps its shape
    fprintf(report, "reset_to_default=%d\n", reset);
    pass = pass && reset;
    // Full screen and left alone, the surround goes black; a moment's movement brings it back.
    toggleFullscreen();
    app.introUntil = 0;
    app.cursorMoved = 0;
    run(5000);
    const bool blacked = app.dimNow == float(app.fullDimPercent) && IsWindowVisible(app.dim);
    app.cursorMoved = GetTickCount64();
    run(600);
    const bool lifted = app.dimNow == 0 && !IsWindowVisible(app.dim);
    // Minimised, nothing is darkened, however long it is left.
    app.cursorMoved = 0;
    run(2500);
    ShowWindow(app.hwnd, SW_SHOWMINNOACTIVE);
    run(300);
    const bool clear = app.dimNow == 0 && !IsWindowVisible(app.dim);
    const bool rests = !app.capture.running();
    ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
    run(300);
    fprintf(report, "minimised_leaves_screen_alone=%d\n", clear);
    pass = pass && clear;
    // Nothing is captured while there is nothing to show, and pictures arrive again after.
    ShowWindow(app.hwnd, SW_HIDE);
    run(300);
    const bool stopped = !app.capture.running();
    const int framesBefore = app.frames;
    ShowWindow(app.hwnd, SW_SHOWNA);
    run(1000);
    const bool resumed = app.capture.running() && app.frames > framesBefore;
    fprintf(report, "minimised_stops_capture=%d\nhidden_stops_capture=%d\nshowing_resumes_it=%d\n", rests, stopped, resumed);
    pass = pass && rests && stopped && resumed;
    toggleFullscreen();
    // Selected but not full screen, the desktop is left alone; full screen, it darkens.
    setSeparateFrames(true);
    selectOutput();
    run(500);
    const bool smallClear = app.selected && app.dimNow == 0 && !IsWindowVisible(app.dim);
    const bool cameForward = (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    app.selected = false;
    run(300);
    const bool letGo = (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0;
    fprintf(report, "selected_comes_forward=%d\ndeselected_lets_go=%d\n", cameForward, letGo);
    pass = pass && cameForward && letGo;
    toggleFullscreen();
    selectOutput();
    app.cursorMoved = GetTickCount64();
    run(500);
    RECT dimmedArea{};
    GetWindowRect(app.dim, &dimmedArea);
    MONITORINFO outputMonitor{sizeof(outputMonitor)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &outputMonitor);
    const bool oneMonitor = EqualRect(&dimmedArea, &outputMonitor.rcMonitor);
    fprintf(report, "dim_on_its_monitor_only=%d\n", oneMonitor);
    pass = pass && oneMonitor;
    const bool fullDims = app.dimNow > 0 && IsWindowVisible(app.dim);
    toggleFullscreen();
    setSeparateFrames(false);
    run(300);
    fprintf(report, "selected_small_no_dim=%d\nselected_full_dims=%d\n", smallClear, fullDims);
    pass = pass && smallClear && fullDims;
    fprintf(report, "full_screen_goes_black=%d\nmovement_brings_it_back=%d\n", blacked, lifted);
    pass = pass && blacked && lifted;
    // Locked in full screen, the surround stays black and still lets the pointer through.
    setSeparateFrames(true);
    toggleFullscreen();
    selectOutput();
    run(500);
    RECT wasFull{}, isNow{};
    GetWindowRect(app.hwnd, &wasFull);
    setLocked(true);
    app.cursorMoved = GetTickCount64();
    run(1500);
    GetWindowRect(app.hwnd, &isNow);
    // The pointer resting on the locked picture is put away, and comes back as it moves.
    POINT was{};
    GetCursorPos(&was);
    SetCursorPos((isNow.left + isNow.right) / 2, (isNow.top + isNow.bottom) / 2);
    run(2800);
    const bool putAway = app.pointerHidden;
    SetCursorPos((isNow.left + isNow.right) / 2 + 20, (isNow.top + isNow.bottom) / 2);
    run(300);
    const bool backAgain = !app.pointerHidden;
    SetCursorPos(was.x, was.y);
    fprintf(report, "locked_still_hides_pointer=%d\nmoving_shows_it=%d\n", putAway, backAgain);
    pass = pass && putAway && backAgain;
    const bool stays = EqualRect(&wasFull, &isNow) && IsWindowVisible(app.dim)
        && app.dimNow == float(app.fullDimPercent) && (GetWindowLongPtrW(app.dim, GWL_EXSTYLE) & WS_EX_TRANSPARENT);
    setLocked(false);
    run(500);
    const bool after = app.selected && IsWindowVisible(app.dim) && app.dimNow > 0;
    fprintf(report, "locking_keeps_full_screen=%d\nunlocking_keeps_it=%d\n", stays, after);
    pass = pass && stays && after;
    app.selected = false;
    toggleFullscreen();
    setSeparateFrames(false);
    run(300);
    // Locked, the pointer passes through and nothing comes up; unlocked, as before.
    setSeparateFrames(true);
    setLocked(true);
    app.cursorMoved = GetTickCount64();
    run(300);
    const bool locked = (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT)
        && (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) && app.outputFrame == 0
        && !IsWindowVisible(app.source.hwnd()) && !app.selected;
    setLocked(false);
    run(300);
    const bool unlocked = !(GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT)
        && IsWindowVisible(app.source.hwnd());
    setSeparateFrames(false);
    UINT modifiers = 0, key = 0;
    const bool parsed = parseHotkey(L"ctrl+shift+F12", modifiers, key) && key == VK_F12
        && !parseHotkey(L"S", modifiers, key) && !parseHotkey(L"Shift+S", modifiers, key)
        && !parseHotkey(L"Ctrl+", modifiers, key);
    fprintf(report, "locks=%d\nunlocks=%d\nhotkeys_parse=%d\n", locked, unlocked, parsed);
    pass = pass && locked && unlocked && parsed;
    // The cable button goes round the inputs of the set in use, and no others.
    pickUnit(L"");
    app.settings.connection = crt::Connection::Rgb;
    int seen = 0;
    for (int i = 0; i < 4; ++i) {
        nextInput();
        seen |= 1 << int(app.settings.connection);
    }
    app.unit.inputs = 1u << int(crt::Connection::Composite);
    nextInput();
    nextInput();
    const bool inputs = seen == 15 && app.settings.connection == crt::Connection::Composite;
    fprintf(report, "inputs_cycle=%d\n", inputs);
    pass = pass && inputs;
    // The signal button keeps to what the set takes; picking a set that lacks the standard in use
    // switches, and leaving puts it back.
    pickUnit(L"");
    setStandard(crt::Standard::Pal);
    pickUnit(L"sony-kv-13tr28.json");
    const bool forced = app.settings.standard == crt::Standard::Ntsc;
    nextSignal();
    const bool only = app.settings.standard == crt::Standard::Ntsc;
    pickUnit(L"");
    const bool standardBack = app.settings.standard == crt::Standard::Pal;
    int met = 0;
    for (int i = 0; i < 4; ++i) {
        nextSignal();
        met |= 1 << int(app.settings.standard);
    }
    fprintf(report, "signals_limited=%d\nsignals_cycle=%d\n", forced && only && standardBack, met == 15);
    pass = pass && forced && only && standardBack && met == 15;
    // Changing the input brings static; leaving it alone does not.
    pickUnit(L"");
    run(300); // a draw may wait for the screen
    app.retunedAt = -10;
    run(300);
    const bool calm = seconds() - app.retunedAt > 1;
    nextInput();
    run(100);
    const bool snowed = seconds() - app.retunedAt < 0.3 && animating();
    fprintf(report, "static_on_change=%d\n", calm && snowed);
    pass = pass && calm && snowed;
    // The figures come up on the picture, and go again.
    setReadout(true);
    run(1500);
    const bool figures = app.readoutText.find(L"FPS ") == 0 && app.readoutText != L"FPS --\nLatency -- ms";
    fprintf(report, "readout=%d (%ls)\n", figures, app.readoutText.substr(0, app.readoutText.find(L'\n')).c_str());
    pass = pass && figures;
    setReadout(false);
    // Picking the default set switches to RGB and Native, and leaving it puts both back.
    pickUnit(L"");
    app.settings.standard = crt::Standard::C64Pal;
    app.settings.connection = crt::Connection::Composite;
    pickUnit(kDefaultUnit);
    const bool toRgb = app.settings.connection == crt::Connection::Rgb
        && app.settings.standard == crt::Standard::Native;
    pickUnit(L"");
    const bool putBack = app.settings.connection == crt::Connection::Composite
        && app.settings.standard == crt::Standard::C64Pal;
    app.settings.standard = crt::Standard::Pal;
    fprintf(report, "default_picks_rgb=%d\ninput_put_back=%d\n", toRgb, putBack);
    pass = pass && toRgb && putBack;
    // Shaking wears the set; carrying it steadily across does not; a reset mends it. The window
    // is really moved, as if dragged.
    auto carry = [](int x, int y) {
        SetWindowPos(app.hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    };
    app.sizing = true;
    app.shake = {};
    for (int i = 0; i < 30; ++i)
        carry(100 + i * 20, 100);
    const bool steady = app.settings.wearPercent == 0;
    for (int i = 0; i < 24; ++i)
        carry(200 + (i / 4 % 2 ? 4 - i % 4 : i % 4) * 40, 100);
    const int worn = app.settings.wearPercent;
    const bool knocked = app.disturbance > 0.005f && seconds() - app.disturbedAt < 0.2;
    fprintf(report, "moving_disturbs=%d\n", knocked);
    pass = pass && knocked;
    // At the most, the next shake mends it.
    app.settings.wearPercent = 100;
    app.shake = {};
    for (int i = 0; i < 40 && app.settings.wearPercent == 100; ++i)
        carry(200 + (i / 4 % 2 ? 4 - i % 4 : i % 4) * 40, 100);
    const bool wrapped = app.settings.wearPercent == 0;
    app.settings.wearPercent = worn;
    fprintf(report, "shake_at_full_mends=%d\n", wrapped);
    pass = pass && wrapped;
    app.sizing = false;
    resetSettings();
    fprintf(report, "steady_no_wear=%d\nwear_after_shaking=%d\nrepaired_by_reset=%d\n", steady, worn,
        app.settings.wearPercent == 0);
    pass = pass && steady && worn > 0 && app.settings.wearPercent == 0;
    chooseUnit(L"");
    // Closing switches the set off first: the window is still there part way, and gone after.
    beginExit();
    run(700);
    const bool switching = IsWindow(app.hwnd) && !app.powered;
    run(DWORD(crt::kPowerOffSeconds * 1000));
    const bool closed = !IsWindow(app.hwnd);
    fprintf(report, "switches_off_before_closing=%d\nthen_closes=%d\n", switching, closed);
    pass = pass && switching && closed;
    fprintf(report, "about_card_shown=%d\n", aboutUp);
    fprintf(report, "yellow_frame_at_first=%.2f\nyellow_frame_later=%.2f\n", shown, later);
    fprintf(report, "unit_chosen=%d\nreloaded_on_save=%d\nbroken_file_keeps_picture=%d\nbuilt_in_again=%d\nresult=%s\n",
        chosen, reloaded, kept, builtIn, pass ? "PASS" : "FAIL");
    fclose(report);
    return pass ? 0 : 1;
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

// A small window behind the overlay that changes every so many screen refreshes, so that there
// is a new frame to capture, as with a game (1) or a video at half the rate (2). The two greys
// are close: it is not seen to flash.
void changeSource(RECT at, int every, const std::atomic<bool>& stop)
{
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"crt-me.bench-source";
    RegisterClassExW(&wc);
    HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"",
        WS_POPUP | WS_VISIBLE, at.left, at.top, at.right - at.left, at.bottom - at.top, nullptr, nullptr,
        wc.hInstance, nullptr);
    if (!window)
        return;
    SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    HBRUSH brushes[]{CreateSolidBrush(RGB(100, 100, 100)), CreateSolidBrush(RGB(104, 104, 104))};
    for (int i = 0; !stop; ++i) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        HDC dc = GetDC(window);
        RECT client;
        GetClientRect(window, &client);
        FillRect(dc, &client, brushes[i & 1]);
        ReleaseDC(window, dc);
        for (int refresh = 0; refresh < every; ++refresh)
            DwmFlush();
    }
    for (HBRUSH brush : brushes)
        DeleteObject(brush);
    DestroyWindow(window);
}

double processCpuSeconds()
{
    FILETIME created, exited, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    auto value = [](FILETIME t) { return double((ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime) * 1e-7; };
    return value(kernel) + value(user);
}

// "median / 95th percentile" in milliseconds of one stage, over the frames that reached the screen.
template <class Stage>
std::string spread(const std::vector<Sample>& samples, Stage stage)
{
    std::vector<double> ms;
    for (const Sample& sample : samples)
        if (sample.shown > 0)
            ms.push_back(1000.0 * stage(sample));
    if (ms.empty())
        return "no data";
    std::sort(ms.begin(), ms.end());
    double total = 0;
    for (double value : ms)
        total += value;
    char text[96];
    sprintf_s(text, "%6.2f / %6.2f  mean %6.2f  (%zu frames)", ms[ms.size() / 2], ms[ms.size() * 95 / 100],
        total / double(ms.size()), ms.size());
    return text;
}

// Measures what the overlay costs and how late it is: crt-me --bench report.txt
int benchTest(const std::wstring& reportPath)
{
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
        return 2;
    run(5000); // past the warm-up and the controls shown at start

    struct Mode {
        const char* name;
        crt::Connection connection;
        crt::Condition condition;
    };
    const Mode modes[]{{"default (composite, typical set)", crt::Connection::Composite, crt::Condition::Typical},
        {"RGB, faultless set", crt::Connection::Rgb, crt::Condition::Ideal}};
    const crt::Settings defaults = app.settings;

    RECT overlay;
    GetWindowRect(app.hwnd, &overlay);
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(app.monitor, &monitor);
    DEVMODEW display{};
    display.dmSize = sizeof(display);
    EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &display);
    fprintf(report, "display %ld x %ld at %lu Hz, overlay %ld x %ld\n\n",
        monitor.rcMonitor.right - monitor.rcMonitor.left, monitor.rcMonitor.bottom - monitor.rcMonitor.top,
        display.dmDisplayFrequency, overlay.right - overlay.left, overlay.bottom - overlay.top);

    fprintf(report, "Live. Times are median / 95th percentile in ms. Windows stamps a captured frame with the\n"
        "time it is due on screen, so the app can get it early: a negative first stage.\n");
    for (const Mode& mode : modes) {
        for (const int every : {1, 2, 0}) { // 0: nothing on the screen changes
            const bool moving = every != 0;
            app.settings = defaults;
            app.settings.connection = mode.connection;
            app.settings.condition = mode.condition;
            std::atomic<bool> stop{false};
            RECT patch = overlay;
            InflateRect(&patch, -(overlay.right - overlay.left) / 4, -(overlay.bottom - overlay.top) / 4);
            std::thread source;
            if (moving)
                source = std::thread(changeSource, patch, every, std::cref(stop));
            redraw();
            run(1500);
            app.samples.clear();
            app.draws = 0;
            const int framesBefore = app.frames;
            const double start = seconds(), cpu = processCpuSeconds();
            app.measuring = true;
            run(12000);
            app.measuring = false;
            const double length = seconds() - start, busy = processCpuSeconds() - cpu;
            stop = true;
            if (source.joinable())
                source.join();

            fprintf(report, "\n%s, screen %s\n", mode.name,
                every == 1 ? "changing every refresh" : every == 2 ? "changing every other refresh" : "left alone");
            fprintf(report, "  captured %.1f/s, drawn %.1f/s, CPU %.1f%% of one core\n",
                (app.frames - framesBefore) / length, app.draws / length, 100.0 * busy / length);
            if (!moving)
                continue;
            const auto& s = app.samples;
            fprintf(report, "  reaches the app    %s\n", spread(s, [](const Sample& a) { return a.arrived - a.captured; }).c_str());
            fprintf(report, "  wait before draw   %s\n", spread(s, [](const Sample& a) { return a.drawStart - a.arrived; }).c_str());
            fprintf(report, "  draw (CPU)         %s\n", spread(s, [](const Sample& a) { return a.drawEnd - a.drawStart; }).c_str());
            fprintf(report, "  present to screen  %s\n", spread(s, [](const Sample& a) { return a.shown - a.drawEnd; }).c_str());
            fprintf(report, "  behind the screen  %s\n", spread(s, [](const Sample& a) { return a.shown - a.captured; }).c_str());
        }
    }

    PROCESS_MEMORY_COUNTERS memory{};
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    fprintf(report, "\nmemory: %.0f MB working set, %.0f MB video\n", memory.WorkingSetSize / 1048576.0,
        app.renderer.videoMemoryBytes() / 1048576.0);

    fprintf(report, "\nGPU ms per frame, off screen:\n");
    struct Case {
        const char* name;
        crt::Standard standard;
        crt::Connection connection;
        int height;
    };
    const Case cases[]{{"PAL composite (default)", crt::Standard::Pal, crt::Connection::Composite, 288},
        {"PAL aerial", crt::Standard::Pal, crt::Connection::Rf, 288},
        {"NTSC composite", crt::Standard::Ntsc, crt::Connection::Composite, 240},
        {"RGB", crt::Standard::Pal, crt::Connection::Rgb, 288}};
    for (const Case& c : cases) {
        crt::Settings settings = defaults;
        settings.standard = c.standard;
        settings.connection = c.connection;
        settings.signalHeight = c.height;
        fprintf(report, "  %-26s", c.name);
        for (const UINT height : {864u, 1440u}) {
            View view;
            view.cropSize[0] = app.renderer.sourceWidth();
            view.cropSize[1] = app.renderer.sourceHeight();
            double gpu = 0;
            app.renderer.drawImage(height * 4 / 3, height, view, app.tube, settings, gpu);
            fprintf(report, "  %u x %u: %5.2f", height * 4 / 3, height, gpu);
        }
        fprintf(report, "\n");
    }
    fclose(report);
    return 0;
}

// Clicks and drags a frame with the real mouse while another window has the keyboard.
void clickAndDrag(FILE* report, const char* name, HWND frame, POINT at, HWND other)
{
    SetForegroundWindow(other);
    run(300);
    const bool hadFocus = GetForegroundWindow() == other;
    RECT before, after;
    GetWindowRect(frame, &before);
    SetCursorPos(at.x, at.y);
    run(100);
    sendLeftButton(true);
    run(200);
    const bool keptOnPress = GetForegroundWindow() == other;
    for (int i = 1; i <= 8; ++i) {
        SetCursorPos(at.x + i * 5, at.y + i * 4);
        run(30);
    }
    sendLeftButton(false);
    run(500);
    GetWindowRect(frame, &after);
    fprintf(report, "%s: other_had_focus=%d focus_kept_on_press=%d focus_kept_after_drag=%d moved=%ld,%ld resized=%ld,%ld selected=%d\n", name,
        hadFocus ? 1 : 0,
        keptOnPress ? 1 : 0, GetForegroundWindow() == other ? 1 : 0, after.left - before.left,
        after.top - before.top, (after.right - after.left) - (before.right - before.left),
        (after.bottom - after.top) - (before.bottom - before.top), app.selected ? 1 : 0);
}

// Selects a separate output and reports what the windows around it did. Uses no mouse or keys.
int dimTest(const std::wstring& reportPath)
{
    run(3000);
    setSeparateFrames(true);
    run(500);
    const HWND before = GetForegroundWindow();
    selectOutput();
    run(1000);
    const bool focusKept = GetForegroundWindow() == before && before != app.hwnd;
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
        return 2;
    BYTE alpha = 0;
    DWORD affinity = 0;
    auto opacity = [&alpha](HWND window) {
        alpha = 0;
        GetLayeredWindowAttributes(window, nullptr, &alpha, nullptr);
        return int(alpha);
    };
    fprintf(report, "output_selected=%d focus_left_alone=%d\n", app.selected ? 1 : 0, focusKept ? 1 : 0);
    fprintf(report, "dim_shown=%d\n", app.dim && IsWindowVisible(app.dim) ? 1 : 0);
    if (app.dim) {
        GetWindowDisplayAffinity(app.dim, &affinity);
        fprintf(report, "dim_opacity=%d excluded_from_capture=%d\n", opacity(app.dim),
            affinity == WDA_EXCLUDEFROMCAPTURE ? 1 : 0);
        fprintf(report, "dim_directly_behind_output=%d\n", GetWindow(app.hwnd, GW_HWNDNEXT) == app.dim ? 1 : 0);
    }
    fprintf(report, "green_frame_opacity=%d output_frame_percent=%d\n", opacity(app.source.hwnd()), int(app.outputFrame * 100));
    app.selected = false; // as Esc or a click elsewhere would
    run(1000);
    fprintf(report, "after_deselect_dim_shown=%d output_topmost=%d output_frame_percent=%d\n",
        app.dim && IsWindowVisible(app.dim) ? 1 : 0,
        (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? 1 : 0, int(app.outputFrame * 100));
    setSeparateFrames(false);
    run(500);
    setSeparateFrames(true);
    run(500);
    HWND other = CreateWindowExW(0, L"STATIC", L"focus test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 320, 200,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    POINT cursor{};
    GetCursorPos(&cursor);
    RECT output, source;
    GetWindowRect(app.hwnd, &output);
    GetWindowRect(app.source.hwnd(), &source);
    clickAndDrag(report, "output", app.hwnd,
        {(output.left + output.right) / 2, (output.top + output.bottom) / 2}, other);
    app.selected = false; // a selected output hides the green frame
    run(300);
    clickAndDrag(report, "green_frame", app.source.hwnd(),
        {(source.left + source.right) / 2, source.top + app.source.border() / 2}, other);
    GetWindowRect(app.hwnd, &output);
    clickAndDrag(report, "output_corner", app.hwnd, {output.right - 4, output.bottom - 4}, other);
    GetWindowRect(app.hwnd, &output);
    clickAndDrag(report, "output_again", app.hwnd,
        {(output.left + output.right) / 2, (output.top + output.bottom) / 2}, other);
    SetCursorPos(cursor.x, cursor.y);
    DestroyWindow(other);
    setSeparateFrames(false);
    run(500);
    setSeparateFrames(true);
    run(500);
    other = CreateWindowExW(0, L"STATIC", L"focus test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 320, 200,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetForegroundWindow(other);
    run(500);
    const bool had = GetForegroundWindow() == other;
    SetForegroundWindow(app.hwnd);
    run(500);
    fprintf(report, "activated_like_taskbar: other_had_focus=%d focus_returned=%d selected=%d\n", had ? 1 : 0,
        GetForegroundWindow() == other ? 1 : 0, app.selected ? 1 : 0);
    fprintf(report, "taskbar_counts_as_application=%d\n",
        isApplication(FindWindowW(L"Shell_TrayWnd", nullptr)) ? 1 : 0);
    HWND snapped = CreateWindowExW(0, L"STATIC", L"snapped app", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 380, 40, 320, 200,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    app.source.attach(snapped);
    auto check = [&](const char* name, auto act) {
        SetForegroundWindow(other);
        run(500);
        const bool otherFirst = GetForegroundWindow() == other;
        act();
        run(500);
        fprintf(report, "%s: other_had_focus=%d snapped_app_has_focus=%d selected=%d\n", name, otherFirst ? 1 : 0,
            GetForegroundWindow() == snapped ? 1 : 0, app.selected ? 1 : 0);
    };
    check("snapped_click_output", [&] {
        GetCursorPos(&cursor);
        GetWindowRect(app.hwnd, &output);
        SetCursorPos((output.left + output.right) / 2, (output.top + output.bottom) / 2);
        run(100);
        sendLeftButton(true);
        run(150);
        sendLeftButton(false);
        SetCursorPos(cursor.x, cursor.y);
    });
    check("snapped_activate_like_taskbar", [&] { SetForegroundWindow(app.hwnd); });
    DestroyWindow(snapped);
    DestroyWindow(other);
    setSeparateFrames(false);
    run(500);
    fprintf(report, "single_frame_topmost=%d\n", (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? 1 : 0);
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
    fprintf(report, "shift_snap_output_detail: %s\n", snapNote.c_str());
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
    bool about = false, framed = false; // framed: with the yellow frame and close button
    std::wstring caption;
    Unit unit; // the built-in set unless --unit names a file
    bool snow = false;
    std::wstring corner;
    int hovered = 0;
    for (int i = 6; i < argc; ++i) {
        const std::wstring option = argv[i];
        if (option == L"--boost") settings.brightnessBoost = true;
        else if (option == L"--no-boost") settings.brightnessBoost = false;
        else if (option == L"--exact-mask") settings.exactMask = true;
        else if (option == L"--about") about = true;
        else if (option == L"--no-soft-edge") settings.softEdge = false;
        else if (option == L"--no-saturation") settings.saturation = false;
        else if (option == L"--no-scatter") settings.scatter = false;
        else if (option == L"--no-doming") settings.doming = false;
        else if (option == L"--no-tail") settings.faintTail = false;
        else if (option == L"--grain") settings.grain = true;
        else if (option == L"--burn-in") settings.burnIn = true;
        else if (option == L"--frame") framed = true;
        else if (option == L"--hover" && i + 1 < argc)
            hovered = _wtoi(argv[++i]); // with --frame, the button to name: 1 is close
        else if (option == L"--readout")
            corner = L"FPS 60\nLatency 12.3 ms"; // made-up figures, to see the lettering
        else if (option == L"--snow")
            snow = true; // as just after the input is changed
        else if (option == L"--caption" && i + 1 < argc) {
            caption = argv[++i];
            std::replace(caption.begin(), caption.end(), L'|', L'\n'); // further lines
        }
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
            else if (name == L"native") settings.standard = crt::Standard::Native;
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
        else if (option == L"--no-trails") settings.trails = false;
        else if (option == L"--rolling") settings.rollingScan = true;
        else if (option == L"--power-on" && i + 1 < argc) power = crt::poweringOn(_wtof(argv[++i]));
        else if (option == L"--power-off" && i + 1 < argc) power = crt::poweringOff(_wtof(argv[++i]));
        else if (option == L"--after" && i + 1 < argc) previous = argv[++i];
        else if (option == L"--flat") settings.curved = false;
        else if (option == L"--no-halation") settings.halation = false;
        else if (option == L"--room" && i + 1 < argc) settings.room = _wtoi(argv[++i]);
        else if (option == L"--signal" && i + 1 < argc) across = _wtoi(argv[++i]);
        else if (option == L"--unit" && i + 1 < argc) {
            std::wstring error;
            if (!readUnit(argv[++i], unit, error)) {
                fwprintf(stderr, L"%ls: %ls\n", argv[i], error.c_str());
                return 2;
            }
        }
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
    view.snow = snow ? 1.0f : 0.0f;
    view.cropSize[0] = float(input.width);
    view.cropSize[1] = float(input.height);
    if (about) {
        const int cardAcross = settings.signalWidth <= 410 ? std::max(settings.signalWidth, 256) : 320;
        renderer.setCard(drawAboutCard(cardAcross, settings.signalHeight, L"Ctrl+Alt+L"), UINT(cardAcross), UINT(settings.signalHeight));
        view.card = true;
        view.cropSize[0] = float(cardAcross);
        view.cropSize[1] = float(settings.signalHeight);
    }
    if (unit.tube.fit == crt::Fit::Match && !about)
        unit.tube.widthMm = unit.tube.heightMm * view.cropSize[0] / view.cropSize[1];
    keepProportions(view, view.cropSize[0] / view.cropSize[1], unit.tube);
    view.field = field;
    view.power = power;
    view.separateFrames = framed;
    view.buttons = framed ? 1.0f : 0.0f;
    if (!caption.empty() || !corner.empty()) {
        const int wide = settings.signalWidth <= 410 ? std::max(settings.signalWidth, 256) : 320;
        renderer.setCaption(drawCaption(wide, settings.signalHeight, caption, corner), UINT(wide), UINT(settings.signalHeight));
        view.caption = true;
    }
    view.time = double(field) / crt::signalFor(settings.standard).fieldsPerSecond;
    double gpuMs = 0;
    // --after: one field of another picture first, then this one a field later.
    if (!previous.empty()) {
        const Image before = loadImage(previous);
        renderer.setSourcePixels(before.bgra, before.width, before.height);
        View earlier = view;
        earlier.cropSize[0] = float(before.width);
        earlier.cropSize[1] = float(before.height);
        const Signalled then = signalled(earlier, unit.tube, settings);
        renderer.drawImage(UINT(width), UINT(height), earlier, then.tube, then.settings, gpuMs, true);
        renderer.setSourcePixels(input.bgra, input.width, input.height);
        view.seconds = 1.0 / crt::signalFor(settings.standard).fieldsPerSecond;
    }
    Image output{UINT(width), UINT(height), {}};
    if (view.buttons > 0 && hovered > 0 && hovered <= kFullButton)
        nameButton(renderer, view, Button(hovered), int(output.width), view.uiScale);
    const Signalled as = signalled(view, unit.tube, settings);
    output.bgra = renderer.drawImage(output.width, output.height, view, as.tube, as.settings, gpuMs,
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
    HWND named = nullptr;
    const auto content = snapTargetAt(inside, &named);
    const auto whole = snapTargetAt(title);
    DestroyWindow(window);

    const bool contentOk = content && EqualRect(&*content, &client) && named == window;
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
    const std::wstring benchPath = (argc == 3 && std::wstring(argv[1]) == L"--bench") ? argv[2] : L"";
    const std::wstring dimPath = (argc == 3 && std::wstring(argv[1]) == L"--dimtest") ? argv[2] : L"";
    const std::wstring unitPath = (argc == 3 && std::wstring(argv[1]) == L"--unittest") ? argv[2] : L"";
    LocalFree(argv);
    const bool testing = !reportPath.empty();

    HANDLE single = CreateMutexW(nullptr, FALSE, L"crt-me.single-instance");
    // The timing and unit tests may run beside a copy in use.
    if (GetLastError() == ERROR_ALREADY_EXISTS && perfPath.empty() && unitPath.empty())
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
        createDim(instance);
        app.shadow.create(instance);
        app.ready = true;
        // For hiding the pointer while locked. Shown at once, in case a copy that died left it hidden.
        if (MagInitialize())
            MagShowSystemCursor(TRUE);
        SetUnhandledExceptionFilter([](EXCEPTION_POINTERS*) -> LONG {
            MagShowSystemCursor(TRUE);
            return EXCEPTION_CONTINUE_SEARCH;
        });
        // The set warms up as the program starts; the tests begin with it warm.
        const bool warm = testing || !dimPath.empty() || !benchPath.empty() || !unitPath.empty() || !perfPath.empty();
        app.switchedAt = seconds() - (warm ? crt::kPowerOnSeconds : 0.0);
        followMonitor();
        ShowWindow(app.hwnd, SW_SHOWNA);

        // Test runs start from the defaults and leave the file alone.
        if (reportPath.empty() && perfPath.empty() && benchPath.empty() && dimPath.empty()
            && unitPath.empty())
            restoreState();

        app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        trayIcon(NIM_ADD);
        RegisterHotKey(app.hwnd, kHotkeyEdit, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'C');
        registerLockHotkey(); // after the settings have been read
        app.introUntil = GetTickCount64() + kIntroMs;
        SetTimer(app.hwnd, kHoverTimer, 30, nullptr);

        int code = 0;
        if (!dimPath.empty()) {
            code = dimTest(dimPath);
            DestroyWindow(app.hwnd);
        } else if (!benchPath.empty()) {
            code = benchTest(benchPath);
            DestroyWindow(app.hwnd);
        } else if (!unitPath.empty()) {
            code = unitTest(unitPath);
            DestroyWindow(app.hwnd);
        } else if (!perfPath.empty()) {
            code = perfTest(perfPath);
            DestroyWindow(app.hwnd);
        } else if (testing) {
            code = selfTest(reportPath);
            DestroyWindow(app.hwnd);
        } else {
            showStartup();
            run(INFINITE);
        }
        app.ready = false;
        hidePointer(false);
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
