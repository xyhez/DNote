#include "QmlAboutDialog.h"
#include "QmlDialogService.h"
#include "QmlExportSelectionDialog.h"
#include "QmlNewNoteLocationDialog.h"
#include "QmlTransferProgressDialog.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QObject>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QVariantMap>

class TestQmlDialogs : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void newNoteLocationLoadsAndCompletes();
    void newNoteLocationSuggestionsAndClick();
    void newNoteLocationMissingAndInvalid();
    void newNoteLocationCancelAndUnclassified();
    void newNoteLocationEnterAndWindowClose();
    void newNoteLocationPromptBlocksUnderlying();
    void exportSelectionLoadsAndSelects();
    void exportSelectionRequestAndCancel();
    void exportSelectionReentryAndWindowClose();
    void transferProgressStatesAndFinish();
    void transferProgressFailureModes();
    void transferProgressEscAndClose();
    void aboutDialogTextAndClose();
    void aboutDialogWindowCloseAndReentry();
    void dialogServiceLoadsAndConfirm();
    void dialogServiceWarningInformationAndInput();
    void dialogServiceFileProviders();
    void dialogServiceSingleFileProvider();
    void dialogServiceEnterEscAndEsc();
    void dialogServiceWindowCloseQueue();
    void dialogServiceReentrantQueue();

private:
    static QObject *findItemRecursive(QQuickItem *item, const QString &name)
    {
        if (!item)
            return nullptr;
        if (item->objectName() == name)
            return item;
        const QList<QQuickItem *> children = item->childItems();
        for (QQuickItem *child : children) {
            if (QObject *found = findItemRecursive(child, name))
                return found;
        }
        return nullptr;
    }

    static QObject *findByObjectName(QQuickView *view, const QString &name)
    {
        if (!view || !view->rootObject())
            return nullptr;
        if (view->rootObject()->objectName() == name)
            return view->rootObject();
        if (auto *rootItem = qobject_cast<QQuickItem *>(view->rootObject())) {
            if (QObject *found = findItemRecursive(rootItem, name))
                return found;
        }
        return view->rootObject()->findChild<QObject *>(name);
    }

    static QObject *findByObjectName(QmlDialogService &service, const QString &name)
    {
        return findByObjectName(service.view(), name);
    }

    static bool clickItem(QQuickView *view, QObject *object)
    {
        auto *item = qobject_cast<QQuickItem *>(object);
        if (!view || !item || !item->isVisible())
            return false;
        const QPointF center =
            item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0));
        QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        QCoreApplication::processEvents();
        return true;
    }

    static Note makeNote(const QString &id, const QString &title,
                         const QString &location = QString(),
                         NoteColor color = NoteColor::Yellow)
    {
        Note note;
        note.id = id;
        note.plainText = title;
        note.location = location;
        note.color = color;
        note.createdAt = QDateTime::fromString(QStringLiteral("2026-12-27 09:30"),
                                               QStringLiteral("yyyy-MM-dd HH:mm"));
        note.updatedAt = QDateTime::fromString(QStringLiteral("2026-12-28 10:05"),
                                               QStringLiteral("yyyy-MM-dd HH:mm"));
        return note;
    }
};

void TestQmlDialogs::initTestCase()
{
    QCoreApplication::setApplicationName(QStringLiteral("DNote-Test"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.6.64"));
}

void TestQmlDialogs::newNoteLocationLoadsAndCompletes()
{
    Note english = makeNote(QStringLiteral("en"), QStringLiteral("语法笔记"),
                            QStringLiteral("英语/语法"));
    Note cpp = makeNote(QStringLiteral("cpp"), QStringLiteral("C++ 笔记"),
                        QStringLiteral("C++/C++11新特性"));
    Note invalid = makeNote(QStringLiteral("bad"), QStringLiteral("非法位置"),
                           QStringLiteral("a/../b"));
    const QList<Note> notes{english, cpp, invalid};

    const QStringList existing = QmlNewNoteLocationDialog::existingLocations(notes);
    QCOMPARE(existing.size(), 4);
    QVERIFY(existing.contains(QStringLiteral("英语")));
    QVERIFY(existing.contains(QStringLiteral("英语/语法")));
    QVERIFY(existing.contains(QStringLiteral("C++")));
    QVERIFY(existing.contains(QStringLiteral("C++/C++11新特性")));

    QmlNewNoteLocationDialog dialog(notes);
    QVERIFY2(dialog.loadErrors().isEmpty(),
             qPrintable(dialog.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY(dialog.view());
    QVERIFY(dialog.view()->rootObject());
    QCOMPARE(dialog.view()->rootObject()->objectName(), QStringLiteral("newNoteLocationDialog"));

    QObject *input = findByObjectName(dialog.view(), QStringLiteral("locationPathInput"));
    QObject *suggestions =
        findByObjectName(dialog.view(), QStringLiteral("locationSuggestionsList"));
    QObject *confirm = findByObjectName(dialog.view(), QStringLiteral("locationConfirmButton"));
    QObject *cancel = findByObjectName(dialog.view(), QStringLiteral("locationCancelButton"));
    QVERIFY(input);
    QVERIFY(suggestions);
    QVERIFY(confirm);
    QVERIFY(cancel);
    QCOMPARE(dialog.inputText(), QString());
    QCOMPARE(input->property("text").toString(), QString());

    QCOMPARE(dialog.suggestionCount(), 5);
    QCOMPARE(dialog.suggestionLabelAt(0), QStringLiteral("未分类"));
    QCOMPARE(dialog.suggestionLocationAt(0), QString());
    bool hasEnglishGrammar = false;
    for (int index = 1; index < dialog.suggestionCount(); ++index) {
        if (dialog.suggestionLocationAt(index) == QStringLiteral("英语/语法")
            && dialog.suggestionLabelAt(index) == QStringLiteral("/英语/语法")) {
            hasEnglishGrammar = true;
        }
    }
    QVERIFY(hasEnglishGrammar);
    QCoreApplication::processEvents();
    QCOMPARE(suggestions->property("count").toInt(), 5);

    dialog.setInputText(QStringLiteral("英语"));
    QCoreApplication::processEvents();
    QCOMPARE(dialog.suggestionCount(), 2);
    QCOMPARE(dialog.suggestionLocationAt(0), QStringLiteral("英语"));
    QCOMPARE(dialog.suggestionLocationAt(1), QStringLiteral("英语/语法"));
    QCOMPARE(suggestions->property("count").toInt(), 2);
    QCOMPARE(input->property("text").toString(), QStringLiteral("英语"));

    dialog.setInputText(QStringLiteral("/C++/C"));
    dialog.completeInput();
    QCoreApplication::processEvents();
    QCOMPARE(dialog.inputText(), QStringLiteral("/C++/C++11新特性"));
    QCOMPARE(input->property("text").toString(), QStringLiteral("/C++/C++11新特性"));

    dialog.setInputText(QStringLiteral("/英"));
    dialog.completeInput();
    QCOMPARE(dialog.inputText(), QStringLiteral("/英语"));

    dialog.setInputText(QStringLiteral("/不存在"));
    dialog.completeInput();
    QCOMPARE(dialog.inputText(), QStringLiteral("/不存在"));

    // Repeated Tab at the longest common prefix cycles through the candidates.
    dialog.setInputText(QStringLiteral("/英"));
    dialog.completeInput();
    QCOMPARE(dialog.inputText(), QStringLiteral("/英语"));
    dialog.completeInput();
    QCOMPARE(dialog.inputText(), QStringLiteral("/英语/语法"));
    dialog.completeInput();
    QCOMPARE(dialog.inputText(), QStringLiteral("/英语"));
    dialog.completeInput();
    QCOMPARE(dialog.inputText(), QStringLiteral("/英语/语法"));

    // QML Tab key route reaches the same completion API.
    QmlNewNoteLocationDialog tabDialog(notes);
    tabDialog.open();
    QCoreApplication::processEvents();
    tabDialog.setInputText(QStringLiteral("/C++/C"));
    QTest::keyClick(tabDialog.view(), Qt::Key_Tab);
    QCoreApplication::processEvents();
    QCOMPARE(tabDialog.inputText(), QStringLiteral("/C++/C++11新特性"));
    tabDialog.cancel();
}

void TestQmlDialogs::newNoteLocationSuggestionsAndClick()
{
    Note english = makeNote(QStringLiteral("en"), QStringLiteral("语法笔记"),
                            QStringLiteral("英语/语法"));
    const QList<Note> notes{english};

    QmlNewNoteLocationDialog dialog(notes);
    dialog.open();
    QCoreApplication::processEvents();
    QCOMPARE(dialog.suggestionCount(), 3);
    QCOMPARE(dialog.suggestionLabelAt(0), QStringLiteral("未分类"));
    QCOMPARE(dialog.suggestionLocationAt(0), QString());

    dialog.chooseSuggestion(-1);
    dialog.chooseSuggestion(99);
    QCOMPARE(dialog.inputText(), QString());

    dialog.setInputText(QStringLiteral("英语"));
    QCOMPARE(dialog.suggestionCount(), 2);
    const int grammarIndex =
        dialog.suggestionLocationAt(0) == QStringLiteral("英语/语法") ? 0 : 1;
    QCOMPARE(dialog.suggestionLocationAt(grammarIndex), QStringLiteral("英语/语法"));
    dialog.chooseSuggestion(grammarIndex);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.inputText(), QStringLiteral("/英语/语法"));
    QObject *input = findByObjectName(dialog.view(), QStringLiteral("locationPathInput"));
    QVERIFY(input);
    QCOMPARE(input->property("text").toString(), QStringLiteral("/英语/语法"));
    // Clicking a suggestion mirrors the old SignalBlocker behaviour: the list
    // is not rebuilt by the programmatic fill.
    QCOMPARE(dialog.suggestionCount(), 2);

    QSignalSpy acceptedSpy(&dialog, &QmlNewNoteLocationDialog::accepted);
    dialog.submit();
    QCOMPARE(acceptedSpy.count(), 1);
    QCOMPARE(dialog.selectedLocation(), QStringLiteral("英语/语法"));

    QmlNewNoteLocationDialog unclassifiedDialog(notes);
    unclassifiedDialog.open();
    QCoreApplication::processEvents();
    QCOMPARE(unclassifiedDialog.suggestionLabelAt(0), QStringLiteral("未分类"));
    unclassifiedDialog.chooseSuggestion(0);
    QCOMPARE(unclassifiedDialog.inputText(), QString());
    QSignalSpy unclassifiedAccepted(&unclassifiedDialog, &QmlNewNoteLocationDialog::accepted);
    unclassifiedDialog.submit();
    QCOMPARE(unclassifiedAccepted.count(), 1);
    QCOMPARE(unclassifiedDialog.selectedLocation(), QString());
}

void TestQmlDialogs::newNoteLocationMissingAndInvalid()
{
    Note english = makeNote(QStringLiteral("en"), QStringLiteral("语法笔记"),
                            QStringLiteral("英语"));
    const QList<Note> notes{english};

    QmlNewNoteLocationDialog dialog(notes);
    dialog.open();
    QCoreApplication::processEvents();
    QVERIFY(dialog.view()->isVisible());
    QSignalSpy acceptedSpy(&dialog, &QmlNewNoteLocationDialog::accepted);
    QSignalSpy finishedSpy(&dialog, &QmlNewNoteLocationDialog::finished);

    dialog.setInputText(QStringLiteral("/新目录/子项"));
    dialog.submit();
    QVERIFY(dialog.promptVisible());
    QCOMPARE(dialog.promptKind(), QStringLiteral("question"));
    QCOMPARE(dialog.promptTitle(), QStringLiteral("创建位置"));
    QCOMPARE(dialog.promptMessage(), QStringLiteral("该路径不存在，是否创建？"));
    QCOMPARE(acceptedSpy.count(), 0);
    QVERIFY(dialog.view()->isVisible());
    QVERIFY(dialog.selectedLocation().isEmpty());

    QObject *promptOverlay = findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPrompt"));
    QObject *promptMessage =
        findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPromptMessage"));
    QObject *promptYes = findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPromptYesButton"));
    QObject *promptNo = findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPromptNoButton"));
    QObject *promptOk = findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPromptOkButton"));
    QVERIFY(promptOverlay && promptMessage && promptYes && promptNo && promptOk);
    QVERIFY(promptOverlay->property("visible").toBool());
    QCOMPARE(promptMessage->property("text").toString(),
             QStringLiteral("该路径不存在，是否创建？"));
    QVERIFY(promptYes->property("visible").toBool());
    QVERIFY(promptNo->property("visible").toBool());
    QVERIFY(!promptOk->property("visible").toBool());

    dialog.confirmMissing(false);
    QVERIFY(!dialog.promptVisible());
    QCOMPARE(acceptedSpy.count(), 0);
    QVERIFY(dialog.view()->isVisible());
    QCoreApplication::processEvents();
    QVERIFY(!promptOverlay->property("visible").toBool());

    dialog.submit();
    QVERIFY(dialog.promptVisible());
    QCOMPARE(dialog.promptKind(), QStringLiteral("question"));
    dialog.confirmMissing(true);
    QCOMPARE(acceptedSpy.count(), 1);
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(finishedSpy.first().at(0).toBool(), true);
    QCOMPARE(dialog.selectedLocation(), QStringLiteral("新目录/子项"));
    QVERIFY(!dialog.view()->isVisible());
    QVERIFY(!dialog.promptVisible());

    QmlNewNoteLocationDialog invalidDialog(notes);
    invalidDialog.open();
    QCoreApplication::processEvents();
    QSignalSpy invalidAccepted(&invalidDialog, &QmlNewNoteLocationDialog::accepted);
    invalidDialog.setInputText(QStringLiteral("../非法"));
    invalidDialog.submit();
    QVERIFY(invalidDialog.promptVisible());
    QCOMPARE(invalidDialog.promptKind(), QStringLiteral("warning"));
    QCOMPARE(invalidDialog.promptTitle(), QStringLiteral("路径无效"));
    QCOMPARE(invalidDialog.promptMessage(), QStringLiteral("该路径无效，请重新输入。"));
    QCOMPARE(invalidAccepted.count(), 0);
    QVERIFY(invalidDialog.view()->isVisible());
    QVERIFY(invalidDialog.selectedLocation().isEmpty());

    QObject *warningOverlay =
        findByObjectName(invalidDialog.view(), QStringLiteral("newNoteLocationPrompt"));
    QObject *warningOk =
        findByObjectName(invalidDialog.view(), QStringLiteral("newNoteLocationPromptOkButton"));
    QObject *warningYes =
        findByObjectName(invalidDialog.view(), QStringLiteral("newNoteLocationPromptYesButton"));
    QVERIFY(warningOverlay && warningOk && warningYes);
    QCoreApplication::processEvents();
    QVERIFY(warningOverlay->property("visible").toBool());
    QVERIFY(warningOk->property("visible").toBool());
    QVERIFY(!warningYes->property("visible").toBool());

    invalidDialog.dismissWarning();
    QVERIFY(!invalidDialog.promptVisible());
    QCOMPARE(invalidAccepted.count(), 0);

    // A missing path can also be dismissed with the generic prompt dismiss.
    invalidDialog.setInputText(QStringLiteral("/待创建"));
    invalidDialog.submit();
    QVERIFY(invalidDialog.promptVisible());
    invalidDialog.dismissPrompt();
    QVERIFY(!invalidDialog.promptVisible());
    QCOMPARE(invalidAccepted.count(), 0);
    QVERIFY(invalidDialog.view()->isVisible());

    invalidDialog.setInputText(QStringLiteral("/英语"));
    invalidDialog.submit();
    QCOMPARE(invalidAccepted.count(), 1);
    QCOMPARE(invalidDialog.selectedLocation(), QStringLiteral("英语"));
    QVERIFY(!invalidDialog.view()->isVisible());
}

void TestQmlDialogs::newNoteLocationCancelAndUnclassified()
{
    QmlNewNoteLocationDialog emptyDialog(QList<Note>{});
    QVERIFY2(emptyDialog.loadErrors().isEmpty(),
             qPrintable(emptyDialog.loadErrors().join(QStringLiteral("\n"))));
    QCOMPARE(emptyDialog.suggestionCount(), 1);
    QCOMPARE(emptyDialog.suggestionLabelAt(0), QStringLiteral("未分类"));
    QCOMPARE(emptyDialog.suggestionLocationAt(0), QString());

    emptyDialog.open();
    QCoreApplication::processEvents();
    QVERIFY(emptyDialog.view()->isVisible());
    QSignalSpy acceptedSpy(&emptyDialog, &QmlNewNoteLocationDialog::accepted);
    emptyDialog.setInputText(QString());
    emptyDialog.submit();
    QCOMPARE(acceptedSpy.count(), 1);
    QCOMPARE(emptyDialog.selectedLocation(), QString());
    QVERIFY(!emptyDialog.view()->isVisible());

    QmlNewNoteLocationDialog cancelDialog(QList<Note>{});
    cancelDialog.open();
    QCoreApplication::processEvents();
    QSignalSpy rejectedSpy(&cancelDialog, &QmlNewNoteLocationDialog::rejected);
    QSignalSpy finishedSpy(&cancelDialog, &QmlNewNoteLocationDialog::finished);
    QSignalSpy acceptedCancelSpy(&cancelDialog, &QmlNewNoteLocationDialog::accepted);
    cancelDialog.cancel();
    QCOMPARE(rejectedSpy.count(), 1);
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(finishedSpy.first().at(0).toBool(), false);
    QCOMPARE(acceptedCancelSpy.count(), 0);
    QVERIFY(!cancelDialog.view()->isVisible());
    QVERIFY(cancelDialog.selectedLocation().isEmpty());
    QVERIFY(findByObjectName(cancelDialog.view(), QStringLiteral("locationCancelButton")));
}

void TestQmlDialogs::newNoteLocationEnterAndWindowClose()
{
    Note english = makeNote(QStringLiteral("en"), QStringLiteral("语法笔记"),
                            QStringLiteral("英语"));
    const QList<Note> notes{english};

    QmlNewNoteLocationDialog inputDialog(notes);
    inputDialog.open();
    QCoreApplication::processEvents();
    QVERIFY(inputDialog.view()->isVisible());
    QSignalSpy inputAccepted(&inputDialog, &QmlNewNoteLocationDialog::accepted);
    QSignalSpy inputFinished(&inputDialog, &QmlNewNoteLocationDialog::finished);
    inputDialog.setInputText(QStringLiteral("英语"));
    QCoreApplication::processEvents();
    QTest::keyClick(inputDialog.view(), Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(inputAccepted.count(), 1);
    QCOMPARE(inputFinished.count(), 1);
    QCOMPARE(inputFinished.first().at(0).toBool(), true);
    QCOMPARE(inputDialog.selectedLocation(), QStringLiteral("英语"));
    QVERIFY(!inputDialog.view()->isVisible());

    QmlNewNoteLocationDialog rootDialog(notes);
    rootDialog.open();
    QCoreApplication::processEvents();
    auto *rootItem = qobject_cast<QQuickItem *>(rootDialog.view()->rootObject());
    QVERIFY(rootItem);
    rootItem->forceActiveFocus();
    QCoreApplication::processEvents();
    QSignalSpy rootAccepted(&rootDialog, &QmlNewNoteLocationDialog::accepted);
    rootDialog.setInputText(QStringLiteral("/英语"));
    QCoreApplication::processEvents();
    QTest::keyClick(rootDialog.view(), Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(rootAccepted.count(), 1);
    QCOMPARE(rootDialog.selectedLocation(), QStringLiteral("英语"));
    QVERIFY(!rootDialog.view()->isVisible());

    QmlNewNoteLocationDialog closeDialog(notes);
    closeDialog.open();
    QCoreApplication::processEvents();
    QVERIFY(closeDialog.view()->isVisible());
    QSignalSpy closeRejected(&closeDialog, &QmlNewNoteLocationDialog::rejected);
    QSignalSpy closeFinished(&closeDialog, &QmlNewNoteLocationDialog::finished);
    QSignalSpy closeAccepted(&closeDialog, &QmlNewNoteLocationDialog::accepted);
    closeDialog.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(closeRejected.count(), 1);
    QCOMPARE(closeFinished.count(), 1);
    QCOMPARE(closeFinished.first().at(0).toBool(), false);
    QCOMPARE(closeAccepted.count(), 0);
    QVERIFY(!closeDialog.view()->isVisible());
    QVERIFY(!closeDialog.promptVisible());

    // Reopening after a window close resets the terminal-state guard.
    QSignalSpy reopenRejected(&closeDialog, &QmlNewNoteLocationDialog::rejected);
    closeDialog.open();
    QCoreApplication::processEvents();
    QVERIFY(closeDialog.view()->isVisible());
    closeDialog.cancel();
    QCOMPARE(reopenRejected.count(), 1);
    QVERIFY(!closeDialog.view()->isVisible());

    QmlNewNoteLocationDialog promptCloseDialog(notes);
    promptCloseDialog.open();
    QCoreApplication::processEvents();
    promptCloseDialog.setInputText(QStringLiteral("/新目录"));
    promptCloseDialog.submit();
    QCoreApplication::processEvents();
    QVERIFY(promptCloseDialog.promptVisible());
    QSignalSpy promptRejected(&promptCloseDialog, &QmlNewNoteLocationDialog::rejected);
    QSignalSpy promptFinished(&promptCloseDialog, &QmlNewNoteLocationDialog::finished);
    promptCloseDialog.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(promptRejected.count(), 1);
    QCOMPARE(promptFinished.count(), 1);
    QCOMPARE(promptFinished.first().at(0).toBool(), false);
    QVERIFY(!promptCloseDialog.promptVisible());
    QVERIFY(!promptCloseDialog.view()->isVisible());
    QVERIFY(promptCloseDialog.selectedLocation().isEmpty());
}

void TestQmlDialogs::newNoteLocationPromptBlocksUnderlying()
{
    Note english = makeNote(QStringLiteral("en"), QStringLiteral("语法笔记"),
                            QStringLiteral("英语"));
    const QList<Note> notes{english};

    QmlNewNoteLocationDialog dialog(notes);
    dialog.open();
    QCoreApplication::processEvents();
    QSignalSpy acceptedSpy(&dialog, &QmlNewNoteLocationDialog::accepted);
    QSignalSpy rejectedSpy(&dialog, &QmlNewNoteLocationDialog::rejected);
    dialog.setInputText(QStringLiteral("/新目录"));
    dialog.submit();
    QCoreApplication::processEvents();
    QVERIFY(dialog.promptVisible());
    QVERIFY(dialog.view()->isVisible());

    QObject *input = findByObjectName(dialog.view(), QStringLiteral("locationPathInput"));
    QObject *suggestions =
        findByObjectName(dialog.view(), QStringLiteral("locationSuggestionsList"));
    QObject *cancelButton = findByObjectName(dialog.view(), QStringLiteral("locationCancelButton"));
    QObject *confirmButton =
        findByObjectName(dialog.view(), QStringLiteral("locationConfirmButton"));
    QObject *promptOverlay =
        findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPrompt"));
    QObject *blocker =
        findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPromptBlocker"));
    QVERIFY(input && suggestions && cancelButton && confirmButton && promptOverlay && blocker);
    QVERIFY(!input->property("enabled").toBool());
    QVERIFY(!suggestions->property("enabled").toBool());
    QVERIFY(!cancelButton->property("enabled").toBool());
    QVERIFY(!confirmButton->property("enabled").toBool());
    QTRY_VERIFY(promptOverlay->property("activeFocus").toBool());
    QVERIFY(!input->property("activeFocus").toBool());

    // Clicks on controls under the modal prompt must be absorbed by the blocker.
    QVERIFY(clickItem(dialog.view(), cancelButton));
    QCOMPARE(rejectedSpy.count(), 0);
    QVERIFY(dialog.view()->isVisible());
    QVERIFY(dialog.promptVisible());
    QVERIFY(clickItem(dialog.view(), confirmButton));
    QCOMPARE(acceptedSpy.count(), 0);
    QVERIFY(dialog.promptVisible());
    QVERIFY(clickItem(dialog.view(), suggestions));
    QCOMPARE(dialog.inputText(), QStringLiteral("/新目录"));
    QCOMPARE(acceptedSpy.count(), 0);
    QCOMPARE(rejectedSpy.count(), 0);

    // Keyboard input while the prompt is open cannot edit or submit the hidden form.
    QTest::keyClick(dialog.view(), Qt::Key_Tab);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.inputText(), QStringLiteral("/新目录"));
    QTest::keyClick(dialog.view(), Qt::Key_X);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.inputText(), QStringLiteral("/新目录"));
    QCOMPARE(acceptedSpy.count(), 0);
    QCOMPARE(rejectedSpy.count(), 0);
    QVERIFY(dialog.promptVisible());

    QTest::keyClick(dialog.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QVERIFY(!dialog.promptVisible());
    QCOMPARE(acceptedSpy.count(), 0);
    QCOMPARE(rejectedSpy.count(), 0);
    QVERIFY(dialog.view()->isVisible());
    QTRY_VERIFY(input->property("enabled").toBool());
    QTRY_VERIFY(cancelButton->property("enabled").toBool());
    QTRY_VERIFY(confirmButton->property("enabled").toBool());
    QTRY_VERIFY(suggestions->property("enabled").toBool());
    QTRY_VERIFY(input->property("activeFocus").toBool());

    // The prompt's own buttons remain clickable above the blocker.
    dialog.submit();
    QCoreApplication::processEvents();
    QVERIFY(dialog.promptVisible());
    QObject *promptYes =
        findByObjectName(dialog.view(), QStringLiteral("newNoteLocationPromptYesButton"));
    QVERIFY(promptYes);
    QVERIFY(clickItem(dialog.view(), promptYes));
    QCOMPARE(acceptedSpy.count(), 1);
    QCOMPARE(dialog.selectedLocation(), QStringLiteral("新目录"));
    QVERIFY(!dialog.view()->isVisible());
}

void TestQmlDialogs::exportSelectionLoadsAndSelects()
{
    Note first = makeNote(QStringLiteral("a"), QStringLiteral("第一张"),
                          QString(), NoteColor::Yellow);
    first.inLibrary = false;
    Note second = makeNote(QStringLiteral("b"), QStringLiteral("第二张"),
                           QString(), NoteColor::Blue);
    second.inLibrary = true;
    second.customColor = QStringLiteral("#112233");
    second.updatedAt = QDateTime(); // fall back to createdAt
    const QList<Note> notes{first, second};

    QmlExportSelectionDialog dialog(notes);
    QVERIFY2(dialog.loadErrors().isEmpty(),
             qPrintable(dialog.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY(dialog.view() && dialog.view()->rootObject());
    QCOMPARE(dialog.view()->rootObject()->objectName(), QStringLiteral("exportSelectionDialog"));
    QCOMPARE(dialog.rowCount(), 2);

    QObject *title = findByObjectName(dialog.view(), QStringLiteral("exportSelectionTitle"));
    QObject *row0 = findByObjectName(dialog.view(), QStringLiteral("exportSelectionRow_0"));
    QObject *row1 = findByObjectName(dialog.view(), QStringLiteral("exportSelectionRow_1"));
    QObject *check0 = findByObjectName(dialog.view(), QStringLiteral("exportSelectionCheck_0"));
    QObject *check1 = findByObjectName(dialog.view(), QStringLiteral("exportSelectionCheck_1"));
    QObject *exportButton =
        findByObjectName(dialog.view(), QStringLiteral("exportConfirmButton"));
    QObject *selectAllButton =
        findByObjectName(dialog.view(), QStringLiteral("exportSelectAllButton"));
    QObject *cancelButton = findByObjectName(dialog.view(), QStringLiteral("exportCancelButton"));
    QVERIFY2(title, "exportSelectionTitle missing");
    QVERIFY2(row0, "exportSelectionRow_0 missing");
    QVERIFY2(row1, "exportSelectionRow_1 missing");
    QVERIFY2(check0, "exportSelectionCheck_0 missing");
    QVERIFY2(check1, "exportSelectionCheck_1 missing");
    QVERIFY2(exportButton, "exportConfirmButton missing");
    QVERIFY2(selectAllButton, "exportSelectAllButton missing");
    QVERIFY2(cancelButton, "exportCancelButton missing");
    QCOMPARE(title->property("text").toString(), QStringLiteral("选择要导出的便签"));
    QCOMPARE(row0->property("title").toString(), QStringLiteral("第一张"));
    QCOMPARE(row0->property("timeText").toString(), QStringLiteral("2026/12/28 10:05"));
    QVERIFY(!row0->property("stored").toBool());
    QCOMPARE(row0->property("colorHex").toString(), QStringLiteral("#FFF3C4"));
    QCOMPARE(row1->property("title").toString(), QStringLiteral("第二张"));
    QCOMPARE(row1->property("timeText").toString(), QStringLiteral("2026/12/27 09:30"));
    QVERIFY(row1->property("stored").toBool());
    QCOMPARE(row1->property("colorHex").toString(), QStringLiteral("#112233"));
    QVERIFY(!row0->property("selected").toBool());
    QVERIFY(!row1->property("selected").toBool());
    QVERIFY(!check0->property("checked").toBool());
    QVERIFY(!check1->property("checked").toBool());

    QCOMPARE(dialog.selectedCount(), 0);
    QVERIFY(dialog.selectedNoteIds().isEmpty());
    QVERIFY(!dialog.exportButtonEnabled());
    QCOMPARE(dialog.exportButtonText(), QStringLiteral("导出 (0)"));
    QCOMPARE(dialog.selectAllButtonText(), QStringLiteral("全选"));
    QCOMPARE(exportButton->property("enabled").toBool(), false);
    QCOMPARE(exportButton->property("text").toString(), QStringLiteral("导出 (0)"));
    QCOMPARE(selectAllButton->property("text").toString(), QStringLiteral("全选"));

    dialog.setNoteSelected(-1, true);
    dialog.setNoteSelected(2, true);
    QCOMPARE(dialog.selectedCount(), 0);

    dialog.setNoteSelected(1, true);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.selectedCount(), 1);
    QCOMPARE(dialog.selectedNoteIds(), QStringList{QStringLiteral("b")});
    QVERIFY(dialog.exportButtonEnabled());
    QCOMPARE(dialog.exportButtonText(), QStringLiteral("导出 (1)"));
    QCOMPARE(dialog.selectAllButtonText(), QStringLiteral("全选"));
    QVERIFY(exportButton->property("enabled").toBool());
    QCOMPARE(exportButton->property("text").toString(), QStringLiteral("导出 (1)"));
    QVERIFY(row1->property("selected").toBool());
    QVERIFY(check1->property("checked").toBool());
    QVERIFY(!row0->property("selected").toBool());
    QVERIFY(!check0->property("checked").toBool());

    dialog.selectAllNotes(true);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.selectedCount(), 2);
    QCOMPARE(dialog.selectedNoteIds(),
             (QStringList{QStringLiteral("a"), QStringLiteral("b")}));
    QVERIFY(dialog.allSelected());
    QCOMPARE(dialog.selectAllButtonText(), QStringLiteral("取消全选"));
    QCOMPARE(exportButton->property("text").toString(), QStringLiteral("导出 (2)"));
    QCOMPARE(selectAllButton->property("text").toString(), QStringLiteral("取消全选"));

    dialog.selectAllNotes(false);
    QCOMPARE(dialog.selectedCount(), 0);
    QVERIFY(!dialog.exportButtonEnabled());

    dialog.toggleRow(0);
    QCOMPARE(dialog.selectedNoteIds(), QStringList{QStringLiteral("a")});
    dialog.toggleSelectAll();
    QCOMPARE(dialog.selectedCount(), 2);
    dialog.toggleSelectAll();
    QCOMPARE(dialog.selectedCount(), 0);
}

void TestQmlDialogs::exportSelectionRequestAndCancel()
{
    Note first = makeNote(QStringLiteral("a"), QStringLiteral("第一张"));
    Note second = makeNote(QStringLiteral("b"), QStringLiteral("第二张"));
    const QList<Note> notes{first, second};

    QmlExportSelectionDialog dialog(notes);
    dialog.open();
    QCoreApplication::processEvents();
    QVERIFY(dialog.view()->isVisible());
    QSignalSpy exportSpy(&dialog, &QmlExportSelectionDialog::exportRequested);
    QSignalSpy acceptedSpy(&dialog, &QmlExportSelectionDialog::accepted);
    QSignalSpy finishedSpy(&dialog, &QmlExportSelectionDialog::finished);

    dialog.requestExport();
    QCOMPARE(exportSpy.count(), 0);
    QCOMPARE(acceptedSpy.count(), 0);
    QVERIFY(dialog.view()->isVisible());

    dialog.setNoteSelected(1, true);
    dialog.requestExport();
    QCOMPARE(exportSpy.count(), 1);
    QCOMPARE(exportSpy.first().at(0).toStringList(), QStringList{QStringLiteral("b")});
    QCOMPARE(acceptedSpy.count(), 1);
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(finishedSpy.first().at(0).toBool(), true);
    QVERIFY(!dialog.view()->isVisible());

    // A hidden/accepted dialog must not emit a second export request.
    dialog.requestExport();
    QCOMPARE(exportSpy.count(), 1);

    QmlExportSelectionDialog escDialog(notes);
    escDialog.open();
    QCoreApplication::processEvents();
    QVERIFY(escDialog.view()->isVisible());
    QSignalSpy rejectedSpy(&escDialog, &QmlExportSelectionDialog::rejected);
    QSignalSpy escFinished(&escDialog, &QmlExportSelectionDialog::finished);
    QTest::keyClick(escDialog.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCOMPARE(rejectedSpy.count(), 1);
    QCOMPARE(escFinished.count(), 1);
    QCOMPARE(escFinished.first().at(0).toBool(), false);
    QVERIFY(!escDialog.view()->isVisible());

    QmlExportSelectionDialog cancelDialog(notes);
    cancelDialog.open();
    QCoreApplication::processEvents();
    QSignalSpy cancelSpy(&cancelDialog, &QmlExportSelectionDialog::rejected);
    cancelDialog.cancel();
    QCOMPARE(cancelSpy.count(), 1);
    QVERIFY(!cancelDialog.view()->isVisible());
}

void TestQmlDialogs::exportSelectionReentryAndWindowClose()
{
    Note first = makeNote(QStringLiteral("a"), QStringLiteral("第一张"));
    Note second = makeNote(QStringLiteral("b"), QStringLiteral("第二张"));
    const QList<Note> notes{first, second};

    QmlExportSelectionDialog dialog(notes);
    dialog.open();
    QCoreApplication::processEvents();
    dialog.setNoteSelected(0, true);
    QSignalSpy exportSpy(&dialog, &QmlExportSelectionDialog::exportRequested);
    QSignalSpy acceptedSpy(&dialog, &QmlExportSelectionDialog::accepted);
    QSignalSpy finishedSpy(&dialog, &QmlExportSelectionDialog::finished);
    int reentrantCalls = 0;
    connect(&dialog, &QmlExportSelectionDialog::exportRequested, &dialog,
            [&](const QStringList &) {
                ++reentrantCalls;
                dialog.requestExport();
            });
    connect(&dialog, &QmlExportSelectionDialog::accepted, &dialog,
            [&dialog] { dialog.requestExport(); });

    dialog.requestExport();
    QCOMPARE(reentrantCalls, 1);
    QCOMPARE(exportSpy.count(), 1);
    QCOMPARE(acceptedSpy.count(), 1);
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(finishedSpy.first().at(0).toBool(), true);
    QVERIFY(!dialog.view()->isVisible());

    QmlExportSelectionDialog closeDialog(notes);
    closeDialog.open();
    QCoreApplication::processEvents();
    closeDialog.setNoteSelected(1, true);
    QVERIFY(closeDialog.view()->isVisible());
    QSignalSpy closeRejected(&closeDialog, &QmlExportSelectionDialog::rejected);
    QSignalSpy closeFinished(&closeDialog, &QmlExportSelectionDialog::finished);
    QSignalSpy closeAccepted(&closeDialog, &QmlExportSelectionDialog::accepted);
    closeDialog.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(closeRejected.count(), 1);
    QCOMPARE(closeFinished.count(), 1);
    QCOMPARE(closeFinished.first().at(0).toBool(), false);
    QCOMPARE(closeAccepted.count(), 0);
    QVERIFY(!closeDialog.view()->isVisible());
    QCOMPARE(closeDialog.selectedCount(), 1);
}

void TestQmlDialogs::transferProgressStatesAndFinish()
{
    QmlTransferProgressDialog dialog(QmlTransferProgressDialog::Kind::Import,
                                     QStringList{QStringLiteral("README.md")});
    QVERIFY2(dialog.loadErrors().isEmpty(),
             qPrintable(dialog.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY(dialog.view() && dialog.view()->rootObject());
    QCOMPARE(dialog.view()->rootObject()->objectName(),
             QStringLiteral("transferProgressDialog"));
    QCOMPARE(dialog.titleText(), QStringLiteral("导入中"));
    QCOMPARE(dialog.count(), 1);
    QCOMPARE(dialog.statusAt(0), QmlTransferProgressDialog::Status::Pending);
    QCOMPARE(dialog.statusTextAt(0), QStringLiteral("等待中"));
    QCOMPARE(dialog.detailAt(0), QString());
    QCOMPARE(dialog.footerText(), QStringLiteral("文件导入中 (0/1)"));
    QVERIFY(!dialog.isViewButtonVisible());
    QCOMPARE(dialog.successCount(), 0);
    QCOMPARE(dialog.failureCount(), 0);

    QObject *title = findByObjectName(dialog.view(), QStringLiteral("transferTitle"));
    QObject *footer = findByObjectName(dialog.view(), QStringLiteral("transferFooterLabel"));
    QObject *viewButton = findByObjectName(dialog.view(), QStringLiteral("transferViewButton"));
    QObject *closeButton = findByObjectName(dialog.view(), QStringLiteral("transferCloseButton"));
    QObject *row0 = findByObjectName(dialog.view(), QStringLiteral("transferRow_0"));
    QObject *name0 = findByObjectName(dialog.view(), QStringLiteral("transferFileName_0"));
    QObject *status0 = findByObjectName(dialog.view(), QStringLiteral("transferStatus_0"));
    QObject *indicator0 = findByObjectName(dialog.view(), QStringLiteral("transferIndicator_0"));
    QObject *footerIndicator = findByObjectName(dialog.view(), QStringLiteral("transferFooterIndicator"));
    QVERIFY2(title, "transferTitle missing");
    QVERIFY2(footer, "transferFooterLabel missing");
    QVERIFY2(viewButton, "transferViewButton missing");
    QVERIFY2(closeButton, "transferCloseButton missing");
    QVERIFY2(row0, "transferRow_0 missing");
    QVERIFY2(name0, "transferFileName_0 missing");
    QVERIFY2(status0, "transferStatus_0 missing");
    QVERIFY2(indicator0, "transferIndicator_0 missing");
    QVERIFY2(footerIndicator, "transferFooterIndicator missing");
    QCOMPARE(title->property("text").toString(), QStringLiteral("导入中"));
    QCOMPARE(footer->property("text").toString(), QStringLiteral("文件导入中 (0/1)"));
    QVERIFY(!viewButton->property("visible").toBool());
    QCOMPARE(name0->property("text").toString(), QStringLiteral("README.md"));
    QCOMPARE(status0->property("text").toString(), QStringLiteral("等待中"));
    QCOMPARE(indicator0->property("state").toInt(), 0);
    QCOMPARE(footerIndicator->property("state").toInt(), 1);

    dialog.open();
    QCoreApplication::processEvents();
    QVERIFY(dialog.view()->isVisible());

    dialog.setStatus(0, QmlTransferProgressDialog::Status::Processing);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.statusTextAt(0), QStringLiteral("处理中"));
    QCOMPARE(dialog.footerText(), QStringLiteral("文件导入中 (0/1)"));
    QCOMPARE(status0->property("text").toString(), QStringLiteral("处理中"));
    QCOMPARE(indicator0->property("state").toInt(), 1);
    QCOMPARE(dialog.successCount(), 0);
    QCOMPARE(dialog.failureCount(), 0);

    QSignalSpy viewSpy(&dialog, &QmlTransferProgressDialog::viewRequested);
    dialog.setStatus(0, QmlTransferProgressDialog::Status::Success);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.statusTextAt(0), QString());
    QCOMPARE(dialog.footerText(), QStringLiteral("文件导入中 (1/1)"));
    QVERIFY(!dialog.isViewButtonVisible());
    QCOMPARE(dialog.successCount(), 1);
    QCOMPARE(dialog.failureCount(), 0);
    QCOMPARE(status0->property("text").toString(), QString());
    QVERIFY(!status0->property("visible").toBool());
    QCOMPARE(indicator0->property("state").toInt(), 2);
    QCOMPARE(footerIndicator->property("state").toInt(), 1);

    dialog.finish();
    QCoreApplication::processEvents();
    QVERIFY(dialog.isFinished());
    QCOMPARE(dialog.footerText(), QStringLiteral("导入完成"));
    QCOMPARE(dialog.footerState(), 2);
    QVERIFY(dialog.isViewButtonVisible());
    QCOMPARE(footer->property("text").toString(), QStringLiteral("导入完成"));
    QVERIFY(viewButton->property("visible").toBool());
    QCOMPARE(footerIndicator->property("state").toInt(), 2);
    dialog.requestView();
    QCOMPARE(viewSpy.count(), 1);

    // Out-of-range accessors are safe and return the old defaults.
    QCOMPARE(dialog.statusAt(-1), QmlTransferProgressDialog::Status::Pending);
    QCOMPARE(dialog.statusTextAt(-1), QString());
    QCOMPARE(dialog.detailAt(5), QString());
    dialog.setStatus(-1, QmlTransferProgressDialog::Status::Success, QStringLiteral("x"));
    dialog.setStatus(3, QmlTransferProgressDialog::Status::Failed, QStringLiteral("x"));
    QCOMPARE(dialog.successCount(), 1);
    QCOMPARE(dialog.failureCount(), 0);
}

void TestQmlDialogs::transferProgressFailureModes()
{
    QmlTransferProgressDialog mixed(QmlTransferProgressDialog::Kind::Import,
                                    QStringList{QStringLiteral("bad.md"), QStringLiteral("ok.md")});
    mixed.setStatus(0, QmlTransferProgressDialog::Status::Failed,
                    QStringLiteral("无法读取文件"));
    mixed.setStatus(1, QmlTransferProgressDialog::Status::Success);
    mixed.finish();
    QCoreApplication::processEvents();
    QCOMPARE(mixed.statusTextAt(0), QStringLiteral("导入失败"));
    QCOMPARE(mixed.statusTextAt(1), QString());
    QCOMPARE(mixed.detailAt(0), QStringLiteral("无法读取文件"));
    QCOMPARE(mixed.footerText(), QStringLiteral("导入完成（成功 1，失败 1）"));
    QCOMPARE(mixed.successCount(), 1);
    QCOMPARE(mixed.failureCount(), 1);
    QVERIFY(mixed.isViewButtonVisible());
    QCOMPARE(mixed.footerState(), 2);
    QObject *detail0 = findByObjectName(mixed.view(), QStringLiteral("transferDetail_0"));
    QObject *status0 = findByObjectName(mixed.view(), QStringLiteral("transferStatus_0"));
    QObject *status1 = findByObjectName(mixed.view(), QStringLiteral("transferStatus_1"));
    QObject *indicator0 = findByObjectName(mixed.view(), QStringLiteral("transferIndicator_0"));
    QVERIFY2(detail0, "transferDetail_0 missing");
    QVERIFY2(status0, "mixed transferStatus_0 missing");
    QVERIFY2(status1, "mixed transferStatus_1 missing");
    QVERIFY2(indicator0, "mixed transferIndicator_0 missing");
    QCOMPARE(detail0->property("text").toString(), QStringLiteral("无法读取文件"));
    QVERIFY(detail0->property("visible").toBool());
    QCOMPARE(status0->property("text").toString(), QStringLiteral("导入失败"));
    QVERIFY(status0->property("visible").toBool());
    QVERIFY(!status1->property("visible").toBool());
    QCOMPARE(indicator0->property("state").toInt(), 3);

    QmlTransferProgressDialog allFailed(QmlTransferProgressDialog::Kind::Export,
                                        QStringList{QStringLiteral("a.md")});
    QCOMPARE(allFailed.titleText(), QStringLiteral("导出中"));
    allFailed.setStatus(0, QmlTransferProgressDialog::Status::Failed,
                        QStringLiteral("写入失败"));
    allFailed.finish();
    QCoreApplication::processEvents();
    QCOMPARE(allFailed.titleText(), QStringLiteral("导出中"));
    QCOMPARE(allFailed.statusTextAt(0), QStringLiteral("导出失败"));
    QCOMPARE(allFailed.footerText(), QStringLiteral("导出失败"));
    QCOMPARE(allFailed.footerState(), 3);
    QVERIFY(!allFailed.isViewButtonVisible());
    QSignalSpy failedViewSpy(&allFailed, &QmlTransferProgressDialog::viewRequested);
    allFailed.requestView();
    QCOMPARE(failedViewSpy.count(), 0);
    QObject *failedTitle = findByObjectName(allFailed.view(), QStringLiteral("transferTitle"));
    QObject *failedFooter = findByObjectName(allFailed.view(), QStringLiteral("transferFooterLabel"));
    QObject *failedViewButton = findByObjectName(allFailed.view(), QStringLiteral("transferViewButton"));
    QObject *failedFooterIndicator =
        findByObjectName(allFailed.view(), QStringLiteral("transferFooterIndicator"));
    QVERIFY(failedTitle && failedFooter && failedViewButton && failedFooterIndicator);
    QCOMPARE(failedTitle->property("text").toString(), QStringLiteral("导出中"));
    QCOMPARE(failedFooter->property("text").toString(), QStringLiteral("导出失败"));
    QVERIFY(!failedViewButton->property("visible").toBool());
    QCOMPARE(failedFooterIndicator->property("state").toInt(), 3);

    // finish() called while a row is still pending mirrors the old footer logic.
    QmlTransferProgressDialog pending(QmlTransferProgressDialog::Kind::Import,
                                      QStringList{QStringLiteral("pending.md")});
    pending.finish();
    QCOMPARE(pending.footerText(), QStringLiteral("导入完成"));
    QVERIFY(!pending.isViewButtonVisible());
    QCOMPARE(pending.statusAt(0), QmlTransferProgressDialog::Status::Pending);
}

void TestQmlDialogs::transferProgressEscAndClose()
{
    QmlTransferProgressDialog dialog(QmlTransferProgressDialog::Kind::Import,
                                     QStringList{QStringLiteral("a.md")});
    dialog.open();
    QCoreApplication::processEvents();
    QVERIFY(dialog.view()->isVisible());
    QSignalSpy closeSpy(&dialog, &QmlTransferProgressDialog::closeRequested);
    QTest::keyClick(dialog.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCOMPARE(closeSpy.count(), 1);
    dialog.requestClose();
    QCOMPARE(closeSpy.count(), 2);

    QmlTransferProgressDialog closeDialog(QmlTransferProgressDialog::Kind::Export,
                                          QStringList{QStringLiteral("b.md")});
    QSignalSpy closeDialogSpy(&closeDialog, &QmlTransferProgressDialog::closeRequested);
    closeDialog.requestClose();
    QCOMPARE(closeDialogSpy.count(), 1);
    QVERIFY(findByObjectName(closeDialog.view(), QStringLiteral("transferCloseButton")));

    closeDialog.open();
    QCoreApplication::processEvents();
    QVERIFY(closeDialog.view()->isVisible());
    QSignalSpy windowCloseSpy(&closeDialog, &QmlTransferProgressDialog::closeRequested);
    closeDialog.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(windowCloseSpy.count(), 1);
    QVERIFY(!closeDialog.view()->isVisible());
}

void TestQmlDialogs::aboutDialogTextAndClose()
{
    QmlAboutDialog about;
    QVERIFY2(about.loadErrors().isEmpty(),
             qPrintable(about.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY(about.view() && about.view()->rootObject());
    QCOMPARE(about.view()->rootObject()->objectName(), QStringLiteral("aboutDialog"));
    QCOMPARE(about.titleText(), QStringLiteral("关于 DNote"));
    QCOMPARE(about.version(), QStringLiteral("0.6.64"));
    QCOMPARE(about.headingText(), QStringLiteral("DNote 0.6.64"));
    QCOMPARE(about.descriptionText(), QStringLiteral("DSticky 风格的跨平台桌面便签。"));
    QCOMPARE(about.dataText(), QStringLiteral("Qt 6 · 数据全部保存在本机。"));
    const QString plain = about.aboutText();
    QVERIFY(plain.contains(QStringLiteral("DNote 0.6.64")));
    QVERIFY(plain.contains(QStringLiteral("DSticky 风格的跨平台桌面便签。")));
    QVERIFY(plain.contains(QStringLiteral("Qt 6 · 数据全部保存在本机。")));

    QObject *title = findByObjectName(about.view(), QStringLiteral("aboutTitle"));
    QObject *version = findByObjectName(about.view(), QStringLiteral("aboutVersionText"));
    QObject *description = findByObjectName(about.view(), QStringLiteral("aboutDescriptionText"));
    QObject *data = findByObjectName(about.view(), QStringLiteral("aboutDataText"));
    QObject *closeButton = findByObjectName(about.view(), QStringLiteral("aboutCloseButton"));
    QVERIFY(title && version && description && data && closeButton);
    QCOMPARE(title->property("text").toString(), QStringLiteral("关于 DNote"));
    QCOMPARE(version->property("text").toString(), QStringLiteral("DNote 0.6.64"));
    QCOMPARE(description->property("text").toString(),
             QStringLiteral("DSticky 风格的跨平台桌面便签。"));
    QCOMPARE(data->property("text").toString(),
             QStringLiteral("Qt 6 · 数据全部保存在本机。"));
    QCOMPARE(closeButton->property("text").toString(), QStringLiteral("关闭"));

    about.setVersion(QStringLiteral("1.2.3"));
    QCoreApplication::processEvents();
    QCOMPARE(about.headingText(), QStringLiteral("DNote 1.2.3"));
    QCOMPARE(version->property("text").toString(), QStringLiteral("DNote 1.2.3"));
    about.setVersion(QStringLiteral("0.6.64"));

    about.open();
    QCoreApplication::processEvents();
    QVERIFY(about.view()->isVisible());
    QSignalSpy closeSpy(&about, &QmlAboutDialog::closeRequested);
    QSignalSpy closedSpy(&about, &QmlAboutDialog::closed);
    about.requestClose();
    QCOMPARE(closeSpy.count(), 1);
    QCOMPARE(closedSpy.count(), 1);
    QVERIFY(!about.view()->isVisible());

    about.open();
    QCoreApplication::processEvents();
    QVERIFY(about.view()->isVisible());
    QTest::keyClick(about.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCOMPARE(closeSpy.count(), 2);
    QVERIFY(!about.view()->isVisible());

    about.open();
    QCoreApplication::processEvents();
    about.close();
    QCOMPARE(closeSpy.count(), 3);
    QVERIFY(!about.view()->isVisible());
}

void TestQmlDialogs::aboutDialogWindowCloseAndReentry()
{
    QmlAboutDialog about;
    about.open();
    QCoreApplication::processEvents();
    QVERIFY(about.isOpen());
    QVERIFY(about.view()->isVisible());
    bool openAtClosed = true;
    QSignalSpy closeSpy(&about, &QmlAboutDialog::closeRequested);
    QSignalSpy closedSpy(&about, &QmlAboutDialog::closed);
    connect(&about, &QmlAboutDialog::closeRequested, &about,
            [&about] { about.requestClose(); });
    connect(&about, &QmlAboutDialog::closed, &about,
            [&about, &openAtClosed] { openAtClosed = about.isOpen(); });

    about.requestClose();
    QCOMPARE(closeSpy.count(), 1);
    QCOMPARE(closedSpy.count(), 1);
    QVERIFY(!openAtClosed);
    QVERIFY(!about.isOpen());
    QVERIFY(!about.view()->isVisible());

    about.open();
    QCoreApplication::processEvents();
    QVERIFY(about.isOpen());
    QVERIFY(about.view()->isVisible());
    about.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(closeSpy.count(), 2);
    QCOMPARE(closedSpy.count(), 2);
    QVERIFY(!about.isOpen());
    QVERIFY(!about.view()->isVisible());
}

void TestQmlDialogs::dialogServiceLoadsAndConfirm()
{
    QmlDialogService service;
    QVERIFY2(service.loadErrors().isEmpty(),
             qPrintable(service.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY(service.view() && service.view()->rootObject());
    QCOMPARE(service.view()->rootObject()->objectName(), QStringLiteral("messageDialog"));
    QVERIFY(!service.active());
    QCOMPARE(service.activeRequestId(), 0);
    QVERIFY(!service.view()->isVisible());
    QVERIFY(findByObjectName(service, QStringLiteral("messageDialogTitle")));
    QVERIFY(findByObjectName(service, QStringLiteral("messageDialogMessage")));
    QVERIFY(findByObjectName(service, QStringLiteral("messageDialogInput")));
    QVERIFY(findByObjectName(service, QStringLiteral("messageDialogAcceptButton")));
    QVERIFY(findByObjectName(service, QStringLiteral("messageDialogRejectButton")));

    QSignalSpy confirmSpy(&service, &QmlDialogService::confirmResolved);
    bool callbackCalled = false;
    bool callbackValue = false;
    const int firstId =
        service.confirm(QStringLiteral("删除便签"),
                        QStringLiteral("删除后无法恢复，确定删除这张便签吗？"),
                        [&](bool accepted) {
                            callbackCalled = true;
                            callbackValue = accepted;
                        });
    QVERIFY(firstId > 0);
    QVERIFY(service.active());
    QCOMPARE(service.activeRequestId(), firstId);
    QCOMPARE(service.kind(), QStringLiteral("confirm"));
    QCOMPARE(service.title(), QStringLiteral("删除便签"));
    QCOMPARE(service.message(), QStringLiteral("删除后无法恢复，确定删除这张便签吗？"));
    QCOMPARE(service.acceptText(), QStringLiteral("是"));
    QCOMPARE(service.rejectText(), QStringLiteral("否"));
    QVERIFY(service.showReject());
    QVERIFY(!service.inputVisible());
    QVERIFY(service.view()->isVisible());
    QCoreApplication::processEvents();

    QObject *title = findByObjectName(service, QStringLiteral("messageDialogTitle"));
    QObject *message = findByObjectName(service, QStringLiteral("messageDialogMessage"));
    QObject *acceptButton = findByObjectName(service, QStringLiteral("messageDialogAcceptButton"));
    QObject *rejectButton = findByObjectName(service, QStringLiteral("messageDialogRejectButton"));
    QObject *inputBox = findByObjectName(service, QStringLiteral("messageDialogInputBox"));
    QVERIFY(title && message && acceptButton && rejectButton && inputBox);
    QCOMPARE(title->property("text").toString(), QStringLiteral("删除便签"));
    QCOMPARE(message->property("text").toString(),
             QStringLiteral("删除后无法恢复，确定删除这张便签吗？"));
    QCOMPARE(acceptButton->property("text").toString(), QStringLiteral("是"));
    QCOMPARE(rejectButton->property("text").toString(), QStringLiteral("否"));
    QVERIFY(rejectButton->property("visible").toBool());
    QVERIFY(!inputBox->property("visible").toBool());

    service.accept();
    QCOMPARE(confirmSpy.count(), 1);
    QCOMPARE(confirmSpy.first().at(0).toInt(), firstId);
    QCOMPARE(confirmSpy.first().at(1).toBool(), true);
    QVERIFY(callbackCalled);
    QVERIFY(callbackValue);
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    callbackCalled = false;
    callbackValue = true;
    QSignalSpy rejectSpy(&service, &QmlDialogService::confirmResolved);
    const int secondId =
        service.confirm(QStringLiteral("从云端恢复"),
                        QStringLiteral("确定继续吗？"),
                        QStringLiteral("继续"), QStringLiteral("取消"),
                        [&](bool accepted) {
                            callbackCalled = true;
                            callbackValue = accepted;
                        });
    QVERIFY(secondId > firstId);
    QCOMPARE(service.acceptText(), QStringLiteral("继续"));
    QCOMPARE(service.rejectText(), QStringLiteral("取消"));
    QCoreApplication::processEvents();
    QCOMPARE(rejectButton->property("text").toString(), QStringLiteral("取消"));
    service.cancel();
    QCOMPARE(rejectSpy.count(), 1);
    QCOMPARE(rejectSpy.first().at(0).toInt(), secondId);
    QCOMPARE(rejectSpy.first().at(1).toBool(), false);
    QVERIFY(callbackCalled);
    QVERIFY(!callbackValue);
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    // Requests raised while one is active are queued FIFO.
    QSignalSpy queueConfirm(&service, &QmlDialogService::confirmResolved);
    QSignalSpy queueWarning(&service, &QmlDialogService::warningResolved);
    const int queuedConfirmId = service.confirm(QStringLiteral("第一个"), QStringLiteral("一"));
    const int queuedWarningId = service.warning(QStringLiteral("第二个"), QStringLiteral("二"));
    QCOMPARE(service.activeRequestId(), queuedConfirmId);
    QCOMPARE(service.kind(), QStringLiteral("confirm"));
    service.accept();
    QCOMPARE(queueConfirm.count(), 1);
    QCOMPARE(queueConfirm.first().at(1).toBool(), true);
    QCOMPARE(queueWarning.count(), 0);
    QVERIFY(service.active());
    QCOMPARE(service.activeRequestId(), queuedWarningId);
    QCOMPARE(service.kind(), QStringLiteral("warning"));
    service.accept();
    QCOMPARE(queueWarning.count(), 1);
    QCOMPARE(queueWarning.first().at(0).toInt(), queuedWarningId);
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());
}

void TestQmlDialogs::dialogServiceWarningInformationAndInput()
{
    QmlDialogService service;
    QSignalSpy warningSpy(&service, &QmlDialogService::warningResolved);
    bool warningCallback = false;
    const int warningId =
        service.warning(QStringLiteral("删除失败"),
                        QStringLiteral("便签文件无法删除，请检查磁盘权限或空间。"),
                        [&] { warningCallback = true; });
    QVERIFY(service.active());
    QCOMPARE(service.kind(), QStringLiteral("warning"));
    QCOMPARE(service.title(), QStringLiteral("删除失败"));
    QCOMPARE(service.showReject(), false);
    QCOMPARE(service.acceptText(), QStringLiteral("确定"));
    QVERIFY(service.view()->isVisible());
    QCoreApplication::processEvents();
    QObject *title = findByObjectName(service, QStringLiteral("messageDialogTitle"));
    QObject *message = findByObjectName(service, QStringLiteral("messageDialogMessage"));
    QObject *rejectButton = findByObjectName(service, QStringLiteral("messageDialogRejectButton"));
    QObject *acceptButton = findByObjectName(service, QStringLiteral("messageDialogAcceptButton"));
    QVERIFY(title && message && rejectButton && acceptButton);
    QCOMPARE(title->property("text").toString(), QStringLiteral("删除失败"));
    QCOMPARE(message->property("text").toString(),
             QStringLiteral("便签文件无法删除，请检查磁盘权限或空间。"));
    QVERIFY(!rejectButton->property("visible").toBool());
    QCOMPARE(acceptButton->property("text").toString(), QStringLiteral("确定"));
    service.accept();
    QCOMPARE(warningSpy.count(), 1);
    QCOMPARE(warningSpy.first().at(0).toInt(), warningId);
    QVERIFY(warningCallback);
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    QSignalSpy infoSpy(&service, &QmlDialogService::informationResolved);
    bool infoCallback = false;
    const int infoId =
        service.information(QStringLiteral("导出便签"),
                            QStringLiteral("当前没有可导出的便签。"),
                            [&] { infoCallback = true; });
    QCOMPARE(service.kind(), QStringLiteral("information"));
    QCOMPARE(service.showReject(), false);
    service.accept();
    QCOMPARE(infoSpy.count(), 1);
    QCOMPARE(infoSpy.first().at(0).toInt(), infoId);
    QVERIFY(infoCallback);
    QVERIFY(!service.active());

    QSignalSpy inputSpy(&service, &QmlDialogService::inputResolved);
    bool inputCallbackCalled = false;
    bool inputCallbackOk = false;
    QString inputCallbackText;
    const int inputId =
        service.inputText(QStringLiteral("添加链接"), QStringLiteral("链接地址"),
                          QStringLiteral("https://"),
                          [&](bool ok, const QString &text) {
                              inputCallbackCalled = true;
                              inputCallbackOk = ok;
                              inputCallbackText = text;
                          });
    QVERIFY(service.active());
    QCOMPARE(service.kind(), QStringLiteral("input"));
    QCOMPARE(service.title(), QStringLiteral("添加链接"));
    QCOMPARE(service.message(), QStringLiteral("链接地址"));
    QCOMPARE(service.inputText(), QStringLiteral("https://"));
    QVERIFY(service.inputVisible());
    QVERIFY(service.showReject());
    QCOMPARE(service.acceptText(), QStringLiteral("确定"));
    QCOMPARE(service.rejectText(), QStringLiteral("取消"));
    QCoreApplication::processEvents();
    QObject *inputBox = findByObjectName(service, QStringLiteral("messageDialogInputBox"));
    QObject *input = findByObjectName(service, QStringLiteral("messageDialogInput"));
    QVERIFY(inputBox && input);
    QVERIFY(inputBox->property("visible").toBool());
    QCOMPARE(input->property("text").toString(), QStringLiteral("https://"));

    service.setInputText(QStringLiteral("https://example.com"));
    QCoreApplication::processEvents();
    QCOMPARE(service.inputText(), QStringLiteral("https://example.com"));
    QCOMPARE(input->property("text").toString(), QStringLiteral("https://example.com"));
    service.accept();
    QCOMPARE(inputSpy.count(), 1);
    QCOMPARE(inputSpy.first().at(0).toInt(), inputId);
    QCOMPARE(inputSpy.first().at(1).toBool(), true);
    QCOMPARE(inputSpy.first().at(2).toString(), QStringLiteral("https://example.com"));
    QVERIFY(inputCallbackCalled);
    QVERIFY(inputCallbackOk);
    QCOMPARE(inputCallbackText, QStringLiteral("https://example.com"));
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    inputCallbackCalled = false;
    inputCallbackOk = true;
    inputCallbackText = QStringLiteral("stale");
    QSignalSpy cancelInputSpy(&service, &QmlDialogService::inputResolved);
    const int cancelInputId =
        service.inputText(QStringLiteral("添加链接"), QStringLiteral("链接地址"),
                          QStringLiteral("https://"),
                          [&](bool ok, const QString &text) {
                              inputCallbackCalled = true;
                              inputCallbackOk = ok;
                              inputCallbackText = text;
                          });
    service.setInputText(QStringLiteral("typed-but-cancelled"));
    service.cancel();
    QCOMPARE(cancelInputSpy.count(), 1);
    QCOMPARE(cancelInputSpy.first().at(0).toInt(), cancelInputId);
    QCOMPARE(cancelInputSpy.first().at(1).toBool(), false);
    QCOMPARE(cancelInputSpy.first().at(2).toString(), QString());
    QVERIFY(inputCallbackCalled);
    QVERIFY(!inputCallbackOk);
    QCOMPARE(inputCallbackText, QString());
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());
}

void TestQmlDialogs::dialogServiceFileProviders()
{
    QmlDialogService service;
    QVERIFY(!service.hasOpenFilesProvider());
    QVERIFY(!service.hasDirectoryProvider());

    QSignalSpy openSpy(&service, &QmlDialogService::openFilesResolved);
    QStringList callbackFiles{QStringLiteral("stale")};
    const int defaultOpenId =
        service.selectOpenFiles(QStringLiteral("导入 Markdown"), QStringLiteral("/docs"),
                                QStringLiteral("Markdown 文件 (*.md *.markdown);;所有文件 (*)"),
                                [&](const QStringList &files) { callbackFiles = files; });
    QVERIFY(defaultOpenId > 0);
    QCOMPARE(openSpy.count(), 1);
    QCOMPARE(openSpy.first().at(0).toInt(), defaultOpenId);
    QCOMPARE(openSpy.first().at(1).toStringList(), QStringList());
    QVERIFY(callbackFiles.isEmpty());
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    QString capturedTitle;
    QString capturedDirectory;
    QString capturedFilter;
    service.setOpenFilesProvider(
        [&](const QString &title, const QString &directory, const QString &filter) {
            capturedTitle = title;
            capturedDirectory = directory;
            capturedFilter = filter;
            return QStringList{QStringLiteral("/tmp/a.md"), QStringLiteral("/tmp/b.md")};
        });
    QVERIFY(service.hasOpenFilesProvider());
    QSignalSpy providerOpenSpy(&service, &QmlDialogService::openFilesResolved);
    callbackFiles.clear();
    const int providerOpenId =
        service.selectOpenFiles(QStringLiteral("导入 Markdown"), QStringLiteral("/docs"),
                                QStringLiteral("Markdown 文件 (*.md)"),
                                [&](const QStringList &files) { callbackFiles = files; });
    QVERIFY(providerOpenId > defaultOpenId);
    QCOMPARE(capturedTitle, QStringLiteral("导入 Markdown"));
    QCOMPARE(capturedDirectory, QStringLiteral("/docs"));
    QCOMPARE(capturedFilter, QStringLiteral("Markdown 文件 (*.md)"));
    QCOMPARE(providerOpenSpy.count(), 1);
    QCOMPARE(providerOpenSpy.first().at(0).toInt(), providerOpenId);
    QCOMPARE(providerOpenSpy.first().at(1).toStringList(),
             (QStringList{QStringLiteral("/tmp/a.md"), QStringLiteral("/tmp/b.md")}));
    QCOMPARE(callbackFiles,
             (QStringList{QStringLiteral("/tmp/a.md"), QStringLiteral("/tmp/b.md")}));

    QString stoppedDirectory;
    service.setOpenFilesProvider(
        [&](const QString &, const QString &, const QString &) -> QStringList {
            stoppedDirectory = QStringLiteral("cancelled");
            return QStringList();
        });
    QSignalSpy cancelledOpenSpy(&service, &QmlDialogService::openFilesResolved);
    const int cancelledOpenId =
        service.selectOpenFiles(QStringLiteral("导入 Markdown"), QStringLiteral("/docs"),
                                QStringLiteral("Markdown 文件 (*.md)"));
    QCOMPARE(stoppedDirectory, QStringLiteral("cancelled"));
    QCOMPARE(cancelledOpenSpy.count(), 1);
    QCOMPARE(cancelledOpenSpy.first().at(0).toInt(), cancelledOpenId);
    QVERIFY(cancelledOpenSpy.first().at(1).toStringList().isEmpty());

    QString dirTitle;
    QString dirInitial;
    service.setDirectoryProvider([&](const QString &title, const QString &directory) {
        dirTitle = title;
        dirInitial = directory;
        return QStringLiteral("/tmp/export-out");
    });
    QVERIFY(service.hasDirectoryProvider());
    QSignalSpy directorySpy(&service, &QmlDialogService::directoryResolved);
    QString callbackDirectory{QStringLiteral("stale")};
    const int dirId =
        service.selectDirectory(QStringLiteral("选择 Markdown 导出目录"),
                                QStringLiteral("/docs"),
                                [&](const QString &directory) { callbackDirectory = directory; });
    QVERIFY(dirId > 0);
    QCOMPARE(dirTitle, QStringLiteral("选择 Markdown 导出目录"));
    QCOMPARE(dirInitial, QStringLiteral("/docs"));
    QCOMPARE(directorySpy.count(), 1);
    QCOMPARE(directorySpy.first().at(0).toInt(), dirId);
    QCOMPARE(directorySpy.first().at(1).toString(), QStringLiteral("/tmp/export-out"));
    QCOMPARE(callbackDirectory, QStringLiteral("/tmp/export-out"));

    service.setDirectoryProvider(
        [](const QString &, const QString &) -> QString { return QString(); });
    QSignalSpy cancelledDirSpy(&service, &QmlDialogService::directoryResolved);
    callbackDirectory = QStringLiteral("stale");
    const int cancelledDirId =
        service.selectDirectory(QStringLiteral("选择 Markdown 导出目录"),
                                QStringLiteral("/docs"),
                                [&](const QString &directory) { callbackDirectory = directory; });
    QCOMPARE(cancelledDirSpy.count(), 1);
    QCOMPARE(cancelledDirSpy.first().at(0).toInt(), cancelledDirId);
    QVERIFY(cancelledDirSpy.first().at(1).toString().isEmpty());
    QVERIFY(callbackDirectory.isEmpty());
}

void TestQmlDialogs::dialogServiceSingleFileProvider()
{
    QmlDialogService service;
    QVERIFY(!service.hasOpenFileProvider());
    QVERIFY(!service.hasOpenFilesProvider());
    QVERIFY(!service.hasDirectoryProvider());

    // Without a single-file provider the request resolves cancelled.
    QSignalSpy singleSpy(&service, &QmlDialogService::openFileResolved);
    QString callbackFile{QStringLiteral("stale")};
    const int defaultId =
        service.selectOpenFile(QStringLiteral("替换图片"), QStringLiteral("/pics"),
                               QStringLiteral("图片 (*.png)"),
                               [&](const QString &file) { callbackFile = file; });
    QVERIFY(defaultId > 0);
    QCOMPARE(singleSpy.count(), 1);
    QCOMPARE(singleSpy.first().at(0).toInt(), defaultId);
    QVERIFY(singleSpy.first().at(1).toString().isEmpty());
    QVERIFY(callbackFile.isEmpty());

    // Single-file and multi-file providers are independent.
    QString singleTitle;
    QString singleDirectory;
    QString singleFilter;
    service.setOpenFileProvider(
        [&](const QString &title, const QString &directory, const QString &filter) {
            singleTitle = title;
            singleDirectory = directory;
            singleFilter = filter;
            return QStringLiteral("/pics/replacement.png");
        });
    QVERIFY(service.hasOpenFileProvider());
    QVERIFY(!service.hasOpenFilesProvider());

    QSignalSpy multiSpy(&service, &QmlDialogService::openFilesResolved);
    const int multiId = service.selectOpenFiles(
        QStringLiteral("插入图片"), QStringLiteral("/pics"), QStringLiteral("图片 (*.png)"));
    QVERIFY(multiId > defaultId);
    QCOMPARE(multiSpy.count(), 1);
    QVERIFY(multiSpy.first().at(1).toStringList().isEmpty());

    QSignalSpy providerSingleSpy(&service, &QmlDialogService::openFileResolved);
    callbackFile = QStringLiteral("stale");
    const int providerId =
        service.selectOpenFile(QStringLiteral("替换图片"), QStringLiteral("/pics"),
                               QStringLiteral("图片 (*.png *.jpg)"),
                               [&](const QString &file) { callbackFile = file; });
    QVERIFY(providerId > multiId);
    QCOMPARE(singleTitle, QStringLiteral("替换图片"));
    QCOMPARE(singleDirectory, QStringLiteral("/pics"));
    QCOMPARE(singleFilter, QStringLiteral("图片 (*.png *.jpg)"));
    QCOMPARE(providerSingleSpy.count(), 1);
    QCOMPARE(providerSingleSpy.first().at(0).toInt(), providerId);
    QCOMPARE(providerSingleSpy.first().at(1).toString(),
             QStringLiteral("/pics/replacement.png"));
    QCOMPARE(callbackFile, QStringLiteral("/pics/replacement.png"));

    // A multi-file provider does not change single-file selection.
    service.setOpenFilesProvider(
        [](const QString &, const QString &, const QString &) {
            return QStringList{QStringLiteral("/pics/a.png"), QStringLiteral("/pics/b.png")};
        });
    QVERIFY(service.hasOpenFileProvider());
    QVERIFY(service.hasOpenFilesProvider());
    callbackFile = QStringLiteral("stale");
    const int stillSingleId =
        service.selectOpenFile(QStringLiteral("替换图片"), QStringLiteral("/pics"),
                               QStringLiteral("图片 (*.png)"),
                               [&](const QString &file) { callbackFile = file; });
    QVERIFY(stillSingleId > providerId);
    QCOMPARE(callbackFile, QStringLiteral("/pics/replacement.png"));

    service.setOpenFileProvider(
        [](const QString &, const QString &, const QString &) -> QString { return QString(); });
    QSignalSpy cancelledSingleSpy(&service, &QmlDialogService::openFileResolved);
    callbackFile = QStringLiteral("stale");
    const int cancelledId =
        service.selectOpenFile(QStringLiteral("替换图片"), QStringLiteral("/pics"),
                               QStringLiteral("图片 (*.png)"),
                               [&](const QString &file) { callbackFile = file; });
    QCOMPARE(cancelledSingleSpy.count(), 1);
    QCOMPARE(cancelledSingleSpy.first().at(0).toInt(), cancelledId);
    QVERIFY(cancelledSingleSpy.first().at(1).toString().isEmpty());
    QVERIFY(callbackFile.isEmpty());
}

void TestQmlDialogs::dialogServiceEnterEscAndEsc()
{
    QmlDialogService service;
    QSignalSpy confirmSpy(&service, &QmlDialogService::confirmResolved);
    const int confirmId = service.confirm(QStringLiteral("删除便签"),
                                          QStringLiteral("删除后无法恢复，确定删除这张便签吗？"));
    QCoreApplication::processEvents();
    QVERIFY(service.view()->isVisible());
    QTest::keyClick(service.view(), Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(confirmSpy.count(), 1);
    QCOMPARE(confirmSpy.first().at(0).toInt(), confirmId);
    QCOMPARE(confirmSpy.first().at(1).toBool(), true);
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    QSignalSpy warningSpy(&service, &QmlDialogService::warningResolved);
    const int warningId = service.warning(QStringLiteral("删除失败"),
                                          QStringLiteral("便签文件无法删除，请检查磁盘权限或空间。"));
    QCoreApplication::processEvents();
    QTest::keyClick(service.view(), Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(warningSpy.count(), 1);
    QCOMPARE(warningSpy.first().at(0).toInt(), warningId);
    QVERIFY(!service.active());

    QSignalSpy infoSpy(&service, &QmlDialogService::informationResolved);
    const int infoId = service.information(QStringLiteral("导出便签"),
                                           QStringLiteral("当前没有可导出的便签。"));
    QCoreApplication::processEvents();
    QTest::keyClick(service.view(), Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(infoSpy.count(), 1);
    QCOMPARE(infoSpy.first().at(0).toInt(), infoId);
    QVERIFY(!service.active());

    QSignalSpy inputSpy(&service, &QmlDialogService::inputResolved);
    const int inputId = service.inputText(QStringLiteral("添加链接"),
                                          QStringLiteral("链接地址"),
                                          QStringLiteral("https://"));
    QCoreApplication::processEvents();
    service.setInputText(QStringLiteral("https://example.com"));
    QCoreApplication::processEvents();
    QTest::keyClick(service.view(), Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(inputSpy.count(), 1);
    QCOMPARE(inputSpy.first().at(0).toInt(), inputId);
    QCOMPARE(inputSpy.first().at(1).toBool(), true);
    QCOMPARE(inputSpy.first().at(2).toString(), QStringLiteral("https://example.com"));
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    QSignalSpy escConfirmSpy(&service, &QmlDialogService::confirmResolved);
    const int escConfirmId = service.confirm(QStringLiteral("从云端恢复"),
                                             QStringLiteral("确定继续吗？"));
    QCoreApplication::processEvents();
    QTest::keyClick(service.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCOMPARE(escConfirmSpy.count(), 1);
    QCOMPARE(escConfirmSpy.first().at(0).toInt(), escConfirmId);
    QCOMPARE(escConfirmSpy.first().at(1).toBool(), false);
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());

    QSignalSpy escInputSpy(&service, &QmlDialogService::inputResolved);
    const int escInputId = service.inputText(QStringLiteral("添加链接"),
                                             QStringLiteral("链接地址"),
                                             QStringLiteral("https://"));
    QCoreApplication::processEvents();
    service.setInputText(QStringLiteral("typed-but-escaped"));
    QCoreApplication::processEvents();
    QTest::keyClick(service.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCOMPARE(escInputSpy.count(), 1);
    QCOMPARE(escInputSpy.first().at(0).toInt(), escInputId);
    QCOMPARE(escInputSpy.first().at(1).toBool(), false);
    QCOMPARE(escInputSpy.first().at(2).toString(), QString());
    QVERIFY(!service.active());
    QVERIFY(!service.view()->isVisible());
}

void TestQmlDialogs::dialogServiceWindowCloseQueue()
{
    QmlDialogService service;
    QSignalSpy confirmSpy(&service, &QmlDialogService::confirmResolved);
    QSignalSpy warningSpy(&service, &QmlDialogService::warningResolved);
    const int firstId = service.confirm(QStringLiteral("第一个"), QStringLiteral("一"));
    const int secondId = service.warning(QStringLiteral("第二个"), QStringLiteral("二"));
    QVERIFY(service.active());
    QCOMPARE(service.activeRequestId(), firstId);
    QCOMPARE(service.kind(), QStringLiteral("confirm"));
    QCoreApplication::processEvents();
    QVERIFY(service.view()->isVisible());

    service.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(confirmSpy.count(), 1);
    QCOMPARE(confirmSpy.first().at(0).toInt(), firstId);
    QCOMPARE(confirmSpy.first().at(1).toBool(), false);
    QCOMPARE(warningSpy.count(), 0);
    QVERIFY(service.active());
    QCOMPARE(service.activeRequestId(), secondId);
    QCOMPARE(service.kind(), QStringLiteral("warning"));
    QVERIFY(service.view()->isVisible());

    service.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(warningSpy.count(), 1);
    QCOMPARE(warningSpy.first().at(0).toInt(), secondId);
    QVERIFY(!service.active());
    QCOMPARE(service.activeRequestId(), 0);
    QVERIFY(service.title().isEmpty());
    QVERIFY(service.message().isEmpty());
    QVERIFY(!service.view()->isVisible());

    QmlDialogService inputService;
    QSignalSpy inputSpy(&inputService, &QmlDialogService::inputResolved);
    const int inputId = inputService.inputText(QStringLiteral("添加链接"),
                                               QStringLiteral("链接地址"),
                                               QStringLiteral("https://"));
    QCoreApplication::processEvents();
    inputService.setInputText(QStringLiteral("ignored-on-close"));
    QCoreApplication::processEvents();
    inputService.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(inputSpy.count(), 1);
    QCOMPARE(inputSpy.first().at(0).toInt(), inputId);
    QCOMPARE(inputSpy.first().at(1).toBool(), false);
    QCOMPARE(inputSpy.first().at(2).toString(), QString());
    QVERIFY(!inputService.active());
    QCOMPARE(inputService.activeRequestId(), 0);
    QVERIFY(!inputService.view()->isVisible());
}

void TestQmlDialogs::dialogServiceReentrantQueue()
{
    QmlDialogService service;
    QStringList events;
    bool injected = false;
    int injectedId = 0;
    connect(&service, &QmlDialogService::currentChanged, &service, [&] {
        events.append(service.active()
                          ? QStringLiteral("active:%1").arg(service.activeRequestId())
                          : QStringLiteral("inactive"));
        if (!injected && !service.active()) {
            injected = true;
            injectedId = service.confirm(QStringLiteral("injected"),
                                         QStringLiteral("from currentChanged"));
        }
    });
    connect(&service, &QmlDialogService::confirmResolved, &service,
            [&](int id, bool accepted) {
                events.append(QStringLiteral("resolved:%1:%2").arg(id)
                                  .arg(accepted ? QStringLiteral("true")
                                                : QStringLiteral("false")));
            });

    const int firstId = service.confirm(QStringLiteral("first"), QStringLiteral("one"),
                                        [&](bool accepted) {
                                            events.append(QStringLiteral("callback:%1")
                                                              .arg(accepted
                                                                       ? QStringLiteral("true")
                                                                       : QStringLiteral("false")));
                                        });
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first(), QStringLiteral("active:%1").arg(firstId));
    service.accept();
    QCOMPARE(events.size(), 5);
    QCOMPARE(events.at(0), QStringLiteral("active:%1").arg(firstId));
    QCOMPARE(events.at(1), QStringLiteral("inactive"));
    QCOMPARE(events.at(2), QStringLiteral("resolved:%1:true").arg(firstId));
    QCOMPARE(events.at(3), QStringLiteral("callback:true"));
    QCOMPARE(events.at(4), QStringLiteral("active:%1").arg(injectedId));
    QVERIFY(injectedId > firstId);
    QVERIFY(service.active());
    QCOMPARE(service.activeRequestId(), injectedId);
    QCOMPARE(service.kind(), QStringLiteral("confirm"));
    QCOMPARE(service.title(), QStringLiteral("injected"));
    service.accept();
    QVERIFY(!service.active());

    QmlDialogService callbackService;
    QStringList callbackEvents;
    bool activeInsideCallback = true;
    int fromCallbackId = 0;
    connect(&callbackService, &QmlDialogService::currentChanged, &callbackService, [&] {
        callbackEvents.append(callbackService.active()
                                  ? QStringLiteral("active:%1")
                                        .arg(callbackService.activeRequestId())
                                  : QStringLiteral("inactive"));
    });
    const int callbackFirstId =
        callbackService.confirm(QStringLiteral("first"), QStringLiteral("one"),
                                [&](bool) {
                                    callbackEvents.append(QStringLiteral("callback:first"));
                                    fromCallbackId = callbackService.confirm(
                                        QStringLiteral("fromCallback"), QStringLiteral("two"));
                                    activeInsideCallback = callbackService.active();
                                });
    callbackService.accept();
    QVERIFY(fromCallbackId > callbackFirstId);
    QVERIFY(!activeInsideCallback);
    QVERIFY(callbackService.active());
    QCOMPARE(callbackService.activeRequestId(), fromCallbackId);
    QCOMPARE(callbackService.title(), QStringLiteral("fromCallback"));
    QCOMPARE(callbackEvents.size(), 4);
    QCOMPARE(callbackEvents.at(0), QStringLiteral("active:%1").arg(callbackFirstId));
    QCOMPARE(callbackEvents.at(1), QStringLiteral("inactive"));
    QCOMPARE(callbackEvents.at(2), QStringLiteral("callback:first"));
    QCOMPARE(callbackEvents.at(3), QStringLiteral("active:%1").arg(fromCallbackId));
    callbackService.accept();
    QVERIFY(!callbackService.active());
}

QTEST_MAIN(TestQmlDialogs)
#include "tst_qml_dialogs.moc"
