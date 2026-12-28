#pragma once

#include "model/Note.h"
#include "sync/CloudSyncState.h"
#include "sync/CloudTypes.h"
#include "update/UpdateTypes.h"

#include <QColor>
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>

// Narrow UI host contracts consumed by NoteManager. Concrete QML hosts in
// src/shell are adapted by the runtime and injected through NoteUiRuntime.
#include "ai/OpenCodeConfig.h"
#include "memory/MemoryRecall.h"
#include "model/Note.h"

#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>

class AiController;

/**
 * @brief One tab on a dock rail.
 */
struct NoteDockTab
{
    QString id;
    QString title;
    QString preview;
    NoteColor color = NoteColor::Yellow;
    QString customColor;
};

/**
 * @brief Progress status for one transfer row.
 */
enum class NoteTransferStatus {
    Pending,
    Processing,
    Success,
    Failed,
};

/**
 * @brief Narrow window host contract consumed by NoteManager.
 *
 * Concrete QML hosts in src/shell are adapted by QmlAppRuntime; the business
 * controller never sees QtQuick or concrete shell types.
 */
class NoteWindowHost : public QObject
{
    Q_OBJECT
public:
    using AttachmentFileSaver = std::function<QString(const QString &)>;
    using ImageSaver = std::function<QString(const QImage &)>;

    explicit NoteWindowHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteWindowHost() override = default;

    virtual void setDefaultFontFamily(const QString &family) = 0;
    virtual void setSaveState(const QString &state) = 0;
    virtual void setAllowClose(bool allow) = 0;
    virtual Note snapshot() const = 0;
    virtual Note note() const = 0;
    virtual void suspendSaving() = 0;
    virtual void flushSave() = 0;
    virtual void setReminder(const QDateTime &dateTime, bool fired = false) = 0;
    virtual void setEditing(bool editing) = 0;
    virtual void setAttachmentFileSaver(AttachmentFileSaver saver) = 0;
    virtual void setImageSaver(ImageSaver saver) = 0;
    virtual void setAiController(AiController *controller) = 0;
    virtual void setAiShortcuts(const QKeySequence &translateShortcut,
                                const QKeySequence &explainShortcut) = 0;
    virtual void beginExternalDialog() = 0;
    virtual void endExternalDialog() = 0;
    virtual bool insertImagePath(const QString &path) = 0;
    virtual bool replaceImagePath(const QString &path) = 0;

    virtual void show() = 0;
    virtual void hide() = 0;
    virtual void close() = 0;
    virtual void raise() = 0;
    virtual void activateWindow() = 0;
    virtual void setGeometry(const QRect &geometry) = 0;
    virtual QRect geometry() const = 0;
    virtual bool isVisible() const = 0;
    virtual bool isViewVisible() const = 0;
    virtual bool isViewExposed() const = 0;
    virtual QImage grabWindowImage() const = 0;

signals:
    void saveRequested(const Note &note);
    void manualSaveRequested(const QString &noteId);
    void newNoteRequested();
    void hideRequested(const QString &id);
    void storeRequested(const QString &id);
    void collapseRequested(const QString &id);
    void reminderChanged(const QString &id, const QDateTime &dateTime);
    void dragFinished(const QString &id, const QPoint &globalPosition);
    void markdownCopied();
    void imageInsertRequested();
    void imageReplaceRequested();
    void linkActivated(const QString &href);
    void viewFrameSwapped();
    void viewVisibleChanged(bool visible);
};

/**
 * @brief Narrow dock rail contract consumed by NoteManager.
 */
class NoteDockRailHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteDockRailHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteDockRailHost() override = default;

    virtual void setTabs(const QList<NoteDockTab> &tabs) = 0;
    virtual DockEdge edge() const = 0;
    virtual QString screenName() const = 0;
    virtual QRect tabGlobalRect(const QString &id) const = 0;
    virtual void show() = 0;
    virtual void raise() = 0;
    virtual void hideImmediately() = 0;
    virtual void setGeometry(const QRect &rect) = 0;

signals:
    void expandRequested(const QString &noteId);
    void storeRequested(const QString &noteId);
    void deleteRequested(const QString &noteId);
    void moveRequested(DockEdge toEdge, const QString &toScreen);
};

/**
 * @brief Narrow preferences/feature-center host contract consumed by NoteManager.
 */
class NotePreferencesHost : public QObject
{
    Q_OBJECT
public:
    explicit NotePreferencesHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NotePreferencesHost() override = default;

    virtual void setShortcuts(const QKeySequence &newShortcut,
                              const QKeySequence &showAllShortcut,
                              const QKeySequence &hideAllShortcut) = 0;
    virtual void setRecallShortcut(const QKeySequence &shortcut) = 0;
    virtual void setFeatureCenterShortcut(const QKeySequence &shortcut) = 0;
    virtual void setDataCounts(int active, int library) = 0;
    virtual void setLibraryNotes(const QList<Note> &notes) = 0;
    virtual void updateLibraryNote(const Note &note) = 0;
    virtual void showLibraryPage() = 0;
    virtual void setDockAtEdges(bool enabled) = 0;
    virtual void setDefaultFontFamily(const QString &family) = 0;
    virtual void setAiShortcuts(const QKeySequence &translateShortcut,
                                const QKeySequence &explainShortcut) = 0;
    virtual void setAiProviders(const QList<OpenCodeProvider> &providers,
                                const QString &providerId, const QString &modelId,
                                const QString &errorMessage = QString()) = 0;
    virtual void setAiStatusMessage(const QString &message) = 0;
    virtual void setMemoryEnabled(bool enabled) = 0;
    virtual void setMemoryStatus(int extractedNotes, int pendingNotes,
                                 const QString &lastError, bool organizing = false) = 0;
    virtual void setCloudSessionState(const QString &serverUrl, const QString &username,
                                      bool loggedIn,
                                      const QString &statusMessage = QString()) = 0;
    virtual void setCloudStatusMessage(const QString &message) = 0;
    virtual void setCloudBusy(bool busy) = 0;
    virtual void setCloudCancelEnabled(bool enabled) = 0;
    virtual void clearCloudPassword() = 0;
    virtual void setUpdateAutoCheck(bool enabled) = 0;
    virtual void setUpdateCurrentVersion(const QString &version) = 0;
    virtual void setUpdateStatusMessage(const QString &message) = 0;
    virtual void setUpdateReleaseNotes(const QString &notes) = 0;
    virtual void setUpdateAvailable(bool available, bool canInstall,
                                    const QString &installBlockReason = QString()) = 0;
    virtual void setUpdateInstallReady(bool ready) = 0;
    virtual void setUpdateBusy(bool checking, bool downloading, bool installing) = 0;
    virtual void setUpdateDownloadProgress(qint64 received, qint64 total) = 0;

    virtual bool isVisible() const = 0;
    virtual void show() = 0;
    virtual void raise() = 0;
    virtual void activateWindow() = 0;
    virtual void hide() = 0;

signals:
    void shortcutsChanged(const QKeySequence &newShortcut,
                          const QKeySequence &showAllShortcut,
                          const QKeySequence &hideAllShortcut);
    void restoreDefaultsRequested();
    void recallShortcutChanged(const QKeySequence &shortcut);
    void featureCenterShortcutChanged(const QKeySequence &shortcut);
    void openDataDirRequested();
    void dockAtEdgesChanged(bool enabled);
    void defaultFontFamilyChanged(const QString &family);
    void aiShortcutsChanged(const QKeySequence &translateShortcut,
                            const QKeySequence &explainShortcut);
    void aiSelectionChanged(const QString &provider, const QString &model);
    void memoryEnabledChanged(bool enabled);
    void organizeMemoryRequested();
    void cloudLoginRequested(const QString &serverUrl, const QString &username,
                             const QString &password);
    void cloudRegisterRequested(const QString &serverUrl, const QString &username,
                                const QString &password);
    void cloudLogoutRequested();
    void cloudUploadRequested();
    void cloudRestoreRequested();
    void cloudCancelRequested();
    void checkUpdateRequested();
    void downloadUpdateRequested();
    void cancelUpdateDownloadRequested();
    void installUpdateRequested();
    void skipUpdateVersionRequested();
    void updateAutoCheckChanged(bool enabled);
    void newNoteRequested();
    void showAllRequested();
    void hideAllRequested();
    void libraryRequested();
    void libraryViewRequested(const QString &id);
    void libraryDeleteRequested(const QString &id);
    void recallRequested();
    void importMarkdownRequested();
    void importLibraryFolderRequested();
    void exportMarkdownRequested();
    void quitRequested();
    void visibilityChanged(bool visible);
};

/**
 * @brief Narrow memory recall window contract consumed by NoteManager.
 */
class NoteRecallHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteRecallHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteRecallHost() override = default;

    virtual void showWithFocus() = 0;
    virtual void showLoading() = 0;
    virtual void showAnswer(const QString &markdown, const QList<RecallSource> &sources) = 0;
    virtual void showError(const QString &message) = 0;

signals:
    void questionSubmitted(const QString &question);
    void cancelRequested();
    void openNoteRequested(const QString &noteId);
};

/**
 * @brief Narrow undo toast contract consumed by NoteManager.
 */
class NoteToastHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteToastHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteToastHost() override = default;

    virtual void showMessage(const QString &message,
                             const QString &undoText = QStringLiteral("撤销"),
                             const QRect &anchorRect = QRect()) = 0;

signals:
    void undoClicked();
};

/**
 * @brief Narrow new-note location dialog contract consumed by NoteManager.
 */
class NoteNewNoteDialogHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteNewNoteDialogHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteNewNoteDialogHost() override = default;

    virtual QString selectedLocation() const = 0;
    virtual void open() = 0;
    virtual void cancel() = 0;

signals:
    void finished(bool accepted);
};

/**
 * @brief Narrow export selection dialog contract consumed by NoteManager.
 */
class NoteExportDialogHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteExportDialogHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteExportDialogHost() override = default;

    virtual QStringList selectedNoteIds() const = 0;
    virtual void open() = 0;
    virtual void cancel() = 0;
    virtual void raise() = 0;

signals:
    void finished(bool accepted);
};

/**
 * @brief Narrow transfer progress dialog contract consumed by NoteManager.
 */
class NoteTransferProgressHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteTransferProgressHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteTransferProgressHost() override = default;

    virtual void setStatus(int index, NoteTransferStatus status,
                           const QString &detail = QString()) = 0;
    virtual void finish() = 0;
    virtual void open() = 0;
    virtual void raise() = 0;
    virtual void hide() = 0;

signals:
    void viewRequested();
    void closeRequested();
};

/**
 * @brief Narrow magic-lamp overlay contract consumed by NoteManager.
 */
class NoteMagicLampHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteMagicLampHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteMagicLampHost() override = default;

    virtual void setReverse(bool reverse) = 0;
    virtual void start() = 0;
};

/**
 * @brief Message/confirm/input/file-picker dialog contract consumed by NoteManager.
 */
class NoteDialogHost : public QObject
{
    Q_OBJECT
public:
    explicit NoteDialogHost(QObject *parent = nullptr) : QObject(parent) {}
    ~NoteDialogHost() override = default;

    virtual int confirm(const QString &title, const QString &message,
                        std::function<void(bool)> callback = {}) = 0;
    virtual int warning(const QString &title, const QString &message,
                        std::function<void()> callback = {}) = 0;
    virtual int information(const QString &title, const QString &message,
                            std::function<void()> callback = {}) = 0;
    virtual int selectOpenFile(const QString &title, const QString &directory,
                               const QString &filter = QString(),
                               std::function<void(const QString &)> callback = {}) = 0;
    virtual int selectOpenFiles(const QString &title, const QString &directory,
                                const QString &filter = QString(),
                                std::function<void(const QStringList &)> callback = {}) = 0;
    virtual int selectDirectory(const QString &title, const QString &directory,
                                std::function<void(const QString &)> callback = {}) = 0;

    virtual bool active() const = 0;
    virtual int activeRequestId() const = 0;
    virtual QString kind() const = 0;
    virtual QString title() const = 0;
    virtual void cancel() = 0;
};

/**
 * @brief Host factory interface implemented by the QML runtime and injected into NoteManager.
 */
class NoteUiRuntime
{
public:
    virtual ~NoteUiRuntime() = default;

    virtual NoteDialogHost *dialogHost() = 0;
    virtual NoteToastHost *createToastHost(QObject *parent) = 0;
    virtual NoteNewNoteDialogHost *createNewNoteLocationDialogHost(const QList<Note> &notes,
                                                                  QObject *parent) = 0;
    virtual NoteExportDialogHost *createExportSelectionDialogHost(const QList<Note> &notes,
                                                                  QObject *parent) = 0;
    virtual NoteTransferProgressHost *createImportProgressDialogHost(
        const QStringList &fileNames, QObject *parent) = 0;
    virtual NoteTransferProgressHost *createExportProgressDialogHost(
        const QStringList &fileNames, QObject *parent) = 0;
    virtual NoteWindowHost *createNoteWindowHost(const Note &note, QObject *parent) = 0;
    virtual NoteDockRailHost *createDockRailHost(DockEdge edge, const QString &screenName,
                                                 QObject *parent) = 0;
    virtual NoteMagicLampHost *createMagicLampOverlayHost(const QImage &snapshot,
                                                          const QRect &start,
                                                          const QRect &end, DockEdge edge,
                                                          QObject *parent) = 0;
    virtual NotePreferencesHost *createPreferencesWindowHost(QObject *parent) = 0;
    virtual NoteRecallHost *createRecallWindowHost(QObject *parent) = 0;

    virtual DockEdge dockEdgeAt(const QRect &window, const QPoint &globalPosition,
                                const QRect &available, int margin = 16) const = 0;
    virtual QRect dockRailGeometry(const QRect &available, DockEdge edge, int count) const = 0;
    virtual int shadowMargin() const = 0;
    virtual QSize defaultNoteSize() const = 0;
};

class AiController;
class CloudSyncService;
class QImage;
class MemoryExtractor;
class MemoryRecall;
class MemoryStore;
class NoteStore;
class ReminderScheduler;
class Settings;
class UpdateInstaller;
class UpdateService;
class QTimer;

/**
 * @brief Owns note lifetime, windows, note library, preferences and reminders.
 *
 * The manager talks only to the narrow host contracts in NoteUiHost.h; the
 * concrete QML runtime is injected by the application composition root or by
 * the configured default runtime factory.
 */
class NoteManager : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Installs the fallback runtime factory used when no runtime is injected.
     *
     * AppController injects its runtime explicitly; tests install a QML runtime
     * factory once so the four-argument constructor can create one.
     */
    static void setDefaultUiRuntimeFactory(std::function<NoteUiRuntime *(QObject *)> factory);

    /**
     * @brief Creates a manager around existing store and settings objects.
     * @param cloudStatePath Optional cloud.json path used by tests.
     */
    NoteManager(NoteStore *store, Settings *settings, QObject *parent = nullptr,
                const QString &cloudStatePath = QString());

    /**
     * @brief Creates a manager that uses an existing application UI runtime.
     */
    NoteManager(NoteStore *store, Settings *settings, QObject *parent,
                const QString &cloudStatePath, NoteUiRuntime *runtime);

    /**
     * @brief Returns the UI runtime used by the manager.
     */
    NoteUiRuntime *uiRuntime() const { return m_uiRuntime; }

    /**
     * @brief Releases dock rails that outlive the manager.
     */
    ~NoteManager() override;

    /**
     * @brief Loads notes and opens the active note windows.
     */
    void load();

    /**
     * @brief Silently starts organizing pending memories after app startup.
     */
    void startMemoryExtractionOnStartup();

    /**
     * @brief Creates and opens a new note.
     * @param color Initial background color.
     * @param location Normalized library location; empty for unclassified.
     */
    void createNote(NoteColor color = NoteColor::Yellow,
                    const QString &location = QString());

    /**
     * @brief Shows the new-note location dialog and creates a note on accept.
     * @param color Initial background color.
     */
    void showNewNoteDialog(NoteColor color = NoteColor::Yellow);

    /**
     * @brief Shows every desktop note and any open library view window.
     */
    void showAll();

    /**
     * @brief Hides every desktop note and any open library view window.
     */
    void hideAll();

    /**
     * @brief Toggles visibility of desktop notes and open library view windows.
     */
    void toggleNotes();

    /**
     * @brief Opens or raises the note library window.
     */
    void showLibrary();

    /**
     * @brief Opens or raises preferences.
     */
    void showPreferences();

    /**
     * @brief Checks the update server for a newer release.
     * @param manual True for user-initiated checks; errors are shown on the page.
     */
    void checkForUpdates(bool manual = true);

    /**
     * @brief Runs the startup update check when enabled and not throttled.
     */
    void checkForUpdatesOnStartup();

    /**
     * @brief Downloads and verifies the available update package.
     */
    void downloadUpdate();

    /**
     * @brief Installs the verified package and restarts the application.
     */
    void installUpdate();

    /**
     * @brief Opens or raises the memory recall window and focuses its input.
     */
    void showRecall();

    /**
     * @brief Opens the Markdown import dialog and starts a batch import.
     */
    void showImportMarkdownDialog();

    /**
     * @brief Opens the folder chooser and imports Markdown files into the library.
     */
    void showImportLibraryFolderDialog();

    /**
     * @brief Imports every Markdown file under a folder into the note library.
     */
    void importMarkdownFolderToLibrary(const QString &directory);

    /**
     * @brief Opens the note export selector and starts a batch export.
     */
    void showExportMarkdownDialog();

    /**
     * @brief Starts importing explicit Markdown file paths as desktop notes.
     */
    void importMarkdownFiles(const QStringList &filePaths);

    /**
     * @brief Starts exporting selected notes to a directory.
     */
    void exportNotesToDirectory(const QStringList &noteIds, const QString &directory);

    /**
     * @brief Flushes and closes all windows, then quits the application.
     */
    void quit();

    /**
     * @brief Dispatches one CLI/hotkey command.
     */
    void handleCommand(const QString &command);

    /**
     * @brief Stores a note in the library and shows the undo toast; empty notes are deleted.
     */
    void storeNote(const QString &id);

    /**
     * @brief Opens a note window for a library note while keeping it in the library.
     */
    void viewLibraryNote(const QString &id);

    /**
     * @brief Takes a library note back to the desktop and opens its window.
     */
    void restoreNote(const QString &id);

    /**
     * @brief Shows, restores or expands a note by ID and hides the recall window.
     */
    bool openNoteById(const QString &id);

    /**
     * @brief Permanently deletes a note without asking for confirmation.
     * @return true when the note file and attachments were removed.
     */
    bool deleteNotePermanently(const QString &id);

    /**
     * @brief Docks a visible note to a screen edge in memory and closes its window.
     * @param edge Edge to dock to; None is rejected.
     * @param screenName Screen that owns the edge.
     * @return true when the note was docked and its window closed.
     */
    bool dockNote(const QString &id, DockEdge edge, const QString &screenName);

    /**
     * @brief Expands a docked note back into a window.
     */
    void expandDockedNote(const QString &id);

    /**
     * @brief Collapses a note into the nearest edge rail without saving to disk.
     */
    void collapseNote(const QString &id);

    /**
     * @brief Returns whether deleting a note needs a confirmation dialog.
     */
    static bool requiresDeleteConfirmation(const Note &note);

    /**
     * @brief Returns all notes, including library and hidden ones.
     */
    QList<Note> notes() const { return m_notes; }

    /**
     * @brief Returns all notes sorted by location and title.
     */
    QList<Note> libraryNotes() const;

    /**
     * @brief Returns the number of notes not in the library.
     */
    int activeCount() const;

    /**
     * @brief Returns the number of notes in the library.
     */
    int libraryCount() const;

    /**
     * @brief Returns the AI controller shared by note windows.
     */
    AiController *aiController() const { return m_aiController; }

    /**
     * @brief Returns the silent memory extractor used for Ctrl+S and exit.
     */
    MemoryExtractor *memoryExtractor() const { return m_memoryExtractor; }

    /**
     * @brief Returns the memory recall controller used by the recall window.
     */
    MemoryRecall *memoryRecall() const { return m_memoryRecall; }

signals:
    /**
     * @brief Emitted when shortcut preferences change.
     */
    void shortcutsChanged(const QKeySequence &newShortcut,
                          const QKeySequence &showAllShortcut,
                          const QKeySequence &hideAllShortcut);

    /**
     * @brief Emitted when the global recall shortcut changes.
     */
    void recallShortcutChanged(const QKeySequence &shortcut);

    /**
     * @brief Emitted when the global feature center shortcut changes.
     */
    void featureCenterShortcutChanged(const QKeySequence &shortcut);

    /**
     * @brief Emitted when active/library counts change.
     */
    void dataCountsChanged(int active, int library);

    /**
     * @brief Emitted when the preferences window is shown or hidden.
     */
    void preferencesVisibilityChanged(bool visible);

private:
    /**
     * @brief Finds a note by ID or returns nullptr.
     */
    Note *findNote(const QString &id);
    const Note *findNote(const QString &id) const;

    /**
     * @brief Creates or raises the window for a note.
     */
    NoteWindowHost *createWindow(Note &note);

    /**
     * @brief Wires settings, savers, AI and lifecycle signals for a window.
     */
    void wireNoteWindow(NoteWindowHost *window, const QString &noteId);

    /**
     * @brief Copies an attachment into the store and records it on the note.
     */
    QString saveNoteAttachment(const QString &noteId, const QString &path);

    /**
     * @brief Saves a pasted image attachment into the store.
     */
    QString saveNoteImage(const QString &noteId, const QImage &image);

    /**
     * @brief Wires note-window image/link host requests through the dialog host.
     */
    void wireQmlNoteWindow(NoteWindowHost *window, const QString &noteId);

    /**
     * @brief Waits for the expanded note window's first rendered frame, then
     *        starts a reverse MagicLamp overlay toward the dock tab.
     */
    void startExpandMagicLamp(NoteWindowHost *window, const QString &noteId,
                              const QRect &tabGlobalRect, DockEdge edge);

    /**
     * @brief Returns the runtime dialog host, or nullptr when unavailable.
     */
    NoteDialogHost *dialogHost() const;

    void cancelMagicLampCapture(const QString &id);
    void clearMagicLampCaptures();

    /**
     * @brief Refreshes counts and library/preferences UI.
     */
    void updateCounts();

    /**
     * @brief Refreshes the reminder scheduler snapshot.
     */
    void updateReminders();

    /**
     * @brief Saves one note, logs failures and reports the result.
     */
    bool saveNote(Note &note);

    /**
     * @brief Deletes attachments the saved document no longer references.
     *
     * Only called once a window is closed, because an open undo stack can still
     * bring a deleted image back.
     */
    void reconcileAttachments(Note &note);

    /**
     * @brief Rebuilds the edge rails from all docked, visible notes.
     */
    void rebuildDockRails();

    /**
     * @brief Returns the screen a docked note should be shown on.
     */
    QString screenNameFor(const Note &note) const;

    /**
     * @brief Returns a centered, cascading geometry for the next note.
     */
    QRect nextGeometry() const;

    /**
     * @brief Moves every note in one rail to a new edge.
     */
    void moveDockRail(DockEdge fromEdge, const QString &fromScreen,
                      DockEdge toEdge, const QString &toScreen);

    /**
     * @brief Shows a delete confirmation and performs the removal.
     */
    void confirmDelete(const QString &id);

    /**
     * @brief Closes and destroys a note window.
     */
    void closeWindow(const QString &id, bool allowClose = true);

    void onSaveRequested(const Note &note);
    void onManualSaveRequested(const QString &id);
    void onHideRequested(const QString &id);
    void onStoreRequested(const QString &id);
    void onReminderDue(const QString &id);
    void onDragFinished(const QString &id, const QPoint &globalPosition);
    void organizeMemories();
    void updateMemoryStatus();
    void onRecallQuestion(const QString &question);

    void cloudLogin(const QString &serverUrl, const QString &username, const QString &password,
                    bool registerAccount);
    void cloudLogout();
    void cloudUpload(bool overwrite);
    void cloudRestore();
    void performCloudRestore();
    void raiseTransferDialog();
    void warnDeleteFailed();
    void chooseExportDirectory(const QStringList &noteIds);
    void cancelPendingConfirmDialogs();
    void notifyCloudRestoreInProgress();
    void onCloudAuthFinished(const QString &action, bool ok, const CloudAuthSession &session,
                             const CloudError &error);
    void onCloudLogoutFinished(bool ok, const CloudError &error);
    void onCloudUploadFinished(bool ok, const CloudUploadResult &result, const CloudError &error);
    void onCloudRestoreFinished(bool ok, const CloudRestoreResult &result, const CloudError &error);
    void saveCloudSettings();
    void setCloudStatus(const QString &message);
    void updateCloudUi(const QString &message = QString());
    void reloadAfterCloudRestore();

    void onUpdateCheckFinished(UpdateCheckResult result, const UpdateInfo &info,
                               const UpdateError &error);
    void onUpdateDownloadFinished(const QString &filePath, const UpdateError &error);
    void updateUpdateUi();
    void setUpdateStatus(const QString &message);

    enum class TransferDirection {
        Import,
        ImportLibrary,
        Export,
    };
    struct TransferJob
    {
        QString displayName;
        QString sourcePath;
        QString targetPath;
        QString location;
        Note note;
    };
    void beginTransfer(TransferDirection direction, const QList<TransferJob> &jobs);
    void onTransferTimer();
    void runTransferJob(int index);
    void finishTransfer();
    void closeTransferDialog();
    void openTransferResult();
    void cancelTransfer();

    NoteStore *m_store = nullptr;
    Settings *m_settings = nullptr;
    NoteUiRuntime *m_uiRuntime = nullptr;
    bool m_ownsUiRuntime = false;
    NoteExportDialogHost *m_exportSelectionDialog = nullptr;
    NoteNewNoteDialogHost *m_newNoteDialog = nullptr;
    QHash<QString, QTimer *> m_magicLampCaptureTimers;
    QString m_deleteConfirmId;
    int m_deleteConfirmRequestId = 0;
    quint64 m_stateGeneration = 0;
    AiController *m_aiController = nullptr;
    MemoryStore *m_memoryStore = nullptr;
    MemoryExtractor *m_memoryExtractor = nullptr;
    MemoryRecall *m_memoryRecall = nullptr;
    CloudSyncService *m_cloudSync = nullptr;
    CloudSyncState *m_cloudState = nullptr;
    CloudSyncSettings m_cloudSettings;
    QString m_cloudStatusMessage;
    bool m_cloudBusy = false;
    bool m_cloudLastUploadOverwrite = false;
    bool m_cloudRestoreInProgress = false;
    UpdateService *m_updateService = nullptr;
    UpdateInstaller *m_updateInstaller = nullptr;
    UpdateInfo m_availableUpdate;
    QString m_updateStatusMessage;
    QString m_updatePackagePath;
    QString m_updatePackageSha256;
    bool m_updateChecking = false;
    bool m_updateDownloading = false;
    bool m_updateInstalling = false;
    bool m_updateAvailable = false;
    bool m_updateFromAutoCheck = false;
    NoteRecallHost *m_recallWindow = nullptr;
    QList<Note> m_notes;
    QHash<QString, NoteWindowHost *> m_windows;
    QHash<QString, NoteDockRailHost *> m_dockRails;
    NotePreferencesHost *m_preferencesWindow = nullptr;
    NoteToastHost *m_toast = nullptr;
    ReminderScheduler *m_reminderScheduler = nullptr;
    QString m_lastStoredId;
    bool m_creatingNote = false;
    bool m_quitting = false;
    bool m_cloudConfirmPending = false;

    TransferDirection m_transferDirection = TransferDirection::Import;
    QList<TransferJob> m_transferJobs;
    QTimer *m_transferTimer = nullptr;
    NoteTransferProgressHost *m_transferDialog = nullptr;
    QString m_transferOutputDir;
    QStringList m_lastImportIds;
    int m_transferNext = 0;
    int m_transferPendingRow = -1;
    bool m_transferRunning = false;
    bool m_transferCancelled = false;
};
