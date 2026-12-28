#pragma once

#include "model/Note.h"
#include "QmlOverlayHost.h"

#include <QImage>
#include <QObject>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QStringList>

class QPropertyAnimation;
class QQuickView;

/**
 * @brief QML overlay host for the KWin Magic-Lamp style collapse animation.
 *
 * Deforms the note snapshot on a 40px mesh toward the target dock tab with
 * the KWin magiclamp vertex formula. The mesh is rasterized in QML Canvas
 * from a snapshot image provider; the host owns the transparent input-
 * transparent overlay window and drives the progress animation.
 */
class QmlMagicLampOverlay : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int startX READ startX CONSTANT)
    Q_PROPERTY(int startY READ startY CONSTANT)
    Q_PROPERTY(int startWidth READ startWidth CONSTANT)
    Q_PROPERTY(int startHeight READ startHeight CONSTANT)
    Q_PROPERTY(int endX READ endX CONSTANT)
    Q_PROPERTY(int endY READ endY CONSTANT)
    Q_PROPERTY(int endWidth READ endWidth CONSTANT)
    Q_PROPERTY(int endHeight READ endHeight CONSTANT)
    Q_PROPERTY(int originX READ originX CONSTANT)
    Q_PROPERTY(int originY READ originY CONSTANT)
    Q_PROPERTY(int edge READ edgeInt CONSTANT)
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged)
    Q_PROPERTY(bool reverse READ reverse WRITE setReverse NOTIFY reverseChanged)
    Q_PROPERTY(QString snapshotUrl READ snapshotUrl CONSTANT)

public:
    static constexpr int GridCellSize = 40;
    static constexpr int DurationMs = 250;

    QmlMagicLampOverlay(const QImage &snapshot, const QRect &start, const QRect &end,
                        DockEdge edge = DockEdge::None, QObject *parent = nullptr);
    ~QmlMagicLampOverlay() override;

    /**
     * @brief Returns the overlay bounds covering the deformed mesh on all screens.
     */
    static QRect animationBounds(const QRect &start, const QRect &end,
                                 DockEdge edge = DockEdge::None);

    /**
     * @brief Returns a deformed global point for QML/C++ formula parity checks.
     */
    static QPointF deformedGlobalPoint(const QRect &start, const QRect &end,
                                       DockEdge edge, qreal localX, qreal localY,
                                       qreal progress);

    void start();
    void stop();

    qreal progress() const { return m_progress; }
    void setProgress(qreal progress);
    bool reverse() const { return m_reverse; }
    void setReverse(bool reverse);
    qreal visualProgress() const { return m_reverse ? 1.0 - m_progress : m_progress; }
    const QImage &snapshot() const { return m_snapshot; }

    QRect startRect() const { return m_start; }
    QRect endRect() const { return m_end; }
    DockEdge edge() const { return m_edge; }
    int edgeInt() const { return static_cast<int>(m_edge); }

    int duration() const { return m_duration; }
    void setDuration(int milliseconds);
    bool isVisible() const { return m_overlay.isVisible(); }

    bool autoDelete() const { return m_autoDelete; }
    void setAutoDelete(bool enabled) { m_autoDelete = enabled; }

    int startX() const { return m_start.x(); }
    int startY() const { return m_start.y(); }
    int startWidth() const { return m_start.width(); }
    int startHeight() const { return m_start.height(); }
    int endX() const { return m_end.x(); }
    int endY() const { return m_end.y(); }
    int endWidth() const { return m_end.width(); }
    int endHeight() const { return m_end.height(); }
    int originX() const { return m_bounds.x(); }
    int originY() const { return m_bounds.y(); }
    QString snapshotUrl() const { return m_snapshotUrl; }

    QQuickView *view() const { return m_overlay.view(); }
    QStringList loadErrors() const { return m_overlay.loadErrors(); }
    QmlOverlayHost &overlay() { return m_overlay; }

signals:
    void progressChanged();
    void reverseChanged();
    void finished();

private:
    QmlOverlayHost m_overlay;
    QImage m_snapshot;
    QRect m_start;
    QRect m_end;
    QRect m_bounds;
    DockEdge m_edge = DockEdge::None;
    QString m_snapshotUrl;
    qreal m_progress = 0.0;
    bool m_reverse = false;
    int m_duration = DurationMs;
    bool m_autoDelete = true;
    QPropertyAnimation *m_animation = nullptr;
};
