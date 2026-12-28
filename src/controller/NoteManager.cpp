#include "NoteManager.h"

#include "DNoteVersion.h"
#include "AiController.h"
#include "MarkdownTransfer.h"
#include "memory/MemoryExtractor.h"
#include "memory/MemoryRecall.h"
#include "memory/MemoryStore.h"
#include "platform/Notification.h"
#include "platform/update/UpdateInstaller.h"
#include "NoteStore.h"
#include "ReminderScheduler.h"
#include "Settings.h"
#include "sync/CloudSyncService.h"
#include "update/UpdatePackageVerifier.h"
#include "update/UpdateService.h"
#include "update/VersionComparator.h"
#include "util/Paths.h"

#include <QCursor>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPointer>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QUrl>

#include <algorithm>
#include <memory>

namespace {

// 自动云同步定时参数：本地修改防抖、启动/登录后延迟检查、后台轮询与忙碌重试。
constexpr int kAutoSyncDebounceMs = 3000;
constexpr int kAutoSyncStartupDelayMs = 1500;
constexpr int kAutoSyncPollMs = 60000;
constexpr int kAutoSyncBusyRetryMs = 2000;

void hideDockRailImmediately(NoteDockRailHost *rail)
{
    if (rail)
        rail->hideImmediately();
}

// Copies editor/window-owned fields into the stored note. Dock, hidden and
// library state stay owned by NoteManager so a stale window snapshot can never
// bring back a previous lifecycle state.
void applyNoteSnapshot(Note &stored, const Note &snapshot)
{
    stored.color = snapshot.color;
    stored.customColor = snapshot.customColor;
    stored.fontFamily = snapshot.fontFamily;
    stored.pinned = snapshot.pinned;
    stored.geometry = snapshot.geometry;
    stored.reminderAt = snapshot.reminderAt;
    stored.reminderFired = snapshot.reminderFired;
    stored.contentHtml = snapshot.contentHtml;
    stored.plainText = snapshot.plainText;
    stored.collapsedTodos = snapshot.collapsedTodos;
    stored.opacity = snapshot.opacity;
    stored.fontPointSize = snapshot.fontPointSize;
    stored.layoutVersion = snapshot.layoutVersion;
    stored.updatedAt = snapshot.updatedAt;
}

// Attachments are cleaned only after a window closes, so an empty document can
// still list an attachment that the user just removed. Ignore that stale list
// when deciding whether storing the note in the library should delete it.
bool hasEmptyStoreContent(const Note &note)
{
    if (!note.plainText.trimmed().isEmpty())
        return false;
    const QString html = note.contentHtml.toLower();
    return !html.contains(QStringLiteral("<img")) && !html.contains(QStringLiteral("<table"))
        && !html.contains(QStringLiteral("<hr"));
}

std::function<NoteUiRuntime *(QObject *)> &defaultUiRuntimeFactory()
{
    static std::function<NoteUiRuntime *(QObject *)> factory;
    return factory;
}

} // namespace

void NoteManager::setDefaultUiRuntimeFactory(std::function<NoteUiRuntime *(QObject *)> factory)
{
    defaultUiRuntimeFactory() = std::move(factory);
}

NoteManager::NoteManager(NoteStore *store, Settings *settings, QObject *parent,
                         const QString &cloudStatePath)
    : NoteManager(store, settings, parent, cloudStatePath, nullptr)
{
}

NoteManager::NoteManager(NoteStore *store, Settings *settings, QObject *parent,
                         const QString &cloudStatePath, NoteUiRuntime *runtime)
    : QObject(parent)
    , m_store(store)
    , m_settings(settings)
    , m_aiController(new AiController(this))
    , m_memoryStore(new MemoryStore(m_store->databasePath()))
    , m_memoryExtractor(new MemoryExtractor(m_memoryStore, this))
    , m_memoryRecall(new MemoryRecall(m_memoryStore, this))
    , m_cloudSync(new CloudSyncService(this))
    , m_cloudState(new CloudSyncState(cloudStatePath))
    , m_updateService(new UpdateService(this))
    , m_updateInstaller(createUpdateInstaller(this))
{
    if (runtime) {
        m_uiRuntime = runtime;
        m_ownsUiRuntime = false;
    } else if (defaultUiRuntimeFactory()) {
        m_uiRuntime = defaultUiRuntimeFactory()(this);
        m_ownsUiRuntime = true;
    }
    QString cloudLoadError;
    if (!m_cloudState->load(&m_cloudSettings, &cloudLoadError))
        qWarning() << "DNote: cloud sync state load failed:" << cloudLoadError;
    m_autoSyncDebounce = new QTimer(this);
    m_autoSyncDebounce->setSingleShot(true);
    connect(m_autoSyncDebounce, &QTimer::timeout, this,
            &NoteManager::requestAutoCloudSync);
    m_autoSyncPoll = new QTimer(this);
    m_autoSyncPoll->setInterval(kAutoSyncPollMs);
    connect(m_autoSyncPoll, &QTimer::timeout, this,
            &NoteManager::requestAutoCloudSync);
    connect(m_cloudSync, &CloudSyncService::authFinished, this,
            &NoteManager::onCloudAuthFinished);
    connect(m_cloudSync, &CloudSyncService::logoutFinished, this,
            &NoteManager::onCloudLogoutFinished);
    connect(m_cloudSync, &CloudSyncService::statusFinished, this,
            &NoteManager::onCloudStatusFinished);
    connect(m_cloudSync, &CloudSyncService::uploadFinished, this,
            &NoteManager::onCloudUploadFinished);
    connect(m_cloudSync, &CloudSyncService::restoreFinished, this,
            &NoteManager::onCloudRestoreFinished);
    connect(m_cloudSync, &CloudSyncService::progressChanged, this,
            [this](const QString &message) { setCloudStatus(message); });
    connect(m_cloudSync, &CloudSyncService::cancelEnabledChanged, this,
            [this](bool enabled) {
                if (m_preferencesWindow)
                    m_preferencesWindow->setCloudCancelEnabled(enabled);
            });
    connect(m_memoryExtractor, &MemoryExtractor::changed, this,
            [this] {
                updateMemoryStatus();
                markLocalCloudDirty();
            });
    connect(m_memoryExtractor, &MemoryExtractor::finished, this,
            [this] { updateMemoryStatus(); });
    connect(m_memoryRecall, &MemoryRecall::finished, this,
            [this](quint64, const QString &answer) {
                if (m_recallWindow && m_memoryRecall)
                    m_recallWindow->showAnswer(answer, m_memoryRecall->sources());
            });
    connect(m_memoryRecall, &MemoryRecall::failed, this,
            [this](quint64, AiError, const QString &message) {
                if (m_recallWindow)
                    m_recallWindow->showError(message);
            });
    connect(m_updateService, &UpdateService::checkFinished, this,
            &NoteManager::onUpdateCheckFinished);
    connect(m_updateService, &UpdateService::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                if (m_preferencesWindow)
                    m_preferencesWindow->setUpdateDownloadProgress(received, total);
            });
    connect(m_updateService, &UpdateService::downloadFinished, this,
            &NoteManager::onUpdateDownloadFinished);
}

NoteManager::~NoteManager()
{
    if (m_aiController)
        m_aiController->cancelAll();
    if (m_memoryExtractor) {
        // Stop and join the extraction worker before releasing its store.
        disconnect(m_memoryExtractor, nullptr, this, nullptr);
        delete m_memoryExtractor;
        m_memoryExtractor = nullptr;
    }
    if (m_memoryRecall) {
        disconnect(m_memoryRecall, nullptr, this, nullptr);
        m_memoryRecall->cancel();
    }
    if (m_autoSyncDebounce)
        m_autoSyncDebounce->stop();
    if (m_autoSyncPoll)
        m_autoSyncPoll->stop();
    if (m_cloudSync) {
        disconnect(m_cloudSync, nullptr, this, nullptr);
        delete m_cloudSync;
        m_cloudSync = nullptr;
    }
    if (m_updateService) {
        disconnect(m_updateService, nullptr, this, nullptr);
        delete m_updateService;
        m_updateService = nullptr;
    }
    if (m_updateInstaller) {
        delete m_updateInstaller;
        m_updateInstaller = nullptr;
    }
    delete m_cloudState;
    m_cloudState = nullptr;
    if (m_preferencesWindow) {
        delete m_preferencesWindow;
        m_preferencesWindow = nullptr;
    }
    delete m_recallWindow;
    m_recallWindow = nullptr;
    delete m_memoryStore;
    m_memoryStore = nullptr;
    if (m_transferTimer)
        m_transferTimer->stop();
    if (m_transferDialog) {
        delete m_transferDialog;
        m_transferDialog = nullptr;
    }
    if (m_newNoteDialog) {
        delete m_newNoteDialog;
        m_newNoteDialog = nullptr;
    }
    if (m_exportSelectionDialog) {
        delete m_exportSelectionDialog;
        m_exportSelectionDialog = nullptr;
    }
    if (m_ownsUiRuntime && m_uiRuntime) {
        delete m_uiRuntime;
        m_uiRuntime = nullptr;
    }
    for (NoteDockRailHost *rail : m_dockRails) {
        hideDockRailImmediately(rail);
        delete rail;
    }
    m_dockRails.clear();
}

NoteDialogHost *NoteManager::dialogHost() const
{
    return m_uiRuntime ? m_uiRuntime->dialogHost() : nullptr;
}

void NoteManager::load()
{
    QString loadError;
    m_notes = m_store->loadAll(&loadError);
    if (!loadError.isEmpty())
        qWarning() << "DNote: some notes could not be loaded:" << loadError;
    if (m_notes.isEmpty()) {
        Note note;
        if (m_settings->firstRun()) {
            note.contentHtml = QStringLiteral(
                "<h1>欢迎使用 DNote 👋</h1>"
                "<p>让重要的事，始终留在眼前。</p>"
                "<h2>常用操作</h2>"
                "<ul>"
                "<li>顶栏：拖动、换色、新建、置顶、提醒、隐藏、入库</li>"
                "<li>托盘菜单：功能中心、关于 DNote；常用操作集中在功能中心</li>"
                "<li>全局快捷键：Alt+1 新建，Alt+2 显示全部，Alt+3 隐藏全部，Ctrl+I 回忆便签，Alt+6 功能中心</li>"
                "</ul>"
                "<h2>编辑</h2>"
                "<ul>"
                "<li>直接输入，内容会自动保存</li>"
                "<li>Ctrl+B / Ctrl+U 加粗、下划线</li>"
                "<li>底部工具栏可切换标题、列表、待办、链接和图片</li>"
                "</ul>"
                "<p>完成后点顶栏 ✓ 入库，4 秒内可以撤销。</p>");
            note.plainText = QStringLiteral(
                "欢迎使用 DNote\n"
                "让重要的事，始终留在眼前。\n"
                "常用操作：顶栏拖动、换色、新建、置顶、提醒、隐藏、入库。\n"
                "托盘菜单：功能中心、关于 DNote；常用操作集中在功能中心。\n"
                "全局快捷键：Alt+1 新建，Alt+2 显示全部，Alt+3 隐藏全部，Ctrl+I 回忆便签，Alt+6 功能中心。\n"
                "编辑：直接输入自动保存；Ctrl+B/U 加粗、下划线；底部工具栏可切换标题、列表、待办、链接和图片。\n"
                "完成后点顶栏 ✓ 入库，4 秒内可以撤销。");
        }
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.color = NoteColor::Yellow;
        note.pinned = true;
        note.createdAt = QDateTime::currentDateTime();
        note.updatedAt = note.createdAt;
        note.geometry = nextGeometry();
        m_notes.append(note);
        saveNote(m_notes.last());
    }
    m_settings->setFirstRun(false);

    m_toast = m_uiRuntime->createToastHost(this);
    connect(m_toast, &NoteToastHost::undoClicked, this, [this] {
        if (!m_lastStoredId.isEmpty()) {
            const QString id = m_lastStoredId;
            m_lastStoredId.clear();
            restoreNote(id);
        }
    });

    m_reminderScheduler = new ReminderScheduler(this);
    connect(m_reminderScheduler, &ReminderScheduler::reminderDue, this, &NoteManager::onReminderDue);

    for (Note &note : m_notes) {
        if (!note.inLibrary && !note.hidden && note.dockEdge == DockEdge::None)
            createWindow(note);
    }
    rebuildDockRails();
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
        if (screen) {
            connect(screen, &QScreen::availableGeometryChanged, this,
                    [this] { rebuildDockRails(); });
        }
        rebuildDockRails();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this,
            [this] { rebuildDockRails(); });
    for (QScreen *screen : QGuiApplication::screens()) {
        connect(screen, &QScreen::availableGeometryChanged, this,
                [this] { rebuildDockRails(); });
    }
    // DSticky shows one note when everything was hidden, so that starting the
    // application never leaves the desktop without a visible entry point.
    const bool hasDockTabs = std::any_of(m_notes.cbegin(), m_notes.cend(), [](const Note &note) {
        return !note.hidden && note.dockEdge != DockEdge::None;
    });
    if (m_windows.isEmpty() && !hasDockTabs) {
        for (Note &note : m_notes) {
            if (note.inLibrary)
                continue;
            note.hidden = false;
            saveNote(note);
            if (note.dockEdge != DockEdge::None)
                rebuildDockRails();
            else
                createWindow(note);
            break;
        }
    }
    updateCounts();
    updateReminders();
    refreshAutoSyncTimers();
    if (m_cloudSettings.autoSync && m_cloudSettings.hasToken())
        scheduleAutoCloudSync(kAutoSyncStartupDelayMs);
}

Note *NoteManager::findNote(const QString &id)
{
    for (Note &note : m_notes) {
        if (note.id == id)
            return &note;
    }
    return nullptr;
}

const Note *NoteManager::findNote(const QString &id) const
{
    for (const Note &note : m_notes) {
        if (note.id == id)
            return &note;
    }
    return nullptr;
}

QList<Note> NoteManager::libraryNotes() const
{
    QList<Note> notes = m_notes;
    std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) {
        const int byLocation = QString::localeAwareCompare(a.location, b.location);
        if (byLocation != 0)
            return byLocation < 0;
        const int byTitle = QString::localeAwareCompare(a.displayTitle(), b.displayTitle());
        if (byTitle != 0)
            return byTitle < 0;
        return a.id < b.id;
    });
    return notes;
}

int NoteManager::activeCount() const
{
    int count = 0;
    for (const Note &note : m_notes) {
        if (!note.inLibrary)
            ++count;
    }
    return count;
}

int NoteManager::libraryCount() const
{
    int count = 0;
    for (const Note &note : m_notes) {
        if (note.inLibrary)
            ++count;
    }
    return count;
}

bool NoteManager::requiresDeleteConfirmation(const Note &note)
{
    if (!note.plainText.trimmed().isEmpty() || !note.attachments.isEmpty())
        return true;
    const QString html = note.contentHtml.toLower();
    return html.contains(QStringLiteral("<img")) || html.contains(QStringLiteral("<table"))
        || html.contains(QStringLiteral("<hr"));
}

QRect NoteManager::nextGeometry() const
{
    QRect available;
    if (QScreen *screen = QGuiApplication::screenAt(QCursor::pos()))
        available = screen->availableGeometry();
    else if (QScreen *screen = QGuiApplication::primaryScreen())
        available = screen->availableGeometry();
    const QSize size = m_uiRuntime ? m_uiRuntime->defaultNoteSize() : QSize(520, 620);
    const int offset = (m_windows.size() % 8) * 24;
    QRect geometry(QPoint(0, 0), size);
    geometry.moveCenter(available.center() + QPoint(offset, offset));
    const int margin = 20;
    const int x = std::clamp(geometry.left(), available.left() + margin,
                             std::max(available.left() + margin,
                                      available.right() - geometry.width() - margin));
    const int y = std::clamp(geometry.top(), available.top() + margin,
                             std::max(available.top() + margin,
                                      available.bottom() - geometry.height() - margin));
    geometry.moveTopLeft(QPoint(x, y));
    return geometry;
}

void NoteManager::createNote(NoteColor color, const QString &location)
{
    if (m_cloudRestoreInProgress)
        return;
    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.color = color;
    note.pinned = true;
    note.location = normalizeNoteLocation(location);
    note.createdAt = QDateTime::currentDateTime();
    note.updatedAt = note.createdAt;
    note.geometry = nextGeometry();
    m_notes.append(note);
    saveNote(m_notes.last());
    NoteWindowHost *window = createWindow(m_notes.last());
    window->show();
    window->raise();
    window->activateWindow();
    window->setEditing(true);
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

void NoteManager::showNewNoteDialog(NoteColor color)
{
    if (m_cloudRestoreInProgress) {
        notifyCloudRestoreInProgress();
        return;
    }
    if (m_creatingNote || m_newNoteDialog)
        return;
    m_creatingNote = true;
    auto *dialog = m_uiRuntime->createNewNoteLocationDialogHost(m_notes, this);
    m_newNoteDialog = dialog;
    QPointer<NoteManager> self(this);
    QPointer<NoteNewNoteDialogHost> dialogGuard(dialog);
    connect(dialog, &NoteNewNoteDialogHost::finished, this,
            [self, dialogGuard, color](bool accepted) {
                if (!dialogGuard)
                    return;
                const QString location = dialogGuard->selectedLocation();
                if (self && self->m_newNoteDialog == dialogGuard.data())
                    self->m_newNoteDialog = nullptr;
                dialogGuard->deleteLater();
                if (!self)
                    return;
                self->m_creatingNote = false;
                if (!accepted)
                    return;
                if (self->m_cloudRestoreInProgress) {
                    self->notifyCloudRestoreInProgress();
                    return;
                }
                self->createNote(color, location);
            });
    dialog->open();
}

QString NoteManager::saveNoteAttachment(const QString &noteId, const QString &path)
{
    if (m_cloudRestoreInProgress)
        return QString();
    QString error;
    const QString saved = m_store->addAttachment(noteId, path, &error);
    if (!saved.isEmpty()) {
        if (Note *stored = findNote(noteId))
            stored->attachments.append(saved);
        markLocalCloudDirty();
    } else {
        qWarning() << "DNote: attachment failed:" << error;
    }
    return saved;
}

QString NoteManager::saveNoteImage(const QString &noteId, const QImage &image)
{
    if (m_cloudRestoreInProgress)
        return QString();
    QString error;
    const QString saved = m_store->addImageAttachment(noteId, image, &error);
    if (!saved.isEmpty()) {
        if (Note *stored = findNote(noteId))
            stored->attachments.append(saved);
        markLocalCloudDirty();
    } else {
        qWarning() << "DNote: image save failed:" << error;
    }
    return saved;
}

void NoteManager::wireNoteWindow(NoteWindowHost *window, const QString &noteId)
{
    window->setDefaultFontFamily(m_settings->defaultFontFamily());
    window->setAiController(m_aiController);
    window->setAiShortcuts(m_settings->aiTranslateShortcut(),
                           m_settings->aiExplainShortcut());
    window->setAttachmentFileSaver([this, noteId](const QString &path) {
        return saveNoteAttachment(noteId, path);
    });
    window->setImageSaver([this, noteId](const QImage &image) {
        return saveNoteImage(noteId, image);
    });
    connect(window, &NoteWindowHost::saveRequested, this, &NoteManager::onSaveRequested);
    connect(window, &NoteWindowHost::manualSaveRequested, this,
            &NoteManager::onManualSaveRequested);
    connect(window, &NoteWindowHost::hideRequested, this, &NoteManager::onHideRequested);
    connect(window, &NoteWindowHost::storeRequested, this, &NoteManager::onStoreRequested);
    connect(window, &NoteWindowHost::collapseRequested, this, &NoteManager::collapseNote);
    connect(window, &NoteWindowHost::dragFinished, this, &NoteManager::onDragFinished);
    connect(window, &NoteWindowHost::markdownCopied, this, [this, window] {
        if (!m_toast)
            return;
        const int shadow = m_uiRuntime ? m_uiRuntime->shadowMargin() : 0;
        const QRect anchor = window->geometry().adjusted(shadow, shadow, -shadow, -shadow);
        m_toast->showMessage(QStringLiteral("已复制markdown格式到粘贴板"), QString(), anchor);
    });
    connect(window, &NoteWindowHost::newNoteRequested, this, [this] { showNewNoteDialog(); });
    connect(window, &NoteWindowHost::reminderChanged, this,
            [this](const QString &id, const QDateTime &dateTime) {
                if (Note *stored = findNote(id)) {
                    stored->reminderAt = dateTime;
                    stored->reminderFired = false;
                    saveNote(*stored);
                    updateReminders();
                }
            });
    wireQmlNoteWindow(window, noteId);
}

void NoteManager::wireQmlNoteWindow(NoteWindowHost *window, const QString &noteId)
{
    // NoteWindowHost owns the editor UI and emits these host-level
    // requests for native file pickers, which are injected through the
    // shared NoteDialogHost owned by the runtime.
    QPointer<NoteManager> managerGuard(this);
    QPointer<NoteWindowHost> windowGuard(window);
    NoteDialogHost *dialogService = dialogHost();
    if (!dialogService)
        return;
    connect(window, &NoteWindowHost::imageInsertRequested, this,
            [managerGuard, windowGuard, dialogService, noteId] {
                if (!managerGuard || !windowGuard)
                    return;
                windowGuard->beginExternalDialog();
                auto dialogEnded = std::make_shared<bool>(false);
                auto finishDialog = [windowGuard, dialogEnded]() {
                    if (*dialogEnded)
                        return;
                    *dialogEnded = true;
                    if (windowGuard)
                        windowGuard->endExternalDialog();
                };
                dialogService->selectOpenFiles(
                    QStringLiteral("插入图片"), QString(),
                    QStringLiteral("图片 (*.png *.jpg *.jpeg *.webp *.gif)"),
                    [managerGuard, windowGuard, noteId, finishDialog](const QStringList &paths) {
                        finishDialog();
                        if (!managerGuard || !windowGuard || paths.isEmpty())
                            return;
                        bool inserted = false;
                        for (const QString &path : paths) {
                            const QString saved =
                                managerGuard->saveNoteAttachment(noteId, path);
                            if (saved.isEmpty())
                                continue;
                            if (windowGuard->insertImagePath(saved))
                                inserted = true;
                        }
                        if (inserted)
                            windowGuard->flushSave();
                    });
                finishDialog();
            });
    connect(window, &NoteWindowHost::imageReplaceRequested, this,
            [managerGuard, windowGuard, dialogService, noteId] {
                if (!managerGuard || !windowGuard)
                    return;
                windowGuard->beginExternalDialog();
                auto dialogEnded = std::make_shared<bool>(false);
                auto finishDialog = [windowGuard, dialogEnded]() {
                    if (*dialogEnded)
                        return;
                    *dialogEnded = true;
                    if (windowGuard)
                        windowGuard->endExternalDialog();
                };
                dialogService->selectOpenFile(
                    QStringLiteral("替换图片"), QString(),
                    QStringLiteral("图片 (*.png *.jpg *.jpeg *.webp *.gif)"),
                    [managerGuard, windowGuard, noteId, finishDialog](const QString &path) {
                        finishDialog();
                        if (!managerGuard || !windowGuard || path.isEmpty())
                            return;
                        const QString saved =
                            managerGuard->saveNoteAttachment(noteId, path);
                        if (!saved.isEmpty() && windowGuard->replaceImagePath(saved))
                            windowGuard->flushSave();
                    });
                finishDialog();
            });
    connect(window, &NoteWindowHost::linkActivated, this,
            [](const QString &href) {
                if (!href.isEmpty())
                    QDesktopServices::openUrl(QUrl(href));
            });
}

NoteWindowHost *NoteManager::createWindow(Note &note)
{
    if (m_cloudRestoreInProgress)
        return nullptr;
    if (NoteWindowHost *existing = m_windows.value(note.id)) {
        existing->show();
        existing->raise();
        return existing;
    }
    NoteWindowHost *window = m_uiRuntime
        ? m_uiRuntime->createNoteWindowHost(note, this)
        : nullptr;
    if (!window)
        return nullptr;
    wireNoteWindow(window, note.id);
    m_windows.insert(note.id, window);
    window->show();
    return window;
}

void NoteManager::onSaveRequested(const Note &note)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *stored = findNote(note.id);
    if (!stored)
        return;
    applyNoteSnapshot(*stored, note);
    QString error;
    const bool saved = m_store->save(*stored, &error);
    if (!saved)
        qWarning() << "DNote: save failed:" << error;
    if (NoteWindowHost *window = m_windows.value(note.id))
        window->setSaveState(saved ? QStringLiteral("已保存") : QStringLiteral("保存失败"));
    if (m_preferencesWindow)
        m_preferencesWindow->updateLibraryNote(*stored);
    updateCounts();
    updateReminders();
}

void NoteManager::onManualSaveRequested(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    NoteWindowHost *window = m_windows.value(id);
    if (!window)
        return;
    window->flushSave();
    if (!m_settings->memoryEnabled() || !m_memoryExtractor)
        return;
    const Note *note = findNote(id);
    if (!note)
        return;
    m_memoryExtractor->extractNotes({*note});
}

void NoteManager::onHideRequested(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    // A library note opened for viewing has no desktop hidden state; its
    // window has already hidden itself and the note stays in the library.
    if (note->inLibrary)
        return;
    note->hidden = true;
    saveNote(*note);
    updateCounts();
}

void NoteManager::onStoreRequested(const QString &id)
{
    storeNote(id);
}

void NoteManager::storeNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    // A library note opened for viewing is already stored: closing the window
    // must not create an undo entry that would take it out of the library.
    if (note->inLibrary) {
        closeWindow(id);
        return;
    }
    if (NoteWindowHost *window = m_windows.value(id))
        window->flushSave();
    // Re-find: the window flush above may have rewritten the stored note.
    note = findNote(id);
    if (!note)
        return;
    // An empty note has no content worth storing: remove it directly instead
    // of letting blank entries accumulate in the library list.
    if (hasEmptyStoreContent(*note)) {
        if (!deleteNotePermanently(id)) {
            warnDeleteFailed();
        }
        return;
    }
    closeWindow(id);
    // Re-find again after closing the window, which may reconcile attachments.
    note = findNote(id);
    if (!note)
        return;
    note->inLibrary = true;
    note->hidden = false;
    note->dockEdge = DockEdge::None;
    note->dockScreen.clear();
    // Storing the note in the library completes its desktop lifecycle, so a
    // pending reminder must not fire later after the note is taken out again.
    note->reminderAt = QDateTime();
    note->reminderFired = false;
    saveNote(*note);
    m_lastStoredId = id;
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
    if (m_toast)
        m_toast->showMessage(QStringLiteral("便签已入库"));
}

void NoteManager::viewLibraryNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    if (note->dockEdge != DockEdge::None) {
        expandDockedNote(id);
        return;
    }
    if (note->hidden) {
        note->hidden = false;
        saveNote(*note);
    }
    NoteWindowHost *window = m_windows.value(id);
    if (!window)
        window = createWindow(*note);
    if (!window)
        return;
    window->show();
    window->raise();
    window->activateWindow();
}

void NoteManager::restoreNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    note->inLibrary = false;
    note->hidden = false;
    note->dockEdge = DockEdge::None;
    note->dockScreen.clear();
    saveNote(*note);
    createWindow(*note)->show();
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

bool NoteManager::openNoteById(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return false;
    Note *note = findNote(id);
    if (!note)
        return false;
    if (note->inLibrary) {
        restoreNote(id);
    } else if (note->dockEdge != DockEdge::None) {
        expandDockedNote(id);
    } else {
        if (note->hidden) {
            note->hidden = false;
            saveNote(*note);
        }
        NoteWindowHost *window = m_windows.value(id);
        if (!window)
            window = createWindow(*note);
        if (window) {
            window->show();
            window->raise();
            window->activateWindow();
        }
        rebuildDockRails();
        updateCounts();
        updateReminders();
    }
    if (NoteWindowHost *window = m_windows.value(id)) {
        window->show();
        window->raise();
        window->activateWindow();
    }
    return m_windows.contains(id);
}

void NoteManager::showRecall()
{
    if (m_cloudRestoreInProgress)
        return;
    if (!m_recallWindow) {
        m_recallWindow = m_uiRuntime->createRecallWindowHost(this);
        connect(m_recallWindow, &NoteRecallHost::questionSubmitted, this,
                &NoteManager::onRecallQuestion);
        connect(m_recallWindow, &NoteRecallHost::cancelRequested, this, [this] {
            if (m_memoryRecall)
                m_memoryRecall->cancel();
        });
        connect(m_recallWindow, &NoteRecallHost::openNoteRequested, this,
                [this](const QString &id) { openNoteById(id); });
    }
    m_recallWindow->showWithFocus();
}

void NoteManager::onRecallQuestion(const QString &question)
{
    if (!m_memoryRecall)
        return;
    if (m_recallWindow)
        m_recallWindow->showLoading();
    m_memoryRecall->ask(question);
}

void NoteManager::collapseNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note || note->dockEdge != DockEdge::None)
        return;
    NoteWindowHost *window = m_windows.value(id);

    const int shadow = m_uiRuntime ? m_uiRuntime->shadowMargin() : 0;
    QRect visual;
    QScreen *screen = nullptr;
    if (window) {
        visual = window->geometry().adjusted(shadow, shadow, -shadow, -shadow);
        screen = QGuiApplication::screenAt(window->geometry().center());
    } else {
        visual = note->geometry.adjusted(shadow, shadow, -shadow, -shadow);
        screen = QGuiApplication::screenAt(note->geometry.center());
    }
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    const QRect available = screen->availableGeometry();
    const DockEdge edge = m_uiRuntime
        ? m_uiRuntime->dockEdgeAt(
            visual, visual.center(), available, std::max(available.width(), available.height()))
        : DockEdge::None;
    if (edge == DockEdge::None)
        return;
    dockNote(id, edge, screen->name());
}

bool NoteManager::deleteNotePermanently(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return false;
    Note *note = findNote(id);
    if (!note)
        return false;
    const Note snapshot = *note;
    QString error;
    if (!m_store->remove(snapshot, &error)) {
        qWarning() << "DNote: delete failed:" << error;
        return false;
    }
    if (m_memoryExtractor)
        m_memoryExtractor->forgetNote(id);
    markLocalCloudDirty();
    closeWindow(id, false);
    for (int i = 0; i < m_notes.size(); ++i) {
        if (m_notes.at(i).id == id) {
            m_notes.removeAt(i);
            break;
        }
    }
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
    return true;
}

void NoteManager::warnDeleteFailed()
{
    if (m_uiRuntime && dialogHost()) {
        dialogHost()->warning(
            QStringLiteral("删除失败"),
            QStringLiteral("便签文件无法删除，请检查磁盘权限或空间。"));
    }
}

void NoteManager::notifyCloudRestoreInProgress()
{
    if (!m_uiRuntime || !dialogHost())
        return;
    NoteDialogHost *service = dialogHost();
    if (service->active() && service->kind() == QStringLiteral("information")
        && service->title() == QStringLiteral("正在从云端恢复")) {
        return;
    }
    service->information(QStringLiteral("正在从云端恢复"),
                         QStringLiteral("云端恢复进行中，请稍后再试。"));
}

void NoteManager::cancelPendingConfirmDialogs()
{
    if (m_newNoteDialog) {
        NoteNewNoteDialogHost *dialog = m_newNoteDialog;
        m_newNoteDialog = nullptr;
        m_creatingNote = false;
        dialog->cancel();
    }
    if (m_exportSelectionDialog) {
        NoteExportDialogHost *dialog = m_exportSelectionDialog;
        m_exportSelectionDialog = nullptr;
        dialog->cancel();
    }
    if (!m_deleteConfirmId.isEmpty()) {
        const QString id = m_deleteConfirmId;
        const int requestId = m_deleteConfirmRequestId;
        NoteDialogHost *service = dialogHost();
        if (service && service->active() && service->activeRequestId() == requestId)
            service->cancel();
        if (m_deleteConfirmId == id) {
            m_deleteConfirmId.clear();
            m_deleteConfirmRequestId = 0;
        }
    }
}

void NoteManager::confirmDelete(const QString &id)
{
    if (m_cloudRestoreInProgress || !m_deleteConfirmId.isEmpty())
        return;
    NoteWindowHost *window = m_windows.value(id);
    Note liveNote;
    if (window) {
        // The debounced save may not have reached disk yet; the delete
        // confirmation must see the text the user just typed.
        window->flushSave();
        liveNote = window->note();
    }
    const Note *stored = findNote(id);
    if (!stored)
        return;
    const Note note = window ? liveNote : *stored;
    if (requiresDeleteConfirmation(note)) {
        NoteDialogHost *service = dialogHost();
        if (!service || service->active())
            return;
        const quint64 generation = m_stateGeneration;
        m_deleteConfirmId = id;
        m_deleteConfirmRequestId = 0;
        QPointer<NoteManager> self(this);
        const int requestId = service->confirm(
            QStringLiteral("删除便签"),
            QStringLiteral("删除后无法恢复，确定删除这张便签吗？"),
            [self, id, generation](bool accepted) {
                if (!self)
                    return;
                if (self->m_deleteConfirmId == id) {
                    self->m_deleteConfirmId.clear();
                    self->m_deleteConfirmRequestId = 0;
                }
                if (!accepted)
                    return;
                if (self->m_cloudRestoreInProgress || self->m_stateGeneration != generation)
                    return;
                if (!self->findNote(id))
                    return;
                if (!self->deleteNotePermanently(id))
                    self->warnDeleteFailed();
            });
        if (m_deleteConfirmId == id)
            m_deleteConfirmRequestId = requestId;
        return;
    }

    if (!deleteNotePermanently(id))
        warnDeleteFailed();
}

void NoteManager::closeWindow(const QString &id, bool allowClose)
{
    NoteWindowHost *window = m_windows.take(id);
    if (!window)
        return;
    window->setAllowClose(allowClose);
    if (allowClose) {
        window->flushSave();
        // The window is gone, so its undo stack can no longer bring a deleted
        // image back: this is the first moment an unreferenced file is safe to
        // remove from disk.
        if (Note *note = findNote(id))
            reconcileAttachments(*note);
    }
    // Hiding an active window deactivates it, which can ask the editor to
    // flush; suspend saves first so closing without allowClose never writes.
    window->suspendSaving();
    window->hide();
    window->deleteLater();
}

void NoteManager::showAll()
{
    if (m_cloudRestoreInProgress)
        return;
    for (Note &note : m_notes) {
        // Docked notes (including library notes collapsed into the capsule)
        // use the same persisted hidden flag as active desktop notes.
        const bool usesHiddenState = !note.inLibrary || note.dockEdge != DockEdge::None;
        if (usesHiddenState) {
            const bool wasHidden = note.hidden;
            note.hidden = false;
            if (wasHidden)
                saveNote(note);
        }
        if (note.dockEdge != DockEdge::None)
            continue; // docked notes reappear through their rail tab
        if (note.inLibrary) {
            if (NoteWindowHost *window = m_windows.value(note.id))
                window->show();
            continue;
        }
        createWindow(note)->show();
    }
    rebuildDockRails();
    updateCounts();
}

void NoteManager::hideAll()
{
    if (m_cloudRestoreInProgress)
        return;
    for (Note &note : m_notes) {
        if (!note.inLibrary || note.dockEdge != DockEdge::None) {
            if (!note.hidden) {
                note.hidden = true;
                saveNote(note);
            }
        }
        if (NoteWindowHost *window = m_windows.value(note.id))
            window->hide();
    }
    rebuildDockRails();
    updateCounts();
}

void NoteManager::toggleNotes()
{
    if (m_cloudRestoreInProgress)
        return;
    bool anyVisible = false;
    for (NoteWindowHost *window : m_windows) {
        if (window->isVisible()) {
            anyVisible = true;
            break;
        }
    }
    if (!anyVisible) {
        anyVisible = std::any_of(m_notes.cbegin(), m_notes.cend(), [](const Note &note) {
            return !note.hidden && note.dockEdge != DockEdge::None;
        });
    }
    if (anyVisible)
        hideAll();
    else
        showAll();
}

void NoteManager::showLibrary()
{
    if (m_cloudRestoreInProgress)
        return;
    showPreferences();
    if (!m_preferencesWindow)
        return;
    m_preferencesWindow->setLibraryNotes(libraryNotes());
    m_preferencesWindow->showLibraryPage();
    m_preferencesWindow->raise();
    m_preferencesWindow->activateWindow();
}

void NoteManager::showPreferences()
{
    if (!m_preferencesWindow) {
        m_preferencesWindow = m_uiRuntime->createPreferencesWindowHost(this);
        m_preferencesWindow->setShortcuts(m_settings->newShortcut(),
                                          m_settings->showAllShortcut(),
                                          m_settings->hideAllShortcut());
        connect(m_preferencesWindow, &NotePreferencesHost::shortcutsChanged, this,
                [this](const QKeySequence &newShortcut, const QKeySequence &showAll, const QKeySequence &hideAll) {
                    m_settings->setNewShortcut(newShortcut);
                    m_settings->setShowAllShortcut(showAll);
                    m_settings->setHideAllShortcut(hideAll);
                    emit shortcutsChanged(newShortcut, showAll, hideAll);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::restoreDefaultsRequested, this, [this] {
            m_settings->restoreShortcutDefaults();
            const QKeySequence newShortcut(QStringLiteral("Alt+1"));
            const QKeySequence showAll(QStringLiteral("Alt+2"));
            const QKeySequence hideAll(QStringLiteral("Alt+3"));
            const QKeySequence recall(QStringLiteral("Ctrl+I"));
            const QKeySequence featureCenter(QStringLiteral("Alt+6"));
            const QKeySequence aiTranslate(QStringLiteral("Alt+4"));
            const QKeySequence aiExplain(QStringLiteral("Alt+5"));
            m_preferencesWindow->setAiShortcuts(aiTranslate, aiExplain);
            m_preferencesWindow->setRecallShortcut(recall);
            m_preferencesWindow->setFeatureCenterShortcut(featureCenter);
            for (NoteWindowHost *window : m_windows)
                window->setAiShortcuts(aiTranslate, aiExplain);
            emit shortcutsChanged(newShortcut, showAll, hideAll);
            emit recallShortcutChanged(recall);
            emit featureCenterShortcutChanged(featureCenter);
        });
        connect(m_preferencesWindow, &NotePreferencesHost::recallShortcutChanged, this,
                [this](const QKeySequence &shortcut) {
                    m_settings->setRecallShortcut(shortcut);
                    emit recallShortcutChanged(shortcut);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::featureCenterShortcutChanged, this,
                [this](const QKeySequence &shortcut) {
                    m_settings->setFeatureCenterShortcut(shortcut);
                    emit featureCenterShortcutChanged(shortcut);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::aiSelectionChanged, this,
                [this](const QString &provider, const QString &model) {
                    QString error;
                    if (!m_aiController->saveSelection(provider, model, &error)) {
                        qWarning() << "DNote: AI selection save failed:" << error;
                        m_preferencesWindow->setAiStatusMessage(error);
                        return;
                    }
                    m_preferencesWindow->setAiStatusMessage(
                        QStringLiteral("只读读取 OpenCode 配置；切换后立即保存所选 "
                                       "provider/model，Key 不由 DNote 保存。"));
                });
        connect(m_preferencesWindow, &NotePreferencesHost::aiShortcutsChanged, this,
                [this](const QKeySequence &translate, const QKeySequence &explain) {
                    m_settings->setAiTranslateShortcut(translate);
                    m_settings->setAiExplainShortcut(explain);
                    for (NoteWindowHost *window : m_windows)
                        window->setAiShortcuts(translate, explain);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::openDataDirRequested, this, [] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(Paths::dataRoot()));
        });
        connect(m_preferencesWindow, &NotePreferencesHost::dockAtEdgesChanged, this, [this](bool enabled) {
            m_settings->setDockAtEdges(enabled);
        });
        connect(m_preferencesWindow, &NotePreferencesHost::defaultFontFamilyChanged, this,
                [this](const QString &family) {
                    m_settings->setDefaultFontFamily(family);
                    for (NoteWindowHost *window : m_windows)
                        window->setDefaultFontFamily(family);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::visibilityChanged, this,
                &NoteManager::preferencesVisibilityChanged);
        connect(m_preferencesWindow, &NotePreferencesHost::memoryEnabledChanged, this,
                [this](bool enabled) {
                    m_settings->setMemoryEnabled(enabled);
                    if (!enabled && m_memoryExtractor)
                        m_memoryExtractor->cancelAll();
                    updateMemoryStatus();
                });
        connect(m_preferencesWindow, &NotePreferencesHost::organizeMemoryRequested, this,
                &NoteManager::organizeMemories);
        connect(m_preferencesWindow, &NotePreferencesHost::cloudLoginRequested, this,
                [this](const QString &serverUrl, const QString &username,
                       const QString &password) {
                    cloudLogin(serverUrl, username, password, false);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::cloudRegisterRequested, this,
                [this](const QString &serverUrl, const QString &username,
                       const QString &password) {
                    cloudLogin(serverUrl, username, password, true);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::cloudLogoutRequested, this,
                &NoteManager::cloudLogout);
        connect(m_preferencesWindow, &NotePreferencesHost::cloudUploadRequested, this,
                [this] { cloudUpload(false); });
        connect(m_preferencesWindow, &NotePreferencesHost::cloudRestoreRequested, this,
                &NoteManager::cloudRestore);
        connect(m_preferencesWindow, &NotePreferencesHost::cloudCancelRequested, this, [this] {
            if (m_cloudSync)
                m_cloudSync->cancel();
            setCloudStatus(QStringLiteral("正在取消云端操作…"));
        });
        connect(m_preferencesWindow, &NotePreferencesHost::cloudAutoSyncChanged, this,
                &NoteManager::setCloudAutoSync);
        connect(m_preferencesWindow, &NotePreferencesHost::newNoteRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showNewNoteDialog();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::showAllRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showAll();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::hideAllRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            hideAll();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::libraryRequested, this, [this] {
            if (!m_preferencesWindow)
                return;
            m_preferencesWindow->setLibraryNotes(libraryNotes());
            m_preferencesWindow->showLibraryPage();
            m_preferencesWindow->raise();
            m_preferencesWindow->activateWindow();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::libraryViewRequested, this,
                [this](const QString &id) { viewLibraryNote(id); });
        connect(m_preferencesWindow, &NotePreferencesHost::libraryDeleteRequested, this,
                [this](const QString &id) {
                    confirmDelete(id);
                });
        connect(m_preferencesWindow, &NotePreferencesHost::recallRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showRecall();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::importMarkdownRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showImportMarkdownDialog();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::importLibraryFolderRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showImportLibraryFolderDialog();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::exportMarkdownRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            showExportMarkdownDialog();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::quitRequested, this, [this] {
            if (m_preferencesWindow)
                m_preferencesWindow->hide();
            quit();
        });
        connect(m_preferencesWindow, &NotePreferencesHost::checkUpdateRequested, this,
                [this] { checkForUpdates(true); });
        connect(m_preferencesWindow, &NotePreferencesHost::downloadUpdateRequested, this,
                &NoteManager::downloadUpdate);
        connect(m_preferencesWindow, &NotePreferencesHost::cancelUpdateDownloadRequested, this,
                [this] {
                    if (m_updateService)
                        m_updateService->cancel();
                    setUpdateStatus(QStringLiteral("正在取消下载更新…"));
                });
        connect(m_preferencesWindow, &NotePreferencesHost::installUpdateRequested, this,
                &NoteManager::installUpdate);
        connect(m_preferencesWindow, &NotePreferencesHost::skipUpdateVersionRequested, this,
                [this] {
                    if (m_availableUpdate.version.isEmpty())
                        return;
                    const QString skipped = m_availableUpdate.version;
                    m_settings->setSkippedUpdateVersion(skipped);
                    m_updateAvailable = false;
                    m_availableUpdate = UpdateInfo();
                    m_updatePackagePath.clear();
                    m_updatePackageSha256.clear();
                    setUpdateStatus(QStringLiteral("已跳过版本 %1；有新版本时会再次提示。")
                                        .arg(skipped));
                    updateUpdateUi();
                });
        connect(m_preferencesWindow, &NotePreferencesHost::updateAutoCheckChanged, this,
                [this](bool enabled) {
                    m_settings->setAutoCheckUpdates(enabled);
                });
    }
    m_preferencesWindow->setShortcuts(m_settings->newShortcut(),
                                      m_settings->showAllShortcut(),
                                      m_settings->hideAllShortcut());
    m_preferencesWindow->setDockAtEdges(m_settings->dockAtEdges());
    m_preferencesWindow->setDefaultFontFamily(m_settings->defaultFontFamily());
    m_preferencesWindow->setDataCounts(activeCount(), libraryCount());
    m_preferencesWindow->setLibraryNotes(libraryNotes());
    m_preferencesWindow->setAiShortcuts(m_settings->aiTranslateShortcut(),
                                        m_settings->aiExplainShortcut());
    m_preferencesWindow->setRecallShortcut(m_settings->recallShortcut());
    m_preferencesWindow->setFeatureCenterShortcut(m_settings->featureCenterShortcut());
    m_preferencesWindow->setMemoryEnabled(m_settings->memoryEnabled());
    updateMemoryStatus();

    QString aiError;
    const QList<OpenCodeProvider> providers = m_aiController->availableProviders(&aiError);
    AiSelection aiSelection;
    QString selectionError;
    if (!m_aiController->selection(&aiSelection, &selectionError) && aiError.isEmpty())
        aiError = selectionError;
    if (!providers.isEmpty()) {
        bool selectionChanged = false;
        const OpenCodeProvider *matchingProvider = nullptr;
        for (const OpenCodeProvider &provider : providers) {
            if (provider.id == aiSelection.provider) {
                matchingProvider = &provider;
                break;
            }
        }
        if (!matchingProvider) {
            aiSelection.provider = providers.first().id;
            aiSelection.model = providers.first().models.value(0);
            selectionChanged = true;
        } else if (!matchingProvider->models.contains(aiSelection.model)) {
            aiSelection.provider = matchingProvider->id;
            aiSelection.model = matchingProvider->models.value(0);
            selectionChanged = true;
        }
        if (selectionChanged) {
            QString saveError;
            if (!m_aiController->saveSelection(aiSelection.provider, aiSelection.model,
                                               &saveError)) {
                aiError = saveError;
            }
        }
    }
    QList<OpenCodeProvider> uiProviders = providers;
    for (OpenCodeProvider &provider : uiProviders)
        provider.apiKey.clear();
    m_preferencesWindow->setAiProviders(uiProviders, aiSelection.provider,
                                        aiSelection.model, aiError);
    QString cloudStatus = m_cloudStatusMessage;
    if (cloudStatus.isEmpty()) {
        if (m_cloudSettings.hasToken())
            cloudStatus = QStringLiteral("已登录 %1 @ %2 · 本地记录的云端版本 %3")
                              .arg(m_cloudSettings.username, m_cloudSettings.serverUrl)
                              .arg(m_cloudSettings.lastRevision);
        else if (!m_cloudSettings.serverUrl.isEmpty() || !m_cloudSettings.username.isEmpty())
            cloudStatus = QStringLiteral("未登录，请填写密码登录或注册。");
        else
            cloudStatus = QStringLiteral("登录后可将便签、记忆和图片保存到云端；密码不会保存。");
    }
    m_preferencesWindow->setCloudSessionState(m_cloudSettings.serverUrl,
                                              m_cloudSettings.username,
                                              m_cloudSettings.hasToken(), cloudStatus);
    m_preferencesWindow->setCloudAutoSync(m_cloudSettings.autoSync);
    m_preferencesWindow->setCloudBusy(m_cloudBusy);
    m_preferencesWindow->setUpdateAutoCheck(m_settings->autoCheckUpdates());
    m_preferencesWindow->setUpdateCurrentVersion(QStringLiteral(DNOTE_VERSION));
    if (m_updateStatusMessage.isEmpty())
        m_updateStatusMessage = QStringLiteral("尚未检查更新。");
    updateUpdateUi();
    m_preferencesWindow->show();
    m_preferencesWindow->raise();
    m_preferencesWindow->activateWindow();
    updateMemoryStatus();
}

void NoteManager::setUpdateStatus(const QString &message)
{
    m_updateStatusMessage = message;
    if (m_preferencesWindow)
        m_preferencesWindow->setUpdateStatusMessage(message);
}

void NoteManager::updateUpdateUi()
{
    if (!m_preferencesWindow)
        return;
    bool canInstall = false;
    QString installReason;
    if (m_updateInstaller)
        canInstall = m_updateInstaller->canSelfInstall(&installReason);
    else
        installReason = QStringLiteral("当前平台不支持自动安装更新。");
    m_preferencesWindow->setUpdateStatusMessage(m_updateStatusMessage);
    m_preferencesWindow->setUpdateAvailable(m_updateAvailable, canInstall, installReason);
    m_preferencesWindow->setUpdateInstallReady(
        m_updateAvailable && !m_updatePackagePath.isEmpty()
        && !m_updateDownloading);
    m_preferencesWindow->setUpdateBusy(m_updateChecking, m_updateDownloading,
                                       m_updateInstalling);
    if (!m_updateAvailable) {
        m_preferencesWindow->setUpdateReleaseNotes(QString());
    } else {
        m_preferencesWindow->setUpdateReleaseNotes(m_availableUpdate.releaseNotes);
    }
}

void NoteManager::checkForUpdates(bool manual)
{
    if (!m_updateService || !m_settings)
        return;
    if (m_updateChecking || m_updateDownloading || m_updateInstalling) {
        if (manual)
            setUpdateStatus(QStringLiteral("更新操作正在进行，请稍候。"));
        return;
    }
    m_updateFromAutoCheck = !manual;
    m_updateChecking = true;
    m_updateAvailable = false;
    m_availableUpdate = UpdateInfo();
    m_updatePackagePath.clear();
    m_updatePackageSha256.clear();
    setUpdateStatus(manual ? QStringLiteral("正在检查更新…")
                           : QStringLiteral("正在后台检查更新…"));
    updateUpdateUi();
    m_updateService->checkForUpdates(m_settings->updateServerUrl(),
                                     QStringLiteral(DNOTE_VERSION),
                                     UpdateService::currentPlatform(),
                                     UpdateService::currentArch(),
                                     m_settings->updateChannel());
}

void NoteManager::checkForUpdatesOnStartup()
{
    if (!m_settings || !m_settings->autoCheckUpdates())
        return;
    const QDateTime last = m_settings->lastUpdateCheck();
    if (last.isValid()
        && last.secsTo(QDateTime::currentDateTimeUtc()) < 24 * 60 * 60)
        return;
    checkForUpdates(false);
}

void NoteManager::onUpdateCheckFinished(UpdateCheckResult result, const UpdateInfo &info,
                                        const UpdateError &error)
{
    m_updateChecking = false;
    if (result == UpdateCheckResult::Error) {
        if (m_updateFromAutoCheck) {
            qWarning() << "DNote: automatic update check failed:" << error.code
                       << error.message;
            setUpdateStatus(QStringLiteral("尚未检查更新。"));
        } else {
            setUpdateStatus(QStringLiteral("检查更新失败：%1").arg(error.message));
        }
        updateUpdateUi();
        return;
    }
    m_settings->setLastUpdateCheck(QDateTime::currentDateTimeUtc());
    if (result == UpdateCheckResult::UpdateAvailable) {
        const bool skipped = m_updateFromAutoCheck
            && m_settings->skippedUpdateVersion() == info.version;
        if (skipped) {
            setUpdateStatus(QStringLiteral("已跳过版本 %1；有新版本时会再次提示。")
                                .arg(info.version));
            updateUpdateUi();
            return;
        }
        m_availableUpdate = info;
        m_updateAvailable = true;
        m_updatePackagePath.clear();
        m_updatePackageSha256.clear();
        setUpdateStatus(QStringLiteral("发现新版本 %1").arg(info.version));
        updateUpdateUi();
        return;
    }
    m_availableUpdate = UpdateInfo();
    m_updateAvailable = false;
    m_updatePackagePath.clear();
    m_updatePackageSha256.clear();
    setUpdateStatus(QStringLiteral("当前已是最新版本 %1").arg(QStringLiteral(DNOTE_VERSION)));
    updateUpdateUi();
}

void NoteManager::downloadUpdate()
{
    if (!m_updateService || !m_updateAvailable || m_updateChecking
        || m_updateDownloading || m_updateInstalling) {
        return;
    }
    m_updateDownloading = true;
    m_updatePackagePath.clear();
    m_updatePackageSha256.clear();
    UpdateInfo package = m_availableUpdate;
    bool usesDelta = false;
    if (m_availableUpdate.hasDelta()
        && m_availableUpdate.platform == QLatin1String("windows")
        && VersionComparator::compare(QStringLiteral(DNOTE_VERSION),
                                      m_availableUpdate.deltaFromVersion) == 0) {
        package.downloadUrl = m_availableUpdate.deltaUrl;
        package.packageSize = m_availableUpdate.deltaSize;
        package.sha256 = m_availableUpdate.deltaSha256;
        usesDelta = true;
    }
    m_updatePackageSha256 = package.sha256;
    setUpdateStatus(usesDelta
                        ? QStringLiteral("正在下载增量更新 %1…").arg(m_availableUpdate.version)
                        : QStringLiteral("正在下载更新 %1…").arg(m_availableUpdate.version));
    if (m_preferencesWindow) {
        m_preferencesWindow->setUpdateDownloadProgress(0, package.packageSize);
    }
    updateUpdateUi();
    m_updateService->downloadPackage(package);
}

void NoteManager::onUpdateDownloadFinished(const QString &filePath, const UpdateError &error)
{
    m_updateDownloading = false;
    if (error.isError()) {
        m_updatePackagePath.clear();
        m_updatePackageSha256.clear();
        if (error.code == QLatin1String("cancelled")) {
            setUpdateStatus(QStringLiteral("已取消下载更新。"));
        } else {
            setUpdateStatus(QStringLiteral("下载更新失败：%1").arg(error.message));
        }
        updateUpdateUi();
        return;
    }
    m_updatePackagePath = filePath;
    setUpdateStatus(QStringLiteral("更新包 %1 已下载并校验，可以安装。")
                        .arg(m_availableUpdate.version));
    updateUpdateUi();
}

void NoteManager::installUpdate()
{
    if (!m_updateInstaller || !m_updateAvailable || m_updatePackagePath.isEmpty()
        || m_updateChecking || m_updateDownloading || m_updateInstalling) {
        return;
    }
    QString reason;
    if (!m_updateInstaller->canSelfInstall(&reason)) {
        setUpdateStatus(reason.isEmpty() ? QStringLiteral("当前无法自动安装更新，请手动安装。")
                                         : reason);
        updateUpdateUi();
        return;
    }
    const QString expectedSha = m_updatePackageSha256.isEmpty() ? m_availableUpdate.sha256
                                                                 : m_updatePackageSha256;
    const QString actualSha = UpdatePackageVerifier::sha256OfFile(m_updatePackagePath);
    if (actualSha.compare(expectedSha, Qt::CaseInsensitive) != 0) {
        m_updatePackagePath.clear();
        m_updatePackageSha256.clear();
        setUpdateStatus(QStringLiteral("更新包校验失败，请重新下载。"));
        updateUpdateUi();
        return;
    }
    QString error;
    if (!m_updateInstaller->installOnExit(m_updatePackagePath, m_availableUpdate, &error)) {
        setUpdateStatus(QStringLiteral("启动更新失败：%1").arg(error));
        updateUpdateUi();
        return;
    }
    m_updateInstalling = true;
    setUpdateStatus(QStringLiteral("正在退出并安装更新 %1…").arg(m_availableUpdate.version));
    updateUpdateUi();
    QTimer::singleShot(300, this, [this] { quit(); });
}

void NoteManager::raiseTransferDialog()
{
    if (m_transferDialog)
        m_transferDialog->raise();
}

void NoteManager::showImportMarkdownDialog()
{
    if (m_cloudRestoreInProgress)
        return;
    if (m_transferDialog) {
        raiseTransferDialog();
        return;
    }
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    QPointer<NoteManager> self(this);
    dialogHost()->selectOpenFiles(
        QStringLiteral("导入 Markdown"), directory,
        QStringLiteral("Markdown 文件 (*.md *.markdown);;所有文件 (*)"),
        [self](const QStringList &files) {
            if (self && !files.isEmpty())
                self->importMarkdownFiles(files);
        });
}

void NoteManager::showImportLibraryFolderDialog()
{
    if (m_cloudRestoreInProgress)
        return;
    if (m_transferDialog) {
        raiseTransferDialog();
        return;
    }
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    QPointer<NoteManager> self(this);
    dialogHost()->selectDirectory(
        QStringLiteral("导入文件夹到便签库"), directory,
        [self](const QString &folder) {
            if (self && !folder.isEmpty())
                self->importMarkdownFolderToLibrary(folder);
        });
}

void NoteManager::importMarkdownFolderToLibrary(const QString &directory)
{
    if (m_cloudRestoreInProgress)
        return;
    if (directory.isEmpty())
        return;
    if (m_transferDialog) {
        raiseTransferDialog();
        return;
    }
    const QDir root(directory);
    if (!root.exists()) {
        dialogHost()->warning(
            QStringLiteral("导入失败"),
            QStringLiteral("文件夹不存在：%1").arg(directory));
        return;
    }
    QList<TransferJob> jobs;
    QDirIterator iterator(directory, QDir::Files | QDir::Readable,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QFileInfo info(path);
        const QString suffix = info.suffix().toLower();
        if (suffix != QLatin1String("md") && suffix != QLatin1String("markdown"))
            continue;
        const QString relative = QDir::fromNativeSeparators(root.relativeFilePath(path));
        TransferJob job;
        job.sourcePath = info.absoluteFilePath();
        job.displayName = relative;
        job.location = normalizeNoteLocation(QFileInfo(relative).path());
        jobs.append(job);
    }
    if (jobs.isEmpty()) {
        dialogHost()->information(
            QStringLiteral("便签库"),
            QStringLiteral("文件夹中没有找到 Markdown 文件。"));
        return;
    }
    std::sort(jobs.begin(), jobs.end(), [](const TransferJob &left, const TransferJob &right) {
        return left.displayName < right.displayName;
    });
    beginTransfer(TransferDirection::ImportLibrary, jobs);
}

void NoteManager::chooseExportDirectory(const QStringList &noteIds)
{
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    QPointer<NoteManager> self(this);
    dialogHost()->selectDirectory(
        QStringLiteral("选择 Markdown 导出目录"), directory,
        [self, noteIds](const QString &outputDir) {
            if (self && !outputDir.isEmpty())
                self->exportNotesToDirectory(noteIds, outputDir);
        });
}

void NoteManager::showExportMarkdownDialog()
{
    if (m_transferDialog) {
        raiseTransferDialog();
        return;
    }
    if (m_exportSelectionDialog) {
        if (m_exportSelectionDialog) {
            m_exportSelectionDialog->raise();
            return;
        }
    }
    if (m_notes.isEmpty()) {
        dialogHost()->information(
            QStringLiteral("导出便签"),
            QStringLiteral("当前没有可导出的便签。"));
        return;
    }
    QList<Note> selectable = m_notes;
    std::sort(selectable.begin(), selectable.end(), [](const Note &left, const Note &right) {
        if (left.updatedAt != right.updatedAt)
            return left.updatedAt > right.updatedAt;
        return left.id < right.id;
    });
    auto *dialog = m_uiRuntime->createExportSelectionDialogHost(selectable, this);
    m_exportSelectionDialog = dialog;
    QPointer<NoteManager> self(this);
    QPointer<NoteExportDialogHost> dialogGuard(dialog);
    connect(dialog, &NoteExportDialogHost::finished, this,
            [self, dialogGuard](bool accepted) {
                if (!dialogGuard)
                    return;
                const QStringList noteIds = dialogGuard->selectedNoteIds();
                // Run the directory provider (which may open a nested modal
                // native dialog) before scheduling deleteLater so the host
                // cannot be destroyed while its finished signal is emitting.
                if (self && accepted && !noteIds.isEmpty())
                    self->chooseExportDirectory(noteIds);
                if (self && self->m_exportSelectionDialog == dialogGuard.data())
                    self->m_exportSelectionDialog = nullptr;
                if (dialogGuard)
                    dialogGuard->deleteLater();
            });
    dialog->open();
}

void NoteManager::importMarkdownFiles(const QStringList &filePaths)
{
    if (m_cloudRestoreInProgress)
        return;
    if (filePaths.isEmpty())
        return;
    if (m_transferDialog) {
        raiseTransferDialog();
        return;
    }
    QList<TransferJob> jobs;
    for (const QString &path : filePaths) {
        TransferJob job;
        job.sourcePath = path;
        job.displayName = QFileInfo(path).fileName();
        if (job.displayName.isEmpty())
            job.displayName = path;
        jobs.append(job);
    }
    beginTransfer(TransferDirection::Import, jobs);
}

void NoteManager::exportNotesToDirectory(const QStringList &noteIds, const QString &directory)
{
    if (noteIds.isEmpty() || directory.isEmpty())
        return;
    if (m_transferDialog) {
        raiseTransferDialog();
        return;
    }
    if (!QDir().mkpath(directory)) {
        dialogHost()->warning(
            QStringLiteral("导出失败"),
            QStringLiteral("无法创建导出目录：%1").arg(directory));
        return;
    }
    QSet<QString> usedNames;
    QList<TransferJob> jobs;
    for (const QString &id : noteIds) {
        const Note *note = findNote(id);
        if (!note)
            continue;
        TransferJob job;
        job.note = *note;
        job.targetPath = MarkdownTransfer::exportTargetPath(*note, directory, &usedNames);
        job.displayName = QFileInfo(job.targetPath).fileName();
        jobs.append(job);
    }
    if (jobs.isEmpty())
        return;
    m_transferOutputDir = directory;
    beginTransfer(TransferDirection::Export, jobs);
}

void NoteManager::beginTransfer(TransferDirection direction, const QList<TransferJob> &jobs)
{
    if (m_cloudRestoreInProgress)
        return;
    if (jobs.isEmpty())
        return;
    if (m_transferDialog) {
        if (m_transferTimer)
            m_transferTimer->stop();
        closeTransferDialog();
    }
    if (!m_transferTimer) {
        m_transferTimer = new QTimer(this);
        m_transferTimer->setSingleShot(true);
        connect(m_transferTimer, &QTimer::timeout, this, &NoteManager::onTransferTimer);
    }
    m_transferDirection = direction;
    m_transferJobs = jobs;
    m_transferNext = 0;
    m_transferPendingRow = -1;
    m_transferRunning = true;
    m_transferCancelled = false;
    m_lastImportIds.clear();

    QStringList names;
    for (const TransferJob &job : jobs)
        names.append(job.displayName);
    auto *dialog = direction == TransferDirection::Export
        ? m_uiRuntime->createExportProgressDialogHost(names, this)
        : m_uiRuntime->createImportProgressDialogHost(names, this);
    m_transferDialog = dialog;
    connect(dialog, &NoteTransferProgressHost::closeRequested, this, [this, dialog] {
        if (m_transferDialog != dialog)
            return;
        cancelTransfer();
    });
    connect(dialog, &NoteTransferProgressHost::viewRequested, this, [this, dialog] {
        if (m_transferDialog != dialog)
            return;
        openTransferResult();
        if (m_transferTimer)
            m_transferTimer->stop();
        m_transferRunning = false;
        m_transferPendingRow = -1;
        closeTransferDialog();
    });
    dialog->open();
    m_transferTimer->start(0);
}

void NoteManager::onTransferTimer()
{
    if (m_transferCancelled || !m_transferDialog || !m_transferRunning)
        return;
    if (m_transferPendingRow >= 0) {
        runTransferJob(m_transferPendingRow);
        return;
    }
    if (m_transferNext >= m_transferJobs.size()) {
        finishTransfer();
        return;
    }
    const int row = m_transferNext;
    m_transferPendingRow = row;
    m_transferDialog->setStatus(row, NoteTransferStatus::Processing);
    m_transferTimer->start(0);
}

void NoteManager::runTransferJob(int index)
{
    m_transferPendingRow = -1;
    if (m_cloudRestoreInProgress) {
        m_transferCancelled = true;
        return;
    }
    if (index < 0 || index >= m_transferJobs.size())
        return;
    const TransferJob &job = m_transferJobs.at(index);
    bool succeeded = false;
    QString error;
    if (m_transferDirection == TransferDirection::Import
        || m_transferDirection == TransferDirection::ImportLibrary) {
        const bool toLibrary = m_transferDirection == TransferDirection::ImportLibrary;
        const QString noteId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        Note note;
        if (MarkdownTransfer::importFile(job.sourcePath, noteId, m_store, &note, &error,
                                         toLibrary)) {
            note.id = noteId;
            note.color = NoteColor::Yellow;
            note.pinned = true;
            note.hidden = false;
            note.inLibrary = toLibrary;
            note.location = toLibrary ? normalizeNoteLocation(job.location) : QString();
            note.dockEdge = DockEdge::None;
            note.dockScreen.clear();
            note.createdAt = QDateTime::currentDateTime();
            note.updatedAt = note.createdAt;
            note.geometry = nextGeometry();
            QString saveError;
            if (m_store->save(note, &saveError)) {
                succeeded = true;
                m_notes.append(note);
                if (!toLibrary) {
                    m_lastImportIds.append(note.id);
                    createWindow(m_notes.last());
                }
            } else {
                error = saveError.isEmpty() ? QStringLiteral("保存便签失败") : saveError;
                QString cleanupError;
                m_store->remove(note, &cleanupError);
            }
        }
    } else {
        succeeded = MarkdownTransfer::exportNote(job.note, job.targetPath, &error);
    }
    if (m_transferDialog) {
        m_transferDialog->setStatus(index,
                                    succeeded ? NoteTransferStatus::Success
                                              : NoteTransferStatus::Failed,
                                    error);
    }
    m_transferNext = index + 1;
    if (m_transferTimer)
        m_transferTimer->start(0);
}

void NoteManager::finishTransfer()
{
    m_transferRunning = false;
    m_transferPendingRow = -1;
    if (m_transferDialog)
        m_transferDialog->finish();
    if (m_transferDirection != TransferDirection::Export) {
        updateCounts();
        updateReminders();
    }
    if (m_transferDirection != TransferDirection::Export && m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

void NoteManager::closeTransferDialog()
{
    if (!m_transferDialog)
        return;
    NoteTransferProgressHost *dialog = m_transferDialog;
    m_transferDialog = nullptr;
    if (dialog)
        dialog->hide();
    dialog->deleteLater();
}

void NoteManager::openTransferResult()
{
    if (m_transferDirection == TransferDirection::ImportLibrary) {
        showLibrary();
    } else if (m_transferDirection == TransferDirection::Import) {
        for (const QString &id : m_lastImportIds) {
            Note *note = findNote(id);
            if (!note)
                continue;
            NoteWindowHost *window = m_windows.value(id);
            if (!window)
                window = createWindow(*note);
            if (!window)
                continue;
            window->show();
            window->raise();
            window->activateWindow();
        }
    } else if (!m_transferOutputDir.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_transferOutputDir));
    }
}

void NoteManager::cancelTransfer()
{
    m_transferCancelled = true;
    m_transferRunning = false;
    m_transferPendingRow = -1;
    if (m_transferTimer)
        m_transferTimer->stop();
    m_transferJobs.clear();
    closeTransferDialog();
    if (m_transferDirection != TransferDirection::Export) {
        updateCounts();
        updateReminders();
    }
    if (m_transferDirection != TransferDirection::Export && m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
}

bool NoteManager::saveNote(Note &note)
{
    if (m_cloudRestoreInProgress)
        return false;
    QString error;
    if (!m_store->save(note, &error)) {
        qWarning() << "DNote: save failed:" << error;
        return false;
    }
    markLocalCloudDirty();
    return true;
}

void NoteManager::reconcileAttachments(Note &note)
{
    const QString directory = m_store->attachmentDir(note.id);
    if (directory.isEmpty())
        return;

    // Never delete files while the document that references them is not safely
    // on disk: a failed save must keep every attachment intact.
    if (!saveNote(note))
        return;

    // The document is the source of truth: an attachment survives only while
    // the saved HTML still points at it. Deleting earlier would break undo and
    // a second reference to the same file.
    const QStringList referenced = NoteStore::referencedImages(note.contentHtml);
    const QDir dir(directory);
    const QStringList files = dir.entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &file : files) {
        const QString path = dir.filePath(file);
        if (referenced.contains(path))
            continue;
        QString error;
        // The store refuses paths outside this note's attachment directory.
        if (!m_store->removeAttachment(note.id, path, &error))
            qWarning() << "DNote: attachment cleanup failed:" << error;
    }

    QStringList kept;
    for (const QString &path : note.attachments) {
        if (referenced.contains(path) && QFile::exists(path))
            kept.append(path);
    }
    if (kept == note.attachments)
        return;
    note.attachments = kept;
    saveNote(note);
}

QString NoteManager::screenNameFor(const Note &note) const
{
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->name() == note.dockScreen)
            return screen->name();
    }
    QScreen *screen = QGuiApplication::screenAt(note.geometry.center());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    return screen ? screen->name() : QString();
}

void NoteManager::rebuildDockRails()
{
    struct Build {
        DockEdge edge = DockEdge::None;
        QScreen *screen = nullptr;
        QList<NoteDockTab> tabs;
    };
    QHash<QString, Build> builds;
    for (const Note &note : m_notes) {
        if (note.hidden || note.dockEdge == DockEdge::None)
            continue;
        QScreen *screen = nullptr;
        for (QScreen *candidate : QGuiApplication::screens()) {
            if (candidate->name() == screenNameFor(note)) {
                screen = candidate;
                break;
            }
        }
        if (!screen)
            continue;
        const QString key = screen->name() + QLatin1Char('|') + dockEdgeToKey(note.dockEdge);
        Build &build = builds[key];
        if (!build.screen) {
            build.screen = screen;
            build.edge = note.dockEdge;
        }
        NoteDockTab tab;
        tab.id = note.id;
        tab.title = note.displayTitle();
        QString preview = note.plainText.simplified();
        if (preview.size() > 500)
            preview = preview.left(500);
        tab.preview = preview;
        tab.color = note.color;
        tab.customColor = note.customColor;
        build.tabs.append(tab);
    }

    for (auto it = m_dockRails.begin(); it != m_dockRails.end();) {
        if (!builds.contains(it.key())) {
            hideDockRailImmediately(it.value());
            it.value()->deleteLater();
            it = m_dockRails.erase(it);
        } else {
            ++it;
        }
    }

    for (auto it = builds.cbegin(); it != builds.cend(); ++it) {
        NoteDockRailHost *rail = m_dockRails.value(it.key());
        if (!rail) {
            rail = m_uiRuntime
                ? m_uiRuntime->createDockRailHost(it.value().edge,
                                                  it.value().screen->name(), this)
                : nullptr;
            if (!rail)
                continue;
            m_dockRails.insert(it.key(), rail);
            connect(rail, &NoteDockRailHost::expandRequested, this, &NoteManager::expandDockedNote);
            connect(rail, &NoteDockRailHost::storeRequested, this, &NoteManager::storeNote);
            connect(rail, &NoteDockRailHost::deleteRequested, this, [this, rail](const QString &id) {
                Q_UNUSED(rail);
                confirmDelete(id);
            });
            const DockEdge fromEdge = it.value().edge;
            const QString fromScreen = it.value().screen->name();
            connect(rail, &NoteDockRailHost::moveRequested, this,
                    [this, fromEdge, fromScreen](DockEdge toEdge, const QString &toScreen) {
                        moveDockRail(fromEdge, fromScreen, toEdge, toScreen);
                    });
        }
        rail->setTabs(it.value().tabs);
        rail->setGeometry(m_uiRuntime
                              ? m_uiRuntime->dockRailGeometry(it.value().screen->availableGeometry(),
                                                              it.value().edge,
                                                              it.value().tabs.size())
                              : QRect());
        rail->show();
        rail->raise();
    }
}

bool NoteManager::dockNote(const QString &id, DockEdge edge, const QString &screenName)
{
    if (m_cloudRestoreInProgress)
        return false;
    if (edge == DockEdge::None)
        return false;
    Note *note = findNote(id);
    if (!note || note->hidden || note->dockEdge != DockEdge::None)
        return false;
    // Keep a single capsule rail: when one already exists, collapse into it
    // regardless of the edge computed from the note position.
    DockEdge targetEdge = edge;
    QString targetScreen = screenName;
    NoteDockRailHost *anyRail = nullptr;
    NoteDockRailHost *sameScreenRail = nullptr;
    for (NoteDockRailHost *rail : m_dockRails) {
        if (!rail)
            continue;
        if (!anyRail)
            anyRail = rail;
        if (rail->screenName() != screenName)
            continue;
        if (!sameScreenRail || rail->edge() == edge)
            sameScreenRail = rail;
        if (rail->edge() == edge)
            break;
    }
    NoteDockRailHost *existingRail = sameScreenRail ? sameScreenRail : anyRail;
    if (existingRail) {
        targetEdge = existingRail->edge();
        targetScreen = existingRail->screenName();
    }
    NoteWindowHost *window = m_windows.value(id);
    if (window) {
        QPointer<NoteWindowHost> windowGuard(window);
        // Snapshot before touching the raw Note*: even synchronous model
        // access can emit save-related notifications, so re-find afterwards.
        const Note liveSnapshot = windowGuard ? windowGuard->snapshot() : Note();
        note = findNote(id);
        if (!note || note->hidden || note->dockEdge != DockEdge::None
            || !windowGuard || m_windows.value(id) != windowGuard.data()
            || !windowGuard->isVisible()) {
            return false;
        }
        applyNoteSnapshot(*note, liveSnapshot);
        note = findNote(id);
        window = m_windows.value(id);
        if (!note || note->hidden || note->dockEdge != DockEdge::None
            || !windowGuard || window != windowGuard.data()
            || !windowGuard->isVisible()) {
            return false;
        }
    }
    if (!note)
        return false;
    note->dockEdge = targetEdge;
    note->dockScreen = targetScreen;
    note->hidden = false;
    if (window)
        closeWindow(id, false);
    if (m_preferencesWindow) {
        if (Note *updated = findNote(id))
            m_preferencesWindow->updateLibraryNote(*updated);
    }
    rebuildDockRails();
    return true;
}

void NoteManager::expandDockedNote(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note)
        return;
    note->dockEdge = DockEdge::None;
    note->dockScreen.clear();
    note->hidden = false;
    saveNote(*note);
    rebuildDockRails();
    NoteWindowHost *window = createWindow(*note);
    if (!window)
        return;
    window->activateWindow();
}

void NoteManager::onDragFinished(const QString &id, const QPoint &globalPosition)
{
    if (!m_settings->dockAtEdges())
        return;
    QScreen *screen = QGuiApplication::screenAt(globalPosition);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    QRect visual;
    if (NoteWindowHost *window = m_windows.value(id)) {
        const int shadow = m_uiRuntime ? m_uiRuntime->shadowMargin() : 0;
        visual = window->geometry().adjusted(shadow, shadow, -shadow, -shadow);
    }
    const DockEdge edge = m_uiRuntime
        ? m_uiRuntime->dockEdgeAt(visual, globalPosition, screen->availableGeometry())
        : DockEdge::None;
    if (edge != DockEdge::None)
        dockNote(id, edge, screen->name());
}

void NoteManager::moveDockRail(DockEdge fromEdge, const QString &fromScreen,
                               DockEdge toEdge, const QString &toScreen)
{
    if (toEdge == DockEdge::None)
        return;
    bool changed = false;
    for (Note &note : m_notes) {
        if (note.hidden || note.dockEdge != fromEdge)
            continue;
        if (screenNameFor(note) != fromScreen)
            continue;
        note.dockEdge = toEdge;
        note.dockScreen = toScreen;
        saveNote(note);
        changed = true;
    }
    if (changed)
        rebuildDockRails();
}

void NoteManager::updateCounts()
{
    const int active = activeCount();
    const int library = libraryCount();
    if (m_preferencesWindow) {
        m_preferencesWindow->setDataCounts(active, library);
        if (m_preferencesWindow->isVisible())
            updateMemoryStatus();
    }
    emit dataCountsChanged(active, library);
}

void NoteManager::updateReminders()
{
    if (m_reminderScheduler)
        m_reminderScheduler->setNotes(m_notes);
}

void NoteManager::onReminderDue(const QString &id)
{
    if (m_cloudRestoreInProgress)
        return;
    Note *note = findNote(id);
    if (!note || note->inLibrary || note->reminderFired)
        return;
    note->hidden = false;
    note->reminderFired = true;
    if (note->dockEdge != DockEdge::None) {
        note->dockEdge = DockEdge::None;
        note->dockScreen.clear();
        rebuildDockRails();
    }
    NoteWindowHost *window = createWindow(*note);
    window->setReminder(note->reminderAt, true);
    window->show();
    window->raise();
    window->activateWindow();
    saveNote(*note);
    updateCounts();
    updateReminders();
    Platform::Notification::send(QStringLiteral("DNote 提醒"), note->displayTitle());
}

void NoteManager::quit()
{
    if (m_quitting)
        return;
    m_quitting = true;
    if (m_autoSyncDebounce)
        m_autoSyncDebounce->stop();
    if (m_autoSyncPoll)
        m_autoSyncPoll->stop();
    for (NoteWindowHost *window : m_windows) {
        window->setAllowClose(true);
        window->flushSave();
        window->close();
    }
    m_windows.clear();
    for (NoteDockRailHost *rail : m_dockRails) {
        hideDockRailImmediately(rail);
        rail->deleteLater();
    }
    m_dockRails.clear();
    // Every window is closed, so no undo stack can restore a deleted image.
    for (Note &note : m_notes)
        reconcileAttachments(note);
    if (m_memoryExtractor)
        m_memoryExtractor->cancelAll();
    qApp->quit();
}

void NoteManager::startMemoryExtractionOnStartup()
{
    if (!m_settings->memoryEnabled() || !m_memoryExtractor || !m_memoryStore)
        return;
    if (m_memoryStore->pendingNotes(m_notes).isEmpty())
        return;
    m_memoryExtractor->extractNotes(m_notes);
    updateMemoryStatus();
}

void NoteManager::organizeMemories()
{
    if (!m_settings->memoryEnabled() || !m_memoryExtractor)
        return;
    for (NoteWindowHost *window : m_windows)
        window->flushSave();
    m_memoryExtractor->extractNotes(m_notes);
    updateMemoryStatus();
}

void NoteManager::updateMemoryStatus()
{
    if (!m_preferencesWindow || !m_memoryStore)
        return;
    if (!m_preferencesWindow->isVisible())
        return;
    const MemoryStats stats = m_memoryStore->stats(m_notes);
    const bool organizing = m_memoryExtractor && m_memoryExtractor->isActive();
    m_preferencesWindow->setMemoryStatus(stats.extractedNotes, stats.pendingNotes,
                                         stats.lastError, organizing);
}

void NoteManager::setCloudStatus(const QString &message)
{
    m_cloudStatusMessage = message;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudStatusMessage(message);
}

void NoteManager::updateCloudUi(const QString &message)
{
    if (!message.isEmpty())
        m_cloudStatusMessage = message;
    if (!m_preferencesWindow)
        return;
    m_preferencesWindow->setCloudBusy(m_cloudBusy);
    m_preferencesWindow->setCloudSessionState(m_cloudSettings.serverUrl,
                                              m_cloudSettings.username,
                                              m_cloudSettings.hasToken(),
                                              message.isEmpty() ? m_cloudStatusMessage
                                                                : message);
    m_preferencesWindow->setCloudAutoSync(m_cloudSettings.autoSync);
}

void NoteManager::saveCloudSettings()
{
    if (!m_cloudState)
        return;
    QString error;
    if (!m_cloudState->save(m_cloudSettings, &error))
        qWarning() << "DNote: cloud settings save failed:" << error;
}

void NoteManager::markLocalCloudDirty()
{
    if (m_cloudRestoreInProgress || m_quitting)
        return;
    ++m_localChangeGeneration;
    const bool hadCloudState = m_cloudSettings.hasToken()
        || !m_cloudSettings.serverUrl.isEmpty()
        || !m_cloudSettings.username.isEmpty();
    if (!m_cloudSettings.localDirty) {
        m_cloudSettings.localDirty = true;
        if (hadCloudState)
            saveCloudSettings();
    }
    if (m_cloudSettings.autoSync && m_cloudSettings.hasToken() && !m_autoSyncPaused)
        scheduleAutoCloudSync(kAutoSyncDebounceMs);
}

void NoteManager::scheduleAutoCloudSync(int delayMs)
{
    if (m_quitting || !m_autoSyncDebounce)
        return;
    if (!m_cloudSettings.autoSync || !m_cloudSettings.hasToken() || m_autoSyncPaused)
        return;
    m_autoSyncDebounce->start(std::max(0, delayMs));
}

void NoteManager::refreshAutoSyncTimers()
{
    const bool active = !m_quitting && m_cloudSettings.autoSync
        && m_cloudSettings.hasToken() && !m_autoSyncPaused;
    if (!active) {
        if (m_autoSyncDebounce)
            m_autoSyncDebounce->stop();
        if (m_autoSyncPoll)
            m_autoSyncPoll->stop();
        return;
    }
    if (m_autoSyncPoll && !m_autoSyncPoll->isActive())
        m_autoSyncPoll->start(kAutoSyncPollMs);
}

void NoteManager::pauseAutoCloudSync(const QString &message, bool notifyToast)
{
    const bool wasPaused = m_autoSyncPaused;
    m_autoSyncPaused = true;
    refreshAutoSyncTimers();
    setCloudStatus(message);
    if (notifyToast && !wasPaused && m_toast)
        m_toast->showMessage(QStringLiteral("云同步冲突，已暂停自动同步"));
}

void NoteManager::requestAutoCloudSync()
{
    if (m_quitting || !m_cloudSync || !m_cloudSettings.autoSync
        || !m_cloudSettings.hasToken() || m_autoSyncPaused
        || m_cloudRestoreInProgress)
        return;
    if (m_cloudBusy || m_cloudConfirmPending || m_autoSyncInFlight) {
        scheduleAutoCloudSync(kAutoSyncBusyRetryMs);
        return;
    }
    if (m_transferRunning || m_transferDialog || m_newNoteDialog
        || m_exportSelectionDialog)
        return;
    m_autoSyncInFlight = true;
    setCloudStatus(QStringLiteral("正在检查云端同步状态…"));
    m_cloudSync->checkStatus(m_cloudSettings.serverUrl, m_cloudSettings.token);
}

void NoteManager::onCloudStatusFinished(bool ok, const CloudSnapshotStatus &status,
                                        const CloudError &error)
{
    m_autoSyncInFlight = false;
    if (m_quitting || !m_cloudSettings.autoSync || !m_cloudSettings.hasToken()
        || m_autoSyncPaused)
        return;
    if (!ok) {
        if (error.code == QLatin1String("cancelled"))
            return;
        if (error.code == QLatin1String("unauthorized")) {
            pauseAutoCloudSync(QStringLiteral("自动同步已暂停：登录已失效，请重新登录。"));
            return;
        }
        setCloudStatus(QStringLiteral("自动同步检查失败：%1").arg(error.message));
        return;
    }
    const qint64 baseRevision = m_cloudSettings.lastRevision;
    if (!status.hasSnapshot) {
        cloudUpload(true, true);
        return;
    }
    if (status.revision == baseRevision) {
        if (m_cloudSettings.localDirty) {
            cloudUpload(false, true);
            return;
        }
        setCloudStatus(QStringLiteral("自动同步已是最新：云端版本 %1").arg(status.revision));
        return;
    }
    if (status.revision > baseRevision) {
        if (!m_cloudSettings.localDirty) {
            if (m_cloudConfirmPending || m_transferRunning || m_transferDialog
                || m_newNoteDialog || m_exportSelectionDialog
                || (dialogHost() && dialogHost()->active())) {
                setCloudStatus(
                    QStringLiteral("检测到云端新版本 %1，将在当前操作完成后自动同步。")
                        .arg(status.revision));
                return;
            }
            performCloudRestore(true);
            return;
        }
        pauseAutoCloudSync(
            QStringLiteral(
                "自动同步已暂停：云端版本 %1 与本地未同步修改冲突，请手动选择上传或恢复。")
                .arg(status.revision),
            true);
        return;
    }
    pauseAutoCloudSync(
        QStringLiteral(
            "自动同步已暂停：云端版本 %1 与本地记录版本 %2 不一致，请手动选择上传或恢复。")
            .arg(status.revision)
            .arg(baseRevision),
        true);
}

void NoteManager::setCloudAutoSync(bool enabled)
{
    if (m_cloudSettings.autoSync == enabled) {
        if (m_preferencesWindow)
            m_preferencesWindow->setCloudAutoSync(enabled);
        return;
    }
    m_cloudSettings.autoSync = enabled;
    m_autoSyncPaused = false;
    saveCloudSettings();
    if (!enabled) {
        refreshAutoSyncTimers();
        if (m_cloudSync
            && (m_cloudAutoUpload || m_cloudAutoRestore || m_autoSyncInFlight))
            m_cloudSync->cancel();
        setCloudStatus(QStringLiteral("已关闭自动同步。"));
    } else {
        refreshAutoSyncTimers();
        if (m_cloudSettings.hasToken()) {
            setCloudStatus(QStringLiteral("已开启自动同步，将自动检查云端更新。"));
            scheduleAutoCloudSync(kAutoSyncStartupDelayMs);
        } else {
            setCloudStatus(QStringLiteral("已开启自动同步；登录后将自动同步。"));
        }
    }
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudAutoSync(enabled);
}

void NoteManager::cloudLogin(const QString &serverUrl, const QString &username,
                             const QString &password, bool registerAccount)
{
    if (m_cloudBusy || m_cloudConfirmPending || !m_cloudSync)
        return;
    if (serverUrl.trimmed().isEmpty() || username.trimmed().isEmpty() || password.isEmpty()) {
        setCloudStatus(QStringLiteral("请填写服务器地址、账号和密码。"));
        return;
    }
    m_cloudBusy = true;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    if (m_autoSyncDebounce)
        m_autoSyncDebounce->stop();
    if (m_autoSyncPoll)
        m_autoSyncPoll->stop();
    setCloudStatus(registerAccount ? QStringLiteral("正在注册并登录…")
                                   : QStringLiteral("正在登录…"));
    if (registerAccount)
        m_cloudSync->registerAccount(serverUrl, username, password);
    else
        m_cloudSync->login(serverUrl, username, password);
}

void NoteManager::onCloudAuthFinished(const QString &action, bool ok,
                                      const CloudAuthSession &session,
                                      const CloudError &error)
{
    Q_UNUSED(action);
    m_cloudBusy = false;
    if (m_preferencesWindow) {
        m_preferencesWindow->setCloudBusy(false);
        m_preferencesWindow->clearCloudPassword();
    }
    if (!ok) {
        setCloudStatus(QStringLiteral("登录失败：%1").arg(error.message));
        refreshAutoSyncTimers();
        return;
    }
    const bool sameAccount = m_cloudSettings.serverUrl == session.serverUrl
        && m_cloudSettings.username == session.username;
    const qint64 previousRevision = sameAccount ? m_cloudSettings.lastRevision : 0;
    m_cloudSettings.serverUrl = session.serverUrl;
    m_cloudSettings.username = session.username;
    m_cloudSettings.token = session.token;
    m_cloudSettings.expiresAt = session.expiresAt;
    m_cloudSettings.userId = session.userId;
    m_cloudSettings.lastRevision = previousRevision;
    if (!sameAccount)
        m_cloudSettings.localDirty = true;
    m_autoSyncPaused = false;
    m_autoSyncInFlight = false;
    saveCloudSettings();
    updateCloudUi(QStringLiteral("已登录 %1 @ %2 · 本地记录的云端版本 %3")
                      .arg(m_cloudSettings.username, m_cloudSettings.serverUrl)
                      .arg(m_cloudSettings.lastRevision));
    refreshAutoSyncTimers();
    if (m_cloudSettings.autoSync && m_cloudSettings.hasToken())
        scheduleAutoCloudSync(kAutoSyncStartupDelayMs);
}

void NoteManager::cloudLogout()
{
    if (m_cloudBusy || m_cloudConfirmPending || !m_cloudSync)
        return;
    if (!m_cloudSettings.hasToken()) {
        setCloudStatus(QStringLiteral("当前未登录云端账号。"));
        return;
    }
    m_cloudBusy = true;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    if (m_autoSyncDebounce)
        m_autoSyncDebounce->stop();
    if (m_autoSyncPoll)
        m_autoSyncPoll->stop();
    setCloudStatus(QStringLiteral("正在退出登录…"));
    m_cloudSync->logout(m_cloudSettings.serverUrl, m_cloudSettings.token);
}

void NoteManager::onCloudLogoutFinished(bool ok, const CloudError &error)
{
    m_cloudBusy = false;
    if (m_preferencesWindow) {
        m_preferencesWindow->setCloudBusy(false);
        m_preferencesWindow->clearCloudPassword();
    }
    if (!ok && error.code != QLatin1String("unauthorized")) {
        setCloudStatus(QStringLiteral("退出登录失败：%1").arg(error.message));
        refreshAutoSyncTimers();
        return;
    }
    m_cloudSettings.clearSession();
    m_autoSyncPaused = false;
    m_autoSyncInFlight = false;
    m_cloudAutoUpload = false;
    m_cloudAutoRestore = false;
    saveCloudSettings();
    refreshAutoSyncTimers();
    updateCloudUi(QStringLiteral("已退出登录。"));
}

void NoteManager::cloudUpload(bool overwrite, bool autoSync)
{
    if (m_cloudBusy || m_cloudConfirmPending || !m_cloudSync)
        return;
    if (!m_cloudSettings.hasToken()) {
        if (!autoSync)
            setCloudStatus(QStringLiteral("请先登录云端账号。"));
        return;
    }
    if (!autoSync)
        m_autoSyncPaused = false;
    for (NoteWindowHost *window : m_windows) {
        if (window)
            window->flushSave();
    }
    if (m_autoSyncDebounce)
        m_autoSyncDebounce->stop();
    refreshAutoSyncTimers();
    m_cloudBusy = true;
    m_cloudAutoUpload = autoSync;
    m_cloudUploadGeneration = m_localChangeGeneration;
    m_cloudLastUploadOverwrite = overwrite;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    if (autoSync)
        setCloudStatus(overwrite ? QStringLiteral("正在自动上传初始云端快照…")
                                 : QStringLiteral("正在自动上传本地更改…"));
    else
        setCloudStatus(overwrite ? QStringLiteral("正在覆盖上传云端快照…")
                                 : QStringLiteral("正在上传云端快照…"));
    m_cloudSync->uploadSnapshot(m_cloudSettings.serverUrl, m_cloudSettings.token,
                                m_store->rootPath(), m_cloudSettings.lastRevision, overwrite);
}

void NoteManager::onCloudUploadFinished(bool ok, const CloudUploadResult &result,
                                        const CloudError &error)
{
    const bool autoTriggered = m_cloudAutoUpload;
    m_cloudAutoUpload = false;
    m_cloudBusy = false;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(false);
    if (ok) {
        m_cloudSettings.lastRevision = result.revision;
        m_cloudSettings.localDirty =
            m_localChangeGeneration != m_cloudUploadGeneration;
        m_autoSyncPaused = false;
        saveCloudSettings();
        updateCloudUi(autoTriggered
                          ? QStringLiteral("自动同步完成：已上传云端版本 %1（便签 %2，记忆 %3，附件 %4）")
                                .arg(result.revision)
                                .arg(result.notes)
                                .arg(result.memories)
                                .arg(result.attachments)
                          : QStringLiteral("上传完成：云端版本 %1（便签 %2，记忆 %3，附件 %4）")
                                .arg(result.revision)
                                .arg(result.notes)
                                .arg(result.memories)
                                .arg(result.attachments));
        if (m_autoSyncDebounce)
            m_autoSyncDebounce->stop();
        refreshAutoSyncTimers();
        if (m_cloudSettings.autoSync && m_cloudSettings.hasToken()
            && m_cloudSettings.localDirty)
            scheduleAutoCloudSync(kAutoSyncDebounceMs);
        return;
    }
    if (autoTriggered) {
        if (error.code == QLatin1String("cancelled")) {
            setCloudStatus(m_cloudSettings.autoSync ? QStringLiteral("已取消自动同步。")
                                                    : QStringLiteral("已关闭自动同步。"));
            return;
        }
        if (error.code == QLatin1String("revision_conflict")) {
            pauseAutoCloudSync(
                QStringLiteral(
                    "自动同步已暂停：云端版本 %1 与本地未同步修改冲突，请手动选择上传或恢复。")
                    .arg(error.currentRevision),
                true);
            return;
        }
        if (error.code == QLatin1String("unauthorized")) {
            pauseAutoCloudSync(QStringLiteral("自动同步已暂停：登录已失效，请重新登录。"));
            return;
        }
        setCloudStatus(QStringLiteral("自动同步失败：%1").arg(error.message));
        return;
    }
    if (error.code == QLatin1String("revision_conflict") && !m_cloudLastUploadOverwrite) {
        if (m_cloudConfirmPending)
            return;
        m_cloudConfirmPending = true;
        const qint64 currentRevision = error.currentRevision;
        QPointer<NoteManager> self(this);
        dialogHost()->confirm(
            QStringLiteral("云端版本冲突"),
            QStringLiteral("云端已有更新版本（版本 %1）。继续上传会用本地快照覆盖云端，确定继续吗？")
                .arg(currentRevision),
            [self, currentRevision](bool accepted) {
                if (!self)
                    return;
                self->m_cloudConfirmPending = false;
                if (accepted) {
                    if (self->m_cloudRestoreInProgress)
                        return;
                    if (!self->m_cloudSync || !self->m_cloudSettings.hasToken()) {
                        self->setCloudStatus(QStringLiteral("请先登录云端账号。"));
                        return;
                    }
                    self->cloudUpload(true);
                    return;
                }
                self->setCloudStatus(QStringLiteral("已取消覆盖，云端版本保持为 %1。")
                                         .arg(currentRevision));
            });
        return;
    }
    setCloudStatus(QStringLiteral("上传失败：%1").arg(error.message));
}

void NoteManager::cloudRestore()
{
    if (m_cloudBusy || m_cloudConfirmPending || !m_cloudSync)
        return;
    if (!m_cloudSettings.hasToken()) {
        setCloudStatus(QStringLiteral("请先登录云端账号。"));
        return;
    }
    m_cloudConfirmPending = true;
    QPointer<NoteManager> self(this);
    dialogHost()->confirm(
        QStringLiteral("从云端恢复"),
        QStringLiteral("从云端恢复会用云端快照替换本地便签、整理好的记忆和图片附件；"
                       "当前本机数据会先备份到 backup/cloud-restore-*。确定继续吗？"),
        [self](bool accepted) {
            if (!self)
                return;
            self->m_cloudConfirmPending = false;
            if (!accepted)
                return;
            if (self->m_cloudRestoreInProgress || self->m_cloudBusy)
                return;
            if (!self->m_cloudSync || !self->m_cloudSettings.hasToken()) {
                self->setCloudStatus(QStringLiteral("请先登录云端账号。"));
                return;
            }
            self->performCloudRestore();
        });
}

void NoteManager::performCloudRestore(bool autoSync)
{
    ++m_stateGeneration;
    cancelPendingConfirmDialogs();
    for (NoteWindowHost *window : m_windows) {
        if (window)
            window->flushSave();
    }
    if (m_transferRunning || m_transferDialog)
        cancelTransfer();
    m_cloudRestoreInProgress = true;
    if (m_memoryExtractor)
        m_memoryExtractor->cancelAll();
    if (m_memoryRecall)
        m_memoryRecall->cancel();
    const QStringList openIds = m_windows.keys();
    for (const QString &id : openIds)
        closeWindow(id, false);
    for (NoteDockRailHost *rail : m_dockRails) {
        if (!rail)
            continue;
        hideDockRailImmediately(rail);
        rail->deleteLater();
    }
    m_dockRails.clear();
    m_cloudBusy = true;
    m_cloudAutoRestore = autoSync;
    m_autoSyncInFlight = false;
    if (m_autoSyncDebounce)
        m_autoSyncDebounce->stop();
    if (!autoSync)
        m_autoSyncPaused = false;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(true);
    setCloudStatus(autoSync ? QStringLiteral("正在自动同步云端更新…")
                            : QStringLiteral("正在从云端恢复…"));
    m_cloudSync->restoreSnapshot(m_cloudSettings.serverUrl, m_cloudSettings.token,
                                 m_store->rootPath());
}

void NoteManager::onCloudRestoreFinished(bool ok, const CloudRestoreResult &result,
                                         const CloudError &error)
{
    const bool autoTriggered = m_cloudAutoRestore;
    m_cloudAutoRestore = false;
    m_cloudBusy = false;
    if (m_preferencesWindow)
        m_preferencesWindow->setCloudBusy(false);
    m_cloudRestoreInProgress = false;
    if (!ok) {
        reloadAfterCloudRestore();
        if (autoTriggered) {
            if (error.code == QLatin1String("cancelled"))
                setCloudStatus(m_cloudSettings.autoSync ? QStringLiteral("已取消自动同步。")
                                                        : QStringLiteral("已关闭自动同步。"));
            else
                setCloudStatus(QStringLiteral("自动同步失败：%1").arg(error.message));
        } else {
            setCloudStatus(QStringLiteral("恢复失败：%1").arg(error.message));
        }
        refreshAutoSyncTimers();
        return;
    }
    m_cloudSettings.lastRevision = result.revision;
    m_cloudSettings.localDirty = false;
    m_autoSyncPaused = false;
    saveCloudSettings();
    reloadAfterCloudRestore();
    updateCloudUi(autoTriggered
                      ? QStringLiteral("自动同步完成：已恢复云端版本 %1（便签 %2，记忆 %3，附件 %4）；本地备份：%5")
                            .arg(result.revision)
                            .arg(result.notes)
                            .arg(result.memories)
                            .arg(result.attachments)
                            .arg(result.backupPath)
                      : QStringLiteral("恢复完成：云端版本 %1（便签 %2，记忆 %3，附件 %4）；本地备份：%5")
                            .arg(result.revision)
                            .arg(result.notes)
                            .arg(result.memories)
                            .arg(result.attachments)
                            .arg(result.backupPath));
    refreshAutoSyncTimers();
    if (m_toast)
        m_toast->showMessage(autoTriggered ? QStringLiteral("已自动同步云端更新")
                                           : QStringLiteral("已从云端恢复"));
}

void NoteManager::reloadAfterCloudRestore()
{
    m_lastStoredId.clear();
    const QStringList openIds = m_windows.keys();
    for (const QString &id : openIds)
        closeWindow(id, false);
    for (NoteDockRailHost *rail : m_dockRails) {
        if (!rail)
            continue;
        hideDockRailImmediately(rail);
        rail->deleteLater();
    }
    m_dockRails.clear();

    QString loadError;
    m_notes = m_store->loadAll(&loadError);
    if (!loadError.isEmpty())
        qWarning() << "DNote: restored notes load warning:" << loadError;
    for (Note &note : m_notes) {
        if (!note.inLibrary && !note.hidden && note.dockEdge == DockEdge::None)
            createWindow(note);
    }
    rebuildDockRails();
    updateCounts();
    updateReminders();
    if (m_preferencesWindow)
        m_preferencesWindow->setLibraryNotes(libraryNotes());
    updateMemoryStatus();
}

void NoteManager::handleCommand(const QString &command)
{
    if (command == QLatin1String("new"))
        showNewNoteDialog();
    else if (command == QLatin1String("show-all"))
        showAll();
    else if (command == QLatin1String("hide-all"))
        hideAll();
    else if (command == QLatin1String("toggle"))
        toggleNotes();
    else if (command == QLatin1String("library") || command == QLatin1String("archive"))
        showLibrary();
    else if (command.startsWith(QLatin1String("import-library:")))
        importMarkdownFolderToLibrary(command.mid(QStringLiteral("import-library:").size()));
    else if (command == QLatin1String("preferences"))
        showPreferences();
    else if (command == QLatin1String("recall"))
        showRecall();
    else if (command == QLatin1String("quit"))
        quit();
}
