#include "QmlExportSelectionDialog.h"

#include "QmlDialogSupport.h"
#include "theme/Theme.h"

#include <QColor>
#include <QEvent>
#include <QPointer>
#include <QQmlContext>
#include <QQuickView>
#include <QUrl>

namespace {

const QUrl kDialogUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Dialogs/ExportSelectionDialog.qml"));

} // namespace

QmlExportSelectionDialog::QmlExportSelectionDialog(const QList<Note> &notes, QObject *parent)
    : QObject(parent)
    , m_notes(notes)
{
    for (int index = 0; index < m_notes.size(); ++index)
        m_selected.append(false);
    rebuildRows();

    m_view = new QQuickView;
    m_view->setTitle(QStringLiteral("选择要导出的便签"));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->resize(430, 520);
    m_view->rootContext()->setContextProperty(QStringLiteral("exportSelectionModel"), this);
    DialogSupport::captureQmlWarnings(m_view, &m_loadWarnings);
    m_view->setSource(kDialogUrl);
    m_view->installEventFilter(this);
}

QmlExportSelectionDialog::~QmlExportSelectionDialog()
{
    if (m_view)
        m_view->removeEventFilter(this);
    delete m_view;
    m_view = nullptr;
}

QStringList QmlExportSelectionDialog::selectedNoteIds() const
{
    QStringList ids;
    for (int index = 0; index < m_selected.size() && index < m_notes.size(); ++index) {
        if (m_selected.at(index))
            ids.append(m_notes.at(index).id);
    }
    return ids;
}

QVariantList QmlExportSelectionDialog::selectedIds() const
{
    QVariantList ids;
    for (int index = 0; index < m_selected.size() && index < m_notes.size(); ++index) {
        if (m_selected.at(index))
            ids.append(m_notes.at(index).id);
    }
    return ids;
}

int QmlExportSelectionDialog::selectedCount() const
{
    int count = 0;
    for (bool selected : m_selected) {
        if (selected)
            ++count;
    }
    return count;
}

void QmlExportSelectionDialog::setNoteSelected(int index, bool selected)
{
    if (index < 0 || index >= m_selected.size())
        return;
    if (m_selected.at(index) == selected)
        return;
    m_selected[index] = selected;
    emit selectionChanged();
}

void QmlExportSelectionDialog::selectAllNotes(bool selected)
{
    bool changed = false;
    for (int index = 0; index < m_selected.size(); ++index) {
        if (m_selected.at(index) != selected) {
            m_selected[index] = selected;
            changed = true;
        }
    }
    if (changed)
        emit selectionChanged();
}

QString QmlExportSelectionDialog::exportButtonText() const
{
    return QStringLiteral("导出 (%1)").arg(selectedCount());
}

QString QmlExportSelectionDialog::selectAllButtonText() const
{
    return allSelected() ? QStringLiteral("取消全选") : QStringLiteral("全选");
}

void QmlExportSelectionDialog::open()
{
    m_accepted = false;
    m_finishedDialog = false;
    DialogSupport::showCentered(m_view);
    DialogSupport::focusRoot(m_view);
}

void QmlExportSelectionDialog::show()
{
    open();
}

QStringList QmlExportSelectionDialog::loadErrors() const
{
    return DialogSupport::loadErrorsFor(m_view, m_loadWarnings);
}

void QmlExportSelectionDialog::toggleRow(int index)
{
    if (index < 0 || index >= m_selected.size())
        return;
    setNoteSelected(index, !m_selected.at(index));
}

void QmlExportSelectionDialog::toggleSelectAll()
{
    selectAllNotes(selectedCount() < rowCount());
}

void QmlExportSelectionDialog::requestExport()
{
    if (m_finishedDialog)
        return;
    const QStringList ids = selectedNoteIds();
    if (ids.isEmpty())
        return;
    m_accepted = true;
    m_finishedDialog = true;
    QPointer<QmlExportSelectionDialog> guard(this);
    emit exportRequested(ids);
    if (!guard)
        return;
    if (m_view)
        m_view->hide();
    emit accepted();
    if (!guard)
        return;
    emit finished(true);
}

void QmlExportSelectionDialog::cancel()
{
    reject();
}

void QmlExportSelectionDialog::reject()
{
    if (m_finishedDialog)
        return;
    m_finishedDialog = true;
    if (m_view)
        m_view->hide();
    QPointer<QmlExportSelectionDialog> guard(this);
    emit rejected();
    if (!guard)
        return;
    emit finished(false);
}

bool QmlExportSelectionDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::Close) {
        if (!m_finishedDialog)
            reject();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

void QmlExportSelectionDialog::rebuildRows()
{
    QVariantList nextRows;
    for (int index = 0; index < m_notes.size(); ++index) {
        const Note &note = m_notes.at(index);
        QVariantMap row;
        row.insert(QStringLiteral("index"), index);
        row.insert(QStringLiteral("id"), note.id);
        row.insert(QStringLiteral("title"), note.displayTitle());
        row.insert(QStringLiteral("timeText"),
                   note.updatedAt.isValid()
                       ? note.updatedAt.toString(QStringLiteral("yyyy/M/d HH:mm"))
                       : note.createdAt.toString(QStringLiteral("yyyy/M/d HH:mm")));
        row.insert(QStringLiteral("stored"), note.inLibrary);
        row.insert(QStringLiteral("colorHex"),
                   Theme::notePalette(note.color, note.customColor)
                       .paper.name(QColor::HexRgb).toUpper());
        nextRows.append(row);
    }
    m_rows = nextRows;
}
