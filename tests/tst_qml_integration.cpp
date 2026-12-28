#include "DNoteVersion.h"
#include "NoteEditorItem.h"
#include "NoteManager.h"
#include "NoteStore.h"
#include "NoteWindowViewModel.h"
#include "Settings.h"
#include "theme/Theme.h"

#include "QmlAboutDialog.h"
#include "QmlAiResultPopup.h"
#include "QmlAppRuntime.h"
#include "QmlDialogService.h"
#include "QmlDockRail.h"
#include "QmlExportSelectionDialog.h"
#include "QmlLibraryWindow.h"
#include "QmlNewNoteLocationDialog.h"
#include "QmlNoteWindowShell.h"
#include "QmlPreferencesWindow.h"
#include "QmlRecallWindow.h"
#include "QmlReminderPopup.h"
#include "QmlToast.h"
#include "QmlTransferProgressDialog.h"
#include "PreferencesViewModel.h"

#include "ai/AiSelectionStore.h"
#include "app/AppController.h"
#include "controller/AiController.h"
#include "fakecloud.h"
#include "memory/MemoryExtractor.h"
#include "memory/MemoryStore.h"
#include "sync/CloudSnapshotStore.h"
#include "sync/CloudSyncState.h"
#include "update/UpdateService.h"

#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPointer>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUuid>

namespace {

Note makeNote(const QString &, const QString &text)
{
    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.pinned = true;
    note.geometry = QRect(80, 70, 420, 520);
    note.createdAt = QDateTime::currentDateTime();
    note.updatedAt = note.createdAt;
    note.contentHtml = QStringLiteral("<p>%1</p>").arg(text);
    note.plainText = text;
    return note;
}

void settle(int ms = 15)
{
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents();
    if (ms > 0)
        QTest::qWait(ms);
    QCoreApplication::processEvents();
}

QmlNoteWindowShell *visibleWindowFor(NoteManager &manager, const QString &id)
{
    for (QmlNoteWindowShell *window : manager.findChildren<QmlNoteWindowShell *>()) {
        if (window->isVisible() && window->note().id == id)
            return window;
    }
    return nullptr;
}

QmlAppRuntime *qmlRuntimeOf(NoteManager &manager)
{
    return dynamic_cast<QmlAppRuntime *>(manager.uiRuntime());
}

QmlDockRail *visibleDockRailFor(NoteManager &manager)
{
    for (QmlDockRail *rail : manager.findChildren<QmlDockRail *>()) {
        if (rail->isVisible())
            return rail;
    }
    return nullptr;
}

void installNativeDialogProviders(QmlAppRuntime *runtime)
{
    if (!runtime || !runtime->dialogService())
        return;
    QmlDialogService *service = runtime->dialogService();
    if (!service->hasOpenFileProvider()) {
        service->setOpenFileProvider(
            [](const QString &title, const QString &directory, const QString &filter) {
                return QFileDialog::getOpenFileName(nullptr, title, directory, filter);
            });
    }
    if (!service->hasOpenFilesProvider()) {
        service->setOpenFilesProvider(
            [](const QString &title, const QString &directory, const QString &filter) {
                return QFileDialog::getOpenFileNames(nullptr, title, directory, filter);
            });
    }
    if (!service->hasDirectoryProvider()) {
        service->setDirectoryProvider(
            [](const QString &title, const QString &directory) {
                return QFileDialog::getExistingDirectory(nullptr, title, directory);
            });
    }
}

Note noteById(const NoteManager &manager, const QString &id)
{
    for (const Note &note : manager.notes()) {
        if (note.id == id)
            return note;
    }
    return Note();
}

void activateNoteShell(QmlNoteWindowShell *window, bool editing = true)
{
    if (!window)
        return;
    window->show();
    window->raise();
    window->activateWindow();
    if (window->view())
        window->view()->requestActivate();
    settle(30);
    if (editing)
        window->setEditing(true);
    if (window->editor())
        window->editor()->forceActiveFocus(Qt::OtherFocusReason);
    settle(15);
}

void closeNoteWindows()
{
    // QML note windows are children of their NoteManager scope; drain deferred
    // deletes so top-level QQuickViews do not leak between tests.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
}

QString describeErrors(const QStringList &errors)
{
    return errors.join(QStringLiteral("\n"));
}

QObject *findQuickItemRecursive(QQuickItem *item, const QString &name)
{
    if (!item)
        return nullptr;
    if (item->objectName() == name)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QObject *found = findQuickItemRecursive(child, name))
            return found;
    }
    return nullptr;
}

QObject *findQuickObject(QQuickView *view, const QString &name)
{
    if (!view || !view->rootObject())
        return nullptr;
    if (view->rootObject()->objectName() == name)
        return view->rootObject();
    if (auto *rootItem = qobject_cast<QQuickItem *>(view->rootObject())) {
        if (QObject *found = findQuickItemRecursive(rootItem, name))
            return found;
    }
    return view->rootObject()->findChild<QObject *>(name);
}

bool clickQuickObject(QQuickView *view, const QString &name)
{
    auto *item = qobject_cast<QQuickItem *>(findQuickObject(view, name));
    if (!view || !item || !item->isVisible() || item->width() <= 0 || item->height() <= 0)
        return false;
    const QPointF center =
        item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0));
    if (center.x() < 0 || center.y() < 0
        || center.x() >= view->width() || center.y() >= view->height()) {
        return false;
    }
    QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, center.toPoint());
    settle();
    return true;
}

void typeTextIntoView(QQuickView *view, const QString &text)
{
    if (!view)
        return;
    for (const QChar ch : text) {
        QKeyEvent press(QEvent::KeyPress, ch.toUpper().unicode(), Qt::NoModifier,
                        QString(ch));
        QCoreApplication::sendEvent(view, &press);
        QKeyEvent release(QEvent::KeyRelease, ch.toUpper().unicode(), Qt::NoModifier,
                          QString(ch));
        QCoreApplication::sendEvent(view, &release);
    }
    QCoreApplication::processEvents();
}

QTextCursor firstAnchorCursor(NoteEditorItem *editor, QString *href = nullptr)
{
    if (!editor || !editor->document())
        return QTextCursor();
    QTextDocument *document = editor->document();
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        for (int index = 0; index < block.length() - 1; ++index) {
            QTextCursor probe(document);
            probe.setPosition(block.position() + index + 1);
            if (probe.charFormat().isAnchor()) {
                QTextCursor cursor(document);
                cursor.setPosition(block.position() + index);
                if (href)
                    *href = probe.charFormat().anchorHref();
                return cursor;
            }
        }
    }
    return QTextCursor();
}

bool hasAnchorWithHref(NoteEditorItem *editor, const QString &href)
{
    if (!editor || !editor->document())
        return false;
    QTextDocument *document = editor->document();
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        for (int index = 0; index < block.length() - 1; ++index) {
            QTextCursor probe(document);
            probe.setPosition(block.position() + index + 1);
            if (probe.charFormat().isAnchor()
                && probe.charFormat().anchorHref() == href) {
                return true;
            }
        }
    }
    return false;
}

QString cloudStatusMessage(QmlPreferencesWindow *preferences)
{
    if (!preferences || !preferences->view())
        return QString();
    const QVariant modelValue =
        preferences->view()->rootContext()->contextProperty(QStringLiteral("preferencesModel"));
    QObject *model = modelValue.value<QObject *>();
    return model ? model->property("cloudStatusMessage").toString() : QString();
}

PreferencesViewModel *preferencesModel(QmlPreferencesWindow *preferences)
{
    if (!preferences || !preferences->view())
        return nullptr;
    const QVariant modelValue =
        preferences->view()->rootContext()->contextProperty(QStringLiteral("preferencesModel"));
    return qobject_cast<PreferencesViewModel *>(modelValue.value<QObject *>());
}

void writeJsonFile(const QString &path, const QJsonObject &object)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "test: cannot write" << path;
        return;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
    file.close();
}

void writeProviderConfig(const QString &path, quint16 port)
{
    QJsonObject options;
    options.insert(QStringLiteral("baseURL"),
                   QStringLiteral("http://127.0.0.1:%1/v1").arg(port));
    options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
    QJsonObject provider;
    provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
    provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
    provider.insert(QStringLiteral("options"), options);
    provider.insert(QStringLiteral("models"),
                    QJsonObject{{QStringLiteral("model-a"), QJsonObject()}});
    writeJsonFile(path, QJsonObject{
                            {QStringLiteral("provider"),
                             QJsonObject{{QStringLiteral("good"), provider}}}});
}

void writeAiSelection(const QString &path)
{
    AiSelection selection;
    selection.provider = QStringLiteral("good");
    selection.model = QStringLiteral("model-a");
    QString error;
    if (!AiSelectionStore(path).save(selection, &error))
        qWarning() << "test: cannot save AI selection:" << error;
}

QString memorySuccessBody(const QString &content)
{
    return QString::fromUtf8(
        QJsonDocument(QJsonObject{
                          {QStringLiteral("choices"),
                           QJsonArray{QJsonObject{
                               {QStringLiteral("message"),
                                QJsonObject{{QStringLiteral("role"),
                                             QStringLiteral("assistant")},
                                            {QStringLiteral("content"), content}}}}}}})
            .toJson(QJsonDocument::Compact));
}

QByteArray memoryResponseForBody(const QByteArray &requestBody)
{
    const QJsonObject request = QJsonDocument::fromJson(requestBody).object();
    const QJsonArray messages = request.value(QStringLiteral("messages")).toArray();
    const QString userContent = messages.size() > 1
        ? messages.at(1).toObject().value(QStringLiteral("content")).toString()
        : QString();
    const QJsonObject payload = QJsonDocument::fromJson(userContent.toUtf8()).object();
    const QJsonArray notes = payload.value(QStringLiteral("notes")).toArray();
    QJsonArray results;
    for (const QJsonValue &value : notes) {
        const QJsonObject note = value.toObject();
        const QString key = note.value(QStringLiteral("note_id")).toString();
        const QString text = note.value(QStringLiteral("text")).toString();
        QJsonObject memory;
        memory.insert(QStringLiteral("kind"), QStringLiteral("fact"));
        memory.insert(QStringLiteral("title"), QStringLiteral("事实"));
        memory.insert(QStringLiteral("content"),
                      QStringLiteral("内容:") + key + QLatin1Char(':') + text.left(16));
        QJsonObject entry;
        entry.insert(QStringLiteral("note_id"), key);
        entry.insert(QStringLiteral("summary"),
                     QStringLiteral("摘要:") + key + QLatin1Char(':') + text.left(8));
        entry.insert(QStringLiteral("event_time"), QStringLiteral("2026-12-21"));
        entry.insert(QStringLiteral("keywords"), QJsonArray{QStringLiteral("关键词")});
        entry.insert(QStringLiteral("memories"), QJsonArray{memory});
        results.append(entry);
    }
    return memorySuccessBody(
               QString::fromUtf8(
                   QJsonDocument(QJsonObject{{QStringLiteral("notes"), results}})
                       .toJson(QJsonDocument::Compact)))
        .toUtf8();
}

QByteArray updateManifest(const QString &version, const QString &downloadUrl,
                          const QByteArray &bytes, const QString &notes)
{
    const QString sha = QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    QJsonObject package;
    package.insert(QStringLiteral("url"), downloadUrl);
    package.insert(QStringLiteral("size"), static_cast<double>(bytes.size()));
    package.insert(QStringLiteral("sha256"), sha);
    QJsonObject root;
    root.insert(QStringLiteral("version"), version);
    root.insert(QStringLiteral("channel"), QStringLiteral("stable"));
    root.insert(QStringLiteral("platform"), UpdateService::currentPlatform());
    root.insert(QStringLiteral("arch"), UpdateService::currentArch());
    root.insert(QStringLiteral("publishedAt"), QStringLiteral("2026-12-28T10:00:00Z"));
    root.insert(QStringLiteral("mandatory"), false);
    root.insert(QStringLiteral("package"), package);
    root.insert(QStringLiteral("releaseNotes"), notes);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QTextCursor firstImageCursor(QTextDocument *document)
{
    if (!document)
        return QTextCursor();
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().charFormat().isImageFormat()) {
                QTextCursor cursor(document);
                cursor.setPosition(it.fragment().position());
                return cursor;
            }
        }
    }
    return QTextCursor();
}

bool saveTestPng(const QString &path, const QColor &color, const QSize &size = QSize(8, 8))
{
    QImage image(size, QImage::Format_ARGB32);
    image.fill(color);
    return image.save(path);
}

} // namespace

class TestQmlIntegration : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void runtimeRegistersModulesAndCreatesHosts();
    void runtimeCreatesQmlNoteWindowEditorAndOverlays();
    void appControllerAboutUsesRuntime();
    void noteManagerWiresHostsAndOverlays();
    void noteManagerNewNoteDialogAsyncAndReentry();
    void noteManagerDeleteConfirmWarningsAndInfo();
    void noteManagerStaleDeleteConfirmationIsDropped();
    void noteManagerWarnDeleteFailedOnReadOnlyStore();
    void noteManagerExportAndImportAsyncFlows();
    void noteWindowQmlOverlaysAndFileProvider();
    void noteManagerQmlLinkWhitelistAndFindBar();
    void noteWindowAiPopupSignalWiring();
    void noteWindowPopupsHideFocusGuardAndIsolation();
    void noteManagerUsesQmlNoteWindowEditorLifecycle();
    void noteManagerDockRailCollapseExpand();
    void noteManagerDockExpandHideAndShow();
    void noteManagerCloudRestoreConfirmGuard();
    void noteManagerCloudRestoreCancelsDialogsAndValidatesStaleConfirms();
    void noteManagerCloudUploadConflictConfirm();
    void noteManagerAutoCloudSyncUploadsChanges();
    void noteManagerAutoCloudSyncRestoresRemoteWhenClean();
    void noteManagerAutoCloudSyncPausesOnConflict();
    void noteManagerQuitWhileExpanded();
    void noteManagerEmptyStoreAndStaleAttachmentDelete();
    void noteManagerStoreUsesFlushedQmlEditorContent();
    void noteManagerLibraryViewAndRestoreState();
    void noteManagerLibraryFolderImportLocationsAndBrokenImages();
    void noteManagerManualSaveRequestedPersistsEditorAndGeometry();
    void noteManagerStartupMemoryExtractionWiring();
    void noteManagerUpdateFlowAndPreferencesState();
};

void TestQmlIntegration::initTestCase()
{
    QCoreApplication::setApplicationName(QStringLiteral("DNote-Test"));
    QCoreApplication::setApplicationVersion(QStringLiteral(DNOTE_VERSION));
    NoteManager::setDefaultUiRuntimeFactory([](QObject *parent) -> NoteUiRuntime * {
        return new QmlAppRuntime(parent);
    });
}

void TestQmlIntegration::runtimeRegistersModulesAndCreatesHosts()
{
    QmlAppRuntime runtime;
    QVERIFY2(runtime.modulesReady(), qPrintable(describeErrors(runtime.moduleErrors())));
    QVERIFY2(runtime.loadErrors().isEmpty(), qPrintable(describeErrors(runtime.loadErrors())));
    const QStringList expectedModules{
        QStringLiteral("DNote.Ui"),
        QStringLiteral("DNote.Ui.Preferences"),
        QStringLiteral("DNote.Ui.Library"),
        QStringLiteral("DNote.Ui.Overlays"),
        QStringLiteral("DNote.Ui.Dialogs"),
        QStringLiteral("DNote.Ui.Note"),
    };
    for (const QString &uri : expectedModules)
        QVERIFY2(runtime.registeredModules().contains(uri), qPrintable(uri));
    QVERIFY(runtime.dialogService());
    QVERIFY2(runtime.dialogService()->loadErrors().isEmpty(),
             qPrintable(describeErrors(runtime.dialogService()->loadErrors())));

    QSignalSpy hostSpy(&runtime, &QmlAppRuntime::hostCreated);
    auto *preferences = runtime.createPreferencesWindow(&runtime);
    auto *recall = runtime.createRecallWindow(&runtime);
    auto *toast = runtime.createToast(&runtime);
    auto *embeddedLibrary = runtime.createLibraryWindow(true, &runtime);
    auto *libraryWindow = runtime.createLibraryWindow(false, &runtime);
    auto *importProgress =
        runtime.createImportProgressDialog(QStringList{QStringLiteral("a.md")}, &runtime);
    auto *exportProgress =
        runtime.createExportProgressDialog(QStringList{QStringLiteral("b.md")}, &runtime);
    auto *locationDialog = runtime.createNewNoteLocationDialog({}, &runtime);
    auto *exportDialog = runtime.createExportSelectionDialog({}, &runtime);
    auto *aiPopup = runtime.createAiResultPopup(&runtime);
    auto *reminderPopup = runtime.createReminderPopup(&runtime);
    auto *about = runtime.aboutDialog();

    QVERIFY(preferences && recall && toast && embeddedLibrary && libraryWindow && importProgress
            && exportProgress && locationDialog && exportDialog && aiPopup && reminderPopup
            && about);
    QVERIFY2(preferences->loadErrors().isEmpty(),
             qPrintable(describeErrors(preferences->loadErrors())));
    QVERIFY2(recall->loadErrors().isEmpty(), qPrintable(describeErrors(recall->loadErrors())));
    QVERIFY2(toast->loadErrors().isEmpty(), qPrintable(describeErrors(toast->loadErrors())));
    QVERIFY2(embeddedLibrary->loadErrors().isEmpty(),
             qPrintable(describeErrors(embeddedLibrary->loadErrors())));
    QVERIFY2(libraryWindow->loadErrors().isEmpty(),
             qPrintable(describeErrors(libraryWindow->loadErrors())));
    QVERIFY2(importProgress->loadErrors().isEmpty(),
             qPrintable(describeErrors(importProgress->loadErrors())));
    QVERIFY2(exportProgress->loadErrors().isEmpty(),
             qPrintable(describeErrors(exportProgress->loadErrors())));
    QVERIFY2(locationDialog->loadErrors().isEmpty(),
             qPrintable(describeErrors(locationDialog->loadErrors())));
    QVERIFY2(exportDialog->loadErrors().isEmpty(),
             qPrintable(describeErrors(exportDialog->loadErrors())));
    QVERIFY2(aiPopup->loadErrors().isEmpty(), qPrintable(describeErrors(aiPopup->loadErrors())));
    QVERIFY2(reminderPopup->loadErrors().isEmpty(),
             qPrintable(describeErrors(reminderPopup->loadErrors())));
    QVERIFY2(about->loadErrors().isEmpty(), qPrintable(describeErrors(about->loadErrors())));

    QCOMPARE(hostSpy.count(), 12);
    QCOMPARE(runtime.createdHostCount(), 13);
    QVERIFY2(runtime.loadErrors().isEmpty(), qPrintable(describeErrors(runtime.loadErrors())));

    QmlDialogService *service = runtime.dialogService();
    QVERIFY(!service->hasOpenFileProvider());
    QVERIFY(!service->hasOpenFilesProvider());
    QVERIFY(!service->hasDirectoryProvider());
    QString defaultSingle;
    service->selectOpenFile(QStringLiteral("single"), QString(), QString(),
                            [&defaultSingle](const QString &file) { defaultSingle = file; });
    QVERIFY(defaultSingle.isEmpty());
    service->setOpenFileProvider(
        [](const QString &title, const QString &directory, const QString &filter) {
            Q_UNUSED(directory);
            Q_UNUSED(filter);
            return QStringLiteral("/provider/") + title + QStringLiteral(".png");
        });
    service->setOpenFilesProvider(
        [](const QString &title, const QString &directory, const QString &filter) {
            Q_UNUSED(directory);
            Q_UNUSED(filter);
            return QStringList{QStringLiteral("/provider/") + title + QStringLiteral(".md")};
        });
    service->setDirectoryProvider([](const QString &title, const QString &directory) {
        Q_UNUSED(directory);
        return QStringLiteral("/provider/") + title;
    });
    QVERIFY(service->hasOpenFileProvider());
    QVERIFY(service->hasOpenFilesProvider());
    QVERIFY(service->hasDirectoryProvider());
    QString singleFile;
    service->selectOpenFile(QStringLiteral("single"), QString(), QString(),
                            [&singleFile](const QString &file) { singleFile = file; });
    QCOMPARE(singleFile, QStringLiteral("/provider/single.png"));
    QStringList files;
    service->selectOpenFiles(QStringLiteral("open"), QString(), QString(),
                             [&files](const QStringList &selected) { files = selected; });
    QCOMPARE(files, QStringList{QStringLiteral("/provider/open.md")});
    QString directory;
    service->selectDirectory(QStringLiteral("dir"), QString(),
                             [&directory](const QString &selected) { directory = selected; });
    QCOMPARE(directory, QStringLiteral("/provider/dir"));

    // Repeated module registration is idempotent and preserves observed host errors.
    QVERIFY(runtime.registerModules());
    QVERIFY(runtime.modulesReady());
    QVERIFY(runtime.moduleErrors().isEmpty());
    QVERIFY(runtime.loadErrors().isEmpty());
    QCOMPARE(runtime.registeredModules(), expectedModules);

    about->open();
    QCoreApplication::processEvents();
    QVERIFY(about->isOpen());
    about->requestClose();
    QVERIFY(!about->isOpen());
}

void TestQmlIntegration::runtimeCreatesQmlNoteWindowEditorAndOverlays()
{
    QmlAppRuntime runtime;
    QVERIFY(runtime.modulesReady());
    const int baselineHosts = runtime.createdHostCount();
    QSignalSpy hostSpy(&runtime, &QmlAppRuntime::hostCreated);

    const Note note = makeNote(QStringLiteral("runtime-note"), QStringLiteral("runtime body"));
    QmlNoteWindowShell *shell = runtime.createNoteWindow(note, &runtime);
    QVERIFY(shell);
    QCOMPARE(runtime.createdNoteWindowCount(), 1);
    QCOMPARE(runtime.createdHostCount(), baselineHosts + 1);
    QCOMPARE(hostSpy.count(), 1);
    QCOMPARE(hostSpy.first().at(0).value<QObject *>(), shell);
    NoteEditorItem *editor = shell->editor();
    QVERIFY(editor);
    QVERIFY(editor->toPlainText().contains(QStringLiteral("runtime body")));
    QVERIFY2(shell->loadErrors().isEmpty(), qPrintable(describeErrors(shell->loadErrors())));
    QVERIFY2(shell->warnings().isEmpty(), qPrintable(describeErrors(shell->warnings())));
    QVERIFY(runtime.noteWindowErrors().isEmpty());
    QVERIFY2(runtime.loadErrors().isEmpty(), qPrintable(describeErrors(runtime.loadErrors())));

    // Real NoteEditorItem formatting, snapshot, geometry and pinned state.
    shell->show();
    QVERIFY(shell->isVisible());
    settle();
    shell->setEditing(true);
    settle();
    QVERIFY(!editor->isReadOnly());
    editor->selectAll();
    editor->toggleBold();
    QVERIFY(editor->noteHtml().contains(QStringLiteral("font-weight:700")));
    const Note formatted = shell->snapshot();
    QCOMPARE(formatted.plainText, QStringLiteral("runtime body"));
    QVERIFY(formatted.contentHtml.contains(QStringLiteral("font-weight:700")));

    const QRect target(120, 140, 480, 560);
    shell->setGeometry(target);
    QCOMPARE(shell->geometry(), target);
    shell->model()->setPinned(false);
    QVERIFY(!shell->platformPinned());
    shell->model()->setPinned(true);
    QVERIFY(shell->platformPinned());

    shell->move(QPoint(-5000, -5000));
    shell->ensureOnScreen();
    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    QVERIFY(screen->availableGeometry().intersects(shell->geometry()));
    shell->hide();
    QVERIFY(!shell->isVisible());

    QmlDockRail *rail = runtime.createDockRail(DockEdge::Left, QString(), &runtime);
    QVERIFY(rail);
    QCOMPARE(rail->edge(), DockEdge::Left);
    QVERIFY2(rail->loadErrors().isEmpty(), qPrintable(describeErrors(rail->loadErrors())));
    rail->setAnimationsEnabled(false);
    QmlDockTab tab;
    tab.id = QStringLiteral("tab-1");
    tab.title = QStringLiteral("标题");
    tab.preview = QStringLiteral("预览内容");
    tab.paper = QColor(QStringLiteral("#FFF3C4"));
    tab.ink = QColor(QStringLiteral("#2B2B2B"));
    rail->setTabs({tab});
    QCOMPARE(rail->tabs().size(), 1);
    rail->setGeometry(QRect(0, 100, 23, 80));
    QCOMPARE(rail->tabGlobalRect(tab.id).size(), QSize(17, 28));
    rail->show();
    QVERIFY(rail->isVisible());
    QSignalSpy expandSpy(rail, &QmlDockRail::expandRequested);
    rail->pointerPressed(10, 10, Qt::LeftButton);
    rail->pointerReleased(10, 10, Qt::LeftButton);
    QCOMPARE(expandSpy.count(), 1);
    QCOMPARE(expandSpy.first().at(0).toString(), tab.id);
    rail->hideImmediately();
    QVERIFY(!rail->isVisible());

    QCOMPARE(runtime.createdHostCount(), baselineHosts + 2);
    QVERIFY2(runtime.loadErrors().isEmpty(), qPrintable(describeErrors(runtime.loadErrors())));
}

void TestQmlIntegration::appControllerAboutUsesRuntime()
{
    AppController controller;
    QmlAppRuntime *runtime = controller.qmlRuntime();
    QVERIFY(runtime);
    QVERIFY2(runtime->loadErrors().isEmpty(), qPrintable(describeErrors(runtime->loadErrors())));
    const int before = runtime->createdHostCount();
    QCOMPARE(before, 1);

    controller.showAbout();
    QCoreApplication::processEvents();
    QmlAboutDialog *about = runtime->aboutDialog();
    QVERIFY(about);
    QVERIFY(about->isOpen());
    QVERIFY(about->view() && about->view()->isVisible());
    QCOMPARE(about->titleText(), QStringLiteral("关于 DNote"));
    QCOMPARE(about->headingText(), QStringLiteral("DNote %1").arg(DNOTE_VERSION));
    QVERIFY2(about->loadErrors().isEmpty(), qPrintable(describeErrors(about->loadErrors())));
    QCOMPARE(runtime->createdHostCount(), before + 1);

    about->requestClose();
    QCoreApplication::processEvents();
    QVERIFY(!about->isOpen());
    QVERIFY(!about->view()->isVisible());

    controller.showAbout();
    QCoreApplication::processEvents();
    QVERIFY(about->isOpen());
    QVERIFY(runtime->aboutDialog() == about);
}

void TestQmlIntegration::noteManagerWiresHostsAndOverlays()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("wire-note"), QStringLiteral("你好"));
    QVERIFY(store.save(note));

    {
        NoteManager manager(&store, &settings);
        QmlAppRuntime *runtime = qmlRuntimeOf(manager);
        QVERIFY(runtime);
        QVERIFY(runtime->modulesReady());
        QVERIFY2(runtime->loadErrors().isEmpty(),
                 qPrintable(describeErrors(runtime->loadErrors())));
        QVERIFY(runtime->dialogService());
        installNativeDialogProviders(runtime);
        QVERIFY(runtime->dialogService()->hasOpenFileProvider());
        QVERIFY(runtime->dialogService()->hasOpenFilesProvider());
        QVERIFY(runtime->dialogService()->hasDirectoryProvider());
        QSignalSpy hostSpy(runtime, &QmlAppRuntime::hostCreated);

        manager.load();
        QmlToast *toast = manager.findChild<QmlToast *>();
        QVERIFY(toast);
        QVERIFY2(toast->loadErrors().isEmpty(), qPrintable(describeErrors(toast->loadErrors())));
        QCOMPARE(manager.findChildren<QmlToast *>().size(), 1);

        QmlNoteWindowShell *window = visibleWindowFor(manager, note.id);
        QVERIFY(window);
        QVERIFY(window->editor());
        QVERIFY(window->editor()->toPlainText().contains(QStringLiteral("你好")));
        QCOMPARE(runtime->createdNoteWindowCount(), 1);
        QmlAiResultPopup *aiPopup = window->aiPopup();
        QVERIFY(aiPopup);
        QVERIFY2(aiPopup->loadErrors().isEmpty(),
                 qPrintable(describeErrors(aiPopup->loadErrors())));
        window->showReminderPopup();
        QCoreApplication::processEvents();
        QmlReminderPopup *reminder = window->reminderPopup();
        QVERIFY(reminder);
        QVERIFY2(reminder->loadErrors().isEmpty(),
                 qPrintable(describeErrors(reminder->loadErrors())));
        QVERIFY(reminder->view() && reminder->view()->isVisible());
        reminder->dismiss();
        QCoreApplication::processEvents();
        QVERIFY2(runtime->loadErrors().isEmpty(),
                 qPrintable(describeErrors(runtime->loadErrors())));

        manager.storeNote(note.id);
        QCOMPARE(toast->message(), QStringLiteral("便签已入库"));
        QVERIFY(toast->view()->isVisible());
        QVERIFY(manager.notes().first().inLibrary);
        QVERIFY(!visibleWindowFor(manager, note.id));
        toast->triggerUndo();
        QCoreApplication::processEvents();
        QVERIFY(!manager.notes().first().inLibrary);
        QmlNoteWindowShell *restored = visibleWindowFor(manager, note.id);
        QVERIFY(restored);
        QVERIFY(restored->editor());
        QCOMPARE(runtime->createdNoteWindowCount(), 2);

        // The QML shell store signal is wired back to NoteManager::storeNote.
        restored->model()->requestStore();
        QCoreApplication::processEvents();
        QVERIFY(manager.notes().first().inLibrary);
        QVERIFY(!visibleWindowFor(manager, note.id));
        toast->triggerUndo();
        QCoreApplication::processEvents();
        QVERIFY(!manager.notes().first().inLibrary);
        QVERIFY(visibleWindowFor(manager, note.id));

        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QVERIFY(preferences->isVisible());
        QVERIFY2(preferences->loadErrors().isEmpty(),
                 qPrintable(describeErrors(preferences->loadErrors())));
        QCOMPARE(preferences->windowTitle(), QStringLiteral("功能中心"));
        QVERIFY(preferences->libraryModel());
        manager.showPreferences();
        QCOMPARE(manager.findChildren<QmlPreferencesWindow *>().size(), 1);
        manager.showLibrary();
        QVERIFY(preferences->isVisible());

        manager.showRecall();
        QmlRecallWindow *recall = manager.findChild<QmlRecallWindow *>();
        QVERIFY(recall);
        QVERIFY(recall->view() && recall->view()->isVisible());
        QVERIFY2(recall->loadErrors().isEmpty(),
                 qPrintable(describeErrors(recall->loadErrors())));
        manager.showRecall();
        QCOMPARE(manager.findChildren<QmlRecallWindow *>().size(), 1);

        QVERIFY(hostSpy.count() > 0);
        QVERIFY2(runtime->loadErrors().isEmpty(),
                 qPrintable(describeErrors(runtime->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerNewNoteDialogAsyncAndReentry()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);

    {
        NoteManager manager(&store, &settings);
        manager.load();
        const int baseline = manager.notes().size();

        manager.showNewNoteDialog(NoteColor::Blue);
        QmlNewNoteLocationDialog *dialog = manager.findChild<QmlNewNoteLocationDialog *>();
        QVERIFY(dialog);
        QVERIFY(dialog->view() && dialog->view()->isVisible());
        QVERIFY2(dialog->loadErrors().isEmpty(),
                 qPrintable(describeErrors(dialog->loadErrors())));

        manager.showNewNoteDialog(NoteColor::Mint);
        QCOMPARE(manager.findChildren<QmlNewNoteLocationDialog *>().size(), 1);

        dialog->setInputText(QStringLiteral("学习/英语"));
        dialog->submit();
        QCoreApplication::processEvents();
        QVERIFY(dialog->promptVisible());
        QCOMPARE(dialog->promptKind(), QStringLiteral("question"));
        dialog->confirmMissing(true);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QCOMPARE(manager.notes().size(), baseline + 1);
        QCOMPARE(manager.notes().last().location, QStringLiteral("学习/英语"));
        QCOMPARE(manager.notes().last().color, NoteColor::Blue);
        QVERIFY(manager.findChildren<QmlNewNoteLocationDialog *>().isEmpty());
        const QString createdId = manager.notes().last().id;
        QmlNoteWindowShell *createdWindow = visibleWindowFor(manager, createdId);
        QVERIFY(createdWindow);
        QVERIFY(createdWindow->editor());
        QVERIFY(createdWindow->isEditing());

        manager.showNewNoteDialog(NoteColor::Pink);
        auto *cancelDialog = manager.findChild<QmlNewNoteLocationDialog *>();
        QVERIFY(cancelDialog);
        QVERIFY(cancelDialog->view() && cancelDialog->view()->isVisible());
        const int beforeCancel = manager.notes().size();
        cancelDialog->cancel();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QCOMPARE(manager.notes().size(), beforeCancel);
        QVERIFY(manager.findChildren<QmlNewNoteLocationDialog *>().isEmpty());

        // The guard is reset after cancel, so a new dialog can be opened.
        manager.showNewNoteDialog(NoteColor::Mint);
        auto *again = manager.findChild<QmlNewNoteLocationDialog *>();
        QVERIFY(again);
        again->cancel();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerDeleteConfirmWarningsAndInfo()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note doomed = makeNote(QStringLiteral("delete-me"), QStringLiteral("待删除内容"));
    const Note kept = makeNote(QStringLiteral("keep-me"), QStringLiteral("保留内容"));
    QVERIFY(store.save(doomed));
    QVERIFY(store.save(kept));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);

        preferences->libraryDeleteRequested(doomed.id);
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("confirm"));
        QCOMPARE(service->title(), QStringLiteral("删除便签"));
        QCOMPARE(service->message(), QStringLiteral("删除后无法恢复，确定删除这张便签吗？"));
        QVERIFY(service->view() && service->view()->isVisible());
        const int requestId = service->activeRequestId();

        // Re-triggering the same delete must not queue a second confirmation.
        preferences->libraryDeleteRequested(doomed.id);
        QCoreApplication::processEvents();
        QCOMPARE(service->activeRequestId(), requestId);
        QCOMPARE(manager.notes().size(), 2);

        service->accept();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QCOMPARE(manager.notes().size(), 1);
        QCOMPARE(store.loadAll().size(), 1);
        QCOMPARE(store.loadAll().first().id, kept.id);

        // Cancelling keeps the note and resets the guard.
        preferences->libraryDeleteRequested(kept.id);
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        service->cancel();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QCOMPARE(manager.notes().size(), 1);
        QCOMPARE(store.loadAll().size(), 1);

        preferences->libraryDeleteRequested(kept.id);
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        service->cancel();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());

        // Warning path: importing a missing folder uses QmlDialogService.
        const QString missing = directory.path() + QStringLiteral("/missing-folder");
        manager.importMarkdownFolderToLibrary(missing);
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("warning"));
        QCOMPARE(service->title(), QStringLiteral("导入失败"));
        QVERIFY(service->message().contains(missing));
        service->accept();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());

        // Information path: exporting with no notes uses QmlDialogService.
        for (const Note &note : manager.notes())
            QVERIFY(manager.deleteNotePermanently(note.id));
        QCOMPARE(manager.notes().size(), 0);
        manager.showExportMarkdownDialog();
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("information"));
        QCOMPARE(service->title(), QStringLiteral("导出便签"));
        QCOMPARE(service->message(), QStringLiteral("当前没有可导出的便签。"));
        service->accept();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerStaleDeleteConfirmationIsDropped()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("stale-delete"), QStringLiteral("待删除"));
    QVERIFY(store.save(note));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);

        preferences->libraryDeleteRequested(note.id);
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("confirm"));
        QCOMPARE(service->title(), QStringLiteral("删除便签"));

        // The target disappears while the non-modal confirmation is open.
        QVERIFY(manager.deleteNotePermanently(note.id));
        QVERIFY(manager.notes().isEmpty());
        QVERIFY(service->active());

        // Accepting the stale confirmation must be dropped silently: no
        // second delete failure warning or follow-up dialog is queued.
        service->accept();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QVERIFY(manager.notes().isEmpty());
        QVERIFY(store.loadAll().isEmpty());
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerWarnDeleteFailedOnReadOnlyStore()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    Note empty;
    empty.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    empty.createdAt = QDateTime::currentDateTime();
    empty.updatedAt = empty.createdAt;
    QVERIFY(store.save(empty));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);

        const QString dbPath = store.databasePath();
        QVERIFY(QFile::rename(dbPath, dbPath + QStringLiteral(".bak")));
        QVERIFY(QDir().mkpath(dbPath));

        preferences->libraryDeleteRequested(empty.id);
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("warning"));
        QCOMPARE(service->title(), QStringLiteral("删除失败"));
        QCOMPARE(service->message(),
                 QStringLiteral("便签文件无法删除，请检查磁盘权限或空间。"));
        QCOMPARE(manager.notes().size(), 1);

        service->accept();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QCOMPARE(manager.notes().size(), 1);
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerExportAndImportAsyncFlows()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note first = makeNote(QStringLiteral("export-a"), QStringLiteral("exportA content"));
    const Note second = makeNote(QStringLiteral("export-b"), QStringLiteral("exportB content"));
    QVERIFY(store.save(first));
    QVERIFY(store.save(second));

    QString exportDir = directory.path() + QStringLiteral("/export-out");
    QString folderDir;
    QStringList openFilesResult;
    QStringList openFileTitles;
    QStringList directoryTitles;

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);
        service->setDirectoryProvider(
            [&](const QString &title, const QString &directory) {
                Q_UNUSED(directory);
                directoryTitles.append(title);
                if (title == QStringLiteral("选择 Markdown 导出目录"))
                    return exportDir;
                if (title == QStringLiteral("导入文件夹到便签库"))
                    return folderDir;
                return QString();
            });
        service->setOpenFilesProvider(
            [&](const QString &title, const QString &directory, const QString &filter) {
                Q_UNUSED(directory);
                Q_UNUSED(filter);
                openFileTitles.append(title);
                return openFilesResult;
            });

        manager.showExportMarkdownDialog();
        QmlExportSelectionDialog *selection = manager.findChild<QmlExportSelectionDialog *>();
        QVERIFY(selection);
        QVERIFY(selection->view() && selection->view()->isVisible());
        QVERIFY2(selection->loadErrors().isEmpty(),
                 qPrintable(describeErrors(selection->loadErrors())));
        QCOMPARE(selection->rowCount(), 2);
        manager.showExportMarkdownDialog();
        QCOMPARE(manager.findChildren<QmlExportSelectionDialog *>().size(), 1);

        selection->selectAllNotes(true);
        selection->requestExport();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QVERIFY(manager.findChildren<QmlExportSelectionDialog *>().isEmpty());

        QmlTransferProgressDialog *transfer =
            manager.findChild<QmlTransferProgressDialog *>();
        QVERIFY(transfer);
        QVERIFY2(transfer->loadErrors().isEmpty(),
                 qPrintable(describeErrors(transfer->loadErrors())));
        QCOMPARE(transfer->kind(), QmlTransferProgressDialog::Kind::Export);
        QCOMPARE(transfer->count(), 2);
        QTRY_VERIFY_WITH_TIMEOUT(transfer->isFinished(), 5000);
        QCOMPARE(transfer->successCount(), 2);
        QCOMPARE(transfer->failureCount(), 0);
        QVERIFY(transfer->isViewButtonVisible());
        QCOMPARE(directoryTitles.last(), QStringLiteral("选择 Markdown 导出目录"));
        QCOMPARE(QDir(exportDir).entryList({QStringLiteral("*.md")}, QDir::Files).size(), 2);
        transfer->requestClose();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QVERIFY(manager.findChildren<QmlTransferProgressDialog *>().isEmpty());

        // Import explicit markdown files through the injected provider.
        const QString importPath = directory.path() + QStringLiteral("/import-a.md");
        QFile importFile(importPath);
        QVERIFY(importFile.open(QIODevice::WriteOnly));
        importFile.write("# Imported\n\nimport body\n");
        importFile.close();
        openFilesResult = QStringList{importPath};
        const int beforeImport = manager.notes().size();
        manager.showImportMarkdownDialog();
        QCoreApplication::processEvents();
        QCOMPARE(openFileTitles.last(), QStringLiteral("导入 Markdown"));
        QmlTransferProgressDialog *importTransfer =
            manager.findChild<QmlTransferProgressDialog *>();
        QVERIFY(importTransfer);
        QCOMPARE(importTransfer->kind(), QmlTransferProgressDialog::Kind::Import);
        QTRY_VERIFY_WITH_TIMEOUT(importTransfer->isFinished(), 5000);
        QCOMPARE(importTransfer->successCount(), 1);
        QCOMPARE(manager.notes().size(), beforeImport + 1);
        bool importedFound = false;
        for (const Note &note : manager.notes()) {
            if (note.id != first.id && note.id != second.id && !note.inLibrary
                && note.plainText.contains(QStringLiteral("import body"))) {
                importedFound = true;
                break;
            }
        }
        QVERIFY(importedFound);
        importTransfer->requestClose();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QVERIFY(manager.findChildren<QmlTransferProgressDialog *>().isEmpty());

        // Import a folder into the library through the directory provider.
        folderDir = directory.path() + QStringLiteral("/library-folder");
        QVERIFY(QDir().mkpath(folderDir + QStringLiteral("/English")));
        QFile folderFile(folderDir + QStringLiteral("/English/study.md"));
        QVERIFY(folderFile.open(QIODevice::WriteOnly));
        folderFile.write("# Study\n\nlibrary folder body\n");
        folderFile.close();
        manager.showImportLibraryFolderDialog();
        QCoreApplication::processEvents();
        QCOMPARE(directoryTitles.last(), QStringLiteral("导入文件夹到便签库"));
        QmlTransferProgressDialog *folderTransfer =
            manager.findChild<QmlTransferProgressDialog *>();
        QVERIFY(folderTransfer);
        QTRY_VERIFY_WITH_TIMEOUT(folderTransfer->isFinished(), 5000);
        QCOMPARE(folderTransfer->successCount(), 1);
        bool libraryFound = false;
        for (const Note &note : manager.notes()) {
            if (note.inLibrary && note.location == QStringLiteral("English")
                && note.plainText.contains(QStringLiteral("library folder body"))) {
                libraryFound = true;
                break;
            }
        }
        QVERIFY(libraryFound);
        folderTransfer->requestClose();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QVERIFY(manager.findChildren<QmlTransferProgressDialog *>().isEmpty());
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteWindowQmlOverlaysAndFileProvider()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    settings.setDefaultFontFamily(QStringLiteral("WenQuanYi Micro Hei"));
    settings.setAiTranslateShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+T")));
    settings.setAiExplainShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+E")));
    const Note note = makeNote(QStringLiteral("overlay-note"), QStringLiteral("hello world"));
    QVERIFY(store.save(note));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlNoteWindowShell *window = visibleWindowFor(manager, note.id);
        QVERIFY(window);
        NoteEditorItem *editor = window->editor();
        QVERIFY(editor);
        QVERIFY(editor->toPlainText().contains(QStringLiteral("hello world")));
        QCOMPARE(window->model()->defaultFontFamily(), QStringLiteral("WenQuanYi Micro Hei"));

        QmlAiResultPopup *popup = window->aiPopup();
        QVERIFY(popup);
        QVERIFY2(popup->loadErrors().isEmpty(), qPrintable(describeErrors(popup->loadErrors())));

        activateNoteShell(window);
        QTRY_VERIFY_WITH_TIMEOUT(window->view()->isActive(), 1000);
        window->setEditing(true);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        QVERIFY(window->isEditing());
        QTextCursor emptyCursor(editor->document());
        emptyCursor.setPosition(0);
        emptyCursor.clearSelection();
        editor->setTextCursor(emptyCursor);
        QTest::keyClick(window->view(), Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
        settle();
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 1000);
        QVERIFY(popup->contentText().contains(QStringLiteral("请先选中")));
        popup->requestCancel();
        settle(30);
        QVERIFY(!popup->isVisible());
        QVERIFY(window->isEditing());

        // Reminder geometry, transient parent, exact target, clear, close and Esc.
        window->showReminderPopup();
        settle();
        QmlReminderPopup *reminder = window->reminderPopup();
        QVERIFY(reminder);
        QVERIFY2(reminder->loadErrors().isEmpty(),
                 qPrintable(describeErrors(reminder->loadErrors())));
        QVERIFY(reminder->view() && reminder->view()->isVisible());
        const QRect anchor = window->frameGeometry();
        QCOMPARE(reminder->view()->geometry(),
                 QRect(anchor.x() + anchor.width() - 16 - 360, anchor.y() + 60 + 4, 360, 204));
        QCOMPARE(reminder->view()->transientParent(), window->view());

        const QDateTime target(QDate::currentDate().addDays(2), QTime(10, 30));
        QSignalSpy reminderSpy(window, &QmlNoteWindowShell::reminderChanged);
        reminder->setReminder(target);
        reminder->confirm();
        settle();
        QCOMPARE(reminderSpy.count(), 1);
        QCOMPARE(reminderSpy.first().at(0).toString(), note.id);
        QCOMPARE(reminderSpy.first().at(1).toDateTime(), target);
        QVERIFY(!reminder->view()->isVisible());
        window->flushSave();
        QList<Note> saved = store.loadAll();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.first().reminderAt, target);

        // Clear path.
        window->showReminderPopup();
        settle();
        QVERIFY(reminder->view()->isVisible());
        reminderSpy.clear();
        reminder->clearReminder();
        settle();
        QCOMPARE(reminderSpy.count(), 1);
        QVERIFY(!reminderSpy.first().at(1).toDateTime().isValid());
        QVERIFY(!reminder->view()->isVisible());
        window->flushSave();
        saved = store.loadAll();
        QVERIFY(!saved.first().reminderAt.isValid());

        // Close button and Esc paths emit dismissed once.
        QSignalSpy dismissedSpy(reminder, &QmlReminderPopup::dismissed);
        window->showReminderPopup();
        settle();
        QVERIFY(reminder->view()->isVisible());
        QVERIFY(clickQuickObject(reminder->view(), QStringLiteral("reminderCloseButton")));
        settle();
        QCOMPARE(dismissedSpy.count(), 1);
        QVERIFY(!reminder->view()->isVisible());

        window->showReminderPopup();
        settle();
        QVERIFY(reminder->view()->isVisible());
        QTest::keyClick(reminder->view(), Qt::Key_Escape);
        settle();
        QCOMPARE(dismissedSpy.count(), 2);
        QVERIFY(!reminder->view()->isVisible());

        // Hiding the note while the reminder is not visible must not emit an
        // extra dismissed, while hiding it with a visible popup closes it once.
        window->hide();
        settle();
        QCOMPARE(dismissedSpy.count(), 2);
        activateNoteShell(window);
        window->showReminderPopup();
        settle();
        QVERIFY(reminder->view()->isVisible());
        window->hide();
        settle();
        QVERIFY(!reminder->view()->isVisible());
        QCOMPARE(dismissedSpy.count(), 3);
        window->hide();
        settle();
        QCOMPARE(dismissedSpy.count(), 3);

        activateNoteShell(window);
        QVERIFY(window->isVisible());

        // Multi-select insertion uses the multi-file provider.
        const QString pngPath = directory.path() + QStringLiteral("/pic.png");
        const QString replacementPath =
            directory.path() + QStringLiteral("/replacement.png");
        QVERIFY(saveTestPng(pngPath, Qt::red, QSize(64, 64)));
        QVERIFY(saveTestPng(replacementPath, Qt::blue, QSize(64, 64)));
        QString requestedMultiTitle;
        int multiProviderCalls = 0;
        int singleProviderCalls = 0;
        QString requestedSingleTitle;
        qmlRuntimeOf(manager)->dialogService()->setOpenFilesProvider(
            [&](const QString &title, const QString &directoryPath, const QString &filter) {
                Q_UNUSED(directoryPath);
                Q_UNUSED(filter);
                ++multiProviderCalls;
                requestedMultiTitle = title;
                return QStringList{pngPath};
            });
        qmlRuntimeOf(manager)->dialogService()->setOpenFileProvider(
            [&](const QString &title, const QString &directoryPath, const QString &filter) {
                Q_UNUSED(directoryPath);
                Q_UNUSED(filter);
                ++singleProviderCalls;
                requestedSingleTitle = title;
                return replacementPath;
            });
        window->model()->triggerAction(int(NoteWindowViewModel::Action::Image));
        settle();
        QCOMPARE(requestedMultiTitle, QStringLiteral("插入图片"));
        QCOMPARE(multiProviderCalls, 1);
        QCOMPARE(singleProviderCalls, 0);
        window->flushSave();
        settle();
        QList<Note> afterImage = store.loadAll();
        QCOMPARE(afterImage.size(), 1);
        QCOMPARE(afterImage.first().attachments.size(), 1);
        const QString insertedAttachment = afterImage.first().attachments.first();
        QVERIFY(QFile::exists(insertedAttachment));
        QVERIFY(afterImage.first().contentHtml.contains(QStringLiteral("<img")));
        QVERIFY2(editor->noteHtml().contains(QStringLiteral("<img")),
                 qPrintable(editor->noteHtml()));

        // Replacement uses the single-file provider through the real QML
        // right-click context menu image entry on the NoteManager window.
        QTextCursor imageCursor = firstImageCursor(editor->document());
        QVERIFY(!imageCursor.isNull());
        QRectF imageRect = editor->imageRectAt(imageCursor);
        QVERIFY(imageRect.isValid());
        QVERIFY(editor->selectImageAt(imageRect.center()));
        QVERIFY(editor->hasSelectedImage());
        settle(30);
        const QPoint imageScene = editor->mapToScene(imageRect.center()).toPoint();
        QTest::mouseClick(window->view(), Qt::RightButton, Qt::NoModifier, imageScene);
        settle(30);
        auto *contextMenu = qobject_cast<QQuickItem *>(
            findQuickObject(window->view(), QStringLiteral("noteContextMenu")));
        auto *imageSection = qobject_cast<QQuickItem *>(
            findQuickObject(window->view(), QStringLiteral("noteContextImageSection")));
        QVERIFY(contextMenu && imageSection);
        QVERIFY(contextMenu->isVisible());
        QVERIFY(imageSection->isVisible());
        QVERIFY(findQuickObject(window->view(),
                                QStringLiteral("noteContextImageReplaceButton")));
        QVERIFY(clickQuickObject(window->view(),
                                 QStringLiteral("noteContextImageReplaceButton")));
        settle(30);
        QVERIFY(!contextMenu->isVisible());
        QCOMPARE(requestedSingleTitle, QStringLiteral("替换图片"));
        QCOMPARE(singleProviderCalls, 1);
        QCOMPARE(multiProviderCalls, 1);
        window->flushSave();
        settle();
        const QList<Note> afterReplace = store.loadAll();
        QCOMPARE(afterReplace.size(), 1);
        QCOMPARE(afterReplace.first().attachments.size(), 2);
        QString replacementAttachment;
        for (const QString &path : afterReplace.first().attachments) {
            if (path != insertedAttachment)
                replacementAttachment = path;
        }
        QVERIFY(!replacementAttachment.isEmpty());
        QVERIFY(QFile::exists(replacementAttachment));
        QVERIFY2(afterReplace.first().contentHtml.contains(
                     QUrl::fromLocalFile(replacementAttachment).toString()),
                 qPrintable(QStringLiteral("html=%1 editorHtml=%2 inserted=%3 replacement=%4")
                                .arg(afterReplace.first().contentHtml,
                                     editor->noteHtml(),
                                     insertedAttachment, replacementAttachment)));
        QVERIFY2(window->loadErrors().isEmpty(), qPrintable(describeErrors(window->loadErrors())));
        QVERIFY2(window->warnings().isEmpty(), qPrintable(describeErrors(window->warnings())));
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerQmlLinkWhitelistAndFindBar()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    Note note = makeNote(QStringLiteral("find-link-note"),
                         QStringLiteral("alpha beta alpha\ngamma alpha"));
    note.contentHtml = QStringLiteral("<p>alpha beta alpha</p><p>gamma alpha</p>");
    QVERIFY(store.save(note));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlNoteWindowShell *window = visibleWindowFor(manager, note.id);
        QVERIFY(window);
        NoteEditorItem *editor = window->editor();
        QVERIFY(editor);
        activateNoteShell(window);
        QTRY_VERIFY_WITH_TIMEOUT(window->view()->isActive(), 1000);
        window->setEditing(true);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle(20);

        // Find bar via the real QML shell UI (NoteManager adds no extra handler).
        QTest::keyClick(window->view(), Qt::Key_F, Qt::ControlModifier);
        settle(30);
        auto *findBar = qobject_cast<QQuickItem *>(
            findQuickObject(window->view(), QStringLiteral("noteFindBar")));
        auto *findInput = qobject_cast<QQuickItem *>(
            findQuickObject(window->view(), QStringLiteral("noteFindInput")));
        auto *findCount = findQuickObject(window->view(), QStringLiteral("noteFindCount"));
        QVERIFY(findBar && findInput && findCount);
        QTRY_VERIFY_WITH_TIMEOUT(findBar->isVisible(), 1000);
        QTRY_VERIFY_WITH_TIMEOUT(findInput->hasActiveFocus(), 1000);
        typeTextIntoView(window->view(), QStringLiteral("alpha"));
        settle(30);
        QCOMPARE(editor->findQuery(), QStringLiteral("alpha"));
        QCOMPARE(editor->findMatchCount(), 3);
        QCOMPARE(editor->findCountText(), QStringLiteral("1/3"));
        QCOMPARE(findCount->property("text").toString(), QStringLiteral("1/3"));
        QTest::keyClick(window->view(), Qt::Key_Return);
        settle(20);
        QCOMPARE(editor->findCountText(), QStringLiteral("2/3"));
        QVERIFY(clickQuickObject(window->view(), QStringLiteral("noteFindNextButton")));
        settle(20);
        QCOMPARE(editor->findCountText(), QStringLiteral("3/3"));
        QVERIFY(clickQuickObject(window->view(), QStringLiteral("noteFindPrevButton")));
        settle(20);
        QCOMPARE(editor->findCountText(), QStringLiteral("2/3"));
        QTest::keyClick(window->view(), Qt::Key_Escape);
        settle(30);
        QVERIFY(!findBar->isVisible());
        QCOMPARE(editor->findQuery(), QString());
        QCOMPARE(editor->findMatchCount(), 0);
        QVERIFY(window->isEditing());
        QCOMPARE(noteById(manager, note.id).dockEdge, DockEdge::None);

        // Link popup via the real toolbar button; the whitelist rejects unsafe
        // schemes without modifying the document.
        QTextCursor selection(editor->document());
        selection.setPosition(0);
        selection.setPosition(5, QTextCursor::KeepAnchor);
        editor->setTextCursor(selection);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle(20);
        const QString initialHtml = editor->noteHtml();
        QVERIFY(clickQuickObject(window->view(), QStringLiteral("noteToolLinkButton")));
        settle(30);
        auto *linkPopup = qobject_cast<QQuickItem *>(
            findQuickObject(window->view(), QStringLiteral("noteLinkPopup")));
        auto *urlInput = qobject_cast<QQuickItem *>(
            findQuickObject(window->view(), QStringLiteral("noteLinkUrlInput")));
        auto *labelInput = qobject_cast<QQuickItem *>(
            findQuickObject(window->view(), QStringLiteral("noteLinkLabelInput")));
        auto *linkError = findQuickObject(window->view(), QStringLiteral("noteLinkError"));
        QVERIFY(linkPopup && urlInput && labelInput && linkError);
        QTRY_VERIFY_WITH_TIMEOUT(linkPopup->isVisible(), 1000);
        QTRY_VERIFY_WITH_TIMEOUT(urlInput->hasActiveFocus(), 1000);
        QCOMPARE(labelInput->property("text").toString(), QStringLiteral("alpha"));

        typeTextIntoView(window->view(), QStringLiteral("javascript:alert(1)"));
        QTest::keyClick(window->view(), Qt::Key_Return);
        settle(30);
        QVERIFY(linkPopup->isVisible());
        QVERIFY(!linkError->property("text").toString().isEmpty());
        QCOMPARE(editor->noteHtml(), initialHtml);
        QVERIFY(firstAnchorCursor(editor).isNull());

        urlInput->setProperty("text", QString());
        urlInput->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        typeTextIntoView(window->view(), QStringLiteral("ftp://example.com"));
        QTest::keyClick(window->view(), Qt::Key_Return);
        settle(30);
        QVERIFY(linkPopup->isVisible());
        QVERIFY(!linkError->property("text").toString().isEmpty());
        QCOMPARE(editor->noteHtml(), initialHtml);
        QVERIFY(firstAnchorCursor(editor).isNull());

        urlInput->setProperty("text", QString());
        urlInput->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        typeTextIntoView(window->view(), QStringLiteral("example.com"));
        QTest::keyClick(window->view(), Qt::Key_Return);
        settle(30);
        QVERIFY(!linkPopup->isVisible());
        QString href;
        const QTextCursor anchor = firstAnchorCursor(editor, &href);
        QVERIFY(!anchor.isNull());
        QCOMPARE(href, QStringLiteral("https://example.com"));
        QCOMPARE(editor->toPlainText(), QStringLiteral("alpha beta alpha\ngamma alpha"));
        window->flushSave();
        settle();
        const QList<Note> saved = store.loadAll();
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().contentHtml.contains(QStringLiteral("https://example.com")));
        QVERIFY2(window->loadErrors().isEmpty(), qPrintable(describeErrors(window->loadErrors())));
        QVERIFY2(window->warnings().isEmpty(), qPrintable(describeErrors(window->warnings())));
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteWindowAiPopupSignalWiring()
{
    MockHttpServer server;
    QVERIFY(server.listen());
    server.response = MockResponse{200, apiSuccessBody(QStringLiteral("Hello")).toUtf8(),
                                   QByteArray(), 0};
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = directory.path() + QStringLiteral("/opencode.json");
    const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
    QJsonObject options;
    options.insert(QStringLiteral("baseURL"),
                   QStringLiteral("http://127.0.0.1:%1/v1").arg(server.port()));
    options.insert(QStringLiteral("apiKey"), QStringLiteral("test-key"));
    QJsonObject provider;
    provider.insert(QStringLiteral("name"), QStringLiteral("Good"));
    provider.insert(QStringLiteral("npm"), QStringLiteral("@ai-sdk/openai-compatible"));
    provider.insert(QStringLiteral("options"), options);
    provider.insert(QStringLiteral("models"),
                    QJsonObject{{QStringLiteral("model-a"), QJsonObject()}});
    QFile configFile(configPath);
    QVERIFY(configFile.open(QIODevice::WriteOnly));
    configFile.write(QJsonDocument(QJsonObject{
        {QStringLiteral("provider"),
         QJsonObject{{QStringLiteral("good"), provider}}}}).toJson(QJsonDocument::Compact));
    configFile.close();

    NoteStore store(directory.path() + QStringLiteral("/data"));
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("ai-note"), QStringLiteral("hello world"));
    QVERIFY(store.save(note));

    {
        NoteManager manager(&store, &settings);
        manager.aiController()->setOpenCodeConfigPath(configPath);
        manager.aiController()->setSelectionStorePath(selectionPath);
        QVERIFY(manager.aiController()->saveSelection(QStringLiteral("good"),
                                                      QStringLiteral("model-a")));
        manager.load();
        QmlNoteWindowShell *window = visibleWindowFor(manager, note.id);
        QVERIFY(window);
        NoteEditorItem *editor = window->editor();
        QVERIFY(editor);
        QmlAiResultPopup *popup = window->aiPopup();
        QVERIFY(popup);
        QVERIFY2(popup->loadErrors().isEmpty(), qPrintable(describeErrors(popup->loadErrors())));
        activateNoteShell(window, false);
        QTRY_VERIFY_WITH_TIMEOUT(window->view()->isActive(), 1000);
        window->setEditing(true);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        QTextCursor selection(editor->document());
        selection.select(QTextCursor::Document);
        editor->setTextCursor(selection);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle();

        // Copy signal: copies the result markdown and closes the popup.
        QTest::keyClick(window->view(), Qt::Key_4, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && !popup->isLoading(), 5000);
        QVERIFY(popup->contentText().contains(QStringLiteral("Hello")));
        QApplication::clipboard()->clear();
        popup->requestCopy();
        settle();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("Hello"));
        QVERIFY(!popup->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(window->view()->isActive(), 1000);

        // Replace signal: applies the result to the captured selection.
        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("- **World**")).toUtf8(),
                                       QByteArray(), 0};
        activateNoteShell(window, false);
        QTRY_VERIFY_WITH_TIMEOUT(window->view()->isActive(), 1000);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        QTextCursor replaceSelection(editor->document());
        replaceSelection.select(QTextCursor::Document);
        editor->setTextCursor(replaceSelection);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        QTest::keyClick(window->view(), Qt::Key_4, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && !popup->isLoading(), 5000);
        QVERIFY(popup->contentText().contains(QStringLiteral("World")));
        popup->requestReplace();
        settle();
        QVERIFY(!popup->isVisible());
        QVERIFY(!editor->isReadOnly());
        QVERIFY(editor->toPlainText().contains(QStringLiteral("World")));
        window->flushSave();
        settle();
        const QList<Note> saved = store.loadAll();
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().plainText.contains(QStringLiteral("World")));

        // Cancel signal while a request is in flight aborts and stays hidden.
        server.response = MockResponse{200, apiSuccessBody(QStringLiteral("late")).toUtf8(),
                                       QByteArray(), 400};
        activateNoteShell(window, false);
        QTRY_VERIFY_WITH_TIMEOUT(window->view()->isActive(), 1000);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        QTextCursor cancelSelection(editor->document());
        cancelSelection.select(QTextCursor::Document);
        editor->setTextCursor(cancelSelection);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        QSignalSpy failedSpy(manager.aiController(), &AiController::failed);
        QTest::keyClick(window->view(), Qt::Key_4, Qt::AltModifier);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible() && popup->isLoading(), 1000);
        popup->requestCancel();
        settle();
        QVERIFY(!popup->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() >= 1, 3000);
        bool cancelled = false;
        for (const QList<QVariant> &args : failedSpy) {
            if (args.at(2).value<AiError>() == AiError::Cancelled)
                cancelled = true;
        }
        QVERIFY(cancelled);
        QTest::qWait(150);
        QVERIFY(!popup->isVisible());
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteWindowPopupsHideFocusGuardAndIsolation()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note first = makeNote(QStringLiteral("window-first"), QStringLiteral("first note"));
    const Note second = makeNote(QStringLiteral("window-second"), QStringLiteral("second note"));
    QVERIFY(store.save(first));
    QVERIFY(store.save(second));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlNoteWindowShell *firstWindow = visibleWindowFor(manager, first.id);
        QmlNoteWindowShell *secondWindow = visibleWindowFor(manager, second.id);
        QVERIFY(firstWindow && secondWindow);
        QVERIFY(firstWindow->editor() && secondWindow->editor());
        QVERIFY(firstWindow->aiPopup() != secondWindow->aiPopup());
        NoteEditorItem *firstEditor = firstWindow->editor();
        NoteEditorItem *secondEditor = secondWindow->editor();

        activateNoteShell(firstWindow);
        QTRY_VERIFY_WITH_TIMEOUT(firstWindow->view()->isActive(), 1000);
        firstWindow->setEditing(true);
        firstEditor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        QTextCursor emptyCursor(firstEditor->document());
        emptyCursor.setPosition(0);
        emptyCursor.clearSelection();
        firstEditor->setTextCursor(emptyCursor);
        QTest::keyClick(firstWindow->view(), Qt::Key_4, Qt::AltModifier);
        settle();
        QmlAiResultPopup *firstPopup = firstWindow->aiPopup();
        QTRY_VERIFY_WITH_TIMEOUT(firstPopup->isVisible(), 1000);
        QVERIFY(firstWindow->isEditing());

        // Focus transfer to the popup must not cancel it or drop editing state.
        firstPopup->view()->requestActivate();
        QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == firstPopup->view(), 1000);
        settle();
        QVERIFY(firstPopup->isVisible());
        QVERIFY(firstWindow->isEditing());

        // Deactivation to another window cancels the open AI popup.
        secondWindow->show();
        secondWindow->raise();
        secondWindow->activateWindow();
        secondWindow->view()->requestActivate();
        QTRY_VERIFY_WITH_TIMEOUT(secondWindow->view()->isActive(), 1000);
        settle(30);
        QTRY_VERIFY_WITH_TIMEOUT(!firstPopup->isVisible(), 1000);
        QVERIFY(!firstWindow->isEditing());

        // Reactivate the first note and open both popups again for hide checks.
        activateNoteShell(firstWindow);
        QTRY_VERIFY_WITH_TIMEOUT(firstWindow->view()->isActive(), 1000);
        firstWindow->setEditing(true);
        firstEditor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        QTextCursor emptyAgain(firstEditor->document());
        emptyAgain.setPosition(0);
        emptyAgain.clearSelection();
        firstEditor->setTextCursor(emptyAgain);
        QTest::keyClick(firstWindow->view(), Qt::Key_4, Qt::AltModifier);
        settle();
        QTRY_VERIFY_WITH_TIMEOUT(firstPopup->isVisible(), 1000);
        QVERIFY(firstWindow->isEditing());

        firstWindow->showReminderPopup();
        settle();
        QmlReminderPopup *firstReminder = firstWindow->reminderPopup();
        QVERIFY(firstReminder);
        QVERIFY(firstReminder->view()->isVisible());
        QVERIFY(firstWindow->isEditing());

        QSignalSpy firstDismissed(firstReminder, &QmlReminderPopup::dismissed);
        firstWindow->hide();
        settle();
        QVERIFY(!firstPopup->isVisible());
        QVERIFY(!firstReminder->view()->isVisible());
        QCOMPARE(firstDismissed.count(), 1);
        firstWindow->hide();
        settle();
        QCOMPARE(firstDismissed.count(), 1);
        QVERIFY(!firstWindow->isEditing());

        // Multi-window isolation: a reminder on the second window survives
        // the first window's hide/dismiss lifecycle.
        secondWindow->show();
        secondWindow->raise();
        secondWindow->activateWindow();
        secondWindow->view()->requestActivate();
        QTRY_VERIFY_WITH_TIMEOUT(secondWindow->view()->isActive(), 1000);
        secondWindow->setEditing(true);
        secondEditor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        secondWindow->showReminderPopup();
        settle();
        QmlReminderPopup *secondReminder = secondWindow->reminderPopup();
        QVERIFY(secondReminder);
        QVERIFY(secondReminder->view()->isVisible());
        firstWindow->hide();
        settle();
        QVERIFY(secondReminder->view()->isVisible());
        QVERIFY(secondWindow->isEditing());
        QSignalSpy secondDismissed(secondReminder, &QmlReminderPopup::dismissed);
        secondWindow->hide();
        settle();
        QVERIFY(!secondReminder->view()->isVisible());
        QCOMPARE(secondDismissed.count(), 1);
        secondWindow->hide();
        settle();
        QCOMPARE(secondDismissed.count(), 1);

        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerUsesQmlNoteWindowEditorLifecycle()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    Note note = makeNote(QStringLiteral("lifecycle-note"), QStringLiteral("saved content"));
    note.color = NoteColor::Blue;
    note.fontPointSize = 16;
    note.geometry = QRect(100, 90, 480, 560);
    QVERIFY(store.save(note));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlNoteWindowShell *window = visibleWindowFor(manager, note.id);
        QVERIFY(window);
        NoteEditorItem *editor = window->editor();
        QVERIFY(editor);
        QVERIFY(window->isVisible());
        QVERIFY(editor->isReadOnly());
        QVERIFY(editor->toPlainText().contains(QStringLiteral("saved content")));
        QCOMPARE(window->geometry(), note.geometry);
        QCOMPARE(window->model()->noteColor(), NoteColor::Blue);
        QCOMPARE(editor->noteColor(), NoteColor::Blue);
        QCOMPARE(window->model()->fontPointSize(), 16);
        QCOMPARE(editor->baseFontPointSize(), 16);

        // Edit + format + save via the real QML editor and manager persistence.
        window->setEditing(true);
        settle();
        QVERIFY(!editor->isReadOnly());
        editor->setCursorPosition(editor->document()->characterCount() - 1);
        editor->insertPlainText(QStringLiteral(" edited"));
        settle();
        QVERIFY(window->snapshot().plainText.contains(QStringLiteral("edited")));
        editor->selectAll();
        editor->toggleBold();
        QVERIFY(editor->noteHtml().contains(QStringLiteral("font-weight:700")));
        window->flushSave();
        settle();
        QCOMPARE(window->model()->saveState(), QStringLiteral("已保存"));
        const Note stored = manager.notes().first();
        QVERIFY(stored.plainText.contains(QStringLiteral("edited")));
        QVERIFY(stored.contentHtml.contains(QStringLiteral("font-weight:700")));
        QVERIFY(store.loadAll().first().plainText.contains(QStringLiteral("edited")));
        const Note snapshot = window->snapshot();
        QVERIFY(snapshot.plainText.contains(QStringLiteral("edited")));
        QCOMPARE(snapshot.layoutVersion, 2);
        QCOMPARE(snapshot.id, note.id);
        QCOMPARE(snapshot.color, NoteColor::Blue);
        QCOMPARE(snapshot.fontPointSize, 16);

        // Geometry move/resize saves through the manager.
        const QRect moved(140, 150, 500, 580);
        window->setGeometry(moved);
        window->flushSave();
        settle();
        QCOMPARE(manager.notes().first().geometry, moved);
        QCOMPARE(store.loadAll().first().geometry, moved);
        window->move(QPoint(160, 170));
        window->resize(520, 600);
        window->flushSave();
        settle();
        QCOMPARE(manager.notes().first().geometry, QRect(160, 170, 520, 600));

        // Pin state propagates through the shell model/platform state and save.
        window->model()->setPinned(false);
        settle();
        QVERIFY(!window->platformPinned());
        QVERIFY(!manager.notes().first().pinned);
        window->model()->setPinned(true);
        settle();
        QVERIFY(window->platformPinned());
        QVERIFY(manager.notes().first().pinned);

        // Off-screen geometry is brought back onto a screen.
        window->move(QPoint(-5000, -5000));
        window->ensureOnScreen();
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);
        QVERIFY(screen->availableGeometry().intersects(window->geometry()));

        // Copy Markdown through the host action + markdownCopied toast wiring.
        QApplication::clipboard()->clear();
        window->model()->requestCopyMarkdown();
        settle();
        QVERIFY(QApplication::clipboard()->text().contains(QStringLiteral("edited")));
        QmlToast *toast = manager.findChild<QmlToast *>();
        QVERIFY(toast);
        QCOMPARE(toast->message(), QStringLiteral("已复制markdown格式到粘贴板"));

        // Hide-all/show-all and WM close (non-allowClose) hide and persist.
        manager.hideAll();
        settle();
        QVERIFY(!window->isVisible());
        QVERIFY(manager.notes().first().hidden);
        manager.showAll();
        settle();
        QVERIFY(window->isVisible());
        QVERIFY(!manager.notes().first().hidden);

        window->close();
        settle();
        QVERIFY(!window->isVisible());
        QCOMPARE(manager.notes().first().hidden, true);
        QVERIFY(store.loadAll().first().hidden);
        manager.showAll();
        settle();
        QVERIFY(visibleWindowFor(manager, note.id));
        QCOMPARE(manager.notes().first().hidden, false);

        // Preferences default font and AI shortcut changes update open QML shells.
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QVERIFY(QMetaObject::invokeMethod(
            preferences, "defaultFontFamilyChanged",
            Q_ARG(QString, QStringLiteral("WenQuanYi Micro Hei"))));
        QmlNoteWindowShell *shown = visibleWindowFor(manager, note.id);
        QVERIFY(shown);
        QCOMPARE(shown->model()->defaultFontFamily(), QStringLiteral("WenQuanYi Micro Hei"));
        QVERIFY(QMetaObject::invokeMethod(
            preferences, "aiShortcutsChanged",
            Q_ARG(QKeySequence, QKeySequence(QStringLiteral("Ctrl+Alt+T"))),
            Q_ARG(QKeySequence, QKeySequence(QStringLiteral("Ctrl+Alt+E")))));
        QmlAiResultPopup *popup = shown->aiPopup();
        QVERIFY(popup);
        activateNoteShell(shown, false);
        QTRY_VERIFY_WITH_TIMEOUT(shown->view()->isActive(), 1000);
        shown->setEditing(true);
        NoteEditorItem *shownEditor = shown->editor();
        QVERIFY(shownEditor);
        shownEditor->forceActiveFocus(Qt::OtherFocusReason);
        settle();
        QTextCursor clearSelection(shownEditor->document());
        clearSelection.setPosition(0);
        clearSelection.clearSelection();
        shownEditor->setTextCursor(clearSelection);
        QTest::keyClick(shown->view(), Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
        settle();
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 1000);
        QVERIFY(popup->contentText().contains(QStringLiteral("请先选中")));
        popup->requestCancel();
        settle();
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerDockRailCollapseExpand()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    settings.setDockAtEdges(true);
    Note first = makeNote(QStringLiteral("dock-first"), QStringLiteral("first dockable"));
    first.color = NoteColor::Pink;
    first.customColor = QStringLiteral("#202126");
    const Note second = makeNote(QStringLiteral("dock-second"), QStringLiteral("second dockable"));
    QVERIFY(store.save(first));
    QVERIFY(store.save(second));
    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    const QRect available = screen->availableGeometry();

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlNoteWindowShell *firstWindow = visibleWindowFor(manager, first.id);
        QmlNoteWindowShell *secondWindow = visibleWindowFor(manager, second.id);
        QVERIFY(firstWindow && secondWindow);
        QVERIFY(firstWindow->editor() && secondWindow->editor());
        QVERIFY(!visibleDockRailFor(manager));
        QmlAppRuntime *runtime = qmlRuntimeOf(manager);
        QVERIFY(runtime);

        // Shell dragFinished signal wires into NoteManager's edge docking.
        const QRect firstGeometry = firstWindow->geometry();
        firstWindow->model()->notifyDragFinished(
            QPoint(available.left() + 2, firstGeometry.center().y()));
        settle();
        QTRY_VERIFY_WITH_TIMEOUT(visibleDockRailFor(manager) != nullptr, 1000);
        QmlDockRail *rail = visibleDockRailFor(manager);
        QVERIFY(rail);
        QVERIFY(!visibleWindowFor(manager, first.id));
        QCOMPARE(noteById(manager, first.id).dockEdge, DockEdge::Left);
        QCOMPARE(noteById(manager, first.id).dockScreen, screen->name());
        QCOMPARE(rail->edge(), DockEdge::Left);
        QCOMPARE(rail->screenName(), screen->name());
        QCOMPARE(rail->tabs().size(), 1);
        const QmlDockTab dockTab = rail->tabs().first();
        QCOMPARE(dockTab.id, first.id);
        QCOMPARE(dockTab.title, first.displayTitle());
        QVERIFY(dockTab.preview.contains(QStringLiteral("first dockable")));
        const Theme::NotePalette palette = Theme::notePalette(first.color, first.customColor);
        QCOMPARE(dockTab.paper, palette.paper);
        QCOMPARE(dockTab.ink, palette.ink);
        QCOMPARE(rail->geometry(),
                 QmlDockRail::railGeometry(available, DockEdge::Left, 1));
        QVERIFY2(rail->loadErrors().isEmpty(), qPrintable(describeErrors(rail->loadErrors())));
        // No legacy magic-lamp overlay is left behind after collapse/expand.
        QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));

        // Docking a second note reuses the existing single capsule rail.
        QVERIFY(manager.dockNote(second.id, DockEdge::Right, screen->name()));
        settle();
        rail = visibleDockRailFor(manager);
        QVERIFY(rail);
        QCOMPARE(rail->tabs().size(), 2);
        QCOMPARE(rail->edge(), DockEdge::Left);
        QCOMPARE(noteById(manager, second.id).dockEdge, DockEdge::Left);
        QCOMPARE(noteById(manager, second.id).dockScreen, screen->name());
        QVERIFY(!visibleWindowFor(manager, second.id));
        QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));

        // Clicking a tab through the rail emits expandRequested and expands.
        auto tabLocalPoint = [](QmlDockRail *dockRail, const QString &id) {
            const QRect global = dockRail->tabGlobalRect(id);
            const QPoint origin = dockRail->view()
                ? dockRail->view()->position()
                : dockRail->geometry().topLeft();
            return global.isValid() ? global.center() - origin : QPoint(-1, -1);
        };
        const QPoint firstTabLocal = tabLocalPoint(rail, first.id);
        QVERIFY(firstTabLocal.x() >= 0 && firstTabLocal.y() >= 0);
        QSignalSpy railExpandSpy(rail, &QmlDockRail::expandRequested);
        rail->pointerPressed(firstTabLocal.x(), firstTabLocal.y(), Qt::LeftButton);
        rail->pointerReleased(firstTabLocal.x(), firstTabLocal.y(), Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(railExpandSpy.count(), 1, 500);
        QCOMPARE(railExpandSpy.first().at(0).toString(), first.id);
        settle();
        QTRY_COMPARE_WITH_TIMEOUT(noteById(manager, first.id).dockEdge, DockEdge::None, 1000);
        QTRY_VERIFY_WITH_TIMEOUT(visibleWindowFor(manager, first.id) != nullptr, 1000);
        QmlNoteWindowShell *expandedFirst = visibleWindowFor(manager, first.id);
        QVERIFY(expandedFirst);
        QVERIFY(expandedFirst->editor());
        QVERIFY(expandedFirst->editor()->toPlainText().contains(QStringLiteral("first dockable")));
        QCOMPARE(noteById(manager, first.id).dockEdge, DockEdge::None);
        QVERIFY(noteById(manager, first.id).dockScreen.isEmpty());
        rail = visibleDockRailFor(manager);
        QVERIFY(rail);
        QCOMPARE(rail->tabs().size(), 1);
        QCOMPARE(rail->tabs().first().id, second.id);
        settle(120);
        QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));

        // collapseNote chooses the nearest edge and appends to the rail.
        manager.collapseNote(first.id);
        settle();
        const DockEdge collapsedEdge = noteById(manager, first.id).dockEdge;
        QVERIFY(collapsedEdge != DockEdge::None);
        QVERIFY(!visibleWindowFor(manager, first.id));
        rail = visibleDockRailFor(manager);
        QVERIFY(rail);
        QCOMPARE(rail->tabs().size(), 2);
        QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));

        // Dragging the rail emits moveRequested and updates persisted edges.
        rail = visibleDockRailFor(manager);
        QVERIFY(rail);
        const QPoint oldOrigin = rail->geometry().topLeft();
        const QPoint targetGlobal(available.right() - 2, oldOrigin.y() + 10);
        const qreal localX = (targetGlobal.x() - oldOrigin.x() + 10) / 2.0;
        const qreal localY = (targetGlobal.y() - oldOrigin.y() + 10) / 2.0;
        rail->pointerPressed(10, 10, Qt::LeftButton);
        rail->pointerMoved(localX, localY, Qt::LeftButton);
        rail->pointerReleased(localX, localY, Qt::LeftButton);
        settle();
        QTRY_COMPARE_WITH_TIMEOUT(noteById(manager, first.id).dockEdge, DockEdge::Right, 1000);
        QCOMPARE(noteById(manager, second.id).dockEdge, DockEdge::Right);
        rail = visibleDockRailFor(manager);
        QVERIFY(rail);
        QCOMPARE(rail->edge(), DockEdge::Right);
        const QList<Note> storedAfterMove = store.loadAll();
        bool foundFirst = false;
        for (const Note &storedNote : storedAfterMove) {
            if (storedNote.id == first.id) {
                foundFirst = true;
                QCOMPARE(storedNote.dockEdge, DockEdge::Right);
            }
        }
        QVERIFY(foundFirst);

        // Rail context menu storeRequested stores a note in the library.
        rail->setAnimationsEnabled(false);
        const QPoint secondTabLocal = tabLocalPoint(rail, second.id);
        QVERIFY(secondTabLocal.x() >= 0 && secondTabLocal.y() >= 0);
        rail->pointerPressed(secondTabLocal.x(), secondTabLocal.y(), Qt::RightButton);
        settle();
        QVERIFY(rail->isContextMenuOpen());
        rail->menuAction(1);
        settle();
        QVERIFY(!rail->isContextMenuOpen());
        bool secondStored = false;
        for (const Note &note : manager.notes()) {
            if (note.id == second.id) {
                secondStored = note.inLibrary;
                QCOMPARE(note.dockEdge, DockEdge::None);
            }
        }
        QVERIFY(secondStored);
        rail = visibleDockRailFor(manager);
        QVERIFY(rail);
        QCOMPARE(rail->tabs().size(), 1);
        QCOMPARE(rail->tabs().first().id, first.id);

        // Rail deleteRequested uses QmlDialogService confirmation.
        QmlDialogService *service = runtime->dialogService();
        QVERIFY(service);
        const QPoint remainingTabLocal = tabLocalPoint(rail, first.id);
        QVERIFY(remainingTabLocal.x() >= 0 && remainingTabLocal.y() >= 0);
        rail->pointerPressed(remainingTabLocal.x(), remainingTabLocal.y(), Qt::RightButton);
        settle();
        QVERIFY(rail->isContextMenuOpen());
        rail->menuAction(2);
        settle();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("confirm"));
        QCOMPARE(service->title(), QStringLiteral("删除便签"));
        service->accept();
        settle();
        QVERIFY(!service->active());
        bool firstGone = true;
        for (const Note &note : manager.notes()) {
            if (note.id == first.id)
                firstGone = false;
        }
        QVERIFY(firstGone);
        settle();
        QVERIFY(!visibleDockRailFor(manager));
        QVERIFY2(runtime->loadErrors().isEmpty(),
                 qPrintable(describeErrors(runtime->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerDockExpandHideAndShow()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("dock-expand-hide"),
                               QStringLiteral("dock expand hide"));
    QVERIFY(store.save(note));
    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);

    NoteManager manager(&store, &settings);
    manager.load();
    QVERIFY(visibleWindowFor(manager, note.id));
    QVERIFY(manager.dockNote(note.id, DockEdge::Left, screen->name()));
    settle();
    QVERIFY(!visibleWindowFor(manager, note.id));
    QVERIFY(visibleDockRailFor(manager));
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));

    manager.expandDockedNote(note.id);
    QmlNoteWindowShell *expanded = visibleWindowFor(manager, note.id);
    QVERIFY(expanded);
    settle(80);
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));

    manager.hideAll();
    settle(80);
    QVERIFY(!visibleWindowFor(manager, note.id));
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));
    manager.showAll();
    settle();
    QVERIFY(visibleWindowFor(manager, note.id));

    manager.expandDockedNote(note.id);
    manager.expandDockedNote(note.id);
    settle(80);
    QVERIFY(visibleWindowFor(manager, note.id));
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));

    QVERIFY(manager.dockNote(note.id, DockEdge::Left, screen->name()));
    settle();
    manager.expandDockedNote(note.id);
    expanded = visibleWindowFor(manager, note.id);
    QVERIFY(expanded);
    expanded->model()->requestHide();
    settle(80);
    QVERIFY(!visibleWindowFor(manager, note.id));
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));
    manager.showAll();
    settle();
    QVERIFY(visibleWindowFor(manager, note.id));

    QVERIFY(manager.dockNote(note.id, DockEdge::Left, screen->name()));
    settle();
    manager.expandDockedNote(note.id);
    expanded = visibleWindowFor(manager, note.id);
    QVERIFY(expanded);
    expanded->close();
    settle(80);
    QVERIFY(!visibleWindowFor(manager, note.id));
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));
    manager.showAll();
    settle();
    QVERIFY(visibleWindowFor(manager, note.id));
    QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
             qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    closeNoteWindows();
}
void TestQmlIntegration::noteManagerCloudRestoreConfirmGuard()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("cloud-note"), QStringLiteral("cloud body"));
    QVERIFY(store.save(note));
    const QString cloudStatePath = directory.path() + QStringLiteral("/config/cloud.json");
    CloudSyncSettings cloudSettings;
    cloudSettings.serverUrl = QStringLiteral("http://127.0.0.1:9");
    cloudSettings.username = QStringLiteral("tester");
    cloudSettings.token = QStringLiteral("test-token");
    cloudSettings.autoSync = false;
    cloudSettings.localDirty = false;
    QVERIFY(CloudSyncState(cloudStatePath).save(cloudSettings));

    {
        NoteManager manager(&store, &settings, nullptr, cloudStatePath);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);

        preferences->cloudRestoreRequested();
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("confirm"));
        QCOMPARE(service->title(), QStringLiteral("从云端恢复"));
        QVERIFY(service->message().contains(QStringLiteral("backup/cloud-restore-*")));
        const int firstRequestId = service->activeRequestId();

        preferences->cloudRestoreRequested();
        QCoreApplication::processEvents();
        QCOMPARE(service->activeRequestId(), firstRequestId);
        service->cancel();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());

        // Cancelling releases the guard without starting a network restore.
        preferences->cloudRestoreRequested();
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("confirm"));
        QVERIFY(service->activeRequestId() != firstRequestId);
        service->cancel();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerCloudRestoreCancelsDialogsAndValidatesStaleConfirms()
{
    fakecloud::FakeCloud cloud;
    MockHttpServer server;
    server.responder = [&](const QByteArray &body) { return cloud.handle(server, body); };
    QVERIFY(server.listen());
    const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path() + QStringLiteral("/data"));
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note first = makeNote(QStringLiteral("cloud-first"), QStringLiteral("first cloud"));
    QVERIFY(store.save(first));
    const QString cloudStatePath = directory.path() + QStringLiteral("/config/cloud.json");
    CloudSyncSettings cloudSettings;
    cloudSettings.serverUrl = serverUrl;
    cloudSettings.username = QStringLiteral("alice");
    cloudSettings.token = QStringLiteral("token-test");
    cloudSettings.autoSync = false;
    cloudSettings.localDirty = false;
    QVERIFY(CloudSyncState(cloudStatePath).save(cloudSettings));
    cloud.tokens.insert(QStringLiteral("token-test"), QStringLiteral("alice"));
    cloud.userIds.insert(QStringLiteral("alice"), QStringLiteral("user-1"));

    {
        NoteManager manager(&store, &settings, nullptr, cloudStatePath);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);
        QScreen *screen = QGuiApplication::primaryScreen();
        QVERIFY(screen);

        // Seed a cloud snapshot so a confirmed restore has data to reload.
        preferences->cloudUploadRequested();
        QTRY_VERIFY_WITH_TIMEOUT(cloud.revisions.value(QStringLiteral("alice")) == 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("上传完成：云端版本 1")), 5000);

        manager.createNote(NoteColor::Blue);
        QCOMPARE(manager.notes().size(), 2);
        const QString extraId = manager.notes().last().id;
        QmlNoteWindowShell *extraWindow = visibleWindowFor(manager, extraId);
        QVERIFY(extraWindow);
        NoteEditorItem *extraEditor = extraWindow->editor();
        QVERIFY(extraEditor);
        extraWindow->setEditing(true);
        settle();
        extraEditor->setCursorPosition(extraEditor->document()->characterCount() - 1);
        extraEditor->insertPlainText(QStringLiteral("extra cloud draft"));
        extraWindow->flushSave();
        QVERIFY(manager.notes().last().plainText.contains(QStringLiteral("extra cloud draft")));

        manager.showNewNoteDialog(NoteColor::Mint);
        QmlNewNoteLocationDialog *newNoteDialog = manager.findChild<QmlNewNoteLocationDialog *>();
        QVERIFY(newNoteDialog);
        QVERIFY(newNoteDialog->view() && newNoteDialog->view()->isVisible());
        newNoteDialog->setInputText(QStringLiteral("恢复前草稿"));
        newNoteDialog->submit();
        QCoreApplication::processEvents();
        QVERIFY(newNoteDialog->promptVisible());

        manager.showExportMarkdownDialog();
        QmlExportSelectionDialog *exportDialog = manager.findChild<QmlExportSelectionDialog *>();
        QVERIFY(exportDialog);
        QVERIFY(exportDialog->view() && exportDialog->view()->isVisible());
        exportDialog->selectAllNotes(true);

        // Queue a cloud restore confirmation behind an active delete confirm.
        preferences->libraryDeleteRequested(extraId);
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("confirm"));
        QCOMPARE(service->title(), QStringLiteral("删除便签"));
        const int deleteRequestId = service->activeRequestId();
        preferences->cloudRestoreRequested();
        QCoreApplication::processEvents();
        QCOMPARE(service->activeRequestId(), deleteRequestId);

        // Delete the target while its confirmation is still pending. Accepting
        // the stale delete confirmation must be dropped silently, and the
        // queued restore confirmation must become active next.
        QVERIFY(manager.deleteNotePermanently(extraId));
        QCOMPARE(manager.notes().size(), 1);
        service->accept();
        QCoreApplication::processEvents();
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("confirm"));
        QCOMPARE(service->title(), QStringLiteral("从云端恢复"));
        QVERIFY(service->activeRequestId() != deleteRequestId);
        QCOMPARE(manager.notes().size(), 1);
        QCOMPARE(manager.findChildren<QmlNewNoteLocationDialog *>().size(), 1);
        QCOMPARE(manager.findChildren<QmlExportSelectionDialog *>().size(), 1);

        // Delaying the restore status keeps the restore-in-progress window
        // observable while we verify dialog cancellation and notices.
        cloud.delayedStatusMs = 500;
        service->accept();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));
        QVERIFY(manager.findChildren<QmlNewNoteLocationDialog *>().isEmpty());
        QVERIFY(manager.findChildren<QmlExportSelectionDialog *>().isEmpty());
        QCOMPARE(manager.notes().size(), 1);

        // A new-note request during restore is not silently dropped.
        manager.showNewNoteDialog(NoteColor::Pink);
        QCoreApplication::processEvents();
        QVERIFY(manager.findChildren<QmlNewNoteLocationDialog *>().isEmpty());
        QVERIFY(service->active());
        QCOMPARE(service->kind(), QStringLiteral("information"));
        QCOMPARE(service->title(), QStringLiteral("正在从云端恢复"));
        QVERIFY(service->message().contains(QStringLiteral("云端恢复")));
        const int noticeId = service->activeRequestId();
        manager.showNewNoteDialog(NoteColor::Pink);
        QCoreApplication::processEvents();
        QCOMPARE(service->activeRequestId(), noticeId);
        service->accept();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());

        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("恢复完成：云端版本 1")),
            10000);
        QCOMPARE(manager.notes().size(), 1);
        QCOMPARE(manager.notes().first().id, first.id);
        QVERIFY(visibleWindowFor(manager, first.id));
        cloud.delayedStatusMs = 0;
        QVERIFY(!service->active());
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerCloudUploadConflictConfirm()
{
    fakecloud::FakeCloud cloud;
    MockHttpServer server;
    server.responder = [&](const QByteArray &body) { return cloud.handle(server, body); };
    QVERIFY(server.listen());
    const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path() + QStringLiteral("/data"));
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("upload-note"), QStringLiteral("upload body"));
    QVERIFY(store.save(note));
    const QString cloudStatePath = directory.path() + QStringLiteral("/config/cloud.json");
    CloudSyncSettings cloudSettings;
    cloudSettings.serverUrl = serverUrl;
    cloudSettings.username = QStringLiteral("alice");
    cloudSettings.token = QStringLiteral("token-test");
    cloudSettings.autoSync = false;
    cloudSettings.localDirty = false;
    QVERIFY(CloudSyncState(cloudStatePath).save(cloudSettings));
    cloud.tokens.insert(QStringLiteral("token-test"), QStringLiteral("alice"));
    cloud.userIds.insert(QStringLiteral("alice"), QStringLiteral("user-1"));

    {
        NoteManager manager(&store, &settings, nullptr, cloudStatePath);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);

        preferences->cloudUploadRequested();
        QTRY_VERIFY_WITH_TIMEOUT(cloud.revisions.value(QStringLiteral("alice")) == 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("上传完成：云端版本 1")), 5000);

        // Another device bumps the cloud revision; upload now conflicts and
        // asks through QmlDialogService instead of QMessageBox.
        cloud.revisions.insert(QStringLiteral("alice"), 2);
        preferences->cloudUploadRequested();
        QTRY_VERIFY_WITH_TIMEOUT(
            service->active() && service->kind() == QStringLiteral("confirm")
                && service->title() == QStringLiteral("云端版本冲突"),
            5000);
        QVERIFY(service->message().contains(QStringLiteral("版本 2")));
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 2);
        const int conflictId = service->activeRequestId();

        // Re-entry while the conflict confirmation is pending is ignored and
        // must not queue a second confirmation.
        preferences->cloudUploadRequested();
        QCoreApplication::processEvents();
        QCOMPARE(service->activeRequestId(), conflictId);

        service->accept();
        QTRY_VERIFY_WITH_TIMEOUT(cloud.revisions.value(QStringLiteral("alice")) == 3, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("上传完成：云端版本 3")), 10000);
        QVERIFY(!service->active());

        // Cancelling the overwrite keeps the cloud revision and clears the
        // pending guard so a later upload can ask again.
        cloud.revisions.insert(QStringLiteral("alice"), 4);
        preferences->cloudUploadRequested();
        QTRY_VERIFY_WITH_TIMEOUT(
            service->active() && service->kind() == QStringLiteral("confirm")
                && service->title() == QStringLiteral("云端版本冲突"),
            5000);
        QVERIFY(service->message().contains(QStringLiteral("版本 4")));
        const int cancelledConflictId = service->activeRequestId();
        service->cancel();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("已取消覆盖，云端版本保持为 4")),
            5000);
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 4);

        preferences->cloudUploadRequested();
        QTRY_VERIFY_WITH_TIMEOUT(
            service->active() && service->title() == QStringLiteral("云端版本冲突"), 5000);
        QVERIFY(service->activeRequestId() > cancelledConflictId);
        service->cancel();
        QCoreApplication::processEvents();
        QVERIFY(!service->active());
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 4);
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerAutoCloudSyncUploadsChanges()
{
    fakecloud::FakeCloud cloud;
    MockHttpServer server;
    server.responder = [&](const QByteArray &body) { return cloud.handle(server, body); };
    QVERIFY(server.listen());
    const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path() + QStringLiteral("/data"));
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("auto-upload-note"),
                               QStringLiteral("auto upload"));
    QVERIFY(store.save(note));
    const QString cloudStatePath = directory.path() + QStringLiteral("/config/cloud.json");
    CloudSyncSettings cloudSettings;
    cloudSettings.serverUrl = serverUrl;
    cloudSettings.username = QStringLiteral("alice");
    cloudSettings.token = QStringLiteral("token-test");
    cloudSettings.autoSync = true;
    cloudSettings.localDirty = true;
    QVERIFY(CloudSyncState(cloudStatePath).save(cloudSettings));
    cloud.tokens.insert(QStringLiteral("token-test"), QStringLiteral("alice"));
    cloud.userIds.insert(QStringLiteral("alice"), QStringLiteral("user-1"));

    {
        NoteManager manager(&store, &settings, nullptr, cloudStatePath);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        PreferencesViewModel *model = preferencesModel(preferences);
        QVERIFY(model);
        QVERIFY(model->cloudAutoSync());

        // 启动后自动检查到云端没有快照，上传本地初始快照。
        QTRY_VERIFY_WITH_TIMEOUT(cloud.revisions.value(QStringLiteral("alice")) == 1, 8000);
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("自动同步完成：已上传云端版本 1")),
            8000);
        CloudSyncSettings saved;
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QCOMPARE(saved.lastRevision, 1);
        QVERIFY(!saved.localDirty);
        QVERIFY(saved.autoSync);

        // 本地修改经过防抖后自动上传新版本。
        manager.createNote(NoteColor::Blue);
        QCOMPARE(manager.notes().size(), 2);
        QTRY_VERIFY_WITH_TIMEOUT(cloud.revisions.value(QStringLiteral("alice")) == 2, 8000);
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("自动同步完成：已上传云端版本 2")),
            8000);
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QCOMPARE(saved.lastRevision, 2);
        QVERIFY(!saved.localDirty);

        // 关闭自动同步立即持久化，后续本地修改不再自动上传。
        model->toggleCloudAutoSync();
        QVERIFY(!model->cloudAutoSync());
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QVERIFY(!saved.autoSync);
        manager.createNote(NoteColor::Mint);
        QCOMPARE(manager.notes().size(), 3);
        QTest::qWait(4000);
        QCoreApplication::processEvents();
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 2);
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QVERIFY(saved.localDirty);
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerAutoCloudSyncRestoresRemoteWhenClean()
{
    fakecloud::FakeCloud cloud;
    MockHttpServer server;
    server.responder = [&](const QByteArray &body) { return cloud.handle(server, body); };
    QVERIFY(server.listen());
    const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

    QTemporaryDir remoteDirectory;
    QVERIFY(remoteDirectory.isValid());
    NoteStore remoteStore(remoteDirectory.path());
    const Note remoteNote = makeNote(QStringLiteral("auto-remote-note"),
                                     QStringLiteral("remote auto sync"));
    QVERIFY(remoteStore.save(remoteNote));
    CloudExportData exportData;
    QString exportError;
    QVERIFY2(CloudSnapshotStore::exportSnapshot(remoteStore.rootPath(), QStringLiteral("test"),
                                                &exportData, &exportError),
             qPrintable(exportError));
    cloud.snapshots.insert(QStringLiteral("alice"), exportData.manifestJson);
    cloud.revisions.insert(QStringLiteral("alice"), 2);
    cloud.snapshotShas.insert(QStringLiteral("alice"),
                              CloudSnapshotCodec::sha256Hex(exportData.manifestJson));
    cloud.snapshotUpdated.insert(QStringLiteral("alice"),
                                 QStringLiteral("2026-12-28T00:00:00Z"));
    cloud.tokens.insert(QStringLiteral("token-test"), QStringLiteral("alice"));
    cloud.userIds.insert(QStringLiteral("alice"), QStringLiteral("user-1"));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path() + QStringLiteral("/data"));
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note localNote = makeNote(QStringLiteral("auto-local-old"),
                                    QStringLiteral("local old"));
    QVERIFY(store.save(localNote));
    const QString cloudStatePath = directory.path() + QStringLiteral("/config/cloud.json");
    CloudSyncSettings cloudSettings;
    cloudSettings.serverUrl = serverUrl;
    cloudSettings.username = QStringLiteral("alice");
    cloudSettings.token = QStringLiteral("token-test");
    cloudSettings.lastRevision = 1;
    cloudSettings.autoSync = true;
    cloudSettings.localDirty = false;
    QVERIFY(CloudSyncState(cloudStatePath).save(cloudSettings));

    {
        NoteManager manager(&store, &settings, nullptr, cloudStatePath);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);

        // 本地干净且云端版本更新时，自动恢复云端快照。
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("自动同步完成：已恢复云端版本 2")),
            8000);
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 2);
        QCOMPARE(manager.notes().size(), 1);
        QCOMPARE(manager.notes().first().id, remoteNote.id);
        QVERIFY(visibleWindowFor(manager, remoteNote.id));
        CloudSyncSettings saved;
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QCOMPARE(saved.lastRevision, 2);
        QVERIFY(!saved.localDirty);
        QVERIFY(saved.autoSync);
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerAutoCloudSyncPausesOnConflict()
{
    fakecloud::FakeCloud cloud;
    MockHttpServer server;
    server.responder = [&](const QByteArray &body) { return cloud.handle(server, body); };
    QVERIFY(server.listen());
    const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());

    QTemporaryDir remoteDirectory;
    QVERIFY(remoteDirectory.isValid());
    NoteStore remoteStore(remoteDirectory.path());
    const Note remoteNote = makeNote(QStringLiteral("auto-conflict-remote"),
                                     QStringLiteral("remote conflict"));
    QVERIFY(remoteStore.save(remoteNote));
    CloudExportData exportData;
    QString exportError;
    QVERIFY2(CloudSnapshotStore::exportSnapshot(remoteStore.rootPath(), QStringLiteral("test"),
                                                &exportData, &exportError),
             qPrintable(exportError));
    cloud.snapshots.insert(QStringLiteral("alice"), exportData.manifestJson);
    cloud.revisions.insert(QStringLiteral("alice"), 2);
    cloud.snapshotShas.insert(QStringLiteral("alice"),
                              CloudSnapshotCodec::sha256Hex(exportData.manifestJson));
    cloud.snapshotUpdated.insert(QStringLiteral("alice"),
                                 QStringLiteral("2026-12-28T00:00:00Z"));
    cloud.tokens.insert(QStringLiteral("token-test"), QStringLiteral("alice"));
    cloud.userIds.insert(QStringLiteral("alice"), QStringLiteral("user-1"));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path() + QStringLiteral("/data"));
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note localNote = makeNote(QStringLiteral("auto-conflict-local"),
                                    QStringLiteral("local conflict"));
    QVERIFY(store.save(localNote));
    const QString cloudStatePath = directory.path() + QStringLiteral("/config/cloud.json");
    CloudSyncSettings cloudSettings;
    cloudSettings.serverUrl = serverUrl;
    cloudSettings.username = QStringLiteral("alice");
    cloudSettings.token = QStringLiteral("token-test");
    cloudSettings.lastRevision = 1;
    cloudSettings.autoSync = true;
    cloudSettings.localDirty = true;
    QVERIFY(CloudSyncState(cloudStatePath).save(cloudSettings));

    {
        NoteManager manager(&store, &settings, nullptr, cloudStatePath);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        PreferencesViewModel *model = preferencesModel(preferences);
        QVERIFY(model);

        // 本地有未同步修改且云端出现新版本：暂停自动同步，不覆盖任一侧。
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(
                QStringLiteral("自动同步已暂停：云端版本 2 与本地未同步修改冲突")),
            8000);
        QCOMPARE(cloud.revisions.value(QStringLiteral("alice")), 2);
        QCOMPARE(manager.notes().size(), 1);
        QCOMPARE(manager.notes().first().id, localNote.id);
        CloudSyncSettings saved;
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QCOMPARE(saved.lastRevision, 1);
        QVERIFY(saved.localDirty);
        QVERIFY(saved.autoSync);

        const int requestsAfterPause = cloud.requestCount;
        QTest::qWait(2500);
        QCoreApplication::processEvents();
        QCOMPARE(cloud.requestCount, requestsAfterPause);

        // 关闭自动同步后不再请求；重新开启会再次检查并继续保持冲突暂停。
        model->toggleCloudAutoSync();
        QVERIFY(!model->cloudAutoSync());
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QVERIFY(!saved.autoSync);
        const int disabledRequests = cloud.requestCount;
        QTest::qWait(2000);
        QCoreApplication::processEvents();
        QCOMPARE(cloud.requestCount, disabledRequests);
        model->toggleCloudAutoSync();
        QVERIFY(model->cloudAutoSync());
        QTRY_VERIFY_WITH_TIMEOUT(cloud.requestCount > disabledRequests, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("自动同步已暂停：云端版本 2")),
            5000);

        // 手动确认覆盖上传后清除冲突暂停，后续本地修改可自动上传。
        QmlDialogService *service = qmlRuntimeOf(manager)->dialogService();
        QVERIFY(service);
        preferences->cloudUploadRequested();
        QTRY_VERIFY_WITH_TIMEOUT(
            service->active() && service->title() == QStringLiteral("云端版本冲突"), 5000);
        service->accept();
        QTRY_VERIFY_WITH_TIMEOUT(cloud.revisions.value(QStringLiteral("alice")) == 3, 8000);
        QTRY_VERIFY_WITH_TIMEOUT(
            cloudStatusMessage(preferences).contains(QStringLiteral("上传完成：云端版本 3")),
            8000);
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QCOMPARE(saved.lastRevision, 3);
        QVERIFY(!saved.localDirty);
        manager.createNote(NoteColor::Pink);
        QTRY_VERIFY_WITH_TIMEOUT(cloud.revisions.value(QStringLiteral("alice")) == 4, 8000);
        QVERIFY(CloudSyncState(cloudStatePath).load(&saved));
        QCOMPARE(saved.lastRevision, 4);
        QVERIFY(!saved.localDirty);
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerQuitWhileExpanded()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note note = makeNote(QStringLiteral("quit-expanded"),
                               QStringLiteral("quit while expanded"));
    QVERIFY(store.save(note));
    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);

    NoteManager manager(&store, &settings);
    manager.load();
    QVERIFY(visibleWindowFor(manager, note.id));
    QVERIFY(manager.dockNote(note.id, DockEdge::Left, screen->name()));
    settle();
    manager.expandDockedNote(note.id);
    QVERIFY(visibleWindowFor(manager, note.id));
    settle(80);
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));
    manager.quit();
    QCoreApplication::processEvents();
    QVERIFY(!manager.findChild<QObject *>(QStringLiteral("magicLampOverlay")));
    QVERIFY(!visibleWindowFor(manager, note.id));
    closeNoteWindows();
}
void TestQmlIntegration::noteManagerEmptyStoreAndStaleAttachmentDelete()
{
    Note empty;
    QVERIFY(!NoteManager::requiresDeleteConfirmation(empty));
    Note withText = empty;
    withText.plainText = QStringLiteral("hello");
    QVERIFY(NoteManager::requiresDeleteConfirmation(withText));
    Note withTable = empty;
    withTable.contentHtml = QStringLiteral("<table><tr><td></td></tr></table>");
    QVERIFY(NoteManager::requiresDeleteConfirmation(withTable));
    Note withAttachment = empty;
    withAttachment.attachments = {QDir::temp().filePath(QStringLiteral("image.png"))};
    QVERIFY(NoteManager::requiresDeleteConfirmation(withAttachment));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    Note blank;
    blank.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    blank.createdAt = QDateTime::currentDateTime();
    blank.updatedAt = blank.createdAt;
    // Simulate an image removed in the editor before closeWindow cleanup.
    blank.attachments = {directory.path() + QStringLiteral("/stale.png")};
    QVERIFY(store.save(blank));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QCOMPARE(manager.notes().size(), 1);
        QVERIFY(visibleWindowFor(manager, blank.id));

        manager.storeNote(blank.id);
        QCOMPARE(manager.notes().size(), 0);
        QCOMPARE(manager.libraryCount(), 0);
        QVERIFY(store.loadAll().isEmpty());
        QCoreApplication::processEvents();
        QVERIFY(!visibleWindowFor(manager, blank.id));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerStoreUsesFlushedQmlEditorContent()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note filled = makeNote(QStringLiteral("flush-store"), QStringLiteral("临时内容"));
    QVERIFY(store.save(filled));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlNoteWindowShell *window = visibleWindowFor(manager, filled.id);
        QVERIFY(window);
        NoteEditorItem *editor = window->editor();
        QVERIFY(editor);
        // Clear in the editor and store before the 500 ms debounce fires: the
        // flushed snapshot is empty, so the note must be deleted.
        editor->clear();
        manager.storeNote(filled.id);
        QCOMPARE(manager.notes().size(), 0);
        QVERIFY(store.loadAll().isEmpty());

        // A brand-new empty note with unsaved typing must be stored, not lost.
        manager.createNote();
        QCOMPARE(manager.notes().size(), 1);
        const QString id = manager.notes().first().id;
        QmlNoteWindowShell *newWindow = visibleWindowFor(manager, id);
        QVERIFY(newWindow);
        NoteEditorItem *newEditor = newWindow->editor();
        QVERIFY(newEditor);
        newEditor->insertPlainText(QStringLiteral("刚刚输入"));
        manager.storeNote(id);
        QCOMPARE(manager.libraryCount(), 1);
        const QList<Note> library = store.loadAll();
        QCOMPARE(library.size(), 1);
        QVERIFY(library.first().inLibrary);
        QVERIFY(library.first().plainText.contains(QStringLiteral("刚刚输入")));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerLibraryViewAndRestoreState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    const Note visibleNote = makeNote(QStringLiteral("desktop-note"), QStringLiteral("桌面便签"));
    Note hiddenNote = makeNote(QStringLiteral("hidden-note"), QStringLiteral("隐藏便签"));
    hiddenNote.hidden = true;
    hiddenNote.location = QStringLiteral("英语");
    QVERIFY(store.save(visibleNote));
    QVERIFY(store.save(hiddenNote));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QVERIFY(visibleWindowFor(manager, visibleNote.id));
        QVERIFY(!visibleWindowFor(manager, hiddenNote.id));

        manager.viewLibraryNote(hiddenNote.id);
        QCoreApplication::processEvents();
        QVERIFY(visibleWindowFor(manager, hiddenNote.id));
        QCOMPARE(noteById(manager, hiddenNote.id).hidden, false);
        for (const Note &note : store.loadAll()) {
            if (note.id == hiddenNote.id) {
                QCOMPARE(note.hidden, false);
                QCOMPARE(note.location, QStringLiteral("英语"));
            }
        }

        manager.storeNote(visibleNote.id);
        QCOMPARE(manager.libraryCount(), 1);
        QCOMPARE(store.loadAll().size(), 2);
        const Note storedVisible = noteById(manager, visibleNote.id);
        QVERIFY(storedVisible.inLibrary);
        manager.restoreNote(visibleNote.id);
        QCOMPARE(manager.libraryCount(), 0);
        QCOMPARE(noteById(manager, visibleNote.id).inLibrary, false);
        QVERIFY(visibleWindowFor(manager, visibleNote.id));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerLibraryFolderImportLocationsAndBrokenImages()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path() + QStringLiteral("/data"));
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    QVERIFY(store.save(makeNote(QStringLiteral("seed"), QStringLiteral("seed"))));

    const QString rootPath = directory.path() + QStringLiteral("/yuque");
    QVERIFY(QDir().mkpath(rootPath + QStringLiteral("/英语/阅读_files")));
    QVERIFY(QDir().mkpath(rootPath + QStringLiteral("/英语/语法")));
    QVERIFY(QDir().mkpath(rootPath + QStringLiteral("/学习日记/2026")));
    QImage image(12, 10, QImage::Format_ARGB32);
    image.fill(Qt::magenta);
    QVERIFY(image.save(rootPath + QStringLiteral("/英语/阅读_files/pic.png")));
    auto writeText = [](const QString &path, const QString &text) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.write(text.toUtf8());
        file.close();
        return true;
    };
    QVERIFY(writeText(rootPath + QStringLiteral("/英语/阅读.md"),
                      QStringLiteral("# 阅读\n\n保留正文\n\n![pic](阅读_files/pic.png)\n")));
    QVERIFY(writeText(rootPath + QStringLiteral("/英语/语法/基础.md"),
                      QStringLiteral("# 基础\n\n语法正文\n\n![坏图](missing.png)\n\n"
                                     "[附件](deck.pptx)\n")));
    QVERIFY(writeText(rootPath + QStringLiteral("/英语/语法/deck.pptx"),
                      QStringLiteral("not copied")));
    QVERIFY(writeText(rootPath + QStringLiteral("/学习日记/2026/计划.md"),
                      QStringLiteral("# 计划\n\n学习计划正文\n")));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        manager.importMarkdownFolderToLibrary(rootPath);
        QmlTransferProgressDialog *dialog =
            manager.findChild<QmlTransferProgressDialog *>();
        QVERIFY(dialog);
        QTRY_VERIFY_WITH_TIMEOUT(dialog->isFinished(), 8000);
        QCOMPARE(dialog->count(), 3);
        QCOMPARE(dialog->successCount(), 3);
        QCOMPARE(dialog->failureCount(), 0);
        QCOMPARE(manager.libraryCount(), 3);
        QCOMPARE(manager.activeCount(), 1);

        bool readingFound = false;
        bool grammarFound = false;
        bool planFound = false;
        for (const Note &note : manager.notes()) {
            if (note.plainText.contains(QStringLiteral("保留正文"))) {
                readingFound = true;
                QVERIFY(note.inLibrary);
                QCOMPARE(note.location, QStringLiteral("英语"));
                QCOMPARE(note.attachments.size(), 1);
                QVERIFY(QFileInfo::exists(note.attachments.first()));
                QVERIFY(!visibleWindowFor(manager, note.id));
            } else if (note.plainText.contains(QStringLiteral("语法正文"))) {
                grammarFound = true;
                QVERIFY(note.inLibrary);
                QCOMPARE(note.location, QStringLiteral("英语/语法"));
                QVERIFY(note.attachments.isEmpty());
                QVERIFY(note.contentHtml.contains(QStringLiteral("语法正文")));
                QVERIFY(!visibleWindowFor(manager, note.id));
            } else if (note.plainText.contains(QStringLiteral("学习计划正文"))) {
                planFound = true;
                QVERIFY(note.inLibrary);
                QCOMPARE(note.location, QStringLiteral("学习日记/2026"));
                QVERIFY(!visibleWindowFor(manager, note.id));
            }
        }
        QVERIFY(readingFound && grammarFound && planFound);

        QStringList copiedFiles;
        QDirIterator files(store.attachmentsRoot(), QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext())
            copiedFiles.append(files.next());
        QCOMPARE(copiedFiles.size(), 1);
        QVERIFY(!copiedFiles.first().endsWith(QStringLiteral(".pptx")));
        dialog->requestClose();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerManualSaveRequestedPersistsEditorAndGeometry()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    settings.setMemoryEnabled(false);
    Note note = makeNote(QStringLiteral("manual-save-note"), QStringLiteral("initial content"));
    note.geometry = QRect(100, 100, 480, 560);
    QVERIFY(store.save(note));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        QmlNoteWindowShell *window = visibleWindowFor(manager, note.id);
        QVERIFY(window);
        NoteEditorItem *editor = window->editor();
        QVERIFY(editor);

        activateNoteShell(window);
        QTRY_VERIFY_WITH_TIMEOUT(window->view()->isActive(), 1000);
        window->setEditing(true);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle();

        editor->setCursorPosition(editor->document()->characterCount() - 1);
        editor->insertPlainText(QStringLiteral(" ctrl-s"));
        const QRect moved(120, 130, 500, 580);
        window->setGeometry(moved);
        settle(15);

        // Neither text nor geometry has reached the store while the debounce
        // timers are still pending.
        QVERIFY(!store.loadAll().first().plainText.contains(QStringLiteral("ctrl-s")));
        QCOMPARE(store.loadAll().first().geometry, note.geometry);

        // Ctrl+S from the QML editor routes through the shell/model to
        // NoteManager::onManualSaveRequested, which flushes immediately.
        QTest::keyClick(window->view(), Qt::Key_S, Qt::ControlModifier);
        settle(20);
        QList<Note> saved = store.loadAll();
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().plainText.contains(QStringLiteral("ctrl-s")));
        QCOMPARE(saved.first().geometry, moved);
        QVERIFY(manager.notes().first().plainText.contains(QStringLiteral("ctrl-s")));
        QCOMPARE(manager.notes().first().geometry, moved);
        QCOMPARE(window->model()->saveState(), QStringLiteral("已保存"));

        // The host manualSaveRequested signal takes the same flush path.
        editor->setCursorPosition(editor->document()->characterCount() - 1);
        editor->insertPlainText(QStringLiteral(" signal"));
        settle(15);
        QVERIFY(!store.loadAll().first().plainText.contains(QStringLiteral("signal")));
        window->model()->requestManualSave();
        settle(20);
        saved = store.loadAll();
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().plainText.contains(QStringLiteral("signal")));
        QVERIFY(saved.first().plainText.contains(QStringLiteral("ctrl-s")));
        QCOMPARE(manager.notes().first().geometry, moved);
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerStartupMemoryExtractionWiring()
{
    MockHttpServer server;
    QVERIFY(server.listen());
    server.responder = [](const QByteArray &body) {
        return MockResponse{200, memoryResponseForBody(body), QByteArray(), 0};
    };
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = directory.path() + QStringLiteral("/opencode.json");
    const QString selectionPath = directory.path() + QStringLiteral("/ai.json");
    writeProviderConfig(configPath, server.port());
    writeAiSelection(selectionPath);

    {
        NoteStore store(directory.path() + QStringLiteral("/data"));
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        settings.setMemoryEnabled(true);
        const Note note = makeNote(QStringLiteral("startup-memory-note"),
                                   QStringLiteral("启动记忆抽取接线测试内容"));
        QVERIFY(store.save(note));

        NoteManager manager(&store, &settings);
        manager.memoryExtractor()->setOpenCodeConfigPath(configPath);
        manager.memoryExtractor()->setSelectionStorePath(selectionPath);
        manager.memoryExtractor()->setTimeoutMs(5000);
        manager.memoryExtractor()->setRetryBaseDelayMs(5);
        manager.load();
        MemoryStore memoryStore(store.databasePath());
        QCOMPARE(memoryStore.pendingNotes(manager.notes()).size(), 1);
        QSignalSpy finishedSpy(manager.memoryExtractor(), &MemoryExtractor::finished);

        manager.startMemoryExtractionOnStartup();
        QTRY_VERIFY_WITH_TIMEOUT(server.requests.size() == 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(memoryStore.pendingNotes(manager.notes()).isEmpty(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1, 5000);
        QVERIFY(!manager.memoryExtractor()->isActive());
        const QList<MemoryItem> memories = memoryStore.loadMemories(note.id);
        QVERIFY(!memories.isEmpty());
        const MemoryStats stats = memoryStore.stats(manager.notes());
        QCOMPARE(stats.extractedNotes, 1);
        QCOMPARE(stats.pendingNotes, 0);
        QVERIFY(stats.lastError.isEmpty());
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }

    // Disabled memory extraction must not queue work or send requests.
    QTemporaryDir disabledDirectory;
    QVERIFY(disabledDirectory.isValid());
    server.requests.clear();
    {
        NoteStore store(disabledDirectory.path() + QStringLiteral("/data"));
        Settings settings(disabledDirectory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        settings.setMemoryEnabled(false);
        QVERIFY(store.save(makeNote(QStringLiteral("disabled-memory-note"),
                                    QStringLiteral("禁用记忆抽取"))));

        NoteManager manager(&store, &settings);
        manager.memoryExtractor()->setOpenCodeConfigPath(configPath);
        manager.memoryExtractor()->setSelectionStorePath(selectionPath);
        manager.load();
        manager.startMemoryExtractionOnStartup();
        settle(120);
        QCOMPARE(server.requests.size(), 0);
        MemoryStore memoryStore(store.databasePath());
        QCOMPARE(memoryStore.pendingNotes(manager.notes()).size(), 1);
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

void TestQmlIntegration::noteManagerUpdateFlowAndPreferencesState()
{
    const QString version = QStringLiteral("0.7.99");
    const QByteArray packageBytes("DNote update package bytes integration");
    const QString downloadName = QStringLiteral("DNote-0.7.99-linux.deb");
    const QString releaseNotes = QStringLiteral("更新说明：重要修复");

    MockHttpServer server;
    QVERIFY(server.listen());
    const QString serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
    const QString downloadUrl = serverUrl + QStringLiteral("/downloads/") + downloadName;
    server.responder = [&](const QByteArray &) {
        if (server.lastRequestLine.contains("/api/v1/update/latest")) {
            return MockResponse{
                200, updateManifest(version, downloadUrl, packageBytes, releaseNotes),
                QByteArray(), 0};
        }
        if (server.lastRequestLine.contains("/downloads/" + downloadName.toUtf8()))
            return MockResponse{200, packageBytes, QByteArray(), 0};
        return MockResponse{404, QByteArrayLiteral("not found"), QByteArray(), 0};
    };

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
    settings.setFirstRun(false);
    settings.setMemoryEnabled(false);
    settings.setUpdateServerUrl(serverUrl);
    settings.setUpdateChannel(QStringLiteral("stable"));
    settings.setSkippedUpdateVersion(QString());
    settings.setLastUpdateCheck(QDateTime());
    settings.setAutoCheckUpdates(true);
    QVERIFY(store.save(makeNote(QStringLiteral("update-note"), QStringLiteral("update body"))));

    {
        NoteManager manager(&store, &settings);
        manager.load();
        manager.showPreferences();
        QmlPreferencesWindow *preferences = manager.findChild<QmlPreferencesWindow *>();
        QVERIFY(preferences);
        PreferencesViewModel *model = preferencesModel(preferences);
        QVERIFY(model);
        QVERIFY(model->updateAutoCheck());
        QCOMPARE(model->updateCurrentVersionLabel(),
                 QStringLiteral("当前版本 %1").arg(QStringLiteral(DNOTE_VERSION)));
        QCOMPARE(model->updateStatusMessage(), QStringLiteral("尚未检查更新。"));
        QVERIFY(!model->updateDownloadVisible());
        QVERIFY(!model->updateSkipVisible());

        // QML preferences action -> manager checkForUpdates -> local mock server.
        model->checkUpdate();
        QTRY_COMPARE_WITH_TIMEOUT(model->updateStatusMessage(),
                                  QStringLiteral("发现新版本 %1").arg(version), 5000);
        QVERIFY(model->updateDownloadVisible());
        QVERIFY(model->updateSkipVisible());
        QVERIFY(model->updateReleaseNotesVisible());
        QCOMPARE(model->updateReleaseNotes(), releaseNotes);
        QVERIFY(settings.lastUpdateCheck().isValid());
        QVERIFY(server.requests.size() >= 1);
        QVERIFY(server.requests.last().startsWith("GET /api/v1/update/latest?"));

        // Skip the available version from the QML preferences action.
        model->skipUpdateVersion();
        QCOMPARE(model->updateStatusMessage(),
                 QStringLiteral("已跳过版本 %1；有新版本时会再次提示。").arg(version));
        QCOMPARE(settings.skippedUpdateVersion(), version);
        QVERIFY(!model->updateDownloadVisible());
        QVERIFY(!model->updateSkipVisible());
        QVERIFY(!model->updateReleaseNotesVisible());

        // A manual check ignores the skipped version and offers the update again.
        model->checkUpdate();
        QTRY_COMPARE_WITH_TIMEOUT(model->updateStatusMessage(),
                                  QStringLiteral("发现新版本 %1").arg(version), 5000);
        QVERIFY(model->updateDownloadVisible());
        QVERIFY(model->updateSkipVisible());

        // Download and verify the package from the local mock server.
        model->downloadUpdate();
        QTRY_COMPARE_WITH_TIMEOUT(
            model->updateStatusMessage(),
            QStringLiteral("更新包 %1 已下载并校验，可以安装。").arg(version), 5000);
        QVERIFY(!model->updateDownloadVisible());
        QVERIFY(!model->updateSkipVisible());
        QVERIFY(model->updateInstallVisible());
        bool sawDownloadRequest = false;
        for (const QByteArray &request : server.requests) {
            if (request.startsWith("GET /downloads/" + downloadName.toUtf8()))
                sawDownloadRequest = true;
        }
        QVERIFY(sawDownloadRequest);
        const QString downloadedPath =
            QDir(UpdateService::defaultDownloadDirectory()).filePath(downloadName);
        QFile downloaded(downloadedPath);
        QVERIFY2(downloaded.open(QIODevice::ReadOnly), qPrintable(downloadedPath));
        QCOMPARE(downloaded.readAll(), packageBytes);
        downloaded.close();
        QVERIFY(QFile::remove(downloadedPath));

        // Startup auto check is throttled for 24h after the recent successful check.
        const int requestsAfterDownload = server.requests.size();
        manager.checkForUpdatesOnStartup();
        QTest::qWait(120);
        QCOMPARE(server.requests.size(), requestsAfterDownload);

        // QML preferences toggle persists through NoteManager to Settings and
        // disables the startup check even when the throttle window is cleared.
        model->toggleUpdateAutoCheck();
        QVERIFY(!model->updateAutoCheck());
        QVERIFY(!settings.autoCheckUpdates());
        settings.setLastUpdateCheck(QDateTime());
        const int requestsWhileDisabled = server.requests.size();
        manager.checkForUpdatesOnStartup();
        QTest::qWait(120);
        QCOMPARE(server.requests.size(), requestsWhileDisabled);

        // Re-enabling schedules the startup check again; the skipped version
        // suppresses the automatic prompt while still reporting the skip.
        model->toggleUpdateAutoCheck();
        QVERIFY(model->updateAutoCheck());
        QVERIFY(settings.autoCheckUpdates());
        manager.checkForUpdatesOnStartup();
        QTRY_COMPARE_WITH_TIMEOUT(
            model->updateStatusMessage(),
            QStringLiteral("已跳过版本 %1；有新版本时会再次提示。").arg(version), 5000);
        QVERIFY(server.requests.size() > requestsWhileDisabled);
        QVERIFY(settings.lastUpdateCheck().isValid());
        QVERIFY(!model->updateDownloadVisible());
        QVERIFY(!model->updateSkipVisible());

        // A second startup call within 24h is throttled.
        const int requestsAfterAutoCheck = server.requests.size();
        manager.checkForUpdatesOnStartup();
        QTest::qWait(120);
        QCOMPARE(server.requests.size(), requestsAfterAutoCheck);
        QVERIFY2(qmlRuntimeOf(manager)->loadErrors().isEmpty(),
                 qPrintable(describeErrors(qmlRuntimeOf(manager)->loadErrors())));
    }
    closeNoteWindows();
}

QTEST_MAIN(TestQmlIntegration)
#include "tst_qml_integration.moc"
