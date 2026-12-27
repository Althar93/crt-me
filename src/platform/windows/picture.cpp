// What is drawn and when: the view, the tube's power and knocks, and the lettering on it.
#include "platform/windows/app.h"

namespace crt::overlay
{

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
    crt::PowerState state = app.powered ? crt::poweringOn(since)
                                        // Without the shut-down the set is simply already off.
                                        : crt::poweringOff(app.realShutDown ? since : std::max(since, crt::kPowerOffSeconds + 0.01));
    const double ringing = now - app.degaussedAt;
    if (app.powered && ringing < 2.0)
    {
        state.degauss = std::max(state.degauss, float(std::exp(-ringing / 0.4)));
    }
    // Knocked about, by being dragged or going to or from full screen, the scan is thrown off and
    // settles again, rippling, much as at warm-up (emulated: a real set knows nothing of its window).
    const double jolted = now - app.disturbedAt;
    if (app.powered && jolted < kJoltSeconds)
    {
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

// Dots, noise, hum, the supply and switching all change while the screen is still.
bool animating()
{
    if (!app.ready || !app.settings.enabled || !IsWindowVisible(app.hwnd))
    {
        return false;
    }
    const double now = seconds();
    if (now - app.retunedAt < kSnowSeconds + 0.1)
    {
        return true;
    }
    if (now - app.switchedAt < (app.powered ? crt::kPowerOnSeconds : crt::kPowerOffSeconds) + 0.2)
    {
        return true;
    }
    if (!app.powered)
    {
        return false;
    }
    if (now - app.disturbedAt < kJoltSeconds + 0.1)
    {
        return true;
    }
    return app.settings.interlacing() // the other field is due even on a still picture
           || app.settings.connection == crt::Connection::Composite || app.settings.connection == crt::Connection::Rf ||
           app.settings.condition != crt::Condition::Ideal || app.settings.trails || app.settings.wearPercent || app.settings.faintTail ||
           app.settings.doming || app.settings.burnIn || app.settings.rollingScan || now - app.degaussedAt < 2.2;
}

// Where the set keeps the source's shape, black goes at its sides or above and below. Left to
// itself a 4:3 set takes whatever it is given and a widescreen one keeps the shape.
void keepProportions(View& view, double sourceShape, const crt::Tube& tube)
{
    const double screen = double(tube.widthMm) / tube.heightMm;
    view.kept[0] = view.kept[1] = 1;
    const bool keep = tube.fit == crt::Fit::Keep || (tube.fit == crt::Fit::Auto && std::abs(screen - 4.0 / 3.0) >= 0.02);
    if (!keep || std::abs(sourceShape - screen) < 0.01)
    {
        return;
    }
    const int axis = sourceShape < screen ? 0 : 1;
    view.kept[axis] = float(axis == 0 ? sourceShape / screen : screen / sourceShape);
    const float grown = view.cropSize[axis] / view.kept[axis];
    view.cropOrigin[axis] -= (grown - view.cropSize[axis]) / 2;
    view.cropSize[axis] = grown;
}

Signalled signalled(const View& view, const crt::Tube& tube, const crt::Settings& settings)
{
    Signalled s{settings, tube};
    if (settings.standard != crt::Standard::Native && view.widthGiven)
    {
        return s;
    }
    if (settings.standard == crt::Standard::C64Pal)
    {
        s.settings.signalWidth = 410; // the VIC-II's pixels across the active line
    }
    if (settings.standard == crt::Standard::C64Pal || (view.card && !showingImage()) || view.cropSize[0] < 1 || view.cropSize[1] < 1)
    {
        return s;
    }
    // The enlargement found on the screen is not that of a picture file.
    const int found = showingImage() ? app.imageScale : app.detectedScale;
    const float enlarged = app.matchPixels ? float(std::max(found, 1)) : 1.0f;
    // PAL and NTSC set the line count, but their width is the source's own.
    if (settings.standard != crt::Standard::Native)
    {
        s.settings.signalWidth = int(std::lround(std::max(view.cropSize[0] / enlarged, 64.0f)));
        return s;
    }
    s.settings.signalWidth = std::max(int(std::lround(view.cropSize[0] / enlarged)), 64);
    s.settings.signalHeight = std::max(int(std::lround(view.cropSize[1] / enlarged)), 16);
    // A real set's beam is the size it is, whatever it is fed. A matching set is imagined as built
    // for the source, so its beam is as fine as the source's pixels and lines.
    if (tube.fit == crt::Fit::Match)
    {
        const float across = 320.0f / s.settings.signalWidth, down = 240.0f / s.settings.signalHeight;
        s.tube.spotHorizontal *= across;
        s.tube.videoAmp *= across;
        s.tube.spotDark *= down;
        s.tube.spotBright *= down;
    }
    return s;
}

// What the overlay is showing, without the frames and controls drawn around it.
View currentView()
{
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(app.monitor, &info);
    RECT crop;
    if (app.separateFrames)
    {
        crop = app.source.sourceRect();
    }
    else
    {
        GetWindowRect(app.hwnd, &crop);
    }

    View view;
    view.cropOrigin[0] = float(crop.left - info.rcMonitor.left);
    view.cropOrigin[1] = float(crop.top - info.rcMonitor.top);
    view.cropSize[0] = float(crop.right - crop.left);
    view.cropSize[1] = float(crop.bottom - crop.top);
    if (view.cropSize[1] > 0)
    {
        keepProportions(view, view.cropSize[0] / view.cropSize[1], app.tube);
    }
    view.uiScale = float(GetDpiForWindow(app.hwnd)) / 96.0f;
    view.field = currentField();
    view.time = seconds();
    view.power = powerState(view.time);
    // A picture file goes through the set in place of the screen. It is the signal as it arrives, so
    // it fills the screen as the live source does.
    if (showingImage())
    {
        if (!app.imageHeld)
        {
            app.renderer.setCard(app.image.bgra, app.image.width, app.image.height);
            app.imageHeld = true;
            app.testCardHeld = {};
        }
        view.card = true;
        view.cropOrigin[0] = view.cropOrigin[1] = 0;
        view.cropSize[0] = float(app.image.width);
        view.cropSize[1] = float(app.image.height);
        // The Default set is imagined to suit its source, so there the picture's shape is kept.
        crt::Tube drawn = app.tube;
        if (drawn.fit == crt::Fit::Match)
        {
            drawn.fit = crt::Fit::Keep;
        }
        keepProportions(view, double(app.image.width) / app.image.height, drawn);
    }
    // The enlargement found on the screen is not that of a picture file.
    if (app.matchPixels)
    {
        view.enlarged = float(std::max(showingImage() ? app.imageScale : app.detectedScale, 1));
    }
    return view;
}

// The About and test cards come first: they share the renderer's card with the picture file.
bool showingImage()
{
    return app.image.width && !app.aboutSince && !app.testCard;
}

void openImage(const std::wstring& path)
{
    try
    {
        Image image = loadImage(path);
        if (!image.width || !image.height)
        {
            return;
        }
        app.image = std::move(image);
        app.imageScale = crt::findPixelGrid(app.image.bgra.data(), int(app.image.width), int(app.image.height), int(app.image.width) * 4).scale;
        app.imageHeld = false;
        app.testCard = false;
        redraw();
    }
    catch (const winrt::hresult_error&)
    {
        notify(L"That file could not be opened as a picture.");
    }
    catch (const std::exception&)
    {
        notify(L"That file could not be opened as a picture.");
    }
}

void closeImage()
{
    app.image = {};
    app.imageHeld = false;
    redraw();
}

// The card is drawn dot for dot at the signal's width where its text fits that way.
int aboutWidth()
{
    return app.settings.signalWidth <= 410 ? std::max(app.settings.signalWidth, 256) : 320;
}

// Draws the card for the standard and signal size in use, unless the renderer already has it.
void holdTestCard(int width, int height)
{
    const bool ntsc = app.settings.standard == crt::Standard::Ntsc;
    const std::array<int, 3> wanted{width, height, ntsc};
    if (app.testCardHeld == wanted)
    {
        return;
    }
    app.renderer.setCard(crt::testCard(width, height, ntsc), UINT(width), UINT(height));
    app.testCardHeld = wanted;
    app.imageHeld = false;
}

void redraw()
{
    if (!app.ready || !IsWindowVisible(app.hwnd))
    {
        return;
    }
    // Never wait here: this runs inside Windows' drag loop. If the screen is not ready, the
    // request stays and is drawn from the latest state a moment later.
    app.dirty = !app.renderer.readyForFrame();
    if (app.dirty)
    {
        return;
    }

    const double setupStart = seconds();
    View view = currentView();
    view.separateFrames = app.separateFrames;
    view.frameOpacity = app.outputFrame;
    view.buttons = app.outputFrame;
    view.full = isFullScreen();
    view.readout = app.readout;
    view.magnify = app.magnify;
    moveLens();
    std::copy(app.lens, app.lens + 3, view.lens);
    view.trueSize = !trueSizeAvailable() ? 0 : app.trueSize ? 2 : 1;
    {
        RECT r;
        GetWindowRect(app.hwnd, &r);
        nameButton(app.renderer, view, app.hovered, r.right - r.left, view.uiScale);
        if (app.readout)
        {
            placeChart(app.renderer, view, r.right - r.left, r.bottom - r.top, view.uiScale);
        }
    }
    view.borderWidth = app.editMode ? 6.0f : 0.0f;
    view.shadow = true;
    view.testPattern = app.testPattern;
    view.outline = app.dimmed ? 0.0f : app.outline; // a selected output is just the picture
    if (app.testCard && !app.aboutSince)
    {
        holdTestCard(aboutWidth(), app.settings.signalHeight);
    }
    // Both cards go through the set in place of the source.
    if (app.aboutSince || app.testCard)
    {
        view.card = true;
        view.enlarged = 1;
        view.cropOrigin[0] = view.cropOrigin[1] = 0;
        view.cropSize[0] = float(aboutWidth());
        view.cropSize[1] = float(app.settings.signalHeight);
        crt::Tube drawn = app.tube;
        drawn.fit = crt::Fit::Keep; // the card is drawn for a 4:3 screen, whatever the set
        keepProportions(view, 4.0 / 3.0, drawn);
    }
    view.caption = !app.aboutSince && app.captionUntil != 0;
    const int tuned = int(app.settings.connection) * 8 + int(app.settings.standard);
    const bool otherUnit = app.unitFile != app.tunedUnit;
    if (app.tunedTo >= 0 && (tuned != app.tunedTo || otherUnit))
    {
        app.retunedAt = seconds();
        // Only a tuner makes static: another input is just blank while the set changes over.
        app.showsStatic = otherUnit || app.settings.connection == crt::Connection::Rf;
    }
    app.tunedTo = tuned;
    app.tunedUnit = app.unitFile;
    // Full at first, the picture coming back through it over the last third.
    const double since = seconds() - app.retunedAt;
    const float changing = float(std::clamp((kSnowSeconds - since) / (kSnowSeconds / 3), 0.0, 1.0));
    (app.showsStatic ? view.snow : view.muted) = changing;
    view.activeZone = app.zone;
    view.seconds = view.time - app.drawnAt;
    app.drawnAt = view.time;
    app.drawnField = view.field;
    const double drawStart = seconds();
    const Signalled as = signalled(view, app.tube, app.settings);
    const double drawCall = seconds();
    app.renderer.draw(view, as.tube, as.settings);
    if (app.measuring || app.readout)
    {
        ++app.draws;
        ++app.readoutDraws;
        // Only the first draw of each captured frame says how late the screen's content is.
        if (app.capture.frameTime() != app.sampledCapture)
        {
            app.sampledCapture = app.capture.frameTime();
            CpuTimes cpu = app.renderer.drawTimes();
            cpu[std::size_t(CpuStage::Capture)] = app.captureMs;
            cpu[std::size_t(CpuStage::Setup)] = (drawCall - setupStart) * 1000;
            app.samples.push_back({app.sampledCapture, app.arrivedAt, drawStart, seconds(), 0, app.renderer.lastPresentId(), cpu});
        }
    }
}

void followMonitor()
{
    HMONITOR current = MonitorFromWindow(app.separateFrames ? app.source.hwnd() : app.hwnd, MONITOR_DEFAULTTONEAREST);
    const bool moved = current != app.monitor;
    app.monitor = current;
    // With nothing on show there is nothing to capture for.
    const bool shown = IsWindowVisible(app.hwnd) && !IsIconic(app.hwnd);
    if (!shown)
    {
        app.capture.stop();
    }
    else if (moved || !app.capture.running())
    {
        app.capture.start(current, app.renderer.device(), app.frameEvent);
    }
}

void pumpCapture()
{
    const double start = seconds();
    if (app.ready && app.capture.poll(app.renderer))
    {
        ++app.frames;
        app.arrivedAt = seconds();
        app.captureMs = (app.arrivedAt - start) * 1000;
        redraw(); // at once: waiting for the next field would add up to 20 ms
    }
}

void animate()
{
    // While new pictures are arriving they set the pace; fields fill the gaps.
    const bool arriving = seconds() - app.arrivedAt < 0.022;
    if (moveLens())
    {
        app.dirty = true; // drawn now, or as soon as the screen can take it
    }
    if (app.dirty || (!arriving && animating() && currentField() != app.drawnField))
    {
        redraw();
    }
}

// The tube keeps its heat for a while, so the set comes back sooner than from cold.
void switchPower(bool on)
{
    const double now = seconds();
    if (on && !app.powered)
    {
        app.switchedAt = now - (app.realWarmUp ? crt::warmthLeft(app.warmedFor, now - app.switchedAt) : crt::kPowerOnSeconds);
    }
    else if (!on && app.powered)
    {
        app.warmedFor = now - app.switchedAt;
        app.switchedAt = now;
    }
    app.powered = on;
}

void showAbout(bool show)
{
    if (show)
    {
        app.renderer.setCard(drawAboutCard(aboutWidth(), app.settings.signalHeight, app.lockHotkey, app.screenshotHotkey), UINT(aboutWidth()),
                             UINT(app.settings.signalHeight));
        app.testCardHeld = {}; // the two share the renderer's card
        app.imageHeld = false;
        app.aboutSince = GetTickCount64();
        app.aboutButton = true; // the click that chose it does not count
        if (!app.powered)
        {
            switchPower(true);
        }
        ShowWindow(app.hwnd, SW_SHOWNA);
        SetWindowPos(app.hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    else
    {
        app.aboutSince = 0;
    }
    redraw();
}

// Esc, any click, or a minute takes the card down.
void updateAbout()
{
    if (!app.aboutSince)
    {
        return;
    }
    const bool down = GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0;
    const bool clicked = down && !app.aboutButton;
    app.aboutButton = down;
    const ULONGLONG up = GetTickCount64() - app.aboutSince;
    if (GetAsyncKeyState(VK_ESCAPE) < 0 || (clicked && up > 500 && !app.menuOpen) || up > 60000)
    {
        showAbout(false);
    }
}

// What is lettered on the picture: the message of the moment.
void drawLettering()
{
    app.renderer.setCaption(drawCaption(aboutWidth(), app.settings.signalHeight, app.captionUntil ? app.captionText : std::wstring()),
                            UINT(aboutWidth()), UINT(app.settings.signalHeight));
}

// The benchmark's panel, beside the picture: the costs and the figures as they stand.
static void drawPanel()
{
    int height = 0;
    const auto chart = drawChart(app.cpuTimes, app.gpuTimes, app.readoutText, height);
    app.renderer.setChart(chart, UINT(kChartWidth), UINT(height));
}

// Twice a second: what each stage costs the GPU and the CPU, the frames drawn a second, and the middle delay from a change on the screen
// being captured to its being shown here. A still screen captures nothing, so has no delay.
void updateReadout()
{
    const double now = seconds(), length = now - app.readoutSince;
    if (!app.readout || length < 0.5)
    {
        return;
    }
    std::vector<double> delays;
    CpuTimes cpu{}; // of the same frames the delay is of
    for (const Sample& s : app.samples)
    {
        if (s.shown > s.captured && s.captured > 0)
        {
            delays.push_back(s.shown - s.captured);
            for (std::size_t i = 0; i < kCpuStages; ++i)
            {
                cpu[i] += s.cpu[i];
            }
        }
    }
    wchar_t text[64];
    const double fps = app.readoutDraws / length;
    if (delays.empty())
    {
        swprintf_s(text, L"FPS %.0f\nLatency -- ms", fps);
    }
    else
    {
        std::nth_element(delays.begin(), delays.begin() + delays.size() / 2, delays.end());
        swprintf_s(text, L"FPS %.0f\nLatency %.1f ms", fps, delays[delays.size() / 2] * 1000);
    }
    app.readoutText = text;
    app.readoutSince = now;
    app.readoutDraws = 0;
    // With nothing drawn, the last costs stand.
    if (const StageTimes times = app.renderer.takeStageTimes(); times.frames)
    {
        app.gpuTimes = times;
    }
    if (!delays.empty())
    {
        for (double& ms : cpu)
        {
            ms /= double(delays.size());
        }
        app.cpuTimes = cpu;
    }
    if (!app.measuring)
    {
        app.samples.clear();
    }
    drawPanel();
    redraw();
}

void setReadout(bool on)
{
    app.readout = on;
    app.readoutText = L"FPS --\nLatency -- ms";
    app.readoutSince = seconds();
    app.readoutDraws = 0;
    app.samples.clear();
    app.renderer.takeStageTimes(); // forget what was timed before
    app.cpuTimes = {};
    app.gpuTimes = {};
    if (on)
    {
        drawPanel();
    }
    else
    {
        app.renderer.setChart({}, 0, 0);
    }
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
    constexpr const wchar_t* inputs[]{L"RGB", L"S-Video", L"Composite", L"Aerial (RF)"}; // as crt::Connection
    showCaption((app.unitFile.empty() ? std::wstring(kGenericName) : app.unit.name) + L"\n" + signalName() + L", " + inputs[int(app.settings.connection)]);
    // Without the warm-up there is nothing to wait for.
    if (!app.realWarmUp)
    {
        app.switchedAt = seconds() - crt::kPowerOnSeconds;
    }
    app.captionUntil = GetTickCount64() + (app.realWarmUp ? ULONGLONG(crt::kPowerOnSeconds * 1000) : 0) + 3000;
}

// Adds a knock to whatever is left of the last.
void jolt(float strength, float most)
{
    const double now = seconds();
    const float left = app.disturbance * float(std::exp(-(now - app.disturbedAt) / 0.18));
    app.disturbance = std::min(left + strength, std::max(left, most));
    app.disturbedAt = now;
}

void noteShownFrames()
{
    UINT id = 0;
    long long qpc = 0;
    if (!app.renderer.shownFrame(id, qpc))
    {
        return;
    }
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    for (auto sample = app.samples.rbegin(); sample != app.samples.rend(); ++sample)
    {
        if (sample->present == id && sample->shown == 0)
        {
            sample->shown = double(qpc) / double(frequency.QuadPart);
        }
    }
}

} // namespace crt::overlay
