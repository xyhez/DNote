#include "QmlRecallWindow.h"

#include <QCoreApplication>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

class TestQmlRecall : public QObject
{
    Q_OBJECT

private slots:
    void loadsCleanly();
    void submitValidationAndSignal();
    void answerSourcesAndOpen();
    void errorAndCancel();
    void escapeAndClose();
    void windowCloseLifecycle();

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

    static QObject *findByObjectName(QmlRecallWindow &window, const QString &name)
    {
        if (!window.view() || !window.view()->rootObject())
            return nullptr;
        if (window.view()->rootObject()->objectName() == name)
            return window.view()->rootObject();
        if (auto *rootItem = qobject_cast<QQuickItem *>(window.view()->rootObject())) {
            if (QObject *found = findItemRecursive(rootItem, name))
                return found;
        }
        return window.view()->rootObject()->findChild<QObject *>(name);
    }

    static QObject *viewModel(QmlRecallWindow &window)
    {
        return window.view()->rootContext()
            ->contextProperty(QStringLiteral("recallModel"))
            .value<QObject *>();
    }
};

void TestQmlRecall::loadsCleanly()
{
    QmlRecallWindow window;
    QVERIFY2(window.loadErrors().isEmpty(),
             qPrintable(window.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY(window.view()->rootObject());
    QCOMPARE(window.view()->width(), 580);
    QCOMPARE(window.view()->height(), 520);
    QCOMPARE(window.view()->title(), QStringLiteral("回忆便签"));

    QObject *questionEdit = findByObjectName(window, QStringLiteral("recallQuestionEdit"));
    QObject *askButton = findByObjectName(window, QStringLiteral("recallAskButton"));
    QObject *statusLabel = findByObjectName(window, QStringLiteral("recallStatusLabel"));
    QObject *answerView = findByObjectName(window, QStringLiteral("recallAnswerView"));
    QObject *sourcesTitle = findByObjectName(window, QStringLiteral("recallSourcesTitle"));
    QVERIFY(questionEdit && askButton && statusLabel && answerView && sourcesTitle);
    QCOMPARE(questionEdit->property("text").toString(), QString());
    QCOMPARE(questionEdit->property("maximumLength").toInt(), 1000);
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("输入问题，按 Enter 回忆；问题与命中的便签片段会发送到 OpenCode 所选模型。"));
    QVERIFY(!answerView->property("visible").toBool());
    QVERIFY(!sourcesTitle->property("visible").toBool());
    QCOMPARE(sourcesTitle->property("height").toReal(), 0.0);
}

void TestQmlRecall::submitValidationAndSignal()
{
    QmlRecallWindow window;
    QSignalSpy submitted(&window, &QmlRecallWindow::questionSubmitted);
    window.showWithFocus();

    QObject *vm = viewModel(window);
    QVERIFY(vm);
    window.setQuestionText(QStringLiteral("   "));
    QMetaObject::invokeMethod(vm, "submit");
    QCOMPARE(submitted.count(), 0);
    QObject *statusLabel = findByObjectName(window, QStringLiteral("recallStatusLabel"));
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("请输入要回忆的问题。"));

    window.setQuestionText(QStringLiteral("SQLite 文章"));
    QMetaObject::invokeMethod(vm, "submit");
    QCOMPARE(submitted.count(), 1);
    QCOMPARE(submitted.first().first().toString(), QStringLiteral("SQLite 文章"));
    QVERIFY(window.isLoading());
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("正在回忆…"));
    window.view()->close();
}

void TestQmlRecall::answerSourcesAndOpen()
{
    QmlRecallWindow window;
    QSignalSpy openSpy(&window, &QmlRecallWindow::openNoteRequested);
    window.showWithFocus();
    QCoreApplication::processEvents();
    window.showLoading();
    QVERIFY(window.isLoading());

    RecallSource first;
    first.index = 2;
    first.noteId = QStringLiteral("note-1");
    first.title = QStringLiteral("SQLite 笔记");
    first.date = QStringLiteral("2026-12-21");
    first.location = QStringLiteral("技术");
    first.snippet = QStringLiteral("SQLite FTS 检索片段");
    RecallSource second;
    second.noteId = QStringLiteral("note-2");
    second.title = QStringLiteral("无日期笔记");
    second.snippet = QStringLiteral("片段");

    window.showAnswer(QStringLiteral("# 回答\n\n- 第一条\n- 第二条"),
                      QList<RecallSource>{first, second});
    QCoreApplication::processEvents();
    QVERIFY(!window.isLoading());
    QObject *answerView = findByObjectName(window, QStringLiteral("recallAnswerView"));
    QObject *answerText = findByObjectName(window, QStringLiteral("recallAnswerText"));
    QObject *sourceTitle = findByObjectName(window, QStringLiteral("recallSourcesTitle"));
    QObject *openButton = findByObjectName(window, QStringLiteral("recallOpenNoteButton"));
    QVERIFY(answerView && answerText && sourceTitle && openButton);
    QVERIFY(answerView->property("visible").toBool());
    QCOMPARE(answerText->property("text").toString(),
             QStringLiteral("# 回答\n\n- 第一条\n- 第二条"));
    QVERIFY(sourceTitle->property("visible").toBool());
    QVERIFY(sourceTitle->property("height").toReal() > 0.0);

    auto *openItem = qobject_cast<QQuickItem *>(openButton);
    QVERIFY(openItem);
    QVERIFY(openItem->isVisible());
    const QPointF center =
        openItem->mapToScene(QPointF(openItem->width() / 2.0, openItem->height() / 2.0));
    QTest::mouseClick(window.view(), Qt::LeftButton, Qt::NoModifier, center.toPoint());
    QCoreApplication::processEvents();
    QCOMPARE(openSpy.count(), 1);
    QCOMPARE(openSpy.first().first().toString(), QStringLiteral("note-1"));

    QObject *vm = viewModel(window);
    QVERIFY(vm);
    QMetaObject::invokeMethod(vm, "openNote", Q_ARG(QString, QStringLiteral("note-2")));
    QCOMPARE(openSpy.count(), 2);
    QCOMPARE(openSpy.last().first().toString(), QStringLiteral("note-2"));
    window.view()->close();
}

void TestQmlRecall::errorAndCancel()
{
    QmlRecallWindow window;
    QSignalSpy cancelSpy(&window, &QmlRecallWindow::cancelRequested);
    window.showLoading();
    QVERIFY(window.isLoading());
    window.showError(QStringLiteral("网络超时"));
    QVERIFY(!window.isLoading());
    QObject *statusLabel = findByObjectName(window, QStringLiteral("recallStatusLabel"));
    QVERIFY(statusLabel);
    QCOMPARE(statusLabel->property("text").toString(),
             QStringLiteral("回忆失败：网络超时"));
    QObject *answerView = findByObjectName(window, QStringLiteral("recallAnswerView"));
    QVERIFY(!answerView->property("visible").toBool());

    window.showLoading();
    QObject *vm = viewModel(window);
    QMetaObject::invokeMethod(vm, "cancel");
    QVERIFY(!window.isLoading());
    QCOMPARE(cancelSpy.count(), 1);
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("已取消。"));
    window.view()->close();
}

void TestQmlRecall::escapeAndClose()
{
    QmlRecallWindow window;
    QSignalSpy cancelSpy(&window, &QmlRecallWindow::cancelRequested);
    window.showWithFocus();
    QVERIFY(window.view()->isVisible());
    QTest::keyClick(window.view(), Qt::Key_Escape);
    QVERIFY(!window.view()->isVisible());
    QCOMPARE(cancelSpy.count(), 0);

    window.showWithFocus();
    window.showLoading();
    QTest::keyClick(window.view(), Qt::Key_Escape);
    QCOMPARE(cancelSpy.count(), 1);
    QVERIFY(!window.isLoading());
    QVERIFY(window.view()->isVisible());
    window.view()->close();
}

void TestQmlRecall::windowCloseLifecycle()
{
    QmlRecallWindow window;
    QSignalSpy cancelSpy(&window, &QmlRecallWindow::cancelRequested);
    window.showWithFocus();
    QCoreApplication::processEvents();
    QVERIFY(window.view()->isVisible());
    QVERIFY(!window.isLoading());
    window.view()->close();
    QCoreApplication::processEvents();
    QVERIFY(!window.view()->isVisible());
    QCOMPARE(cancelSpy.count(), 0);

    window.showWithFocus();
    QCoreApplication::processEvents();
    QVERIFY(window.view()->isVisible());
    window.showLoading();
    QVERIFY(window.isLoading());
    window.view()->close();
    QCoreApplication::processEvents();
    QCOMPARE(cancelSpy.count(), 1);
    QVERIFY(!window.isLoading());
    QVERIFY(!window.view()->isVisible());
    QObject *statusLabel = findByObjectName(window, QStringLiteral("recallStatusLabel"));
    QVERIFY(statusLabel);
    QCOMPARE(statusLabel->property("text").toString(), QStringLiteral("已取消。"));
}

QTEST_MAIN(TestQmlRecall)
#include "tst_qml_recall.moc"
