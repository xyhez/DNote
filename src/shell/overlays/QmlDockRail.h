#pragma once

#include "model/Note.h"
#include "QmlDockPreview.h"
#include "QmlOverlayHost.h"

#include <QColor>
#include <QList>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <QObject>

#include <memory>

class QEvent;
class QPropertyAnimation;
class QQuickView;
class QTimer;

/**
 * @brief One tab on a QML dock rail.
 */
struct QmlDockTab {
    QString id;      ///< Note identifier.
    QString title;   ///< Short title used as fallback preview text.
    QString preview; ///< Full plain-text preview shown in the hover card.
    QColor paper;    ///< Tab background.
    QColor ink;      ///< Accent color.
};

/**
 * @brief QML rail host for docked notes on one screen edge.
 *
 * Mirrors the legacy DockRail size/geometry/hover/drag contract and renders
 * the liquid-glass capsule, tabs and context menu through QML overlay windows.
 */
class QmlDockRail : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int edge READ edgeInt CONSTANT)
    Q_PROPERTY(QString screenName READ screenName CONSTANT)
    Q_PROPERTY(QVariantList tabs READ tabsVariant NOTIFY tabsChanged)
    Q_PROPERTY(int hoverIndex READ hoverIndex NOTIFY hoverIndexChanged)
    Q_PROPERTY(qreal expandProgress READ expandProgress WRITE setExpandProgress
                   NOTIFY expandProgressChanged)
    Q_PROPERTY(bool dragging READ isDragging NOTIFY draggingChanged)
    Q_PROPERTY(bool animationsEnabled READ animationsEnabled WRITE setAnimationsEnabled
                   NOTIFY animationsEnabledChanged)
    Q_PROPERTY(int expandDuration READ expandDuration WRITE setExpandDuration
                   NOTIFY expandDurationChanged)

public:
    explicit QmlDockRail(DockEdge edge, const QString &screenName, QObject *parent = nullptr);
    ~QmlDockRail() override;

    void setTabs(const QList<QmlDockTab> &tabs);

    DockEdge edge() const { return m_edge; }
    int edgeInt() const { return static_cast<int>(m_edge); }
    QString screenName() const { return m_screenName; }
    const QList<QmlDockTab> &tabs() const { return m_tabs; }
    QVariantList tabsVariant() const { return m_tabsVariant; }

    /**
     * @brief Returns the rail size for an edge and a number of tabs.
     */
    static QSize railSize(DockEdge edge, int count);

    /**
     * @brief Returns the rail geometry centered on one screen edge.
     */
    static QRect railGeometry(const QRect &available, DockEdge edge, int count);

    /**
     * @brief Returns the preview card geometry for a hovered tab.
     */
    static QRect previewGeometry(const QRect &railRect, const QRect &tabRect,
                                 DockEdge edge, const QRect &available);

    /**
     * @brief Returns the edge a global point is close to, or None.
     */
    static DockEdge edgeAt(const QPoint &globalPosition, const QRect &available,
                           int margin = 16);

    /**
     * @brief Returns the edge a dragged window is close to, or None.
     */
    static DockEdge edgeAt(const QRect &window, const QPoint &globalPosition,
                           const QRect &available, int margin = 16);

    /**
     * @brief Returns the global rectangle of one tab, or an invalid rect.
     */
    QRect tabGlobalRect(const QString &id) const;

    /**
     * @brief Returns the clamped context menu geometry for an anchor point.
     */
    static QRect contextMenuGeometry(const QPoint &globalAnchor, const QRect &available);

    // Window facade matching legacy DockRail usage.
    void show();
    void hide();
    void hideImmediately();
    void raise();
    bool isVisible() const;
    void setGeometry(const QRect &rect);
    QRect geometry() const;
    void move(const QPoint &position);
    void move(int x, int y);

    int hoverIndex() const { return m_hoverIndex; }
    bool isDragging() const { return m_dragging; }
    qreal expandProgress() const { return m_expandProgress; }
    void setExpandProgress(qreal progress);

    bool animationsEnabled() const { return m_animationsEnabled; }
    void setAnimationsEnabled(bool enabled);
    int expandDuration() const { return m_expandDuration; }
    void setExpandDuration(int milliseconds);

    bool isCollapsing() const;
    bool isContextMenuOpen() const;
    QQuickView *contextMenuView() const;
    QRect contextMenuGeometry() const;
    bool contextMenuActivationRequested() const;
    bool contextMenuGrabRequested() const;
    bool contextMenuGrabActive() const;

    QmlDockPreview *preview() const { return m_preview; }
    QmlDockPreview *ensurePreview();

    int previewHoverDelay() const { return m_previewHoverDelay; }
    void setPreviewHoverDelay(int milliseconds);
    int previewRevealDuration() const { return m_previewRevealDuration; }
    void setPreviewRevealDuration(int milliseconds);
    int previewHideDuration() const { return m_previewHideDuration; }
    void setPreviewHideDuration(int milliseconds);

    QQuickView *view() const { return m_overlay.view(); }
    QStringList loadErrors() const;
    QmlOverlayHost &overlay() { return m_overlay; }

    Q_INVOKABLE int tabAtPoint(qreal x, qreal y) const;
    Q_INVOKABLE void pointerPressed(qreal x, qreal y, int button);
    Q_INVOKABLE void pointerMoved(qreal x, qreal y, int buttons);
    Q_INVOKABLE void pointerReleased(qreal x, qreal y, int button);
    Q_INVOKABLE void pointerExited();
    Q_INVOKABLE void menuAction(int action);
    Q_INVOKABLE void dismissMenu();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void expandRequested(const QString &id);
    void storeRequested(const QString &id);
    void deleteRequested(const QString &id);
    void moveRequested(DockEdge edge, const QString &screenName);

    void expandStarted();
    void expanded();
    void collapseStarted();
    void collapsed();

    void tabsChanged();
    void hoverIndexChanged();
    void expandProgressChanged();
    void draggingChanged();
    void animationsEnabledChanged();
    void expandDurationChanged();

private:
    QRect tabRect(int index) const;
    int tabAt(const QPoint &position) const;
    bool canInteract() const;
    bool isMenuObject(QObject *object) const;
    void cancelDrag();
    void resetInteractionState();
    void completeCollapse();
    void installMenuEventFilter();
    void removeMenuEventFilter();
    void schedulePreview(int index);
    void showPreviewForHover();
    void hidePreview(bool immediate);
    void startExpandAnimation(bool expand);
    void finishExpandAnimation();
    void showContextMenu(int index, const QPoint &globalAnchor);
    void hideMenu();
    void ensureMenuOverlay();
    void rebuildTabsVariant();

    DockEdge m_edge = DockEdge::None;
    QString m_screenName;
    QList<QmlDockTab> m_tabs;
    QVariantList m_tabsVariant;
    int m_hoverIndex = -1;
    bool m_dragging = false;
    bool m_moved = false;
    int m_pressedTab = -1;
    QPoint m_pressGlobal;
    QPoint m_dragOffset;
    QTimer *m_previewTimer = nullptr;
    QmlDockPreview *m_preview = nullptr;
    QmlOverlayHost m_overlay;
    std::unique_ptr<QmlOverlayHost> m_menuOverlay;
    int m_menuTabIndex = -1;
    bool m_menuEventFilterInstalled = false;
    bool m_menuClosing = false;
    QPropertyAnimation *m_expandAnimation = nullptr;
    qreal m_expandProgress = 1.0;
    bool m_expandTargetVisible = true;
    bool m_animationsEnabled = true;
    int m_expandDuration = 180;
    int m_previewHoverDelay = 210;
    int m_previewRevealDuration = 155;
    int m_previewHideDuration = 180;
};
