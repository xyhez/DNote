#include "QmlDockRail.h"

#include <QCoreApplication>
#include <QEasingCurve>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPropertyAnimation>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

#include <algorithm>

namespace {

const QUrl kDockRailUrl(QStringLiteral("qrc:/qt/qml/DNote/Ui/Overlays/DockRail.qml"));
const QUrl kDockContextMenuUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Overlays/DockContextMenu.qml"));

constexpr int RailThickness = 23;
constexpr int TabStep = 31;
constexpr int TabInset = 3;

constexpr int PreviewWidth = 208;
constexpr int PreviewHeight = 58;
constexpr int PreviewGap = 8;
constexpr int MenuWidth = 132;
constexpr int MenuHeight = 108;

} // namespace

QmlDockRail::QmlDockRail(DockEdge edge, const QString &screenName, QObject *parent)
    : QObject(parent)
    , m_edge(edge)
    , m_screenName(screenName)
    , m_overlay(false, false)
{
    setObjectName(QStringLiteral("dockRail"));
    if (m_overlay.view())
        m_overlay.view()->setTitle(QStringLiteral("DNote 收纳"));
    m_overlay.load(kDockRailUrl, QStringLiteral("dockRail"),
                   QStringLiteral("dockRailModel"), this);
    m_overlay.setSize(railSize(m_edge, 0));

    m_previewTimer = new QTimer(this);
    m_previewTimer->setObjectName(QStringLiteral("dockRailPreviewTimer"));
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(m_previewHoverDelay);
    connect(m_previewTimer, &QTimer::timeout, this, &QmlDockRail::showPreviewForHover);

    m_expandAnimation = new QPropertyAnimation(this, QByteArrayLiteral("expandProgress"), this);
    m_expandAnimation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_expandAnimation, &QPropertyAnimation::finished,
            this, &QmlDockRail::finishExpandAnimation);
}

QmlDockRail::~QmlDockRail()
{
    hideMenu();
    if (m_expandAnimation)
        m_expandAnimation->stop();
    if (m_preview) {
        delete m_preview;
        m_preview = nullptr;
    }
    m_menuOverlay.reset();
    m_overlay.clear();
}

void QmlDockRail::setTabs(const QList<QmlDockTab> &tabs)
{
    hidePreview(true);
    hideMenu();
    m_tabs = tabs;
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        emit hoverIndexChanged();
    }
    rebuildTabsVariant();
    const QSize size = railSize(m_edge, m_tabs.size());
    m_overlay.setSize(size);
    emit tabsChanged();
}

void QmlDockRail::rebuildTabsVariant()
{
    m_tabsVariant.clear();
    m_tabsVariant.reserve(m_tabs.size());
    for (int i = 0; i < m_tabs.size(); ++i) {
        const QmlDockTab &tab = m_tabs.at(i);
        const QRect painted = tabRect(i).adjusted(1, 1, -1, -1);
        QVariantMap item;
        item.insert(QStringLiteral("id"), tab.id);
        item.insert(QStringLiteral("title"), tab.title);
        item.insert(QStringLiteral("preview"), tab.preview);
        item.insert(QStringLiteral("paper"), tab.paper);
        item.insert(QStringLiteral("ink"), tab.ink);
        item.insert(QStringLiteral("x"), painted.x());
        item.insert(QStringLiteral("y"), painted.y());
        item.insert(QStringLiteral("width"), painted.width());
        item.insert(QStringLiteral("height"), painted.height());
        m_tabsVariant.append(item);
    }
}

QSize QmlDockRail::railSize(DockEdge edge, int count)
{
    if (count <= 0)
        return QSize(RailThickness, RailThickness);
    const int length = std::clamp(8 + count * TabStep - 3, 36, 800);
    if (edge == DockEdge::Top)
        return QSize(length, RailThickness);
    return QSize(RailThickness, length);
}

QRect QmlDockRail::railGeometry(const QRect &available, DockEdge edge, int count)
{
    const QSize size = railSize(edge, count);
    int x = available.left();
    int y = available.top();
    switch (edge) {
    case DockEdge::Left:
        y = available.top() + std::max(0, (available.height() - size.height()) / 2);
        break;
    case DockEdge::Right:
        x = available.right() - size.width() + 1;
        y = available.top() + std::max(0, (available.height() - size.height()) / 2);
        break;
    case DockEdge::Top:
        x = available.left() + std::max(0, (available.width() - size.width()) / 2);
        break;
    case DockEdge::None:
    default:
        break;
    }
    return QRect(QPoint(x, y), size);
}

QRect QmlDockRail::previewGeometry(const QRect &railRect, const QRect &tabRect,
                                   DockEdge edge, const QRect &available)
{
    const QSize size(PreviewWidth, PreviewHeight);
    const QPoint center = tabRect.center();
    int x = railRect.left();
    int y = railRect.top();
    switch (edge) {
    case DockEdge::Left:
        x = railRect.x() + railRect.width() + PreviewGap;
        y = center.y() - size.height() / 2;
        break;
    case DockEdge::Right:
        x = railRect.x() - size.width() - PreviewGap;
        y = center.y() - size.height() / 2;
        break;
    case DockEdge::Top:
        x = center.x() - size.width() / 2;
        y = railRect.y() + railRect.height() + PreviewGap;
        break;
    case DockEdge::None:
    default:
        break;
    }
    const int maxX = std::max(available.x(), available.x() + available.width() - size.width());
    const int maxY = std::max(available.y(), available.y() + available.height() - size.height());
    x = std::clamp(x, available.x(), maxX);
    y = std::clamp(y, available.y(), maxY);
    return QRect(QPoint(x, y), size);
}

DockEdge QmlDockRail::edgeAt(const QPoint &globalPosition, const QRect &available, int margin)
{
    return edgeAt(QRect(), globalPosition, available, margin);
}

DockEdge QmlDockRail::edgeAt(const QRect &window, const QPoint &globalPosition,
                             const QRect &available, int margin)
{
    int left = std::abs(globalPosition.x() - available.left());
    int right = std::abs(available.right() - globalPosition.x());
    int top = std::abs(globalPosition.y() - available.top());
    if (window.isValid() && available.intersects(window)) {
        left = std::min(left, std::abs(window.left() - available.left()));
        right = std::min(right, std::abs(available.right() - window.right()));
        top = std::min(top, std::abs(window.top() - available.top()));
    }

    int best = margin + 1;
    DockEdge edge = DockEdge::None;
    if (left <= margin && left < best) {
        best = left;
        edge = DockEdge::Left;
    }
    if (right <= margin && right < best) {
        best = right;
        edge = DockEdge::Right;
    }
    if (top <= margin && top <= best)
        edge = DockEdge::Top;
    return edge;
}

QRect QmlDockRail::tabRect(int index) const
{
    if (m_edge == DockEdge::Top) {
        return QRect(4 + index * TabStep, TabInset, 28, RailThickness - TabInset * 2);
    }
    return QRect(TabInset, 4 + index * TabStep, RailThickness - TabInset * 2, 28);
}

QRect QmlDockRail::tabGlobalRect(const QString &id) const
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).id != id)
            continue;
        const QRect local = tabRect(i);
        const QPoint origin = view() ? view()->position() : QPoint();
        return QRect(origin + local.topLeft(), local.size());
    }
    return QRect();
}

int QmlDockRail::tabAt(const QPoint &position) const
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (tabRect(i).contains(position))
            return i;
    }
    return -1;
}

int QmlDockRail::tabAtPoint(qreal x, qreal y) const
{
    return tabAt(QPoint(qRound(x), qRound(y)));
}

bool QmlDockRail::isCollapsing() const
{
    return m_overlay.isVisible() && !m_expandTargetVisible;
}

bool QmlDockRail::canInteract() const
{
    return m_overlay.isVisible() && !isCollapsing();
}

bool QmlDockRail::isContextMenuOpen() const
{
    return m_menuOverlay && m_menuOverlay->isVisible();
}

QQuickView *QmlDockRail::contextMenuView() const
{
    return m_menuOverlay ? m_menuOverlay->view() : nullptr;
}

QRect QmlDockRail::contextMenuGeometry() const
{
    return m_menuOverlay ? m_menuOverlay->geometry() : QRect();
}

bool QmlDockRail::contextMenuActivationRequested() const
{
    return m_menuOverlay && m_menuOverlay->activationRequested();
}

bool QmlDockRail::contextMenuGrabRequested() const
{
    return m_menuOverlay && m_menuOverlay->inputGrabRequested();
}

bool QmlDockRail::contextMenuGrabActive() const
{
    return m_menuOverlay && m_menuOverlay->inputGrabActive();
}

void QmlDockRail::show()
{
    if (!m_overlay.isVisible()) {
        resetInteractionState();
        setExpandProgress(0.0);
        m_overlay.show();
        m_overlay.raise();
        startExpandAnimation(true);
        return;
    }
    if (m_expandAnimation && m_expandAnimation->state() == QAbstractAnimation::Running
        && !m_expandTargetVisible) {
        startExpandAnimation(true);
    }
    m_overlay.raise();
}

void QmlDockRail::hide()
{
    if (!m_overlay.isVisible())
        return;
    if (!m_expandTargetVisible && m_expandAnimation
        && m_expandAnimation->state() == QAbstractAnimation::Running) {
        resetInteractionState();
        return;
    }
    resetInteractionState();
    if (!m_animationsEnabled || m_expandDuration <= 0 || m_expandProgress <= 0.0) {
        m_expandAnimation->stop();
        completeCollapse();
        emit collapsed();
        return;
    }
    startExpandAnimation(false);
}

void QmlDockRail::hideImmediately()
{
    m_expandAnimation->stop();
    const bool wasVisible = m_overlay.isVisible();
    completeCollapse();
    if (wasVisible)
        emit collapsed();
}

void QmlDockRail::resetInteractionState()
{
    cancelDrag();
    if (m_previewTimer)
        m_previewTimer->stop();
    hidePreview(true);
    hideMenu();
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        emit hoverIndexChanged();
    }
}

void QmlDockRail::completeCollapse()
{
    resetInteractionState();
    m_overlay.hide();
    setExpandProgress(0.0);
    m_expandTargetVisible = false;
}

void QmlDockRail::raise()
{
    m_overlay.raise();
}

bool QmlDockRail::isVisible() const
{
    return m_overlay.isVisible();
}

void QmlDockRail::setGeometry(const QRect &rect)
{
    m_overlay.setGeometry(rect);
}

QRect QmlDockRail::geometry() const
{
    return m_overlay.geometry();
}

void QmlDockRail::move(const QPoint &position)
{
    m_overlay.setPosition(position);
}

void QmlDockRail::move(int x, int y)
{
    m_overlay.setPosition(QPoint(x, y));
}

void QmlDockRail::setExpandProgress(qreal progress)
{
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    if (qFuzzyCompare(m_expandProgress + 1.0, clamped + 1.0))
        return;
    m_expandProgress = clamped;
    emit expandProgressChanged();
}

void QmlDockRail::setAnimationsEnabled(bool enabled)
{
    if (m_animationsEnabled == enabled)
        return;
    m_animationsEnabled = enabled;
    emit animationsEnabledChanged();
}

void QmlDockRail::setExpandDuration(int milliseconds)
{
    const int clamped = qMax(0, milliseconds);
    if (m_expandDuration == clamped)
        return;
    m_expandDuration = clamped;
    emit expandDurationChanged();
}

void QmlDockRail::startExpandAnimation(bool expand)
{
    m_expandAnimation->stop();
    m_expandTargetVisible = expand;
    const qreal target = expand ? 1.0 : 0.0;
    if (!m_animationsEnabled || m_expandDuration <= 0) {
        if (expand) {
            setExpandProgress(1.0);
            emit expanded();
        } else {
            completeCollapse();
            emit collapsed();
        }
        return;
    }
    if (qFuzzyCompare(m_expandProgress + 1.0, target + 1.0)) {
        if (expand) {
            setExpandProgress(1.0);
            emit expanded();
        } else {
            completeCollapse();
            emit collapsed();
        }
        return;
    }
    if (expand)
        emit expandStarted();
    else
        emit collapseStarted();
    m_expandAnimation->setDuration(m_expandDuration);
    m_expandAnimation->setStartValue(m_expandProgress);
    m_expandAnimation->setEndValue(target);
    m_expandAnimation->start();
}

void QmlDockRail::finishExpandAnimation()
{
    if (m_expandTargetVisible) {
        setExpandProgress(1.0);
        emit expanded();
        return;
    }
    completeCollapse();
    emit collapsed();
}

void QmlDockRail::pointerPressed(qreal x, qreal y, int button)
{
    if (!canInteract())
        return;
    const QPoint pos(qRound(x), qRound(y));
    if (button == 1) {
        cancelDrag();
        hidePreview(true);
        hideMenu();
        m_dragging = true;
        m_moved = false;
        m_pressedTab = tabAt(pos);
        m_pressGlobal = (view() ? view()->position() : QPoint()) + pos;
        m_dragOffset = m_pressGlobal - (view() ? view()->position() : QPoint());
        emit draggingChanged();
        return;
    }
    if (button == 2) {
        cancelDrag();
        hidePreview(true);
        const int index = tabAt(pos);
        if (index >= 0) {
            const QPoint origin = view() ? view()->position() : QPoint();
            showContextMenu(index, origin + pos);
        } else {
            hideMenu();
        }
    }
}

void QmlDockRail::pointerMoved(qreal x, qreal y, int buttons)
{
    if (!canInteract())
        return;
    const QPoint pos(qRound(x), qRound(y));
    if (m_dragging && !(buttons & 1))
        cancelDrag();
    if (m_dragging) {
        const QPoint global = (view() ? view()->position() : QPoint()) + pos;
        if (!m_moved) {
            if ((global - m_pressGlobal).manhattanLength() < 4)
                return;
            m_moved = true;
            if (m_hoverIndex != -1) {
                m_hoverIndex = -1;
                emit hoverIndexChanged();
            }
            hidePreview(true);
            emit draggingChanged();
        }
        m_overlay.setPosition(global - m_dragOffset);
        return;
    }
    const int index = tabAt(pos);
    if (index != m_hoverIndex) {
        m_hoverIndex = index;
        emit hoverIndexChanged();
        hidePreview(false);
        if (index >= 0)
            schedulePreview(index);
    }
}

void QmlDockRail::pointerReleased(qreal x, qreal y, int button)
{
    if (!canInteract() || !(m_dragging && button == 1))
        return;
    m_dragging = false;
    const bool moved = m_moved;
    const int pressedTab = m_pressedTab;
    m_moved = false;
    m_pressedTab = -1;
    emit draggingChanged();
    hidePreview(true);
    const QPoint global = (view() ? view()->position() : QPoint()) + QPoint(qRound(x), qRound(y));
    if (moved) {
        QScreen *screen = QGuiApplication::screenAt(global);
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect available = screen->availableGeometry();
            const DockEdge edge = edgeAt(global, available,
                                         std::max(available.width(), available.height()));
            emit moveRequested(edge == DockEdge::None ? m_edge : edge, screen->name());
        }
    } else if (pressedTab >= 0 && pressedTab < m_tabs.size()) {
        // Copy the id before emitting: synchronous receivers (NoteManager)
        // rebuild tabs and mutate m_tabs while the signal is being delivered.
        const QString id = m_tabs.at(pressedTab).id;
        emit expandRequested(id);
    }
}

void QmlDockRail::pointerExited()
{
    if (!canInteract() || m_dragging)
        return;
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        emit hoverIndexChanged();
    }
    hidePreview(false);
}

void QmlDockRail::cancelDrag()
{
    if (!m_dragging)
        return;
    m_dragging = false;
    m_moved = false;
    m_pressedTab = -1;
    emit draggingChanged();
}

void QmlDockRail::schedulePreview(int index)
{
    if (m_dragging || !canInteract() || !m_expandTargetVisible
        || index < 0 || index >= m_tabs.size())
        return;
    m_previewTimer->start(m_previewHoverDelay);
}

QmlDockPreview *QmlDockRail::ensurePreview()
{
    if (!m_preview) {
        m_preview = new QmlDockPreview(this);
        m_preview->setRevealDuration(m_previewRevealDuration);
        m_preview->setHideDuration(m_previewHideDuration);
    }
    return m_preview;
}

void QmlDockRail::showPreviewForHover()
{
    if (m_dragging || !canInteract() || !m_expandTargetVisible
        || m_hoverIndex < 0 || m_hoverIndex >= m_tabs.size()) {
        hidePreview(true);
        return;
    }
    const QmlDockTab &tab = m_tabs.at(m_hoverIndex);
    QmlDockPreview *preview = ensurePreview();
    const QPoint origin = view() ? view()->position() : QPoint();
    const QSize railViewSize = view() ? view()->size() : railSize(m_edge, m_tabs.size());
    const QRect railRect(origin, railViewSize);
    const QRect localTab = tabRect(m_hoverIndex);
    const QRect globalTab(origin + localTab.topLeft(), localTab.size());

    QScreen *screen = nullptr;
    for (QScreen *candidate : QGuiApplication::screens()) {
        if (candidate->name() == m_screenName) {
            screen = candidate;
            break;
        }
    }
    if (!screen)
        screen = QGuiApplication::screenAt(globalTab.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry() : railRect;

    const QString text = tab.preview.isEmpty() ? tab.title : tab.preview;
    preview->setContent(text, tab.paper, m_edge);
    preview->setGeometry(previewGeometry(railRect, globalTab, m_edge, available));
    preview->animateIn();
    preview->raise();
}

void QmlDockRail::hidePreview(bool immediate)
{
    if (m_previewTimer)
        m_previewTimer->stop();
    if (!m_preview)
        return;
    if (immediate)
        m_preview->hideImmediately();
    else
        m_preview->animateOut();
}

void QmlDockRail::setPreviewHoverDelay(int milliseconds)
{
    m_previewHoverDelay = qMax(0, milliseconds);
    if (m_previewTimer)
        m_previewTimer->setInterval(m_previewHoverDelay);
}

void QmlDockRail::setPreviewRevealDuration(int milliseconds)
{
    m_previewRevealDuration = qMax(0, milliseconds);
    if (m_preview)
        m_preview->setRevealDuration(m_previewRevealDuration);
}

void QmlDockRail::setPreviewHideDuration(int milliseconds)
{
    m_previewHideDuration = qMax(0, milliseconds);
    if (m_preview)
        m_preview->setHideDuration(m_previewHideDuration);
}

void QmlDockRail::ensureMenuOverlay()
{
    if (m_menuOverlay)
        return;
    // The context menu is an activatable popup: unlike the rail and preview
    // it must not carry Qt::WindowDoesNotAcceptFocus, so activation and input
    // grabs work even when the application was inactive when the menu opened.
    m_menuOverlay = std::make_unique<QmlOverlayHost>(false, true);
    m_menuOverlay->load(kDockContextMenuUrl, QStringLiteral("dockContextMenu"),
                        QStringLiteral("dockRailModel"), this);
    m_menuOverlay->setSize(MenuWidth, MenuHeight);
    if (QQuickView *menuView = m_menuOverlay->view()) {
        connect(menuView, &QWindow::visibleChanged, this, [this](bool visible) {
            if (!visible && !m_menuClosing && m_menuTabIndex >= 0)
                hideMenu();
        });
        connect(menuView, &QQuickWindow::closing, this, [this](QQuickCloseEvent *) {
            if (!m_menuClosing && m_menuTabIndex >= 0)
                hideMenu();
        });
    }
}

QRect QmlDockRail::contextMenuGeometry(const QPoint &globalAnchor, const QRect &available)
{
    const int maxX = std::max(available.x(), available.x() + available.width() - MenuWidth);
    const int maxY = std::max(available.y(), available.y() + available.height() - MenuHeight);
    return QRect(QPoint(std::clamp(globalAnchor.x(), available.x(), maxX),
                        std::clamp(globalAnchor.y(), available.y(), maxY)),
                 QSize(MenuWidth, MenuHeight));
}

void QmlDockRail::showContextMenu(int index, const QPoint &globalAnchor)
{
    if (!canInteract() || index < 0 || index >= m_tabs.size())
        return;
    ensureMenuOverlay();
    m_menuTabIndex = index;
    QScreen *screen = QGuiApplication::screenAt(globalAnchor);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect target = screen
        ? contextMenuGeometry(globalAnchor, screen->availableGeometry())
        : QRect(globalAnchor, QSize(MenuWidth, MenuHeight));
    // Clear non-focus flags before mapping, then show, raise and activate/grab.
    m_menuOverlay->setAcceptsFocus(true);
    m_menuOverlay->setGeometry(target);
    m_menuOverlay->show();
    m_menuOverlay->raise();
    m_menuOverlay->activateAndGrabInput();
    installMenuEventFilter();
}

void QmlDockRail::hideMenu()
{
    if (m_menuClosing) {
        m_menuTabIndex = -1;
        return;
    }
    m_menuClosing = true;
    m_menuTabIndex = -1;
    removeMenuEventFilter();
    if (m_menuOverlay)
        m_menuOverlay->hide();
    m_menuClosing = false;
}

void QmlDockRail::installMenuEventFilter()
{
    if (m_menuEventFilterInstalled)
        return;
    if (QCoreApplication *app = QCoreApplication::instance()) {
        app->installEventFilter(this);
        m_menuEventFilterInstalled = true;
    }
}

void QmlDockRail::removeMenuEventFilter()
{
    if (!m_menuEventFilterInstalled)
        return;
    if (QCoreApplication *app = QCoreApplication::instance())
        app->removeEventFilter(this);
    m_menuEventFilterInstalled = false;
}

bool QmlDockRail::isMenuObject(QObject *object) const
{
    QQuickView *view = contextMenuView();
    if (!view || !object)
        return false;
    if (object == view)
        return true;
    if (auto *window = qobject_cast<QWindow *>(object))
        return window == view;
    if (auto *item = qobject_cast<QQuickItem *>(object))
        return item->window() == view;
    for (QObject *parent = object->parent(); parent; parent = parent->parent()) {
        if (parent == view)
            return true;
    }
    return false;
}

bool QmlDockRail::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_menuOverlay)
        return false;
    QQuickView *menuView = m_menuOverlay->view();
    const QEvent::Type type = event->type();
    if (menuView && watched == menuView
        && (type == QEvent::Close || type == QEvent::Hide)) {
        if (!m_menuClosing)
            hideMenu();
        return false;
    }
    if (!m_menuOverlay->isVisible()) {
        removeMenuEventFilter();
        return false;
    }
    switch (type) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        const QPoint global = mouse->globalPosition().toPoint();
        if (!m_menuOverlay->geometry().contains(global))
            hideMenu();
        return false;
    }
    case QEvent::KeyPress: {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            hideMenu();
            return true;
        }
        return false;
    }
    case QEvent::FocusOut:
        if (!m_menuClosing) {
            if (watched == menuView
                || (isMenuObject(watched)
                    && QGuiApplication::focusWindow() != menuView)) {
                hideMenu();
            }
        }
        return false;
    case QEvent::ApplicationDeactivate:
        if (!m_menuClosing)
            hideMenu();
        return false;
    case QEvent::WindowDeactivate:
        if (watched == menuView) {
            if (!m_menuClosing)
                hideMenu();
            return false;
        }
        // QPA plugins that ignore WindowDoesNotAcceptFocus briefly deactivate
        // the rail while the menu itself takes focus; keep the menu open then.
        if (QGuiApplication::focusWindow() == menuView
            && QGuiApplication::applicationState() == Qt::ApplicationActive) {
            return false;
        }
        if (!m_menuClosing)
            hideMenu();
        return false;
    case QEvent::ApplicationStateChange:
        if (QGuiApplication::applicationState() != Qt::ApplicationActive
            && !m_menuClosing) {
            hideMenu();
        }
        return false;
    default:
        break;
    }
    return false;
}

void QmlDockRail::dismissMenu()
{
    hideMenu();
}

void QmlDockRail::menuAction(int action)
{
    const int index = m_menuTabIndex;
    hideMenu();
    if (index < 0 || index >= m_tabs.size())
        return;
    const QString id = m_tabs.at(index).id;
    if (action == 0)
        emit expandRequested(id);
    else if (action == 1)
        emit storeRequested(id);
    else if (action == 2)
        emit deleteRequested(id);
}

QStringList QmlDockRail::loadErrors() const
{
    QStringList messages = m_overlay.loadErrors();
    if (m_preview) {
        for (const QString &error : m_preview->loadErrors()) {
            if (!messages.contains(error))
                messages.append(error);
        }
    }
    if (m_menuOverlay) {
        for (const QString &error : m_menuOverlay->loadErrors()) {
            if (!messages.contains(error))
                messages.append(error);
        }
    }
    return messages;
}
