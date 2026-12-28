#include "platform/windows/window_snap.h"

#include <dwmapi.h>
#include <ole2.h>
#include <uiautomationclient.h>
#include <winrt/base.h>

#include <cwchar>

namespace crt
{

    namespace
    {

        struct Search
        {
            POINT m_point;
            HWND  m_found = nullptr;
            RECT  m_frame{};
        };

        // EnumWindows visits from the top of the stack down, so the first match is the visible one.
        BOOL CALLBACK visit( HWND hwnd, LPARAM parameter )
        {
            Search& search = *reinterpret_cast<Search*>( parameter );
            if ( !IsWindowVisible( hwnd ) || IsIconic( hwnd ) )
            {
                return TRUE;
            }
            wchar_t name[64]{};
            GetClassNameW( hwnd, name, 64 );
            // Our own windows, and the desktop behind everything.
            if ( std::wcsncmp( name, L"crt-me.", 7 ) == 0 || std::wcscmp( name, L"Progman" ) == 0 || std::wcscmp( name, L"WorkerW" ) == 0 )
            {
                return TRUE;
            }
            if ( GetWindowLongPtrW( hwnd, GWL_EXSTYLE ) & WS_EX_TRANSPARENT )
            {
                return TRUE; // click-through overlays
            }
            wchar_t className[32];
            if ( GetClassNameW( hwnd, className, 32 ) && !wcscmp( className, L"crt-me.overlay" ) )
            {
                return TRUE; // our own picture is not a source
            }
            DWORD cloaked = 0;
            DwmGetWindowAttribute( hwnd, DWMWA_CLOAKED, &cloaked, sizeof( cloaked ) );
            if ( cloaked )
            {
                return TRUE; // on another virtual desktop, or suspended
            }
            RECT frame;
            // The visible frame: GetWindowRect also counts the invisible resize borders.
            if ( FAILED( DwmGetWindowAttribute( hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof( frame ) ) ) )
            {
                GetWindowRect( hwnd, &frame );
            }
            if ( !PtInRect( &frame, search.m_point ) )
            {
                return TRUE;
            }
            search.m_found = hwnd;
            search.m_frame = frame;
            return FALSE;
        }

        // Smaller parts of a page than this are buttons and captions, not the picture.
        constexpr LONG kLeastWidth  = 200;
        constexpr LONG kLeastHeight = 150;

        // The element of a page or app under the point, found through UI Automation. Of everything
        // there, the smallest part still big enough to be a picture wins, such as a video player under
        // its own controls. It walks down from the window, so our own frames on top do not matter.
        class Elements
        {
          public:
            std::optional<RECT> at( HWND window, POINT point )
            {
                if ( !m_automation &&
                     FAILED( CoCreateInstance( __uuidof( CUIAutomation ), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS( m_automation.put() ) ) ) )
                {
                    return std::nullopt;
                }
                winrt::com_ptr<IUIAutomationElement> root;
                if ( !m_children )
                {
                    m_automation->CreateTrueCondition( m_children.put() );
                    m_automation->CreateCacheRequest( m_cache.put() );
                    m_cache->AddProperty( UIA_BoundingRectanglePropertyId );
                }
                if ( FAILED( m_automation->ElementFromHandle( window, root.put() ) ) || !root )
                {
                    return std::nullopt;
                }
                m_point = point;
                m_best.reset();
                m_budget   = 400;
                m_deadline = GetTickCount64() + 250;
                walk( root.get(), 0 );
                return m_best;
            }

          private:
            void walk( IUIAutomationElement* parent, int depth )
            {
                if ( depth > 48 || --m_budget < 0 || GetTickCount64() > m_deadline )
                {
                    return;
                }
                winrt::com_ptr<IUIAutomationElementArray> list;
                if ( FAILED( parent->FindAllBuildCache( TreeScope_Children, m_children.get(), m_cache.get(), list.put() ) ) || !list )
                {
                    return;
                }
                int count = 0;
                list->get_Length( &count );
                for ( int i = 0; i < count; ++i )
                {
                    winrt::com_ptr<IUIAutomationElement> child;
                    RECT                                 r{};
                    if ( FAILED( list->GetElement( i, child.put() ) ) || FAILED( child->get_CachedBoundingRectangle( &r ) ) )
                    {
                        continue;
                    }
                    if ( !PtInRect( &r, m_point ) )
                    {
                        continue;
                    }
                    const LONG width  = r.right - r.left;
                    const LONG height = r.bottom - r.top;
                    if ( width >= kLeastWidth && height >= kLeastHeight &&
                         ( !m_best || LONGLONG( width ) * height <= LONGLONG( m_best->right - m_best->left ) * ( m_best->bottom - m_best->top ) ) )
                    {
                        m_best = r;
                    }
                    walk( child.get(), depth + 1 );
                }
            }

            winrt::com_ptr<IUIAutomation>             m_automation;
            winrt::com_ptr<IUIAutomationCondition>    m_children;
            winrt::com_ptr<IUIAutomationCacheRequest> m_cache;
            std::optional<RECT>                       m_best;
            POINT                                     m_point{};
            int                                       m_budget   = 0;
            ULONGLONG                                 m_deadline = 0;
        };

        std::optional<RECT> elementAt( HWND window, POINT point )
        {
            // Never released: COM may already be gone when the program's statics are torn down.
            static Elements& elements = *new Elements;
            return elements.at( window, point );
        }

    } // namespace

    std::optional<RECT> snapTargetAt( POINT point, HWND* window )
    {
        Search search{ point };
        EnumWindows( visit, reinterpret_cast<LPARAM>( &search ) );
        if ( !search.m_found )
        {
            return std::nullopt;
        }
        if ( window )
        {
            *window = search.m_found;
        }

        RECT client;
        if ( GetClientRect( search.m_found, &client ) && !IsRectEmpty( &client ) )
        {
            MapWindowPoints( search.m_found, nullptr, reinterpret_cast<POINT*>( &client ), 2 );
            if ( PtInRect( &client, point ) )
            {
                RECT       part;
                const std::optional<RECT> element = elementAt( search.m_found, point );
                if ( element && IntersectRect( &part, &*element, &client ) )
                {
                    return part;
                }
                return client;
            }
        }
        return search.m_frame;
    }

    void DragSnap::press( HWND hwnd, POINT at )
    {
        GetWindowRect( hwnd, &m_start );
        m_grab = { at.x - m_start.left, at.y - m_start.top };
        m_target.reset();
        m_snapped = false;
    }

    void DragSnap::moving( HWND hwnd, RECT& proposed, const std::function<RECT( const RECT& )>& fit )
    {
        POINT cursor;
        GetCursorPos( &cursor );
        std::optional<RECT> target;
        if ( GetAsyncKeyState( VK_SHIFT ) < 0 )
        { // async: the frames never hold the keyboard
            const bool moved = std::abs( cursor.x - m_askedAt.x ) + std::abs( cursor.y - m_askedAt.y ) > 12;
            if ( !m_target || ( moved && GetTickCount64() - m_askedWhen > 80 ) || GetTickCount64() - m_askedWhen > 500 )
            {
                m_target    = snapTargetAt( cursor, &m_targetWindow );
                m_askedAt   = cursor;
                m_askedWhen = GetTickCount64();
            }
            target = m_target;
        }
        else
        {
            m_target.reset();
        }

        m_snapped = target.has_value();
        if ( target )
        {
            proposed = fit( *target );
        }
        else
        {
            const int left = cursor.x - m_grab.x;
            const int top  = cursor.y - m_grab.y;
            proposed       = { left, top, left + m_start.right - m_start.left, top + m_start.bottom - m_start.top };
        }
        m_last = proposed;
        // The move loop only moves the window, so a change of size is applied here.
        RECT now;
        GetWindowRect( hwnd, &now );
        if ( now.right - now.left != proposed.right - proposed.left || now.bottom - now.top != proposed.bottom - proposed.top )
        {
            SetWindowPos( hwnd, nullptr, proposed.left, proposed.top, proposed.right - proposed.left, proposed.bottom - proposed.top,
                          SWP_NOZORDER | SWP_NOACTIVATE );
        }
    }

    void DragSnap::end( HWND hwnd )
    {
        if ( m_snapped )
        {
            SetWindowPos( hwnd, nullptr, m_last.left, m_last.top, m_last.right - m_last.left, m_last.bottom - m_last.top, SWP_NOZORDER | SWP_NOACTIVATE );
        }
        m_snapped = false;
    }

} // namespace crt
