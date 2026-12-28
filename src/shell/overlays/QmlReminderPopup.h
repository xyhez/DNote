#pragma once

#include <QDateTime>
#include <QRect>
#include <QString>
#include <QStringList>

#include <QObject>

class QQuickView;

/**
 * @brief QQuickView host for the QML reminder popup.
 *
 * Mirrors the legacy Widgets ReminderPopup API. The legacy showFor(QWidget *)
 * overload is replaced by showFor(const QRect &) taking the anchor window's
 * global rectangle; all other public methods and signals keep their names.
 */
class QmlReminderPopup : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QDateTime dateTime READ dateTime NOTIFY dateTimeChanged)
    Q_PROPERTY(QString inputText READ inputText WRITE setInputText NOTIFY inputTextChanged)

public:
    explicit QmlReminderPopup(QObject *parent = nullptr);
    ~QmlReminderPopup() override;

    /**
     * @brief Initializes the date editor with an existing reminder.
     */
    void setReminder(const QDateTime &dateTime);

    /**
     * @brief Shows the popup below the note top bar.
     * @param anchorGlobalRect Global rectangle of the anchoring note window.
     */
    void showFor(const QRect &anchorGlobalRect);

    QDateTime dateTime() const { return m_dateTime; }
    QString inputText() const { return m_inputText; }
    void setInputText(const QString &text);

    Q_INVOKABLE void applyPreset(int index);
    Q_INVOKABLE void confirm();
    Q_INVOKABLE void clearReminder();
    Q_INVOKABLE void dismiss();

    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

signals:
    /**
     * @brief Emitted when the user confirms a reminder time.
     */
    void reminderSet(const QDateTime &dateTime);

    /**
     * @brief Emitted when the user clears the reminder.
     */
    void reminderCleared();

    /**
     * @brief Emitted when the popup closes without applying.
     */
    void dismissed();

    void dateTimeChanged();
    void inputTextChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setDateTimeInternal(const QDateTime &dateTime, bool updateInput);
    void focusDateInput();

    QQuickView *m_view = nullptr;
    QDateTime m_dateTime;
    QString m_inputText;
};
