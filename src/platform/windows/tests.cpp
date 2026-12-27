// The checks and measurements run from the command line.
#include "platform/windows/app.h"
#include "core/chroma.h"

namespace crt::overlay
{

namespace
{

void sendLeftButton(bool down)
{
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? (swapped ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN) : (swapped ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP);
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
    {
        return false;
    }
    sendLeftButton(true);
    Sleep(100);
    if (shift)
    {
        sendShift(true);
    }
    Sleep(50);
    for (int step = 1; step <= 10; ++step)
    {
        SetCursorPos(from.x + dx * step / 10, from.y + dy * step / 10);
        Sleep(30);
    }
    sendLeftButton(false);
    Sleep(400);
    if (shift)
    {
        sendShift(false);
    }
    return true;
}

// Moves by the grip, then widens by the right edge, without the hotkey.
void dragTest(bool& moved, bool& resized)
{
    std::atomic<bool> done = false;
    std::thread mouse(
        [&]
        {
            POINT original;
            GetCursorPos(&original);
            RECT before, after;

            GetWindowRect(app.hwnd, &before);
            const POINT grip{(before.left + before.right) / 2, before.top + scaled((kGripTop + kGripBottom) / 2)};
            const bool gripped = drag(app.hwnd, grip, -80, 50);
            GetWindowRect(app.hwnd, &after);
            moved = gripped && std::abs(after.left - before.left + 80) <= 2 && std::abs(after.top - before.top - 50) <= 2 &&
                    after.right - after.left == before.right - before.left;

            GetWindowRect(app.hwnd, &before);
            const POINT edge{before.right - scaled(kGrabBand) / 2, (before.top + before.bottom) / 2};
            const bool grabbed = drag(app.hwnd, edge, 80, 0);
            GetWindowRect(app.hwnd, &after);
            const int width = after.right - after.left;
            resized = grabbed && std::abs(width - (before.right - before.left) - 80) <= 2 && std::abs(after.bottom - after.top - MulDiv(width, 3, 4)) <= 1;

            SetCursorPos(original.x, original.y);
            done = true;
        });
    // Keep pumping: the drags are handled on this thread.
    while (!done)
    {
        run(100);
    }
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
    std::thread mouse(
        [&]
        {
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
    {
        run(100);
    }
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
    {
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    unsigned state = 1;
    for (int y = 0; y < 200; ++y)
    {
        for (int x = 0; x < 240; ++x)
        {
            state = state * 1103515245u + 12345u;
            SetDCBrushColor(dc, (state & 0x10000) ? RGB(230, 230, 230) : RGB(30, 60, 90));
            const RECT cell{x * 4, y * 4, x * 4 + 4, y * 4 + 4};
            FillRect(dc, &cell, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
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
    HWND target = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"snap test", WS_OVERLAPPEDWINDOW, 200, 200, frame.right - frame.left,
                                  frame.bottom - frame.top, nullptr, nullptr, instance, nullptr);
    if (!target)
    {
        return;
    }
    ShowWindow(target, SW_SHOWNOACTIVATE);
    RECT client;
    GetClientRect(target, &client);
    MapWindowPoints(target, nullptr, reinterpret_cast<POINT*>(&client), 2);
    const POINT middle{(client.left + client.right) / 2, (client.top + client.bottom) / 2};

    auto dragOnto = [&](HWND window, POINT from)
    {
        std::atomic<bool> done = false;
        bool dragged = false;
        std::thread mouse(
            [&]
            {
                POINT original;
                GetCursorPos(&original);
                dragged = drag(window, from, middle.x - from.x, middle.y - from.y, true);
                SetCursorPos(original.x, original.y);
                done = true;
            });
        while (!done)
        {
            run(100);
        }
        mouse.join();
        return dragged;
    };

    SetWindowPos(app.hwnd, HWND_TOPMOST, 1800, 300, 640, 480, SWP_NOACTIVATE);
    run(500);
    RECT output;
    GetWindowRect(app.hwnd, &output);
    bool dragged = dragOnto(app.hwnd, {(output.left + output.right) / 2, output.top + scaled((kGripTop + kGripBottom) / 2)});
    GetWindowRect(app.hwnd, &output);
    outputSnapped = dragged && EqualRect(&output, &client);
    snapNote = "dragged=" + std::to_string(dragged) + " output=" + std::to_string(output.left) + "," + std::to_string(output.top) + " " +
               std::to_string(output.right - output.left) + "x" + std::to_string(output.bottom - output.top) + " wanted=" + std::to_string(client.left) + "," +
               std::to_string(client.top) + " " + std::to_string(client.right - client.left) + "x" + std::to_string(client.bottom - client.top);

    // Move the output clear, then do the same with the green frame.
    SetWindowPos(app.hwnd, nullptr, 2400, 900, 400, 300, SWP_NOZORDER | SWP_NOACTIVATE);
    setSeparateFrames(true);
    app.source.place(1800, 300, 1);
    run(500);
    RECT before = app.source.sourceRect();
    dragged = dragOnto(app.source.hwnd(), {(before.left + before.right) / 2, before.top - app.source.border() / 2});
    const RECT source = app.source.sourceRect();
    sourceSnapped = dragged && EqualRect(&source, &client);
    pixelsMatched = app.detectedScale == 4 && app.settings.signalWidth == 240 && app.settings.signalHeight == 200;
    forgetDetection();
    setSeparateFrames(false);
    DestroyWindow(target);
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
    HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP | WS_VISIBLE, at.left, at.top,
                                  at.right - at.left, at.bottom - at.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window)
    {
        return;
    }
    SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    HBRUSH brushes[]{CreateSolidBrush(RGB(100, 100, 100)), CreateSolidBrush(RGB(104, 104, 104))};
    for (int i = 0; !stop; ++i)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            DispatchMessageW(&msg);
        }
        HDC dc = GetDC(window);
        RECT client;
        GetClientRect(window, &client);
        FillRect(dc, &client, brushes[i & 1]);
        ReleaseDC(window, dc);
        for (int refresh = 0; refresh < every; ++refresh)
        {
            DwmFlush();
        }
    }
    for (HBRUSH brush : brushes)
    {
        DeleteObject(brush);
    }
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
template <class Stage> std::string spread(const std::vector<Sample>& samples, Stage stage)
{
    std::vector<double> ms;
    for (const Sample& sample : samples)
    {
        if (sample.shown > 0)
        {
            ms.push_back(1000.0 * stage(sample));
        }
    }
    if (ms.empty())
    {
        return "no data";
    }
    std::sort(ms.begin(), ms.end());
    double total = 0;
    for (double value : ms)
    {
        total += value;
    }
    char text[96];
    sprintf_s(text, "%6.2f / %6.2f  mean %6.2f  (%zu frames)", ms[ms.size() / 2], ms[ms.size() * 95 / 100], total / double(ms.size()), ms.size());
    return text;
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
    for (int i = 1; i <= 8; ++i)
    {
        SetCursorPos(at.x + i * 5, at.y + i * 4);
        run(30);
    }
    sendLeftButton(false);
    run(500);
    GetWindowRect(frame, &after);
    fprintf(report, "%s: other_had_focus=%d focus_kept_on_press=%d focus_kept_after_drag=%d moved=%ld,%ld resized=%ld,%ld selected=%d\n", name,
            hadFocus ? 1 : 0, keptOnPress ? 1 : 0, GetForegroundWindow() == other ? 1 : 0, after.left - before.left, after.top - before.top,
            (after.right - after.left) - (before.right - before.left), (after.bottom - after.top) - (before.bottom - before.top), app.selected ? 1 : 0);
}

} // namespace

// Checks that a saved unit file is taken up while the program runs, and that a broken one is
// not. Touches neither mouse nor keyboard: crt-me --unittest report.txt
int unitTest(const std::wstring& reportPath)
{
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
    {
        return 2;
    }
    const std::wstring file = L"zz-unit-test.json";
    const std::filesystem::path path = unitsFolder() / file;
    auto write = [&path](const char* text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; };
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
    chooseUnit(kGenericUnit);
    const bool genericAgain = app.tube.mask == crt::Mask::Slot;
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
    // With true size off, a double-click fills the screen in the same shape; another puts it back.
    // (With it on, the set stays its real size: see true_size_full_screen below.)
    const bool trueSizeWas = app.trueSize;
    app.trueSize = false;
    RECT before, full, back;
    GetWindowRect(app.hwnd, &before);
    toggleFullscreen();
    GetWindowRect(app.hwnd, &full);
    toggleFullscreen();
    GetWindowRect(app.hwnd, &back);
    app.trueSize = trueSizeWas;
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromRect(&full, MONITOR_DEFAULTTONEAREST), &info);
    const bool filled =
        full.bottom - full.top == info.rcMonitor.bottom - info.rcMonitor.top || full.right - full.left == info.rcMonitor.right - info.rcMonitor.left;
    const bool restored = EqualRect(&before, &back) != FALSE;
    fprintf(report, "fills_screen=%d\nrestored=%d\n", filled, restored);
    bool pass = chosen && reloaded && kept && genericAgain && shown == 1.0f && later == 0.0f && aboutUp && filled && restored;
    // A matching set takes the shape of the source: the green frame's with separate frames, and
    // otherwise whatever the window is made. The generic set puts the window back to 4:3.
    auto shapeNow = []
    {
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
    chooseUnit(kGenericUnit);
    const bool narrow = std::abs(shapeNow() - 4.0 / 3.0) < 0.01;
    fprintf(report, "follows_green_frame=%d\nfollows_window=%d\nshape_restored=%d\n", wide && tall, free, narrow);
    pass = pass && wide && tall && free && narrow;
    // The monitor button goes through every set and comes round to the generic one, naming each.
    int sets = 0;
    do
    {
        nextUnit();
        ++sets;
    } while (app.unitFile != kGenericUnit && sets < 50);
    const bool named = app.captionUntil != 0;
    run(2600);
    const bool cycled = sets == 19 && app.tube.mask == crt::Mask::Slot && named && app.captionUntil == 0;
    fprintf(report, "sets_cycled=%d\ncycle_and_name=%d\n", sets, cycled);
    pass = pass && cycled;
    // Reset puts changed settings and the default set back.
    app.settings.room = 2;
    app.lockAspect = false;
    resetSettings();
    run(100);
    const bool reset = app.settings.room == 0 && app.lockAspect && !app.separateFrames && app.unitFile == kDefaultUnit;
    chooseUnit(kGenericUnit); // what follows is about a set that keeps its shape
    fprintf(report, "reset_to_default=%d\n", reset);
    pass = pass && reset;
    // Full screen and left alone, the surround goes black; a moment's movement brings it back.
    toggleFullscreen();
    app.introUntil = 0;
    app.cursorMoved = 0;
    run(5000);
    const bool blacked = app.dimNow == float(app.fullDimPercent) && IsWindowVisible(app.dim);
    // So is the frame when the pointer is left at the screen's edge.
    POINT pointerWas{};
    GetCursorPos(&pointerWas);
    RECT screenful;
    GetWindowRect(app.hwnd, &screenful);
    app.ignorePointer = false;
    SetCursorPos(screenful.left + 2, (screenful.top + screenful.bottom) / 2);
    run(5000);
    const bool fadesAtEdge = app.outputFrame == 0 && app.outline == 0;
    // The magnifying glass lies under the pointer only while it is out.
    SetCursorPos((screenful.left + screenful.right) / 2, (screenful.top + screenful.bottom) / 2);
    app.magnify = true;
    run(300);
    const bool magnified = app.lens[2] > 0 && app.lens[0] == float((screenful.right - screenful.left) / 2);
    app.magnify = false;
    run(300);
    const bool put = app.lens[2] == 0;
    app.ignorePointer = true;
    SetCursorPos(pointerWas.x, pointerWas.y);
    fprintf(report, "fades_with_pointer_at_edge=%d\nmagnifier_follows=%d\n", fadesAtEdge, magnified && put);
    pass = pass && fadesAtEdge && magnified && put;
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
    const bool stays = EqualRect(&wasFull, &isNow) && IsWindowVisible(app.dim) && app.dimNow == float(app.fullDimPercent) &&
                       (GetWindowLongPtrW(app.dim, GWL_EXSTYLE) & WS_EX_TRANSPARENT);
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
    const bool locked = (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) && (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) &&
                        app.outputFrame == 0 && !IsWindowVisible(app.source.hwnd()) && !app.selected;
    setLocked(false);
    run(300);
    const bool unlocked = !(GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) && IsWindowVisible(app.source.hwnd());
    setSeparateFrames(false);
    unsigned modifiers = 0, key = 0;
    const bool parsed = parseHotkey(L"ctrl+shift+F12", modifiers, key) && key == VK_F12 && !parseHotkey(L"S", modifiers, key) &&
                        !parseHotkey(L"Shift+S", modifiers, key) && !parseHotkey(L"Ctrl+", modifiers, key);
    fprintf(report, "locks=%d\nunlocks=%d\nhotkeys_parse=%d\n", locked, unlocked, parsed);
    pass = pass && locked && unlocked && parsed;
    // The cable button goes round the inputs of the set in use, and no others.
    pickUnit(kGenericUnit);
    app.settings.connection = crt::Connection::Rgb;
    int seen = 0;
    for (int i = 0; i < 4; ++i)
    {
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
    pickUnit(kGenericUnit);
    setStandard(crt::Standard::Pal);
    pickUnit(L"sony-kv-13tr28.json");
    const bool forced = app.settings.standard == crt::Standard::Ntsc;
    nextSignal();
    const bool only = app.settings.standard == crt::Standard::Ntsc;
    pickUnit(kGenericUnit);
    const bool standardBack = app.settings.standard == crt::Standard::Pal;
    int met = 0;
    for (int i = 0; i < 4; ++i)
    {
        nextSignal();
        met |= 1 << int(app.settings.standard);
    }
    fprintf(report, "signals_limited=%d\nsignals_cycle=%d\n", forced && only && standardBack, met == 15);
    pass = pass && forced && only && standardBack && met == 15;
    // Changing the input brings static; leaving it alone does not.
    pickUnit(kGenericUnit);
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
    // The test card stands in for the source, and follows the signal.
    menuCommand(kMenuTestCard);
    menuCommand(kMenuPal);
    run(100);
    const bool palCard = app.testCardHeld[0] > 0 && app.testCardHeld[2] == 0;
    menuCommand(kMenuNtsc);
    run(100);
    const bool ntscCard = app.testCardHeld[2] == 1;
    menuCommand(kMenuTestCard);
    fprintf(report, "test_card_follows_signal=%d\n", palCard && ntscCard);
    pass = pass && palCard && ntscCard;
    // The colour filters pass flat colour unchanged and deliver it late by what was asked.
    bool late = true;
    for (const crt::ColourCircuit& circuit : crt::kColourCircuits)
    {
        const double sampleHz = crt::signalFor(crt::Standard::Pal).sampleHz();
        const crt::ChromaTaps taps = crt::chromaTaps(circuit, sampleHz);
        double sum = 0, centre = 0;
        for (int i = 0; i < taps.count; ++i)
        {
            sum += taps.weight[i];
            centre += double(taps.first + i) * taps.weight[i];
        }
        late = late && std::abs(sum - 1) < 1e-4 && std::abs(centre + circuit.lateSeconds * sampleHz) < 0.3;
    }
    fprintf(report, "colour_filter_delay=%d\n", late);
    pass = pass && late;
    // Picking the default set switches to RGB and Native, and leaving it puts both back.
    pickUnit(kGenericUnit);
    app.settings.standard = crt::Standard::C64Pal;
    app.settings.connection = crt::Connection::Composite;
    pickUnit(kDefaultUnit);
    const bool toRgb = app.settings.connection == crt::Connection::Rgb && app.settings.standard == crt::Standard::Native;
    pickUnit(kGenericUnit);
    const bool putBack = app.settings.connection == crt::Connection::Composite && app.settings.standard == crt::Standard::C64Pal;
    app.settings.standard = crt::Standard::Pal;
    fprintf(report, "default_picks_rgb=%d\ninput_put_back=%d\n", toRgb, putBack);
    pass = pass && toRgb && putBack;
    // Shaking wears the set; carrying it steadily across does not; a reset mends it. The window
    // is really moved, as if dragged.
    auto carry = [](int x, int y) { SetWindowPos(app.hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); };
    app.sizing = true;
    app.shake = {};
    for (int i = 0; i < 30; ++i)
    {
        carry(100 + i * 20, 100);
    }
    const bool steady = app.settings.wearPercent == 0;
    for (int i = 0; i < 24; ++i)
    {
        carry(200 + (i / 4 % 2 ? 4 - i % 4 : i % 4) * 40, 100);
    }
    const int worn = app.settings.wearPercent;
    const bool knocked = app.disturbance > 0.005f && seconds() - app.disturbedAt < 0.2;
    fprintf(report, "moving_disturbs=%d\n", knocked);
    pass = pass && knocked;
    // At the most, the next shake mends it.
    app.settings.wearPercent = 100;
    app.shake = {};
    for (int i = 0; i < 40 && app.settings.wearPercent == 100; ++i)
    {
        carry(200 + (i / 4 % 2 ? 4 - i % 4 : i % 4) * 40, 100);
    }
    const bool wrapped = app.settings.wearPercent == 0;
    app.settings.wearPercent = worn;
    fprintf(report, "shake_at_full_mends=%d\n", wrapped);
    pass = pass && wrapped;
    app.sizing = false;
    resetSettings();
    fprintf(report, "steady_no_wear=%d\nwear_after_shaking=%d\nrepaired_by_reset=%d\n", steady, worn, app.settings.wearPercent == 0);
    pass = pass && steady && worn > 0 && app.settings.wearPercent == 0;
    // The Default set is as large as its own window on the monitor, and follows it when resized.
    app.monitorWidthMm = 800;
    chooseUnit(kDefaultUnit);
    MONITORINFO mine{sizeof(mine)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &mine);
    const long longer = std::max(mine.rcMonitor.right - mine.rcMonitor.left, mine.rcMonitor.bottom - mine.rcMonitor.top);
    bool outputSized = true;
    for (const SIZE size : {SIZE{640, 480}, SIZE{900, 450}})
    {
        SetWindowPos(app.hwnd, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        matchSource();
        RECT now;
        GetWindowRect(app.hwnd, &now);
        outputSized = outputSized && (!(mine.dwFlags & MONITORINFOF_PRIMARY) || (std::abs(app.tube.widthMm - (now.right - now.left) * 800.0 / longer) < 1 &&
                                                                                 std::abs(app.tube.heightMm - (now.bottom - now.top) * 800.0 / longer) < 1));
    }
    app.monitorWidthMm = 0;
    fprintf(report, "default_output_sized=%d\n", outputSized);
    pass = pass && outputSized;
    chooseUnit(kGenericUnit);
    // True size sizes the window from the set and the monitor, and can be dropped.
    chooseUnit(L"sony-kv-13tr28.json");
    app.monitorWidthMm = 800; // so that the result does not hang on the monitor here
    app.trueSize = true;
    keepTrueSize();
    MONITORINFO desk{sizeof(desk)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &desk);
    RECT sized;
    GetWindowRect(app.hwnd, &sized);
    const long across = std::max(desk.rcMonitor.right - desk.rcMonitor.left, desk.rcMonitor.bottom - desk.rcMonitor.top);
    const bool trueSized = !(desk.dwFlags & MONITORINFOF_PRIMARY) || std::abs(sized.right - sized.left - std::lround(app.tube.widthMm * across / 800.0)) <= 1;
    // Full screen keeps that size and centres it; leaving puts it back where it was.
    SetWindowPos(app.hwnd, nullptr, desk.rcMonitor.left, desk.rcMonitor.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT windowed, centred, returned;
    GetWindowRect(app.hwnd, &windowed);
    toggleFullscreen();
    keepTrueSize();
    GetWindowRect(app.hwnd, &centred);
    const bool fullCentred = isFullScreen() && centred.right - centred.left == windowed.right - windowed.left &&
                             std::abs((centred.left + centred.right) - (desk.rcMonitor.left + desk.rcMonitor.right)) <= 2 &&
                             std::abs((centred.top + centred.bottom) - (desk.rcMonitor.top + desk.rcMonitor.bottom)) <= 2;
    toggleFullscreen();
    keepTrueSize();
    GetWindowRect(app.hwnd, &returned);
    const bool fullLeft = !isFullScreen() && EqualRect(&windowed, &returned);
    fprintf(report, "true_size_full_screen=%d\ntrue_size_windowed_again=%d\n", fullCentred, fullLeft);
    pass = pass && fullCentred && fullLeft;
    dropTrueSize();
    const bool dropped = !app.trueSize;
    app.monitorWidthMm = 0;
    fprintf(report, "true_size=%d\ntrue_size_dropped=%d\n", trueSized, dropped);
    pass = pass && trueSized && dropped;
    chooseUnit(kGenericUnit);
    // Closing switches the set off first: the window is still there part way, and gone after.
    beginExit();
    run(DWORD(crt::kPowerOffSeconds * 500)); // half way
    const bool switching = IsWindow(app.hwnd) && !app.powered;
    run(DWORD(crt::kPowerOffSeconds * 1000));
    const bool closed = !IsWindow(app.hwnd);
    fprintf(report, "switches_off_before_closing=%d\nthen_closes=%d\n", switching, closed);
    pass = pass && switching && closed;
    fprintf(report, "about_card_shown=%d\n", aboutUp);
    fprintf(report, "yellow_frame_at_first=%.2f\nyellow_frame_later=%.2f\n", shown, later);
    fprintf(report, "unit_chosen=%d\nreloaded_on_save=%d\nbroken_file_keeps_picture=%d\ngeneric_again=%d\nresult=%s\n", chosen, reloaded, kept, genericAgain,
            pass ? "PASS" : "FAIL");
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
    auto timeMoves = [&](HWND window)
    {
        RECT r;
        GetWindowRect(window, &r);
        double total = 0, worst = 0;
        for (int i = 1; i <= 120; ++i)
        {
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
    {
        return 2;
    }
    fwprintf(report, L"screenshots=%d\n%ls\n%ls\n", saved ? 1 : 0, png.c_str(), jpg.c_str());
    fprintf(report, "green_move_ms mean=%.2f worst=%.2f\n", source.first, source.second);
    fprintf(report, "yellow_move_ms mean=%.2f worst=%.2f\n", output.first, output.second);
    fclose(report);
    return 0;
}

// Measures what the overlay costs and how late it is: crt-me --bench report.txt
int benchTest(const std::wstring& reportPath)
{
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
    {
        return 2;
    }
    run(5000); // past the warm-up and the controls shown at start

    struct Mode
    {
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
    fprintf(report, "display %ld x %ld at %lu Hz, overlay %ld x %ld\n\n", monitor.rcMonitor.right - monitor.rcMonitor.left,
            monitor.rcMonitor.bottom - monitor.rcMonitor.top, display.dmDisplayFrequency, overlay.right - overlay.left, overlay.bottom - overlay.top);

    fprintf(report, "Live. Times are median / 95th percentile in ms. Windows stamps a captured frame with the\n"
                    "time it is due on screen, so the app can get it early: a negative first stage.\n");
    for (const Mode& mode : modes)
    {
        for (const int every : {1, 2, 0})
        { // 0: nothing on the screen changes
            const bool moving = every != 0;
            app.settings = defaults;
            app.settings.connection = mode.connection;
            app.settings.condition = mode.condition;
            std::atomic<bool> stop{false};
            RECT patch = overlay;
            InflateRect(&patch, -(overlay.right - overlay.left) / 4, -(overlay.bottom - overlay.top) / 4);
            std::thread source;
            if (moving)
            {
                source = std::thread(changeSource, patch, every, std::cref(stop));
            }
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
            {
                source.join();
            }

            fprintf(report, "\n%s, screen %s\n", mode.name, every == 1 ? "changing every refresh" : every == 2 ? "changing every other refresh" : "left alone");
            fprintf(report, "  captured %.1f/s, drawn %.1f/s, CPU %.1f%% of one core\n", (app.frames - framesBefore) / length, app.draws / length,
                    100.0 * busy / length);
            if (!moving)
            {
                continue;
            }
            const auto& s = app.samples;
            fprintf(report, "  reaches the app    %s\n", spread(s, [](const Sample& a) { return a.arrived - a.captured; }).c_str());
            fprintf(report, "  wait before draw   %s\n", spread(s, [](const Sample& a) { return a.drawStart - a.arrived; }).c_str());
            fprintf(report, "  draw (CPU)         %s\n", spread(s, [](const Sample& a) { return a.drawEnd - a.drawStart; }).c_str());
            static constexpr const char* kCpuNames[]{"capture", "setup", "GPU wait", "record", "submit", "present"}; // as CpuStage
            static_assert(std::size(kCpuNames) == kCpuStages);
            for (std::size_t i = 0; i < kCpuStages; ++i)
            {
                fprintf(report, "    CPU %-12s %s\n", kCpuNames[i], spread(s, [i](const Sample& a) { return a.cpu[i] / 1000; }).c_str());
            }
            fprintf(report, "  present to screen  %s\n", spread(s, [](const Sample& a) { return a.shown - a.drawEnd; }).c_str());
            fprintf(report, "  behind the screen  %s\n", spread(s, [](const Sample& a) { return a.shown - a.captured; }).c_str());
        }
    }

    PROCESS_MEMORY_COUNTERS memory{};
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    fprintf(report, "\nmemory: %.0f MB working set, %.0f MB video\n", memory.WorkingSetSize / 1048576.0, app.renderer.videoMemoryBytes() / 1048576.0);

    fprintf(report, "\nGPU ms per frame, off screen:\n");
    struct Case
    {
        const char* name;
        crt::Standard standard;
        crt::Connection connection;
        int height;
    };
    const Case cases[]{{"PAL composite (default)", crt::Standard::Pal, crt::Connection::Composite, 288},
                       {"PAL aerial", crt::Standard::Pal, crt::Connection::Rf, 288},
                       {"NTSC composite", crt::Standard::Ntsc, crt::Connection::Composite, 240},
                       {"RGB", crt::Standard::Pal, crt::Connection::Rgb, 288}};
    for (const Case& c : cases)
    {
        crt::Settings settings = defaults;
        settings.standard = c.standard;
        settings.connection = c.connection;
        settings.signalHeight = c.height;
        fprintf(report, "  %-26s", c.name);
        for (const UINT height : {864u, 1440u})
        {
            View view;
            view.cropSize[0] = app.renderer.sourceWidth();
            view.cropSize[1] = app.renderer.sourceHeight();
            double gpu = 0;
            app.renderer.drawImage(height * 4 / 3, height, view, app.tube, settings, gpu);
            fprintf(report, "  %u x %u: %5.2f", height * 4 / 3, height, gpu);
        }
        fprintf(report, "\n");
    }

    // The same broken down, each frame recorded on its own as when live.
    fprintf(report, "\nGPU ms per stage, PAL composite, 1152 x 864:\n");
    View view;
    view.cropSize[0] = app.renderer.sourceWidth();
    view.cropSize[1] = app.renderer.sourceHeight();
    const StageTimes times = app.renderer.timeStages(1152, 864, view, app.tube, defaults);
    double total = 0;
    for (std::size_t i = 0; i < kStages; ++i)
    {
        if (times.ms[i] > 0)
        {
            fprintf(report, "  stage %2zu: %6.3f\n", i, times.ms[i]);
            total += times.ms[i];
        }
    }
    fprintf(report, "  total    %6.3f\n", total);
    fclose(report);
    return 0;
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
    {
        return 2;
    }
    BYTE alpha = 0;
    DWORD affinity = 0;
    auto opacity = [&alpha](HWND window)
    {
        alpha = 0;
        GetLayeredWindowAttributes(window, nullptr, &alpha, nullptr);
        return int(alpha);
    };
    fprintf(report, "output_selected=%d focus_left_alone=%d\n", app.selected ? 1 : 0, focusKept ? 1 : 0);
    fprintf(report, "dim_shown=%d\n", app.dim && IsWindowVisible(app.dim) ? 1 : 0);
    if (app.dim)
    {
        GetWindowDisplayAffinity(app.dim, &affinity);
        fprintf(report, "dim_opacity=%d excluded_from_capture=%d\n", opacity(app.dim), affinity == WDA_EXCLUDEFROMCAPTURE ? 1 : 0);
        fprintf(report, "dim_directly_behind_output=%d\n", GetWindow(app.hwnd, GW_HWNDNEXT) == app.dim ? 1 : 0);
    }
    fprintf(report, "green_frame_opacity=%d output_frame_percent=%d\n", opacity(app.source.hwnd()), int(app.outputFrame * 100));
    app.selected = false; // as Esc or a click elsewhere would
    run(1000);
    fprintf(report, "after_deselect_dim_shown=%d output_topmost=%d output_frame_percent=%d\n", app.dim && IsWindowVisible(app.dim) ? 1 : 0,
            (GetWindowLongPtrW(app.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? 1 : 0, int(app.outputFrame * 100));
    setSeparateFrames(false);
    run(500);
    setSeparateFrames(true);
    run(500);
    HWND other =
        CreateWindowExW(0, L"STATIC", L"focus test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 320, 200, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    POINT cursor{};
    GetCursorPos(&cursor);
    RECT output, source;
    GetWindowRect(app.hwnd, &output);
    GetWindowRect(app.source.hwnd(), &source);
    clickAndDrag(report, "output", app.hwnd, {(output.left + output.right) / 2, (output.top + output.bottom) / 2}, other);
    app.selected = false; // a selected output hides the green frame
    run(300);
    clickAndDrag(report, "green_frame", app.source.hwnd(), {(source.left + source.right) / 2, source.top + app.source.border() / 2}, other);
    GetWindowRect(app.hwnd, &output);
    clickAndDrag(report, "output_corner", app.hwnd, {output.right - 4, output.bottom - 4}, other);
    GetWindowRect(app.hwnd, &output);
    clickAndDrag(report, "output_again", app.hwnd, {(output.left + output.right) / 2, (output.top + output.bottom) / 2}, other);
    SetCursorPos(cursor.x, cursor.y);
    DestroyWindow(other);
    setSeparateFrames(false);
    run(500);
    setSeparateFrames(true);
    run(500);
    other =
        CreateWindowExW(0, L"STATIC", L"focus test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 320, 200, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetForegroundWindow(other);
    run(500);
    const bool had = GetForegroundWindow() == other;
    SetForegroundWindow(app.hwnd);
    run(500);
    fprintf(report, "activated_like_taskbar: other_had_focus=%d focus_returned=%d selected=%d\n", had ? 1 : 0, GetForegroundWindow() == other ? 1 : 0,
            app.selected ? 1 : 0);
    fprintf(report, "taskbar_counts_as_application=%d\n", isApplication(FindWindowW(L"Shell_TrayWnd", nullptr)) ? 1 : 0);
    HWND snapped = CreateWindowExW(0, L"STATIC", L"snapped app", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 380, 40, 320, 200, nullptr, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
    app.source.attach(snapped);
    auto check = [&](const char* name, auto act)
    {
        SetForegroundWindow(other);
        run(500);
        const bool otherFirst = GetForegroundWindow() == other;
        act();
        run(500);
        fprintf(report, "%s: other_had_focus=%d snapped_app_has_focus=%d selected=%d\n", name, otherFirst ? 1 : 0, GetForegroundWindow() == snapped ? 1 : 0,
                app.selected ? 1 : 0);
    };
    check("snapped_click_output",
          [&]
          {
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
    {
        return 2;
    }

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
    SetWindowPos(app.hwnd, nullptr, 0, 0, window.right - window.left + 200, window.bottom - window.top + 150, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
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

    const bool pass = pixelsMatched && outputSnapped && sourceSnapped && through && frameMoved && frameSnapped && moved && sized && frames > 0 &&
                      affinity == WDA_EXCLUDEFROMCAPTURE && excluded >= 0 && excluded < 0.05 && included > 0.9 && resized > 0.9 && clickThrough;

    fprintf(report, "monitor=%.0fx%.0f window=%ldx%ld\n", app.renderer.sourceWidth(), app.renderer.sourceHeight(), window.right - window.left,
            window.bottom - window.top);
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

// Puts up a small window for a moment and asks what Shift-snapping would find on it.
int snapTest(HINSTANCE instance, const std::wstring& reportPath)
{
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = instance;
    wc.lpszClassName = L"snap-test-target";
    RegisterClassExW(&wc);
    HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName, L"snap test", WS_OVERLAPPEDWINDOW, 200, 200, 700, 500, nullptr, nullptr,
                                  instance, nullptr);
    if (!window)
    {
        return 2;
    }
    ShowWindow(window, SW_SHOWNOACTIVATE);
    MSG msg;
    for (const ULONGLONG end = GetTickCount64() + 600; GetTickCount64() < end;)
    {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            DispatchMessageW(&msg);
        }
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
    const bool wholeOk = whole && whole->top < client.top && whole->left <= client.left && whole->right >= client.right && whole->bottom >= client.bottom;
    FILE* report = nullptr;
    if (_wfopen_s(&report, reportPath.c_str(), L"w") != 0 || !report)
    {
        return 2;
    }
    fprintf(report, "inside_gives_content=%d\n", contentOk ? 1 : 0);
    fprintf(report, "title_bar_gives_window=%d\n", wholeOk ? 1 : 0);
    fprintf(report, "result=%s\n", contentOk && wholeOk ? "PASS" : "FAIL");
    fclose(report);
    return contentOk && wholeOk ? 0 : 1;
}

} // namespace crt::overlay
