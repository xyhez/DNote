#include "QmlAiResultPopup.h"

#include <QDebug>
#include <QKeyEvent>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QRegularExpression>
#include <QTextDocument>

#include <algorithm>
#include <cmath>

namespace {

const QUrl kAiPopupUrl(QStringLiteral("qrc:/qt/qml/DNote/Ui/Overlays/AiResultPopup.qml"));
constexpr int kDefaultPopupWidth = 720;
constexpr int kDefaultPopupHeight = 405;
constexpr int kMinPopupWidth = 480;
constexpr int kMinPopupHeight = 270;
constexpr int kResizeBorder = 8;
constexpr int kPlaceMargin = 8;

QString actionTitle(AiAction action)
{
    switch (action) {
    case AiAction::Translate:
        return QStringLiteral("AI 翻译");
    case AiAction::TranslateExplain:
        return QStringLiteral("AI 翻译讲解");
    }
    return QStringLiteral("AI 助手");
}

QString markdownPlainText(const QString &markdown)
{
    if (markdown.isEmpty())
        return QString();
    QTextDocument document;
    document.setMarkdown(markdown);
    return document.toPlainText();
}

QColor mixColor(const QColor &from, const QColor &to, qreal factor)
{
    const qreal clamped = std::clamp(factor, 0.0, 1.0);
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * clamped,
                            from.greenF() + (to.greenF() - from.greenF()) * clamped,
                            from.blueF() + (to.blueF() - from.blueF()) * clamped,
                            from.alphaF() + (to.alphaF() - from.alphaF()) * clamped);
}

QPoint roundedLocalPoint(qreal x, qreal y)
{
    return QPoint(qRound(x), qRound(y));
}

qreal relativeLuminance(const QColor &color)
{
    auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92
                                  : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
        + 0.0722 * linear(color.blueF());
}

qreal contrastRatio(const QColor &left, const QColor &right)
{
    const qreal leftLuminance = relativeLuminance(left);
    const qreal rightLuminance = relativeLuminance(right);
    return (std::max(leftLuminance, rightLuminance) + 0.05)
        / (std::min(leftLuminance, rightLuminance) + 0.05);
}

QColor selectionColorForPaper(const QColor &paper)
{
    constexpr qreal TargetContrast = 1.55;
    const qreal paperLuminance = relativeLuminance(paper);
    const qreal darkenMax = (paperLuminance + 0.05) / 0.05;
    const qreal lightenMax = 1.05 / (paperLuminance + 0.05);
    const QColor toward = darkenMax >= lightenMax ? QColor(Qt::black) : QColor(Qt::white);
    qreal low = 0.0;
    qreal high = 1.0;
    for (int iteration = 0; iteration < 24; ++iteration) {
        const qreal middle = (low + high) / 2.0;
        if (contrastRatio(mixColor(paper, toward, middle), paper) >= TargetContrast)
            high = middle;
        else
            low = middle;
    }
    return mixColor(paper, toward, high);
}

bool validCustomColor(const QString &color)
{
    static const QRegularExpression pattern(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return pattern.match(color).hasMatch();
}

bool isDarkPaper(const QColor &paper)
{
    auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(paper.redF())
        + 0.7152 * linear(paper.greenF())
        + 0.0722 * linear(paper.blueF());
    return luminance < 0.18;
}

} // namespace

QmlAiResultPopup::QmlAiResultPopup(QObject *parent)
    : QObject(parent)
{
    setObjectName(QStringLiteral("aiResultPopup"));
    m_palette = Palette{};
    setNoteColor(NoteColor::Yellow);

    m_view = new QQuickView;
    m_view->setObjectName(QStringLiteral("aiResultPopup"));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                     | Qt::WindowDoesNotAcceptFocus);
    m_view->setColor(Qt::transparent);
    m_view->setMinimumSize(QSize(kMinPopupWidth, kMinPopupHeight));
    m_view->resize(kDefaultPopupWidth, kDefaultPopupHeight);
    m_view->rootContext()->setContextProperty(QStringLiteral("aiPopupModel"), this);
    m_view->setSource(kAiPopupUrl);
    m_view->installEventFilter(this);

    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            qWarning().noquote() << "DNote QML AI popup load error:" << error.toString();
    }

    setButtons(false, false, QStringLiteral("取消"));
    adjustPopupSize();
    m_view->hide();
}

QmlAiResultPopup::~QmlAiResultPopup()
{
    delete m_view;
    m_view = nullptr;
}

void QmlAiResultPopup::setNoteColor(NoteColor color, const QString &customColor)
{
    Palette palette;
    switch (color) {
    case NoteColor::Mint:
        palette.paper = QColor(QStringLiteral("#D8F6E5"));
        break;
    case NoteColor::Blue:
        palette.paper = QColor(QStringLiteral("#DDE8FF"));
        break;
    case NoteColor::Pink:
        palette.paper = QColor(QStringLiteral("#FFD8E4"));
        break;
    case NoteColor::Yellow:
    default:
        palette.paper = QColor(QStringLiteral("#FFF3C4"));
        break;
    }
    if (validCustomColor(customColor))
        palette.paper = QColor(customColor);

    const bool darkPaper = isDarkPaper(palette.paper);
    palette.topBar = darkPaper ? palette.paper.lighter(115) : palette.paper.darker(103);
    palette.ink = darkPaper ? QColor(QStringLiteral("#F4F4F4"))
                            : QColor(QStringLiteral("#2B2B2B"));
    palette.secondary = mixColor(palette.ink, palette.paper, 0.30);
    palette.muted = mixColor(palette.ink, palette.paper, 0.55);
    const QColor separatorBase = darkPaper ? QColor(Qt::white) : QColor(Qt::black);
    palette.separator = separatorBase;
    palette.separator.setAlpha(darkPaper ? 30 : 22);
    palette.link = darkPaper ? QColor(QStringLiteral("#8AB4FF"))
                             : QColor(QStringLiteral("#2F6FEB"));
    palette.selection = selectionColorForPaper(palette.paper);
    const QColor darkText(Qt::black);
    const QColor lightText(Qt::white);
    palette.selectionText = contrastRatio(darkText, palette.selection)
            >= contrastRatio(lightText, palette.selection)
        ? darkText
        : lightText;

    m_palette = palette;
    emit paletteChanged();
}

QColor QmlAiResultPopup::cardColor() const
{
    QColor paper = m_palette.paper;
    paper.setAlpha(250);
    return paper;
}

QColor QmlAiResultPopup::borderColor() const
{
    QColor border = m_palette.ink;
    border.setAlpha(48);
    return border;
}

QColor QmlAiResultPopup::gripColor() const
{
    QColor grip = m_palette.ink;
    grip.setAlpha(85);
    return grip;
}

QString QmlAiResultPopup::contentText() const
{
    if (m_markdownMode)
        return markdownPlainText(m_bodyText);
    return m_bodyText;
}

void QmlAiResultPopup::setContent(const QString &title, const QString &body, bool markdown)
{
    m_title = title;
    m_bodyText = body;
    m_markdownMode = markdown;
    emit contentChanged();
}

void QmlAiResultPopup::setLoading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void QmlAiResultPopup::setButtons(bool showCopy, bool showReplace, const QString &cancelText)
{
    const bool changed = m_copyVisible != showCopy || m_replaceVisible != showReplace
        || m_cancelText != cancelText;
    m_copyVisible = showCopy;
    m_replaceVisible = showReplace;
    m_cancelText = cancelText;
    if (changed)
        emit buttonsChanged();
}

void QmlAiResultPopup::showLoading(AiAction action)
{
    setLoading(true);
    setContent(actionTitle(action),
               action == AiAction::Translate
                   ? QStringLiteral("正在翻译，请稍候…")
                   : QStringLiteral("正在准备翻译讲解，请稍候…"),
               false);
    setButtons(false, false, QStringLiteral("取消"));
    m_userResized = false;
    adjustPopupSize();
}

void QmlAiResultPopup::showResult(AiAction action, const QString &markdown)
{
    setLoading(false);
    setContent(actionTitle(action), markdown, true);
    const bool canReplace = action != AiAction::TranslateExplain;
    setButtons(true, canReplace,
               canReplace ? QStringLiteral("取消") : QStringLiteral("关闭"));
    adjustPopupSize();
}

void QmlAiResultPopup::showError(AiAction action, const QString &message)
{
    setLoading(false);
    setContent(actionTitle(action), message, false);
    setButtons(false, false, QStringLiteral("关闭"));
    adjustPopupSize();
}

void QmlAiResultPopup::showHint(const QString &message)
{
    setLoading(false);
    setContent(QStringLiteral("AI 助手"), message, false);
    setButtons(false, false, QStringLiteral("关闭"));
    m_userResized = false;
    adjustPopupSize();
}

Qt::Edges QmlAiResultPopup::edgesAt(const QPoint &position) const
{
    Qt::Edges edges;
    if (!m_view)
        return edges;
    const int width = m_view->width();
    const int height = m_view->height();
    if (position.x() <= kResizeBorder)
        edges |= Qt::LeftEdge;
    if (position.x() >= width - 1 - kResizeBorder)
        edges |= Qt::RightEdge;
    if (position.y() <= kResizeBorder)
        edges |= Qt::TopEdge;
    if (position.y() >= height - 1 - kResizeBorder)
        edges |= Qt::BottomEdge;
    return edges;
}

void QmlAiResultPopup::adjustPopupSize()
{
    if (!m_view)
        return;
    if (!m_userResized) {
        QSize target(kDefaultPopupWidth, kDefaultPopupHeight);
        if (m_bounds.isValid()) {
            const QSize available(qMax(1, m_bounds.width() - 24),
                                  qMax(1, m_bounds.height() - 24));
            if (target.width() > available.width() || target.height() > available.height())
                target = target.scaled(available, Qt::KeepAspectRatio);
        }
        const int width = qMax(kMinPopupWidth, target.width());
        const int height = qMax(kMinPopupHeight, target.height());
        if (m_view->width() != width || m_view->height() != height)
            m_view->resize(width, height);
    } else {
        const int width = qMax(m_view->minimumWidth(), m_view->width());
        const int height = qMax(m_view->minimumHeight(), m_view->height());
        if (m_view->width() != width || m_view->height() != height)
            m_view->resize(width, height);
    }
    clampToBounds();
}

void QmlAiResultPopup::clampToBounds()
{
    if (!m_view || !m_bounds.isValid())
        return;
    const int targetWidth = qMin(m_view->width(), m_bounds.width());
    const int targetHeight = qMin(m_view->height(), m_bounds.height());
    if (targetWidth != m_view->width() || targetHeight != m_view->height())
        m_view->resize(targetWidth, targetHeight);
    const int maxX = m_bounds.right() - m_view->width() + 1;
    const int maxY = m_bounds.bottom() - m_view->height() + 1;
    const int x = qBound(m_bounds.left(), m_view->x(), qMax(m_bounds.left(), maxX));
    const int y = qBound(m_bounds.top(), m_view->y(), qMax(m_bounds.top(), maxY));
    if (x != m_view->x() || y != m_view->y())
        m_view->setPosition(x, y);
}

void QmlAiResultPopup::placeNear(const QPoint &globalAnchor, const QRect &screenBounds)
{
    if (!m_view)
        return;
    m_bounds = screenBounds;
    adjustPopupSize();
    int x = globalAnchor.x() - m_view->width() / 2;
    int y = globalAnchor.y() + 10;
    if (m_bounds.isValid()) {
        if (y + m_view->height() > m_bounds.bottom() - kPlaceMargin + 1)
            y = globalAnchor.y() - m_view->height() - 10;
        const int minX = m_bounds.left() + kPlaceMargin;
        const int maxX = m_bounds.right() - m_view->width() + 1 - kPlaceMargin;
        const int minY = m_bounds.top() + kPlaceMargin;
        const int maxY = m_bounds.bottom() - m_view->height() + 1 - kPlaceMargin;
        x = maxX < minX ? minX : qBound(minX, x, maxX);
        y = maxY < minY ? minY : qBound(minY, y, maxY);
    }
    m_view->setPosition(x, y);
}

void QmlAiResultPopup::show()
{
    if (m_view)
        m_view->show();
}

void QmlAiResultPopup::raise()
{
    if (m_view)
        m_view->raise();
}

void QmlAiResultPopup::hide()
{
    cancelPointerInteraction();
    if (m_view)
        m_view->hide();
}

bool QmlAiResultPopup::isVisible() const
{
    return m_view && m_view->isVisible();
}

int QmlAiResultPopup::edgeMaskAt(qreal localX, qreal localY) const
{
    const Qt::Edges edges = edgesAt(roundedLocalPoint(localX, localY));
    int mask = 0;
    if (edges.testFlag(Qt::LeftEdge))
        mask |= 1;
    if (edges.testFlag(Qt::RightEdge))
        mask |= 2;
    if (edges.testFlag(Qt::TopEdge))
        mask |= 4;
    if (edges.testFlag(Qt::BottomEdge))
        mask |= 8;
    return mask;
}

void QmlAiResultPopup::requestCopy()
{
    emit copyRequested();
}

void QmlAiResultPopup::requestReplace()
{
    emit replaceRequested();
}

void QmlAiResultPopup::requestCancel()
{
    emit cancelRequested();
}

QPoint QmlAiResultPopup::pointerGlobal(const QPointF &local) const
{
    if (!m_view)
        return QPoint();
    return m_view->position() + roundedLocalPoint(local.x(), local.y());
}

void QmlAiResultPopup::beginPointer(qreal localX, qreal localY)
{
    if (!m_view)
        return;
    const QPoint local = roundedLocalPoint(localX, localY);
    m_pressGlobal = pointerGlobal(QPointF(localX, localY));
    m_startGeometry = m_view->geometry();
    const Qt::Edges edges = edgesAt(local);
    if (edges != Qt::Edges()) {
        m_resizing = true;
        m_dragging = false;
        m_resizeEdges = edges;
    } else {
        m_dragging = true;
        m_resizing = false;
        m_resizeEdges = Qt::Edges();
    }
}

void QmlAiResultPopup::movePointer(qreal localX, qreal localY)
{
    if (!m_view || (!m_dragging && !m_resizing))
        return;
    const QPoint global = pointerGlobal(QPointF(localX, localY));
    const QPoint delta = global - m_pressGlobal;
    if (m_resizing) {
        const QRect bounds = m_bounds.isValid() ? m_bounds : m_startGeometry;
        int left = m_startGeometry.left();
        int top = m_startGeometry.top();
        int right = m_startGeometry.right();
        int bottom = m_startGeometry.bottom();
        const int minW = m_view->minimumWidth();
        const int minH = m_view->minimumHeight();
        if (m_resizeEdges.testFlag(Qt::LeftEdge))
            left = qBound(bounds.left(), left + delta.x(), right - minW + 1);
        if (m_resizeEdges.testFlag(Qt::RightEdge))
            right = qBound(left + minW - 1, right + delta.x(), bounds.right());
        if (m_resizeEdges.testFlag(Qt::TopEdge))
            top = qBound(bounds.top(), top + delta.y(), bottom - minH + 1);
        if (m_resizeEdges.testFlag(Qt::BottomEdge))
            bottom = qBound(top + minH - 1, bottom + delta.y(), bounds.bottom());
        const QRect resized(QPoint(left, top), QPoint(right, bottom));
        if (resized != m_view->geometry()) {
            m_view->setGeometry(resized);
            m_userResized = true;
        }
        return;
    }
    if (m_dragging) {
        QPoint target = m_startGeometry.topLeft() + delta;
        if (m_bounds.isValid()) {
            const int maxX = m_bounds.right() - m_view->width() + 1;
            const int maxY = m_bounds.bottom() - m_view->height() + 1;
            target.setX(maxX < m_bounds.left()
                            ? m_bounds.left()
                            : qBound(m_bounds.left(), target.x(), maxX));
            target.setY(maxY < m_bounds.top()
                            ? m_bounds.top()
                            : qBound(m_bounds.top(), target.y(), maxY));
        }
        m_view->setPosition(target);
    }
}

void QmlAiResultPopup::endPointer()
{
    resetPointerState();
}

void QmlAiResultPopup::resetPointerState()
{
    m_dragging = false;
    m_resizing = false;
    m_resizeEdges = Qt::Edges();
    m_pressGlobal = QPoint();
    m_startGeometry = QRect();
}

void QmlAiResultPopup::cancelPointerInteraction()
{
    resetPointerState();
    if (m_view && m_view->rootObject())
        QMetaObject::invokeMethod(m_view->rootObject(), "cancelPointer");
}

bool QmlAiResultPopup::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view) {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                requestCancel();
                keyEvent->accept();
                return true;
            }
        } else if (event->type() == QEvent::Hide) {
            cancelPointerInteraction();
        }
    }
    return QObject::eventFilter(watched, event);
}

QStringList QmlAiResultPopup::loadErrors() const
{
    QStringList messages;
    if (!m_view)
        return messages;
    for (const QQmlError &error : m_view->errors())
        messages.append(error.toString());
    return messages;
}
