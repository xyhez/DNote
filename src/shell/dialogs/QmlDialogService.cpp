#include "QmlDialogService.h"

#include "QmlDialogSupport.h"

#include <QEvent>
#include <QMetaObject>
#include <QPointer>
#include <QQmlContext>
#include <QQuickView>
#include <QUrl>

namespace {

const QUrl kDialogUrl(QStringLiteral("qrc:/qt/qml/DNote/Ui/Dialogs/MessageDialog.qml"));

} // namespace

QmlDialogService::QmlDialogService(QObject *parent)
    : QObject(parent)
{
    m_view = new QQuickView;
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->resize(420, 240);
    m_view->rootContext()->setContextProperty(QStringLiteral("dialogService"), this);
    DialogSupport::captureQmlWarnings(m_view, &m_loadWarnings);
    m_view->setSource(kDialogUrl);
    m_view->installEventFilter(this);
}

QmlDialogService::~QmlDialogService()
{
    if (m_view)
        m_view->removeEventFilter(this);
    delete m_view;
    m_view = nullptr;
}

int QmlDialogService::confirm(const QString &title, const QString &message,
                              std::function<void(bool)> callback)
{
    return confirm(title, message, QStringLiteral("是"), QStringLiteral("否"),
                   std::move(callback));
}

int QmlDialogService::confirm(const QString &title, const QString &message,
                              const QString &acceptText, const QString &rejectText,
                              std::function<void(bool)> callback)
{
    Request request;
    request.kind = RequestKind::Confirm;
    request.title = title;
    request.message = message;
    request.acceptText = acceptText.isEmpty() ? QStringLiteral("是") : acceptText;
    request.rejectText = rejectText.isEmpty() ? QStringLiteral("否") : rejectText;
    request.showReject = true;
    request.confirmCallback = std::move(callback);
    return enqueue(std::move(request));
}

int QmlDialogService::warning(const QString &title, const QString &message,
                              std::function<void()> callback)
{
    Request request;
    request.kind = RequestKind::Warning;
    request.title = title;
    request.message = message;
    request.acceptText = QStringLiteral("确定");
    request.showReject = false;
    request.voidCallback = std::move(callback);
    return enqueue(std::move(request));
}

int QmlDialogService::information(const QString &title, const QString &message,
                                  std::function<void()> callback)
{
    Request request;
    request.kind = RequestKind::Information;
    request.title = title;
    request.message = message;
    request.acceptText = QStringLiteral("确定");
    request.showReject = false;
    request.voidCallback = std::move(callback);
    return enqueue(std::move(request));
}

int QmlDialogService::inputText(const QString &title, const QString &label,
                                const QString &initialText,
                                std::function<void(bool, const QString &)> callback)
{
    Request request;
    request.kind = RequestKind::Input;
    request.title = title;
    request.message = label;
    request.acceptText = QStringLiteral("确定");
    request.rejectText = QStringLiteral("取消");
    request.showReject = true;
    request.inputText = initialText;
    request.inputCallback = std::move(callback);
    return enqueue(std::move(request));
}

int QmlDialogService::selectOpenFile(const QString &title, const QString &directory,
                                     const QString &filter,
                                     std::function<void(const QString &)> callback)
{
    const int requestId = m_nextRequestId++;
    QString file;
    if (m_openFileProvider)
        file = m_openFileProvider(title, directory, filter);
    emit openFileResolved(requestId, file);
    if (callback)
        callback(file);
    return requestId;
}

int QmlDialogService::selectOpenFiles(const QString &title, const QString &directory,
                                      const QString &filter,
                                      std::function<void(const QStringList &)> callback)
{
    const int requestId = m_nextRequestId++;
    QStringList files;
    if (m_openFilesProvider)
        files = m_openFilesProvider(title, directory, filter);
    emit openFilesResolved(requestId, files);
    if (callback)
        callback(files);
    return requestId;
}

int QmlDialogService::selectDirectory(const QString &title, const QString &directory,
                                      std::function<void(const QString &)> callback)
{
    const int requestId = m_nextRequestId++;
    QString selected;
    if (m_directoryProvider)
        selected = m_directoryProvider(title, directory);
    emit directoryResolved(requestId, selected);
    if (callback)
        callback(selected);
    return requestId;
}

void QmlDialogService::setOpenFileProvider(OpenFileProvider provider)
{
    m_openFileProvider = std::move(provider);
}

void QmlDialogService::setOpenFilesProvider(OpenFilesProvider provider)
{
    m_openFilesProvider = std::move(provider);
}

void QmlDialogService::setDirectoryProvider(DirectoryProvider provider)
{
    m_directoryProvider = std::move(provider);
}

bool QmlDialogService::hasOpenFileProvider() const
{
    return static_cast<bool>(m_openFileProvider);
}

bool QmlDialogService::hasOpenFilesProvider() const
{
    return static_cast<bool>(m_openFilesProvider);
}

bool QmlDialogService::hasDirectoryProvider() const
{
    return static_cast<bool>(m_directoryProvider);
}

int QmlDialogService::activeRequestId() const
{
    return m_hasCurrent ? m_current.id : 0;
}

QString QmlDialogService::kind() const
{
    if (!m_hasCurrent)
        return QString();
    switch (m_current.kind) {
    case RequestKind::Confirm:
        return QStringLiteral("confirm");
    case RequestKind::Warning:
        return QStringLiteral("warning");
    case RequestKind::Information:
        return QStringLiteral("information");
    case RequestKind::Input:
        return QStringLiteral("input");
    }
    return QString();
}

QString QmlDialogService::title() const
{
    return m_hasCurrent ? m_current.title : QString();
}

QString QmlDialogService::message() const
{
    return m_hasCurrent ? m_current.message : QString();
}

QString QmlDialogService::acceptText() const
{
    return m_hasCurrent ? m_current.acceptText : QString();
}

QString QmlDialogService::rejectText() const
{
    return m_hasCurrent ? m_current.rejectText : QString();
}

bool QmlDialogService::showReject() const
{
    return m_hasCurrent && m_current.showReject;
}

bool QmlDialogService::inputVisible() const
{
    return m_hasCurrent && m_current.kind == RequestKind::Input;
}

QString QmlDialogService::inputText() const
{
    return inputVisible() ? m_current.inputText : QString();
}

void QmlDialogService::setInputText(const QString &text)
{
    if (!m_hasCurrent || m_current.kind != RequestKind::Input)
        return;
    if (m_current.inputText == text)
        return;
    m_current.inputText = text;
    emit currentChanged();
}

QStringList QmlDialogService::loadErrors() const
{
    return DialogSupport::loadErrorsFor(m_view, m_loadWarnings);
}

void QmlDialogService::accept()
{
    resolveCurrent(true);
}

void QmlDialogService::cancel()
{
    resolveCurrent(false);
}

int QmlDialogService::enqueue(Request request)
{
    const int id = m_nextRequestId++;
    request.id = id;
    if (!m_hasCurrent && !m_resolving && m_pending.isEmpty())
        startRequest(std::move(request));
    else
        m_pending.enqueue(std::move(request));
    return id;
}

void QmlDialogService::startRequest(Request request)
{
    const int requestId = request.id;
    m_current = std::move(request);
    m_hasCurrent = true;
    QPointer<QmlDialogService> guard(this);
    emit currentChanged();
    if (!guard)
        return;
    // A currentChanged handler may have cancelled or replaced this request.
    if (!m_hasCurrent || m_current.id != requestId)
        return;
    DialogSupport::showCentered(m_view);
    DialogSupport::focusRoot(m_view);
    if (m_view && m_view->rootObject())
        QMetaObject::invokeMethod(m_view->rootObject(), "focusInput");
}

void QmlDialogService::resolveCurrent(bool accepted)
{
    if (!m_hasCurrent)
        return;
    Request request = std::move(m_current);
    const QString inputValue = accepted ? request.inputText : QString();
    m_hasCurrent = false;
    // Mark resolving before currentChanged so re-entrant enqueueing is queued
    // behind the current request's signals and callbacks.
    m_resolving = true;
    if (m_view)
        m_view->hide();
    QPointer<QmlDialogService> guard(this);
    emit currentChanged();
    if (!guard)
        return;

    switch (request.kind) {
    case RequestKind::Confirm:
        emit confirmResolved(request.id, accepted);
        if (!guard)
            return;
        if (request.confirmCallback)
            request.confirmCallback(accepted);
        break;
    case RequestKind::Warning:
        emit warningResolved(request.id);
        if (!guard)
            return;
        if (request.voidCallback)
            request.voidCallback();
        break;
    case RequestKind::Information:
        emit informationResolved(request.id);
        if (!guard)
            return;
        if (request.voidCallback)
            request.voidCallback();
        break;
    case RequestKind::Input:
        emit inputResolved(request.id, accepted, inputValue);
        if (!guard)
            return;
        if (request.inputCallback)
            request.inputCallback(accepted, inputValue);
        break;
    }
    if (!guard)
        return;
    m_resolving = false;
    startQueuedIfIdle();
}

bool QmlDialogService::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::Close) {
        QPointer<QmlDialogService> guard(this);
        if (m_hasCurrent) {
            cancel();
            if (!guard)
                return true;
        } else if (m_view) {
            m_view->hide();
        }
        return true;
    }
    return QObject::eventFilter(watched, event);
}

void QmlDialogService::startQueuedIfIdle()
{
    if (m_hasCurrent || m_resolving)
        return;
    if (m_pending.isEmpty())
        return;
    Request next = m_pending.dequeue();
    startRequest(std::move(next));
}
