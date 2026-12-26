#include "platform/windows/source_frame.h"

#include <windowsx.h>
#include <winrt/base.h>

#include <algorithm>

namespace crt
{

namespace
{

constexpr COLORREF kGreen = RGB(0, 220, 80);
constexpr int kBorder = 8, kCorner = 36; // at 100% scaling
// Drawn as the yellow frame is (shaders/12_controls.slang): a thin outline with a dark line
// beside it, heavier at the corners and the middle of each side. It hugs the source.
constexpr int kLine = 2, kDark = 1, kHeavy = 6, kHalfBar = 24;

void fill(HDC dc, RECT r, COLORREF colour)
{
    SetDCBrushColor(dc, colour);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

} // namespace

namespace
{

// The parts of a window of this size, with a border b wide, that are drawn: each handed to f.
// First the dark line, then the green over it.
template <class F> void framing(int width, int height, int b, int dpi, F f)
{
    auto px = [dpi](int value) { return MulDiv(value, dpi, 96); };
    // A band of the given thickness just outside the source.
    auto ring = [&](int inner, int outer, bool dark)
    {
        const int a = b - outer, z = b - inner;
        f(RECT{a, a, width - a, z}, dark);
        f(RECT{a, height - z, width - a, height - a}, dark);
        f(RECT{a, a, z, height - a}, dark);
        f(RECT{width - z, a, width - a, height - a}, dark);
    };
    ring(px(kLine), px(kLine) + px(kDark), true);
    ring(0, px(kLine), false);
    const int heavy = px(kHeavy), corner = px(kCorner), half = px(kHalfBar), a = b - heavy;
    for (int right = 0; right < 2; ++right)
    {
        for (int bottom = 0; bottom < 2; ++bottom)
        {
            const int x = right ? width - b : a, y = bottom ? height - b : a;
            f(RECT{right ? width - corner : a, y, right ? width - a : corner, y + heavy}, false);
            f(RECT{x, bottom ? height - corner : a, x + heavy, bottom ? height - a : corner}, false);
        }
    }
    for (int side = 0; side < 2; ++side)
    {
        const int x = side ? width - b : a, y = side ? height - b : a;
        f(RECT{width / 2 - half, y, width / 2 + half, y + heavy}, false);
        f(RECT{x, height / 2 - half, x + heavy, height / 2 + half}, false);
    }
}

} // namespace

void SourceFrame::create(HINSTANCE instance, HWND listener)
{
    listener_ = listener;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"crt-me.source";
    RegisterClassExW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, wc.lpszClassName, L"crt-me source", WS_POPUP, 0, 0, 100, 100,
                            nullptr, nullptr, instance, this);
    winrt::check_bool(hwnd_ != nullptr);
    winrt::check_bool(SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA)); // a layered window shows nothing without
    winrt::check_bool(SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE));
}

void SourceFrame::show(bool visible)
{
    ShowWindow(hwnd_, visible ? SW_SHOWNA : SW_HIDE);
}

int SourceFrame::border() const
{
    return MulDiv(kBorder, int(GetDpiForWindow(hwnd_)), 96);
}

RECT SourceFrame::sourceRect() const
{
    RECT r;
    GetWindowRect(hwnd_, &r);
    InflateRect(&r, -border(), -border());
    return r;
}

void SourceFrame::place(int x, int y, int scale)
{
    scale_ = std::max(scale, 1);
    exact_ = false;
    const int b = border();
    SetWindowPos(hwnd_, nullptr, x - b, y - b, signalWidth_ * scale_ + 2 * b, signalHeight_ * scale_ + 2 * b, SWP_NOZORDER | SWP_NOACTIVATE);
}

void SourceFrame::setArea(const RECT& source)
{
    const RECT r = fitted(source);
    SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void SourceFrame::setSignal(int width, int height)
{
    if (width == signalWidth_ && height == signalHeight_)
    {
        return;
    }
    const RECT r = sourceRect();
    signalWidth_ = width;
    signalHeight_ = height;
    if (!exact_) // a snapped area stays on its target
    {
        place(r.left, r.top, scale_);
    }
}

void SourceFrame::aim(POINT at)
{
    // Asking another program what is under the cursor takes a while.
    if (GetTickCount64() - aimedWhen_ < 60)
    {
        return;
    }
    aimedWhen_ = GetTickCount64();
    HWND window = nullptr;
    if (const auto target = snapTargetAt(at, &window))
    {
        aimed_ = window;
        setArea(*target);
    }
}

void SourceFrame::drop()
{
    if (!aimed_)
    {
        return;
    }
    attached_ = aimed_;
    aimed_ = nullptr;
    PostMessageW(listener_, kSnapped, 0, 0);
}

// Resizing moves in whole multiples of the signal, anchored at the opposite side.
void SourceFrame::snap(WPARAM edge, RECT& r)
{
    exact_ = false;
    const int b = 2 * border();
    const bool vertical = edge == WMSZ_TOP || edge == WMSZ_BOTTOM;
    const int wanted = vertical ? r.bottom - r.top - b : r.right - r.left - b;
    const int unit = vertical ? signalHeight_ : signalWidth_;
    scale_ = std::clamp((wanted + unit / 2) / unit, 1, 8);
    const int width = signalWidth_ * scale_ + b, height = signalHeight_ * scale_ + b;

    if (edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT)
    {
        r.left = r.right - width;
    }
    else
    {
        r.right = r.left + width;
    }
    if (edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
    {
        r.top = r.bottom - height;
    }
    else
    {
        r.bottom = r.top + height;
    }
}

RECT SourceFrame::fitted(const RECT& target)
{
    exact_ = true;
    RECT r = target;
    InflateRect(&r, border(), border());
    return r;
}

// Cuts the window down to what is drawn: only that exists for the mouse.
void SourceFrame::shape()
{
    RECT r;
    GetWindowRect(hwnd_, &r);
    const int width = r.right - r.left, height = r.bottom - r.top;
    // Moving keeps the shape. Setting it again makes Windows rebuild and repaint the window.
    if (width == shaped_.cx && height == shaped_.cy)
    {
        return;
    }
    shaped_ = {width, height};
    HRGN whole = CreateRectRgn(0, 0, 0, 0);
    framing(width, height, border(), int(GetDpiForWindow(hwnd_)),
            [whole](const RECT& part, bool)
            {
                HRGN piece = CreateRectRgnIndirect(&part);
                CombineRgn(whole, whole, piece, RGN_OR);
                DeleteObject(piece);
            });
    SetWindowRgn(hwnd_, whole, TRUE); // the system now owns the region
}

void SourceFrame::setOpacity(int opacity)
{
    if (opacity == opacity_)
    {
        return;
    }
    opacity_ = opacity;
    SetLayeredWindowAttributes(hwnd_, 0, BYTE(opacity), LWA_ALPHA);
}

void SourceFrame::paint()
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd_, &ps);
    RECT client;
    GetClientRect(hwnd_, &client);

    framing(client.right, client.bottom, border(), int(GetDpiForWindow(hwnd_)),
            [dc](const RECT& part, bool dark) { fill(dc, part, dark ? RGB(0, 0, 0) : kGreen); });
    EndPaint(hwnd_, &ps);
}

int SourceFrame::zoneAt(POINT p) const
{
    RECT r;
    GetWindowRect(hwnd_, &r);
    const int c = MulDiv(kCorner, int(GetDpiForWindow(hwnd_)), 96);
    const bool left = p.x < r.left + c, right = p.x >= r.right - c;
    const bool top = p.y < r.top + c, bottom = p.y >= r.bottom - c;
    if (top && left)
    {
        return HTTOPLEFT;
    }
    if (top && right)
    {
        return HTTOPRIGHT;
    }
    if (bottom && left)
    {
        return HTBOTTOMLEFT;
    }
    if (bottom && right)
    {
        return HTBOTTOMRIGHT;
    }
    return HTCAPTION; // the rest of the border moves the frame
}

void SourceFrame::hold()
{
    GetCursorPos(&heldFrom_);
    GetWindowRect(hwnd_, &heldRect_);
    held_ = zoneAt(heldFrom_);
    scaleBeforeDrag_ = scale_;
    exactBeforeDrag_ = exact_;
    drag_.press(hwnd_, heldFrom_);
    SetCapture(hwnd_);
    SendMessageW(listener_, kDragging, 1, 0);
}

void SourceFrame::dragHeld()
{
    POINT cursor{};
    GetCursorPos(&cursor);
    const int dx = cursor.x - heldFrom_.x, dy = cursor.y - heldFrom_.y;
    RECT r = heldRect_;
    if (held_ == HTCAPTION)
    {
        OffsetRect(&r, dx, dy);
        scale_ = scaleBeforeDrag_;
        exact_ = exactBeforeDrag_;
        drag_.moving(hwnd_, r, [this](const RECT& target) { return fitted(target); });
    }
    else
    {
        const bool left = held_ == HTTOPLEFT || held_ == HTBOTTOMLEFT;
        const bool top = held_ == HTTOPLEFT || held_ == HTTOPRIGHT;
        (left ? r.left : r.right) += dx;
        (top ? r.top : r.bottom) += dy;
        snap(top ? (left ? WMSZ_TOPLEFT : WMSZ_TOPRIGHT) : (left ? WMSZ_BOTTOMLEFT : WMSZ_BOTTOMRIGHT), r);
    }
    SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void SourceFrame::release()
{
    if (!held_)
    {
        return;
    }
    held_ = 0; // first: releasing the capture calls back here
    RECT now;
    GetWindowRect(hwnd_, &now);
    if (drag_.snapped())
    {
        attached_ = drag_.window();
    }
    else if (!EqualRect(&now, &heldRect_))
    {
        attached_ = nullptr; // a click alone changes nothing
    }
    if (drag_.snapped())
    {
        PostMessageW(listener_, kSnapped, 0, 0);
    }
    drag_.end(hwnd_);
    ReleaseCapture();
    SendMessageW(listener_, kDragging, 0, 0);
}

LRESULT SourceFrame::handle(UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case WM_PAINT:
        paint();
        return 0;
    case WM_NCHITTEST:
        return HTCLIENT; // never a "title bar" or sizing border
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
    {
        POINT cursor{};
        GetCursorPos(&cursor);
        const int zone = held_ ? held_ : zoneAt(cursor);
        SetCursor(LoadCursorW(nullptr, zone == HTCAPTION ? IDC_SIZEALL : zone == HTTOPLEFT || zone == HTBOTTOMRIGHT ? IDC_SIZENWSE : IDC_SIZENESW));
        return TRUE;
    }
    case WM_GETMINMAXINFO:
    {
        // Small enough for any snapped target; resizing by hand has its own minimum.
        const int smallest = hwnd_ ? 2 * border() + 16 : 16;
        reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize = {smallest, smallest};
        return 0;
    }
    case WM_LBUTTONDOWN:
        hold();
        return 0;
    case WM_MOUSEMOVE:
        if (held_)
        {
            dragHeld();
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        release();
        return 0;
    case WM_WINDOWPOSCHANGED:
        shape();
        SendMessageW(listener_, kChanged, 0, 0);
        break;
    }
    return DefWindowProcW(hwnd_, message, wparam, lparam);
}

LRESULT CALLBACK SourceFrame::wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCCREATE)
    {
        auto self = static_cast<SourceFrame*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto self = reinterpret_cast<SourceFrame*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->handle(message, wparam, lparam) : DefWindowProcW(hwnd, message, wparam, lparam);
}

} // namespace crt
