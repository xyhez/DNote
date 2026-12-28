#include "QmlMagicLampOverlay.h"

#include <QEasingCurve>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QPropertyAnimation>
#include <QQmlEngine>
#include <QPointer>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {

const QUrl kMagicLampUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Overlays/MagicLampOverlay.qml"));
constexpr int BoundsProgressSamples = 20;
constexpr int BoundsMargin = 2;

enum class LampSide {
    Top,
    Bottom,
    Left,
    Right,
};

LampSide resolveSide(const QRect &start, const QRect &end, DockEdge edge)
{
    switch (edge) {
    case DockEdge::Top:
        return LampSide::Top;
    case DockEdge::Left:
        return LampSide::Left;
    case DockEdge::Right:
        return LampSide::Right;
    case DockEdge::None:
    default:
        break;
    }
    const QPointF delta = QPointF(end.center()) - QPointF(start.center());
    if (std::abs(delta.x()) > std::abs(delta.y()))
        return delta.x() < 0 ? LampSide::Left : LampSide::Right;
    return delta.y() < 0 ? LampSide::Top : LampSide::Bottom;
}

QList<int> gridLines(int length)
{
    QList<int> lines;
    for (int value = 0; value < length; value += QmlMagicLampOverlay::GridCellSize)
        lines.append(value);
    if (lines.isEmpty() || lines.last() != length)
        lines.append(length);
    return lines;
}

qreal progressFactor(qreal offset, qreal denominator)
{
    if (qFuzzyIsNull(denominator))
        return 1.0;
    return std::abs(std::min(offset / denominator, 1.0));
}

QPointF deformPoint(const QRect &start, const QRect &end, LampSide side,
                    qreal localX, qreal localY, qreal progress)
{
    const qreal width = start.width();
    const qreal height = start.height();
    if (width <= 0.0 || height <= 0.0)
        return QPointF(start.topLeft()) + QPointF(localX, localY);
    const qreal geoX = start.x();
    const qreal geoY = start.y();
    const qreal iconX = end.x();
    const qreal iconY = end.y();
    const qreal iconW = end.width();
    const qreal iconH = end.height();

    auto mapX = [&](qreal pp) {
        return (iconX + iconW * (localX / width) - (localX + geoX)) * pp + localX;
    };
    auto mapY = [&](qreal pp) {
        return (iconY + iconH * (localY / height) - (localY + geoY)) * pp + localY;
    };

    switch (side) {
    case LampSide::Bottom: {
        const qreal qf = localY + (height - localY) * progress;
        const qreal cube = (qf * qf * qf) / (height * height * height);
        const qreal offset = (iconY + localY - geoY) * progress * cube;
        const qreal pp = progressFactor(offset, iconY + iconH - geoY - localY);
        const qreal y = std::min(iconY, geoY + localY + offset);
        return QPointF(geoX + mapX(pp), y);
    }
    case LampSide::Top: {
        const qreal qf = height - localY + localY * progress;
        const qreal cube = (qf * qf * qf) / (height * height * height);
        const qreal offset = (geoY - iconH + height + localY - iconY)
            * progress * cube;
        const qreal pp = progressFactor(offset,
                                        geoY - iconH + height - iconY - (height - localY));
        const qreal y = std::max(iconY + iconH, geoY + localY - offset);
        return QPointF(geoX + mapX(pp), y);
    }
    case LampSide::Left: {
        const qreal qf = width - localX + localX * progress;
        const qreal cube = (qf * qf * qf) / (width * width * width);
        qreal offset = (geoX - iconW + width + localX - iconX) * progress * cube;
        const qreal pp = progressFactor(offset,
                                        geoX - iconW + width - iconX - (width - localX));
        offset = -offset;
        const qreal x = std::max(iconX + iconW, geoX + localX + offset);
        return QPointF(x, geoY + mapY(pp));
    }
    case LampSide::Right: {
        const qreal qf = localX + (width - localX) * progress;
        const qreal cube = (qf * qf * qf) / (width * width * width);
        const qreal offset = (iconX + localX - geoX) * progress * cube;
        const qreal pp = progressFactor(offset, iconX + iconW - geoX - localX);
        const qreal x = std::min(iconX, geoX + localX + offset);
        return QPointF(x, geoY + mapY(pp));
    }
    }
    return QPointF(geoX + localX, geoY + localY);
}

class SnapshotImageProvider : public QQuickImageProvider
{
public:
    explicit SnapshotImageProvider(const QImage &image)
        : QQuickImageProvider(QQuickImageProvider::Image)
        , m_image(image.convertToFormat(QImage::Format_ARGB32_Premultiplied))
    {
    }

    QImage requestImage(const QString &, QSize *size, const QSize &requestedSize) override
    {
        QImage result = m_image;
        if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0)
            result = result.scaled(requestedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (size)
            *size = result.size();
        return result;
    }

private:
    QImage m_image;
};

} // namespace

QPointF QmlMagicLampOverlay::deformedGlobalPoint(const QRect &start, const QRect &end,
                                                 DockEdge edge, qreal localX, qreal localY,
                                                 qreal progress)
{
    return deformPoint(start, end, resolveSide(start, end, edge), localX, localY, progress);
}

QmlMagicLampOverlay::QmlMagicLampOverlay(const QImage &snapshot, const QRect &start,
                                         const QRect &end, DockEdge edge, QObject *parent)
    : QObject(parent)
    , m_overlay(true, false)
    , m_snapshot(snapshot)
    , m_start(start)
    , m_end(end)
    , m_edge(edge)
{
    setObjectName(QStringLiteral("magicLampOverlay"));
    m_bounds = animationBounds(start, end, edge);
    m_overlay.setGeometry(m_bounds);
    const QString providerId = QStringLiteral("magicLampSnapshot_%1")
        .arg(reinterpret_cast<quintptr>(this), 0, 16);
    m_snapshotUrl = QStringLiteral("image://%1/snapshot").arg(providerId);
    if (m_overlay.view() && m_overlay.view()->engine()) {
        m_overlay.view()->engine()->addImageProvider(
            providerId, new SnapshotImageProvider(m_snapshot));
    }
    m_overlay.load(kMagicLampUrl, QStringLiteral("magicLampOverlay"),
                   QStringLiteral("magicLampModel"), this);
}

QmlMagicLampOverlay::~QmlMagicLampOverlay()
{
    if (m_animation)
        m_animation->stop();
    m_overlay.clear();
}

QRect QmlMagicLampOverlay::animationBounds(const QRect &start, const QRect &end, DockEdge edge)
{
    if (!start.isValid() || !end.isValid())
        return start.united(end);
    const LampSide side = resolveSide(start, end, edge);
    const QList<int> xs = gridLines(start.width());
    const QList<int> ys = gridLines(start.height());

    qreal minX = start.x();
    qreal maxX = start.x() + start.width();
    qreal minY = start.y();
    qreal maxY = start.y() + start.height();
    for (int step = 0; step <= BoundsProgressSamples; ++step) {
        const qreal progress = step / qreal(BoundsProgressSamples);
        for (int y : ys) {
            for (int x : xs) {
                const QPointF point = deformPoint(start, end, side, x, y, progress);
                minX = std::min(minX, point.x());
                maxX = std::max(maxX, point.x());
                minY = std::min(minY, point.y());
                maxY = std::max(maxY, point.y());
            }
        }
    }
    QRect bounds = QRectF(minX, minY, maxX - minX, maxY - minY).toAlignedRect()
                       .united(end)
                       .adjusted(-BoundsMargin, -BoundsMargin, BoundsMargin, BoundsMargin);
    QRect screens;
    for (QScreen *screen : QGuiApplication::screens())
        screens = screens.united(screen->geometry());
    if (screens.isValid()) {
        const QRect clipped = bounds.intersected(screens);
        if (clipped.isValid())
            bounds = clipped;
    }
    return bounds;
}

void QmlMagicLampOverlay::start()
{
    if (m_animation) {
        QPropertyAnimation *previous = m_animation;
        m_animation = nullptr;
        previous->stop();
        previous->deleteLater();
    }
    setProgress(0.0);
    m_overlay.show();
    m_overlay.raise();
    if (QObject *root = m_overlay.view() ? m_overlay.view()->rootObject() : nullptr) {
        QMetaObject::invokeMethod(root, "requestMeshPaint");
        QTimer::singleShot(0, root, [root]() {
            QMetaObject::invokeMethod(root, "requestMeshPaint");
        });
    }
    QPropertyAnimation *animation =
        new QPropertyAnimation(this, QByteArrayLiteral("progress"), this);
    m_animation = animation;
    animation->setDuration(qMax(0, m_duration));
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setEasingCurve(QEasingCurve::Linear);
    connect(animation, &QPropertyAnimation::finished, this, [this, animation] {
        if (m_animation != animation)
            return;
        m_animation = nullptr;
        animation->deleteLater();
        m_overlay.hide();
        const bool shouldDelete = m_autoDelete;
        QPointer<QmlMagicLampOverlay> guard(this);
        emit finished();
        if (!guard || !shouldDelete || guard->m_animation)
            return;
        guard->deleteLater();
    });
    animation->start();
}

void QmlMagicLampOverlay::stop()
{
    if (m_animation)
        m_animation->stop();
}

void QmlMagicLampOverlay::setProgress(qreal progress)
{
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    if (qFuzzyCompare(m_progress + 1.0, clamped + 1.0))
        return;
    m_progress = clamped;
    emit progressChanged();
}

void QmlMagicLampOverlay::setReverse(bool reverse)
{
    if (m_reverse == reverse)
        return;
    m_reverse = reverse;
    emit reverseChanged();
}

void QmlMagicLampOverlay::setDuration(int milliseconds)
{
    m_duration = qMax(0, milliseconds);
}
