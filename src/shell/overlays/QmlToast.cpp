#include "QmlToast.h"

#include <QDebug>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickView>
#include <QScreen>
#include <QTimer>

namespace {

const QUrl kToastUrl(QStringLiteral("qrc:/qt/qml/DNote/Ui/Overlays/Toast.qml"));
constexpr int kToastHeight = 50;
constexpr int kMinToastWidth = 300;
const QFont toastFont()
{
    QFont font;
    font.setFamilies({QStringLiteral("JetBrains Mono"), QStringLiteral("WenQuanYi Micro Hei"),
                      QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Source Han Sans SC")});
    font.setPixelSize(12);
    return font;
}

} // namespace

QmlToast::QmlToast(QObject *parent)
    : QObject(parent)
{
    m_timer = new QTimer(this);
    m_timer->setObjectName(QStringLiteral("toastTimer"));
    m_timer->setSingleShot(true);
    m_timer->setInterval(m_autoHideInterval);

    m_view = new QQuickView;
    m_view->setObjectName(QStringLiteral("toast"));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                     | Qt::WindowDoesNotAcceptFocus);
    m_view->setColor(Qt::transparent);
    m_view->resize(330, kToastHeight);
    m_view->rootContext()->setContextProperty(QStringLiteral("toastModel"), this);
    m_view->setSource(kToastUrl);

    connect(m_timer, &QTimer::timeout, this, [this] {
        if (m_view)
            m_view->hide();
    });

    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            qWarning().noquote() << "DNote QML toast load error:" << error.toString();
    }
}

QmlToast::~QmlToast()
{
    delete m_view;
    m_view = nullptr;
}

void QmlToast::setAutoHideInterval(int milliseconds)
{
    const int clamped = qMax(1, milliseconds);
    if (m_autoHideInterval == clamped)
        return;
    m_autoHideInterval = clamped;
    if (m_timer)
        m_timer->setInterval(m_autoHideInterval);
    emit autoHideIntervalChanged();
}

void QmlToast::updatePopupWidth()
{
    const QFontMetrics metrics(toastFont());
    const int undoWidth = m_undoText.isEmpty() ? 0 : metrics.horizontalAdvance(m_undoText) + 12;
    const int width = qMax(kMinToastWidth,
                           metrics.horizontalAdvance(m_message) + undoWidth + 70);
    if (m_view)
        m_view->resize(width, kToastHeight);
}

void QmlToast::showMessage(const QString &message, const QString &undoText,
                           const QRect &anchorRect)
{
    const bool changed = m_message != message || m_undoText != undoText;
    m_message = message;
    m_undoText = undoText;
    updatePopupWidth();

    const int width = m_view->width();
    const int height = kToastHeight;
    if (anchorRect.isValid()) {
        const int x = anchorRect.center().x() - width / 2;
        const int y = anchorRect.bottom() - 20 - height + 1;
        m_view->setPosition(x, y);
    } else if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        m_view->setPosition(available.center().x() - width / 2,
                            available.bottom() - height - 46);
    }

    if (changed)
        emit contentChanged();
    m_view->show();
    m_view->raise();
    m_timer->start(m_autoHideInterval);
}

void QmlToast::triggerUndo()
{
    if (m_timer)
        m_timer->stop();
    if (m_view)
        m_view->hide();
    emit undoClicked();
}

QStringList QmlToast::loadErrors() const
{
    QStringList messages;
    if (!m_view)
        return messages;
    for (const QQmlError &error : m_view->errors())
        messages.append(error.toString());
    return messages;
}
