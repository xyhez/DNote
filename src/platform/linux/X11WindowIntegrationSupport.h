#pragma once

#include "platform/WindowIntegration.h"
#include "platform/linux/X11Window.h"

namespace X11WindowIntegration {

inline void applyNoteWindow(WId id, bool pinned)
{
    X11Window::setWindowTypeNormal(id);
    X11Window::setAllDesktops(id, true);
    X11Window::setSkipTaskbar(id, true);
    X11Window::setAbove(id, pinned);
}

inline void applyOverlayWindow(WId id)
{
    X11Window::setWindowTypeNormal(id);
    X11Window::setAllDesktops(id, true);
    X11Window::setSkipTaskbar(id, true);
    X11Window::setAbove(id, true);
}

inline void prepareWindow(WId id, Platform::Window::Role role)
{
    if (role == Platform::Window::Role::Overlay) {
        applyOverlayWindow(id);
        return;
    }
    X11Window::setWindowTypeNormal(id);
    X11Window::setAllDesktops(id, true);
}

} // namespace X11WindowIntegration
