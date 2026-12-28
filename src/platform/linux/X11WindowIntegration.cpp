#include "platform/WindowIntegration.h"

#include "X11WindowIntegrationSupport.h"
#include "platform/linux/X11Window.h"

#include <QPointer>
#include <QTimer>
#include <QWindow>

namespace {

bool available()
{
    return X11Window::isAvailable();
}

} // namespace

namespace Platform::Window {

void prepare(QWindow *window, Role role)
{
    if (!window || !available())
        return;
    X11WindowIntegration::prepareWindow(window->winId(), role);
}

void scheduleRefresh(QWindow *window, Role role, bool pinned)
{
    if (!window)
        return;
    const QPointer<QWindow> guard(window);

    if (role == Role::Overlay) {
        X11WindowIntegration::applyOverlayWindow(window->winId());
        // KWin drops EWMH messages sent before the window is mapped; re-apply
        // them once the event loop has mapped the overlay window.
        QTimer::singleShot(0, window, [guard] {
            if (guard && guard->isVisible())
                X11WindowIntegration::applyOverlayWindow(guard->winId());
        });
        QTimer::singleShot(200, window, [guard] {
            if (guard && guard->isVisible())
                X11WindowIntegration::applyOverlayWindow(guard->winId());
        });
        return;
    }

    X11WindowIntegration::applyNoteWindow(window->winId(), pinned);
    QTimer::singleShot(0, window, [guard, pinned] {
        if (guard && guard->isVisible())
            X11WindowIntegration::applyNoteWindow(guard->winId(), pinned);
    });
    QTimer::singleShot(200, window, [guard] {
        if (!guard || !guard->isVisible() || !available())
            return;
        X11Window::setWindowTypeNormal(guard->winId());
    });
}

void setPinned(QWindow *window, bool pinned)
{
    if (!window || !available())
        return;
    X11Window::setAbove(window->winId(), pinned);
}

bool supports(Capability capability)
{
    Q_UNUSED(capability)
    return available();
}

} // namespace Platform::Window
