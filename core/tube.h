// The simulated tube. No OS or GPU code here.
// Values are assumptions for a generic 14" slot-mask TV (docs/03-reference-tube.md).
#pragma once
#include <algorithm>
#include <array>

#include "core/defects.h"

namespace crt
{

struct Chromaticity
{
    double x, y;
};

inline constexpr Chromaticity kWhiteD65 = {0.3127, 0.3290};
inline constexpr Chromaticity kWhite9300K = {0.2831, 0.2971};

inline constexpr Chromaticity kSmpteC[3] = {{0.630, 0.340}, {0.310, 0.595}, {0.155, 0.070}};
enum class Mask
{
    Slot,
    Grille,
    Dot
};
enum class Fit
{
    Auto,
    Keep,
    Stretch,
    Match
}; // for a source of another shape; match: the screen takes its shape
enum class Faceplate
{
    Spherical,
    Cylindrical,
    Flat
}; // cylindrical: curved across, straight down

struct Tube
{
    float widthMm = 270.0f, heightMm = 203.0f;
    Fit fit = Fit::Auto; // auto: a 4:3 set stretches it to fill, any other keeps its shape
    Mask mask = Mask::Slot;
    // Per cent of the picture hidden at each side, and at the top and bottom, when overscan is on.
    float overscanAcross = 5, overscanDown = 5;
    int damperWires = 0; // the fine wires whose shadows cross an aperture grille
    float triadPitchMm = 0.6f;
    float slotPitchMm = 0.7f;
    float stripeFill = 0.70f; // lit part of each colour stripe's third of a triad
    float slotFill = 0.85f;   // lit part of each slot period
    float slotRound = 0.0f;   // ends of the slots: 0 square, 1 half circles

    // Spot widths (Gaussian sigma). Vertical in scanlines of a 240-line picture, growing
    // with beam current; the renderer rescales them for other line counts.
    float spotDark = 0.14f;
    float spotBright = 0.21f;
    // Horizontal, as a fraction of the picture width.
    float spotHorizontal = 0.35f / 320.0f;
    float videoAmp = 0.30f / 320.0f; // RGB input bandwidth

    // Faceplate: two concentric surfaces.
    Faceplate faceplate = Faceplate::Spherical;
    float faceRadiusMm = 600.0f;
    float thicknessMm = 11.0f;
    float index = 1.53f;
    float transmission = 0.60f;   // tint, straight through
    float phosphorAlbedo = 0.35f; // light the screen scatters back (stripes and black matrix)
    float viewingDistanceMm = 700.0f;
    // Light from the whole screen showing white, cd/m2. Assumed: no figure was found for any set
    // here. 100 sits between studio aims of about 80 (EBU) and 120 (SMPTE RP 166).
    float whiteNits = 100.0f;

    Chromaticity phosphor[3] = {kSmpteC[0], kSmpteC[1], kSmpteC[2]};
    // Emulated trails: light left over from one field to the next, red, green, blue.
    float persistence[3] = {kTrail[0], kTrail[1], kTrail[2]};
};

// The share of the screen that glows, for one colour.
inline float maskOpen(const Tube& t)
{
    if (t.mask == Mask::Grille)
    {
        return t.stripeFill / 3.0f;
    }
    if (t.mask == Mask::Dot)
    {
        return 0.3023f * t.stripeFill * t.stripeFill; // round dots, touching at a fill of 1
    }
    // Less the corners that rounding takes off: (4 - pi) times the radius squared.
    const float corner = t.slotRound * t.stripeFill / 6.0f;
    return t.stripeFill / 3.0f * t.slotFill - 0.8584f * corner * corner * t.triadPitchMm / t.slotPitchMm;
}

using Matrix3 = std::array<std::array<double, 3>, 3>;

inline double det(const Matrix3& m)
{
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

// Linear phosphor light to linear sRGB, scaled so tube white just fits the display.
inline Matrix3 phosphorToSrgb(const Chromaticity (&primary)[3], Chromaticity white)
{
    Matrix3 p{};
    for (int c = 0; c < 3; ++c)
    {
        p[0][c] = primary[c].x / primary[c].y;
        p[1][c] = 1.0;
        p[2][c] = (1.0 - primary[c].x - primary[c].y) / primary[c].y;
    }
    // Scale each primary so that equal drive gives the white point (Cramer's rule).
    const double w[3] = {white.x / white.y, 1.0, (1.0 - white.x - white.y) / white.y};
    double scale[3];
    for (int c = 0; c < 3; ++c)
    {
        Matrix3 replaced = p;
        for (int r = 0; r < 3; ++r)
        {
            replaced[r][c] = w[r];
        }
        scale[c] = det(replaced) / det(p);
    }

    constexpr Matrix3 xyzToSrgb{{{3.2406, -1.5372, -0.4986}, {-0.9689, 1.8758, 0.0415}, {0.0557, -0.2040, 1.0570}}};
    Matrix3 out{};
    double peak = 0.0;
    for (int r = 0; r < 3; ++r)
    {
        double sum = 0.0;
        for (int c = 0; c < 3; ++c)
        {
            for (int k = 0; k < 3; ++k)
            {
                out[r][c] += xyzToSrgb[r][k] * p[k][c] * scale[c];
            }
            sum += out[r][c];
        }
        peak = std::max(peak, sum);
    }
    for (auto& row : out)
    {
        for (auto& v : row)
        {
            v /= peak;
        }
    }
    return out;
}

enum class Connection
{
    Rgb,
    SVideo,
    Composite,
    Rf
};
// C64Pal: PAL colour with the VIC-II's timing. Native: not a broadcast standard, the source's own
// resolution, with NTSC's timing and colour for everything else.
enum class Standard
{
    Pal,
    Ntsc,
    C64Pal,
    Native
};

struct Settings
{
    bool enabled = true;
    Connection connection = Connection::Composite;
    Standard standard = Standard::Pal;
    int signalWidth = 320, signalHeight = 288; // NTSC has 240 lines
    bool interlaced = false;                   // two fields of signalHeight lines, half a line apart: 480i, 576i
    // Only broadcast PAL and NTSC interlace: whatever was chosen, the rest are progressive.
    bool interlacing() const
    {
        return interlaced && (standard == Standard::Pal || standard == Standard::Ntsc);
    }
    int pictureLines() const
    {
        return interlacing() ? 2 * signalHeight : signalHeight;
    }
    bool white9300K = true;
    int drive[3] = {100, 100, 100}; // the video voltage at the red, green and blue guns, per cent
    int wearPercent = 0;            // emulated: built up by shaking the window; not saved
    bool softEdge = true;           // emulated: the black around the picture fades out onto the desktop
    bool saturation = true;         // green and blue give a little less at high beam current
    bool scatter = true;            // stray electrons lift the whole screen
    bool doming = true;             // the mask warms and bulges under bright areas, shifting colour
    bool faintTail = true;          // a dim glow that lingers after the light has gone
    int grain = 2;                  // emulated: uneven phosphor coating; off, low, medium, high
    bool burnIn = false;            // emulated and sped up: what stays on screen wears the phosphor
    bool bloom = true;              // emulated: with the tone map, a glow around bright spots
    float toneExposure = 8;         // emulated: above 0, the light is scaled by this and tone mapped to suit the monitor
    float exposure = 1.0f;          // the light, scaled as a camera would, for matching photographs
    bool curved = true;
    bool halation = true;
    int room = 0; // 0 dark, 1 dim, 2 lit
    Condition condition = Condition::Typical;
    bool overscan = false;
    int bleed = 1;            // colour bleed: 0 off, 1 typical, 2 heavy (crt::kColourCircuits)
    bool rollingScan = false; // emulated: a slow visible sweep, not the real scan
    bool trails = true;       // emulated: real phosphors have faded before the next field
};

} // namespace crt
