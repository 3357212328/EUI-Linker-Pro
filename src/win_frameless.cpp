#include "win_frameless.h"

#include <QCoreApplication>
#include <QWindow>

#include <dwmapi.h>
#include <windowsx.h>

namespace fl {

WinFramelessFilter::WinFramelessFilter(int titleBarHeightDip, int buttonAreaWidthDip)
    : titleBarHeightDip_(titleBarHeightDip), buttonAreaWidthDip_(buttonAreaWidthDip) {}

WinFramelessFilter::~WinFramelessFilter() {
    detach();
}

void WinFramelessFilter::attach(QWindow* window) {
    detach();
    if (!window) {
        return;
    }

    window_ = window;
    hwnd_ = reinterpret_cast<HWND>(window->winId());
    if (!hwnd_) {
        return;
    }

    if (QCoreApplication::instance()) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        installed_ = true;
    }

    // Keep WS_THICKFRAME | WS_CAPTION | WS_MAXIMIZEBOX | WS_MINIMIZEBOX so Aero Snap and DWM shadows stay intact
    LONG_PTR style = GetWindowLongPtrW(hwnd_, GWL_STYLE);
    style |= (WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MAXIMIZEBOX | WS_MINIMIZEBOX);
    SetWindowLongPtrW(hwnd_, GWL_STYLE, style);

    // Extend 1px bottom margin into client area to preserve native DWM drop shadow on frameless window
    const MARGINS margins{0, 0, 0, 1};
    DwmExtendFrameIntoClientArea(hwnd_, &margins);

    // Enable Windows 11 rounded corners (DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2)
    const DWORD cornerPref = 2;
    DwmSetWindowAttribute(hwnd_, 33, &cornerPref, sizeof(cornerPref));

    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void WinFramelessFilter::detach() {
    if (installed_ && QCoreApplication::instance()) {
        QCoreApplication::instance()->removeNativeEventFilter(this);
    }
    installed_ = false;
    hwnd_ = nullptr;
    window_ = nullptr;
}

bool WinFramelessFilter::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) {
    if (!hwnd_ || !message || eventType != "windows_generic_MSG") {
        return false;
    }

    const auto* msg = static_cast<const MSG*>(message);
    if (msg->hwnd != hwnd_) {
        return false;
    }

    if (msg->message == WM_ERASEBKGND) {
        *result = 1;
        return true;
    }

    if (msg->message == WM_NCCALCSIZE && msg->wParam == TRUE) {
        auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
        if (IsZoomed(hwnd_)) {
            const UINT dpi = GetDpiForWindow(hwnd_) ? GetDpiForWindow(hwnd_) : 96;
            const int pad = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
            const int fx = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + pad;
            const int fy = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + pad;
            params->rgrc[0].left += fx;
            params->rgrc[0].top += fy;
            params->rgrc[0].right -= fx;
            params->rgrc[0].bottom -= fy;
        }
        *result = 0;
        return true;
    }

    if (msg->message == WM_NCHITTEST) {
        RECT wr{};
        if (!GetWindowRect(hwnd_, &wr)) {
            return false;
        }
        const int ptX = GET_X_LPARAM(msg->lParam);
        const int ptY = GET_Y_LPARAM(msg->lParam);
        const UINT dpi = GetDpiForWindow(hwnd_) ? GetDpiForWindow(hwnd_) : 96;

        const int border = MulDiv(7, dpi, 96);
        const int titleH = MulDiv(titleBarHeightDip_, dpi, 96);
        const int btnW = MulDiv(buttonAreaWidthDip_, dpi, 96);

        const int localX = ptX - wr.left;
        const int localY = ptY - wr.top;
        const int winW = wr.right - wr.left;
        const int winH = wr.bottom - wr.top;

        if (!IsZoomed(hwnd_)) {
            const bool onLeft = localX >= 0 && localX < border;
            const bool onRight = localX <= winW && localX >= winW - border;
            const bool onTop = localY >= 0 && localY < border;
            const bool onBottom = localY <= winH && localY >= winH - border;

            if (onTop && onLeft) { *result = HTTOPLEFT; return true; }
            if (onTop && onRight) { *result = HTTOPRIGHT; return true; }
            if (onBottom && onLeft) { *result = HTBOTTOMLEFT; return true; }
            if (onBottom && onRight) { *result = HTBOTTOMRIGHT; return true; }
            if (onLeft) { *result = HTLEFT; return true; }
            if (onRight) { *result = HTRIGHT; return true; }
            if (onTop) { *result = HTTOP; return true; }
            if (onBottom) { *result = HTBOTTOM; return true; }
        }

        if (localY >= 0 && localY < titleH && localX >= 0) {
            if (localX < (winW - btnW)) {
                *result = HTCAPTION;
                return true;
            }
            *result = HTCLIENT;
            return true;
        }
    }

    return false;
}

} // namespace fl
