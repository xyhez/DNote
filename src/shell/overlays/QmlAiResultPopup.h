#pragma once

#include "ai/AiTypes.h"
#include "model/Note.h"

#include <QColor>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>

class QQuickView;

/**
 * @brief QQuickView host for the QML AI result popup.
 *
 * Mirrors the legacy Widgets AiResultPopup public methods, signals, state texts
 * and floating geometry/drag/resize behavior.
 */
class QmlAiResultPopup : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString title READ title NOTIFY contentChanged)
    Q_PROPERTY(QString bodyText READ bodyText NOTIFY contentChanged)
    Q_PROPERTY(bool markdownMode READ markdownMode NOTIFY contentChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool copyVisible READ copyVisible NOTIFY buttonsChanged)
    Q_PROPERTY(bool replaceVisible READ replaceVisible NOTIFY buttonsChanged)
    Q_PROPERTY(QString cancelText READ cancelText NOTIFY buttonsChanged)
    Q_PROPERTY(QColor cardColor READ cardColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor topBarColor READ topBarColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor inkColor READ inkColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor mutedColor READ mutedColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor separatorColor READ separatorColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor selectionTextColor READ selectionTextColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor borderColor READ borderColor NOTIFY paletteChanged)
    Q_PROPERTY(QColor gripColor READ gripColor NOTIFY paletteChanged)

public:
    explicit QmlAiResultPopup(QObject *parent = nullptr);
    ~QmlAiResultPopup() override;

    void showLoading(AiAction action);
    void setNoteColor(NoteColor color, const QString &customColor = QString());
    void showResult(AiAction action, const QString &markdown);
    void showError(AiAction action, const QString &message);
    void showHint(const QString &message);
    void placeNear(const QPoint &globalAnchor, const QRect &screenBounds);

    /**
     * @brief Window facade mirrored from the legacy QWidget popup.
     */
    void show();
    void raise();
    void hide();
    bool isVisible() const;

    /**
     * @brief Returns the resize edge mask for a local point using the same
     *        rounding convention as pointer drag/resize handling.
     */
    Q_INVOKABLE int edgeMaskAt(qreal localX, qreal localY) const;

    bool isLoading() const { return m_loading; }
    QString contentText() const;

    QString title() const { return m_title; }
    QString bodyText() const { return m_bodyText; }
    bool markdownMode() const { return m_markdownMode; }
    bool copyVisible() const { return m_copyVisible; }
    bool replaceVisible() const { return m_replaceVisible; }
    QString cancelText() const { return m_cancelText; }

    QColor cardColor() const;
    QColor topBarColor() const { return m_palette.topBar; }
    QColor inkColor() const { return m_palette.ink; }
    QColor mutedColor() const { return m_palette.muted; }
    QColor separatorColor() const { return m_palette.separator; }
    QColor selectionColor() const { return m_palette.selection; }
    QColor selectionTextColor() const { return m_palette.selectionText; }
    QColor borderColor() const;
    QColor gripColor() const;

    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

    Q_INVOKABLE void requestCopy();
    Q_INVOKABLE void requestReplace();
    Q_INVOKABLE void requestCancel();

    Q_INVOKABLE void beginPointer(qreal localX, qreal localY);
    Q_INVOKABLE void movePointer(qreal localX, qreal localY);
    Q_INVOKABLE void endPointer();

signals:
    void copyRequested();
    void replaceRequested();
    void cancelRequested();

    void contentChanged();
    void loadingChanged();
    void buttonsChanged();
    void paletteChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Palette {
        QColor paper;
        QColor topBar;
        QColor ink;
        QColor secondary;
        QColor muted;
        QColor separator;
        QColor link;
        QColor selection;
        QColor selectionText;
    };

    Qt::Edges edgesAt(const QPoint &position) const;
    void adjustPopupSize();
    void clampToBounds();
    void setButtons(bool showCopy, bool showReplace, const QString &cancelText);
    void setContent(const QString &title, const QString &body, bool markdown);
    void setLoading(bool loading);
    void resetPointerState();
    void cancelPointerInteraction();
    QPoint pointerGlobal(const QPointF &local) const;

    QQuickView *m_view = nullptr;
    Palette m_palette;

    QString m_title;
    QString m_bodyText;
    bool m_markdownMode = false;
    bool m_loading = false;
    bool m_copyVisible = false;
    bool m_replaceVisible = false;
    QString m_cancelText = QStringLiteral("取消");

    bool m_userResized = false;
    bool m_dragging = false;
    bool m_resizing = false;
    QRect m_bounds;
    QPoint m_pressGlobal;
    QRect m_startGeometry;
    Qt::Edges m_resizeEdges;
};
