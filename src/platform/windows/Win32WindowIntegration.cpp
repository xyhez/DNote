#include "platform/WindowIntegration.h"

#include "Win32WindowIntegrationSupport.h"

#include <QPointer>
#include <QTimer>
#include <QWindow>

namespace {

bool hasNativeHandle(QWindow *window)
{
    return window && Win32WindowIntegration::available()
           && Win32WindowIntegration::isValid(
               Win32WindowIntegration::handleFor(window->winId()));
}

} // namespace

namespace Platform::Window {

void prepare(QWindow *window, Role role)
{
    if (!hasNativeHandle(window))
        return;
    Win32WindowIntegration::prepareHandle(
        Win32WindowIntegration::handleFor(window->winId()), role);
}

void scheduleRefresh(QWindow *window, Role role, bool pinned)
{
    if (!window || !hasNativeHandle(window))
        return;
    const QPointer<QWindow> guard(window);
    if (role == Role::Overlay) {
        Win32WindowIntegration::applyOverlay(
            Win32WindowIntegration::handleFor(window->winId()));
        QTimer::singleShot(0, window, [guard] {
            if (guard && guard->isVisible() && hasNativeHandle(guard.data())) {
                Win32WindowIntegration::applyOverlay(
                    Win32WindowIntegration::handleFor(guard->winId()));
            }
        });
        return;
    }
    Win32WindowIntegration::applyNote(
        Win32WindowIntegration::handleFor(window->winId()), pinned);
    QTimer::singleShot(0, window, [guard, pinned] {
        if (guard && guard->isVisible() && hasNativeHandle(guard.data())) {
            Win32WindowIntegration::applyNote(
                Win32WindowIntegration::handleFor(guard->winId()), pinned);
        }
    });
}

void setPinned(QWindow *window, bool pinned)
{
    if (!hasNativeHandle(window))
        return;
    Win32WindowIntegration::applyPinned(
        Win32WindowIntegration::handleFor(window->winId()), pinned);
}

bool supports(Capability capability)
{
    switch (capability) {
    case Capability::KeepOnAllDesktops:
        return false;
    case Capability::SkipTaskbar:
    case Capability::AlwaysOnTop:
    case Capability::NonActivatingOverlay:
        return true;
    }
    return false;
}

} // namespace Platform::Window
