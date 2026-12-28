#pragma once

#include "platform/WindowIntegration.h"

#include <QGuiApplication>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace Win32WindowIntegration {

inline bool available()
{
    return QGuiApplication::platformName() == QLatin1String("windows");
}

inline HWND handleFor(WId id)
{
    return reinterpret_cast<HWND>(id);
}

inline bool isValid(HWND hwnd)
{
    return hwnd && IsWindow(hwnd);
}

inline void applySkipTaskbar(HWND hwnd, bool on)
{
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const LONG_PTR updated = on ? (style | WS_EX_TOOLWINDOW)
                                : (style & ~WS_EX_TOOLWINDOW);
    if (updated == style)
        return;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, updated);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
                     | SWP_FRAMECHANGED);
}

inline void applyNoActivate(HWND hwnd, bool on)
{
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const LONG_PTR updated = on ? (style | WS_EX_NOACTIVATE)
                                : (style & ~WS_EX_NOACTIVATE);
    if (updated == style)
        return;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, updated);
}

inline void applyPinned(HWND hwnd, bool pinned)
{
    SetWindowPos(hwnd, pinned ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

inline void applyNote(HWND hwnd, bool pinned)
{
    applySkipTaskbar(hwnd, true);
    applyNoActivate(hwnd, false);
    applyPinned(hwnd, pinned);
}

inline void applyOverlay(HWND hwnd)
{
    applySkipTaskbar(hwnd, true);
    applyNoActivate(hwnd, true);
    applyPinned(hwnd, true);
}

inline void prepareHandle(HWND hwnd, Platform::Window::Role role)
{
    applySkipTaskbar(hwnd, true);
    if (role == Platform::Window::Role::Overlay)
        applyOverlay(hwnd);
}

} // namespace Win32WindowIntegration
