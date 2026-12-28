#include "QmlAboutDialog.h"

#include "QmlDialogSupport.h"

#include <QCoreApplication>
#include <QEvent>
#include <QPointer>
#include <QQmlContext>
#include <QQuickView>
#include <QUrl>

namespace {

const QUrl kDialogUrl(QStringLiteral("qrc:/qt/qml/DNote/Ui/Dialogs/AboutDialog.qml"));

} // namespace

QmlAboutDialog::QmlAboutDialog(QObject *parent)
    : QObject(parent)
    , m_version(QCoreApplication::applicationVersion())
{
    m_view = new QQuickView;
    m_view->setTitle(titleText());
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->resize(420, 270);
    m_view->rootContext()->setContextProperty(QStringLiteral("aboutModel"), this);
    DialogSupport::captureQmlWarnings(m_view, &m_loadWarnings);
    m_view->setSource(kDialogUrl);
    m_view->installEventFilter(this);
}

QmlAboutDialog::~QmlAboutDialog()
{
    if (m_view)
        m_view->removeEventFilter(this);
    delete m_view;
    m_view = nullptr;
}

void QmlAboutDialog::setVersion(const QString &version)
{
    if (m_version == version)
        return;
    m_version = version;
    m_view->setTitle(titleText());
    emit versionChanged();
}

QString QmlAboutDialog::titleText() const
{
    return QStringLiteral("关于 DNote");
}

QString QmlAboutDialog::headingText() const
{
    return QStringLiteral("DNote %1").arg(m_version);
}

QString QmlAboutDialog::descriptionText() const
{
    return QStringLiteral("DSticky 风格的跨平台桌面便签。");
}

QString QmlAboutDialog::dataText() const
{
    return QStringLiteral("Qt 6 · 数据全部保存在本机。");
}

QString QmlAboutDialog::aboutText() const
{
    return headingText() + QLatin1Char('\n') + descriptionText() + QLatin1Char('\n')
           + dataText();
}

void QmlAboutDialog::open()
{
    m_open = true;
    DialogSupport::showCentered(m_view);
    DialogSupport::focusRoot(m_view);
}

void QmlAboutDialog::show()
{
    open();
}

QStringList QmlAboutDialog::loadErrors() const
{
    return DialogSupport::loadErrorsFor(m_view, m_loadWarnings);
}

bool QmlAboutDialog::isOpen() const
{
    return m_open && m_view && m_view->isVisible();
}

void QmlAboutDialog::requestClose()
{
    if (m_closing)
        return;
    m_closing = true;
    m_open = false;
    if (m_view)
        m_view->hide();
    QPointer<QmlAboutDialog> guard(this);
    emit closeRequested();
    if (!guard)
        return;
    emit closed();
    if (!guard)
        return;
    m_closing = false;
}

void QmlAboutDialog::close()
{
    requestClose();
}

bool QmlAboutDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::Close) {
        requestClose();
        return true;
    }
    return QObject::eventFilter(watched, event);
}
