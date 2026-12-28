#pragma once

#include "ai/OpenCodeConfig.h"

#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QStringList>

/**
 * @brief View model backing the QML feature center / preferences window.
 *
 * Mirrors the public behaviour of the old Widgets PreferencesWindow setters
 * without owning any Widgets. All business data arrives through setters and
 * all user actions leave through signals.
 */
class PreferencesViewModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)

    // Navigation.
    Q_PROPERTY(int currentPage READ currentPage NOTIFY currentPageChanged)

    // Shortcuts.
    Q_PROPERTY(QString newShortcut READ newShortcut NOTIFY newShortcutTextChanged)
    Q_PROPERTY(QString showAllShortcut READ showAllShortcut NOTIFY showAllShortcutTextChanged)
    Q_PROPERTY(QString hideAllShortcut READ hideAllShortcut NOTIFY hideAllShortcutTextChanged)
    Q_PROPERTY(QString recallShortcut READ recallShortcut NOTIFY recallShortcutTextChanged)
    Q_PROPERTY(QString featureCenterShortcut READ featureCenterShortcut
               NOTIFY featureCenterShortcutTextChanged)
    Q_PROPERTY(QString aiTranslateShortcut READ aiTranslateShortcut
               NOTIFY aiTranslateShortcutTextChanged)
    Q_PROPERTY(QString aiExplainShortcut READ aiExplainShortcut
               NOTIFY aiExplainShortcutTextChanged)
    Q_PROPERTY(QString shortcutHint READ shortcutHint NOTIFY shortcutHintChanged)

    // General page.
    Q_PROPERTY(QString defaultFontFamily READ defaultFontFamily NOTIFY defaultFontChanged)
    Q_PROPERTY(QString defaultFontLabel READ defaultFontLabel NOTIFY defaultFontChanged)
    Q_PROPERTY(bool resetFontVisible READ resetFontVisible NOTIFY defaultFontChanged)
    Q_PROPERTY(bool fontPickerVisible READ fontPickerVisible NOTIFY fontPickerVisibleChanged)
    Q_PROPERTY(QStringList fontFamilies READ fontFamilies NOTIFY fontFamiliesChanged)
    Q_PROPERTY(bool dockAtEdges READ dockAtEdges NOTIFY dockAtEdgesValueChanged)

    // Data page.
    Q_PROPERTY(QString dataCountsText READ dataCountsText NOTIFY dataCountsChanged)

    // AI page.
    Q_PROPERTY(QVariantList aiProviderItems READ aiProviderItems NOTIFY aiChoicesChanged)
    Q_PROPERTY(QVariantList aiModelItems READ aiModelItems NOTIFY aiChoicesChanged)
    Q_PROPERTY(int aiProviderIndex READ aiProviderIndex NOTIFY aiChoicesChanged)
    Q_PROPERTY(int aiModelIndex READ aiModelIndex NOTIFY aiChoicesChanged)
    Q_PROPERTY(QString aiProviderValue READ aiProviderValue NOTIFY aiChoicesChanged)
    Q_PROPERTY(QString aiModelValue READ aiModelValue NOTIFY aiChoicesChanged)
    Q_PROPERTY(bool aiProviderEnabled READ aiProviderEnabled NOTIFY aiChoicesChanged)
    Q_PROPERTY(bool aiModelEnabled READ aiModelEnabled NOTIFY aiChoicesChanged)
    Q_PROPERTY(QString aiStatusMessage READ aiStatusMessage NOTIFY aiStatusChanged)

    // Top-level dropdown popup state shared with the host for Escape handling.
    Q_PROPERTY(QString openComboId READ openComboId NOTIFY comboPopupChanged)
    Q_PROPERTY(QVariantList comboPopupItems READ comboPopupItems NOTIFY comboPopupChanged)
    Q_PROPERTY(int comboPopupIndex READ comboPopupIndex NOTIFY comboPopupChanged)
    Q_PROPERTY(qreal comboPopupX READ comboPopupX NOTIFY comboPopupChanged)
    Q_PROPERTY(qreal comboPopupY READ comboPopupY NOTIFY comboPopupChanged)
    Q_PROPERTY(qreal comboPopupWidth READ comboPopupWidth NOTIFY comboPopupChanged)

    // Memory.
    Q_PROPERTY(bool memoryEnabled READ memoryEnabled NOTIFY memoryEnabledValueChanged)
    Q_PROPERTY(QString memoryStatusText READ memoryStatusText NOTIFY memoryStatusChanged)

    // Cloud sync.
    Q_PROPERTY(QString cloudServerUrl READ cloudServerUrl NOTIFY cloudServerUrlChanged)
    Q_PROPERTY(QString cloudUsername READ cloudUsername NOTIFY cloudUsernameChanged)
    Q_PROPERTY(QString cloudPassword READ cloudPassword NOTIFY cloudPasswordChanged)
    Q_PROPERTY(bool cloudLoggedIn READ cloudLoggedIn NOTIFY cloudSessionChanged)
    Q_PROPERTY(bool cloudBusy READ cloudBusy NOTIFY cloudBusyChanged)
    Q_PROPERTY(bool cloudCancelEnabled READ cloudCancelEnabled NOTIFY cloudCancelEnabledChanged)
    Q_PROPERTY(bool cloudAutoSync READ cloudAutoSync NOTIFY cloudAutoSyncValueChanged)
    Q_PROPERTY(QString cloudStatusMessage READ cloudStatusMessage NOTIFY cloudStatusMessageChanged)

    // Update page.
    Q_PROPERTY(bool updateAutoCheck READ updateAutoCheck NOTIFY updateAutoCheckValueChanged)
    Q_PROPERTY(QString updateCurrentVersionLabel READ updateCurrentVersionLabel
               NOTIFY updateCurrentVersionChanged)
    Q_PROPERTY(QString updateStatusMessage READ updateStatusMessage NOTIFY updateStatusChanged)
    Q_PROPERTY(QString updateReleaseNotes READ updateReleaseNotes NOTIFY updateReleaseNotesChanged)
    Q_PROPERTY(bool updateReleaseNotesVisible READ updateReleaseNotesVisible
               NOTIFY updateReleaseNotesChanged)
    Q_PROPERTY(bool updateChecking READ updateChecking NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateDownloading READ updateDownloading NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateInstalling READ updateInstalling NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateCheckEnabled READ updateCheckEnabled NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateAutoCheckEnabled READ updateAutoCheckEnabled NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateProgressVisible READ updateProgressVisible NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateDownloadVisible READ updateDownloadVisible NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateDownloadEnabled READ updateDownloadEnabled NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateCancelVisible READ updateCancelVisible NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateCancelEnabled READ updateCancelEnabled NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateInstallVisible READ updateInstallVisible NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateInstallEnabled READ updateInstallEnabled NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateSkipVisible READ updateSkipVisible NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateSkipEnabled READ updateSkipEnabled NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateInstallHintVisible READ updateInstallHintVisible NOTIFY updateStateChanged)
    Q_PROPERTY(QString updateInstallHintText READ updateInstallHintText NOTIFY updateStateChanged)
    Q_PROPERTY(QString updateInstallTooltip READ updateInstallTooltip NOTIFY updateStateChanged)
    Q_PROPERTY(int updateProgressValue READ updateProgressValue NOTIFY updateProgressChanged)
    Q_PROPERTY(QString updateProgressText READ updateProgressText NOTIFY updateProgressChanged)
    Q_PROPERTY(bool updateProgressIndeterminate READ updateProgressIndeterminate
               NOTIFY updateProgressChanged)

public:
    explicit PreferencesViewModel(QObject *parent = nullptr);

    QString appVersion() const { return m_appVersion; }
    int currentPage() const { return m_currentPage; }

    // Public setters mirroring PreferencesWindow.
    void setShortcuts(const QKeySequence &newShortcut,
                      const QKeySequence &showAllShortcut,
                      const QKeySequence &hideAllShortcut);
    void setRecallShortcut(const QKeySequence &shortcut);
    void setFeatureCenterShortcut(const QKeySequence &shortcut);
    void setDataCounts(int active, int library);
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

    // Shortcut property getters.
    QString newShortcut() const { return m_newShortcutText; }
    QString showAllShortcut() const { return m_showAllShortcutText; }
    QString hideAllShortcut() const { return m_hideAllShortcutText; }
    QString recallShortcut() const { return m_recallShortcutText; }
    QString featureCenterShortcut() const { return m_featureCenterShortcutText; }
    QString aiTranslateShortcut() const { return m_aiTranslateShortcutText; }
    QString aiExplainShortcut() const { return m_aiExplainShortcutText; }
    QString shortcutHint() const { return m_shortcutHint; }

    // General page getters.
    QString defaultFontFamily() const { return m_defaultFontFamily; }
    QString defaultFontLabel() const { return m_defaultFontLabel; }
    bool resetFontVisible() const { return m_resetFontVisible; }
    bool fontPickerVisible() const { return m_fontPickerVisible; }
    QStringList fontFamilies() const { return m_fontFamilies; }
    bool dockAtEdges() const { return m_dockAtEdges; }

    // Data page getter.
    QString dataCountsText() const { return m_dataCountsText; }

    // AI getters.
    QVariantList aiProviderItems() const { return m_aiProviderItems; }
    QVariantList aiModelItems() const { return m_aiModelItems; }
    int aiProviderIndex() const { return m_aiProviderIndex; }
    int aiModelIndex() const { return m_aiModelIndex; }
    QString aiProviderValue() const;
    QString aiModelValue() const;
    bool aiProviderEnabled() const { return m_aiProviderEnabled; }
    bool aiModelEnabled() const { return m_aiModelEnabled; }
    QString aiStatusMessage() const { return m_aiStatusMessage; }

    // Combo popup getters.
    QString openComboId() const { return m_openComboId; }
    QVariantList comboPopupItems() const { return m_comboPopupItems; }
    int comboPopupIndex() const { return m_comboPopupIndex; }
    qreal comboPopupX() const { return m_comboPopupX; }
    qreal comboPopupY() const { return m_comboPopupY; }
    qreal comboPopupWidth() const { return m_comboPopupWidth; }

    // Memory getters.
    bool memoryEnabled() const { return m_memoryEnabled; }
    QString memoryStatusText() const { return m_memoryStatusText; }

    // Cloud getters.
    QString cloudServerUrl() const { return m_cloudServerUrl; }
    QString cloudUsername() const { return m_cloudUsername; }
    QString cloudPassword() const { return m_cloudPassword; }
    bool cloudLoggedIn() const { return m_cloudLoggedIn; }
    bool cloudBusy() const { return m_cloudBusy; }
    bool cloudCancelEnabled() const { return m_cloudCancelEnabled; }
    bool cloudAutoSync() const { return m_cloudAutoSync; }
    QString cloudStatusMessage() const { return m_cloudStatusMessage; }

    // Update getters.
    bool updateAutoCheck() const { return m_updateAutoCheck; }
    QString updateCurrentVersionLabel() const { return m_updateCurrentVersionLabel; }
    QString updateStatusMessage() const { return m_updateStatusMessage; }
    QString updateReleaseNotes() const { return m_updateReleaseNotes; }
    bool updateReleaseNotesVisible() const { return !m_updateReleaseNotes.isEmpty(); }
    bool updateChecking() const { return m_updateChecking; }
    bool updateDownloading() const { return m_updateDownloading; }
    bool updateInstalling() const { return m_updateInstalling; }
    bool updateCheckEnabled() const;
    bool updateAutoCheckEnabled() const { return !m_updateInstalling; }
    bool updateProgressVisible() const { return m_updateDownloading; }
    bool updateDownloadVisible() const;
    bool updateDownloadEnabled() const { return updateDownloadVisible(); }
    bool updateCancelVisible() const { return m_updateDownloading; }
    bool updateCancelEnabled() const { return m_updateDownloading; }
    bool updateInstallVisible() const;
    bool updateInstallEnabled() const;
    bool updateSkipVisible() const;
    bool updateSkipEnabled() const { return updateSkipVisible(); }
    bool updateInstallHintVisible() const;
    QString updateInstallHintText() const { return m_updateInstallReason; }
    QString updateInstallTooltip() const {
        return m_updateCanInstall ? QString() : m_updateInstallReason;
    }
    int updateProgressValue() const { return m_updateProgressValue; }
    QString updateProgressText() const { return m_updateProgressText; }
    bool updateProgressIndeterminate() const { return m_updateProgressIndeterminate; }

    // QML invokables: navigation and window actions.
    Q_INVOKABLE void setCurrentPage(int page);
    Q_INVOKABLE void requestClose();
    Q_INVOKABLE void startWindowMove();

    // QML invokables: shortcut editing.
    Q_INVOKABLE void commitShortcut(const QString &which, const QString &sequenceText);
    Q_INVOKABLE void restoreShortcutDefaults();

    // QML invokables: font picker.
    Q_INVOKABLE void openFontPicker();
    Q_INVOKABLE void closeFontPicker();
    Q_INVOKABLE void chooseDefaultFont(const QString &family);
    Q_INVOKABLE void resetDefaultFont();

    // QML invokables: general page toggle.
    Q_INVOKABLE void toggleDockAtEdges();

    // QML invokables: data.
    Q_INVOKABLE void requestOpenDataDir();

    // QML invokables: AI / memory.
    Q_INVOKABLE void selectAiProvider(int index);
    Q_INVOKABLE void selectAiModel(int index);
    Q_INVOKABLE void openComboPopup(const QString &id, qreal x, qreal y, qreal width);
    Q_INVOKABLE void closeComboPopup();
    Q_INVOKABLE void closeComboPopupFor(const QString &id);
    Q_INVOKABLE void chooseComboPopupItem(int index);
    Q_INVOKABLE void toggleMemory();
    Q_INVOKABLE void organizeMemory();

    // QML invokables: cloud inputs and actions.
    Q_INVOKABLE void setCloudServerUrl(const QString &url);
    Q_INVOKABLE void setCloudUsername(const QString &username);
    Q_INVOKABLE void setCloudPassword(const QString &password);
    Q_INVOKABLE void loginCloud();
    Q_INVOKABLE void registerCloud();
    Q_INVOKABLE void logoutCloud();
    Q_INVOKABLE void uploadCloud();
    Q_INVOKABLE void restoreCloud();
    Q_INVOKABLE void cancelCloud();
    Q_INVOKABLE void toggleCloudAutoSync();

    // QML invokables: update actions.
    Q_INVOKABLE void checkUpdate();
    Q_INVOKABLE void downloadUpdate();
    Q_INVOKABLE void cancelUpdateDownload();
    Q_INVOKABLE void installUpdate();
    Q_INVOKABLE void skipUpdateVersion();
    Q_INVOKABLE void toggleUpdateAutoCheck();

    // QML invokables: action page / transfer page.
    Q_INVOKABLE void requestNewNote();
    Q_INVOKABLE void requestShowAll();
    Q_INVOKABLE void requestHideAll();
    Q_INVOKABLE void requestLibrary();
    Q_INVOKABLE void requestRecall();
    Q_INVOKABLE void requestImportMarkdown();
    Q_INVOKABLE void requestImportLibraryFolder();
    Q_INVOKABLE void requestExportMarkdown();
    Q_INVOKABLE void requestQuit();

signals:
    // Property notifications.
    void currentPageChanged();
    void newShortcutTextChanged();
    void showAllShortcutTextChanged();
    void hideAllShortcutTextChanged();
    void recallShortcutTextChanged();
    void featureCenterShortcutTextChanged();
    void aiTranslateShortcutTextChanged();
    void aiExplainShortcutTextChanged();
    void shortcutHintChanged();
    void defaultFontChanged();
    void fontPickerVisibleChanged();
    void fontFamiliesChanged();
    void dockAtEdgesValueChanged();
    void dataCountsChanged();
    void aiChoicesChanged();
    void comboPopupChanged();
    void aiStatusChanged();
    void memoryEnabledValueChanged();
    void memoryStatusChanged();
    void cloudServerUrlChanged();
    void cloudUsernameChanged();
    void cloudPasswordChanged();
    void cloudSessionChanged();
    void cloudBusyChanged();
    void cloudCancelEnabledChanged();
    void cloudAutoSyncValueChanged();
    void cloudStatusMessageChanged();
    void updateAutoCheckValueChanged();
    void updateCurrentVersionChanged();
    void updateStatusChanged();
    void updateReleaseNotesChanged();
    void updateStateChanged();
    void updateProgressChanged();

    // Public operation signals mirrored from PreferencesWindow.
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
    void recallRequested();
    void importMarkdownRequested();
    void importLibraryFolderRequested();
    void exportMarkdownRequested();
    void quitRequested();

    void closeRequested();
    void windowMoveRequested();

private:
    void setNewShortcutText(const QKeySequence &sequence);
    void setShowAllShortcutText(const QKeySequence &sequence);
    void setHideAllShortcutText(const QKeySequence &sequence);
    void setRecallShortcutText(const QKeySequence &sequence);
    void setFeatureCenterShortcutText(const QKeySequence &sequence);
    void setAiTranslateShortcutText(const QKeySequence &sequence);
    void setAiExplainShortcutText(const QKeySequence &sequence);
    void setShortcutHint(const QString &hint);
    void emitAiSelection();
    void populateAiModels(const QString &providerId, const QString &preferredModel);

    int m_currentPage = 0;
    QString m_appVersion;
    QTimer m_shortcutHintTimer;

    QKeySequence m_acceptedNew;
    QKeySequence m_acceptedShowAll;
    QKeySequence m_acceptedHideAll;
    QKeySequence m_acceptedRecall;
    QKeySequence m_acceptedFeatureCenter;
    QKeySequence m_acceptedAiTranslate;
    QKeySequence m_acceptedAiExplain;
    QString m_newShortcutText;
    QString m_showAllShortcutText;
    QString m_hideAllShortcutText;
    QString m_recallShortcutText;
    QString m_featureCenterShortcutText;
    QString m_aiTranslateShortcutText;
    QString m_aiExplainShortcutText;
    QString m_shortcutHint;

    QString m_defaultFontFamily;
    QString m_defaultFontLabel;
    bool m_resetFontVisible = false;
    bool m_fontPickerVisible = false;
    QStringList m_fontFamilies;
    bool m_dockAtEdges = false;

    QString m_dataCountsText;

    QList<OpenCodeProvider> m_aiProviders;
    QVariantList m_aiProviderItems;
    QVariantList m_aiModelItems;
    int m_aiProviderIndex = -1;
    int m_aiModelIndex = -1;
    bool m_aiProviderEnabled = true;
    bool m_aiModelEnabled = true;
    QString m_aiStatusMessage;

    QString m_openComboId;
    QVariantList m_comboPopupItems;
    int m_comboPopupIndex = -1;
    qreal m_comboPopupX = 0;
    qreal m_comboPopupY = 0;
    qreal m_comboPopupWidth = 260;

    bool m_memoryEnabled = true;
    QString m_memoryStatusText;

    QString m_cloudServerUrl;
    QString m_cloudUsername;
    QString m_cloudPassword;
    bool m_cloudLoggedIn = false;
    bool m_cloudBusy = false;
    bool m_cloudCancelEnabled = true;
    bool m_cloudAutoSync = true;
    QString m_cloudStatusMessage;

    bool m_updateAutoCheck = true;
    QString m_updateCurrentVersion;
    QString m_updateCurrentVersionLabel;
    QString m_updateStatusMessage;
    QString m_updateReleaseNotes;
    bool m_updateChecking = false;
    bool m_updateDownloading = false;
    bool m_updateInstalling = false;
    bool m_updateAvailable = false;
    bool m_updateInstallReady = false;
    bool m_updateCanInstall = true;
    QString m_updateInstallReason;
    int m_updateProgressValue = 0;
    QString m_updateProgressText;
    bool m_updateProgressIndeterminate = false;
};
