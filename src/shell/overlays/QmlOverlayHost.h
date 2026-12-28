#pragma once

#include <QObject>
#include <QRect>
#include <QStringList>

class QQuickView;

/**
 * @brief Shared host for transparent top-level QML overlay windows.
 *
 * The host creates a frameless, always-on-top, non-activating QQuickView with
 * a transparent background and applies the platform overlay state through the
 * Platform::Window QWindow overloads before mapping and after show.
 *
 * Input transparency is applied with Qt::WindowTransparentForInput; whether
 * the running window manager honors it for overlays is still an on-device
 * verification item (X11/Windows).
 */
class QmlOverlayHost
{
public:
    /**
     * @brief Creates an overlay host with the given input/focus behavior.
     */
    explicit QmlOverlayHost(bool inputTransparent = false, bool acceptsFocus = false);
    ~QmlOverlayHost();

    QmlOverlayHost(const QmlOverlayHost &) = delete;
    QmlOverlayHost &operator=(const QmlOverlayHost &) = delete;

    /**
     * @brief Builds the window flags used for an overlay role.
     */
    static Qt::WindowFlags overlayFlags(bool inputTransparent, bool acceptsFocus = false);

    /**
     * @brief Returns the platform capability flags for overlay windows.
     */
    static bool supportsNonActivatingOverlay();
    static bool supportsKeepOnAllDesktops();
    static bool supportsSkipTaskbar();
    static bool supportsAlwaysOnTop();

    /**
     * @brief Loads a QML root into the overlay view.
     * @param url QML component URL.
     * @param objectName Object name assigned to both the view and root.
     * @param modelName Optional context property name for model.
     * @param model Optional context model object; must outlive the view.
     */
    void load(const QUrl &url, const QString &objectName,
              const QString &modelName = QString(), QObject *model = nullptr);

    QQuickView *view() const { return m_view; }

    /**
     * @brief Destroys the view early so hosts can tear down QML before their
     *        own properties are destroyed.
     */
    void clear();

    /**
     * @brief Returns QML load errors and runtime qml warnings.
     */
    QStringList loadErrors() const;

    void show();
    void hide();
    void raise();
    bool isVisible() const;

    /**
     * @brief Updates whether the overlay window accepts keyboard focus.
     *
     * Call before showing the window; context menus use acceptsFocus=true so
     * requestActivate can bring the popup to the foreground even when the
     * application was inactive.
     */
    void setAcceptsFocus(bool acceptsFocus);

    /**
     * @brief Requests activation and installs a temporary popup input grab.
     *
     * On X11 this uses QWindow's platform mouse/keyboard grab (XGrabPointer
     * and XGrabKeyboard) so external clicks and Escape reach the popup while
     * the application was previously inactive. Other backends rely on
     * activation/focus plus the application event filter.
     */
    bool activateAndGrabInput();

    /**
     * @brief Releases any temporary popup input grab and activation state.
     */
    void releaseInputGrab();

    bool activationRequested() const { return m_activationRequested; }
    bool inputGrabRequested() const { return m_inputGrabRequested; }
    bool inputGrabActive() const { return m_mouseGrabActive || m_keyboardGrabActive; }

    void setGeometry(const QRect &rect);
    QRect geometry() const;
    void setPosition(const QPoint &position);
    void setSize(const QSize &size);
    void setSize(int width, int height);
    void resize(int width, int height);

    bool isInputTransparent() const { return m_inputTransparent; }
    bool acceptsFocus() const { return m_acceptsFocus; }

    /**
     * @brief Returns true once Platform::Window::prepare has been applied.
     */
    bool platformStatePrepared() const { return m_platformPrepared; }

    /**
     * @brief Returns how many times Platform::Window::scheduleRefresh ran.
     */
    int scheduleRefreshCount() const { return m_scheduleRefreshCount; }

private:
    QQuickView *m_view = nullptr;
    QStringList m_warnings;
    bool m_inputTransparent = false;
    bool m_acceptsFocus = false;
    bool m_platformPrepared = false;
    bool m_activationRequested = false;
    bool m_inputGrabRequested = false;
    bool m_mouseGrabActive = false;
    bool m_keyboardGrabActive = false;
    int m_scheduleRefreshCount = 0;
};
