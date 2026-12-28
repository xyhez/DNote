#pragma once

#include "model/Note.h"
#include "QmlOverlayHost.h"

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

class QPropertyAnimation;

/**
 * @brief QML host for the Win-style hover preview card of a docked note.
 *
 * Mirrors the legacy DockPreview content normalization and reveal/hide
 * animation, while rendering the 208x58 tinted card through QML.
 */
class QmlDockPreview : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged)
    Q_PROPERTY(QString previewText READ previewText NOTIFY contentChanged)
    Q_PROPERTY(QColor paperColor READ paper NOTIFY contentChanged)
    Q_PROPERTY(QColor cardColor READ cardColor NOTIFY contentChanged)
    Q_PROPERTY(int edge READ edgeInt NOTIFY contentChanged)

public:
    static constexpr int Width = 208;
    static constexpr int Height = 58;

    explicit QmlDockPreview(QObject *parent = nullptr);
    ~QmlDockPreview() override;

    qreal progress() const { return m_progress; }
    void setProgress(qreal progress);

    void setContent(const QString &preview, const QColor &paper, DockEdge edge);
    QString previewText() const;
    QColor paper() const { return m_paper; }
    QColor cardColor() const;
    DockEdge edge() const { return m_edge; }
    int edgeInt() const { return static_cast<int>(m_edge); }

    void animateIn();
    void animateOut();
    void hideImmediately();

    void show();
    void hide();
    void raise();
    bool isVisible() const;
    void setGeometry(const QRect &rect);
    QRect geometry() const;

    int revealDuration() const { return m_revealDuration; }
    void setRevealDuration(int milliseconds);
    int hideDuration() const { return m_hideDuration; }
    void setHideDuration(int milliseconds);

    QQuickView *view() const { return m_overlay.view(); }
    QStringList loadErrors() const { return m_overlay.loadErrors(); }
    QmlOverlayHost &overlay() { return m_overlay; }

signals:
    void progressChanged();
    void contentChanged();
    void shown();
    void hidden();

private:
    void finishAnimation();

    QmlOverlayHost m_overlay;
    QPropertyAnimation *m_animation = nullptr;
    QString m_text;
    QColor m_paper;
    DockEdge m_edge = DockEdge::None;
    qreal m_progress = 0.0;
    int m_revealDuration = 155;
    int m_hideDuration = 180;
    bool m_hideOnFinish = false;
};
