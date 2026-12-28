#include "QmlOverlayHost.h"

#include "platform/WindowIntegration.h"

#include <QDebug>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickView>

namespace {

void appendUnique(QStringList &list, const QString &text)
{
    if (!text.isEmpty() && !list.contains(text))
        list.append(text);
}

} // namespace

QmlOverlayHost::QmlOverlayHost(bool inputTransparent, bool acceptsFocus)
    : m_inputTransparent(inputTransparent)
    , m_acceptsFocus(acceptsFocus)
{
    m_view = new QQuickView;
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(overlayFlags(m_inputTransparent, m_acceptsFocus));
    m_view->setColor(Qt::transparent);
    QObject::connect(m_view->engine(), &QQmlEngine::warnings, m_view,
                     [this](const QList<QQmlError> &items) {
                         for (const QQmlError &error : items)
                             appendUnique(m_warnings, error.toString());
                     });
}

QmlOverlayHost::~QmlOverlayHost()
{
    clear();
}

void QmlOverlayHost::clear()
{
    if (!m_view)
        return;
    releaseInputGrab();
    QQuickView *view = m_view;
    m_view = nullptr;
    delete view;
}

Qt::WindowFlags QmlOverlayHost::overlayFlags(bool inputTransparent, bool acceptsFocus)
{
    Qt::WindowFlags flags = Qt::Tool | Qt::FramelessWindowHint
        | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint;
    if (inputTransparent)
        flags |= Qt::WindowTransparentForInput;
    if (!acceptsFocus)
        flags |= Qt::WindowDoesNotAcceptFocus;
    return flags;
}

bool QmlOverlayHost::supportsNonActivatingOverlay()
{
    return Platform::Window::supports(Platform::Window::Capability::NonActivatingOverlay);
}

bool QmlOverlayHost::supportsKeepOnAllDesktops()
{
    return Platform::Window::supports(Platform::Window::Capability::KeepOnAllDesktops);
}

bool QmlOverlayHost::supportsSkipTaskbar()
{
    return Platform::Window::supports(Platform::Window::Capability::SkipTaskbar);
}

bool QmlOverlayHost::supportsAlwaysOnTop()
{
    return Platform::Window::supports(Platform::Window::Capability::AlwaysOnTop);
}

void QmlOverlayHost::load(const QUrl &url, const QString &objectName,
                          const QString &modelName, QObject *model)
{
    if (!m_view)
        return;
    if (!objectName.isEmpty()) {
        m_view->setObjectName(objectName);
    }
    if (!modelName.isEmpty() && model) {
        m_view->rootContext()->setContextProperty(modelName, model);
    }
    m_view->setSource(url);
    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            appendUnique(m_warnings, error.toString());
    }
}

QStringList QmlOverlayHost::loadErrors() const
{
    QStringList messages;
    if (m_view) {
        for (const QQmlError &error : m_view->errors())
            appendUnique(messages, error.toString());
    }
    for (const QString &warning : m_warnings)
        appendUnique(messages, warning);
    return messages;
}

void QmlOverlayHost::show()
{
    if (!m_view)
        return;
    if (!m_platformPrepared) {
        Platform::Window::prepare(m_view, Platform::Window::Role::Overlay);
        m_platformPrepared = true;
    }
    m_view->show();
    Platform::Window::scheduleRefresh(m_view, Platform::Window::Role::Overlay);
    ++m_scheduleRefreshCount;
}

void QmlOverlayHost::hide()
{
    releaseInputGrab();
    if (m_view)
        m_view->hide();
}

void QmlOverlayHost::raise()
{
    if (!m_view || !m_view->isVisible())
        return;
    // The offscreen QPA plugin logs a warning for every raise(); skip it in
    // headless tests while keeping real X11/Win32 stacking behavior.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        return;
    m_view->raise();
}

void QmlOverlayHost::setAcceptsFocus(bool acceptsFocus)
{
    if (m_acceptsFocus == acceptsFocus)
        return;
    m_acceptsFocus = acceptsFocus;
    if (m_view)
        m_view->setFlags(overlayFlags(m_inputTransparent, m_acceptsFocus));
}

bool QmlOverlayHost::activateAndGrabInput()
{
    if (!m_view)
        return false;
    if (!m_acceptsFocus)
        setAcceptsFocus(true);
    if (m_view->flags() & Qt::WindowDoesNotAcceptFocus) {
        Qt::WindowFlags flags = m_view->flags();
        flags &= ~Qt::WindowDoesNotAcceptFocus;
        m_view->setFlags(flags);
    }
    m_view->requestActivate();
    m_activationRequested = true;
    m_inputGrabRequested = true;
    // QWindow's grab maps to XGrabPointer/XGrabKeyboard on X11. Other QPA
    // plugins can warn or ignore the request, so install it only on X11.
    if (QGuiApplication::platformName() == QLatin1String("xcb")) {
        m_mouseGrabActive = m_view->setMouseGrabEnabled(true);
        m_keyboardGrabActive = m_view->setKeyboardGrabEnabled(true);
    }
    return m_view->isActive() || m_mouseGrabActive || m_keyboardGrabActive;
}

void QmlOverlayHost::releaseInputGrab()
{
    if (m_view && m_inputGrabRequested
        && QGuiApplication::platformName() == QLatin1String("xcb")) {
        m_view->setMouseGrabEnabled(false);
        m_view->setKeyboardGrabEnabled(false);
    }
    m_mouseGrabActive = false;
    m_keyboardGrabActive = false;
    m_inputGrabRequested = false;
    m_activationRequested = false;
}

bool QmlOverlayHost::isVisible() const
{
    return m_view && m_view->isVisible();
}

void QmlOverlayHost::setGeometry(const QRect &rect)
{
    if (m_view)
        m_view->setGeometry(rect);
}

QRect QmlOverlayHost::geometry() const
{
    return m_view ? m_view->geometry() : QRect();
}

void QmlOverlayHost::setPosition(const QPoint &position)
{
    if (m_view)
        m_view->setPosition(position);
}

void QmlOverlayHost::setSize(const QSize &size)
{
    if (m_view)
        m_view->resize(size);
}

void QmlOverlayHost::setSize(int width, int height)
{
    if (m_view)
        m_view->resize(width, height);
}

void QmlOverlayHost::resize(int width, int height)
{
    if (m_view)
        m_view->resize(width, height);
}
