#include "QmlAppRuntime.h"

#include "QmlAboutDialog.h"
#include "QmlAiResultPopup.h"
#include "QmlDialogService.h"
#include "QmlDockRail.h"
#include "QmlExportSelectionDialog.h"
#include "QmlLibraryWindow.h"
#include "QmlMagicLampOverlay.h"
#include "QmlNewNoteLocationDialog.h"
#include "QmlNoteWindowShell.h"
#include "QmlPreferencesWindow.h"
#include "QmlRecallWindow.h"
#include "QmlReminderPopup.h"
#include "QmlToast.h"
#include "NoteEditorItem.h"
#include "QmlTransferProgressDialog.h"
#include "theme/Theme.h"

#include <QDebug>
#include <QFile>
#include <QPointer>
#include <QQuickItem>
#include <QQuickView>
#include <QWindow>

namespace {

class QmlNoteWindowHostAdapter final : public NoteWindowHost
{
public:
    explicit QmlNoteWindowHostAdapter(QmlNoteWindowShell *shell)
        : m_shell(shell)
    {
        if (!m_shell)
            return;
        m_shell->setParent(this);
        connect(m_shell, &QmlNoteWindowShell::saveRequested, this,
                &NoteWindowHost::saveRequested);
        connect(m_shell, &QmlNoteWindowShell::manualSaveRequested, this,
                &NoteWindowHost::manualSaveRequested);
        connect(m_shell, &QmlNoteWindowShell::newNoteRequested, this,
                &NoteWindowHost::newNoteRequested);
        connect(m_shell, &QmlNoteWindowShell::hideRequested, this,
                &NoteWindowHost::hideRequested);
        connect(m_shell, &QmlNoteWindowShell::storeRequested, this,
                &NoteWindowHost::storeRequested);
        connect(m_shell, &QmlNoteWindowShell::collapseRequested, this,
                &NoteWindowHost::collapseRequested);
        connect(m_shell, &QmlNoteWindowShell::reminderChanged, this,
                &NoteWindowHost::reminderChanged);
        connect(m_shell, &QmlNoteWindowShell::dragFinished, this,
                &NoteWindowHost::dragFinished);
        connect(m_shell, &QmlNoteWindowShell::markdownCopied, this,
                &NoteWindowHost::markdownCopied);
        connect(m_shell, &QmlNoteWindowShell::imageInsertRequested, this,
                &NoteWindowHost::imageInsertRequested);
        connect(m_shell, &QmlNoteWindowShell::imageReplaceRequested, this,
                &NoteWindowHost::imageReplaceRequested);
        connect(m_shell, &QmlNoteWindowShell::linkActivated, this,
                &NoteWindowHost::linkActivated);
        if (QQuickView *view = m_shell->view()) {
            connect(view, &QQuickWindow::frameSwapped, this,
                    [this] { emit viewFrameSwapped(); });
            connect(view, &QWindow::visibleChanged, this,
                    [this](bool visible) { emit viewVisibleChanged(visible); });
        }
    }

    void setDefaultFontFamily(const QString &family) override
    {
        if (m_shell)
            m_shell->setDefaultFontFamily(family);
    }
    void setSaveState(const QString &state) override
    {
        if (m_shell)
            m_shell->setSaveState(state);
    }
    void setAllowClose(bool allow) override
    {
        if (m_shell)
            m_shell->setAllowClose(allow);
    }
    Note snapshot() const override { return m_shell ? m_shell->snapshot() : Note(); }
    Note note() const override { return m_shell ? m_shell->note() : Note(); }
    void suspendSaving() override
    {
        if (m_shell)
            m_shell->suspendSaving();
    }
    void flushSave() override
    {
        if (m_shell)
            m_shell->flushSave();
    }
    void setReminder(const QDateTime &dateTime, bool fired = false) override
    {
        if (m_shell)
            m_shell->setReminder(dateTime, fired);
    }
    void setEditing(bool editing) override
    {
        if (m_shell)
            m_shell->setEditing(editing);
    }
    void setAttachmentFileSaver(AttachmentFileSaver saver) override
    {
        if (m_shell)
            m_shell->setAttachmentFileSaver(std::move(saver));
    }
    void setImageSaver(ImageSaver saver) override
    {
        if (m_shell)
            m_shell->setImageSaver(std::move(saver));
    }
    void setAiController(AiController *controller) override
    {
        if (m_shell)
            m_shell->setAiController(controller);
    }
    void setAiShortcuts(const QKeySequence &translateShortcut,
                        const QKeySequence &explainShortcut) override
    {
        if (m_shell)
            m_shell->setAiShortcuts(translateShortcut, explainShortcut);
    }
    void beginExternalDialog() override
    {
        if (m_shell)
            m_shell->beginExternalDialog();
    }
    void endExternalDialog() override
    {
        if (m_shell)
            m_shell->endExternalDialog();
    }
    bool insertImagePath(const QString &path) override
    {
        return m_shell && m_shell->editor() && m_shell->editor()->insertImagePath(path);
    }
    bool replaceImagePath(const QString &path) override
    {
        return m_shell && m_shell->editor() && m_shell->editor()->replaceImagePath(path);
    }
    void show() override
    {
        if (m_shell)
            m_shell->show();
    }
    void hide() override
    {
        if (m_shell)
            m_shell->hide();
    }
    void close() override
    {
        if (m_shell)
            m_shell->close();
    }
    void raise() override
    {
        if (m_shell)
            m_shell->raise();
    }
    void activateWindow() override
    {
        if (m_shell)
            m_shell->activateWindow();
    }
    void setGeometry(const QRect &geometry) override
    {
        if (m_shell)
            m_shell->setGeometry(geometry);
    }
    QRect geometry() const override { return m_shell ? m_shell->geometry() : QRect(); }
    bool isVisible() const override { return m_shell && m_shell->isVisible(); }
    bool isViewVisible() const override
    {
        return m_shell && m_shell->view() && m_shell->view()->isVisible();
    }
    bool isViewExposed() const override
    {
        return m_shell && m_shell->view() && m_shell->view()->isExposed();
    }
    QImage grabWindowImage() const override
    {
        if (!m_shell || !m_shell->view() || !m_shell->isVisible())
            return QImage();
        return m_shell->view()->grabWindow();
    }

private:
    QPointer<QmlNoteWindowShell> m_shell;
};

class QmlDockRailHostAdapter final : public NoteDockRailHost
{
public:
    explicit QmlDockRailHostAdapter(QmlDockRail *rail)
        : m_rail(rail)
    {
        if (!m_rail)
            return;
        m_rail->setParent(this);
        connect(m_rail, &QmlDockRail::expandRequested, this,
                &NoteDockRailHost::expandRequested);
        connect(m_rail, &QmlDockRail::storeRequested, this,
                &NoteDockRailHost::storeRequested);
        connect(m_rail, &QmlDockRail::deleteRequested, this,
                &NoteDockRailHost::deleteRequested);
        connect(m_rail, &QmlDockRail::moveRequested, this,
                &NoteDockRailHost::moveRequested);
    }

    void setTabs(const QList<NoteDockTab> &tabs) override
    {
        if (!m_rail)
            return;
        QList<QmlDockTab> converted;
        converted.reserve(tabs.size());
        for (const NoteDockTab &tab : tabs) {
            QmlDockTab qmlTab;
            qmlTab.id = tab.id;
            qmlTab.title = tab.title;
            qmlTab.preview = tab.preview;
            const Theme::NotePalette palette =
                Theme::notePalette(tab.color, tab.customColor);
            qmlTab.paper = palette.paper;
            qmlTab.ink = palette.ink;
            converted.append(qmlTab);
        }
        m_rail->setTabs(converted);
    }
    DockEdge edge() const override { return m_rail ? m_rail->edge() : DockEdge::None; }
    QString screenName() const override { return m_rail ? m_rail->screenName() : QString(); }
    QRect tabGlobalRect(const QString &id) const override
    {
        return m_rail ? m_rail->tabGlobalRect(id) : QRect();
    }
    void show() override
    {
        if (m_rail)
            m_rail->show();
    }
    void raise() override
    {
        if (m_rail)
            m_rail->raise();
    }
    void hideImmediately() override
    {
        if (m_rail)
            m_rail->hideImmediately();
    }
    void setGeometry(const QRect &rect) override
    {
        if (m_rail)
            m_rail->setGeometry(rect);
    }

private:
    QPointer<QmlDockRail> m_rail;
};

class QmlPreferencesHostAdapter final : public NotePreferencesHost
{
public:
    explicit QmlPreferencesHostAdapter(QmlPreferencesWindow *window)
        : m_window(window)
    {
        if (!m_window)
            return;
        m_window->setParent(this);
        connect(m_window, &QmlPreferencesWindow::shortcutsChanged, this,
                &NotePreferencesHost::shortcutsChanged);
        connect(m_window, &QmlPreferencesWindow::restoreDefaultsRequested, this,
                &NotePreferencesHost::restoreDefaultsRequested);
        connect(m_window, &QmlPreferencesWindow::recallShortcutChanged, this,
                &NotePreferencesHost::recallShortcutChanged);
        connect(m_window, &QmlPreferencesWindow::featureCenterShortcutChanged, this,
                &NotePreferencesHost::featureCenterShortcutChanged);
        connect(m_window, &QmlPreferencesWindow::openDataDirRequested, this,
                &NotePreferencesHost::openDataDirRequested);
        connect(m_window, &QmlPreferencesWindow::dockAtEdgesChanged, this,
                &NotePreferencesHost::dockAtEdgesChanged);
        connect(m_window, &QmlPreferencesWindow::defaultFontFamilyChanged, this,
                &NotePreferencesHost::defaultFontFamilyChanged);
        connect(m_window, &QmlPreferencesWindow::aiShortcutsChanged, this,
                &NotePreferencesHost::aiShortcutsChanged);
        connect(m_window, &QmlPreferencesWindow::aiSelectionChanged, this,
                &NotePreferencesHost::aiSelectionChanged);
        connect(m_window, &QmlPreferencesWindow::memoryEnabledChanged, this,
                &NotePreferencesHost::memoryEnabledChanged);
        connect(m_window, &QmlPreferencesWindow::organizeMemoryRequested, this,
                &NotePreferencesHost::organizeMemoryRequested);
        connect(m_window, &QmlPreferencesWindow::cloudLoginRequested, this,
                &NotePreferencesHost::cloudLoginRequested);
        connect(m_window, &QmlPreferencesWindow::cloudRegisterRequested, this,
                &NotePreferencesHost::cloudRegisterRequested);
        connect(m_window, &QmlPreferencesWindow::cloudLogoutRequested, this,
                &NotePreferencesHost::cloudLogoutRequested);
        connect(m_window, &QmlPreferencesWindow::cloudUploadRequested, this,
                &NotePreferencesHost::cloudUploadRequested);
        connect(m_window, &QmlPreferencesWindow::cloudRestoreRequested, this,
                &NotePreferencesHost::cloudRestoreRequested);
        connect(m_window, &QmlPreferencesWindow::cloudCancelRequested, this,
                &NotePreferencesHost::cloudCancelRequested);
        connect(m_window, &QmlPreferencesWindow::checkUpdateRequested, this,
                &NotePreferencesHost::checkUpdateRequested);
        connect(m_window, &QmlPreferencesWindow::downloadUpdateRequested, this,
                &NotePreferencesHost::downloadUpdateRequested);
        connect(m_window, &QmlPreferencesWindow::cancelUpdateDownloadRequested, this,
                &NotePreferencesHost::cancelUpdateDownloadRequested);
        connect(m_window, &QmlPreferencesWindow::installUpdateRequested, this,
                &NotePreferencesHost::installUpdateRequested);
        connect(m_window, &QmlPreferencesWindow::skipUpdateVersionRequested, this,
                &NotePreferencesHost::skipUpdateVersionRequested);
        connect(m_window, &QmlPreferencesWindow::updateAutoCheckChanged, this,
                &NotePreferencesHost::updateAutoCheckChanged);
        connect(m_window, &QmlPreferencesWindow::newNoteRequested, this,
                &NotePreferencesHost::newNoteRequested);
        connect(m_window, &QmlPreferencesWindow::showAllRequested, this,
                &NotePreferencesHost::showAllRequested);
        connect(m_window, &QmlPreferencesWindow::hideAllRequested, this,
                &NotePreferencesHost::hideAllRequested);
        connect(m_window, &QmlPreferencesWindow::libraryRequested, this,
                &NotePreferencesHost::libraryRequested);
        connect(m_window, &QmlPreferencesWindow::libraryViewRequested, this,
                &NotePreferencesHost::libraryViewRequested);
        connect(m_window, &QmlPreferencesWindow::libraryDeleteRequested, this,
                &NotePreferencesHost::libraryDeleteRequested);
        connect(m_window, &QmlPreferencesWindow::recallRequested, this,
                &NotePreferencesHost::recallRequested);
        connect(m_window, &QmlPreferencesWindow::importMarkdownRequested, this,
                &NotePreferencesHost::importMarkdownRequested);
        connect(m_window, &QmlPreferencesWindow::importLibraryFolderRequested, this,
                &NotePreferencesHost::importLibraryFolderRequested);
        connect(m_window, &QmlPreferencesWindow::exportMarkdownRequested, this,
                &NotePreferencesHost::exportMarkdownRequested);
        connect(m_window, &QmlPreferencesWindow::quitRequested, this,
                &NotePreferencesHost::quitRequested);
        connect(m_window, &QmlPreferencesWindow::visibilityChanged, this,
                &NotePreferencesHost::visibilityChanged);
    }

    void setShortcuts(const QKeySequence &newShortcut,
                      const QKeySequence &showAllShortcut,
                      const QKeySequence &hideAllShortcut) override
    {
        if (m_window)
            m_window->setShortcuts(newShortcut, showAllShortcut, hideAllShortcut);
    }
    void setRecallShortcut(const QKeySequence &shortcut) override
    {
        if (m_window)
            m_window->setRecallShortcut(shortcut);
    }
    void setFeatureCenterShortcut(const QKeySequence &shortcut) override
    {
        if (m_window)
            m_window->setFeatureCenterShortcut(shortcut);
    }
    void setDataCounts(int active, int library) override
    {
        if (m_window)
            m_window->setDataCounts(active, library);
    }
    void setLibraryNotes(const QList<Note> &notes) override
    {
        if (m_window)
            m_window->setLibraryNotes(notes);
    }
    void updateLibraryNote(const Note &note) override
    {
        if (m_window)
            m_window->updateLibraryNote(note);
    }
    void showLibraryPage() override
    {
        if (m_window)
            m_window->showLibraryPage();
    }
    void setDockAtEdges(bool enabled) override
    {
        if (m_window)
            m_window->setDockAtEdges(enabled);
    }
    void setDefaultFontFamily(const QString &family) override
    {
        if (m_window)
            m_window->setDefaultFontFamily(family);
    }
    void setAiShortcuts(const QKeySequence &translateShortcut,
                        const QKeySequence &explainShortcut) override
    {
        if (m_window)
            m_window->setAiShortcuts(translateShortcut, explainShortcut);
    }
    void setAiProviders(const QList<OpenCodeProvider> &providers,
                        const QString &providerId, const QString &modelId,
                        const QString &errorMessage = QString()) override
    {
        if (m_window)
            m_window->setAiProviders(providers, providerId, modelId, errorMessage);
    }
    void setAiStatusMessage(const QString &message) override
    {
        if (m_window)
            m_window->setAiStatusMessage(message);
    }
    void setMemoryEnabled(bool enabled) override
    {
        if (m_window)
            m_window->setMemoryEnabled(enabled);
    }
    void setMemoryStatus(int extractedNotes, int pendingNotes,
                         const QString &lastError, bool organizing = false) override
    {
        if (m_window)
            m_window->setMemoryStatus(extractedNotes, pendingNotes, lastError, organizing);
    }
    void setCloudSessionState(const QString &serverUrl, const QString &username,
                              bool loggedIn,
                              const QString &statusMessage = QString()) override
    {
        if (m_window)
            m_window->setCloudSessionState(serverUrl, username, loggedIn, statusMessage);
    }
    void setCloudStatusMessage(const QString &message) override
    {
        if (m_window)
            m_window->setCloudStatusMessage(message);
    }
    void setCloudBusy(bool busy) override
    {
        if (m_window)
            m_window->setCloudBusy(busy);
    }
    void setCloudCancelEnabled(bool enabled) override
    {
        if (m_window)
            m_window->setCloudCancelEnabled(enabled);
    }
    void clearCloudPassword() override
    {
        if (m_window)
            m_window->clearCloudPassword();
    }
    void setUpdateAutoCheck(bool enabled) override
    {
        if (m_window)
            m_window->setUpdateAutoCheck(enabled);
    }
    void setUpdateCurrentVersion(const QString &version) override
    {
        if (m_window)
            m_window->setUpdateCurrentVersion(version);
    }
    void setUpdateStatusMessage(const QString &message) override
    {
        if (m_window)
            m_window->setUpdateStatusMessage(message);
    }
    void setUpdateReleaseNotes(const QString &notes) override
    {
        if (m_window)
            m_window->setUpdateReleaseNotes(notes);
    }
    void setUpdateAvailable(bool available, bool canInstall,
                            const QString &installBlockReason = QString()) override
    {
        if (m_window)
            m_window->setUpdateAvailable(available, canInstall, installBlockReason);
    }
    void setUpdateInstallReady(bool ready) override
    {
        if (m_window)
            m_window->setUpdateInstallReady(ready);
    }
    void setUpdateBusy(bool checking, bool downloading, bool installing) override
    {
        if (m_window)
            m_window->setUpdateBusy(checking, downloading, installing);
    }
    void setUpdateDownloadProgress(qint64 received, qint64 total) override
    {
        if (m_window)
            m_window->setUpdateDownloadProgress(received, total);
    }
    bool isVisible() const override { return m_window && m_window->isVisible(); }
    void show() override
    {
        if (m_window)
            m_window->show();
    }
    void raise() override
    {
        if (m_window)
            m_window->raise();
    }
    void activateWindow() override
    {
        if (m_window)
            m_window->activateWindow();
    }
    void hide() override
    {
        if (m_window)
            m_window->hide();
    }

private:
    QPointer<QmlPreferencesWindow> m_window;
};

class QmlRecallHostAdapter final : public NoteRecallHost
{
public:
    explicit QmlRecallHostAdapter(QmlRecallWindow *window)
        : m_window(window)
    {
        if (!m_window)
            return;
        m_window->setParent(this);
        connect(m_window, &QmlRecallWindow::questionSubmitted, this,
                &NoteRecallHost::questionSubmitted);
        connect(m_window, &QmlRecallWindow::cancelRequested, this,
                &NoteRecallHost::cancelRequested);
        connect(m_window, &QmlRecallWindow::openNoteRequested, this,
                &NoteRecallHost::openNoteRequested);
    }

    void showWithFocus() override
    {
        if (m_window)
            m_window->showWithFocus();
    }
    void showLoading() override
    {
        if (m_window)
            m_window->showLoading();
    }
    void showAnswer(const QString &markdown, const QList<RecallSource> &sources) override
    {
        if (m_window)
            m_window->showAnswer(markdown, sources);
    }
    void showError(const QString &message) override
    {
        if (m_window)
            m_window->showError(message);
    }

private:
    QPointer<QmlRecallWindow> m_window;
};

class QmlToastHostAdapter final : public NoteToastHost
{
public:
    explicit QmlToastHostAdapter(QmlToast *toast)
        : m_toast(toast)
    {
        if (!m_toast)
            return;
        m_toast->setParent(this);
        connect(m_toast, &QmlToast::undoClicked, this, &NoteToastHost::undoClicked);
    }

    void showMessage(const QString &message, const QString &undoText = QStringLiteral("撤销"),
                     const QRect &anchorRect = QRect()) override
    {
        if (m_toast)
            m_toast->showMessage(message, undoText, anchorRect);
    }

private:
    QPointer<QmlToast> m_toast;
};

class QmlNewNoteDialogHostAdapter final : public NoteNewNoteDialogHost
{
public:
    explicit QmlNewNoteDialogHostAdapter(QmlNewNoteLocationDialog *dialog)
        : m_dialog(dialog)
    {
        if (!m_dialog)
            return;
        m_dialog->setParent(this);
        connect(m_dialog, &QmlNewNoteLocationDialog::finished, this,
                &NoteNewNoteDialogHost::finished);
    }

    QString selectedLocation() const override
    {
        return m_dialog ? m_dialog->selectedLocation() : QString();
    }
    void open() override
    {
        if (m_dialog)
            m_dialog->open();
    }
    void cancel() override
    {
        if (m_dialog)
            m_dialog->cancel();
    }

private:
    QPointer<QmlNewNoteLocationDialog> m_dialog;
};

class QmlExportDialogHostAdapter final : public NoteExportDialogHost
{
public:
    explicit QmlExportDialogHostAdapter(QmlExportSelectionDialog *dialog)
        : m_dialog(dialog)
    {
        if (!m_dialog)
            return;
        m_dialog->setParent(this);
        connect(m_dialog, &QmlExportSelectionDialog::finished, this,
                &NoteExportDialogHost::finished);
    }

    QStringList selectedNoteIds() const override
    {
        return m_dialog ? m_dialog->selectedNoteIds() : QStringList();
    }
    void open() override
    {
        if (m_dialog)
            m_dialog->open();
    }
    void cancel() override
    {
        if (m_dialog)
            m_dialog->cancel();
    }
    void raise() override
    {
        if (m_dialog && m_dialog->view()) {
            m_dialog->view()->show();
            m_dialog->view()->raise();
            m_dialog->view()->requestActivate();
        } else if (m_dialog) {
            m_dialog->show();
        }
    }

private:
    QPointer<QmlExportSelectionDialog> m_dialog;
};

class QmlTransferProgressHostAdapter final : public NoteTransferProgressHost
{
public:
    explicit QmlTransferProgressHostAdapter(QmlTransferProgressDialog *dialog)
        : m_dialog(dialog)
    {
        if (!m_dialog)
            return;
        m_dialog->setParent(this);
        connect(m_dialog, &QmlTransferProgressDialog::viewRequested, this,
                &NoteTransferProgressHost::viewRequested);
        connect(m_dialog, &QmlTransferProgressDialog::closeRequested, this,
                &NoteTransferProgressHost::closeRequested);
    }

    void setStatus(int index, NoteTransferStatus status,
                   const QString &detail = QString()) override
    {
        if (!m_dialog)
            return;
        QmlTransferProgressDialog::Status qmlStatus =
            QmlTransferProgressDialog::Status::Pending;
        switch (status) {
        case NoteTransferStatus::Pending:
            qmlStatus = QmlTransferProgressDialog::Status::Pending;
            break;
        case NoteTransferStatus::Processing:
            qmlStatus = QmlTransferProgressDialog::Status::Processing;
            break;
        case NoteTransferStatus::Success:
            qmlStatus = QmlTransferProgressDialog::Status::Success;
            break;
        case NoteTransferStatus::Failed:
            qmlStatus = QmlTransferProgressDialog::Status::Failed;
            break;
        }
        m_dialog->setStatus(index, qmlStatus, detail);
    }
    void finish() override
    {
        if (m_dialog)
            m_dialog->finish();
    }
    void open() override
    {
        if (m_dialog)
            m_dialog->open();
    }
    void raise() override
    {
        if (m_dialog && m_dialog->view()) {
            m_dialog->view()->show();
            m_dialog->view()->raise();
            m_dialog->view()->requestActivate();
        } else if (m_dialog) {
            m_dialog->show();
        }
    }
    void hide() override
    {
        if (m_dialog && m_dialog->view())
            m_dialog->view()->hide();
    }

private:
    QPointer<QmlTransferProgressDialog> m_dialog;
};

class QmlMagicLampHostAdapter final : public NoteMagicLampHost
{
public:
    explicit QmlMagicLampHostAdapter(QmlMagicLampOverlay *overlay)
        : m_overlay(overlay)
    {
        if (!m_overlay)
            return;
        m_overlay->setParent(this);
        // Auto-deleting overlays destroy themselves when their animation ends;
        // mirror that lifetime on the adapter that owns them.
        connect(m_overlay, &QObject::destroyed, this, [this] { deleteLater(); });
    }
    ~QmlMagicLampHostAdapter() override
    {
        if (m_overlay) {
            disconnect(m_overlay, nullptr, this, nullptr);
            delete m_overlay.data();
        }
    }

    void setReverse(bool reverse) override
    {
        if (m_overlay)
            m_overlay->setReverse(reverse);
    }
    void start() override
    {
        if (m_overlay)
            m_overlay->start();
    }

private:
    QPointer<QmlMagicLampOverlay> m_overlay;
};

class QmlDialogHostAdapter final : public NoteDialogHost
{
public:
    explicit QmlDialogHostAdapter(QmlDialogService *service)
        : m_service(service)
    {
    }

    int confirm(const QString &title, const QString &message,
                std::function<void(bool)> callback = {}) override
    {
        return m_service ? m_service->confirm(title, message, std::move(callback)) : 0;
    }
    int warning(const QString &title, const QString &message,
                std::function<void()> callback = {}) override
    {
        return m_service ? m_service->warning(title, message, std::move(callback)) : 0;
    }
    int information(const QString &title, const QString &message,
                    std::function<void()> callback = {}) override
    {
        return m_service ? m_service->information(title, message, std::move(callback)) : 0;
    }
    int selectOpenFile(const QString &title, const QString &directory,
                       const QString &filter = QString(),
                       std::function<void(const QString &)> callback = {}) override
    {
        return m_service
            ? m_service->selectOpenFile(title, directory, filter, std::move(callback))
            : 0;
    }
    int selectOpenFiles(const QString &title, const QString &directory,
                        const QString &filter = QString(),
                        std::function<void(const QStringList &)> callback = {}) override
    {
        return m_service
            ? m_service->selectOpenFiles(title, directory, filter, std::move(callback))
            : 0;
    }
    int selectDirectory(const QString &title, const QString &directory,
                        std::function<void(const QString &)> callback = {}) override
    {
        return m_service
            ? m_service->selectDirectory(title, directory, std::move(callback))
            : 0;
    }
    bool active() const override { return m_service && m_service->active(); }
    int activeRequestId() const override
    {
        return m_service ? m_service->activeRequestId() : 0;
    }
    QString kind() const override { return m_service ? m_service->kind() : QString(); }
    QString title() const override { return m_service ? m_service->title() : QString(); }
    void cancel() override
    {
        if (m_service)
            m_service->cancel();
    }

private:
    QPointer<QmlDialogService> m_service;
};

struct QmlResourceEntry
{
    const char *module;
    const char *qmldir;
};

struct QmlResourceFile
{
    const char *path;
};

const QmlResourceEntry kModuleEntries[] = {
    {"DNote.Ui", ":/qt/qml/DNote/Ui/qmldir"},
    {"DNote.Ui.Preferences", ":/qt/qml/DNote/Ui/Preferences/qmldir"},
    {"DNote.Ui.Library", ":/qt/qml/DNote/Ui/Library/qmldir"},
    {"DNote.Ui.Overlays", ":/qt/qml/DNote/Ui/Overlays/qmldir"},
    {"DNote.Ui.Dialogs", ":/qt/qml/DNote/Ui/Dialogs/qmldir"},
    {"DNote.Ui.Note", ":/qt/qml/DNote/Ui/Note/qmldir"},
};

const QmlResourceFile kResourceFiles[] = {
    {":/qt/qml/DNote/Ui/theme/Theme.qml"},
    {":/qt/qml/DNote/Ui/components/GlassCard.qml"},
    {":/qt/qml/DNote/Ui/windows/RecallWindow.qml"},
    {":/qt/qml/DNote/Ui/Preferences/PreferencesWindow.qml"},
    {":/qt/qml/DNote/Ui/Library/LibraryPanel.qml"},
    {":/qt/qml/DNote/Ui/Library/LibraryWindow.qml"},
    {":/qt/qml/DNote/Ui/Overlays/Toast.qml"},
    {":/qt/qml/DNote/Ui/Overlays/ReminderPopup.qml"},
    {":/qt/qml/DNote/Ui/Overlays/AiResultPopup.qml"},
    {":/qt/qml/DNote/Ui/Dialogs/MessageDialog.qml"},
    {":/qt/qml/DNote/Ui/Dialogs/NewNoteLocationDialog.qml"},
    {":/qt/qml/DNote/Ui/Dialogs/ExportSelectionDialog.qml"},
    {":/qt/qml/DNote/Ui/Dialogs/TransferProgressDialog.qml"},
    {":/qt/qml/DNote/Ui/Dialogs/AboutDialog.qml"},
    {":/qt/qml/DNote/Ui/Note/NoteWindow.qml"},
};

} // namespace

QmlAppRuntime::QmlAppRuntime(QObject *parent)
    : QObject(parent)
{
    registerModules();
    m_dialogService = new QmlDialogService(this);
    m_dialogHost = new QmlDialogHostAdapter(m_dialogService);
    m_dialogHost->setParent(this);
    trackHost(m_dialogService, m_dialogService->loadErrors());
}

QmlAppRuntime::~QmlAppRuntime()
{
    m_aboutDialog = nullptr;
}

NoteDialogHost *QmlAppRuntime::dialogHost()
{
    return m_dialogHost;
}

NoteToastHost *QmlAppRuntime::createToastHost(QObject *parent)
{
    auto *adapter = new QmlToastHostAdapter(createToast(nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteNewNoteDialogHost *QmlAppRuntime::createNewNoteLocationDialogHost(const QList<Note> &notes,
                                                                       QObject *parent)
{
    auto *adapter = new QmlNewNoteDialogHostAdapter(
        createNewNoteLocationDialog(notes, nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteExportDialogHost *QmlAppRuntime::createExportSelectionDialogHost(const QList<Note> &notes,
                                                                      QObject *parent)
{
    auto *adapter = new QmlExportDialogHostAdapter(
        createExportSelectionDialog(notes, nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteTransferProgressHost *QmlAppRuntime::createImportProgressDialogHost(const QStringList &fileNames,
                                                                         QObject *parent)
{
    auto *adapter = new QmlTransferProgressHostAdapter(
        createImportProgressDialog(fileNames, nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteTransferProgressHost *QmlAppRuntime::createExportProgressDialogHost(const QStringList &fileNames,
                                                                         QObject *parent)
{
    auto *adapter = new QmlTransferProgressHostAdapter(
        createExportProgressDialog(fileNames, nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteWindowHost *QmlAppRuntime::createNoteWindowHost(const Note &note, QObject *parent)
{
    auto *adapter = new QmlNoteWindowHostAdapter(createNoteWindow(note, nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteDockRailHost *QmlAppRuntime::createDockRailHost(DockEdge edge, const QString &screenName,
                                                     QObject *parent)
{
    auto *adapter = new QmlDockRailHostAdapter(createDockRail(edge, screenName, nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteMagicLampHost *QmlAppRuntime::createMagicLampOverlayHost(const QImage &snapshot,
                                                              const QRect &start,
                                                              const QRect &end, DockEdge edge,
                                                              QObject *parent)
{
    auto *adapter = new QmlMagicLampHostAdapter(
        createMagicLampOverlay(snapshot, start, end, edge, nullptr));
    adapter->setParent(parent);
    return adapter;
}

NotePreferencesHost *QmlAppRuntime::createPreferencesWindowHost(QObject *parent)
{
    auto *adapter = new QmlPreferencesHostAdapter(createPreferencesWindow(nullptr));
    adapter->setParent(parent);
    return adapter;
}

NoteRecallHost *QmlAppRuntime::createRecallWindowHost(QObject *parent)
{
    auto *adapter = new QmlRecallHostAdapter(createRecallWindow(nullptr));
    adapter->setParent(parent);
    return adapter;
}

DockEdge QmlAppRuntime::dockEdgeAt(const QRect &window, const QPoint &globalPosition,
                                   const QRect &available, int margin) const
{
    return QmlDockRail::edgeAt(window, globalPosition, available, margin);
}

QRect QmlAppRuntime::dockRailGeometry(const QRect &available, DockEdge edge, int count) const
{
    return QmlDockRail::railGeometry(available, edge, count);
}

int QmlAppRuntime::shadowMargin() const
{
    return Theme::ShadowMargin;
}

QSize QmlAppRuntime::defaultNoteSize() const
{
    return QSize(Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
}

bool QmlAppRuntime::registerModules()
{
    m_registeredModules.clear();
    m_moduleErrors.clear();

    for (const QmlResourceEntry &entry : kModuleEntries) {
        if (QFile::exists(QLatin1String(entry.qmldir))) {
            m_registeredModules.append(QLatin1String(entry.module));
        } else {
            const QString error = QStringLiteral("QML module %1 is not registered (%2 missing)")
                                      .arg(QLatin1String(entry.module),
                                           QLatin1String(entry.qmldir));
            m_moduleErrors.append(error);
            recordLoadErrors({error});
        }
    }
    for (const QmlResourceFile &entry : kResourceFiles) {
        if (!QFile::exists(QLatin1String(entry.path))) {
            const QString error = QStringLiteral("QML resource %1 is missing")
                                      .arg(QLatin1String(entry.path));
            m_moduleErrors.append(error);
            recordLoadErrors({error});
        }
    }
    return m_moduleErrors.isEmpty();
}

void QmlAppRuntime::recordLoadErrors(const QStringList &errors)
{
    for (const QString &error : errors) {
        if (error.isEmpty() || m_loadErrors.contains(error))
            continue;
        m_loadErrors.append(error);
        qWarning().noquote() << "DNote QML load error:" << error;
        emit loadErrorRecorded(error);
    }
}

void QmlAppRuntime::trackHost(QObject *host, const QStringList &loadErrors)
{
    if (!host)
        return;
    ++m_createdHostCount;
    recordLoadErrors(loadErrors);
    emit hostCreated(host);
}

QmlPreferencesWindow *QmlAppRuntime::createPreferencesWindow(QObject *parent)
{
    auto *host = new QmlPreferencesWindow(parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlRecallWindow *QmlAppRuntime::createRecallWindow(QObject *parent)
{
    auto *host = new QmlRecallWindow(parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlToast *QmlAppRuntime::createToast(QObject *parent)
{
    auto *host = new QmlToast(parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlLibraryWindow *QmlAppRuntime::createLibraryWindow(bool embedded, QObject *parent)
{
    auto *host = new QmlLibraryWindow(parent, embedded);
    trackHost(host, host->loadErrors());
    return host;
}

QmlAboutDialog *QmlAppRuntime::aboutDialog()
{
    if (!m_aboutDialog) {
        m_aboutDialog = new QmlAboutDialog(this);
        trackHost(m_aboutDialog, m_aboutDialog->loadErrors());
    }
    return m_aboutDialog;
}

void QmlAppRuntime::showAbout()
{
    QmlAboutDialog *dialog = aboutDialog();
    if (dialog)
        dialog->open();
}

QmlNewNoteLocationDialog *QmlAppRuntime::createNewNoteLocationDialog(const QList<Note> &notes,
                                                                     QObject *parent)
{
    auto *host = new QmlNewNoteLocationDialog(notes, parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlExportSelectionDialog *QmlAppRuntime::createExportSelectionDialog(const QList<Note> &notes,
                                                                     QObject *parent)
{
    auto *host = new QmlExportSelectionDialog(notes, parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlTransferProgressDialog *QmlAppRuntime::createImportProgressDialog(const QStringList &fileNames,
                                                                     QObject *parent)
{
    auto *host = new QmlTransferProgressDialog(QmlTransferProgressDialog::Kind::Import,
                                               fileNames, parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlTransferProgressDialog *QmlAppRuntime::createExportProgressDialog(const QStringList &fileNames,
                                                                     QObject *parent)
{
    auto *host = new QmlTransferProgressDialog(QmlTransferProgressDialog::Kind::Export,
                                               fileNames, parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlAiResultPopup *QmlAppRuntime::createAiResultPopup(QObject *parent)
{
    auto *host = new QmlAiResultPopup(parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlReminderPopup *QmlAppRuntime::createReminderPopup(QObject *parent)
{
    auto *host = new QmlReminderPopup(parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlNoteWindowShell *QmlAppRuntime::createNoteWindow(const Note &note, QObject *parent)
{
    auto *host = new QmlNoteWindowShell(note, parent);
    ++m_createdNoteWindowCount;

    auto *editor = new NoteEditorItem;
    const bool editorInstalled = host->installEditor(editor);
    if (!editorInstalled)
        delete editor;
    bool editorBound = editorInstalled && host->editor() == editor;
    if (editorBound && host->view()) {
        QObject *root = host->view()->rootObject();
        editorBound = root
            && root->property("editorItem").value<QQuickItem *>() == editor;
    } else if (editorBound) {
        editorBound = false;
    }

    QStringList errors;
    const auto appendErrors = [&errors](const QStringList &items) {
        for (const QString &item : items) {
            if (!item.isEmpty() && !errors.contains(item))
                errors.append(item);
        }
    };
    appendErrors(host->loadErrors());
    appendErrors(host->warnings());
    if (!editorInstalled) {
        errors.append(QStringLiteral("Failed to install NoteEditorItem into QML NoteWindow shell"));
    } else if (!editorBound) {
        errors.append(QStringLiteral("QML NoteWindow shell did not accept NoteEditorItem editorSlot binding"));
    }
    for (const QString &error : errors) {
        if (!m_noteWindowErrors.contains(error))
            m_noteWindowErrors.append(error);
    }
    trackHost(host, errors);
    return host;
}

QmlDockRail *QmlAppRuntime::createDockRail(DockEdge edge, const QString &screenName,
                                           QObject *parent)
{
    auto *host = new QmlDockRail(edge, screenName, parent);
    trackHost(host, host->loadErrors());
    return host;
}

QmlMagicLampOverlay *QmlAppRuntime::createMagicLampOverlay(const QImage &snapshot,
                                                           const QRect &start,
                                                           const QRect &end, DockEdge edge,
                                                           QObject *parent)
{
    auto *host = new QmlMagicLampOverlay(snapshot, start, end, edge, parent);
    trackHost(host, host->loadErrors());
    return host;
}
