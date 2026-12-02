#pragma once

#include <QAbstractNativeEventFilter>
#include <QByteArray>

#include <windows.h>

class QWindow;

namespace fl {

class WinFramelessFilter : public QAbstractNativeEventFilter {
public:
    explicit WinFramelessFilter(int titleBarHeightDip = 40, int buttonAreaWidthDip = 138);
    ~WinFramelessFilter() override;

    void attach(QWindow* window);
    void detach();

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

private:
    QWindow* window_ = nullptr;
    HWND hwnd_ = nullptr;
    int titleBarHeightDip_ = 40;
    int buttonAreaWidthDip_ = 138;
    bool installed_ = false;
};

} // namespace fl
