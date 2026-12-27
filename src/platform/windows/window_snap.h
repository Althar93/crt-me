//! Holding Shift while dragging a frame snaps it to the window under the cursor.
#ifndef CRTME_PLATFORM_WINDOWS_WINDOW_SNAP_H
#define CRTME_PLATFORM_WINDOWS_WINDOW_SNAP_H
#include <windows.h>

#include <cstdlib>
#include <functional>
#include <optional>

namespace crt
{

    //! The window under a screen point, ignoring our own. Over its title bar or border the result
    //! is the whole window; over its inside it is the element there, such as a video in a page, or
    //! failing that the whole content (client) area. window receives the window it belongs to.
    std::optional<RECT> snapTargetAt( POINT point, HWND* window = nullptr );

    //! Follows one move drag of a window. fit turns a target area into the window rectangle to use.
    class DragSnap
    {
      public:
        //! For WM_NCLBUTTONDOWN. Windows starts the move only after the mouse has travelled a
        //! little, so the grab point has to be taken from the click itself.
        void press( HWND hwnd, POINT at );
        //! For WM_MOVING. Releasing Shift restores the original size under the cursor.
        void moving( HWND hwnd, RECT& proposed, const std::function<RECT( const RECT& )>& fit );
        void end( HWND hwnd );
        bool snapped() const
        {
            return m_snapped;
        }
        HWND window() const
        {
            return m_targetWindow;
        } // what it is snapped to, while snapped

      private:
        RECT m_start{};
        RECT m_last{};
        //! Asking another program what is under the cursor takes a while, so the answer is kept.
        std::optional<RECT> m_target;
        HWND                m_targetWindow = nullptr;
        POINT               m_askedAt{};
        ULONGLONG           m_askedWhen = 0;
        POINT               m_grab{};
        bool                m_snapped = false;
    };

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_WINDOW_SNAP_H
