#include "app/picture.h"

#include <algorithm>
#include <cmath>

namespace crt
{

void keepProportions(View& view, double sourceShape, const Tube& tube)
{
    const double screen = double(tube.widthMm) / tube.heightMm;
    view.kept[0] = view.kept[1] = 1;
    const bool keep = tube.fit == Fit::Keep || (tube.fit == Fit::Auto && std::abs(screen - 4.0 / 3.0) >= 0.02);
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

Signalled signalled(const View& view, const Tube& tube, const Settings& settings, bool pictureFile, float enlargement)
{
    Signalled s{settings, tube};
    if (settings.standard != Standard::Native && view.widthGiven)
    {
        return s;
    }
    if (settings.standard == Standard::C64Pal)
    {
        s.settings.signalWidth = 410; // the VIC-II's pixels across the active line
    }
    if (settings.standard == Standard::C64Pal || (view.card && !pictureFile) || view.cropSize[0] < 1 || view.cropSize[1] < 1)
    {
        return s;
    }
    // PAL and NTSC set the line count, but their width is the source's own.
    if (settings.standard != Standard::Native)
    {
        s.settings.signalWidth = int(std::lround(std::max(view.cropSize[0] / enlargement, 64.0f)));
        return s;
    }
    s.settings.signalWidth = std::max(int(std::lround(view.cropSize[0] / enlargement)), 64);
    s.settings.signalHeight = std::max(int(std::lround(view.cropSize[1] / enlargement)), 16);
    // A real set's beam is the size it is, whatever it is fed. A matching set is imagined as built
    // for the source, so its beam is as fine as the source's pixels and lines.
    if (tube.fit == Fit::Match)
    {
        const float across = 320.0f / s.settings.signalWidth, down = 240.0f / s.settings.signalHeight;
        s.tube.spotHorizontal *= across;
        s.tube.videoAmp *= across;
        s.tube.spotDark *= down;
        s.tube.spotBright *= down;
    }
    return s;
}

} // namespace crt
