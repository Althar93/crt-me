// The shadow that carries the black around the tube out onto the desktop: a click-through window
// under the output, clear where the output is, fading with the distance from the curved picture.
#pragma once
#include <windows.h>

#include <array>

#include "core/tube.h"

namespace crt
{

// How far the fade reaches beyond the picture, in mm on the face of the set. The output's own
// shader uses the same, so that the two meet without a seam.
inline float shadowWidthMm(const crt::Tube& tube)
{
    return tube.heightMm / 14;
}

class Shadow
{
  public:
    void create(HINSTANCE instance);
    // Keeps the shadow under the output, or hides it. Cheap when nothing has changed.
    void follow(HWND output, const crt::Tube& tube, bool curved, bool wanted);
    HWND hwnd() const
    {
        return hwnd_;
    }

  private:
    HWND hwnd_ = nullptr;
    std::array<float, 8> shape_{}; // what the picture in the window was drawn for
    RECT at_{};
};

} // namespace crt
