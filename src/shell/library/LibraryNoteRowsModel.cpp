#include "LibraryNoteRowsModel.h"

LibraryNoteRowsModel::LibraryNoteRowsModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int LibraryNoteRowsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant LibraryNoteRowsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const QVariantMap &row = m_rows.at(index.row());
    switch (role) {
    case NoteIdRole:
        return row.value(QStringLiteral("id"));
    case TitleRole:
        return row.value(QStringLiteral("title"));
    case ColorRole:
        return row.value(QStringLiteral("color"));
    case LocationRole:
        return row.value(QStringLiteral("location"));
    case TimeRole:
        return row.value(QStringLiteral("time"));
    case MetaRole:
        return row.value(QStringLiteral("meta"));
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> LibraryNoteRowsModel::roleNames() const
{
    return {
        {NoteIdRole, QByteArrayLiteral("noteId")},
        {TitleRole, QByteArrayLiteral("title")},
        {ColorRole, QByteArrayLiteral("color")},
        {LocationRole, QByteArrayLiteral("location")},
        {TimeRole, QByteArrayLiteral("time")},
        {MetaRole, QByteArrayLiteral("meta")},
    };
}

void LibraryNoteRowsModel::resetRows(const QVariantList &rows)
{
    beginResetModel();
    m_rows.clear();
    m_rows.reserve(rows.size());
    for (const QVariant &row : rows)
        m_rows.append(row.toMap());
    endResetModel();
}

void LibraryNoteRowsModel::updateRow(int row, const QVariantMap &rowData)
{
    if (row < 0 || row >= m_rows.size())
        return;
    m_rows[row] = rowData;
    const QModelIndex changed = index(row, 0);
    emit dataChanged(changed, changed);
}


