// What one frame of the tube is told: the constants handed to every shader pass, worked out from
// the settings, the set and the moment. No OS or GPU code here.
#pragma once
#include <algorithm>
#include <cmath>

#include "core/chroma.h"
#include "core/glass.h"
#include "core/signal.h"

namespace crt
{

// What to draw of the source, and the moment to draw it at.
struct TubeInput
{
    float cropOrigin[2]{}; // region of the source behind the output, in source pixels
    float cropSize[2]{};
    float kept[2]{1, 1};  // share of that region, about its centre, that is source; the rest is black
    float enlarged = 1;   // source pixels to one of the original picture, where it was found enlarged
    bool linear = false;  // a reference render: linear light, as four floats a pixel
    float toneWhite = -1; // tone map, with the light that comes out as full white; 0: no such
                          // light (plain Reinhard); below 0: no tone map
    float lens[3]{};      // magnified part of the picture: centre and radius (0: none)
    float snow = 0;       // how much of the picture is tuner static, which only the aerial input has
    float muted = 0;      // how far the set blanks the picture while it changes over
    bool shadow = false;  // lets the black around the picture clear with distance
    double seconds = 1.0; // since the previous draw, for the supply and trails
    double time = 0;      // running clock, for hum and degauss
    PowerState power;
    long long field = 0; // counts signal fields, for the moving parts of the signal
};

// Halation is computed on a coarse grid over the picture: it is wide and soft.
inline constexpr unsigned kHaloWidth = 160, kHaloHeight = 120;
inline constexpr int kHaloRadius = 36;

// A game has a number of lines of its own, whether or not it has been enlarged. Like the console,
// give each a scanline and leave the rest black, where they are about as many as the set's:
// rescaling would mix rows. Gives the source pixels to a row when so, and 0 when the source is
// scaled to fill the lines.
inline float sourceRowsPerLine(const TubeInput& view, const Settings& settings)
{
    const float rows = view.cropSize[1] * view.kept[1] / view.enlarged;
    const bool fits = view.kept[1] == 1 && settings.standard != Standard::Native && !settings.interlacing() && rows <= settings.signalHeight &&
                      rows >= settings.signalHeight * 2 / 3;
    return fits ? view.enlarged : 0.0f;
}

// How far the coating's mottle swings the light: off, low, medium, high.
inline constexpr float kGrain[] = {0.0f, 0.015f, 0.03f, 0.06f};

// Layout must match the cbuffer in shaders/params.slang.
struct FrameParams
{
    float crop[4];
    float sizes[4];
    float target[4];
    float mask[4];
    float spot[4];
    float light[4];
    float colour[3][4];
    float view[4];
    float glass[4];
    float room[4];
    float picture[4];
    float carrier[4];
    float rf[4];
    float bands[4];
    float faults[4];
    float faults2[4];
    float power[4];
    float collapse[4];
    float supply[4];
    float trail[4];
    float standard[4];
    float colourFilter[4];
    float unit[4];
    float edge[4];
    float phosphor[4];
    float wear[4];
    float tuning[4];
    float colourError[4];
    float slotEnds[4]; // rounding, triad pitch over slot pitch
    float lens[4];     // centre.xy, radius, button lit
    float tone[4];     // linear light out, which tone map, 1 / white point squared
    float drive[4];    // gain on each gun's voltage
    float overscan[4]; // share hidden at each side, and at the top and bottom
    float chromaTaps[ChromaTaps::kMost];
};

// The source picture as it is handed to the tube, and the room it stands in.
struct FrameSources
{
    float width = 0, height = 0; // of the source picture
    float roomMean = 1;          // the room panorama's average light
};

// width and height are the output's, in pixels.
inline FrameParams frameParams(const TubeInput& view, const Tube& tube, const Settings& settings, const FrameSources& source, unsigned width, unsigned height)
{
    const float signalWidth = float(settings.signalWidth);
    // Static comes out of the tuner, so while there is any the set is on its aerial input.
    const Connection connection = view.snow > 0 ? Connection::Rf : settings.connection;
    const bool encoded = connection != Connection::Rgb;
    // Samples along each line as they reach the video amplifier.
    Signal signal = signalFor(settings.standard);
    // Interlaced PAL has 312.5 lines a field, which moves its colour phase on differently.
    if (settings.interlacing() && signal.pal)
    {
        signal.fieldPhaseStep = 0.375;
    }
    const unsigned lineSamples = encoded ? signal.samplesPerLine : settings.signalWidth;
    const float lineScale = float(settings.signalHeight) / 240.0f;
    const Rf rf;
    const Defects faults = withWear(defectsFor(settings.condition), settings.wearPercent / 100.0f);
    const PowerState& power = view.power;
    // The supply answers over some tens of milliseconds; trails fade once per field.
    const float smoothing = float(1.0 - std::exp(-view.seconds / 0.06));
    const float fields = float(view.seconds * signal.fieldsPerSecond);
    const double lumaHz = connection == Connection::Rf ? signal.rfLumaHz : signal.lumaHz;
    const bool mapped = settings.toneExposure > 0;
    // Bloom goes with the tone map. Its sigma is 0.3 of a scanline, in output pixels.
    const bool bloomed = mapped && settings.bloom && !view.linear && settings.enabled;
    const float bloomSigma = bloomed ? 0.3f * float(height) / float(settings.signalHeight) : 0.0f;
    const bool rowToLine = sourceRowsPerLine(view, settings) > 0;
    FrameParams p{
        {view.cropOrigin[0], view.cropOrigin[1], view.cropSize[0], view.cropSize[1]},
        {source.width, source.height, signalWidth, float(settings.signalHeight)},
        {float(width), float(height), settings.enabled ? 1.0f : 0.0f, 0.0f},
        // Dots are on a triangular lattice, so both directions are counted in the same pitch.
        {tube.widthMm / tube.triadPitchMm, tube.heightMm / (tube.mask == Mask::Dot ? tube.triadPitchMm : tube.slotPitchMm), tube.stripeFill, tube.slotFill},
        {tube.spotDark * lineScale, tube.spotBright * lineScale, tube.spotHorizontal * lineSamples, tube.videoAmp * lineSamples},
        // The tone map's exposure was chosen by eye for a set of 100 nits; others go by their own.
        {settings.exposure * (mapped ? settings.toneExposure * tube.whiteNits / 100.0f : 1.0f),
         // Interlaced: how far this field's lines lie below where progressive ones would.
         settings.interlacing() ? (view.field % 2 ? 0.25f : -0.25f) : 0.0f,
         // Rolling scan (emulated): depth, and one sweep every two seconds. Kept far below the
         // 3 flashes a second that can trouble people with photosensitive epilepsy.
         settings.rollingScan ? 0.35f : 0.0f, float(std::fmod(view.time * 0.5, 1.0))},
        {},
        {float(2.0 * apparentHalfSize(tube, tube.widthMm / 2, tube.faceplate == Faceplate::Flat)),
         float(2.0 * apparentHalfSize(tube, tube.heightMm / 2, tube.faceplate != Faceplate::Spherical)), tube.viewingDistanceMm, tube.faceRadiusMm},
        {tube.thicknessMm, tube.index, settings.curved ? 1.0f : 0.0f, settings.halation ? 1.0f : 0.0f},
        // Radiance relative to the tube's white.
        {settings.room == 2   ? 0.25f
         : settings.room == 1 ? 0.01f
                              : 0.0f,
         // Scales the panorama so that its average light is the room's.
         (settings.room == 2   ? 0.25f
          : settings.room == 1 ? 0.01f
                               : 0.0f) /
             source.roomMean,
         tube.transmission, tube.phosphorAlbedo},
        {tube.widthMm, tube.heightMm, float(kHaloRadius), float(lineSamples)},
        {float(signal.subcarrierHz / signal.sampleHz()), float(signal.fieldPhase(view.field)), float(connection), float(view.field % 997)},
        {rf.noise, rf.ghost, float(rf.ghostSeconds * signal.sampleHz()), rf.soundBeat},
        {float(lumaHz / signal.sampleHz()), float(signal.decodeChromaHz / signal.sampleHz()), 0.0f, 0.0f},
        {faults.convergenceMm / tube.widthMm, faults.defocus, faults.breathing, faults.limiter},
        {faults.pincushion, faults.tilt, faults.hum, faults.jitterPixels / signalWidth},
        {power.width, power.height, power.brightness, power.degauss},
        {power.glow, power.radius, power.split, float(std::fmod(view.time, 1000.0) * signal.mainsHz / 50.0)},
        {smoothing, 0.0f, float(signal.soundBeatHz / signal.subcarrierHz), rowToLine ? view.enlarged : 0.0f},
        {settings.trails ? std::pow(tube.persistence[0], fields) : 0.0f, settings.trails ? std::pow(tube.persistence[1], fields) : 0.0f,
         settings.trails ? std::pow(tube.persistence[2], fields) : 0.0f, 0.0f},
        {float(signal.linePhase), signal.pal ? 1.0f : 0.0f, float(signal.encodeFirstHz / signal.sampleHz()), float(signal.encodeSecondHz / signal.sampleHz())},
        {},
        {float(tube.mask), float(tube.faceplate), float(tube.damperWires)},
        // Only a window can be seen through; a saved picture is black to its edges.
        {view.shadow && settings.softEdge ? shadowWidthMm(tube) : 0.0f, 0.0f, view.kept[0], view.kept[1]},
        // Strengths are assumed: none of these has a measured figure for a particular set.
        {settings.saturation ? 0.06f : 0.0f, settings.saturation ? 0.12f : 0.0f, settings.scatter ? 0.02f : 0.0f, kGrain[std::clamp(settings.grain, 0, 3)]},
        // Doming: how far the colour strays. Burn-in: light lost after long use. The tail: the
        // level it starts from, and what is left of it after this frame.
        {settings.doming ? 0.3f : 0.0f, settings.burnIn ? 0.3f : 0.0f, settings.faintTail ? 0.0015f : 0.0f, float(std::exp(-view.seconds / 0.4))},
        // The IF passes the video band and the 0.75 MHz left of the other sideband; each of
        // the two parts of the noise is low-passed at half of that.
        {view.snow, view.muted, float(0.5 * (signal.rfLumaHz + 0.75e6) / signal.sampleHz()), 0.0f},
        {faults.phaseError, 1.0f - faults.delayLoss, faults.delayPhase, 0.0f},
        {tube.slotRound, tube.triadPitchMm / tube.slotPitchMm, 0.0f, 0.0f},
        {view.lens[0], view.lens[1], view.lens[2], 0.0f},
        {view.linear ? 1.0f : 0.0f,
         mapped                ? 2.0f
         : view.toneWhite >= 0 ? 1.0f
                               : 0.0f,
         view.toneWhite > 0 ? 1.0f / (view.toneWhite * view.toneWhite) : 0.0f, bloomSigma},
        {settings.drive[0] / 100.0f, settings.drive[1] / 100.0f, settings.drive[2] / 100.0f, 0.0f},
        {settings.overscan ? tube.overscanAcross / 100 : 0.0f, settings.overscan ? tube.overscanDown / 100 : 0.0f, 0.0f, 0.0f}};
    if (settings.bleed)
    {
        const ChromaTaps taps = chromaTaps(kColourCircuits[settings.bleed - 1], signal.sampleHz());
        p.colourFilter[0] = float(taps.first);
        p.colourFilter[1] = float(taps.count);
        std::copy(taps.weight.begin(), taps.weight.end(), p.chromaTaps);
    }
    const auto matrix = phosphorToSrgb(tube.phosphor, settings.white9300K ? kWhite9300K : kWhiteD65);
    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 3; ++column)
        {
            p.colour[row][column] = float(matrix[row][column]);
        }
    }
    return p;
}

} // namespace crt
