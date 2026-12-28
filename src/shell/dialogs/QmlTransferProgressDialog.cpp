#include "QmlTransferProgressDialog.h"

#include "QmlDialogSupport.h"

#include <QEvent>
#include <QPointer>
#include <QQmlContext>
#include <QQuickView>
#include <QUrl>

namespace {

const QUrl kDialogUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Dialogs/TransferProgressDialog.qml"));

} // namespace

QmlTransferProgressDialog::QmlTransferProgressDialog(Kind kind, const QStringList &fileNames,
                                                     QObject *parent)
    : QObject(parent)
    , m_kind(kind)
    , m_fileNames(fileNames)
{
    for (int index = 0; index < m_fileNames.size(); ++index)
        m_rowsData.append(Row{});
    buildRows();

    m_view = new QQuickView;
    m_view->setTitle(titleText());
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->resize(404, 432);
    m_view->rootContext()->setContextProperty(QStringLiteral("transferModel"), this);
    DialogSupport::captureQmlWarnings(m_view, &m_loadWarnings);
    m_view->setSource(kDialogUrl);
    m_view->installEventFilter(this);
}

QmlTransferProgressDialog::~QmlTransferProgressDialog()
{
    if (m_view)
        m_view->removeEventFilter(this);
    delete m_view;
    m_view = nullptr;
}

QString QmlTransferProgressDialog::operationName() const
{
    return m_kind == Kind::Import ? QStringLiteral("导入") : QStringLiteral("导出");
}

QmlTransferProgressDialog::Status QmlTransferProgressDialog::statusAt(int index) const
{
    if (index < 0 || index >= m_rowsData.size())
        return Status::Pending;
    return m_rowsData.at(index).status;
}

QString QmlTransferProgressDialog::statusTextAt(int index) const
{
    if (index < 0 || index >= m_rowsData.size())
        return QString();
    const Status status = m_rowsData.at(index).status;
    switch (status) {
    case Status::Pending:
        return QStringLiteral("等待中");
    case Status::Processing:
        return QStringLiteral("处理中");
    case Status::Success:
        return QString();
    case Status::Failed:
        return operationName() + QStringLiteral("失败");
    }
    return QString();
}

QString QmlTransferProgressDialog::detailAt(int index) const
{
    if (index < 0 || index >= m_rowsData.size())
        return QString();
    return m_rowsData.at(index).detail;
}

QString QmlTransferProgressDialog::titleText() const
{
    return m_kind == Kind::Import ? QStringLiteral("导入中") : QStringLiteral("导出中");
}

QString QmlTransferProgressDialog::footerText() const
{
    const int success = successCount();
    const int failed = failureCount();
    const int total = m_rowsData.size();
    if (!m_finished)
        return QStringLiteral("文件%1中 (%2/%3)")
            .arg(operationName()).arg(success + failed).arg(total);
    if (total > 0 && success == 0 && failed == total)
        return operationName() + QStringLiteral("失败");
    if (failed > 0)
        return QStringLiteral("%1完成（成功 %2，失败 %3）")
            .arg(operationName()).arg(success).arg(failed);
    return operationName() + QStringLiteral("完成");
}

int QmlTransferProgressDialog::footerState() const
{
    if (!m_finished)
        return static_cast<int>(Status::Processing);
    const int total = m_rowsData.size();
    const int success = successCount();
    const int failed = failureCount();
    if (total > 0 && success == 0 && failed == total)
        return static_cast<int>(Status::Failed);
    return static_cast<int>(Status::Success);
}

bool QmlTransferProgressDialog::isViewButtonVisible() const
{
    return m_finished && successCount() > 0;
}

int QmlTransferProgressDialog::successCount() const
{
    int count = 0;
    for (const Row &row : m_rowsData) {
        if (row.status == Status::Success)
            ++count;
    }
    return count;
}

int QmlTransferProgressDialog::failureCount() const
{
    int count = 0;
    for (const Row &row : m_rowsData) {
        if (row.status == Status::Failed)
            ++count;
    }
    return count;
}

void QmlTransferProgressDialog::setStatus(int index, Status status, const QString &detail)
{
    if (index < 0 || index >= m_rowsData.size())
        return;
    m_rowsData[index].status = status;
    m_rowsData[index].detail = detail;
    emit stateChanged();
}

void QmlTransferProgressDialog::finish()
{
    m_finished = true;
    emit stateChanged();
}

void QmlTransferProgressDialog::open()
{
    DialogSupport::showCentered(m_view);
    DialogSupport::focusRoot(m_view);
}

void QmlTransferProgressDialog::show()
{
    open();
}

QStringList QmlTransferProgressDialog::loadErrors() const
{
    return DialogSupport::loadErrorsFor(m_view, m_loadWarnings);
}

void QmlTransferProgressDialog::requestView()
{
    if (!isViewButtonVisible())
        return;
    emit viewRequested();
}

void QmlTransferProgressDialog::requestClose()
{
    emit closeRequested();
}

bool QmlTransferProgressDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::Close) {
        if (m_view)
            m_view->hide();
        QPointer<QmlTransferProgressDialog> guard(this);
        emit closeRequested();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

QVariantList QmlTransferProgressDialog::statusCodes() const
{
    QVariantList codes;
    for (const Row &row : m_rowsData)
        codes.append(static_cast<int>(row.status));
    return codes;
}

QStringList QmlTransferProgressDialog::statusTexts() const
{
    QStringList texts;
    for (int index = 0; index < m_rowsData.size(); ++index)
        texts.append(statusTextAt(index));
    return texts;
}

QStringList QmlTransferProgressDialog::details() const
{
    QStringList values;
    for (const Row &row : m_rowsData)
        values.append(row.detail);
    return values;
}

void QmlTransferProgressDialog::buildRows()
{
    QVariantList nextRows;
    for (int index = 0; index < m_fileNames.size(); ++index) {
        QVariantMap model;
        model.insert(QStringLiteral("index"), index);
        model.insert(QStringLiteral("fileName"), m_fileNames.at(index));
        nextRows.append(model);
    }
    m_rows = nextRows;
}
