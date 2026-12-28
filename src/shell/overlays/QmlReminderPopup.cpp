#include "QmlReminderPopup.h"

#include <QDebug>
#include <QKeyEvent>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>

namespace {

const QUrl kReminderUrl(QStringLiteral("qrc:/qt/qml/DNote/Ui/Overlays/ReminderPopup.qml"));
constexpr int kPopupWidth = 360;
constexpr int kPopupHeight = 204;
constexpr int kTopBarHeight = 60;
constexpr int kAnchorInset = 16;

QDateTime parseDateTimeText(const QString &raw)
{
    const QString text = raw.trimmed();
    if (text.isEmpty())
        return QDateTime();
    const QStringList formats = {
        QStringLiteral("yyyy/MM/dd HH:mm"),
        QStringLiteral("yyyy-MM-dd HH:mm"),
        QStringLiteral("yyyy/M/d HH:mm"),
        QStringLiteral("yyyy-M-d HH:mm"),
    };
    for (const QString &format : formats) {
        const QDateTime parsed = QDateTime::fromString(text, format);
        if (parsed.isValid())
            return parsed;
    }
    return QDateTime();
}

} // namespace

QmlReminderPopup::QmlReminderPopup(QObject *parent)
    : QObject(parent)
{
    const QDateTime initial = QDateTime::currentDateTime().addSecs(15 * 60);
    m_dateTime = initial;
    m_inputText = initial.toString(QStringLiteral("yyyy/MM/dd HH:mm"));

    m_view = new QQuickView;
    m_view->setObjectName(QStringLiteral("reminderPopup"));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Popup | Qt::FramelessWindowHint);
    m_view->setColor(Qt::transparent);
    m_view->resize(kPopupWidth, kPopupHeight);
    m_view->rootContext()->setContextProperty(QStringLiteral("reminderModel"), this);
    m_view->setSource(kReminderUrl);
    m_view->installEventFilter(this);

    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            qWarning().noquote() << "DNote QML reminder load error:" << error.toString();
    }
}

QmlReminderPopup::~QmlReminderPopup()
{
    delete m_view;
    m_view = nullptr;
}

void QmlReminderPopup::setDateTimeInternal(const QDateTime &dateTime, bool updateInput)
{
    bool dateChanged = false;
    if (m_dateTime != dateTime) {
        m_dateTime = dateTime;
        dateChanged = true;
    }
    if (updateInput) {
        const QString text = m_dateTime.toString(QStringLiteral("yyyy/MM/dd HH:mm"));
        if (m_inputText != text) {
            m_inputText = text;
            emit inputTextChanged();
        }
    }
    if (dateChanged)
        emit dateTimeChanged();
}

void QmlReminderPopup::setReminder(const QDateTime &dateTime)
{
    const QDateTime target = dateTime.isValid()
        ? dateTime
        : QDateTime::currentDateTime().addSecs(15 * 60);
    setDateTimeInternal(target, true);
}

void QmlReminderPopup::setInputText(const QString &text)
{
    if (m_inputText == text)
        return;
    m_inputText = text;
    emit inputTextChanged();
    const QDateTime parsed = parseDateTimeText(text);
    if (parsed.isValid() && parsed != m_dateTime) {
        m_dateTime = parsed;
        emit dateTimeChanged();
    }
}

void QmlReminderPopup::applyPreset(int index)
{
    const QDateTime now = QDateTime::currentDateTime();
    QDateTime target;
    if (index == 0) {
        target = now.addSecs(15 * 60);
    } else if (index == 1) {
        target = now.addSecs(60 * 60);
    } else {
        target = QDateTime(now.date().addDays(1), QTime(9, 0));
    }
    setDateTimeInternal(target, true);
    focusDateInput();
}

void QmlReminderPopup::confirm()
{
    QDateTime target;
    if (m_inputText == m_dateTime.toString(QStringLiteral("yyyy/MM/dd HH:mm"))) {
        target = m_dateTime;
    } else {
        target = parseDateTimeText(m_inputText);
        if (!target.isValid())
            target = m_dateTime;
    }
    if (!target.isValid())
        target = QDateTime::currentDateTime().addSecs(15 * 60);
    const QDateTime now = QDateTime::currentDateTime();
    // A time in the past would fire immediately; keep at least one minute.
    if (target <= now)
        target = now.addSecs(60);
    setDateTimeInternal(target, true);
    emit reminderSet(target);
    if (m_view)
        m_view->hide();
}

void QmlReminderPopup::clearReminder()
{
    emit reminderCleared();
    if (m_view)
        m_view->hide();
}

void QmlReminderPopup::dismiss()
{
    if (m_view)
        m_view->hide();
    emit dismissed();
}

void QmlReminderPopup::focusDateInput()
{
    if (!m_view || !m_view->rootObject())
        return;
    QMetaObject::invokeMethod(m_view->rootObject(), "focusDateInput");
}

void QmlReminderPopup::showFor(const QRect &anchorGlobalRect)
{
    if (!anchorGlobalRect.isValid() || !m_view)
        return;
    const int topRightX = anchorGlobalRect.x() + anchorGlobalRect.width() - kAnchorInset;
    const int topRightY = anchorGlobalRect.y() + kTopBarHeight + 4;
    m_view->setGeometry(topRightX - kPopupWidth, topRightY, kPopupWidth, kPopupHeight);
    m_view->show();
    m_view->raise();
    focusDateInput();
}

QStringList QmlReminderPopup::loadErrors() const
{
    QStringList messages;
    if (!m_view)
        return messages;
    for (const QQmlError &error : m_view->errors())
        messages.append(error.toString());
    return messages;
}

bool QmlReminderPopup::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            dismiss();
            keyEvent->accept();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}
