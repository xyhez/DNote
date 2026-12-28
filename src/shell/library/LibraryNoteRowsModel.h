#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

/**
 * @brief Lightweight list model for the rows shown in the QML library panel.
 *
 * Only row properties are invalidated when a note is edited in place, so
 * repeated saves do not rebuild the whole QML delegate list.
 */
class LibraryNoteRowsModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Role {
        NoteIdRole = Qt::UserRole + 1,
        TitleRole,
        ColorRole,
        LocationRole,
        TimeRole,
        MetaRole,
    };

    explicit LibraryNoteRowsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void resetRows(const QVariantList &rows);
    void updateRow(int row, const QVariantMap &rowData);

private:
    QList<QVariantMap> m_rows;
};
