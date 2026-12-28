#include "QmlRecallWindow.h"

#include "RecallViewModel.h"

#include <QCursor>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QUrl>

namespace {

const QUrl kRecallWindowUrl(QStringLiteral("qrc:/qt/qml/DNote/Ui/windows/RecallWindow.qml"));

void appendUnique(QStringList &list, const QString &text)
{
    if (!text.isEmpty() && !list.contains(text))
        list.append(text);
}

} // namespace

QmlRecallWindow::QmlRecallWindow(QObject *parent)
    : QObject(parent)
{
    m_model = new RecallViewModel;
    m_view = new QQuickView;
    m_view->setTitle(QStringLiteral("回忆便签"));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->resize(580, 520);
    m_view->rootContext()->setContextProperty(QStringLiteral("recallModel"), m_model);
    if (QQmlEngine *engine = m_view->engine()) {
        connect(engine, &QQmlEngine::warnings, m_view,
                [this](const QList<QQmlError> &items) {
                    for (const QQmlError &error : items)
                        appendUnique(m_loadWarnings, error.toString());
                });
    }
    m_view->setSource(kRecallWindowUrl);
    m_view->installEventFilter(this);

    connect(m_model, &RecallViewModel::questionSubmitted, this,
            &QmlRecallWindow::questionSubmitted);
    connect(m_model, &RecallViewModel::cancelRequested, this,
            &QmlRecallWindow::cancelRequested);
    connect(m_model, &RecallViewModel::openNoteRequested, this,
            &QmlRecallWindow::openNoteRequested);
    connect(m_model, &RecallViewModel::focusInputRequested, this,
            &QmlRecallWindow::focusQuestionInput);
    connect(m_model, &RecallViewModel::windowMoveRequested, this, [this] {
        if (m_view)
            m_view->startSystemMove();
    });
    connect(m_model, &RecallViewModel::closeRequested, this,
            &QmlRecallWindow::closeWindow);

    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            qWarning().noquote() << "DNote QML recall load error:" << error.toString();
    }
}

QmlRecallWindow::~QmlRecallWindow()
{
    if (m_view)
        m_view->removeEventFilter(this);
    delete m_view;
    m_view = nullptr;
    delete m_model;
    m_model = nullptr;
}

void QmlRecallWindow::showWithFocus()
{
    if (!m_view)
        return;
    if (!m_view->isVisible()) {
        if (QScreen *screen = QGuiApplication::screenAt(QCursor::pos())) {
            const QRect available = screen->availableGeometry();
            m_view->setPosition(available.center()
                                - QPoint(m_view->width() / 2, m_view->height() / 2));
        }
    }
    m_view->show();
    if (QGuiApplication::platformName() != QLatin1String("offscreen"))
        m_view->raise();
    m_view->requestActivate();
    focusQuestionInput();
}

void QmlRecallWindow::showLoading()
{
    if (m_model)
        m_model->showLoading();
}

void QmlRecallWindow::showAnswer(const QString &markdown, const QList<RecallSource> &sources)
{
    if (m_model)
        m_model->showAnswer(markdown, sources);
}

void QmlRecallWindow::showError(const QString &message)
{
    if (m_model)
        m_model->showError(message);
}

bool QmlRecallWindow::isLoading() const
{
    return m_model && m_model->loading();
}

QString QmlRecallWindow::questionText() const
{
    return m_model ? m_model->questionText() : QString();
}

void QmlRecallWindow::setQuestionText(const QString &text)
{
    if (m_model)
        m_model->setQuestionText(text);
}

QStringList QmlRecallWindow::loadErrors() const
{
    QStringList messages = m_loadWarnings;
    if (m_view) {
        for (const QQmlError &error : m_view->errors())
            appendUnique(messages, error.toString());
    }
    return messages;
}

void QmlRecallWindow::focusQuestionInput()
{
    if (!m_view || !m_view->rootObject())
        return;
    QMetaObject::invokeMethod(m_view->rootObject(), "focusQuestionInput");
}

void QmlRecallWindow::closeWindow()
{
    if (!m_view)
        return;
    QPointer<QmlRecallWindow> guard(this);
    if (m_model && m_model->loading())
        m_model->cancel();
    if (!guard)
        return;
    if (m_view)
        m_view->hide();
}

bool QmlRecallWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::Close) {
        closeWindow();
        return true;
    }
    return QObject::eventFilter(watched, event);
}
