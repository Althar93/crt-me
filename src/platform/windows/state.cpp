// What is kept in files beside the program: the settings and the screenshots.
#include "platform/windows/app.h"

namespace crt::overlay
{

namespace
{

// The settings file's rectangles, to and from Windows' own.
Rect toRect(const RECT& r)
{
    return {r.left, r.top, r.right, r.bottom};
}

RECT toWindows(const Rect& r)
{
    return {r.left, r.top, r.right, r.bottom};
}

} // namespace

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

// The dimming and the monitor's width have no menu entry, so a change saved to the file by hand is taken up.
void rereadDim()
{
    std::error_code gone;
    const auto stamp = std::filesystem::last_write_time(settingsFile(), gone);
    if (gone || stamp == app.settingsStamp)
    {
        return;
    }
    app.settingsStamp = stamp;
    std::ifstream in(settingsFile(), std::ios::binary);
    std::string text(64 * 1024, '\0');
    in.read(text.data(), std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    UserState state;
    state.dimPercent = app.dimPercent;
    state.fullscreenDimPercent = app.fullDimPercent;
    state.lockHotkey = app.lockHotkey;
    state.screenshotHotkey = app.screenshotHotkey;
    state.monitorWidthMm = app.monitorWidthMm;
    if (fromJson(text, state))
    {
        if (state.lockHotkey != app.lockHotkey || state.screenshotHotkey != app.screenshotHotkey)
        {
            app.lockHotkey = state.lockHotkey;
            app.screenshotHotkey = state.screenshotHotkey;
            registerHotkeys();
        }
        app.dimPercent = state.dimPercent;
        app.fullDimPercent = state.fullscreenDimPercent;
        app.monitorWidthMm = state.monitorWidthMm;
    }
}

// Writes the settings file if anything has changed since it was last written.
void saveState()
{
    if (!app.remember)
    {
        return;
    }
    rereadDim(); // before it could be written over
    UserState state;
    state.settings = app.settings;
    state.lockAspect = app.lockAspect;
    state.separateFrames = app.separateFrames;
    state.trueSize = app.trueSize;
    state.trueFull = app.trueFull;
    state.monitorWidthMm = app.monitorWidthMm;
    state.matchPixels = app.matchPixels;
    state.jpeg = app.shotJpeg;
    state.realWarmUp = app.realWarmUp;
    state.realShutDown = app.realShutDown;
    state.dimPercent = app.dimPercent;
    state.fullscreenDimPercent = app.fullDimPercent;
    state.lockHotkey = app.lockHotkey;
    state.screenshotHotkey = app.screenshotHotkey;
    RECT output{};
    GetWindowRect(app.hwnd, &output);
    state.output = toRect(output);
    if (app.separateFrames)
    {
        state.source = toRect(app.source.sourceRect());
    }
    state.sourceScale = app.source.scale();
    state.sourceExact = app.source.exact();
    state.unit = app.unitFile;
    const std::string text = toJson(state);
    if (text == app.savedState)
    {
        return;
    }
    // Written aside and then renamed, so that a crash cannot leave half a file.
    const std::filesystem::path file = settingsFile(), aside = file.wstring() + L".new";
    auto write = [&text](const std::filesystem::path& to)
    {
        std::ofstream out(to, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        return !out.fail();
    };
    bool saved = write(aside) && MoveFileExW(aside.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
    // An editor with the file open can stop it being replaced but still let it be written to.
    if (!saved && write(file))
    {
        saved = true;
        DeleteFileW(aside.c_str());
    }
    if (saved)
    {
        app.savedState = text;
        std::error_code ignored;
        app.settingsStamp = std::filesystem::last_write_time(file, ignored);
    }
    else if (!app.saveFailed)
    {
        notify(L"Settings could not be saved. Is " + file.filename().wstring() + L" open or read-only?");
    }
    app.saveFailed = !saved;
}

UserState loadState()
{
    UserState state;
    std::ifstream in(settingsFile(), std::ios::binary);
    if (in)
    {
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
    view.seconds = 0;                             // leaves the supply and trails where they are
    std::copy(app.lens, app.lens + 3, view.lens); // the magnifying glass, if it is out on the picture
    double gpuMs = 0;
    Image image{UINT(client.right), UINT(client.bottom), {}};
    if (app.renderer.sourceWidth() <= 0 || !image.width || !image.height)
    {
        return false;
    }
    const Signalled as = signalled(view, app.tube, app.settings, showingImage(), sourceEnlargement());
    // As a camera would take it, with a shutter open over several fields: the colour carrier's
    // pattern, and an interlaced picture's two halves, blend as they do to the eye. Averaging them
    // stands in for the phosphor's trails, which would pile up over repeated draws.
    crt::Settings settings = as.settings;
    settings.trails = settings.faintTail = false;
    std::vector<std::vector<std::uint8_t>> fields;
    drawFields(app.renderer, image.width, image.height, view, as.tube, settings, 4, false, 0, gpuMs,
               [&](std::vector<std::uint8_t>&& field) { fields.push_back(std::move(field)); });
    image.bgra = blendFields(fields, false);
    for (size_t i = 3; i < image.bgra.size(); i += 4)
    {
        image.bgra[i] = 255; // as it looks over black
    }

    SYSTEMTIME now;
    GetLocalTime(&now);
    // The set and what it was fed (its unit file, input and signal), then when.
    constexpr const wchar_t* inputs[]{L"rgb", L"svideo", L"composite", L"rf"}; // as crt::Connection
    constexpr const wchar_t* signals[]{L"pal", L"ntsc", L"c64", L"native"};    // as crt::Standard
    wchar_t taken[32];
    swprintf_s(taken, L"%04u%02u%02u-%02u%02u%02u-%03u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    std::wstring name = app.unitFile.empty() ? std::wstring(L"generic-14-slot") : std::filesystem::path(app.unitFile).stem().wstring();
    name += L"_" + std::wstring(inputs[int(app.settings.connection)]);
    name += L"_" + std::wstring(signals[int(app.settings.standard)]);
    if (app.settings.interlacing())
    {
        name += app.settings.standard == crt::Standard::Ntsc ? L"-480i" : L"-576i";
    }
    if (!app.settings.enabled)
    {
        name += L"_effect-off";
    }
    name += L"_" + std::wstring(taken) + (app.shotJpeg ? L".jpg" : L".png");
    path = (std::filesystem::path(folder) / name).wstring();
    saveImage(path, image);
    return true;
}

void takeScreenshot()
{
    try
    {
        std::wstring path;
        if (saveScreenshot(screenshotFolder(), path))
        {
            notify(L"Saved " + std::filesystem::path(path).filename().wstring() + L". Click to open the folder.");
        }
        else
        {
            notify(L"There is no picture to save yet.");
        }
    }
    catch (const winrt::hresult_error& error)
    {
        notify(L"Screenshot failed: " + std::wstring(error.message()));
    }
    catch (const std::exception&)
    {
        notify(L"Screenshot failed: the folder could not be used.");
    }
}

void openScreenshotFolder()
{
    try
    {
        ShellExecuteW(nullptr, L"open", screenshotFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    catch (const std::exception&)
    {
        notify(L"The screenshot folder could not be opened.");
    }
    catch (const winrt::hresult_error&)
    {
        notify(L"The screenshot folder could not be opened.");
    }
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
    app.trueSize = fresh.trueSize;
    app.trueFull = fresh.trueFull;
    app.monitorWidthMm = fresh.monitorWidthMm;
    app.matchPixels = fresh.matchPixels;
    app.shotJpeg = fresh.jpeg;
    app.realWarmUp = fresh.realWarmUp;
    app.realShutDown = fresh.realShutDown;
    app.dimPercent = fresh.dimPercent;
    app.fullDimPercent = fresh.fullscreenDimPercent;
    setLocked(false);
    setReadout(false);
    app.lockHotkey = fresh.lockHotkey;
    app.screenshotHotkey = fresh.screenshotHotkey;
    registerHotkeys();
    app.detectedScale = 0;
    app.lookedAt = {};
    app.beforeFull = {};
    chooseUnit(fresh.unit);
    // The window as at a first start: in the middle of the main screen, 4:3, 60% of its height.
    const int screenW = GetSystemMetrics(SM_CXSCREEN), screenH = GetSystemMetrics(SM_CYSCREEN);
    const int height = screenH * 3 / 5, width = height * 4 / 3;
    SetWindowPos(app.hwnd, nullptr, (screenW - width) / 2, (screenH - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    app.introUntil = GetTickCount64() + kIntroMs;
    followMonitor();
    redraw();
}

void restoreState()
{
    const UserState state = loadState();
    app.settings = state.settings;
    if (app.settings.standard == crt::Standard::C64Pal)
    {
        app.settings.signalWidth = 410; // the green frame moves in multiples of this
    }
    // Earlier versions saved an empty name for the built-in set, since merged into the generic one.
    chooseUnit(state.unit.empty() ? kGenericUnit : state.unit);
    app.lockAspect = state.lockAspect;
    app.trueSize = state.trueSize;
    app.trueFull = state.trueFull;
    app.monitorWidthMm = state.monitorWidthMm;
    app.matchPixels = state.matchPixels;
    app.shotJpeg = state.jpeg;
    app.realWarmUp = state.realWarmUp;
    app.realShutDown = state.realShutDown;
    app.dimPercent = state.dimPercent;
    app.fullDimPercent = state.fullscreenDimPercent;
    app.lockHotkey = state.lockHotkey;
    app.screenshotHotkey = state.screenshotHotkey;
    // A position is only used if a monitor is still there.
    auto onScreen = [](const RECT& r) { return !IsRectEmpty(&r) && MonitorFromRect(&r, MONITOR_DEFAULTTONULL); };
    auto moveOutput = [&]
    {
        const RECT r = toWindows(state.output);
        if (onScreen(r))
        {
            SetWindowPos(app.hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
    };
    moveOutput();
    if (state.separateFrames)
    {
        setSeparateFrames(true);
        const RECT source = toWindows(state.source);
        if (onScreen(source))
        {
            if (state.sourceExact)
            {
                app.source.setArea(source);
            }
            else
            {
                app.source.place(state.source.left, state.source.top, state.sourceScale);
            }
        }
    }
    app.remember = true;
}

} // namespace crt::overlay
