#pragma once

#include "model/Note.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QEvent;
class QQuickView;

/**
 * @brief QQuickView host mirroring the old ExportSelectionDialog behaviour.
 *
 * The old modal QDialog::exec() loop is replaced by open() plus accepted() /
 * rejected() / finished(bool) and exportRequested(QStringList). The host closes
 * its view after a successful requestExport().
 */
class QmlExportSelectionDialog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows CONSTANT)
    Q_PROPERTY(int rowCount READ rowCount CONSTANT)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(QStringList selectedNoteIds READ selectedNoteIds NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList selectedIds READ selectedIds NOTIFY selectionChanged)
    Q_PROPERTY(bool allSelected READ allSelected NOTIFY selectionChanged)
    Q_PROPERTY(QString exportButtonText READ exportButtonText NOTIFY selectionChanged)
    Q_PROPERTY(bool exportButtonEnabled READ exportButtonEnabled NOTIFY selectionChanged)
    Q_PROPERTY(QString selectAllButtonText READ selectAllButtonText NOTIFY selectionChanged)

public:
    explicit QmlExportSelectionDialog(const QList<Note> &notes, QObject *parent = nullptr);
    ~QmlExportSelectionDialog() override;

    /**
     * @brief Returns the selected note IDs in display order.
     */
    QStringList selectedNoteIds() const;

    /**
     * @brief Returns how many notes are selected.
     */
    int selectedCount() const;

    /**
     * @brief Selects or clears one row.
     */
    void setNoteSelected(int index, bool selected);

    /**
     * @brief Selects or clears every row.
     */
    void selectAllNotes(bool selected);

    QVariantList rows() const { return m_rows; }
    int rowCount() const { return m_notes.size(); }
    QVariantList selectedIds() const;
    bool allSelected() const { return !m_notes.isEmpty() && selectedCount() == m_notes.size(); }
    QString exportButtonText() const;
    bool exportButtonEnabled() const { return selectedCount() > 0; }
    QString selectAllButtonText() const;

    void open();
    void show();
    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

    Q_INVOKABLE void toggleRow(int index);
    Q_INVOKABLE void toggleSelectAll();
    Q_INVOKABLE void requestExport();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void reject();

signals:
    void selectionChanged();
    void exportRequested(const QStringList &noteIds);
    void accepted();
    void rejected();
    void finished(bool accepted);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuildRows();

    QList<Note> m_notes;
    QList<bool> m_selected;
    QVariantList m_rows;
    bool m_accepted = false;
    bool m_finishedDialog = false;

    QQuickView *m_view = nullptr;
    QStringList m_loadWarnings;
};
