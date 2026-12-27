#ifndef CRTME_PLATFORM_WINDOWS_SOURCE_FRAME_H
#define CRTME_PLATFORM_WINDOWS_SOURCE_FRAME_H
#include <windows.h>

#include "platform/windows/window_snap.h"

namespace crt
{

    //! The green frame that marks the part of the screen used as the video source. Its middle is
    //! cut out of the window, so only the border exists for the mouse. Resizing by hand keeps the
    //! source area a whole multiple of the signal resolution, which keeps pixel art exact;
    //! Shift-snapping gives it the exact size of its target.
    class SourceFrame
    {
      public:
        //! Sent to the listener window.
        static constexpr UINT kChanged  = WM_APP + 2; //!< moved or resized
        static constexpr UINT kDragging = WM_APP + 3;
        static constexpr UINT kSnapped  = WM_APP + 4; //!< dropped onto a target with Shift

        void create( HINSTANCE instance, HWND listener );
        void show( bool visible );
        void setOpacity( int opacity ); //!< 0 (gone, though still in place) to 255
        //! Changes the signal resolution, keeping the top-left corner and the scale.
        void setSignal( int width, int height );
        //! Puts the source area at (x, y) at the given multiple of the signal resolution.
        void place( int x, int y, int scale );
        void setArea( const RECT& source ); //!< an exact source area, in screen pixels
        //! Aiming from elsewhere: puts the frame round whatever is under the point, then drop() takes
        //! it up as a Shift-snap would.
        void aim( POINT at );
        void drop();
        bool aimed() const
        {
            return m_aimed != nullptr;
        }

        HWND hwnd() const
        {
            return m_hwnd;
        }
        int scale() const
        {
            return m_scale;
        }
        bool exact() const
        {
            return m_exact;
        } // sized to a target, not to the signal
        RECT sourceRect() const; //!< screen coordinates, without the border
        //! The window the frame was last snapped to; null once it is moved or resized elsewhere.
        HWND attached() const
        {
            return m_attached;
        }
        void attach( HWND window )
        {
            m_attached = window;
        }
        int border() const;

      private:
        static LRESULT CALLBACK wndProc( HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam );
        LRESULT                 handle( UINT message, WPARAM wparam, LPARAM lparam );
        void                    paint();
        //! Dragging and resizing are done here: Windows' own would take the keyboard from the
        //! program being captured.
        int  zoneAt( POINT screen ) const; //!< an HT code: which edge or corner, or HTCAPTION to move
        void hold();
        void dragHeld();
        void release();
        void shape();
        void snap( WPARAM edge, RECT& r );
        //! The window rectangle whose source area is exactly target.
        RECT fitted( const RECT& target );

        HWND      m_hwnd            = nullptr;
        HWND      m_listener        = nullptr;
        int       m_signalWidth     = 320;
        int       m_signalHeight    = 288;
        int       m_scale           = 2;
        int       m_scaleBeforeDrag = 2;
        int       m_opacity         = 255;
        bool      m_exact           = false; //!< sized to a snapped target, not to a multiple of the signal
        bool      m_exactBeforeDrag = false;
        SIZE      m_shaped{}; //!< the size the window's cut-out was last made for
        DragSnap  m_drag;
        HWND      m_attached  = nullptr;
        HWND      m_aimed     = nullptr;
        ULONGLONG m_aimedWhen = 0;
        int       m_held      = 0; //!< the HT code being dragged, or 0
        POINT     m_heldFrom{};
        RECT      m_heldRect{};
    };

} // namespace crt

#endif // CRTME_PLATFORM_WINDOWS_SOURCE_FRAME_H
