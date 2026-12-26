#pragma once
#include <windows.h>

#include "platform/windows/window_snap.h"

namespace crt
{

// The green frame that marks the part of the screen used as the video source. Its middle is
// cut out of the window, so only the border exists for the mouse. Resizing by hand keeps the
// source area a whole multiple of the signal resolution, which keeps pixel art exact;
// Shift-snapping gives it the exact size of its target.
class SourceFrame
{
  public:
    // Sent to the listener window.
    static constexpr UINT kChanged = WM_APP + 2; // moved or resized
    static constexpr UINT kDragging = WM_APP + 3;
    static constexpr UINT kSnapped = WM_APP + 4; // dropped onto a target with Shift

    void create(HINSTANCE instance, HWND listener);
    void show(bool visible);
    void setOpacity(int opacity); // 0 (gone, though still in place) to 255
    // Changes the signal resolution, keeping the top-left corner and the scale.
    void setSignal(int width, int height);
    // Puts the source area at (x, y) at the given multiple of the signal resolution.
    void place(int x, int y, int scale);
    void setArea(const RECT& source); // an exact source area, in screen pixels
    // Aiming from elsewhere: puts the frame round whatever is under the point, then drop() takes
    // it up as a Shift-snap would.
    void aim(POINT at);
    void drop();
    bool aimed() const
    {
        return aimed_ != nullptr;
    }

    HWND hwnd() const
    {
        return hwnd_;
    }
    int scale() const
    {
        return scale_;
    }
    bool exact() const
    {
        return exact_;
    } // sized to a target, not to the signal
    RECT sourceRect() const; // screen coordinates, without the border
    // The window the frame was last snapped to; null once it is moved or resized elsewhere.
    HWND attached() const
    {
        return attached_;
    }
    void attach(HWND window)
    {
        attached_ = window;
    }
    int border() const;

  private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
    void paint();
    // Dragging and resizing are done here: Windows' own would take the keyboard from the
    // program being captured.
    int zoneAt(POINT screen) const; // an HT code: which edge or corner, or HTCAPTION to move
    void hold();
    void dragHeld();
    void release();
    void shape();
    void snap(WPARAM edge, RECT& r);
    // The window rectangle whose source area is exactly target.
    RECT fitted(const RECT& target);

    HWND hwnd_ = nullptr;
    HWND listener_ = nullptr;
    int signalWidth_ = 320, signalHeight_ = 288;
    int scale_ = 2;
    int scaleBeforeDrag_ = 2;
    int opacity_ = 255;
    bool exact_ = false; // sized to a snapped target, not to a multiple of the signal
    bool exactBeforeDrag_ = false;
    SIZE shaped_{}; // the size the window's cut-out was last made for
    DragSnap drag_;
    HWND attached_ = nullptr;
    HWND aimed_ = nullptr;
    ULONGLONG aimedWhen_ = 0;
    int held_ = 0; // the HT code being dragged, or 0
    POINT heldFrom_{};
    RECT heldRect_{};
};

} // namespace crt
