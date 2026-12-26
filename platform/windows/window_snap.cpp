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
    POINT point;
    HWND found = nullptr;
    RECT frame{};
};

// EnumWindows visits from the top of the stack down, so the first match is the visible one.
BOOL CALLBACK visit(HWND hwnd, LPARAM parameter)
{
    auto& search = *reinterpret_cast<Search*>(parameter);
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
    {
        return TRUE;
    }
    wchar_t name[64]{};
    GetClassNameW(hwnd, name, 64);
    // Our own windows, and the desktop behind everything.
    if (std::wcsncmp(name, L"crt-me.", 7) == 0 || std::wcscmp(name, L"Progman") == 0 || std::wcscmp(name, L"WorkerW") == 0)
    {
        return TRUE;
    }
    if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT)
    {
        return TRUE; // click-through overlays
    }
    wchar_t className[32];
    if (GetClassNameW(hwnd, className, 32) && !wcscmp(className, L"crt-me.overlay"))
    {
        return TRUE; // our own picture is not a source
    }
    DWORD cloaked = 0;
    DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked)
    {
        return TRUE; // on another virtual desktop, or suspended
    }
    RECT frame;
    // The visible frame: GetWindowRect also counts the invisible resize borders.
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))))
    {
        GetWindowRect(hwnd, &frame);
    }
    if (!PtInRect(&frame, search.point))
    {
        return TRUE;
    }
    search.found = hwnd;
    search.frame = frame;
    return FALSE;
}

// Smaller parts of a page than this are buttons and captions, not the picture.
constexpr LONG kLeastWidth = 200, kLeastHeight = 150;

// The element of a page or app under the point, found through UI Automation. Of everything
// there, the smallest part still big enough to be a picture wins, such as a video player under
// its own controls. It walks down from the window, so our own frames on top do not matter.
class Elements
{
  public:
    std::optional<RECT> at(HWND window, POINT point)
    {
        if (!automation_ && FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(automation_.put()))))
        {
            return std::nullopt;
        }
        winrt::com_ptr<IUIAutomationElement> root;
        if (!children_)
        {
            automation_->CreateTrueCondition(children_.put());
            automation_->CreateCacheRequest(cache_.put());
            cache_->AddProperty(UIA_BoundingRectanglePropertyId);
        }
        if (FAILED(automation_->ElementFromHandle(window, root.put())) || !root)
        {
            return std::nullopt;
        }
        point_ = point;
        best_.reset();
        budget_ = 400;
        deadline_ = GetTickCount64() + 250;
        walk(root.get(), 0);
        return best_;
    }

  private:
    void walk(IUIAutomationElement* parent, int depth)
    {
        if (depth > 48 || --budget_ < 0 || GetTickCount64() > deadline_)
        {
            return;
        }
        winrt::com_ptr<IUIAutomationElementArray> list;
        if (FAILED(parent->FindAllBuildCache(TreeScope_Children, children_.get(), cache_.get(), list.put())) || !list)
        {
            return;
        }
        int count = 0;
        list->get_Length(&count);
        for (int i = 0; i < count; ++i)
        {
            winrt::com_ptr<IUIAutomationElement> child;
            RECT r{};
            if (FAILED(list->GetElement(i, child.put())) || FAILED(child->get_CachedBoundingRectangle(&r)))
            {
                continue;
            }
            if (!PtInRect(&r, point_))
            {
                continue;
            }
            const LONG width = r.right - r.left, height = r.bottom - r.top;
            if (width >= kLeastWidth && height >= kLeastHeight &&
                (!best_ || LONGLONG(width) * height <= LONGLONG(best_->right - best_->left) * (best_->bottom - best_->top)))
            {
                best_ = r;
            }
            walk(child.get(), depth + 1);
        }
    }

    winrt::com_ptr<IUIAutomation> automation_;
    winrt::com_ptr<IUIAutomationCondition> children_;
    winrt::com_ptr<IUIAutomationCacheRequest> cache_;
    std::optional<RECT> best_;
    POINT point_{};
    int budget_ = 0;
    ULONGLONG deadline_ = 0;
};

std::optional<RECT> elementAt(HWND window, POINT point)
{
    // Never released: COM may already be gone when the program's statics are torn down.
    static Elements& elements = *new Elements;
    return elements.at(window, point);
}

} // namespace

std::optional<RECT> snapTargetAt(POINT point, HWND* window)
{
    Search search{point};
    EnumWindows(visit, reinterpret_cast<LPARAM>(&search));
    if (!search.found)
    {
        return std::nullopt;
    }
    if (window)
    {
        *window = search.found;
    }

    RECT client;
    if (GetClientRect(search.found, &client) && !IsRectEmpty(&client))
    {
        MapWindowPoints(search.found, nullptr, reinterpret_cast<POINT*>(&client), 2);
        if (PtInRect(&client, point))
        {
            RECT part;
            const auto element = elementAt(search.found, point);
            if (element && IntersectRect(&part, &*element, &client))
            {
                return part;
            }
            return client;
        }
    }
    return search.frame;
}

void DragSnap::press(HWND hwnd, POINT at)
{
    GetWindowRect(hwnd, &start_);
    grab_ = {at.x - start_.left, at.y - start_.top};
    target_.reset();
    snapped_ = false;
}

void DragSnap::moving(HWND hwnd, RECT& proposed, const std::function<RECT(const RECT&)>& fit)
{
    POINT cursor;
    GetCursorPos(&cursor);
    std::optional<RECT> target;
    if (GetAsyncKeyState(VK_SHIFT) < 0)
    { // async: the frames never hold the keyboard
        const bool moved = std::abs(cursor.x - askedAt_.x) + std::abs(cursor.y - askedAt_.y) > 12;
        if (!target_ || (moved && GetTickCount64() - askedWhen_ > 80) || GetTickCount64() - askedWhen_ > 500)
        {
            target_ = snapTargetAt(cursor, &targetWindow_);
            askedAt_ = cursor;
            askedWhen_ = GetTickCount64();
        }
        target = target_;
    }
    else
    {
        target_.reset();
    }

    snapped_ = target.has_value();
    if (target)
    {
        proposed = fit(*target);
    }
    else
    {
        const int left = cursor.x - grab_.x, top = cursor.y - grab_.y;
        proposed = {left, top, left + start_.right - start_.left, top + start_.bottom - start_.top};
    }
    last_ = proposed;
    // The move loop only moves the window, so a change of size is applied here.
    RECT now;
    GetWindowRect(hwnd, &now);
    if (now.right - now.left != proposed.right - proposed.left || now.bottom - now.top != proposed.bottom - proposed.top)
    {
        SetWindowPos(hwnd, nullptr, proposed.left, proposed.top, proposed.right - proposed.left, proposed.bottom - proposed.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void DragSnap::end(HWND hwnd)
{
    if (snapped_)
    {
        SetWindowPos(hwnd, nullptr, last_.left, last_.top, last_.right - last_.left, last_.bottom - last_.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    snapped_ = false;
}

} // namespace crt
