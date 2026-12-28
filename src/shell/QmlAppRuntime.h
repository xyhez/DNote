#pragma once

#include "controller/NoteManager.h"
#include "model/Note.h"

#include <QImage>
#include <QList>
#include <QObject>
#include <QRect>
#include <QStringList>

class QmlAboutDialog;
class QmlAiResultPopup;
class QmlDialogService;
class QmlDockRail;
class QmlExportSelectionDialog;
class QmlLibraryWindow;
class QmlMagicLampOverlay;
class QmlNewNoteLocationDialog;
class QmlNoteWindowShell;
class QmlPreferencesWindow;
class QmlRecallWindow;
class QmlReminderPopup;
class QmlToast;
class QmlTransferProgressDialog;

/**
 * @brief Application-level QML runtime used by NoteManager and AppController.
 *
 * The runtime owns the single QmlDialogService, validates that the statically
 * linked QML modules and resources are registered, and creates/collects load
 * errors for every QML window host used by NoteManager, NoteWindow and
 * AppController. It never links QtWidgets; native file-dialog providers are
 * injected by the Widgets-linked controller layer.
 */
class QmlAppRuntime : public QObject, public NoteUiRuntime
{
    Q_OBJECT
public:
    explicit QmlAppRuntime(QObject *parent = nullptr);
    ~QmlAppRuntime() override;

    // NoteUiRuntime host factory contract used by NoteManager.
    NoteDialogHost *dialogHost() override;
    NoteToastHost *createToastHost(QObject *parent) override;
    NoteNewNoteDialogHost *createNewNoteLocationDialogHost(const QList<Note> &notes,
                                                           QObject *parent) override;
    NoteExportDialogHost *createExportSelectionDialogHost(const QList<Note> &notes,
                                                          QObject *parent) override;
    NoteTransferProgressHost *createImportProgressDialogHost(const QStringList &fileNames,
                                                             QObject *parent) override;
    NoteTransferProgressHost *createExportProgressDialogHost(const QStringList &fileNames,
                                                             QObject *parent) override;
    NoteWindowHost *createNoteWindowHost(const Note &note, QObject *parent) override;
    NoteDockRailHost *createDockRailHost(DockEdge edge, const QString &screenName,
                                         QObject *parent) override;
    NoteMagicLampHost *createMagicLampOverlayHost(const QImage &snapshot, const QRect &start,
                                                  const QRect &end, DockEdge edge,
                                                  QObject *parent) override;
    NotePreferencesHost *createPreferencesWindowHost(QObject *parent) override;
    NoteRecallHost *createRecallWindowHost(QObject *parent) override;
    DockEdge dockEdgeAt(const QRect &window, const QPoint &globalPosition,
                        const QRect &available, int margin = 16) const override;
    QRect dockRailGeometry(const QRect &available, DockEdge edge, int count) const override;
    int shadowMargin() const override;
    QSize defaultNoteSize() const override;

    /**
     * @brief Validates the statically linked QML module resources.
     *
     * Re-running this method refreshes registeredModules() and moduleErrors()
     * but does not discard loadErrors()/noteWindowErrors() already observed
     * for previously created hosts.
     * @return true when every required module qmldir and entry QML exists.
     */
    bool registerModules();

    /**
     * @brief Returns whether module registration succeeded.
     */
    bool modulesReady() const { return m_moduleErrors.isEmpty(); }

    /**
     * @brief Returns the QML module URIs that are registered and verified.
     */
    QStringList registeredModules() const { return m_registeredModules; }

    /**
     * @brief Returns module registration errors recorded during validation.
     */
    QStringList moduleErrors() const { return m_moduleErrors; }

    /**
     * @brief Returns the unified async dialog service owned by this runtime.
     */
    QmlDialogService *dialogService() const { return m_dialogService; }

    /**
     * @brief Returns all module and host QML load errors observed so far.
     *
     * Repeated registerModules() validation does not clear previously observed
     * host errors.
     */
    QStringList loadErrors() const { return m_loadErrors; }

    /**
     * @brief Returns how many QML hosts (including the dialog service) were created.
     */
    int createdHostCount() const { return m_createdHostCount; }

    /**
     * @brief Returns how many QML NoteWindow shells were created.
     */
    int createdNoteWindowCount() const { return m_createdNoteWindowCount; }

    /**
     * @brief Returns QML load errors recorded for NoteWindow shells.
     */
    QStringList noteWindowErrors() const { return m_noteWindowErrors; }

    QmlPreferencesWindow *createPreferencesWindow(QObject *parent = nullptr);
    QmlRecallWindow *createRecallWindow(QObject *parent = nullptr);
    QmlToast *createToast(QObject *parent = nullptr);
    QmlLibraryWindow *createLibraryWindow(bool embedded = false, QObject *parent = nullptr);
    QmlAboutDialog *aboutDialog();
    void showAbout();

    QmlNewNoteLocationDialog *createNewNoteLocationDialog(const QList<Note> &notes,
                                                         QObject *parent = nullptr);
    QmlExportSelectionDialog *createExportSelectionDialog(const QList<Note> &notes,
                                                          QObject *parent = nullptr);
    QmlTransferProgressDialog *createImportProgressDialog(const QStringList &fileNames,
                                                          QObject *parent = nullptr);
    QmlTransferProgressDialog *createExportProgressDialog(const QStringList &fileNames,
                                                          QObject *parent = nullptr);
    QmlAiResultPopup *createAiResultPopup(QObject *parent = nullptr);
    QmlReminderPopup *createReminderPopup(QObject *parent = nullptr);

    /**
     * @brief Creates a QML NoteWindow shell and installs a real NoteEditorItem.
     *
     * The shell loads the DNote.Ui.Note NoteWindow.qml shell and owns the
     * injected NoteEditorItem editor. Load/warning/installation errors are
     * collected by the runtime and reported through loadErrors().
     */
    QmlNoteWindowShell *createNoteWindow(const Note &note, QObject *parent = nullptr);

    /**
     * @brief Creates a QML DockRail host and tracks its load errors.
     */
    QmlDockRail *createDockRail(DockEdge edge, const QString &screenName,
                                QObject *parent = nullptr);

    /**
     * @brief Creates a QML MagicLamp collapse/expand overlay host.
     */
    QmlMagicLampOverlay *createMagicLampOverlay(const QImage &snapshot, const QRect &start,
                                                const QRect &end, DockEdge edge,
                                                QObject *parent = nullptr);

signals:
    /**
     * @brief Emitted once for every QML host created through the runtime.
     */
    void hostCreated(QObject *host);

    /**
     * @brief Emitted for each QML load error observed on a host.
     */
    void loadErrorRecorded(const QString &error);

private:
    void trackHost(QObject *host, const QStringList &loadErrors);
    void recordLoadErrors(const QStringList &errors);

    QmlDialogService *m_dialogService = nullptr;
    NoteDialogHost *m_dialogHost = nullptr;
    QmlAboutDialog *m_aboutDialog = nullptr;
    int m_createdHostCount = 0;
    int m_createdNoteWindowCount = 0;
    QStringList m_registeredModules;
    QStringList m_noteWindowErrors;
    QStringList m_moduleErrors;
    QStringList m_loadErrors;
};
