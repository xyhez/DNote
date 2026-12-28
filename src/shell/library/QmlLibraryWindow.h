#pragma once

#include "model/Note.h"

#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>

class QEvent;
class QQuickView;
class LibraryViewModel;

/**
 * @brief QQuickView host for the QML library window and embeddable panel.
 *
 * In standalone mode it loads LibraryWindow.qml as a frameless 880x620 card
 * centered on the primary screen. In embedded mode it loads LibraryPanel.qml
 * without window chrome so the feature center can reuse the same panel.
 * Public methods and signals mirror the legacy Widgets LibraryWindow.
 */
class QmlLibraryWindow : public QObject
{
    Q_OBJECT

public:
    /**
     * @param parent Parent object.
     * @param embedded When true loads the embeddable LibraryPanel instead of
     *        the standalone library window.
     */
    explicit QmlLibraryWindow(QObject *parent = nullptr, bool embedded = false);
    ~QmlLibraryWindow() override;

    void setNotes(const QList<Note> &notes);
    void updateNote(const Note &note);

    void show();
    void hide();
    void close();

    void setGeometry(const QRect &geometry);
    QRect geometry() const;
    void move(const QPoint &position);
    void resize(int width, int height);
    void centerOnScreen();

    bool isEmbedded() const { return m_embedded; }
    bool isVisible() const;
    QQuickView *view() const { return m_view; }
    LibraryViewModel *model() const { return m_model; }
    QStringList loadErrors() const;
    QStringList warnings() const { return m_warnings; }

signals:
    /**
     * @brief Requests viewing a library note without taking it out of the library.
     */
    void viewRequested(const QString &id);

    /**
     * @brief Requests permanently deleting a library note.
     */
    void deleteRequested(const QString &id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void resetManualMove();

    bool m_embedded = false;
    LibraryViewModel *m_model = nullptr;
    QQuickView *m_view = nullptr;
    QStringList m_warnings;
    bool m_manualMoving = false;
    bool m_pressTracked = false;
    QPoint m_pressGlobal;
    QRect m_moveStartGeometry;
};
