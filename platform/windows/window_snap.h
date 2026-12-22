// Holding Shift while dragging a frame snaps it to the window under the cursor.
#pragma once
#include <windows.h>

#include <cstdlib>
#include <functional>
#include <optional>

// The window under a screen point, ignoring our own. Over its title bar or border the result
// is the whole window; over its inside it is the element there, such as a video in a page, or
// failing that the whole content (client) area.
std::optional<RECT> snapTargetAt(POINT point);

// Follows one move drag of a window. fit turns a target area into the window rectangle to use.
class DragSnap {
public:
    // For WM_NCLBUTTONDOWN. Windows starts the move only after the mouse has travelled a
    // little, so the grab point has to be taken from the click itself.
    void press(HWND hwnd, POINT at);
    // For WM_MOVING. Releasing Shift restores the original size under the cursor.
    void moving(HWND hwnd, RECT& proposed, const std::function<RECT(const RECT&)>& fit);
    void end(HWND hwnd);
    bool snapped() const { return snapped_; }

private:
    RECT start_{}, last_{};
    // Asking another program what is under the cursor takes a while, so the answer is kept.
    std::optional<RECT> target_;
    POINT askedAt_{};
    ULONGLONG askedWhen_ = 0;
    POINT grab_{};
    bool snapped_ = false;
};
