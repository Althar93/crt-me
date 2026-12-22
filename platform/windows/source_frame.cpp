#include "platform/windows/source_frame.h"

#include <windowsx.h>
#include <winrt/base.h>

#include <algorithm>

namespace {

constexpr COLORREF kGreen = RGB(0, 220, 80);
constexpr COLORREF kHandle = RGB(190, 255, 205);
constexpr int kBorder = 8, kCorner = 28; // at 100% scaling

void fill(HDC dc, RECT r, COLORREF colour)
{
    SetDCBrushColor(dc, colour);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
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
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        wc.lpszClassName, L"crt-me source", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, instance, this);
    winrt::check_bool(hwnd_ != nullptr);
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
    SetWindowPos(hwnd_, nullptr, x - b, y - b, signalWidth_ * scale_ + 2 * b,
        signalHeight_ * scale_ + 2 * b, SWP_NOZORDER | SWP_NOACTIVATE);
}

void SourceFrame::setArea(const RECT& source)
{
    const RECT r = fitted(source);
    SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
        SWP_NOZORDER | SWP_NOACTIVATE);
}

void SourceFrame::setSignal(int width, int height)
{
    if (width == signalWidth_ && height == signalHeight_)
        return;
    const RECT r = sourceRect();
    signalWidth_ = width;
    signalHeight_ = height;
    if (!exact_) // a snapped area stays on its target
        place(r.left, r.top, scale_);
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
        r.left = r.right - width;
    else
        r.right = r.left + width;
    if (edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
        r.top = r.bottom - height;
    else
        r.bottom = r.top + height;
}

RECT SourceFrame::fitted(const RECT& target)
{
    exact_ = true;
    RECT r = target;
    InflateRect(&r, border(), border());
    return r;
}

// Cuts the middle out of the window, so that only the border exists.
void SourceFrame::shape()
{
    RECT r;
    GetWindowRect(hwnd_, &r);
    const int width = r.right - r.left, height = r.bottom - r.top, b = border();
    // Moving keeps the shape. Setting it again makes Windows rebuild and repaint the window.
    if (width == shaped_.cx && height == shaped_.cy)
        return;
    shaped_ = {width, height};
    HRGN outer = CreateRectRgn(0, 0, width, height);
    HRGN inner = CreateRectRgn(b, b, width - b, height - b);
    CombineRgn(outer, outer, inner, RGN_DIFF);
    DeleteObject(inner);
    SetWindowRgn(hwnd_, outer, TRUE); // the system now owns the region
}

void SourceFrame::paint()
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd_, &ps);
    RECT client;
    GetClientRect(hwnd_, &client);
    const int c = MulDiv(kCorner, int(GetDpiForWindow(hwnd_)), 96);

    fill(dc, client, kGreen);
    for (int right = 0; right < 2; ++right)
        for (int bottom = 0; bottom < 2; ++bottom) {
            const int x = right ? client.right - c : 0, y = bottom ? client.bottom - c : 0;
            fill(dc, {x, y, x + c, y + c}, kHandle);
        }
    EndPaint(hwnd_, &ps);
}

LRESULT SourceFrame::handle(UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_PAINT:
        paint();
        return 0;
    case WM_NCHITTEST: {
        RECT r;
        GetWindowRect(hwnd_, &r);
        const int x = GET_X_LPARAM(lparam), y = GET_Y_LPARAM(lparam);
        const int c = MulDiv(kCorner, int(GetDpiForWindow(hwnd_)), 96);
        const bool left = x < r.left + c, right = x >= r.right - c;
        const bool top = y < r.top + c, bottom = y >= r.bottom - c;
        if (top && left) return HTTOPLEFT;
        if (top && right) return HTTOPRIGHT;
        if (bottom && left) return HTBOTTOMLEFT;
        if (bottom && right) return HTBOTTOMRIGHT;
        return HTCAPTION; // the rest of the border moves the frame
    }
    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCAPTION) {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            return TRUE;
        }
        break;
    case WM_SIZING:
        snap(wparam, *reinterpret_cast<RECT*>(lparam));
        return TRUE;
    case WM_GETMINMAXINFO: {
        // Small enough for any snapped target; resizing by hand has its own minimum.
        const int smallest = hwnd_ ? 2 * border() + 16 : 16;
        reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize = {smallest, smallest};
        return 0;
    }
    case WM_NCLBUTTONDOWN:
        drag_.press(hwnd_, {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)});
        scaleBeforeDrag_ = scale_;
        exactBeforeDrag_ = exact_;
        break; // Windows runs the drag from here
    case WM_ENTERSIZEMOVE:
        SendMessageW(listener_, kDragging, 1, 0);
        return 0;
    case WM_MOVING: {
        scale_ = scaleBeforeDrag_;
        exact_ = exactBeforeDrag_;
        drag_.moving(hwnd_, *reinterpret_cast<RECT*>(lparam), [this](const RECT& r) { return fitted(r); });
        return TRUE;
    }
    case WM_EXITSIZEMOVE:
        if (drag_.snapped())
            PostMessageW(listener_, kSnapped, 0, 0);
        drag_.end(hwnd_);
        SendMessageW(listener_, kDragging, 0, 0);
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
    if (message == WM_NCCREATE) {
        auto self = static_cast<SourceFrame*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto self = reinterpret_cast<SourceFrame*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->handle(message, wparam, lparam) : DefWindowProcW(hwnd, message, wparam, lparam);
}
