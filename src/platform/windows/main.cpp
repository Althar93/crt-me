// The program: its window's messages, its loop and its start.
#include "platform/windows/app.h"

namespace crt::overlay
{

App app;

LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (app.taskbarCreated && message == app.taskbarCreated)
    {
        trayIcon(NIM_ADD); // Explorer restarted.
        return 0;
    }

    switch (message)
    {
    case WM_MOUSEACTIVATE:
    {
        POINT cursor{};
        GetCursorPos(&cursor);
        // The running program keeps the keyboard, and a button never takes it.
        if (app.separateFrames || (app.outputFrame > 0.1f && buttonAt(cursor)))
        {
            return MA_NOACTIVATE;
        }

        break;
    }

    case WM_RBUTTONDOWN:
    {
        POINT cursor{};
        GetCursorPos(&cursor);
        const Button button = app.outputFrame > 0.1f ? buttonAt(cursor) : kNoButton;
        if (!app.pressed && (button == kUnitButton || button == kInputButton || button == kSignalButton))
        {
            app.pressed = button;
            app.backwards = true;
            SetCapture(hwnd);
        }
        return 0;
    }

    case WM_LBUTTONDOWN:
    {
        POINT cursor{};
        GetCursorPos(&cursor);
        // Only a button that can be seen can be pressed.
        if (app.outputFrame > 0.1f && buttonAt(cursor))
        {
            app.pressed = buttonAt(cursor);
            app.backwards = false;
            app.helpWasUp = app.aboutSince != 0; // the press itself takes the card down
            if (app.pressed == kSourceButton)
            {
                app.sourceDragged = false;
                app.selected = false;  // the screen has to be seen to be aimed at
                app.source.show(true); // the green frame shows what is being aimed at
                SetCursor(LoadCursorW(nullptr, IDC_CROSS));
            }
            SetCapture(hwnd);
        }
        else if (app.separateFrames)
        {
            holdOutput();
        }
    }
        return 0;

    case WM_NCLBUTTONDBLCLK: // the single window: its grip, or anywhere in move / resize mode
        if (wparam == HTCAPTION)
        {
            toggleFullscreen();
            return 0;
        }
        break;

    case WM_MOUSEMOVE:
        if (app.pressed == kSourceButton)
        {
            POINT cursor{};
            RECT output;
            GetCursorPos(&cursor);
            GetWindowRect(hwnd, &output);
            SetCursor(LoadCursorW(nullptr, IDC_CROSS));
            // Not while still on the output: that would aim at whatever lies behind it.
            if (!PtInRect(&output, cursor))
            {
                app.sourceDragged = true;
                app.source.aim(cursor);
            }
        }

        if (app.held)
        {
            moveHeldOutput();
        }

        return 0;

    case WM_RBUTTONUP:
        if (!app.pressed || !app.backwards)
        {
            break;
        }

        [[fallthrough]];
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (app.pressed)
        {
            const Button button = app.pressed;
            app.pressed = kNoButton; // first: releasing the capture calls back here
            POINT cursor{};
            GetCursorPos(&cursor);
            const bool chosen = message == UINT(app.backwards ? WM_RBUTTONUP : WM_LBUTTONUP) && buttonAt(cursor) == button;
            const int way = app.backwards ? -1 : 1;
            ReleaseCapture();
            if (button == kSourceButton)
            {
                // Clicked or dragged onto a window, it is the screen that is wanted, not a file.
                if (app.image.width && (chosen || app.sourceDragged))
                {
                    closeImage();
                }
                // Just clicked: no source of its own, the window shows what is behind it again.
                if (chosen && !app.sourceDragged)
                {
                    if (app.separateFrames)
                    {
                        PostMessageW(hwnd, WM_COMMAND, kMenuFrames, 0);
                    }
                }
                else if (!app.separateFrames && app.source.aimed())
                {
                    // Picked from the single window: it now needs a frame of its own.
                    const RECT target = app.source.sourceRect();
                    setSeparateFrames(true);
                    app.source.setArea(target);
                    app.source.drop();
                }
                else
                {
                    app.source.drop();
                }
                app.source.show(app.separateFrames && IsWindowVisible(hwnd));
            }
            if (chosen && button == kPowerButton)
            {
                PostMessageW(hwnd, WM_COMMAND, kMenuExit, 0);
            }
            if (chosen && button == kUnitButton)
            {
                nextUnit(way);
            }
            if (chosen && button == kInputButton)
            {
                nextInput(way);
            }
            if (chosen && button == kSignalButton)
            {
                nextSignal(way);
            }
            if (chosen && button == kFullButton)
            {
                toggleFullscreen();
                selectOutput();
            }
            if (chosen && button == kTrueButton)
            {
                if (app.unit.tube.fit == crt::Fit::Match)
                {
                    showCaption(trueSizeLabel()); // says why not
                }
                else
                {
                    PostMessageW(hwnd, WM_COMMAND, kMenuTrueSize, 0);
                }
                selectOutput();
            }
            if (chosen && button == kLensButton)
            {
                app.magnify = !app.magnify;
                redraw();
            }
            if (chosen && button == kBugButton)
            {
                setReadout(!app.readout);
            }
            if (chosen && button == kFolderButton)
            {
                openScreenshotFolder();
            }
            if (chosen && button == kShotButton)
            {
                PostMessageW(hwnd, WM_COMMAND, kMenuShot, 0);
            }
            if (chosen && button == kHelpButton)
            {
                showAbout(!app.helpWasUp);
            }
            return 0;
        }
        releaseOutput();
        return 0;
    case WM_NCHITTEST:
        if (app.separateFrames)
        {
            return HTCLIENT; // never a "title bar": see holdOutput
        }
        if (app.outputFrame > 0.1f && buttonAt({GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)}))
        {
            return HTCLIENT;
        }
        return (app.editMode || app.interactive) ? hitTest(lparam) : HTTRANSPARENT;
    case WM_SETCURSOR:
        if (hwnd == app.hwnd && LOWORD(lparam) == HTCLIENT && !cursorIdle() && app.outputFrame > 0.1f)
        {
            POINT cursor{};
            GetCursorPos(&cursor);
            if (buttonAt(cursor))
            {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        noteCursor(); // this arrives before the timer has seen the pointer move
        if (hwnd == app.hwnd && LOWORD(lparam) == HTCLIENT && cursorIdle())
        {
            SetCursor(nullptr);
            return TRUE;
        }
        if (app.separateFrames && LOWORD(lparam) == HTCLIENT)
        {
            POINT cursor{};
            GetCursorPos(&cursor);
            const int zone = zoneAt(cursor);
            const bool across = zone & (kZoneLeft | kZoneRight), down = zone & (kZoneTop | kZoneBottom);
            const bool falling = !(zone & kZoneLeft) == !(zone & kZoneTop); // top-left or bottom-right
            SetCursor(LoadCursorW(nullptr, across && down ? (falling ? IDC_SIZENWSE : IDC_SIZENESW) : across ? IDC_SIZEWE : down ? IDC_SIZENS : IDC_SIZEALL));
            return TRUE;
        }
        if (LOWORD(lparam) == HTCAPTION)
        {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            return TRUE;
        }
        break;
    case WM_SIZING:
        dropTrueSize();
        if (app.lockAspect && !freeShape())
        {
            keepAspect(wparam, *reinterpret_cast<RECT*>(lparam));
            return TRUE;
        }
        break;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize = {kSmallestWidth, 240};
        return 0;
    case WM_WINDOWPOSCHANGED:
        if (app.ready)
        {
            updateShadow(); // at once while dragging, without waiting for the timer
        }
        if (app.ready)
        {
            auto pos = reinterpret_cast<WINDOWPOS*>(lparam);
            if (!(pos->flags & SWP_NOSIZE))
            {
                app.renderer.resize(pos->cx, pos->cy);
            }
            // Only a drag by hand can shake the set: not a resize, nor the program moving itself.
            // Heard here because WM_MOVE is never sent when this message is kept from Windows.
            else if (app.sizing && !(pos->flags & SWP_NOMOVE))
            {
                // The faster it is moved the harder the knock; a gentle drag leaves it alone.
                const float step = float(std::hypot(pos->x - app.movedFrom.x, pos->y - app.movedFrom.y)) - scaled(30);
                if (step > 0)
                {
                    jolt(step / scaled(1500), 0.3f); // never as hard as going full screen
                }
                noteShake(pos->x, pos->y, seconds());
            }
            if (!(pos->flags & SWP_NOMOVE))
            {
                app.movedFrom = {pos->x, pos->y};
            }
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
        app.trueFull = false; // dragged away
        // Shift gives the window exactly its target's size, whatever the 4:3 lock says.
        app.drag.moving(hwnd, *reinterpret_cast<RECT*>(lparam), [](const RECT& target) { return target; });
        if (app.drag.snapped())
        {
            dropTrueSize();
        }
        return TRUE;
    case WM_EXITSIZEMOVE:
        if (app.drag.snapped() && !app.separateFrames)
        {
            PostMessageW(hwnd, kOutputSnapped, 0, 0);
        }
        app.drag.end(hwnd);
        app.sizing = false;
        KillTimer(hwnd, kModalTimer);
        if (!app.editMode)
        {
            returnFocus();
        }
        return 0;
    case WM_TIMER:
        if (wparam == kExitTimer)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        if (wparam == kHoverTimer && app.exiting)
        {
            return 0; // nothing may bring the frames back
        }
        if (wparam == kHoverTimer)
        {
            updateHover();
            updateNaming();
            updateReadout();
            updateSelection();
            updateDim();
            updateRaise();
            if (matchSource())
            {
                redraw();
            }
            keepTrueSize();
            watchSourcePixels();
            updateFrames();
            updateAbout();
            if (app.captionUntil && GetTickCount64() >= app.captionUntil)
            {
                app.captionUntil = 0;
                drawLettering();
                redraw();
            }
            updateCursor();
            updateShadow();
            if (GetTickCount64() - app.savedWhen > 1000)
            {
                app.savedWhen = GetTickCount64();
                saveState();
                reloadUnit();
            }
        }
        else
        {
            pumpCapture();
            animate();
            if (app.readout)
            {
                noteShownFrames();
            }
        }
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE && app.image.width)
        {
            closeImage();
        }
        else if (wparam == VK_ESCAPE && app.editMode)
        {
            setEditMode(false);
        }
        return 0;
    case WM_DROPFILES:
    { // only reaches the window while it takes the mouse, as in move / resize
        const HDROP drop = reinterpret_cast<HDROP>(wparam);
        std::wstring path(32768, L'\0');
        path.resize(DragQueryFileW(drop, 0, path.data(), UINT(path.size())));
        DragFinish(drop);
        if (!path.empty())
        {
            SetForegroundWindow(hwnd); // so that Esc works
            openImage(path);
        }
        return 0;
    }
    case WM_HOTKEY:
        if (wparam == kHotkeyEdit)
        {
            setEditMode(!app.editMode);
        }
        if (wparam == kHotkeyLock)
        {
            setLocked(!app.locked);
        }
        if (wparam == kHotkeyShot)
        {
            takeScreenshot();
        }
        return 0;
    case kTrayMessage:
        if (LOWORD(lparam) == NIN_BALLOONUSERCLICK)
        {
            openScreenshotFolder();
        }
        if (LOWORD(lparam) == WM_RBUTTONUP || LOWORD(lparam) == WM_LBUTTONUP)
        {
            showTrayMenu();
        }
        return 0;
    case SourceFrame::kSnapped:
        if (app.ready)
        {
            matchSourcePixels(true);
        }
        return 0;
    case kOutputSnapped:
        if (app.ready)
        {
            matchSourcePixels(false);
        }
        return 0;
    case WM_COMMAND:
        menuCommand(LOWORD(wparam));
        return 0;
    case SourceFrame::kChanged:
        if (app.ready && app.separateFrames)
        {
            followMonitor();
            redraw();
        }
        return 0;
    case SourceFrame::kDragging:
        app.sizing = wparam != 0;
        if (app.sizing)
        {
            SetTimer(hwnd, kModalTimer, 10, nullptr);
        }
        else
        {
            KillTimer(hwnd, kModalTimer);
        }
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

// Processes messages and frames for a while. Returns false once the app should quit.
bool run(DWORD durationMs)
{
    const ULONGLONG end = GetTickCount64() + durationMs;
    for (;;)
    {
        DWORD wait = INFINITE;
        if (durationMs != INFINITE)
        {
            const ULONGLONG now = GetTickCount64();
            if (now >= end)
            {
                return true;
            }
            wait = DWORD(end - now);
        }
        if (app.dirty)
        {
            wait = std::min(wait, DWORD(2));
        }
        else if (animating())
        {
            wait = std::min(wait, DWORD(4));
        }
        else if (app.magnify) // the pointer moving over a still picture wakes nothing
        {
            wait = std::min(wait, DWORD(8));
        }
        MsgWaitForMultipleObjects(1, &app.frameEvent, FALSE, wait, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                return false;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        pumpCapture();
        animate();
        if (app.measuring || app.readout)
        {
            noteShownFrames();
        }
    }
}

} // namespace crt::overlay

using namespace crt;
using namespace crt::overlay;

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 6 && std::wstring(argv[1]) == L"--render")
    {
        try
        {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
            return renderStill(argc, argv);
        }
        catch (const winrt::hresult_error& error)
        {
            return int(error.code().value);
        }
        catch (const std::exception&)
        {
            return 1;
        }
    }
    // What Shift-snapping would take at a screen point: crt-me --pick x y report.txt
    if (argc == 5 && std::wstring(argv[1]) == L"--pick")
    {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        const POINT point{_wtoi(argv[2]), _wtoi(argv[3])};
        std::optional<RECT> found;
        // Browsers only build their accessibility tree once asked, so ask more than once.
        for (int i = 0; i < 4; ++i, Sleep(700))
        {
            found = snapTargetAt(point);
        }
        FILE* report = nullptr;
        if (!found || _wfopen_s(&report, argv[4], L"w") != 0 || !report)
        {
            return 1;
        }
        fprintf(report, "%ld %ld %ld %ld\n", found->left, found->top, found->right - found->left, found->bottom - found->top);
        fclose(report);
        return 0;
    }
    // What enlarged-pixel detection finds in a picture: crt-me --grid in.png report.txt
    if (argc == 4 && std::wstring(argv[1]) == L"--grid")
    {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        const Image image = loadImage(argv[2]);
        const auto grid = crt::findPixelGrid(image.bgra.data(), int(image.width), int(image.height), int(image.width) * 4);
        FILE* report = nullptr;
        if (_wfopen_s(&report, argv[3], L"w") != 0 || !report)
        {
            return 2;
        }
        fprintf(report, "%d %d %d\n", grid.scale, grid.offsetX, grid.offsetY);
        fclose(report);
        return 0;
    }
    if (argc == 3 && std::wstring(argv[1]) == L"--snaptest")
    {
        return snapTest(instance, argv[2]);
    }
    const std::wstring reportPath = (argc == 3 && std::wstring(argv[1]) == L"--selftest") ? argv[2] : L"";
    const std::wstring perfPath = (argc == 3 && std::wstring(argv[1]) == L"--perftest") ? argv[2] : L"";
    const std::wstring benchPath = (argc == 3 && std::wstring(argv[1]) == L"--bench") ? argv[2] : L"";
    const std::wstring dimPath = (argc == 3 && std::wstring(argv[1]) == L"--dimtest") ? argv[2] : L"";
    const std::wstring unitPath = (argc == 3 && std::wstring(argv[1]) == L"--unittest") ? argv[2] : L"";
    LocalFree(argv);
    const bool testing = !reportPath.empty();

    HANDLE single = CreateMutexW(nullptr, FALSE, L"crt-me.single-instance");
    // The timing and unit tests may run beside a copy in use.
    if (GetLastError() == ERROR_ALREADY_EXISTS && perfPath.empty() && unitPath.empty())
    {
        return 3;
    }

    // Says why the program is giving up: in the report if it is being tested, else to the person.
    const auto failed = [&](const std::wstring& why)
    {
        const std::wstring text = L"crt-me failed: " + why;
        if (testing)
        {
            FILE* report = nullptr;
            if (_wfopen_s(&report, reportPath.c_str(), L"w") == 0 && report)
            {
                fwprintf(report, L"%ls\n", text.c_str());
                fclose(report);
            }
        }
        else
        {
            MessageBoxW(nullptr, text.c_str(), L"crt-me", MB_ICONERROR);
        }
        return 1;
    };

    try
    {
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

        // A window with an owner has no taskbar button and is not in Alt+Tab. A tool window is
        // neither too, but OBS leaves tool windows out of its list, so could not record it.
        const HWND owner = CreateWindowExW(0, L"STATIC", nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
        winrt::check_bool(owner != nullptr);

        app.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT, wc.lpszClassName, L"crt-me", WS_POPUP,
                                   (screenW - width) / 2, (screenH - height) / 2, width, height, owner, nullptr, instance, nullptr);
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
        {
            MagShowSystemCursor(TRUE);
        }
        SetUnhandledExceptionFilter(
            [](EXCEPTION_POINTERS*) -> LONG
            {
                MagShowSystemCursor(TRUE);
                return EXCEPTION_CONTINUE_SEARCH;
            });
        // The set warms up as the program starts; the tests begin with it warm.
        const bool warm = testing || !dimPath.empty() || !benchPath.empty() || !unitPath.empty() || !perfPath.empty();
        app.switchedAt = seconds() - (warm ? crt::kPowerOnSeconds : 0.0);
        followMonitor();
        ShowWindow(app.hwnd, SW_SHOWNA);

        // Test runs start from the defaults and leave the file alone.
        if (reportPath.empty() && perfPath.empty() && benchPath.empty() && dimPath.empty() && unitPath.empty())
        {
            restoreState();
        }

        app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        trayIcon(NIM_ADD);
        DragAcceptFiles(app.hwnd, TRUE);
        RegisterHotKey(app.hwnd, kHotkeyEdit, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'C');
        registerHotkeys(); // after the settings have been read
        app.introUntil = GetTickCount64() + kIntroMs;
        SetTimer(app.hwnd, kHoverTimer, 30, nullptr);

        int code = 0;
        if (!dimPath.empty())
        {
            code = dimTest(dimPath);
            DestroyWindow(app.hwnd);
        }
        else if (!benchPath.empty())
        {
            code = benchTest(benchPath);
            DestroyWindow(app.hwnd);
        }
        else if (!unitPath.empty())
        {
            code = unitTest(unitPath);
            DestroyWindow(app.hwnd);
        }
        else if (!perfPath.empty())
        {
            code = perfTest(perfPath);
            DestroyWindow(app.hwnd);
        }
        else if (testing)
        {
            code = selfTest(reportPath);
            DestroyWindow(app.hwnd);
        }
        else
        {
            showStartup();
            run(INFINITE);
        }
        app.ready = false;
        hidePointer(false);
        app.capture.stop();
        CloseHandle(single);
        return code;
    }
    catch (const winrt::hresult_error& error)
    {
        wchar_t code[16];
        swprintf_s(code, L" (0x%08x)", unsigned(error.code().value));
        return failed(std::wstring(error.message()) + code);
    }
    catch (const std::exception& error) // the renderer's own
    {
        return failed(winrt::to_hstring(error.what()).c_str());
    }
}
