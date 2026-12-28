#include "LibraryViewModel.h"

#include <QColor>
#include <QDateTime>
#include <QRegularExpression>
#include <QVariantMap>

#include <algorithm>

namespace {

// These helpers mirror the model functions in src/model/Note.cpp. The QML
// library shell target intentionally depends only on Qt Core/Gui/Qml/Quick,
// not on the full dnote_model library, so the presentation model carries the
// same display title, location normalization and palette rules locally.
QString libraryNormalizeLocation(const QString &raw)
{
    QString text = raw;
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    text = text.trimmed();
    if (text.isEmpty())
        return QString();

    QStringList parts;
    const QStringList segments = text.split(QLatin1Char('/'));
    for (const QString &segment : segments) {
        QString part;
        for (QChar character : segment) {
            const ushort code = character.unicode();
            if (code < 0x20 || code == 0x7f)
                continue;
            part.append(character);
        }
        part = part.trimmed();
        if (part.isEmpty() || part == QLatin1String("."))
            continue;
        if (part == QLatin1String(".."))
            return QString();
        parts.append(part);
    }
    QString normalized = parts.join(QLatin1Char('/'));
    if (normalized.size() > 1024) {
        while (normalized.size() > 1024 && normalized.contains(QLatin1Char('/')))
            normalized = normalized.left(normalized.lastIndexOf(QLatin1Char('/')));
        if (normalized.size() > 1024)
            normalized = normalized.left(1024);
    }
    return normalized;
}

QString libraryDisplayTitle(const Note &note)
{
    const QStringList lines = note.plainText.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            QString title = trimmed;
            if (title.size() > 80)
                title = title.left(80) + QStringLiteral("…");
            return title;
        }
    }
    return QStringLiteral("空白便签");
}

QString noteLocationText(const Note &note)
{
    return note.location.isEmpty() ? QStringLiteral("未分类") : note.location;
}

QString noteTimeText(const Note &note)
{
    if (note.updatedAt.isValid())
        return note.updatedAt.toString(QStringLiteral("yyyy/M/d HH:mm"));
    if (note.createdAt.isValid())
        return note.createdAt.toString(QStringLiteral("yyyy/M/d HH:mm"));
    return QString();
}

QString noteColorHex(const Note &note)
{
    QString paper;
    switch (note.color) {
    case NoteColor::Mint:
        paper = QStringLiteral("#D8F6E5");
        break;
    case NoteColor::Blue:
        paper = QStringLiteral("#DDE8FF");
        break;
    case NoteColor::Pink:
        paper = QStringLiteral("#FFD8E4");
        break;
    case NoteColor::Yellow:
    default:
        paper = QStringLiteral("#FFF3C4");
        break;
    }
    static const QRegularExpression validCustomColor(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    if (validCustomColor.match(note.customColor).hasMatch())
        paper = note.customColor;
    return QColor(paper).name(QColor::HexRgb);
}

QVariantMap rowFromNote(const Note &note)
{
    const QString normalizedLocation = libraryNormalizeLocation(note.location);
    const QString locationText = noteLocationText(note);
    const QString time = noteTimeText(note);
    QString meta = locationText;
    if (!time.isEmpty())
        meta += QStringLiteral(" · ") + time;

    QVariantMap row;
    row.insert(QStringLiteral("id"), note.id);
    row.insert(QStringLiteral("title"), libraryDisplayTitle(note));
    row.insert(QStringLiteral("color"), noteColorHex(note));
    row.insert(QStringLiteral("location"), locationText);
    row.insert(QStringLiteral("normalizedLocation"), normalizedLocation);
    row.insert(QStringLiteral("time"), time);
    row.insert(QStringLiteral("meta"), meta);
    row.insert(QStringLiteral("unclassified"), normalizedLocation.isEmpty());
    return row;
}

} // namespace

LibraryViewModel::LibraryViewModel(QObject *parent)
    : QObject(parent)
    , m_rowModel(new LibraryNoteRowsModel(this))
{
}

QObject *LibraryViewModel::noteRows() const
{
    return m_rowModel;
}

QString LibraryViewModel::countLabel() const
{
    return QStringLiteral("%1 张").arg(m_visibleCount);
}

QString LibraryViewModel::emptyText() const
{
    return m_notes.isEmpty() ? QStringLiteral("暂无便签")
                             : QStringLiteral("该文件夹暂无便签");
}

void LibraryViewModel::setNotes(const QList<Note> &notes)
{
    m_notes = notes;
    rebuildFolderTree();
}

void LibraryViewModel::updateNote(const Note &note)
{
    bool found = false;
    bool locationChanged = false;
    for (Note &stored : m_notes) {
        if (stored.id != note.id)
            continue;
        locationChanged =
            libraryNormalizeLocation(stored.location) != libraryNormalizeLocation(note.location);
        stored = note;
        found = true;
        break;
    }
    if (!found)
        return;
    if (locationChanged) {
        rebuildFolderTree();
        return;
    }

    for (int row = 0; row < m_visibleNotes.size(); ++row) {
        if (m_visibleNotes.at(row).id != note.id)
            continue;
        m_visibleNotes[row] = note;
        const QVariantMap updated = rowFromNote(note);
        m_visibleRows[row] = updated;
        m_rowModel->updateRow(row, updated);
        emit notesChanged();
        return;
    }
}

void LibraryViewModel::selectFilter(int kind, const QString &path)
{
    const int effectiveKind = (kind == FilterFolder || kind == FilterUnclassified)
        ? kind
        : FilterAll;
    const QString effectivePath = effectiveKind == FilterFolder
        ? libraryNormalizeLocation(path)
        : QString();
    if (m_selectedKind == effectiveKind && m_selectedPath == effectivePath)
        return;
    m_selectedKind = effectiveKind;
    m_selectedPath = effectivePath;
    if (m_selectedKind == FilterFolder)
        addAncestorPaths(m_selectedPath);
    rebuildFolderFlatNodes();
    applyFolderFilter();
    emit foldersChanged();
    emit notesChanged();
}

void LibraryViewModel::selectAll()
{
    selectFilter(FilterAll, QString());
}

void LibraryViewModel::selectFolder(const QString &path)
{
    selectFilter(FilterFolder, path);
}

void LibraryViewModel::selectUnclassified()
{
    selectFilter(FilterUnclassified, QString());
}

void LibraryViewModel::toggleFolder(const QString &path)
{
    const QString normalized = libraryNormalizeLocation(path);
    if (normalized.isEmpty() || !folderExists(normalized))
        return;
    if (m_expandedPaths.contains(normalized))
        m_expandedPaths.remove(normalized);
    else
        m_expandedPaths.insert(normalized);
    rebuildFolderFlatNodes();
    emit foldersChanged();
}

void LibraryViewModel::viewNote(const QString &id)
{
    if (!id.isEmpty())
        emit viewRequested(id);
}

void LibraryViewModel::deleteNote(const QString &id)
{
    if (!id.isEmpty())
        emit deleteRequested(id);
}

void LibraryViewModel::startWindowMove()
{
    emit windowMoveRequested();
}

void LibraryViewModel::requestClose()
{
    emit closeRequested();
}

void LibraryViewModel::rebuildFolderTree()
{
    int previousKind = m_selectedKind;
    QString previousPath = m_selectedPath;
    const bool hadTreeItems = m_treeHadItems;

    FolderNode root;
    int unclassifiedCount = 0;
    for (const Note &note : m_notes) {
        const QString location = libraryNormalizeLocation(note.location);
        if (location.isEmpty()) {
            ++unclassifiedCount;
            continue;
        }
        FolderNode *node = &root;
        QString path;
        const QStringList parts = location.split(QLatin1Char('/'));
        for (const QString &part : parts) {
            path = path.isEmpty() ? part : path + QLatin1Char('/') + part;
            FolderNode &child = node->children[part];
            if (child.name.isEmpty()) {
                child.name = part;
                child.path = path;
            }
            node = &child;
        }
        ++node->directCount;
    }

    auto computeTotals = [](auto &self, FolderNode &node) -> int {
        int total = node.directCount;
        for (auto &entry : node.children)
            total += self(self, entry.second);
        node.totalCount = total;
        return total;
    };
    computeTotals(computeTotals, root);

    m_treeRoot = root;
    m_unclassifiedCount = unclassifiedCount;
    m_treeHadItems = true;

    QSet<QString> validPaths;
    collectFolderPaths(m_treeRoot, validPaths);
    QSet<QString> retainedExpanded;
    for (const QString &path : m_expandedPaths) {
        if (validPaths.contains(path))
            retainedExpanded.insert(path);
    }
    m_expandedPaths = retainedExpanded;

    bool selectionExists = false;
    if (previousKind == FilterAll) {
        selectionExists = true;
    } else if (previousKind == FilterUnclassified) {
        selectionExists = m_unclassifiedCount > 0;
    } else if (previousKind == FilterFolder) {
        selectionExists = folderExists(previousPath);
    }
    if (!selectionExists) {
        previousKind = FilterAll;
        previousPath.clear();
    }
    m_selectedKind = previousKind;
    m_selectedPath = previousPath;

    if (!hadTreeItems) {
        for (const auto &entry : m_treeRoot.children)
            m_expandedPaths.insert(entry.second.path);
    }
    if (m_selectedKind == FilterFolder)
        addAncestorPaths(m_selectedPath);

    ++m_treeRevision;
    rebuildFolderFlatNodes();
    applyFolderFilter();
    emit foldersChanged();
    emit notesChanged();
}

void LibraryViewModel::collectFolderPaths(const FolderNode &node, QSet<QString> &paths)
{
    for (const auto &entry : node.children) {
        paths.insert(entry.second.path);
        collectFolderPaths(entry.second, paths);
    }
}

bool LibraryViewModel::folderExists(const QString &path) const
{
    if (path.isEmpty())
        return false;
    const FolderNode *node = &m_treeRoot;
    const QStringList parts = path.split(QLatin1Char('/'));
    for (const QString &part : parts) {
        const auto found = node->children.find(part);
        if (found == node->children.end())
            return false;
        node = &found->second;
    }
    return true;
}

void LibraryViewModel::addAncestorPaths(const QString &path)
{
    if (path.isEmpty())
        return;
    const QStringList parts = path.split(QLatin1Char('/'));
    QString prefix;
    for (int index = 0; index + 1 < parts.size(); ++index) {
        prefix = prefix.isEmpty() ? parts.at(index) : prefix + QLatin1Char('/') + parts.at(index);
        m_expandedPaths.insert(prefix);
    }
}

void LibraryViewModel::rebuildFolderFlatNodes()
{
    QVariantList nodes;

    QVariantMap all;
    all.insert(QStringLiteral("kind"), int(FilterAll));
    all.insert(QStringLiteral("path"), QString());
    all.insert(QStringLiteral("name"), QStringLiteral("全部便签"));
    all.insert(QStringLiteral("label"), QStringLiteral("全部便签 (%1)").arg(m_notes.size()));
    all.insert(QStringLiteral("count"), m_notes.size());
    all.insert(QStringLiteral("depth"), 0);
    all.insert(QStringLiteral("hasChildren"), false);
    all.insert(QStringLiteral("expanded"), false);
    all.insert(QStringLiteral("selected"), m_selectedKind == FilterAll);
    nodes.append(all);

    for (const auto &entry : m_treeRoot.children)
        appendFolderNode(entry.second, 0, nodes);

    if (m_unclassifiedCount > 0) {
        QVariantMap unclassified;
        unclassified.insert(QStringLiteral("kind"), int(FilterUnclassified));
        unclassified.insert(QStringLiteral("path"), QString());
        unclassified.insert(QStringLiteral("name"), QStringLiteral("未分类"));
        unclassified.insert(QStringLiteral("label"),
                            QStringLiteral("未分类 (%1)").arg(m_unclassifiedCount));
        unclassified.insert(QStringLiteral("count"), m_unclassifiedCount);
        unclassified.insert(QStringLiteral("depth"), 0);
        unclassified.insert(QStringLiteral("hasChildren"), false);
        unclassified.insert(QStringLiteral("expanded"), false);
        unclassified.insert(QStringLiteral("selected"), m_selectedKind == FilterUnclassified);
        nodes.append(unclassified);
    }

    m_folderNodes = nodes;
}

void LibraryViewModel::appendFolderNode(const FolderNode &node, int depth,
                                        QVariantList &nodes) const
{
    const bool expanded = m_expandedPaths.contains(node.path);
    QVariantMap entry;
    entry.insert(QStringLiteral("kind"), int(FilterFolder));
    entry.insert(QStringLiteral("path"), node.path);
    entry.insert(QStringLiteral("name"), node.name);
    entry.insert(QStringLiteral("label"),
                 QStringLiteral("%1 (%2)").arg(node.name).arg(node.totalCount));
    entry.insert(QStringLiteral("count"), node.totalCount);
    entry.insert(QStringLiteral("depth"), depth);
    entry.insert(QStringLiteral("hasChildren"), !node.children.empty());
    entry.insert(QStringLiteral("expanded"), expanded);
    entry.insert(QStringLiteral("selected"),
                 m_selectedKind == FilterFolder && m_selectedPath == node.path);
    nodes.append(entry);

    if (!expanded)
        return;
    for (const auto &child : node.children)
        appendFolderNode(child.second, depth + 1, nodes);
}

void LibraryViewModel::applyFolderFilter()
{
    const QString prefix = m_selectedPath.isEmpty()
        ? QString()
        : m_selectedPath + QLatin1Char('/');
    struct VisibleEntry {
        Note note;
        QString title;
    };
    QList<VisibleEntry> visible;
    visible.reserve(m_notes.size());
    for (const Note &note : m_notes) {
        const QString location = libraryNormalizeLocation(note.location);
        bool include = false;
        if (m_selectedKind == FilterAll) {
            include = true;
        } else if (m_selectedKind == FilterUnclassified) {
            include = location.isEmpty();
        } else if (m_selectedKind == FilterFolder) {
            include = location == m_selectedPath
                || (!prefix.isEmpty() && location.startsWith(prefix));
        }
        if (include)
            visible.append({note, libraryDisplayTitle(note)});
    }

    std::sort(visible.begin(), visible.end(),
              [](const VisibleEntry &left, const VisibleEntry &right) {
                  const int compared = QString::localeAwareCompare(left.title, right.title);
                  if (compared != 0)
                      return compared < 0;
                  return left.note.id < right.note.id;
              });

    m_visibleNotes.clear();
    m_visibleNotes.reserve(visible.size());
    m_visibleRows.clear();
    m_visibleRows.reserve(visible.size());
    for (const VisibleEntry &entry : visible) {
        m_visibleNotes.append(entry.note);
        m_visibleRows.append(rowFromNote(entry.note));
    }
    m_visibleCount = visible.size();
    m_rowModel->resetRows(m_visibleRows);
}
