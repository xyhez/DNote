#pragma once

#include <QRect>
#include <QString>
#include <QStringList>

#include <QObject>

class QQuickView;
class QTimer;

/**
 * @brief QQuickView host for the QML undo toast.
 *
 * Mirrors the public API and geometry behavior of the legacy Widgets Toast
 * while rendering the dark rounded pill through QML.
 */
class QmlToast : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString message READ message NOTIFY contentChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY contentChanged)
    Q_PROPERTY(bool undoVisible READ undoVisible NOTIFY contentChanged)
    Q_PROPERTY(int autoHideInterval READ autoHideInterval WRITE setAutoHideInterval
                   NOTIFY autoHideIntervalChanged)

public:
    explicit QmlToast(QObject *parent = nullptr);
    ~QmlToast() override;

    /**
     * @brief Shows a message with an optional undo action.
     * @param message Text to display.
     * @param undoText Undo button text; empty hides the button.
     * @param anchorRect Optional note card rectangle to anchor the toast near;
     *        empty uses the primary screen bottom center.
     */
    void showMessage(const QString &message, const QString &undoText = QStringLiteral("撤销"),
                     const QRect &anchorRect = QRect());

    QString message() const { return m_message; }
    QString undoText() const { return m_undoText; }
    bool undoVisible() const { return !m_undoText.isEmpty(); }

    int autoHideInterval() const { return m_autoHideInterval; }
    void setAutoHideInterval(int milliseconds);

    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

    Q_INVOKABLE void triggerUndo();

signals:
    void undoClicked();
    void contentChanged();
    void autoHideIntervalChanged();

private:
    void updatePopupWidth();

    QQuickView *m_view = nullptr;
    QTimer *m_timer = nullptr;
    QString m_message;
    QString m_undoText;
    int m_autoHideInterval = 4000;
};
