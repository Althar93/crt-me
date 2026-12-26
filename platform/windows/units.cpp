// The TV unit in use, its inputs and signals, and the size of the signal sent to it.
#include "platform/windows/app.h"

namespace crt::overlay
{

std::filesystem::path unitsFolder()
{
    return programFolder() / L"units";
}

bool readUnit(const std::filesystem::path& file, Unit& unit, std::wstring& error)
{
    std::ifstream in(file, std::ios::binary);
    std::string text(64 * 1024, '\0');
    in.read(text.data(), std::streamsize(text.size()));
    if (!in.eof())
    {
        error = in.gcount() ? L"the file is too large for a unit" : L"the file cannot be read";
        return false;
    }
    text.resize(size_t(in.gcount()));
    return parseUnit(text, unit, error);
}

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
    {
        return;
    }
    RECT r;
    GetWindowRect(app.hwnd, &r);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST), &info);
    int height = r.bottom - r.top, width = int(std::lround(height * pictureAspect()));
    if (const int most = info.rcMonitor.right - info.rcMonitor.left; width > most)
    {
        width = most;
        height = int(std::lround(width / pictureAspect()));
    }
    SetWindowPos(app.hwnd, nullptr, (r.left + r.right - width) / 2, (r.top + r.bottom - height) / 2, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    app.beforeFull = {};
}

// A matching set has no size of its own: its screen is exactly as large as its picture is on the
// monitor, so it is always at true size, and as the source's shape makes it. Where the monitor's
// size is not known it is as tall as the file says. With separate frames the output window follows
// the source's shape. Returns whether anything changed.
bool matchSource()
{
    if (app.unit.tube.fit != crt::Fit::Match || !app.hwnd || IsIconic(app.hwnd))
    {
        return false;
    }
    RECT output, r;
    GetWindowRect(app.hwnd, &output);
    r = output;
    if (app.separateFrames)
    {
        r = app.source.sourceRect();
    }
    if (r.right <= r.left || r.bottom <= r.top)
    {
        return false;
    }
    const double shape = std::clamp(double(r.right - r.left) / (r.bottom - r.top), 0.3, 4.0);
    const bool reshaped = std::abs(app.tube.widthMm / app.tube.heightMm - shape) > 0.002;
    app.tube.widthMm = float(app.tube.heightMm * shape);
    if (reshaped && app.separateFrames)
    {
        shapeToSet();
        GetWindowRect(app.hwnd, &output);
    }
    const double scale = pixelsPerMm(MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST));
    // Full screen need not be the source's shape: the picture is then the largest that fits.
    const double tall = std::min(double(output.bottom - output.top), (output.right - output.left) / shape);
    const float height = scale > 0 ? float(tall / scale) : app.unit.tube.heightMm;
    const bool resized = std::abs(height - app.tube.heightMm) >= 0.5f;
    if (resized)
    {
        app.tube.heightMm = height;
    }
    app.tube.widthMm = float(app.tube.heightMm * shape);
    return reshaped || resized;
}

// The single window of a matching set is itself the source, so it can be any shape.
bool freeShape()
{
    return app.unit.tube.fit == crt::Fit::Match && !app.separateFrames;
}

// A signal standard brings its line count with it, and the C64's its pixels across.
void setStandard(crt::Standard standard)
{
    crt::Settings& s = app.settings;
    s.standard = standard;
    if (standard == crt::Standard::C64Pal)
    {
        s.signalHeight = 288;
        s.signalWidth = 410; // the VIC-II's pixels across the active line
    }
    else if (standard != crt::Standard::Native)
    {
        s.signalWidth = 320;
        s.signalHeight = standard == crt::Standard::Ntsc ? 240 : 288;
    }
    // The enlargement found still holds; this standard's size is what to go back to.
    app.chosenWidth = s.signalWidth;
    app.chosenHeight = s.signalHeight;
    app.lookedAt = {};
}

// Puts a unit to work, moving to an input it has if it lacks the one in use.
void applyUnit(const Unit& unit)
{
    const double before = pictureAspect();
    app.unit = unit;
    app.tube = unit.tube;
    if (!(unit.inputs & (1u << int(app.settings.connection))))
    {
        for (const crt::Connection input : {crt::Connection::Composite, crt::Connection::SVideo, crt::Connection::Rgb, crt::Connection::Rf})
        {
            if (unit.inputs & (1u << int(input)))
            {
                app.settings.connection = input;
                break;
            }
        }
    }
    if (!(unit.signals & (1u << int(app.settings.standard))))
    {
        int standard = 0;
        while (standard < 3 && !(unit.signals & (1u << standard)))
        {
            ++standard;
        }
        setStandard(crt::Standard(standard));
    }
    if (!matchSource() && pictureAspect() != before && !freeShape())
    {
        shapeToSet();
    }
}

// An empty name leaves the program's own fallback values. On failure the picture stays as it was.
void chooseUnit(const std::wstring& file)
{
    Unit unit;
    std::wstring error;
    if (!file.empty() && !readUnit(unitsFolder() / file, unit, error))
    {
        notify(file + L": " + error);
        return;
    }
    std::error_code ignored;
    app.unitFile = file;
    app.unitStamp = file.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(unitsFolder() / file, ignored);
    applyUnit(unit);
}

// Which of the choices a set has this one is, as "2/4".
std::wstring placeAmong(unsigned offered, int chosen)
{
    return std::to_wstring(std::popcount(offered & ((2u << chosen) - 1))) + L"/" + std::to_wstring(std::popcount(offered & 15u));
}

// The standard's name. Its lines are the source's business, and are told there.
std::wstring signalName()
{
    constexpr const wchar_t* signals[]{L"PAL", L"NTSC", L"C64 PAL", L"Native"}; // as crt::Standard
    return signals[int(app.settings.standard)];
}

// What is chosen now, as the lettering on the picture puts it, for the button that changes it.
// Empty for any other button.
std::wstring choiceCaption(Button button)
{
    constexpr const wchar_t* inputs[]{L"RGB", L"S-Video", L"Composite", L"Aerial (RF)"}; // as crt::Connection
    const int standard = int(app.settings.standard), input = int(app.settings.connection);
    if (button == kSignalButton)
    {
        return L"Signal " + placeAmong(app.unit.signals, standard) + L"\n" + signalName();
    }
    if (button == kInputButton)
    {
        return L"Input " + placeAmong(app.unit.inputs, input) + L"\n" + inputs[input];
    }
    if (button == kSourceButton)
    {
        // The pixels the set is sent and, where the input has another number, what they came from.
        // With the effect off no signal is made, so the input's own are all there is.
        RECT in;
        if (app.separateFrames)
        {
            in = app.source.sourceRect();
        }
        else
        {
            GetWindowRect(app.hwnd, &in);
        }
        const bool file = showingImage();
        const int across = file ? int(app.image.width) : in.right - in.left;
        const int down = file ? int(app.image.height) : in.bottom - in.top;
        const std::wstring input = std::to_wstring(across) + L" x " + std::to_wstring(down);
        const View view = currentView();
        const crt::Settings sent = signalled(view, app.tube, app.settings).settings;
        if (!app.settings.enabled)
        {
            return L"Source\n" + input;
        }
        // A game's rows each on a line of their own, with lines to spare: nothing is rescaled down the
        // screen, so say how many rows there are and how many lines they sit on.
        if (const float each = sourceRowsPerLine(view, sent); each > 0)
        {
            const int rows = int(std::lround(view.cropSize[1] / each));
            if (rows < sent.signalHeight)
            {
                return L"Source\n" + std::to_wstring(sent.signalWidth) + L" x " + std::to_wstring(rows) + L"\nOn " + std::to_wstring(sent.signalHeight) +
                       L" lines";
            }
        }
        // Interlaced lines are marked as such: 480i.
        std::wstring text = L"Source\n" + std::to_wstring(sent.signalWidth) + L" x " + std::to_wstring(sent.pictureLines()) + (sent.interlacing() ? L"i" : L"");
        if (sent.signalWidth != across || sent.pictureLines() != down)
        {
            text += L"\nRescaled from " + input;
        }
        return text;
    }
    if (button != kUnitButton)
    {
        return {};
    }
    // Counted among the files offered, one that will not read keeping its number.
    const std::vector<std::wstring> choices = unitChoices();
    const size_t at = size_t(std::find(choices.begin(), choices.end(), app.unitFile) - choices.begin());
    return L"Unit " + std::to_wstring(at + 1) + L"/" + std::to_wstring(std::max(choices.size(), at + 1)) + L"\n" +
           (app.unitFile.empty() ? std::wstring(kGenericName) : app.unit.name);
}

// The signal button: on to the next standard the set in use takes, saying which.
void nextSignal(int way)
{
    for (int step = 1; step <= 4; ++step)
    {
        const int standard = (int(app.settings.standard) + way * step + 4) % 4;
        if (app.unit.signals & (1u << standard))
        {
            if (standard != int(app.settings.standard))
            {
                setStandard(crt::Standard(standard));
            }
            showCaption(choiceCaption(kSignalButton));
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
    {
        wanted = app.standardBefore >= 0 ? crt::Standard(app.standardBefore) : crt::Standard::Pal;
    }
    chooseUnit(file);
    if (app.unitFile != file)
    {
        return; // it would not read
    }
    const int picks = app.unit.picks;
    if (picks >= 0)
    {
        if (was < 0)
        {
            app.inputBefore = int(app.settings.connection);
        }
        app.settings.connection = crt::Connection(picks);
    }
    else if (was >= 0 && app.inputBefore >= 0 && int(app.settings.connection) == was && (app.unit.inputs & (1u << app.inputBefore)))
    {
        app.settings.connection = crt::Connection(app.inputBefore);
    }
    // What the set takes: its own choice, else what was wanted, else the first it has.
    int want = int(wanted);
    if (app.unit.native)
    {
        want = int(crt::Standard::Native);
    }
    else if (!(app.unit.signals & (1u << want)))
    {
        for (want = 0; want < 3 && !(app.unit.signals & (1u << want));)
        {
            ++want;
        }
    }
    app.standardForced = want == int(wanted) ? -1 : want;
    if (app.standardForced >= 0)
    {
        app.standardBefore = int(wanted);
    }
    if (want != int(app.settings.standard))
    {
        setStandard(crt::Standard(want));
    }
    redraw();
}

// The cable button: on to the next input the set in use has, saying which.
void nextInput(int way)
{
    for (int step = 1; step <= 4; ++step)
    {
        const int input = (int(app.settings.connection) + way * step + 4) % 4;
        if (app.unit.inputs & (1u << input))
        {
            app.settings.connection = crt::Connection(input);
            showCaption(choiceCaption(kInputButton));
            redraw();
            return;
        }
    }
}

// Every set in the order it is offered: the default, and then the other files by name.
std::vector<std::wstring> unitChoices()
{
    std::vector<std::wstring> files;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(unitsFolder(), ignored))
    {
        if (entry.path().extension() == L".json" && files.size() < 200)
        {
            files.push_back(entry.path().filename().wstring());
        }
    }
    std::sort(files.begin(), files.end());
    if (const auto first = std::find(files.begin(), files.end(), kDefaultUnit); first != files.end())
    {
        std::rotate(files.begin(), first, first + 1);
    }
    return files;
}

// The monitor button: on to the next set that reads, saying which it is.
void nextUnit(int way)
{
    const std::vector<std::wstring> choices = unitChoices();
    const auto found = std::find(choices.begin(), choices.end(), app.unitFile);
    const size_t at = found == choices.end() ? 0 : size_t(found - choices.begin());
    for (size_t step = 1; step <= choices.size(); ++step)
    {
        const size_t ahead = way > 0 ? step : choices.size() - step;
        const std::wstring& file = choices[(at + ahead) % choices.size()];
        Unit unit;
        std::wstring error;
        if (readUnit(unitsFolder() / file, unit, error))
        {
            pickUnit(file);
            showCaption(choiceCaption(kUnitButton));
            redraw();
            return;
        }
    }
}

// Takes up changes saved to the file of the set in use.
void reloadUnit()
{
    if (app.unitFile.empty())
    {
        return;
    }
    std::error_code gone;
    const auto stamp = std::filesystem::last_write_time(unitsFolder() / app.unitFile, gone);
    if (gone || stamp == app.unitStamp)
    {
        return;
    }
    app.unitStamp = stamp;
    Unit unit;
    std::wstring error;
    if (readUnit(unitsFolder() / app.unitFile, unit, error))
    {
        applyUnit(unit);
        redraw();
    }
    else
    {
        notify(app.unitFile + L": " + error);
    }
}

// Puts the signal size back to the user's choice after a detection.
void forgetDetection()
{
    if (app.detectedScale)
    {
        app.settings.signalWidth = app.chosenWidth;
        app.settings.signalHeight = app.chosenHeight;
        app.detectedScale = 0;
    }
}

// The part of the screen fed to the set.
static RECT sourceArea(bool fromFrame)
{
    if (fromFrame)
    {
        return app.source.sourceRect();
    }
    RECT area;
    GetWindowRect(app.hwnd, &area);
    return area;
}

// If the source area holds enlarged pixels, sends the picture at its real size.
void matchSourcePixels(bool fromFrame)
{
    if (!app.matchPixels)
    {
        return;
    }
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(app.monitor, &info);
    const RECT area = sourceArea(fromFrame);
    app.lookedAt = area;
    RECT onMonitor = area;
    OffsetRect(&onMonitor, -info.rcMonitor.left, -info.rcMonitor.top);
    const crt::PixelGrid grid = app.renderer.pixelGrid(onMonitor);
    const SIZE size{area.right - area.left, area.bottom - area.top};
    // A plain picture, such as a loading screen, has no pixels to measure: while the area keeps its
    // size, what was found before stands.
    if (grid.scale <= 1 && app.detectedScale && size.cx == app.detectedSize.cx && size.cy == app.detectedSize.cy)
    {
        return;
    }

    const int scaleBefore = app.detectedScale, widthBefore = app.settings.signalWidth;
    forgetDetection();
    if (grid.scale > 1)
    {
        const int width = (size.cx - grid.offsetX) / grid.scale;
        const int height = (size.cy - grid.offsetY) / grid.scale;
        // A set of this kind draws between about 160 and 300 lines, twice that interlaced.
        int lines = app.settings.interlacing() ? height / 2 : height;
        if (lines < 160 || lines > 300)
        {
            lines = app.settings.signalHeight;
        }
        app.chosenWidth = app.settings.signalWidth;
        app.chosenHeight = app.settings.signalHeight;
        app.detectedScale = grid.scale;
        app.detectedSize = size;
        app.settings.signalWidth = std::max(width, 64);
        app.settings.signalHeight = lines;
        if (fromFrame)
        {
            const int left = area.left + grid.offsetX, top = area.top + grid.offsetY;
            app.source.setSignal(app.settings.signalWidth, app.settings.pictureLines());
            app.source.setArea({left, top, left + width * grid.scale, top + height * grid.scale});
            app.lookedAt = app.source.sourceRect();
            app.detectedSize = {width * grid.scale, height * grid.scale};
        }
        if (grid.scale != scaleBefore || app.settings.signalWidth != widthBefore)
        {
            notify(L"Source detected: " + std::to_wstring(width) + L" x " + std::to_wstring(height) + L" (" + std::to_wstring(grid.scale) + L"x pixels)");
        }
    }
    else if (fromFrame)
    {
        // The frame stays where it was put.
        app.source.setSignal(app.settings.signalWidth, app.settings.pictureLines());
        app.source.setArea(area);
    }
    redraw();
}

// Looks again once the source area has moved or changed size, and stayed so.
void watchSourcePixels()
{
    if (!app.matchPixels || app.sizing || app.held || app.exiting || !app.frames || app.image.width)
    {
        return;
    }
    const RECT area = sourceArea(app.separateFrames);
    if (!EqualRect(&area, &app.lookedAt))
    {
        matchSourcePixels(app.separateFrames);
    }
}

} // namespace crt::overlay
