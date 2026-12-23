// Running the tube on a still picture, without a window.
#include "platform/windows/app.h"

namespace overlay {

// Runs the tube on a still image: crt-me --render in.png out.png width height [options]
int renderStill(int argc, wchar_t** argv)
{
    crt::Settings settings;
    long long field = 0;
    crt::PowerState power;
    std::wstring previous;
    int lines = 0, across = 0;
    bool about = false, testCard = false, framed = false; // framed: with the yellow frame and close button
    std::wstring caption;
    Unit unit; // the built-in set unless --unit names a file
    bool snow = false;
    std::wstring corner;
    int hovered = 0, sized = 1;
    bool buttons = false; // the corner buttons without the yellow frame
    bool full = false;    // drawn as when filling the screen
    float lens[3]{};      // magnifying glass: centre and radius in pixels
    for (int i = 6; i < argc; ++i) {
        const std::wstring option = argv[i];
        if (option == L"--boost") settings.brightnessBoost = true;
        else if (option == L"--no-boost") settings.brightnessBoost = false;
        else if (option == L"--exposure" && i + 1 < argc)
            settings.exposure = float(_wtof(argv[++i]));
        else if (option == L"--exact-mask") settings.exactMask = true;
        else if (option == L"--about") about = true;
        else if (option == L"--test-card") testCard = true;
        else if (option == L"--no-soft-edge") settings.softEdge = false;
        else if (option == L"--no-saturation") settings.saturation = false;
        else if (option == L"--no-scatter") settings.scatter = false;
        else if (option == L"--no-doming") settings.doming = false;
        else if (option == L"--no-tail") settings.faintTail = false;
        else if (option == L"--grain" && i + 1 < argc)
            settings.grain = std::clamp(_wtoi(argv[++i]), 0, 3);
        else if (option == L"--burn-in") settings.burnIn = true;
        else if (option == L"--frame") framed = true;
        else if (option == L"--buttons") buttons = true;
        else if (option == L"--full") full = true;
        else if (option == L"--lens" && i + 3 < argc)
            for (float& value : lens)
                value = float(_wtof(argv[++i]));
        else if (option == L"--true-size" && i + 1 < argc)
            sized = std::clamp(_wtoi(argv[++i]), 0, 2); // with --frame, the state of its button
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
    if (about || testCard) {
        const int cardAcross = settings.signalWidth <= 410 ? std::max(settings.signalWidth, 256) : 320;
        renderer.setCard(about ? drawAboutCard(cardAcross, settings.signalHeight, L"Ctrl+Alt+L")
                             : crt::testCard(cardAcross, settings.signalHeight, ntsc),
            UINT(cardAcross), UINT(settings.signalHeight));
        view.card = true;
        view.cropSize[0] = float(cardAcross);
        view.cropSize[1] = float(settings.signalHeight);
    }
    if (unit.tube.fit == crt::Fit::Match && !view.card)
        unit.tube.widthMm = unit.tube.heightMm * view.cropSize[0] / view.cropSize[1];
    keepProportions(view, view.cropSize[0] / view.cropSize[1], unit.tube);
    view.field = field;
    view.power = power;
    view.separateFrames = framed;
    view.buttons = framed || buttons ? 1.0f : 0.0f;
    view.trueSize = sized;
    view.full = full;
    view.readout = !corner.empty();
    view.magnify = lens[2] > 0;
    std::copy(lens, lens + 3, view.lens);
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
    if (view.buttons > 0 && hovered > 0 && hovered <= kTrueButton)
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

} // namespace overlay
