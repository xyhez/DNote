#include "LibraryViewModel.h"
#include "QmlPreferencesWindow.h"
#include "PreferencesViewModel.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QMetaObject>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <functional>

namespace {

QtMessageHandler g_previousHandler = nullptr;
QStringList g_capturedWarnings;

void captureWarningsHandler(QtMsgType type, const QMessageLogContext &context,
                            const QString &message)
{
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        g_capturedWarnings.append(message);
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

struct WarningCapture
{
    WarningCapture()
    {
        g_capturedWarnings.clear();
        g_previousHandler = qInstallMessageHandler(captureWarningsHandler);
    }
    ~WarningCapture()
    {
        qInstallMessageHandler(g_previousHandler);
        g_previousHandler = nullptr;
    }
    QStringList warnings() const { return g_capturedWarnings; }
};

} // namespace

class TestQmlPreferences : public QObject
{
    Q_OBJECT

private slots:
    void loadsCleanlyAndExposesDom();
    void navigationAndActionSignals();
    void sidebarIconsAndQuitButtonMatchLegacy();
    void shortcutSettersEditingAndValidation();
    void shortcutRealKeyRecording();
    void generalFontAndDockControls();
    void aiProvidersSelectionAndMemory();
    void comboPopupMouseScrollingAndDismissal();
    void cloudSyncControlsAndSignals();
    void realTextInputEditingAndMemoryToggles();
    void updateFlowStatesAndSignals();
    void embeddedLibraryFlow();
    void visibilityAndEscape();

private:
    static QObject *findByObjectName(QmlPreferencesWindow &window, const QString &name)
    {
        if (!window.view() || !window.view()->rootObject())
            return nullptr;
        return window.view()->rootObject()->findChild<QObject *>(name);
    }

    static PreferencesViewModel *viewModel(QmlPreferencesWindow &window)
    {
        if (!window.view())
            return nullptr;
        QObject *object = window.view()->rootContext()
                              ->contextProperty(QStringLiteral("preferencesModel"))
                              .value<QObject *>();
        return qobject_cast<PreferencesViewModel *>(object);
    }

    static bool invokeNoArg(QObject *object, const char *method)
    {
        return object && QMetaObject::invokeMethod(object, method);
    }

    static bool invokeClick(QObject *object)
    {
        return invokeNoArg(object, "click");
    }

    static bool invokeString(QObject *object, const char *method, const QString &value)
    {
        return object
            && QMetaObject::invokeMethod(object, method,
                                         Q_ARG(QVariant, QVariant(value)));
    }

    static bool invokeInt(QObject *object, const char *method, int value)
    {
        return object
            && QMetaObject::invokeMethod(object, method,
                                         Q_ARG(QVariant, QVariant(value)));
    }

    static bool colorEquals(QObject *object, const QString &expected)
    {
        if (!object)
            return false;
        QColor actual = object->property("color").value<QColor>();
        if (!actual.isValid())
            actual = QColor(object->property("color").toString());
        return actual == QColor(expected);
    }

    static void collectVisualItems(QQuickItem *item, const QString &name,
                                   QList<QObject *> &out)
    {
        if (!item)
            return;
        if (item->objectName() == name)
            out.append(item);
        const QList<QQuickItem *> children = item->childItems();
        for (QQuickItem *child : children)
            collectVisualItems(child, name, out);
    }

    static QList<QObject *> visualFindAll(QmlPreferencesWindow &window,
                                          const QString &name)
    {
        QList<QObject *> out;
        if (!window.view())
            return out;
        collectVisualItems(qobject_cast<QQuickItem *>(window.view()->rootObject()),
                           name, out);
        return out;
    }

    static QObject *childByName(QObject *parent, const QString &name)
    {
        if (!parent)
            return nullptr;
        if (auto *item = qobject_cast<QQuickItem *>(parent)) {
            QList<QObject *> out;
            collectVisualItems(item, name, out);
            if (!out.isEmpty())
                return out.first();
        }
        return parent->findChild<QObject *>(name);
    }

    static QList<QObject *> rowsById(QmlPreferencesWindow &window)
    {
        return visualFindAll(window, QStringLiteral("libraryNoteRow"));
    }

    static QObject *rowForId(QmlPreferencesWindow &window, const QString &id)
    {
        for (QObject *row : rowsById(window)) {
            if (row->property("noteId").toString() == id)
                return row;
        }
        return nullptr;
    }

    static QObject *visualFindOne(QmlPreferencesWindow &window, const QString &name)
    {
        const QList<QObject *> all = visualFindAll(window, name);
        if (!all.isEmpty())
            return all.first();
        return findByObjectName(window, name);
    }

    static QObject *visualFindByProperty(QmlPreferencesWindow &window,
                                        const QString &name, const char *property,
                                        const QString &value)
    {
        const QList<QObject *> all = visualFindAll(window, name);
        for (QObject *object : all) {
            if (object->property(property).toString() == value)
                return object;
        }
        return nullptr;
    }

    static QPoint sceneCenter(QmlPreferencesWindow &window, QObject *object)
    {
        Q_UNUSED(window);
        auto *item = qobject_cast<QQuickItem *>(object);
        if (!item)
            return QPoint();
        return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0))
            .toPoint();
    }

    static bool clickItem(QmlPreferencesWindow &window, QObject *object)
    {
        if (!window.view() || !object)
            return false;
        auto *item = qobject_cast<QQuickItem *>(object);
        if (!item || !item->isVisible() || item->width() <= 0 || item->height() <= 0)
            return false;
        const QPoint pos = sceneCenter(window, object);
        if (pos.x() < 0 || pos.y() < 0 || pos.x() >= window.view()->width()
            || pos.y() >= window.view()->height()) {
            return false;
        }
        QTest::mouseClick(window.view(), Qt::LeftButton, Qt::NoModifier, pos);
        QCoreApplication::processEvents();
        return true;
    }

    static bool clickAt(QmlPreferencesWindow &window, const QPoint &position)
    {
        if (!window.view())
            return false;
        QTest::mouseClick(window.view(), Qt::LeftButton, Qt::NoModifier, position);
        QCoreApplication::processEvents();
        return true;
    }

    static bool replaceInputText(QmlPreferencesWindow &window, const QString &inputName,
                                 const QString &value)
    {
        QObject *inner = visualFindOne(window, inputName + QStringLiteral("_textInput"));
        if (!inner)
            return false;
        if (!clickItem(window, inner))
            return false;
        auto *item = qobject_cast<QQuickItem *>(inner);
        if (!item || !item->hasActiveFocus())
            return false;
        QTest::keyClick(window.view(), Qt::Key_A, Qt::ControlModifier);
        QCoreApplication::processEvents();
        for (const QChar ch : value) {
            if (ch.unicode() > 0x7f)
                return false;
            QTest::keyClick(window.view(), ch.toLatin1());
            QCoreApplication::processEvents();
        }
        return true;
    }

    static void preparePage(QmlPreferencesWindow &window, int page)
    {
        window.show();
        PreferencesViewModel *model = viewModel(window);
        if (model)
            model->setCurrentPage(page);
        QCoreApplication::processEvents();
        QTest::qWait(40);
    }
};

void TestQmlPreferences::loadsCleanlyAndExposesDom()
{
    WarningCapture capture;
    QmlPreferencesWindow window;
    QVERIFY2(window.loadErrors().isEmpty(),
             qPrintable(window.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY(window.view());
    QVERIFY(window.view()->rootObject());
    QCOMPARE(window.view()->width(), 920);
    QCOMPARE(window.view()->height(), 640);
    QCOMPARE(window.windowTitle(), QStringLiteral("功能中心"));

    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(40);
    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));

    QObject *root = window.view()->rootObject();
    QCOMPARE(root->objectName(), QStringLiteral("preferencesWindowRoot"));
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    LibraryViewModel *library = window.libraryModel();
    QVERIFY(library);
    if (QCoreApplication::applicationVersion().isEmpty())
        QCOMPARE(model->appVersion(), QStringLiteral("未知"));
    else
        QCOMPARE(model->appVersion(), QCoreApplication::applicationVersion());

    const QStringList requiredObjects = {
        QStringLiteral("featureCard"),
        QStringLiteral("featureSidebar"),
        QStringLiteral("featureCloseButton"),
        QStringLiteral("featurePages"),
        QStringLiteral("featureScroll"),
        QStringLiteral("featureNavButton0"),
        QStringLiteral("featureNavButton1"),
        QStringLiteral("featureNavButton2"),
        QStringLiteral("featureNavButton3"),
        QStringLiteral("featureNavButton4"),
        QStringLiteral("featureNavButton5"),
        QStringLiteral("featureNavButton6"),
        QStringLiteral("featureNavButton7"),
        QStringLiteral("featureNavButton8"),
        QStringLiteral("quitButton"),
        QStringLiteral("actionNewNoteButton"),
        QStringLiteral("actionShowAllButton"),
        QStringLiteral("actionHideAllButton"),
        QStringLiteral("actionLibraryButton"),
        QStringLiteral("actionRecallButton"),
        QStringLiteral("actionImportMarkdownButton"),
        QStringLiteral("actionImportFolderButton"),
        QStringLiteral("actionExportMarkdownButton"),
        QStringLiteral("defaultFontButton"),
        QStringLiteral("resetFontButton"),
        QStringLiteral("dockAtEdgesCheckbox"),
        QStringLiteral("embeddedLibrary"),
        QStringLiteral("libraryPanel"),
        QStringLiteral("libraryCountLabel"),
        QStringLiteral("libraryFolderTree"),
        QStringLiteral("libraryNoteScroll"),
        QStringLiteral("libraryRowsContainer"),
        QStringLiteral("libraryEmptyLabel"),
        QStringLiteral("dataCountsLabel"),
        QStringLiteral("openDataDirButton"),
        QStringLiteral("aiProviderCombo"),
        QStringLiteral("aiModelCombo"),
        QStringLiteral("aiStatusLabel"),
        QStringLiteral("aiTranslateShortcutEdit"),
        QStringLiteral("aiExplainShortcutEdit"),
        QStringLiteral("memoryEnabledCheckbox"),
        QStringLiteral("memoryStatusLabel"),
        QStringLiteral("organizeMemoryButton"),
        QStringLiteral("newShortcutEdit"),
        QStringLiteral("showAllShortcutEdit"),
        QStringLiteral("hideAllShortcutEdit"),
        QStringLiteral("recallShortcutEdit"),
        QStringLiteral("featureCenterShortcutEdit"),
        QStringLiteral("restoreDefaultsButton"),
        QStringLiteral("cloudServerEdit"),
        QStringLiteral("cloudUserEdit"),
        QStringLiteral("cloudPasswordEdit"),
        QStringLiteral("cloudStatusLabel"),
        QStringLiteral("cloudLoginButton"),
        QStringLiteral("cloudRegisterButton"),
        QStringLiteral("cloudLogoutButton"),
        QStringLiteral("cloudUploadButton"),
        QStringLiteral("cloudRestoreButton"),
        QStringLiteral("cloudCancelButton"),
        QStringLiteral("cloudAutoSyncCheckbox"),
        QStringLiteral("updateCurrentVersionLabel"),
        QStringLiteral("updateStatusLabel"),
        QStringLiteral("updateNotesLabel"),
        QStringLiteral("updateInstallHintLabel"),
        QStringLiteral("updateProgressBar"),
        QStringLiteral("updateCheckButton"),
        QStringLiteral("updateDownloadButton"),
        QStringLiteral("updateCancelButton"),
        QStringLiteral("updateInstallButton"),
        QStringLiteral("updateSkipButton"),
        QStringLiteral("updateAutoCheckCheckbox"),
        QStringLiteral("shortcutHintLabel"),
        QStringLiteral("comboPopupOverlay"),
        QStringLiteral("comboPopup"),
        QStringLiteral("comboPopupList"),
        QStringLiteral("fontPicker"),
        QStringLiteral("fontPickerCancelButton"),
    };
    for (const QString &name : requiredObjects)
        QVERIFY2(findByObjectName(window, name), qPrintable(name));

    QObject *pages = findByObjectName(window, QStringLiteral("featurePages"));
    QCOMPARE(pages->property("count").toInt(), 9);
    QCOMPARE(pages->property("currentIndex").toInt(), 0);
    QObject *nav0 = findByObjectName(window, QStringLiteral("featureNavButton0"));
    QVERIFY(nav0->property("checked").toBool());
    QObject *nav1 = findByObjectName(window, QStringLiteral("featureNavButton1"));
    QVERIFY(!nav1->property("checked").toBool());

    QObject *fontButton = findByObjectName(window, QStringLiteral("defaultFontButton"));
    QCOMPARE(fontButton->property("text").toString(),
             QStringLiteral("JetBrains Mono（内置）"));
    model->setCurrentPage(3);
    QCoreApplication::processEvents();
    QObject *resetFont = findByObjectName(window, QStringLiteral("resetFontButton"));
    QVERIFY(!resetFont->property("visible").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("dockAtEdgesCheckbox"))
                 ->property("checked").toBool());
    QVERIFY(findByObjectName(window, QStringLiteral("updateAutoCheckCheckbox"))
                ->property("checked").toBool());
    QVERIFY(findByObjectName(window, QStringLiteral("memoryEnabledCheckbox"))
                ->property("checked").toBool());
    QVERIFY(findByObjectName(window, QStringLiteral("organizeMemoryButton"))
                ->property("enabled").toBool());

    QObject *serverEdit = findByObjectName(window, QStringLiteral("cloudServerEdit"));
    QObject *userEdit = findByObjectName(window, QStringLiteral("cloudUserEdit"));
    QObject *passwordEdit = findByObjectName(window, QStringLiteral("cloudPasswordEdit"));
    QObject *cloudStatus = findByObjectName(window, QStringLiteral("cloudStatusLabel"));
    QCOMPARE(serverEdit->property("text").toString(),
             QStringLiteral("https://8.141.113.19"));
    QVERIFY(userEdit->property("text").toString().isEmpty());
    QVERIFY(passwordEdit->property("passwordMode").toBool());
    QCOMPARE(passwordEdit->property("echoMode").toInt(), 2);
    QCOMPARE(cloudStatus->property("text").toString(),
             QStringLiteral("登录后可将便签、记忆和图片保存到云端；密码不会保存。"));
    QVERIFY(findByObjectName(window, QStringLiteral("cloudLoginButton"))
                ->property("enabled").toBool());
    QVERIFY(findByObjectName(window, QStringLiteral("cloudRegisterButton"))
                ->property("enabled").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("cloudLogoutButton"))
                 ->property("enabled").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("cloudUploadButton"))
                 ->property("enabled").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("cloudRestoreButton"))
                 ->property("enabled").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("cloudCancelButton"))
                 ->property("enabled").toBool());
    QVERIFY(findByObjectName(window, QStringLiteral("cloudAutoSyncCheckbox"))
                ->property("checked").toBool());

    QCOMPARE(findByObjectName(window, QStringLiteral("aiStatusLabel"))
                 ->property("text").toString(),
             QStringLiteral("只读读取 OpenCode 配置，API Key 不由 DNote 保存。"));
    QObject *providerCombo = findByObjectName(window, QStringLiteral("aiProviderCombo"));
    QObject *modelCombo = findByObjectName(window, QStringLiteral("aiModelCombo"));
    QCOMPARE(providerCombo->property("count").toInt(), 0);
    QCOMPARE(modelCombo->property("count").toInt(), 0);
    QCOMPARE(providerCombo->property("currentIndex").toInt(), -1);
    QCOMPARE(modelCombo->property("currentIndex").toInt(), -1);

    QCOMPARE(findByObjectName(window, QStringLiteral("dataCountsLabel"))
                 ->property("text").toString(),
             QStringLiteral("0 张使用中 · 0 张已入库"));
    QCOMPARE(findByObjectName(window, QStringLiteral("memoryStatusLabel"))
                 ->property("text").toString(),
             QStringLiteral("已整理 0 篇 · 待整理 0 篇"));
    QCOMPARE(findByObjectName(window, QStringLiteral("libraryCountLabel"))
                 ->property("text").toString(),
             QStringLiteral("0 张"));
    window.showLibraryPage();
    QCoreApplication::processEvents();
    QObject *emptyLabel = findByObjectName(window, QStringLiteral("libraryEmptyLabel"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("暂无便签"));
    model->setCurrentPage(0);
    QCoreApplication::processEvents();

    QCOMPARE(findByObjectName(window, QStringLiteral("newShortcutEdit"))
                 ->property("text").toString(),
             QString());
    QCOMPARE(findByObjectName(window, QStringLiteral("showAllShortcutEdit"))
                 ->property("text").toString(),
             QString());
    QCOMPARE(findByObjectName(window, QStringLiteral("hideAllShortcutEdit"))
                 ->property("text").toString(),
             QString());
    QCOMPARE(findByObjectName(window, QStringLiteral("recallShortcutEdit"))
                 ->property("text").toString(),
             QStringLiteral("Ctrl+I"));
    QCOMPARE(findByObjectName(window, QStringLiteral("featureCenterShortcutEdit"))
                 ->property("text").toString(),
             QStringLiteral("Alt+6"));
    QCOMPARE(findByObjectName(window, QStringLiteral("aiTranslateShortcutEdit"))
                 ->property("text").toString(),
             QStringLiteral("Alt+4"));
    QCOMPARE(findByObjectName(window, QStringLiteral("aiExplainShortcutEdit"))
                 ->property("text").toString(),
             QStringLiteral("Alt+5"));
    QVERIFY(!findByObjectName(window, QStringLiteral("shortcutHintLabel"))
                 ->property("visible").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("fontPicker"))
                 ->property("visible").toBool());

    model->setCurrentPage(8);
    QCoreApplication::processEvents();
    QObject *currentLabel =
        findByObjectName(window, QStringLiteral("updateCurrentVersionLabel"));
    QVERIFY(currentLabel->property("text").toString().contains(
        QStringLiteral("当前版本")));
    QCOMPARE(findByObjectName(window, QStringLiteral("updateStatusLabel"))
                 ->property("text").toString(),
             QStringLiteral("尚未检查更新。"));
    QObject *notesLabel = findByObjectName(window, QStringLiteral("updateNotesLabel"));
    QVERIFY(!notesLabel->property("visible").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("updateInstallHintLabel"))
                 ->property("visible").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("updateProgressBar"))
                 ->property("visible").toBool());
    for (const char *name : {"updateDownloadButton", "updateCancelButton",
                             "updateInstallButton", "updateSkipButton"}) {
        QVERIFY2(!findByObjectName(window, QString::fromLatin1(name))
                      ->property("visible").toBool(),
                 name);
    }
    QVERIFY(findByObjectName(window, QStringLiteral("updateCheckButton"))
                ->property("enabled").toBool());
    QVERIFY(findByObjectName(window, QStringLiteral("updateAutoCheckCheckbox"))
                ->property("enabled").toBool());

    model->setCurrentPage(0);
    QCoreApplication::processEvents();
    for (int page = 0; page < 9; ++page) {
        model->setCurrentPage(page);
        QCoreApplication::processEvents();
        QTest::qWait(10);
    }
    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));
    model->setCurrentPage(0);
    window.hide();
}

void TestQmlPreferences::navigationAndActionSignals()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QObject *pages = findByObjectName(window, QStringLiteral("featurePages"));
    QVERIFY(pages);

    const QStringList pageNames = {
        QStringLiteral("actionsPage"),
        QStringLiteral("embeddedLibrary"),
        QStringLiteral("transferPage"),
        QStringLiteral("generalPage"),
        QStringLiteral("shortcutsPage"),
        QStringLiteral("dataPage"),
        QStringLiteral("aiPage"),
        QStringLiteral("cloudPage"),
        QStringLiteral("updatePage"),
    };
    for (int index = 0; index < 9; ++index) {
        QObject *nav = findByObjectName(
            window, QStringLiteral("featureNavButton%1").arg(index));
        QVERIFY(nav);
        QVERIFY(QMetaObject::invokeMethod(nav, "click"));
        QCOMPARE(model->currentPage(), index);
        QCOMPARE(pages->property("currentIndex").toInt(), index);
        QVERIFY2(nav->property("checked").toBool(), qPrintable(nav->objectName()));
        for (int other = 0; other < 9; ++other) {
            QObject *otherNav = findByObjectName(
                window, QStringLiteral("featureNavButton%1").arg(other));
            QCOMPARE(otherNav->property("checked").toBool(), other == index);
        }
        for (int pageIndex = 0; pageIndex < 9; ++pageIndex) {
            QObject *page = findByObjectName(window, pageNames.at(pageIndex));
            QVERIFY2(page, qPrintable(pageNames.at(pageIndex)));
            QCOMPARE(page->property("visible").toBool(), pageIndex == index);
        }
        QObject *activePage = findByObjectName(window, pageNames.at(index));
        QVERIFY2(activePage->property("height").toReal() > 100.0,
                 qPrintable(pageNames.at(index)));
    }
    QObject *scroll = findByObjectName(window, QStringLiteral("featureScroll"));
    QVERIFY(scroll);
    QVERIFY(scroll->property("contentHeight").toReal() > 100.0);
    QVERIFY(pages->property("height").toReal() > 100.0);

    model->setCurrentPage(0);
    window.showLibraryPage();
    QCOMPARE(model->currentPage(), 1);
    QVERIFY(findByObjectName(window, QStringLiteral("featureNavButton1"))
                ->property("checked").toBool());
    QVERIFY(findByObjectName(window, QStringLiteral("embeddedLibrary"))
                ->property("visible").toBool());
    QVERIFY(!findByObjectName(window, QStringLiteral("actionsPage"))
                 ->property("visible").toBool());

    QSignalSpy newNoteSpy(&window, &QmlPreferencesWindow::newNoteRequested);
    QSignalSpy showAllSpy(&window, &QmlPreferencesWindow::showAllRequested);
    QSignalSpy hideAllSpy(&window, &QmlPreferencesWindow::hideAllRequested);
    QSignalSpy librarySpy(&window, &QmlPreferencesWindow::libraryRequested);
    QSignalSpy recallSpy(&window, &QmlPreferencesWindow::recallRequested);
    QSignalSpy importMarkdownSpy(&window,
                                 &QmlPreferencesWindow::importMarkdownRequested);
    QSignalSpy importFolderSpy(&window,
                               &QmlPreferencesWindow::importLibraryFolderRequested);
    QSignalSpy exportMarkdownSpy(&window,
                                 &QmlPreferencesWindow::exportMarkdownRequested);
    QSignalSpy quitSpy(&window, &QmlPreferencesWindow::quitRequested);

    auto checkAction = [&](const QString &objectName, QSignalSpy &spy) {
        QObject *button = findByObjectName(window, objectName);
        QVERIFY2(button, qPrintable(objectName));
        QVERIFY2(invokeClick(button), qPrintable(objectName));
        QCOMPARE(spy.count(), 1);
    };
    checkAction(QStringLiteral("actionNewNoteButton"), newNoteSpy);
    checkAction(QStringLiteral("actionShowAllButton"), showAllSpy);
    checkAction(QStringLiteral("actionHideAllButton"), hideAllSpy);
    checkAction(QStringLiteral("actionLibraryButton"), librarySpy);
    checkAction(QStringLiteral("actionRecallButton"), recallSpy);
    checkAction(QStringLiteral("actionImportMarkdownButton"), importMarkdownSpy);
    checkAction(QStringLiteral("actionImportFolderButton"), importFolderSpy);
    checkAction(QStringLiteral("actionExportMarkdownButton"), exportMarkdownSpy);
    checkAction(QStringLiteral("quitButton"), quitSpy);
}

void TestQmlPreferences::sidebarIconsAndQuitButtonMatchLegacy()
{
    WarningCapture capture;
    QmlPreferencesWindow window;
    window.show();
    QCoreApplication::processEvents();
    QTest::qWait(60);

    const QStringList expectedIcons = {
        QStringLiteral("plus"),
        QStringLiteral("folder-open"),
        QStringLiteral("markdown"),
        QStringLiteral("settings-2"),
        QStringLiteral("keyboard"),
        QStringLiteral("database"),
        QStringLiteral("sparkles"),
        QStringLiteral("cloud"),
        QStringLiteral("rotate-ccw"),
    };
    for (int index = 0; index < expectedIcons.size(); ++index) {
        QObject *nav = findByObjectName(
            window, QStringLiteral("featureNavButton%1").arg(index));
        QVERIFY(nav);
        QCOMPARE(nav->property("iconName").toString(), expectedIcons.at(index));
        QObject *icon = nav->findChild<QObject *>(QStringLiteral("prefsNavIcon"));
        QVERIFY2(icon, qPrintable(QString::number(index)));
        QCOMPARE(icon->property("iconName").toString(), expectedIcons.at(index));
        QObject *image = icon->findChild<QObject *>(QStringLiteral("prefsIconImage"));
        QVERIFY2(image, qPrintable(QString::number(index)));
        QTRY_COMPARE_WITH_TIMEOUT(image->property("status").toInt(), 1, 1000);
        QVERIFY(QFile::exists(QStringLiteral(":/icons/lucide/%1.svg")
                                  .arg(expectedIcons.at(index))));
    }

    QObject *quitButton = findByObjectName(window, QStringLiteral("quitButton"));
    QVERIFY(quitButton);
    QCOMPARE(quitButton->property("iconName").toString(), QStringLiteral("power"));
    QCOMPARE(quitButton->property("width").toInt(), 32);
    QCOMPARE(quitButton->property("height").toInt(), 32);
    QVERIFY(quitButton->property("glyph").toString().isEmpty());
    QObject *quitIcon = quitButton->findChild<QObject *>(
        QStringLiteral("prefsButtonIcon"));
    QVERIFY(quitIcon);
    QObject *quitImage = quitIcon->findChild<QObject *>(
        QStringLiteral("prefsIconImage"));
    QVERIFY(quitImage);
    QTRY_COMPARE_WITH_TIMEOUT(quitImage->property("status").toInt(), 1, 1000);
    QVERIFY(QFile::exists(QStringLiteral(":/icons/lucide/power.svg")));

    QObject *closeButton = findByObjectName(window, QStringLiteral("featureCloseButton"));
    QVERIFY(closeButton);
    QCOMPARE(closeButton->property("iconName").toString(), QStringLiteral("x"));
    QCOMPARE(closeButton->property("width").toInt(), 28);
    QCOMPARE(closeButton->property("height").toInt(), 28);

    QObject *footer = findByObjectName(window, QStringLiteral("sidebarFooter"));
    QVERIFY(footer);
    QCOMPARE(footer->property("height").toReal(), 43.0);
    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));
}

void TestQmlPreferences::shortcutSettersEditingAndValidation()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);

    QSignalSpy shortcutsSpy(&window, &QmlPreferencesWindow::shortcutsChanged);
    QSignalSpy recallSpy(&window, &QmlPreferencesWindow::recallShortcutChanged);
    QSignalSpy featureSpy(&window,
                          &QmlPreferencesWindow::featureCenterShortcutChanged);
    QSignalSpy aiSpy(&window, &QmlPreferencesWindow::aiShortcutsChanged);
    QSignalSpy restoreSpy(&window,
                          &QmlPreferencesWindow::restoreDefaultsRequested);

    QObject *newEdit = findByObjectName(window, QStringLiteral("newShortcutEdit"));
    QObject *showEdit = findByObjectName(window, QStringLiteral("showAllShortcutEdit"));
    QObject *hideEdit = findByObjectName(window, QStringLiteral("hideAllShortcutEdit"));
    QObject *recallEdit = findByObjectName(window, QStringLiteral("recallShortcutEdit"));
    QObject *featureEdit = findByObjectName(
        window, QStringLiteral("featureCenterShortcutEdit"));
    QObject *translateEdit = findByObjectName(
        window, QStringLiteral("aiTranslateShortcutEdit"));
    QObject *explainEdit = findByObjectName(
        window, QStringLiteral("aiExplainShortcutEdit"));
    QObject *hintLabel = findByObjectName(window, QStringLiteral("shortcutHintLabel"));
    QVERIFY(newEdit && showEdit && hideEdit && recallEdit && featureEdit);
    QVERIFY(translateEdit && explainEdit && hintLabel);

    window.setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                        QKeySequence(QStringLiteral("Alt+2")),
                        QKeySequence(QStringLiteral("Alt+3")));
    window.setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    window.setFeatureCenterShortcut(QKeySequence(QStringLiteral("Alt+6")));
    window.setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                          QKeySequence(QStringLiteral("Alt+5")));
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Alt+1"));
    QCOMPARE(showEdit->property("text").toString(), QStringLiteral("Alt+2"));
    QCOMPARE(hideEdit->property("text").toString(), QStringLiteral("Alt+3"));
    QCOMPARE(recallEdit->property("text").toString(), QStringLiteral("Ctrl+I"));
    QCOMPARE(featureEdit->property("text").toString(), QStringLiteral("Alt+6"));
    QCOMPARE(translateEdit->property("text").toString(), QStringLiteral("Alt+4"));
    QCOMPARE(explainEdit->property("text").toString(), QStringLiteral("Alt+5"));
    QCOMPARE(shortcutsSpy.count(), 0);
    QCOMPARE(recallSpy.count(), 0);
    QCOMPARE(featureSpy.count(), 0);
    QCOMPARE(aiSpy.count(), 0);

    QVERIFY(invokeString(newEdit, "commitSequence", QStringLiteral("Ctrl+Shift+F")));
    QCOMPARE(shortcutsSpy.count(), 1);
    {
        const QList<QVariant> args = shortcutsSpy.takeFirst();
        QCOMPARE(args.at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        QCOMPARE(args.at(1).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+2")));
        QCOMPARE(args.at(2).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+3")));
    }
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Ctrl+Shift+F"));
    QVERIFY(!hintLabel->property("visible").toBool());

    // Reserved editor shortcut is rejected and the displayed value stays old.
    QVERIFY(invokeString(newEdit, "commitSequence", QStringLiteral("Ctrl+B")));
    QCOMPARE(shortcutsSpy.count(), 0);
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Ctrl+Shift+F"));
    QVERIFY(hintLabel->property("visible").toBool());
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("该快捷键已被其他功能占用")));
    QVERIFY(!model->shortcutHint().isEmpty());

    // Missing modifier is rejected with the modifier message.
    QVERIFY(invokeString(recallEdit, "commitSequence", QStringLiteral("A")));
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("快捷键至少需要 Ctrl/Alt/Meta 修饰键，或使用 F1–F12")));
    QCOMPARE(recallEdit->property("text").toString(), QStringLiteral("Ctrl+I"));
    QCOMPARE(recallSpy.count(), 0);

    // Conflicts with other global shortcuts are rejected.
    QVERIFY(invokeString(recallEdit, "commitSequence", QStringLiteral("Alt+2")));
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("该快捷键已被其他功能占用")));
    QCOMPARE(recallEdit->property("text").toString(), QStringLiteral("Ctrl+I"));
    QVERIFY(invokeString(featureEdit, "commitSequence",
                         QStringLiteral("Ctrl+Shift+F")));
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("该快捷键已被其他功能占用")));
    QCOMPARE(featureEdit->property("text").toString(), QStringLiteral("Alt+6"));
    QCOMPARE(featureSpy.count(), 0);

    QVERIFY(invokeString(recallEdit, "commitSequence", QStringLiteral("Ctrl+J")));
    QCOMPARE(recallSpy.count(), 1);
    QCOMPARE(recallSpy.takeFirst().at(0).value<QKeySequence>(),
             QKeySequence(QStringLiteral("Ctrl+J")));
    QCOMPARE(recallEdit->property("text").toString(), QStringLiteral("Ctrl+J"));
    QVERIFY(!hintLabel->property("visible").toBool());

    QVERIFY(invokeString(featureEdit, "commitSequence",
                         QStringLiteral("Ctrl+Shift+G")));
    QCOMPARE(featureSpy.count(), 1);
    QCOMPARE(featureSpy.takeFirst().at(0).value<QKeySequence>(),
             QKeySequence(QStringLiteral("Ctrl+Shift+G")));
    QCOMPARE(featureEdit->property("text").toString(),
             QStringLiteral("Ctrl+Shift+G"));

    // AI shortcut validation against globals, local shortcuts and each other.
    QVERIFY(invokeString(translateEdit, "commitSequence", QStringLiteral("Ctrl+J")));
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("该快捷键已被其他功能占用")));
    QCOMPARE(translateEdit->property("text").toString(), QStringLiteral("Alt+4"));
    QCOMPARE(aiSpy.count(), 0);
    QVERIFY(invokeString(translateEdit, "commitSequence", QStringLiteral("Ctrl+B")));
    QCOMPARE(aiSpy.count(), 0);
    QVERIFY(invokeString(translateEdit, "commitSequence", QStringLiteral("A")));
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("快捷键至少需要 Ctrl/Alt/Meta 修饰键，或使用 F1–F12")));
    QCOMPARE(translateEdit->property("text").toString(), QStringLiteral("Alt+4"));

    QVERIFY(invokeString(translateEdit, "commitSequence",
                         QStringLiteral("Ctrl+Alt+4")));
    QCOMPARE(aiSpy.count(), 1);
    {
        const QList<QVariant> args = aiSpy.takeFirst();
        QCOMPARE(args.at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Alt+4")));
        QCOMPARE(args.at(1).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+5")));
    }
    QCOMPARE(translateEdit->property("text").toString(),
             QStringLiteral("Ctrl+Alt+4"));
    QVERIFY(invokeString(explainEdit, "commitSequence",
                         QStringLiteral("Ctrl+Alt+4")));
    QCOMPARE(aiSpy.count(), 0);
    QCOMPARE(explainEdit->property("text").toString(), QStringLiteral("Alt+5"));
    QVERIFY(invokeString(explainEdit, "commitSequence",
                         QStringLiteral("Ctrl+Alt+5")));
    QCOMPARE(aiSpy.count(), 1);
    {
        const QList<QVariant> args = aiSpy.takeFirst();
        QCOMPARE(args.at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Alt+4")));
        QCOMPARE(args.at(1).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Alt+5")));
    }
    QCOMPARE(explainEdit->property("text").toString(),
             QStringLiteral("Ctrl+Alt+5"));

    // New shortcut cannot duplicate show-all.
    QVERIFY(invokeString(newEdit, "commitSequence", QStringLiteral("Alt+2")));
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("该快捷键已被其他功能占用")));
    QCOMPARE(newEdit->property("text").toString(),
             QStringLiteral("Ctrl+Shift+F"));

    // Clearing is allowed.
    QVERIFY(invokeString(recallEdit, "commitSequence", QString()));
    QCOMPARE(recallSpy.count(), 1);
    QVERIFY(recallSpy.takeFirst().at(0).value<QKeySequence>().isEmpty());
    QCOMPARE(recallEdit->property("text").toString(), QString());
    QVERIFY(!hintLabel->property("visible").toBool());

    // Restore defaults resets global shortcuts only and emits the request.
    QObject *restore = findByObjectName(window, QStringLiteral("restoreDefaultsButton"));
    QVERIFY(restore);
    QVERIFY(invokeClick(restore));
    QCOMPARE(restoreSpy.count(), 1);
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Alt+1"));
    QCOMPARE(showEdit->property("text").toString(), QStringLiteral("Alt+2"));
    QCOMPARE(hideEdit->property("text").toString(), QStringLiteral("Alt+3"));
    QCOMPARE(recallEdit->property("text").toString(), QStringLiteral("Ctrl+I"));
    QCOMPARE(featureEdit->property("text").toString(), QStringLiteral("Alt+6"));
    QCOMPARE(translateEdit->property("text").toString(),
             QStringLiteral("Ctrl+Alt+4"));
    QCOMPARE(explainEdit->property("text").toString(),
             QStringLiteral("Ctrl+Alt+5"));
    QCOMPARE(shortcutsSpy.count(), 0);
    QCOMPARE(recallSpy.count(), 0);
}


void TestQmlPreferences::shortcutRealKeyRecording()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    preparePage(window, 4);
    window.view()->requestActivate();
    QCoreApplication::processEvents();

    QSignalSpy shortcutsSpy(&window, &QmlPreferencesWindow::shortcutsChanged);
    window.setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                        QKeySequence(QStringLiteral("Alt+2")),
                        QKeySequence(QStringLiteral("Alt+3")));
    window.setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    window.setFeatureCenterShortcut(QKeySequence(QStringLiteral("Alt+6")));

    QObject *newEdit = visualFindOne(window, QStringLiteral("newShortcutEdit"));
    QObject *hintLabel = visualFindOne(window, QStringLiteral("shortcutHintLabel"));
    QVERIFY(newEdit && hintLabel);
    auto *newItem = qobject_cast<QQuickItem *>(newEdit);
    QVERIFY(newItem);

    // Clicking outside the focused shortcut editor releases its focus.
    QVERIFY(clickItem(window, newEdit));
    QVERIFY2(newItem->hasActiveFocus(), "shortcut editor did not take focus");
    QVERIFY(clickAt(window, QPoint(500, 30)));
    QVERIFY2(!newItem->hasActiveFocus(),
             "shortcut editor kept focus after an outside click");
    QTest::keyClick(window.view(), Qt::Key_K, Qt::ControlModifier);
    QCoreApplication::processEvents();
    QCOMPARE(shortcutsSpy.count(), 0);
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Alt+1"));

    // Focusing with a real mouse click and recording a Ctrl+Shift key chord.
    QVERIFY(clickItem(window, newEdit));
    QVERIFY2(newItem->hasActiveFocus(), "shortcut editor did not take focus again");
    QTest::keyClick(window.view(), Qt::Key_F,
                    Qt::ControlModifier | Qt::ShiftModifier);
    QCoreApplication::processEvents();
    QCOMPARE(shortcutsSpy.count(), 1);
    {
        const QList<QVariant> args = shortcutsSpy.takeFirst();
        QCOMPARE(args.at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Shift+F")));
        QCOMPARE(args.at(1).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+2")));
        QCOMPARE(args.at(2).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+3")));
    }
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Ctrl+Shift+F"));
    QVERIFY2(!newItem->hasActiveFocus(), "shortcut editor kept focus after commit");
    QVERIFY(!hintLabel->property("visible").toBool());

    // The released editor must not consume later keystrokes.
    QTest::keyClick(window.view(), Qt::Key_G, Qt::ControlModifier);
    QCoreApplication::processEvents();
    QCOMPARE(shortcutsSpy.count(), 0);
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Ctrl+Shift+F"));

    // An ordinary key without a modifier is rejected and reverts.
    QVERIFY(clickItem(window, newEdit));
    QVERIFY2(newItem->hasActiveFocus(), "shortcut editor did not refocus");
    QTest::keyClick(window.view(), Qt::Key_A);
    QCoreApplication::processEvents();
    QCOMPARE(shortcutsSpy.count(), 0);
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("Ctrl+Shift+F"));
    QVERIFY(hintLabel->property("visible").toBool());
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("快捷键至少需要 Ctrl/Alt/Meta 修饰键，或使用 F1–F12")));
    QVERIFY(!newItem->hasActiveFocus());

    // A plain function key is accepted and displayed with PortableText.
    QVERIFY(clickItem(window, newEdit));
    QVERIFY2(newItem->hasActiveFocus(), "shortcut editor did not refocus for F5");
    QTest::keyClick(window.view(), Qt::Key_F5);
    QCoreApplication::processEvents();
    QCOMPARE(shortcutsSpy.count(), 1);
    {
        const QList<QVariant> args = shortcutsSpy.takeFirst();
        QCOMPARE(args.at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("F5")));
        QCOMPARE(args.at(1).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+2")));
        QCOMPARE(args.at(2).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+3")));
    }
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("F5"));
    QVERIFY(!newItem->hasActiveFocus());

    // Reserved PortableText punctuation (Ctrl+/) is rejected.
    QVERIFY(clickItem(window, newEdit));
    QTest::keyClick(window.view(), Qt::Key_Slash, Qt::ControlModifier);
    QCoreApplication::processEvents();
    QCOMPARE(shortcutsSpy.count(), 0);
    QCOMPARE(newEdit->property("text").toString(), QStringLiteral("F5"));
    QVERIFY(hintLabel->property("text").toString().contains(
        QStringLiteral("该快捷键已被其他功能占用")));

    // Backspace clears the accepted shortcut.
    QVERIFY(clickItem(window, newEdit));
    QTest::keyClick(window.view(), Qt::Key_Backspace);
    QCoreApplication::processEvents();
    QCOMPARE(shortcutsSpy.count(), 1);
    {
        const QList<QVariant> args = shortcutsSpy.takeFirst();
        QVERIFY(args.at(0).value<QKeySequence>().isEmpty());
        QCOMPARE(args.at(1).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+2")));
    }
    QCOMPARE(newEdit->property("text").toString(), QString());
    QVERIFY(!newItem->hasActiveFocus());
}

void TestQmlPreferences::generalFontAndDockControls()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    model->setCurrentPage(3);
    QCoreApplication::processEvents();

    QSignalSpy fontSpy(&window, &QmlPreferencesWindow::defaultFontFamilyChanged);
    QSignalSpy dockSpy(&window, &QmlPreferencesWindow::dockAtEdgesChanged);
    QSignalSpy dataDirSpy(&window, &QmlPreferencesWindow::openDataDirRequested);

    QObject *fontButton = findByObjectName(window, QStringLiteral("defaultFontButton"));
    QObject *resetFont = findByObjectName(window, QStringLiteral("resetFontButton"));
    QObject *picker = findByObjectName(window, QStringLiteral("fontPicker"));
    QObject *pickerCancel =
        findByObjectName(window, QStringLiteral("fontPickerCancelButton"));
    QObject *dock = findByObjectName(window, QStringLiteral("dockAtEdgesCheckbox"));
    QVERIFY(fontButton && resetFont && picker && pickerCancel && dock);

    QCOMPARE(fontButton->property("text").toString(),
             QStringLiteral("JetBrains Mono（内置）"));
    QVERIFY(!resetFont->property("visible").toBool());

    window.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
    QCOMPARE(fontButton->property("text").toString(), QStringLiteral("DejaVu Sans"));
    QVERIFY(resetFont->property("visible").toBool());
    QCOMPARE(fontSpy.count(), 0);

    QVERIFY(invokeClick(fontButton));
    QCOMPARE(model->fontPickerVisible(), true);
    QVERIFY(picker->property("visible").toBool());
    QVERIFY(!model->fontFamilies().isEmpty());
    QVERIFY(invokeClick(pickerCancel));
    QCOMPARE(model->fontPickerVisible(), false);
    QVERIFY(!picker->property("visible").toBool());
    QCOMPARE(fontSpy.count(), 0);

    QVERIFY(invokeClick(fontButton));
    QVERIFY(picker->property("visible").toBool());
    model->chooseDefaultFont(QStringLiteral("Noto Sans"));
    QCOMPARE(fontSpy.count(), 1);
    QCOMPARE(fontSpy.takeFirst().at(0).toString(), QStringLiteral("Noto Sans"));
    QCOMPARE(fontButton->property("text").toString(), QStringLiteral("Noto Sans"));
    QVERIFY(!picker->property("visible").toBool());
    QVERIFY(resetFont->property("visible").toBool());

    QVERIFY(invokeClick(resetFont));
    QCOMPARE(fontSpy.count(), 1);
    QCOMPARE(fontSpy.takeFirst().at(0).toString(), QString());
    QCOMPARE(fontButton->property("text").toString(),
             QStringLiteral("JetBrains Mono（内置）"));
    QVERIFY(!resetFont->property("visible").toBool());

    window.setDefaultFontFamily(QString());
    QCOMPARE(fontSpy.count(), 0);

    QVERIFY(!dock->property("checked").toBool());
    window.setDockAtEdges(true);
    QVERIFY(dock->property("checked").toBool());
    QCOMPARE(dockSpy.count(), 0);
    QVERIFY(invokeClick(dock));
    QCOMPARE(dockSpy.count(), 1);
    QCOMPARE(dockSpy.takeFirst().at(0).toBool(), false);
    QVERIFY(!dock->property("checked").toBool());
    QVERIFY(invokeClick(dock));
    QCOMPARE(dockSpy.count(), 1);
    QCOMPARE(dockSpy.takeFirst().at(0).toBool(), true);
    QVERIFY(dock->property("checked").toBool());
    window.setDockAtEdges(false);
    QVERIFY(!dock->property("checked").toBool());
    QCOMPARE(dockSpy.count(), 0);

    QObject *dataCounts = findByObjectName(window, QStringLiteral("dataCountsLabel"));
    QObject *openDataDir = findByObjectName(window, QStringLiteral("openDataDirButton"));
    QVERIFY(dataCounts && openDataDir);
    window.setDataCounts(5, 3);
    QCOMPARE(dataCounts->property("text").toString(),
             QStringLiteral("5 张使用中 · 3 张已入库"));
    window.setDataCounts(0, 0);
    QCOMPARE(dataCounts->property("text").toString(),
             QStringLiteral("0 张使用中 · 0 张已入库"));
    QVERIFY(invokeClick(openDataDir));
    QCOMPARE(dataDirSpy.count(), 1);
}

void TestQmlPreferences::aiProvidersSelectionAndMemory()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);

    QSignalSpy selectionSpy(&window, &QmlPreferencesWindow::aiSelectionChanged);
    QSignalSpy memorySpy(&window, &QmlPreferencesWindow::memoryEnabledChanged);
    QSignalSpy organizeSpy(&window, &QmlPreferencesWindow::organizeMemoryRequested);

    QObject *providerCombo = findByObjectName(window, QStringLiteral("aiProviderCombo"));
    QObject *modelCombo = findByObjectName(window, QStringLiteral("aiModelCombo"));
    QObject *statusLabel = findByObjectName(window, QStringLiteral("aiStatusLabel"));
    QObject *translateEdit = findByObjectName(
        window, QStringLiteral("aiTranslateShortcutEdit"));
    QObject *explainEdit = findByObjectName(
        window, QStringLiteral("aiExplainShortcutEdit"));
    QObject *memoryToggle =
        findByObjectName(window, QStringLiteral("memoryEnabledCheckbox"));
    QObject *memoryStatus =
        findByObjectName(window, QStringLiteral("memoryStatusLabel"));
    QObject *organizeButton =
        findByObjectName(window, QStringLiteral("organizeMemoryButton"));
    QVERIFY(providerCombo && modelCombo && statusLabel);
    QVERIFY(translateEdit && explainEdit);
    QVERIFY(memoryToggle && memoryStatus && organizeButton);

    OpenCodeProvider first;
    first.id = QStringLiteral("good");
    first.displayName = QStringLiteral("Good");
    first.apiKey = QStringLiteral("super-secret-key");
    first.models = {QStringLiteral("m1"), QStringLiteral("m2")};
    OpenCodeProvider second;
    second.id = QStringLiteral("other");
    second.displayName = QStringLiteral("Other");
    second.models = {QStringLiteral("m3")};
    const QList<OpenCodeProvider> providers{first, second};

    window.setAiProviders(providers, QStringLiteral("good"), QStringLiteral("m1"));
    QCOMPARE(selectionSpy.count(), 0);
    QCOMPARE(providerCombo->property("count").toInt(), 2);
    QCOMPARE(providerCombo->property("currentIndex").toInt(), 0);
    QCOMPARE(providerCombo->property("currentValue").toString(),
             QStringLiteral("good"));
    QCOMPARE(providerCombo->property("currentLabel").toString(),
             QStringLiteral("Good (good)"));
    QVERIFY(providerCombo->property("enabled").toBool());
    QCOMPARE(modelCombo->property("count").toInt(), 2);
    QCOMPARE(modelCombo->property("currentIndex").toInt(), 0);
    QCOMPARE(modelCombo->property("currentValue").toString(),
             QStringLiteral("m1"));
    QCOMPARE(modelCombo->property("currentLabel").toString(),
             QStringLiteral("m1"));
    QVERIFY(modelCombo->property("enabled").toBool());
    QVERIFY(statusLabel->property("text").toString().contains(
        QStringLiteral("切换后立即保存所选 provider/model")));
    const QVariantList providerItems = model->aiProviderItems();
    for (const QVariant &item : providerItems)
        QVERIFY(!item.toMap().contains(QStringLiteral("apiKey")));

    model->selectAiModel(1);
    QCOMPARE(selectionSpy.count(), 1);
    {
        const QList<QVariant> args = selectionSpy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("good"));
        QCOMPARE(args.at(1).toString(), QStringLiteral("m2"));
    }
    QCOMPARE(modelCombo->property("currentIndex").toInt(), 1);
    QCOMPARE(modelCombo->property("currentValue").toString(),
             QStringLiteral("m2"));

    model->selectAiProvider(1);
    QCOMPARE(selectionSpy.count(), 1);
    {
        const QList<QVariant> args = selectionSpy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("other"));
        QCOMPARE(args.at(1).toString(), QStringLiteral("m3"));
    }
    QCOMPARE(providerCombo->property("currentIndex").toInt(), 1);
    QCOMPARE(modelCombo->property("count").toInt(), 1);
    QCOMPARE(modelCombo->property("currentIndex").toInt(), 0);
    QCOMPARE(modelCombo->property("currentIndex").toInt(), 0);
    QCOMPARE(modelCombo->property("currentValue").toString(),
             QStringLiteral("m3"));

    OpenCodeProvider emptyModels;
    emptyModels.id = QStringLiteral("empty");
    emptyModels.displayName = QStringLiteral("Empty");
    window.setAiProviders({emptyModels}, QStringLiteral("empty"), QString());
    QCOMPARE(providerCombo->property("count").toInt(), 1);
    QVERIFY(providerCombo->property("enabled").toBool());
    QCOMPARE(modelCombo->property("count").toInt(), 0);
    QVERIFY(!modelCombo->property("enabled").toBool());
    model->selectAiModel(0); // count 0 -> guarded no-op
    QCOMPARE(selectionSpy.count(), 0);

    window.setAiProviders({}, QString(), QString(), QStringLiteral("配置读取失败"));
    QCOMPARE(providerCombo->property("count").toInt(), 0);
    QCOMPARE(modelCombo->property("count").toInt(), 0);
    QVERIFY(!providerCombo->property("enabled").toBool());
    QVERIFY(!modelCombo->property("enabled").toBool());
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("配置读取失败"));
    window.setAiStatusMessage(QStringLiteral("网络错误"));
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("网络错误"));

    window.setAiProviders({}, QString(), QString());
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("未在 OpenCode 配置中找到可用的 OpenAI 兼容 provider。"));

    window.setAiProviders(providers, QStringLiteral("good"), QStringLiteral("m2"));
    QCOMPARE(selectionSpy.count(), 0);
    QCOMPARE(modelCombo->property("currentValue").toString(),
             QStringLiteral("m2"));
    window.setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                          QKeySequence(QStringLiteral("Alt+5")));
    QCOMPARE(translateEdit->property("text").toString(), QStringLiteral("Alt+4"));
    QCOMPARE(explainEdit->property("text").toString(), QStringLiteral("Alt+5"));

    // Memory controls.
    QVERIFY(memoryToggle->property("checked").toBool());
    QVERIFY(organizeButton->property("enabled").toBool());
    QVERIFY(invokeClick(memoryToggle));
    QCOMPARE(memorySpy.count(), 1);
    QCOMPARE(memorySpy.takeFirst().at(0).toBool(), false);
    QVERIFY(!memoryToggle->property("checked").toBool());
    QVERIFY(!organizeButton->property("enabled").toBool());
    QVERIFY(invokeClick(organizeButton));
    QCOMPARE(organizeSpy.count(), 0);

    window.setMemoryEnabled(true);
    QVERIFY(memoryToggle->property("checked").toBool());
    QVERIFY(organizeButton->property("enabled").toBool());
    QCOMPARE(memorySpy.count(), 0);

    window.setMemoryStatus(3, 2, QStringLiteral("网络不可用"));
    QString text = memoryStatus->property("text").toString();
    QVERIFY(text.contains(QStringLiteral("已整理 3 篇")));
    QVERIFY(text.contains(QStringLiteral("待整理 2 篇")));
    QVERIFY(text.contains(QStringLiteral("上次错误：网络不可用")));

    window.setMemoryStatus(3, 2, QStringLiteral("网络不可用"), true);
    QCOMPARE(memoryStatus->property("text").toString(),
             QStringLiteral("正在整理..."));
    QVERIFY(!memoryStatus->property("text").toString().contains(
        QStringLiteral("上次错误")));

    window.setMemoryStatus(3, 0, QString(), false);
    text = memoryStatus->property("text").toString();
    QVERIFY(text.contains(QStringLiteral("已整理 3 篇")));
    QVERIFY(text.contains(QStringLiteral("待整理 0 篇")));
    QVERIFY(!text.contains(QStringLiteral("上次错误")));

    const QString longError = QStringLiteral("错误").repeated(65);
    window.setMemoryStatus(1, 1, longError);
    text = memoryStatus->property("text").toString();
    QVERIFY(text.contains(QStringLiteral("…")));
    QVERIFY(!text.contains(longError));

    QVERIFY(invokeClick(organizeButton));
    QCOMPARE(organizeSpy.count(), 1);
}


void TestQmlPreferences::comboPopupMouseScrollingAndDismissal()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    preparePage(window, 6);
    window.view()->requestActivate();
    QCoreApplication::processEvents();

    QSignalSpy selectionSpy(&window, &QmlPreferencesWindow::aiSelectionChanged);
    QSignalSpy visibilitySpy(&window, &QmlPreferencesWindow::visibilityChanged);

    OpenCodeProvider first;
    first.id = QStringLiteral("good");
    first.displayName = QStringLiteral("Good");
    first.models = {QStringLiteral("m1"), QStringLiteral("m2")};
    OpenCodeProvider second;
    second.id = QStringLiteral("other");
    second.displayName = QStringLiteral("Other");
    second.models = {QStringLiteral("m3")};
    window.setAiProviders({first, second}, QStringLiteral("good"), QStringLiteral("m1"));
    QCoreApplication::processEvents();
    QTest::qWait(30);

    QObject *providerCombo = visualFindOne(window, QStringLiteral("aiProviderCombo"));
    QObject *modelCombo = visualFindOne(window, QStringLiteral("aiModelCombo"));
    QObject *popupOverlay = visualFindOne(window, QStringLiteral("comboPopupOverlay"));
    QObject *popup = visualFindOne(window, QStringLiteral("comboPopup"));
    QVERIFY(providerCombo && modelCombo && popupOverlay && popup);
    QVERIFY(!popupOverlay->property("visible").toBool());

    // Real click opens the top-level overlay; clicking the second option must
    // hit the overlay option, not the model row underneath.
    QVERIFY(clickItem(window, providerCombo));
    QTest::qWait(20);
    QCOMPARE(model->openComboId(), QStringLiteral("aiProviderCombo"));
    QVERIFY(popupOverlay->property("visible").toBool());
    QVERIFY(popup->property("visible").toBool());
    if (auto *comboItem = qobject_cast<QQuickItem *>(providerCombo)) {
        const QPointF anchor = comboItem->mapToScene(
            QPointF(0, comboItem->height() + 4));
        QVERIFY2(qAbs(popup->property("x").toReal() - anchor.x()) <= 1.0,
                 qPrintable(QStringLiteral("popup x %1 vs combo x %2")
                                .arg(popup->property("x").toReal())
                                .arg(anchor.x())));
        QVERIFY2(qAbs(popup->property("y").toReal() - anchor.y()) <= 1.0,
                 qPrintable(QStringLiteral("popup y %1 vs combo y %2")
                                .arg(popup->property("y").toReal())
                                .arg(anchor.y())));
    }
    QList<QObject *> options = visualFindAll(window, QStringLiteral("comboPopupOption"));
    QObject *secondOption = nullptr;
    for (QObject *option : options) {
        if (option->property("optionIndex").toInt() == 1) {
            secondOption = option;
            break;
        }
    }
    QVERIFY(secondOption);
    QCOMPARE(secondOption->property("optionId").toString(), QStringLiteral("other"));
    QVERIFY(clickItem(window, secondOption));
    QCOMPARE(selectionSpy.count(), 1);
    {
        const QList<QVariant> args = selectionSpy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("other"));
        QCOMPARE(args.at(1).toString(), QStringLiteral("m3"));
    }
    QCOMPARE(providerCombo->property("currentIndex").toInt(), 1);
    QVERIFY(model->openComboId().isEmpty());
    QVERIFY(!popup->property("visible").toBool());

    // More than six model options: height is capped, content scrolls and the
    // eighth option can be reached and clicked with real wheel input.
    OpenCodeProvider big;
    big.id = QStringLiteral("big");
    big.displayName = QStringLiteral("Big");
    big.models = {QStringLiteral("m1"), QStringLiteral("m2"), QStringLiteral("m3"),
                  QStringLiteral("m4"), QStringLiteral("m5"), QStringLiteral("m6"),
                  QStringLiteral("m7"), QStringLiteral("m8")};
    window.setAiProviders({big}, QStringLiteral("big"), QStringLiteral("m1"));
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QVERIFY(clickItem(window, modelCombo));
    QTest::qWait(30);
    QCOMPARE(model->openComboId(), QStringLiteral("aiModelCombo"));
    QCOMPARE(popup->property("height").toReal(), 188.0);
    QObject *popupList = visualFindOne(window, QStringLiteral("comboPopupList"));
    QVERIFY(popupList);
    QVERIFY(popupList->property("height").toReal() <= 180.0);
    QVERIFY(popupList->property("contentHeight").toReal()
            > popupList->property("height").toReal());
    const QPoint dragStart = sceneCenter(window, popupList);
    const QPoint dragEnd = dragStart - QPoint(0, 120);
    QTest::mousePress(window.view(), Qt::LeftButton, Qt::NoModifier, dragStart);
    QTest::qWait(10);
    QTest::mouseMove(window.view(), dragStart - QPoint(0, 40));
    QTest::qWait(10);
    QTest::mouseMove(window.view(), dragEnd);
    QTest::qWait(10);
    QTest::mouseRelease(window.view(), Qt::LeftButton, Qt::NoModifier, dragEnd);
    QCoreApplication::processEvents();
    QTest::qWait(150);
    QVERIFY2(popupList->property("contentY").toReal() > 0.0,
             qPrintable(QStringLiteral("drag did not scroll popup list: %1")
                            .arg(popupList->property("contentY").toReal())));
    QCOMPARE(selectionSpy.count(), 0);
    QObject *lastOption = nullptr;
    for (QObject *option : visualFindAll(window, QStringLiteral("comboPopupOption"))) {
        if (option->property("optionIndex").toInt() == 7) {
            lastOption = option;
            break;
        }
    }
    QVERIFY(lastOption);
    QVERIFY(clickItem(window, lastOption));
    QCOMPARE(selectionSpy.count(), 1);
    {
        const QList<QVariant> args = selectionSpy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("big"));
        QCOMPARE(args.at(1).toString(), QStringLiteral("m8"));
    }
    QCOMPARE(modelCombo->property("currentIndex").toInt(), 7);
    QVERIFY(model->openComboId().isEmpty());

    // Outside click dismisses without changing selection or hiding the window.
    window.setAiProviders({first, second}, QStringLiteral("good"),
                          QStringLiteral("m1"));
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QVERIFY(clickItem(window, providerCombo));
    QVERIFY(!model->openComboId().isEmpty());
    QVERIFY(clickAt(window, QPoint(30, 30)));
    QVERIFY(model->openComboId().isEmpty());
    QVERIFY(!popup->property("visible").toBool());
    QVERIFY(window.isVisible());
    QCOMPARE(selectionSpy.count(), 0);

    // Escape closes an open dropdown first and keeps the window visible.
    visibilitySpy.clear();
    QVERIFY(clickItem(window, providerCombo));
    QVERIFY(!model->openComboId().isEmpty());
    QTest::keyClick(window.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QVERIFY(model->openComboId().isEmpty());
    QVERIFY(!popup->property("visible").toBool());
    QVERIFY(window.isVisible());
    QCOMPARE(visibilitySpy.count(), 0);
    QTest::keyClick(window.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QVERIFY(!window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), false);

    // Navigating away closes an open dropdown.
    preparePage(window, 6);
    window.setAiProviders({first, second}, QStringLiteral("good"),
                          QStringLiteral("m1"));
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QVERIFY(clickItem(window, providerCombo));
    QVERIFY(!model->openComboId().isEmpty());
    model->setCurrentPage(0);
    QCoreApplication::processEvents();
    QVERIFY(model->openComboId().isEmpty());
    QVERIFY(!popup->property("visible").toBool());

    // Disabling/refreshing the combo list closes an open dropdown.
    preparePage(window, 6);
    window.setAiProviders({first, second}, QStringLiteral("good"),
                          QStringLiteral("m1"));
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QVERIFY(clickItem(window, providerCombo));
    QVERIFY(!model->openComboId().isEmpty());
    window.setAiProviders({}, QString(), QString(),
                          QStringLiteral("配置读取失败"));
    QCoreApplication::processEvents();
    QVERIFY(model->openComboId().isEmpty());
    QVERIFY(!popup->property("visible").toBool());
    QVERIFY(!providerCombo->property("enabled").toBool());
}

void TestQmlPreferences::cloudSyncControlsAndSignals()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);

    QSignalSpy loginSpy(&window, &QmlPreferencesWindow::cloudLoginRequested);
    QSignalSpy registerSpy(&window, &QmlPreferencesWindow::cloudRegisterRequested);
    QSignalSpy logoutSpy(&window, &QmlPreferencesWindow::cloudLogoutRequested);
    QSignalSpy uploadSpy(&window, &QmlPreferencesWindow::cloudUploadRequested);
    QSignalSpy restoreSpy(&window, &QmlPreferencesWindow::cloudRestoreRequested);
    QSignalSpy cancelSpy(&window, &QmlPreferencesWindow::cloudCancelRequested);
    QSignalSpy autoSyncSpy(&window, &QmlPreferencesWindow::cloudAutoSyncChanged);

    QObject *serverEdit = findByObjectName(window, QStringLiteral("cloudServerEdit"));
    QObject *userEdit = findByObjectName(window, QStringLiteral("cloudUserEdit"));
    QObject *passwordEdit = findByObjectName(window, QStringLiteral("cloudPasswordEdit"));
    QObject *statusLabel = findByObjectName(window, QStringLiteral("cloudStatusLabel"));
    QObject *login = findByObjectName(window, QStringLiteral("cloudLoginButton"));
    QObject *registerButton = findByObjectName(window, QStringLiteral("cloudRegisterButton"));
    QObject *logout = findByObjectName(window, QStringLiteral("cloudLogoutButton"));
    QObject *upload = findByObjectName(window, QStringLiteral("cloudUploadButton"));
    QObject *restore = findByObjectName(window, QStringLiteral("cloudRestoreButton"));
    QObject *cancel = findByObjectName(window, QStringLiteral("cloudCancelButton"));
    QObject *autoSyncBox = findByObjectName(window, QStringLiteral("cloudAutoSyncCheckbox"));
    QVERIFY(serverEdit && userEdit && passwordEdit && statusLabel);
    QVERIFY(login && registerButton && logout && upload && restore && cancel && autoSyncBox);
    QVERIFY(autoSyncBox->property("checked").toBool());
    QVERIFY(model->cloudAutoSync());

    QVERIFY(passwordEdit->property("passwordMode").toBool());
    QCOMPARE(serverEdit->property("text").toString(),
             QStringLiteral("https://8.141.113.19"));
    QVERIFY(login->property("enabled").toBool());
    QVERIFY(registerButton->property("enabled").toBool());
    QVERIFY(!logout->property("enabled").toBool());
    QVERIFY(!upload->property("enabled").toBool());
    QVERIFY(!restore->property("enabled").toBool());
    QVERIFY(!cancel->property("enabled").toBool());

    window.setCloudSessionState(QStringLiteral("https://8.141.113.19"),
                                QStringLiteral("alice"), false,
                                QStringLiteral("未登录"));
    QCOMPARE(serverEdit->property("text").toString(),
             QStringLiteral("https://8.141.113.19"));
    QCOMPARE(userEdit->property("text").toString(), QStringLiteral("alice"));
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("未登录"));
    QVERIFY(login->property("enabled").toBool());
    QVERIFY(registerButton->property("enabled").toBool());
    QVERIFY(!logout->property("enabled").toBool());
    QVERIFY(!upload->property("enabled").toBool());
    QVERIFY(!restore->property("enabled").toBool());
    QVERIFY(!cancel->property("enabled").toBool());

    window.setCloudSessionState(QString(), QString(), false, QString());
    QCOMPARE(serverEdit->property("text").toString(),
             QStringLiteral("https://8.141.113.19"));
    QCOMPARE(userEdit->property("text").toString(), QStringLiteral("alice"));
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("未登录"));

    window.setCloudStatusMessage(QStringLiteral("错误：账号或密码错误"));
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("错误：账号或密码错误"));

    QVERIFY(invokeClick(logout));
    QVERIFY(invokeClick(upload));
    QVERIFY(invokeClick(restore));
    QCOMPARE(logoutSpy.count(), 0);
    QCOMPARE(uploadSpy.count(), 0);
    QCOMPARE(restoreSpy.count(), 0);

    QVERIFY(invokeClick(autoSyncBox));
    QCOMPARE(autoSyncSpy.count(), 1);
    QCOMPARE(autoSyncSpy.takeFirst().at(0).toBool(), false);
    QVERIFY(!autoSyncBox->property("checked").toBool());
    QVERIFY(!model->cloudAutoSync());
    QVERIFY(invokeClick(autoSyncBox));
    QCOMPARE(autoSyncSpy.count(), 1);
    QCOMPARE(autoSyncSpy.takeFirst().at(0).toBool(), true);
    QVERIFY(autoSyncBox->property("checked").toBool());
    QVERIFY(model->cloudAutoSync());
    window.setCloudAutoSync(false);
    QVERIFY(!autoSyncBox->property("checked").toBool());
    window.setCloudAutoSync(true);
    QVERIFY(autoSyncBox->property("checked").toBool());

    window.setCloudBusy(true);
    QVERIFY(!serverEdit->property("enabled").toBool());
    QVERIFY(!userEdit->property("enabled").toBool());
    QVERIFY(!passwordEdit->property("enabled").toBool());
    QVERIFY(!login->property("enabled").toBool());
    QVERIFY(!registerButton->property("enabled").toBool());
    QVERIFY(!logout->property("enabled").toBool());
    QVERIFY(!upload->property("enabled").toBool());
    QVERIFY(!restore->property("enabled").toBool());
    QVERIFY(!autoSyncBox->property("enabled").toBool());
    QVERIFY(cancel->property("enabled").toBool());

    window.setCloudCancelEnabled(false);
    QVERIFY(!cancel->property("enabled").toBool());
    window.setCloudCancelEnabled(true);
    QVERIFY(cancel->property("enabled").toBool());
    window.setCloudCancelEnabled(false);
    window.setCloudBusy(true); // old behaviour resets cancel availability while busy
    QVERIFY(cancel->property("enabled").toBool());
    window.setCloudCancelEnabled(false);
    QVERIFY(!cancel->property("enabled").toBool());
    window.setCloudCancelEnabled(true);
    QVERIFY(cancel->property("enabled").toBool());
    window.setCloudBusy(false);
    QVERIFY(serverEdit->property("enabled").toBool());
    QVERIFY(autoSyncBox->property("enabled").toBool());
    QVERIFY(!cancel->property("enabled").toBool());

    window.setCloudSessionState(QStringLiteral("https://8.141.113.19"),
                                QStringLiteral("alice"), true,
                                QStringLiteral("已登录"));
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("已登录"));
    QVERIFY(login->property("enabled").toBool());
    QVERIFY(registerButton->property("enabled").toBool());
    QVERIFY(logout->property("enabled").toBool());
    QVERIFY(upload->property("enabled").toBool());
    QVERIFY(restore->property("enabled").toBool());
    QVERIFY(!cancel->property("enabled").toBool());

    model->setCloudServerUrl(QStringLiteral("  https://example.test  "));
    model->setCloudUsername(QStringLiteral("  alice  "));
    model->setCloudPassword(QStringLiteral("secret-pass-1"));
    QCOMPARE(serverEdit->property("text").toString(),
             QStringLiteral("  https://example.test  "));
    QCOMPARE(userEdit->property("text").toString(), QStringLiteral("  alice  "));
    QCOMPARE(passwordEdit->property("text").toString(),
             QStringLiteral("secret-pass-1"));
    QVERIFY(invokeClick(login));
    QCOMPARE(loginSpy.count(), 1);
    {
        const QList<QVariant> args = loginSpy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("https://example.test"));
        QCOMPARE(args.at(1).toString(), QStringLiteral("alice"));
        QCOMPARE(args.at(2).toString(), QStringLiteral("secret-pass-1"));
    }
    window.clearCloudPassword();
    QVERIFY(passwordEdit->property("text").toString().isEmpty());

    model->setCloudPassword(QStringLiteral("secret-pass-1"));
    QVERIFY(invokeClick(registerButton));
    QCOMPARE(registerSpy.count(), 1);
    {
        const QList<QVariant> args = registerSpy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("https://example.test"));
        QCOMPARE(args.at(1).toString(), QStringLiteral("alice"));
        QCOMPARE(args.at(2).toString(), QStringLiteral("secret-pass-1"));
    }

    QVERIFY(invokeClick(logout));
    QVERIFY(invokeClick(upload));
    QVERIFY(invokeClick(restore));
    QCOMPARE(logoutSpy.count(), 1);
    QCOMPARE(uploadSpy.count(), 1);
    QCOMPARE(restoreSpy.count(), 1);

    window.setCloudBusy(true);
    QVERIFY(invokeClick(cancel));
    QCOMPARE(cancelSpy.count(), 1);
    QVERIFY(invokeClick(login));
    QVERIFY(invokeClick(registerButton));
    QCOMPARE(loginSpy.count(), 0);
    QCOMPARE(registerSpy.count(), 0);
    QVERIFY(invokeClick(logout));
    QVERIFY(invokeClick(upload));
    QVERIFY(invokeClick(restore));
    QCOMPARE(logoutSpy.count(), 1);
    QCOMPARE(uploadSpy.count(), 1);
    QCOMPARE(restoreSpy.count(), 1);
    window.setCloudCancelEnabled(false);
    QVERIFY(invokeClick(cancel));
    QCOMPARE(cancelSpy.count(), 1);
    window.setCloudBusy(false);
    QVERIFY(!cancel->property("enabled").toBool());
}


void TestQmlPreferences::realTextInputEditingAndMemoryToggles()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    preparePage(window, 7);
    window.view()->requestActivate();
    QCoreApplication::processEvents();

    QSignalSpy loginSpy(&window, &QmlPreferencesWindow::cloudLoginRequested);
    QSignalSpy aiShortcutSpy(&window, &QmlPreferencesWindow::aiShortcutsChanged);
    QSignalSpy memorySpy(&window, &QmlPreferencesWindow::memoryEnabledChanged);

    QObject *serverRoot = visualFindOne(window, QStringLiteral("cloudServerEdit"));
    QObject *userRoot = visualFindOne(window, QStringLiteral("cloudUserEdit"));
    QObject *passwordRoot = visualFindOne(window, QStringLiteral("cloudPasswordEdit"));
    QVERIFY(serverRoot && userRoot && passwordRoot);

    QVERIFY2(replaceInputText(window, QStringLiteral("cloudServerEdit"),
                              QStringLiteral("example.test")),
             "real server input editing failed");
    QCOMPARE(model->cloudServerUrl(), QStringLiteral("example.test"));
    QCOMPARE(serverRoot->property("text").toString(), QStringLiteral("example.test"));
    QObject *serverInput =
        visualFindOne(window, QStringLiteral("cloudServerEdit_textInput"));
    QVERIFY(serverInput);
    QCOMPARE(serverInput->property("text").toString(), QStringLiteral("example.test"));

    QVERIFY2(replaceInputText(window, QStringLiteral("cloudUserEdit"),
                              QStringLiteral("alice")),
             "real user input editing failed");
    QCOMPARE(model->cloudUsername(), QStringLiteral("alice"));
    QCOMPARE(userRoot->property("text").toString(), QStringLiteral("alice"));

    QVERIFY2(replaceInputText(window, QStringLiteral("cloudPasswordEdit"),
                              QStringLiteral("secretpass1")),
             "real password input editing failed");
    QCOMPARE(model->cloudPassword(), QStringLiteral("secretpass1"));
    QCOMPARE(passwordRoot->property("text").toString(), QStringLiteral("secretpass1"));

    QObject *loginButton = visualFindOne(window, QStringLiteral("cloudLoginButton"));
    QVERIFY(loginButton);
    QVERIFY(clickItem(window, loginButton));
    QCOMPARE(loginSpy.count(), 1);
    {
        const QList<QVariant> args = loginSpy.takeFirst();
        QCOMPARE(args.at(0).toString(), QStringLiteral("example.test"));
        QCOMPARE(args.at(1).toString(), QStringLiteral("alice"));
        QCOMPARE(args.at(2).toString(), QStringLiteral("secretpass1"));
    }

    // AI shortcut editor also records real key input after focusing by click.
    preparePage(window, 6);
    window.view()->requestActivate();
    QCoreApplication::processEvents();
    window.setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                          QKeySequence(QStringLiteral("Alt+5")));
    QObject *translateEdit =
        visualFindOne(window, QStringLiteral("aiTranslateShortcutEdit"));
    QVERIFY(translateEdit);
    auto *translateItem = qobject_cast<QQuickItem *>(translateEdit);
    QVERIFY(translateItem);
    QVERIFY(clickItem(window, translateEdit));
    QVERIFY2(translateItem->hasActiveFocus(), "AI shortcut editor did not focus");
    QTest::keyClick(window.view(), Qt::Key_4,
                    Qt::ControlModifier | Qt::AltModifier);
    QCoreApplication::processEvents();
    QCOMPARE(aiShortcutSpy.count(), 1);
    {
        const QList<QVariant> args = aiShortcutSpy.takeFirst();
        QCOMPARE(args.at(0).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Ctrl+Alt+4")));
        QCOMPARE(args.at(1).value<QKeySequence>(),
                 QKeySequence(QStringLiteral("Alt+5")));
    }
    QCOMPARE(translateEdit->property("text").toString(),
             QStringLiteral("Ctrl+Alt+4"));
    QVERIFY(!translateItem->hasActiveFocus());

    // Real mouse toggle for the memory switch updates the model and actions.
    QObject *memoryToggle =
        visualFindOne(window, QStringLiteral("memoryEnabledCheckbox"));
    QObject *organizeButton =
        visualFindOne(window, QStringLiteral("organizeMemoryButton"));
    QVERIFY(memoryToggle && organizeButton);
    QVERIFY(memoryToggle->property("checked").toBool());
    QVERIFY(organizeButton->property("enabled").toBool());
    QVERIFY(clickItem(window, memoryToggle));
    QCOMPARE(memorySpy.count(), 1);
    QCOMPARE(memorySpy.takeFirst().at(0).toBool(), false);
    QVERIFY(!memoryToggle->property("checked").toBool());
    QVERIFY(!organizeButton->property("enabled").toBool());
    QVERIFY(clickItem(window, memoryToggle));
    QCOMPARE(memorySpy.count(), 1);
    QCOMPARE(memorySpy.takeFirst().at(0).toBool(), true);
    QVERIFY(memoryToggle->property("checked").toBool());
    QVERIFY(organizeButton->property("enabled").toBool());
}

void TestQmlPreferences::updateFlowStatesAndSignals()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    model->setCurrentPage(8);
    QCoreApplication::processEvents();

    QSignalSpy checkSpy(&window, &QmlPreferencesWindow::checkUpdateRequested);
    QSignalSpy downloadSpy(&window, &QmlPreferencesWindow::downloadUpdateRequested);
    QSignalSpy cancelSpy(&window,
                         &QmlPreferencesWindow::cancelUpdateDownloadRequested);
    QSignalSpy installSpy(&window, &QmlPreferencesWindow::installUpdateRequested);
    QSignalSpy skipSpy(&window, &QmlPreferencesWindow::skipUpdateVersionRequested);
    QSignalSpy autoCheckSpy(&window,
                            &QmlPreferencesWindow::updateAutoCheckChanged);
    QSignalSpy updateStateSpy(model, &PreferencesViewModel::updateStateChanged);
    model->setUpdateBusy(false, false, false);
    QCOMPARE(updateStateSpy.count(), 0);

    QObject *currentLabel =
        findByObjectName(window, QStringLiteral("updateCurrentVersionLabel"));
    QObject *statusLabel = findByObjectName(window, QStringLiteral("updateStatusLabel"));
    QObject *notesLabel = findByObjectName(window, QStringLiteral("updateNotesLabel"));
    QObject *hintLabel =
        findByObjectName(window, QStringLiteral("updateInstallHintLabel"));
    QObject *progressBar = findByObjectName(window, QStringLiteral("updateProgressBar"));
    QObject *checkButton = findByObjectName(window, QStringLiteral("updateCheckButton"));
    QObject *downloadButton =
        findByObjectName(window, QStringLiteral("updateDownloadButton"));
    QObject *cancelButton = findByObjectName(window, QStringLiteral("updateCancelButton"));
    QObject *installButton =
        findByObjectName(window, QStringLiteral("updateInstallButton"));
    QObject *skipButton = findByObjectName(window, QStringLiteral("updateSkipButton"));
    QObject *autoCheck =
        findByObjectName(window, QStringLiteral("updateAutoCheckCheckbox"));
    QVERIFY(currentLabel && statusLabel && notesLabel && hintLabel && progressBar);
    QVERIFY(checkButton && downloadButton && cancelButton && installButton);
    QVERIFY(skipButton && autoCheck);

    QVERIFY(currentLabel->property("text").toString().contains(
        QStringLiteral("当前版本")));
    QVERIFY(autoCheck->property("checked").toBool());
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("尚未检查更新。"));
    QVERIFY(!notesLabel->property("visible").toBool());
    QVERIFY(!hintLabel->property("visible").toBool());
    QVERIFY(!progressBar->property("visible").toBool());
    QVERIFY(!downloadButton->property("visible").toBool());
    QVERIFY(!installButton->property("visible").toBool());
    QVERIFY(!skipButton->property("visible").toBool());
    QVERIFY(!cancelButton->property("visible").toBool());

    window.setUpdateAutoCheck(false);
    QVERIFY(!autoCheck->property("checked").toBool());
    QCOMPARE(autoCheckSpy.count(), 0);
    QVERIFY(invokeClick(autoCheck));
    QCOMPARE(autoCheckSpy.count(), 1);
    QCOMPARE(autoCheckSpy.takeFirst().at(0).toBool(), true);
    QVERIFY(autoCheck->property("checked").toBool());

    window.setUpdateCurrentVersion(QStringLiteral("9.9.9"));
    QCOMPARE(currentLabel->property("text").toString(),
             QStringLiteral("当前版本 9.9.9"));
    window.setUpdateStatusMessage(QStringLiteral("发现新版本 9.9.9"));
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("发现新版本 9.9.9"));
    window.setUpdateReleaseNotes(QStringLiteral("  修复若干问题\n优化性能  "));
    QVERIFY(notesLabel->property("visible").toBool());
    QCOMPARE(notesLabel->property("text").toString(),
             QStringLiteral("修复若干问题\n优化性能"));
    window.setUpdateReleaseNotes(QStringLiteral("   "));
    QVERIFY(!notesLabel->property("visible").toBool());
    QCOMPARE(notesLabel->property("text").toString(), QString());

    window.setUpdateAvailable(true, true);
    QVERIFY(downloadButton->property("visible").toBool());
    QVERIFY(downloadButton->property("enabled").toBool());
    QVERIFY(skipButton->property("visible").toBool());
    QVERIFY(skipButton->property("enabled").toBool());
    QVERIFY(!installButton->property("visible").toBool());
    QVERIFY(!cancelButton->property("visible").toBool());
    QVERIFY(!progressBar->property("visible").toBool());
    QVERIFY(checkButton->property("enabled").toBool());
    QVERIFY(autoCheck->property("enabled").toBool());

    QVERIFY(invokeClick(checkButton));
    QCOMPARE(checkSpy.count(), 1);
    QVERIFY(invokeClick(downloadButton));
    QCOMPARE(downloadSpy.count(), 1);
    QVERIFY(invokeClick(skipButton));
    QCOMPARE(skipSpy.count(), 1);
    QVERIFY(invokeClick(cancelButton));
    QVERIFY(invokeClick(installButton));
    QCOMPARE(cancelSpy.count(), 0);
    QCOMPARE(installSpy.count(), 0);

    window.setUpdateBusy(false, true, false);
    QVERIFY(progressBar->property("visible").toBool());
    QVERIFY(!progressBar->property("indeterminate").toBool());
    QCOMPARE(progressBar->property("value").toInt(), 0);
    QVERIFY(!checkButton->property("enabled").toBool());
    QVERIFY(autoCheck->property("enabled").toBool());
    QVERIFY(!downloadButton->property("visible").toBool());
    QVERIFY(!skipButton->property("visible").toBool());
    QVERIFY(!installButton->property("visible").toBool());
    QVERIFY(cancelButton->property("visible").toBool());
    QVERIFY(cancelButton->property("enabled").toBool());

    window.setUpdateDownloadProgress(50, 100);
    QCOMPARE(progressBar->property("value").toInt(), 50);
    QCOMPARE(progressBar->property("text").toString(), QStringLiteral("50%"));
    QVERIFY(!progressBar->property("indeterminate").toBool());
    window.setUpdateDownloadProgress(-5, 100);
    QCOMPARE(progressBar->property("value").toInt(), 0);
    QCOMPARE(progressBar->property("text").toString(), QStringLiteral("0%"));
    window.setUpdateDownloadProgress(150, 100);
    QCOMPARE(progressBar->property("value").toInt(), 100);
    QCOMPARE(progressBar->property("text").toString(), QStringLiteral("100%"));
    window.setUpdateDownloadProgress(0, 0);
    QVERIFY(progressBar->property("indeterminate").toBool());
    QCOMPARE(progressBar->property("text").toString(), QString());
    QCOMPARE(progressBar->property("value").toInt(), 0);

    QVERIFY(invokeClick(downloadButton));
    QCOMPARE(downloadSpy.count(), 1);
    QVERIFY(invokeClick(cancelButton));
    QCOMPARE(cancelSpy.count(), 1);

    window.setUpdateBusy(false, false, false);
    QVERIFY(!progressBar->property("visible").toBool());
    QVERIFY(checkButton->property("enabled").toBool());
    QVERIFY(downloadButton->property("visible").toBool());
    QVERIFY(!cancelButton->property("visible").toBool());

    window.setUpdateInstallReady(true);
    QVERIFY(installButton->property("visible").toBool());
    QVERIFY(installButton->property("enabled").toBool());
    QVERIFY(installButton->property("tooltipText").toString().isEmpty());
    QVERIFY(!downloadButton->property("visible").toBool());
    QVERIFY(!skipButton->property("visible").toBool());
    QVERIFY(!hintLabel->property("visible").toBool());
    QVERIFY(invokeClick(installButton));
    QCOMPARE(installSpy.count(), 1);
    QVERIFY(invokeClick(downloadButton));
    QCOMPARE(downloadSpy.count(), 1);

    window.setUpdateAvailable(true, false, QStringLiteral("当前系统版本不受支持"));
    QVERIFY(installButton->property("visible").toBool());
    QVERIFY(!installButton->property("enabled").toBool());
    QCOMPARE(installButton->property("tooltipText").toString(),
             QStringLiteral("当前系统版本不受支持"));
    QVERIFY(hintLabel->property("visible").toBool());
    QCOMPARE(hintLabel->property("text").toString(),
             QStringLiteral("当前系统版本不受支持"));
    QVERIFY(invokeClick(installButton));
    QCOMPARE(installSpy.count(), 1);

    window.setUpdateAvailable(false, true);
    QVERIFY(!installButton->property("visible").toBool());
    QVERIFY(!downloadButton->property("visible").toBool());
    QVERIFY(!skipButton->property("visible").toBool());
    QVERIFY(!hintLabel->property("visible").toBool());
    window.setUpdateBusy(false, false, true);
    QVERIFY(!downloadButton->property("visible").toBool());
    QVERIFY(!skipButton->property("visible").toBool());
    QVERIFY(!checkButton->property("enabled").toBool());
    QVERIFY(!autoCheck->property("enabled").toBool());
    QVERIFY(invokeClick(autoCheck));
    QCOMPARE(autoCheckSpy.count(), 0);
    window.setUpdateBusy(false, false, false);
    QVERIFY(checkButton->property("enabled").toBool());
    QVERIFY(autoCheck->property("enabled").toBool());

    window.setUpdateAvailable(true, true);
    QVERIFY(downloadButton->property("visible").toBool());
    QVERIFY(skipButton->property("visible").toBool());
    QVERIFY(!installButton->property("visible").toBool());
    window.setUpdateStatusMessage(QStringLiteral("已跳过版本 9.9.9"));
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("已跳过版本 9.9.9"));
    window.setUpdateStatusMessage(QStringLiteral("下载失败：网络超时"));
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("下载失败：网络超时"));
    Q_UNUSED(model);
}


void TestQmlPreferences::embeddedLibraryFlow()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    LibraryViewModel *library = window.libraryModel();
    QVERIFY(library);
    preparePage(window, 1);
    window.view()->requestActivate();
    QCoreApplication::processEvents();

    QSignalSpy viewSpy(&window, &QmlPreferencesWindow::libraryViewRequested);
    QSignalSpy deleteSpy(&window, &QmlPreferencesWindow::libraryDeleteRequested);

    Note noteA;
    noteA.id = QStringLiteral("note-a");
    noteA.color = NoteColor::Mint;
    noteA.location = QStringLiteral("技术");
    noteA.plainText = QStringLiteral("\n  标题A\n正文");
    noteA.updatedAt = QDateTime::fromString(QStringLiteral("2026-12-21 10:30"),
                                            QStringLiteral("yyyy-MM-dd HH:mm"));
    Note noteB;
    noteB.id = QStringLiteral("note-b");
    noteB.color = NoteColor::Blue;
    noteB.customColor = QStringLiteral("#112233");
    noteB.location = QStringLiteral("技术/子目录");
    noteB.plainText = QStringLiteral("标题B");
    noteB.updatedAt = QDateTime::fromString(QStringLiteral("2026-12-22 09:05"),
                                            QStringLiteral("yyyy-MM-dd HH:mm"));
    Note noteC;
    noteC.id = QStringLiteral("note-c");
    noteC.color = NoteColor::Pink;
    noteC.location = QString();
    noteC.plainText = QStringLiteral("   ");
    noteC.createdAt = QDateTime::fromString(QStringLiteral("2026-12-20 08:00"),
                                            QStringLiteral("yyyy-MM-dd HH:mm"));

    window.setLibraryNotes(QList<Note>{noteA, noteB, noteC});
    QCoreApplication::processEvents();
    QTest::qWait(40);

    QObject *libraryRoot = visualFindOne(window, QStringLiteral("embeddedLibrary"));
    QObject *panel = visualFindOne(window, QStringLiteral("libraryPanel"));
    QObject *countLabel = visualFindOne(window, QStringLiteral("libraryCountLabel"));
    QObject *emptyLabel = visualFindOne(window, QStringLiteral("libraryEmptyLabel"));
    QObject *noteScroll = visualFindOne(window, QStringLiteral("libraryNoteScroll"));
    QObject *folderTree = visualFindOne(window, QStringLiteral("libraryFolderTree"));
    QVERIFY(libraryRoot && panel && countLabel && emptyLabel && noteScroll && folderTree);
    QVERIFY(visualFindOne(window, QStringLiteral("libraryRowsContainer")));
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("3 张"));
    QVERIFY(!emptyLabel->property("visible").toBool());
    QCOMPARE(library->visibleCount(), 3);

    const QVariantList folders = library->folderNodes();
    QCOMPARE(folders.size(), 4);
    QCOMPARE(folders.at(0).toMap().value(QStringLiteral("label")).toString(),
             QStringLiteral("全部便签 (3)"));
    QCOMPARE(folders.at(1).toMap().value(QStringLiteral("label")).toString(),
             QStringLiteral("技术 (2)"));
    QCOMPARE(folders.at(2).toMap().value(QStringLiteral("label")).toString(),
             QStringLiteral("子目录 (1)"));
    QCOMPARE(folders.at(2).toMap().value(QStringLiteral("depth")).toInt(), 1);
    QCOMPARE(folders.at(3).toMap().value(QStringLiteral("label")).toString(),
             QStringLiteral("未分类 (1)"));
    QCOMPARE(visualFindAll(window, QStringLiteral("libraryFolderAllItem")).size(), 1);
    QCOMPARE(visualFindAll(window, QStringLiteral("libraryFolderItem")).size(), 2);
    QCOMPARE(visualFindAll(window,
                           QStringLiteral("libraryFolderUnclassifiedItem")).size(), 1);

    // Folder collapse/expand comes from the shared LibraryViewModel.
    library->toggleFolder(QStringLiteral("技术"));
    QCoreApplication::processEvents();
    QTest::qWait(20);
    QCOMPARE(library->folderNodes().size(), 3);
    library->toggleFolder(QStringLiteral("技术"));
    QCoreApplication::processEvents();
    QTest::qWait(20);
    QCOMPARE(library->folderNodes().size(), 4);

    QCOMPARE(rowsById(window).size(), 3);
    QObject *rowA = rowForId(window, QStringLiteral("note-a"));
    QObject *rowB = rowForId(window, QStringLiteral("note-b"));
    QObject *rowC = rowForId(window, QStringLiteral("note-c"));
    QVERIFY(rowA && rowB && rowC);

    QObject *titleA = childByName(rowA, QStringLiteral("libraryNoteTitle"));
    QObject *metaA = childByName(rowA, QStringLiteral("libraryNoteMeta"));
    QObject *dotA = childByName(rowA, QStringLiteral("libraryNoteColorDot"));
    QVERIFY(titleA && metaA && dotA);
    QCOMPARE(titleA->property("text").toString(), QStringLiteral("标题A"));
    QVERIFY(metaA->property("text").toString().contains(QStringLiteral("技术")));
    QVERIFY(metaA->property("text").toString().contains(
        QStringLiteral("2026/12/21 10:30")));
    QVERIFY(colorEquals(dotA, QStringLiteral("#D8F6E5")));

    QObject *titleC = childByName(rowC, QStringLiteral("libraryNoteTitle"));
    QObject *metaC = childByName(rowC, QStringLiteral("libraryNoteMeta"));
    QVERIFY(titleC && metaC);
    QCOMPARE(titleC->property("text").toString(), QStringLiteral("空白便签"));
    QVERIFY(metaC->property("text").toString().contains(QStringLiteral("未分类")));
    QVERIFY(metaC->property("text").toString().contains(
        QStringLiteral("2026/12/20 08:00")));

    QObject *titleB = childByName(rowB, QStringLiteral("libraryNoteTitle"));
    QObject *metaB = childByName(rowB, QStringLiteral("libraryNoteMeta"));
    QObject *dotB = childByName(rowB, QStringLiteral("libraryNoteColorDot"));
    QVERIFY(titleB && metaB && dotB);
    QVERIFY(metaB->property("text").toString().contains(
        QStringLiteral("技术/子目录")));
    QVERIFY(colorEquals(dotB, QStringLiteral("#112233")));

    // Real mouse clicks on the embedded panels emit legacy window signals.
    QObject *viewA = childByName(rowA, QStringLiteral("libraryViewButton"));
    QObject *deleteB = childByName(rowB, QStringLiteral("libraryDeleteButton"));
    QVERIFY(viewA && deleteB);
    QVERIFY(clickItem(window, viewA));
    QCOMPARE(viewSpy.count(), 1);
    QCOMPARE(viewSpy.takeFirst().at(0).toString(), QStringLiteral("note-a"));
    QVERIFY(clickItem(window, deleteB));
    QCOMPARE(deleteSpy.count(), 1);
    QCOMPARE(deleteSpy.takeFirst().at(0).toString(), QStringLiteral("note-b"));

    // Clicking the shared folder rows filters the note list.
    QObject *techRow = visualFindByProperty(window, QStringLiteral("libraryFolderItem"),
                                            "folderPath", QStringLiteral("技术"));
    QVERIFY(techRow);
    QVERIFY(clickItem(window, techRow));
    QTest::qWait(30);
    QCOMPARE(library->selectedKind(), int(LibraryViewModel::FilterFolder));
    QCOMPARE(library->selectedPath(), QStringLiteral("技术"));
    QCOMPARE(library->visibleCount(), 2);
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("2 张"));
    QCOMPARE(rowsById(window).size(), 2);
    QVERIFY(rowForId(window, QStringLiteral("note-a")));
    QVERIFY(rowForId(window, QStringLiteral("note-b")));
    QVERIFY(!rowForId(window, QStringLiteral("note-c")));

    QObject *unclassifiedRow =
        visualFindOne(window, QStringLiteral("libraryFolderUnclassifiedItem"));
    QVERIFY(unclassifiedRow);
    QVERIFY(clickItem(window, unclassifiedRow));
    QTest::qWait(30);
    QCOMPARE(library->visibleCount(), 1);
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("1 张"));
    QCOMPARE(rowsById(window).size(), 1);
    QVERIFY(rowForId(window, QStringLiteral("note-c")));

    QObject *allRow = visualFindOne(window, QStringLiteral("libraryFolderAllItem"));
    QVERIFY(allRow);
    QVERIFY(clickItem(window, allRow));
    QTest::qWait(30);
    QCOMPARE(library->visibleCount(), 3);

    // Same-location update refreshes the row in place and preserves tree counts.
    Note updatedA = noteA;
    updatedA.plainText = QStringLiteral("更新标题A");
    updatedA.color = NoteColor::Pink;
    updatedA.updatedAt = QDateTime::fromString(QStringLiteral("2026-12-25 11:45"),
                                                QStringLiteral("yyyy-MM-dd HH:mm"));
    window.updateLibraryNote(updatedA);
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QCOMPARE(library->visibleCount(), 3);
    rowA = rowForId(window, QStringLiteral("note-a"));
    QVERIFY(rowA);
    QCOMPARE(childByName(rowA, QStringLiteral("libraryNoteTitle"))
                 ->property("text").toString(),
             QStringLiteral("更新标题A"));
    metaA = childByName(rowA, QStringLiteral("libraryNoteMeta"));
    QVERIFY(metaA->property("text").toString().contains(
        QStringLiteral("2026/12/25 11:45")));
    QVERIFY(colorEquals(childByName(rowA,
                                    QStringLiteral("libraryNoteColorDot")),
                       QStringLiteral("#FFD8E4")));
    QCOMPARE(library->folderNodes().size(), 4);
    QCOMPARE(library->folderNodes().at(0).toMap().value(QStringLiteral("label"))
                 .toString(),
             QStringLiteral("全部便签 (3)"));
    QCOMPARE(library->folderNodes().at(1).toMap().value(QStringLiteral("label"))
                 .toString(),
             QStringLiteral("技术 (2)"));

    // Location change rebuilds the folder tree and keeps visible selection if possible.
    Note movedA = updatedA;
    movedA.location = QStringLiteral("归档");
    window.updateLibraryNote(movedA);
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QCOMPARE(library->folderNodes().size(), 5);
    bool hasArchive = false;
    bool hasTechOne = false;
    for (const QVariant &entry : library->folderNodes()) {
        const QString label = entry.toMap().value(QStringLiteral("label")).toString();
        if (label == QStringLiteral("归档 (1)"))
            hasArchive = true;
        if (label == QStringLiteral("技术 (1)"))
            hasTechOne = true;
    }
    QVERIFY(hasArchive);
    QVERIFY(hasTechOne);
    QCOMPARE(library->visibleCount(), 3);
    QCOMPARE(library->selectedKind(), int(LibraryViewModel::FilterAll));

    QObject *techRowAfter = visualFindByProperty(
        window, QStringLiteral("libraryFolderItem"), "folderPath",
        QStringLiteral("技术"));
    QVERIFY(techRowAfter);
    QVERIFY(clickItem(window, techRowAfter));
    QTest::qWait(30);
    QCOMPARE(library->visibleCount(), 1);
    QVERIFY(rowForId(window, QStringLiteral("note-b")));

    // Moving the last note out of the selected folder falls back to "all".
    Note movedB = noteB;
    movedB.location = QStringLiteral("归档二");
    window.updateLibraryNote(movedB);
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QCOMPARE(library->selectedKind(), int(LibraryViewModel::FilterAll));
    QCOMPARE(library->visibleCount(), 3);

    // Unknown note id is ignored.
    Note ghost;
    ghost.id = QStringLiteral("missing");
    ghost.plainText = QStringLiteral("不存在");
    window.updateLibraryNote(ghost);
    QCOMPARE(library->visibleCount(), 3);

    window.setLibraryNotes(QList<Note>());
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QCOMPARE(library->folderNodes().size(), 1);
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("0 张"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("暂无便签"));
    QCOMPARE(rowsById(window).size(), 0);
    QCOMPARE(visualFindAll(window, QStringLiteral("libraryFolderAllItem")).size(), 1);
    QCOMPARE(visualFindAll(window, QStringLiteral("libraryFolderItem")).size(), 0);
}


void TestQmlPreferences::visibilityAndEscape()
{
    QmlPreferencesWindow window;
    PreferencesViewModel *model = viewModel(window);
    QVERIFY(model);
    QSignalSpy visibilitySpy(&window, &QmlPreferencesWindow::visibilityChanged);
    QVERIFY(!window.isVisible());

    window.show();
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), true);

    window.show();
    window.raise();
    window.activateWindow();
    QCOMPARE(visibilitySpy.count(), 0);

    window.hide();
    QCoreApplication::processEvents();
    QVERIFY(!window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), false);

    window.hide();
    QCOMPARE(visibilitySpy.count(), 0);

    // External view hide must notify and a later host show must notify again.
    window.show();
    QCoreApplication::processEvents();
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), true);
    window.view()->hide();
    QCoreApplication::processEvents();
    QTRY_VERIFY(!window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), false);
    window.show();
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), true);

    // Closing the QQuickView directly (window-manager close path) must notify
    // false and allow a subsequent show to restore visibility tracking.
    window.view()->close();
    QCoreApplication::processEvents();
    QTRY_VERIFY(!window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), false);
    window.show();
    QCoreApplication::processEvents();
    QVERIFY(window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), true);

    QObject *closeButton =
        visualFindOne(window, QStringLiteral("featureCloseButton"));
    QVERIFY(closeButton);
    QVERIFY(clickItem(window, closeButton));
    QVERIFY(!window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), false);

    // Escape closes the window once, with no duplicate QML handler path.
    window.show();
    QCoreApplication::processEvents();
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), true);
    window.view()->requestActivate();
    QCoreApplication::processEvents();
    QTest::keyClick(window.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QVERIFY(!window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), false);

    // Escape closes an open font picker first, leaving the window open; a
    // second Escape closes the window.
    preparePage(window, 3);
    window.view()->requestActivate();
    QCoreApplication::processEvents();
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), true);
    QObject *fontButton = visualFindOne(window, QStringLiteral("defaultFontButton"));
    QObject *picker = visualFindOne(window, QStringLiteral("fontPicker"));
    QVERIFY(fontButton && picker);
    QVERIFY(clickItem(window, fontButton));
    QVERIFY(picker->property("visible").toBool());
    QTest::keyClick(window.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QVERIFY(!picker->property("visible").toBool());
    QVERIFY(window.isVisible());
    QCOMPARE(visibilitySpy.count(), 0);
    QTest::keyClick(window.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QVERIFY(!window.isVisible());
    QCOMPARE(visibilitySpy.count(), 1);
    QCOMPARE(visibilitySpy.takeFirst().at(0).toBool(), false);
}

QTEST_MAIN(TestQmlPreferences)
#include "tst_qml_preferences.moc"
