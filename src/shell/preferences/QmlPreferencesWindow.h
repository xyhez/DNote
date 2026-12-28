#pragma once

#include "ai/OpenCodeConfig.h"
#include "model/Note.h"

#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QString>

class LibraryViewModel;
class PreferencesViewModel;
class QQuickView;

/**
 * @brief QQuickView host for the QML feature center / preferences window.
 *
 * Mirrors the public API and signals of the old Widgets PreferencesWindow so
 * NoteManager can migrate to this host without changing call sites.
 */
class QmlPreferencesWindow : public QObject
{
    Q_OBJECT

public:
    explicit QmlPreferencesWindow(QObject *parent = nullptr);
    ~QmlPreferencesWindow() override;

    void setShortcuts(const QKeySequence &newShortcut,
                      const QKeySequence &showAllShortcut,
                      const QKeySequence &hideAllShortcut);
    void setRecallShortcut(const QKeySequence &shortcut);
    void setFeatureCenterShortcut(const QKeySequence &shortcut);
    void setDataCounts(int active, int library);
    void setLibraryNotes(const QList<Note> &notes);
    void updateLibraryNote(const Note &note);
    void showLibraryPage();
    void setDockAtEdges(bool enabled);
    void setDefaultFontFamily(const QString &family);
    void setAiShortcuts(const QKeySequence &translateShortcut,
                        const QKeySequence &explainShortcut);
    void setAiProviders(const QList<OpenCodeProvider> &providers,
                        const QString &providerId, const QString &modelId,
                        const QString &errorMessage = QString());
    void setAiStatusMessage(const QString &message);
    void setMemoryEnabled(bool enabled);
    void setMemoryStatus(int extractedNotes, int pendingNotes, const QString &lastError,
                         bool organizing = false);
    void setCloudSessionState(const QString &serverUrl, const QString &username,
                              bool loggedIn, const QString &statusMessage = QString());
    void setCloudStatusMessage(const QString &message);
    void setCloudBusy(bool busy);
    void setCloudCancelEnabled(bool enabled);
    void setCloudAutoSync(bool enabled);
    void clearCloudPassword();
    void setUpdateAutoCheck(bool enabled);
    void setUpdateCurrentVersion(const QString &version);
    void setUpdateStatusMessage(const QString &message);
    void setUpdateReleaseNotes(const QString &notes);
    void setUpdateAvailable(bool available, bool canInstall,
                            const QString &installBlockReason = QString());
    void setUpdateInstallReady(bool ready);
    void setUpdateBusy(bool checking, bool downloading, bool installing);
    void setUpdateDownloadProgress(qint64 received, qint64 total);

    bool isVisible() const;
    void show();
    void raise();
    void activateWindow();
    void hide();

    QString windowTitle() const;
    QQuickView *view() const { return m_view; }
    LibraryViewModel *libraryModel() const { return m_libraryModel; }
    QStringList loadErrors() const;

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
    void cloudAutoSyncChanged(bool enabled);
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

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setNotifiedVisible(bool visible);
    void centerWindow();

    PreferencesViewModel *m_model = nullptr;
    LibraryViewModel *m_libraryModel = nullptr;
    QQuickView *m_view = nullptr;
    bool m_notifiedVisible = false;
};
