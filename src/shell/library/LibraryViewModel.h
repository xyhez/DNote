#pragma once

#include "LibraryNoteRowsModel.h"
#include "model/Note.h"

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>

#include <map>

/**
 * @brief Presentation model backing the QML library window and panel.
 *
 * Notes are converted into bindable QML data: a flattened folder tree that
 * preserves selection and expansion across rebuilds, sorted visible rows,
 * count labels and empty-state text. The logic mirrors the legacy
 * LibraryWindow widget implementation.
 */
class LibraryViewModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList folderNodes READ folderNodes NOTIFY foldersChanged)
    Q_PROPERTY(QVariantList notes READ notes NOTIFY notesChanged)
    Q_PROPERTY(QObject *noteRows READ noteRows CONSTANT)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY notesChanged)
    Q_PROPERTY(int visibleCount READ visibleCount NOTIFY notesChanged)
    Q_PROPERTY(int unclassifiedCount READ unclassifiedCount NOTIFY foldersChanged)
    Q_PROPERTY(QString countLabel READ countLabel NOTIFY notesChanged)
    Q_PROPERTY(bool emptyVisible READ emptyVisible NOTIFY notesChanged)
    Q_PROPERTY(QString emptyText READ emptyText NOTIFY notesChanged)
    Q_PROPERTY(bool allEmpty READ allEmpty NOTIFY notesChanged)
    Q_PROPERTY(int selectedKind READ selectedKind NOTIFY foldersChanged)
    Q_PROPERTY(QString selectedPath READ selectedPath NOTIFY foldersChanged)
    Q_PROPERTY(int treeRevision READ treeRevision NOTIFY foldersChanged)

public:
    enum FilterKind {
        FilterAll = 0,
        FilterFolder = 1,
        FilterUnclassified = 2,
    };
    Q_ENUM(FilterKind)

    explicit LibraryViewModel(QObject *parent = nullptr);

    QVariantList folderNodes() const { return m_folderNodes; }
    QVariantList notes() const { return m_visibleRows; }
    QObject *noteRows() const;
    LibraryNoteRowsModel *rowModel() const { return m_rowModel; }

    int totalCount() const { return m_notes.size(); }
    int visibleCount() const { return m_visibleCount; }
    int unclassifiedCount() const { return m_unclassifiedCount; }
    QString countLabel() const;
    bool emptyVisible() const { return m_visibleNotes.isEmpty(); }
    QString emptyText() const;
    bool allEmpty() const { return m_notes.isEmpty(); }
    int selectedKind() const { return m_selectedKind; }
    QString selectedPath() const { return m_selectedPath; }
    int treeRevision() const { return m_treeRevision; }

    void setNotes(const QList<Note> &notes);
    void updateNote(const Note &note);

    Q_INVOKABLE void selectFilter(int kind, const QString &path = QString());
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectFolder(const QString &path);
    Q_INVOKABLE void selectUnclassified();
    Q_INVOKABLE void toggleFolder(const QString &path);
    Q_INVOKABLE void viewNote(const QString &id);
    Q_INVOKABLE void deleteNote(const QString &id);
    Q_INVOKABLE void startWindowMove();
    Q_INVOKABLE void requestClose();

signals:
    void foldersChanged();
    void notesChanged();
    void viewRequested(const QString &id);
    void deleteRequested(const QString &id);
    void windowMoveRequested();
    void closeRequested();

private:
    struct FolderNode {
        QString name;
        QString path;
        std::map<QString, FolderNode> children;
        int directCount = 0;
        int totalCount = 0;
    };

    void rebuildFolderTree();
    void rebuildFolderFlatNodes();
    void appendFolderNode(const FolderNode &node, int depth, QVariantList &nodes) const;
    void applyFolderFilter();
    bool folderExists(const QString &path) const;
    void addAncestorPaths(const QString &path);
    static void collectFolderPaths(const FolderNode &node, QSet<QString> &paths);

    QList<Note> m_notes;
    QList<Note> m_visibleNotes;
    QVariantList m_visibleRows;
    QVariantList m_folderNodes;
    LibraryNoteRowsModel *m_rowModel = nullptr;
    FolderNode m_treeRoot;
    QSet<QString> m_expandedPaths;
    int m_unclassifiedCount = 0;
    int m_visibleCount = 0;
    int m_treeRevision = 0;
    int m_selectedKind = FilterAll;
    QString m_selectedPath;
    bool m_treeHadItems = false;
};
