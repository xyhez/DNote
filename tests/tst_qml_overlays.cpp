#include "QmlAiResultPopup.h"
#include "QmlDockPreview.h"
#include "QmlDockRail.h"
#include "QmlMagicLampOverlay.h"
#include "QmlOverlayHost.h"
#include "QmlReminderPopup.h"
#include "QmlToast.h"
#include "platform/WindowIntegration.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QJSValue>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QWindow>

#include <algorithm>

namespace {

QStringList g_capturedWarnings;
QtMessageHandler g_previousMessageHandler = nullptr;

void overlayMessageHandler(QtMsgType type, const QMessageLogContext &context,
                           const QString &message)
{
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        g_capturedWarnings.append(message);
    if (g_previousMessageHandler)
        g_previousMessageHandler(type, context, message);
}

struct LoadMessageCapture {
    LoadMessageCapture()
    {
        g_capturedWarnings.clear();
        g_previousMessageHandler = qInstallMessageHandler(overlayMessageHandler);
    }
    ~LoadMessageCapture() { qInstallMessageHandler(g_previousMessageHandler); }
    QStringList warnings() const { return g_capturedWarnings; }
};

class PressCounter : public QObject
{
public:
    int presses = 0;

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonPress)
            ++presses;
        return QObject::eventFilter(watched, event);
    }
};

} // namespace

class TestQmlOverlays : public QObject
{
    Q_OBJECT

private slots:
    void loadsCleanly();
    void toastShowsAutoHidesAndUndo();
    void reminderPresetsSetClearAndDismiss();
    void aiPopupStatesButtonsAndEscape();
    void aiPopupHostFacadeHideAndHighDpiEdges();
    void aiPopupGeometryPaletteDragResize();

    void dockRailLoadsRendersAndMatchesLegacyGeometry();
    void dockPreviewContentRevealAndTiming();
    void dockRailHoverPreviewDelaysContentAndBounds();
    void dockRailClickDragSnapAndMenu();
    void dockRailContextMenuDismissesOnOutsideEscAndDeactivate();
    void dockRailCollapseGuardsAndCleansTransientState();
    void dockRailPreviewAndMenuGeometryEdges();
    void dockRailExpandCollapseSignalsAndEdges();
    void magicLampGeometryRenderAndFinish();
    void magicLampFormulaParityAndReentrancy();
    void overlayHostFlagsAndPlatformState();

private:
    static QQuickItem *findItem(QQuickView *view, const QString &name)
    {
        if (!view || !view->rootObject())
            return nullptr;
        return view->rootObject()->findChild<QQuickItem *>(name);
    }

    static QQuickItem *findVisualItem(QQuickItem *root, const QString &name)
    {
        if (!root)
            return nullptr;
        if (root->objectName() == name)
            return root;
        for (QQuickItem *child : root->childItems()) {
            if (QQuickItem *found = findVisualItem(child, name))
                return found;
        }
        return nullptr;
    }

    static QPoint itemCenter(QQuickView *view, const QString &name)
    {
        QQuickItem *item = findItem(view, name);
        if (!item || item->width() <= 0 || item->height() <= 0)
            return QPoint(-1, -1);
        return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    }

    static bool clickItem(QQuickView *view, const QString &name)
    {
        QQuickItem *item = findItem(view, name);
        if (!item)
            return false;
        if (item->width() <= 0 || item->height() <= 0) {
            QTest::qWait(30);
            QCoreApplication::processEvents();
        }
        if (item->width() <= 0 || item->height() <= 0)
            return false;
        const QPoint pos = itemCenter(view, name);
        if (pos.x() < 0 || pos.y() < 0)
            return false;
        QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, pos);
        QCoreApplication::processEvents();
        return true;
    }

    static void sendMouse(QQuickView *view, QEvent::Type type, const QPoint &local,
                          const QPoint &global, Qt::MouseButton button,
                          Qt::MouseButtons buttons)
    {
        QMouseEvent event(type, local, global, button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &event);
        QCoreApplication::processEvents();
    }

    static bool clickItemGlobal(QQuickView *view, const QString &name)
    {
        QQuickItem *item = findItem(view, name);
        if (!view || !item)
            return false;
        if (item->width() <= 0 || item->height() <= 0) {
            QTest::qWait(30);
            QCoreApplication::processEvents();
        }
        if (item->width() <= 0 || item->height() <= 0)
            return false;
        const QPoint local = item->mapToScene(QPointF(item->width() / 2,
                                                      item->height() / 2)).toPoint();
        if (local.x() < 0 || local.y() < 0)
            return false;
        const QPoint global = view->position() + local;
        sendMouse(view, QEvent::MouseButtonPress, local, global,
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(view, QEvent::MouseButtonRelease, local, global,
                  Qt::LeftButton, Qt::NoButton);
        return true;
    }

    static QmlDockTab makeDockTab(const QString &id, const QString &title = QStringLiteral("便签"),
                                  const QString &preview = QString(),
                                  const QString &paper = QStringLiteral("#FFF3C4"))
    {
        QmlDockTab tab;
        tab.id = id;
        tab.title = title;
        tab.preview = preview;
        tab.paper = QColor(paper);
        tab.ink = QColor(QStringLiteral("#2B2B2B"));
        return tab;
    }
};

void TestQmlOverlays::loadsCleanly()
{
    LoadMessageCapture capture;
    QmlToast toast;
    QmlReminderPopup reminder;
    QmlAiResultPopup aiPopup;

    QVERIFY2(toast.loadErrors().isEmpty(),
             qPrintable(toast.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY2(reminder.loadErrors().isEmpty(),
             qPrintable(reminder.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY2(aiPopup.loadErrors().isEmpty(),
             qPrintable(aiPopup.loadErrors().join(QStringLiteral("\n"))));

    QVERIFY(toast.view()->rootObject());
    QVERIFY(reminder.view()->rootObject());
    QVERIFY(aiPopup.view()->rootObject());

    QCOMPARE(toast.view()->rootObject()->objectName(), QStringLiteral("toastRoot"));
    QCOMPARE(reminder.view()->rootObject()->objectName(), QStringLiteral("reminderPopupRoot"));
    QCOMPARE(aiPopup.view()->rootObject()->objectName(), QStringLiteral("aiResultPopup"));

    QVERIFY(findItem(toast.view(), QStringLiteral("toastMessageLabel")));
    QVERIFY(findItem(toast.view(), QStringLiteral("toastUndoButton")));
    QVERIFY(findItem(reminder.view(), QStringLiteral("reminderDateEdit")));
    QVERIFY(findItem(reminder.view(), QStringLiteral("reminderSetButton")));
    QVERIFY(findItem(reminder.view(), QStringLiteral("reminderClearButton")));
    QVERIFY(findItem(reminder.view(), QStringLiteral("reminderCloseButton")));
    QVERIFY(findItem(reminder.view(), QStringLiteral("reminderPreset15Button")));
    QVERIFY(findItem(reminder.view(), QStringLiteral("reminderPreset60Button")));
    QVERIFY(findItem(reminder.view(), QStringLiteral("reminderPresetTomorrowButton")));

    QCOMPARE(aiPopup.objectName(), QStringLiteral("aiResultPopup"));
    QCOMPARE(aiPopup.view()->objectName(), QStringLiteral("aiResultPopup"));
    QVERIFY(!aiPopup.isVisible());
    QVERIFY(findItem(aiPopup.view(), QStringLiteral("aiPopupTitle")));
    QVERIFY(findItem(aiPopup.view(), QStringLiteral("aiPopupBody")));
    QVERIFY(findItem(aiPopup.view(), QStringLiteral("aiPopupBodyText")));
    QVERIFY(findItem(aiPopup.view(), QStringLiteral("aiCopyButton")));
    QVERIFY(findItem(aiPopup.view(), QStringLiteral("aiReplaceButton")));
    QVERIFY(findItem(aiPopup.view(), QStringLiteral("aiCancelButton")));
    QVERIFY(findItem(aiPopup.view(), QStringLiteral("aiResizeGrip")));

    QVERIFY(!toast.view()->isVisible());
    QVERIFY(!reminder.view()->isVisible());
    QVERIFY(!aiPopup.view()->isVisible());

    QCOMPARE(toast.view()->height(), 50);
    QCOMPARE(toast.autoHideInterval(), 4000);
    QTimer *timer = toast.findChild<QTimer *>(QStringLiteral("toastTimer"));
    QVERIFY(timer);
    QVERIFY(timer->isSingleShot());
    QCOMPARE(timer->interval(), 4000);

    QCOMPARE(reminder.view()->size(), QSize(360, 204));
    QVERIFY(reminder.dateTime().isValid());

    QCOMPARE(aiPopup.view()->size(), QSize(720, 405));
    QCOMPARE(aiPopup.view()->minimumSize(), QSize(480, 270));
    QVERIFY(!aiPopup.isLoading());
    QCOMPARE(aiPopup.title(), QString());
    QCOMPARE(aiPopup.contentText(), QString());
    QVERIFY(!aiPopup.copyVisible());
    QVERIFY(!aiPopup.replaceVisible());
    QCOMPARE(aiPopup.cancelText(), QStringLiteral("取消"));
    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));
}

void TestQmlOverlays::toastShowsAutoHidesAndUndo()
{
    QmlToast toast;
    QSignalSpy undoSpy(&toast, &QmlToast::undoClicked);
    const QRect anchor(100, 120, 520, 400);

    // Anchored show with undo and exact legacy geometry.
    toast.showMessage(QStringLiteral("便签已入库"), QStringLiteral("撤销"), anchor);
    QVERIFY(toast.view()->isVisible());
    QCOMPARE(toast.message(), QStringLiteral("便签已入库"));
    QCOMPARE(toast.undoText(), QStringLiteral("撤销"));
    QVERIFY(toast.undoVisible());
    QCOMPARE(toast.view()->height(), 50);
    QTimer *timer = toast.findChild<QTimer *>(QStringLiteral("toastTimer"));
    QVERIFY(timer);
    QVERIFY(timer->isActive());
    QVERIFY(timer->remainingTime() > 3500);
    const int anchoredWidth = toast.view()->width();
    QVERIFY(anchoredWidth >= 300);
    QCOMPARE(toast.view()->position().x(), anchor.center().x() - anchoredWidth / 2);
    QCOMPARE(toast.view()->position().y(), anchor.bottom() - 20 - 50 + 1);
    QCoreApplication::processEvents();

    QQuickItem *messageLabel = findItem(toast.view(), QStringLiteral("toastMessageLabel"));
    QQuickItem *undoButton = findItem(toast.view(), QStringLiteral("toastUndoButton"));
    QVERIFY(messageLabel);
    QVERIFY(undoButton);
    QCOMPARE(messageLabel->property("text").toString(), QStringLiteral("便签已入库"));
    QVERIFY(undoButton->property("visible").toBool());
    QCOMPARE(undoButton->property("text").toString(), QStringLiteral("撤销"));

    // Clicking undo hides the toast and emits undoClicked.
    QVERIFY(clickItem(toast.view(), QStringLiteral("toastUndoButton")));
    QTRY_COMPARE_WITH_TIMEOUT(undoSpy.count(), 1, 500);
    QVERIFY(!toast.view()->isVisible());

    // Empty undo text hides the action button and keeps the minimum width.
    toast.showMessage(QStringLiteral("已复制markdown格式到粘贴板"), QString(), anchor);
    QVERIFY(toast.view()->isVisible());
    QVERIFY(!toast.undoVisible());
    QVERIFY(!undoButton->property("visible").toBool());
    QVERIFY(toast.view()->width() >= 300);
    QCOMPARE(toast.view()->position().y(), anchor.bottom() - 20 - 50 + 1);
    QCoreApplication::processEvents();
    QCOMPARE(messageLabel->property("text").toString(),
             QStringLiteral("已复制markdown格式到粘贴板"));

    // Width adapts to longer content instead of staying fixed.
    toast.showMessage(QString(80, QLatin1Char('W')), QStringLiteral("撤销"), anchor);
    QVERIFY(toast.view()->width() > 300);
    QVERIFY(toast.view()->width() >= anchoredWidth);

    // Default anchored branch without an anchor uses the primary screen bottom center.
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        toast.showMessage(QStringLiteral("底部提示"), QStringLiteral("撤销"));
        QVERIFY(toast.view()->isVisible());
        const int width = toast.view()->width();
        QCOMPARE(toast.view()->position().x(), available.center().x() - width / 2);
        QCOMPARE(toast.view()->position().y(), available.bottom() - 50 - 46);
    }

    // Auto-hide path uses the timer; shorten it only for test speed.
    toast.setAutoHideInterval(120);
    QCOMPARE(toast.autoHideInterval(), 120);
    toast.showMessage(QStringLiteral("自动隐藏"), QString(), anchor);
    QVERIFY(toast.view()->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!toast.view()->isVisible(), 1000);
    QCOMPARE(undoSpy.count(), 1);
}

void TestQmlOverlays::reminderPresetsSetClearAndDismiss()
{
    QmlReminderPopup popup;
    QSignalSpy setSpy(&popup, &QmlReminderPopup::reminderSet);
    QSignalSpy clearSpy(&popup, &QmlReminderPopup::reminderCleared);
    QSignalSpy dismissedSpy(&popup, &QmlReminderPopup::dismissed);

    const QDateTime future(QDate::currentDate().addDays(2), QTime(10, 30));
    popup.setReminder(future);
    QCOMPARE(popup.dateTime(), future);
    QCOMPARE(popup.inputText(), future.toString(QStringLiteral("yyyy/MM/dd HH:mm")));

    // Invalid reminder falls back to 15 minutes from now.
    popup.setReminder(QDateTime());
    QVERIFY(popup.dateTime().isValid());
    const qint64 fallbackDelta = QDateTime::currentDateTime().secsTo(popup.dateTime());
    QVERIFY(fallbackDelta >= 895 && fallbackDelta <= 910);

    const QRect anchor(200, 100, 520, 620);
    popup.showFor(anchor);
    QVERIFY(popup.view()->isVisible());
    QCOMPARE(popup.view()->size(), QSize(360, 204));
    QCOMPARE(popup.view()->position(), QPoint(200 + 520 - 16 - 360, 100 + 64));
    QTest::qWait(30);

    // Preset buttons use the current time at click.
    const QDateTime before15 = QDateTime::currentDateTime();
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderPreset15Button")));
    const qint64 delta15 = before15.secsTo(popup.dateTime());
    QVERIFY(delta15 >= 895 && delta15 <= 910);
    QCOMPARE(popup.inputText(),
             popup.dateTime().toString(QStringLiteral("yyyy/MM/dd HH:mm")));

    const QDateTime before60 = QDateTime::currentDateTime();
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderPreset60Button")));
    const qint64 delta60 = before60.secsTo(popup.dateTime());
    QVERIFY(delta60 >= 3595 && delta60 <= 3610);

    const QDateTime now = QDateTime::currentDateTime();
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderPresetTomorrowButton")));
    QCOMPARE(popup.dateTime().date(), now.date().addDays(1));
    QCOMPARE(popup.dateTime().time(), QTime(9, 0));

    // Edit the date text and confirm a future time.
    const QDate explicitDate = QDate::currentDate().addDays(3);
    const QDateTime explicitTarget(explicitDate, QTime(11, 45));
    const QString explicitText = explicitTarget.toString(QStringLiteral("yyyy/MM/dd HH:mm"));
    popup.setInputText(explicitText);
    QCoreApplication::processEvents();
    QQuickItem *dateEdit = findItem(popup.view(), QStringLiteral("reminderDateEdit"));
    QVERIFY(dateEdit);
    QCOMPARE(dateEdit->property("text").toString(), explicitText);
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderSetButton")));
    QCOMPARE(setSpy.count(), 1);
    QCOMPARE(setSpy.first().first().toDateTime(), explicitTarget);
    QVERIFY(!popup.view()->isVisible());
    QCOMPARE(dismissedSpy.count(), 0);

    // A time in the past is pushed to at least one minute from now.
    popup.showFor(anchor);
    QVERIFY(popup.view()->isVisible());
    popup.setInputText(QStringLiteral("2000/01/01 08:30"));
    const QDateTime beforePast = QDateTime::currentDateTime();
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderSetButton")));
    QCOMPARE(setSpy.count(), 2);
    const QDateTime pastTarget = setSpy.at(1).first().toDateTime();
    const qint64 protectedDelta = beforePast.secsTo(pastTarget);
    QVERIFY(protectedDelta >= 58 && protectedDelta <= 66);
    QVERIFY(!popup.view()->isVisible());
    QCOMPARE(dismissedSpy.count(), 0);

    // Invalid/empty text falls back to the last valid date instead of failing.
    popup.showFor(anchor);
    popup.setInputText(QString());
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderSetButton")));
    QCOMPARE(setSpy.count(), 3);
    QVERIFY(setSpy.at(2).first().toDateTime().isValid());
    QVERIFY(!popup.view()->isVisible());

    // Clearing emits reminderCleared and hides without dismissed.
    popup.showFor(anchor);
    QVERIFY(popup.view()->isVisible());
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderClearButton")));
    QCOMPARE(clearSpy.count(), 1);
    QVERIFY(!popup.view()->isVisible());
    QCOMPARE(dismissedSpy.count(), 0);
    QCOMPARE(setSpy.count(), 3);

    // Close button closes without applying and emits dismissed.
    popup.showFor(anchor);
    QVERIFY(popup.view()->isVisible());
    QVERIFY(clickItem(popup.view(), QStringLiteral("reminderCloseButton")));
    QCOMPARE(dismissedSpy.count(), 1);
    QVERIFY(!popup.view()->isVisible());
    QCOMPARE(setSpy.count(), 3);
    QCOMPARE(clearSpy.count(), 1);

    // Esc is handled by the host event filter only, so dismissal fires once.
    popup.showFor(anchor);
    QVERIFY(popup.view()->isVisible());
    QTest::keyClick(popup.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCOMPARE(dismissedSpy.count(), 2);
    QVERIFY(!popup.view()->isVisible());
    QCOMPARE(setSpy.count(), 3);
    QCOMPARE(clearSpy.count(), 1);
}

void TestQmlOverlays::aiPopupStatesButtonsAndEscape()
{
    QmlAiResultPopup popup;
    QSignalSpy copySpy(&popup, &QmlAiResultPopup::copyRequested);
    QSignalSpy replaceSpy(&popup, &QmlAiResultPopup::replaceRequested);
    QSignalSpy cancelSpy(&popup, &QmlAiResultPopup::cancelRequested);

    QQuickItem *title = findItem(popup.view(), QStringLiteral("aiPopupTitle"));
    QQuickItem *body = findItem(popup.view(), QStringLiteral("aiPopupBody"));
    QQuickItem *copyButton = findItem(popup.view(), QStringLiteral("aiCopyButton"));
    QQuickItem *replaceButton = findItem(popup.view(), QStringLiteral("aiReplaceButton"));
    QQuickItem *cancelButton = findItem(popup.view(), QStringLiteral("aiCancelButton"));
    QVERIFY(title && body && copyButton && replaceButton && cancelButton);

    popup.showHint(QStringLiteral("请先选中要翻译的文本"));
    QVERIFY(!popup.isLoading());
    QCOMPARE(popup.title(), QStringLiteral("AI 助手"));
    QCOMPARE(popup.contentText(), QStringLiteral("请先选中要翻译的文本"));
    QVERIFY(!popup.copyVisible());
    QVERIFY(!popup.replaceVisible());
    QCOMPARE(popup.cancelText(), QStringLiteral("关闭"));
    QCoreApplication::processEvents();
    QCOMPARE(title->property("text").toString(), QStringLiteral("AI 助手"));
    QCOMPARE(body->property("text").toString(), QStringLiteral("请先选中要翻译的文本"));
    QVERIFY(!copyButton->property("visible").toBool());
    QVERIFY(!replaceButton->property("visible").toBool());
    QCOMPARE(cancelButton->property("text").toString(), QStringLiteral("关闭"));

    popup.showLoading(AiAction::Translate);
    QVERIFY(popup.isLoading());
    QCOMPARE(popup.title(), QStringLiteral("AI 翻译"));
    QCOMPARE(popup.contentText(), QStringLiteral("正在翻译，请稍候…"));
    QVERIFY(!popup.copyVisible());
    QVERIFY(!popup.replaceVisible());
    QCOMPARE(popup.cancelText(), QStringLiteral("取消"));
    QCoreApplication::processEvents();
    QCOMPARE(body->property("text").toString(), QStringLiteral("正在翻译，请稍候…"));

    popup.showLoading(AiAction::TranslateExplain);
    QVERIFY(popup.isLoading());
    QCOMPARE(popup.title(), QStringLiteral("AI 翻译讲解"));
    QCOMPARE(popup.contentText(), QStringLiteral("正在准备翻译讲解，请稍候…"));

    const QString markdown = QStringLiteral("# 译文\n\n- **Hello**\n- 第二项");
    popup.showResult(AiAction::Translate, markdown);
    QVERIFY(!popup.isLoading());
    QCOMPARE(popup.title(), QStringLiteral("AI 翻译"));
    QVERIFY(popup.contentText().contains(QStringLiteral("Hello")));
    QVERIFY(popup.contentText().contains(QStringLiteral("第二项")));
    QVERIFY(popup.markdownMode());
    QVERIFY(popup.copyVisible());
    QVERIFY(popup.replaceVisible());
    QCOMPARE(popup.cancelText(), QStringLiteral("取消"));
    QCoreApplication::processEvents();
    QCOMPARE(body->property("text").toString(), markdown);
    QCOMPARE(title->property("text").toString(), QStringLiteral("AI 翻译"));
    QVERIFY(copyButton->property("visible").toBool());
    QVERIFY(replaceButton->property("visible").toBool());
    QCOMPARE(cancelButton->property("text").toString(), QStringLiteral("取消"));

    popup.placeNear(QPoint(600, 400), QRect(0, 0, 1200, 800));
    popup.view()->show();
    QTest::qWait(30);
    QVERIFY(clickItem(popup.view(), QStringLiteral("aiCopyButton")));
    QCOMPARE(copySpy.count(), 1);
    QVERIFY(popup.view()->isVisible());
    QVERIFY(clickItem(popup.view(), QStringLiteral("aiReplaceButton")));
    QCOMPARE(replaceSpy.count(), 1);
    QVERIFY(clickItem(popup.view(), QStringLiteral("aiCancelButton")));
    QCOMPARE(cancelSpy.count(), 1);
    QVERIFY(popup.view()->isVisible());
    popup.view()->hide();

    popup.showResult(AiAction::TranslateExplain,
                     QStringLiteral("## 译文\n- 世界\n## 句型结构\n- 主句主干"));
    QVERIFY(!popup.isLoading());
    QCOMPARE(popup.title(), QStringLiteral("AI 翻译讲解"));
    QVERIFY(!popup.replaceVisible());
    QVERIFY(popup.copyVisible());
    QCOMPARE(popup.cancelText(), QStringLiteral("关闭"));
    QVERIFY(popup.contentText().contains(QStringLiteral("句型结构")));
    QCoreApplication::processEvents();
    QVERIFY(!replaceButton->property("visible").toBool());
    QVERIFY(copyButton->property("visible").toBool());
    QCOMPARE(cancelButton->property("text").toString(), QStringLiteral("关闭"));

    popup.showError(AiAction::TranslateExplain, QStringLiteral("网络超时"));
    QVERIFY(!popup.isLoading());
    QCOMPARE(popup.title(), QStringLiteral("AI 翻译讲解"));
    QCOMPARE(popup.contentText(), QStringLiteral("网络超时"));
    QVERIFY(!popup.markdownMode());
    QVERIFY(!popup.copyVisible());
    QVERIFY(!popup.replaceVisible());
    QCOMPARE(popup.cancelText(), QStringLiteral("关闭"));

    // Esc is handled by the host event filter only, so cancel fires once.
    popup.showLoading(AiAction::Translate);
    popup.view()->show();
    QTest::qWait(20);
    QTest::keyClick(popup.view(), Qt::Key_Escape);
    QCoreApplication::processEvents();
    QCOMPARE(cancelSpy.count(), 2);
    QVERIFY(popup.isLoading());
    popup.view()->hide();
}

void TestQmlOverlays::aiPopupHostFacadeHideAndHighDpiEdges()
{
    QmlAiResultPopup popup;
    QQuickView *view = popup.view();
    QVERIFY(view);
    QCOMPARE(popup.objectName(), QStringLiteral("aiResultPopup"));
    QCOMPARE(view->objectName(), QStringLiteral("aiResultPopup"));
    QVERIFY(!popup.isVisible());

    const QRect bounds(0, 0, 1200, 800);
    popup.showHint(QStringLiteral("提示内容"));
    popup.placeNear(QPoint(600, 400), bounds);
    popup.show();
    QTest::qWait(30);
    QVERIFY(popup.isVisible());
    QVERIFY(view->isVisible());
    popup.raise();
    popup.hide();
    QCoreApplication::processEvents();
    QVERIFY(!popup.isVisible());
    QVERIFY(!view->isVisible());

    // Hiding during a drag resets both the QML pointer state and host state.
    popup.placeNear(QPoint(600, 400), bounds);
    popup.show();
    QTest::qWait(30);
    QObject *pointerObject = findItem(view, QStringLiteral("aiPopupPointerArea"));
    QVERIFY(pointerObject);
    QVERIFY(!pointerObject->property("pointerActive").toBool());

    const QPoint startPos = view->position();
    const QPoint pressLocal(360, 20);
    const QPoint moveLocal(400, 35);
    sendMouse(view, QEvent::MouseButtonPress, pressLocal, startPos + pressLocal,
              Qt::LeftButton, Qt::LeftButton);
    QVERIFY(pointerObject->property("pointerActive").toBool());
    sendMouse(view, QEvent::MouseMove, moveLocal, startPos + moveLocal,
              Qt::NoButton, Qt::LeftButton);
    QCOMPARE(view->position(), startPos + QPoint(40, 15));
    QVERIFY(pointerObject->property("pointerActive").toBool());

    // Hiding the QQuickView during a drag resets QML and host pointer state.
    view->hide();
    QCoreApplication::processEvents();
    QVERIFY(!popup.isVisible());
    QVERIFY(!pointerObject->property("pointerActive").toBool());
    const QPoint hiddenPos = view->position();
    popup.movePointer(520, 90);
    QCoreApplication::processEvents();
    QCOMPARE(view->position(), hiddenPos);

    popup.show();
    QTest::qWait(20);
    QVERIFY(!pointerObject->property("pointerActive").toBool());
    popup.movePointer(520, 90);
    QCOMPARE(view->position(), hiddenPos);
    popup.hide();
    QCoreApplication::processEvents();
    QVERIFY(!popup.isVisible());
    QVERIFY(!pointerObject->property("pointerActive").toBool());

    // Fractional edge coordinates round consistently with QML's edge query.
    popup.showHint(QStringLiteral("提示内容"));
    popup.placeNear(QPoint(600, 400), bounds);
    QCOMPARE(view->size(), QSize(720, 405));
    QCOMPARE(popup.edgeMaskAt(710.6, 20.0) & 2, 2);
    QCOMPARE(popup.edgeMaskAt(710.4, 20.0) & 2, 0);
    QCOMPARE(popup.edgeMaskAt(300.0, 8.4) & 4, 4);
    QCOMPARE(popup.edgeMaskAt(300.0, 8.6) & 4, 0);

    const int beforeWidth = view->width();
    popup.beginPointer(710.6, 20.0);
    popup.movePointer(630.0, 20.0);
    popup.endPointer();
    QCOMPARE(view->width(), beforeWidth - 81);
}

void TestQmlOverlays::aiPopupGeometryPaletteDragResize()
{
    QmlAiResultPopup popup;
    QQuickView *view = popup.view();
    QVERIFY2(popup.loadErrors().isEmpty(),
             qPrintable(popup.loadErrors().join(QStringLiteral("\n"))));

    // Palette follows the preset note color, custom colors and dark paper ink.
    QCOMPARE(popup.cardColor().name(QColor::HexRgb), QStringLiteral("#fff3c4"));
    QCOMPARE(popup.inkColor(), QColor(QStringLiteral("#2B2B2B")));
    popup.setNoteColor(NoteColor::Mint);
    QCOMPARE(popup.cardColor().name(QColor::HexRgb), QStringLiteral("#d8f6e5"));
    QCOMPARE(popup.inkColor(), QColor(QStringLiteral("#2B2B2B")));
    popup.setNoteColor(NoteColor::Blue, QStringLiteral("#102030"));
    QCOMPARE(popup.cardColor().name(QColor::HexRgb), QStringLiteral("#102030"));
    QCOMPARE(popup.inkColor(), QColor(QStringLiteral("#f4f4f4")));
    popup.setNoteColor(NoteColor::Pink, QStringLiteral("not-a-color"));
    QCOMPARE(popup.cardColor().name(QColor::HexRgb), QStringLiteral("#ffd8e4"));
    QCoreApplication::processEvents();
    QQuickItem *card = findItem(view, QStringLiteral("aiPopupCard"));
    QVERIFY(card);
    QCOMPARE(card->property("paper").value<QColor>().name(QColor::HexRgb),
             QStringLiteral("#ffd8e4"));

    // Placement defaults to 720x405 scaled to the screen bounds and clamped.
    const QRect bounds(0, 0, 1200, 800);
    popup.showHint(QStringLiteral("提示内容"));
    popup.placeNear(QPoint(600, 400), bounds);
    QCOMPARE(view->size(), QSize(720, 405));
    QCOMPARE(view->position(), QPoint(240, 8));

    popup.placeNear(QPoint(100, 100), bounds);
    QCOMPARE(view->position(), QPoint(8, 110));

    // On a smaller screen the default size scales down inside the bounds.
    popup.showHint(QStringLiteral("提示内容"));
    popup.placeNear(QPoint(300, 200), QRect(0, 0, 600, 340));
    QVERIFY(view->width() <= 600 && view->height() <= 340);
    QVERIFY(view->width() >= 480 && view->height() >= 270);
    QVERIFY(QRect(0, 0, 600, 340).contains(view->geometry()));

    // Reset to the standard bounds and show the QML view for pointer events.
    popup.showHint(QStringLiteral("提示内容"));
    popup.placeNear(QPoint(600, 400), bounds);
    QCOMPARE(view->size(), QSize(720, 405));
    QCOMPARE(view->position(), QPoint(240, 8));
    view->show();
    QTest::qWait(30);
    QVERIFY(view->isVisible());

    // Dragging the card body moves the popup within bounds.
    const QPoint startPos = view->position();
    const QPoint dragLocal(360, 20);
    const QPoint dragDelta(80, 60);
    const QPoint dragGlobal = startPos + dragLocal;
    sendMouse(view, QEvent::MouseButtonPress, dragLocal, dragGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseMove, dragLocal + dragDelta, dragGlobal + dragDelta,
              Qt::NoButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseButtonRelease, dragLocal + dragDelta, dragGlobal + dragDelta,
              Qt::LeftButton, Qt::NoButton);
    QCOMPARE(view->position(), startPos + dragDelta);

    // Dragging the bottom-right corner resizes the popup.
    const QSize beforeResize = view->size();
    const QPoint cornerLocal(view->width() - 2, view->height() - 2);
    const QPoint resizeDelta(-80, -50);
    const QPoint cornerGlobal = view->position() + cornerLocal;
    sendMouse(view, QEvent::MouseButtonPress, cornerLocal, cornerGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseMove, cornerLocal + resizeDelta, cornerGlobal + resizeDelta,
              Qt::NoButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseButtonRelease, cornerLocal + resizeDelta,
              cornerGlobal + resizeDelta, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(view->size(), beforeResize + QSize(resizeDelta.x(), resizeDelta.y()));

    // User-resized geometry survives loading becoming a result.
    const QPoint resizedPos = view->position();
    const QSize resizedSize = view->size();
    popup.showResult(AiAction::Translate, QStringLiteral("- 第一项\n- 第二项"));
    QCOMPARE(view->position(), resizedPos);
    QCOMPARE(view->size(), resizedSize);
    QVERIFY(popup.contentText().contains(QStringLiteral("第一项")));

    // Shrinking past the minimum clamps to minimum dimensions.
    const QPoint cornerLocal2(view->width() - 2, view->height() - 2);
    const QPoint tooSmall(200, 150);
    const QPoint cornerGlobal2 = view->position() + cornerLocal2;
    sendMouse(view, QEvent::MouseButtonPress, cornerLocal2, cornerGlobal2,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseMove, tooSmall, cornerGlobal2 + (tooSmall - cornerLocal2),
              Qt::NoButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseButtonRelease, tooSmall, cornerGlobal2 + (tooSmall - cornerLocal2),
              Qt::LeftButton, Qt::NoButton);
    QCOMPARE(view->size(), view->minimumSize());

    // Top-left resize moves the origin while keeping the bottom-right fixed.
    popup.showHint(QStringLiteral("提示内容"));
    popup.placeNear(QPoint(600, 400), bounds);
    QCOMPARE(view->size(), QSize(720, 405));
    const QRect beforeTopLeft = view->geometry();
    const QPoint topLeftLocal(2, 2);
    const QPoint topLeftDelta(10, 12);
    const QPoint topLeftGlobal = view->position() + topLeftLocal;
    sendMouse(view, QEvent::MouseButtonPress, topLeftLocal, topLeftGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseMove, topLeftLocal + topLeftDelta, topLeftGlobal + topLeftDelta,
              Qt::NoButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseButtonRelease, topLeftLocal + topLeftDelta,
              topLeftGlobal + topLeftDelta, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(view->geometry().bottomRight(), beforeTopLeft.bottomRight());
    QCOMPARE(view->position(), beforeTopLeft.topLeft() + topLeftDelta);
    QCOMPARE(view->size(), beforeTopLeft.size()
                               + QSize(-topLeftDelta.x(), -topLeftDelta.y()));

    // Dragging far away stays clamped inside the screen available bounds.
    popup.showHint(QStringLiteral("提示内容"));
    popup.placeNear(QPoint(600, 400), bounds);
    const QPoint dragLocal2(360, 20);
    const QPoint farLocal(710, 400);
    const QPoint dragGlobal2 = view->position() + dragLocal2;
    const QPoint farDelta = farLocal - dragLocal2;
    sendMouse(view, QEvent::MouseButtonPress, dragLocal2, dragGlobal2,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseMove, farLocal, dragGlobal2 + farDelta,
              Qt::NoButton, Qt::LeftButton);
    sendMouse(view, QEvent::MouseButtonRelease, farLocal, dragGlobal2 + farDelta,
              Qt::LeftButton, Qt::NoButton);
    QVERIFY(bounds.contains(view->geometry()));
    QCOMPARE(view->position(), QPoint(480, 388));
    view->hide();
}

void TestQmlOverlays::dockRailLoadsRendersAndMatchesLegacyGeometry()
{
    LoadMessageCapture capture;

    // Legacy edge hit testing, rail sizes, rail placement and preview placement.
    const QRect available(100, 50, 1000, 800);
    QCOMPARE(QmlDockRail::edgeAt(QPoint(105, 400), available), DockEdge::Left);
    QCOMPARE(QmlDockRail::edgeAt(QPoint(1094, 400), available), DockEdge::Right);
    QCOMPARE(QmlDockRail::edgeAt(QPoint(600, 53), available), DockEdge::Top);
    QCOMPARE(QmlDockRail::edgeAt(QPoint(600, 400), available), DockEdge::None);
    QCOMPARE(QmlDockRail::edgeAt(QPoint(103, 53), available), DockEdge::Top);
    QCOMPARE(QmlDockRail::edgeAt(QPoint(115, 400), available, 20), DockEdge::Left);
    QCOMPARE(QmlDockRail::edgeAt(QPoint(115, 400), available, 10), DockEdge::None);
    QCOMPARE(QmlDockRail::edgeAt(QRect(100, 250, 380, 240), QPoint(500, 400), available),
             DockEdge::Left);
    QCOMPARE(QmlDockRail::edgeAt(QRect(720, 250, 380, 240), QPoint(500, 400), available),
             DockEdge::Right);
    QCOMPARE(QmlDockRail::edgeAt(QRect(400, 50, 380, 240), QPoint(500, 400), available),
             DockEdge::Top);
    QCOMPARE(QmlDockRail::edgeAt(QRect(400, 300, 380, 240), QPoint(500, 400), available),
             DockEdge::None);
    QCOMPARE(QmlDockRail::edgeAt(QRect(2000, 300, 380, 240), QPoint(500, 400), available),
             DockEdge::None);

    QCOMPARE(QmlDockRail::railSize(DockEdge::Left, 0), QSize(23, 23));
    QCOMPARE(QmlDockRail::railSize(DockEdge::Left, 3), QSize(23, 98));
    QCOMPARE(QmlDockRail::railSize(DockEdge::Right, 3), QSize(23, 98));
    QCOMPARE(QmlDockRail::railSize(DockEdge::Top, 2), QSize(67, 23));
    QCOMPARE(QmlDockRail::railSize(DockEdge::Right, 100), QSize(23, 800));
    QCOMPARE(QmlDockRail::railGeometry(available, DockEdge::Left, 3),
             QRect(100, 50 + (800 - 98) / 2, 23, 98));
    QCOMPARE(QmlDockRail::railGeometry(available, DockEdge::Right, 3),
             QRect(100 + 1000 - 23, 50 + (800 - 98) / 2, 23, 98));
    QCOMPARE(QmlDockRail::railGeometry(available, DockEdge::Top, 2),
             QRect(100 + (1000 - 67) / 2, 50, 67, 23));

    const QRect leftRail(100, 300, 23, 100);
    const QRect leftTab(103, 304, 17, 28);
    QCOMPARE(QmlDockRail::previewGeometry(leftRail, leftTab, DockEdge::Left, available),
             QRect(131, 288, 208, 58));
    QCOMPARE(QmlDockRail::previewGeometry(QRect(1077, 300, 23, 100),
                                          QRect(1080, 304, 17, 28), DockEdge::Right, available),
             QRect(861, 288, 208, 58));
    QCOMPARE(QmlDockRail::previewGeometry(QRect(400, 50, 100, 23),
                                          QRect(404, 53, 28, 17), DockEdge::Top, available),
             QRect(313, 81, 208, 58));
    QCOMPARE(QmlDockRail::previewGeometry(QRect(1060, 300, 23, 36), leftTab,
                                          DockEdge::Left, available),
             QRect(892, 288, 208, 58));
    QCOMPARE(QmlDockRail::previewGeometry(QRect(100, 300, 23, 36), leftTab,
                                          DockEdge::Right, available),
             QRect(100, 288, 208, 58));
    QCOMPARE(QmlDockRail::previewGeometry(QRect(400, 830, 100, 23), QRect(404, 53, 28, 17),
                                          DockEdge::Top, available),
             QRect(313, 792, 208, 58));

    QmlDockRail left(DockEdge::Left, QStringLiteral("TEST-1"));
    left.setAnimationsEnabled(false);
    QVERIFY2(left.loadErrors().isEmpty(),
             qPrintable(left.loadErrors().join(QStringLiteral("\n"))));
    QCOMPARE(left.view()->objectName(), QStringLiteral("dockRail"));
    QCOMPARE(left.view()->title(), QStringLiteral("DNote 收纳"));
    QCOMPARE(left.view()->rootObject()->objectName(), QStringLiteral("dockRail"));
    QVERIFY(findItem(left.view(), QStringLiteral("dockRailCapsule")));
    QVERIFY(findItem(left.view(), QStringLiteral("dockRailGlassBody")));
    QVERIFY(findItem(left.view(), QStringLiteral("dockRailGlassInnerRim")));
    QVERIFY(findItem(left.view(), QStringLiteral("dockRailGlassStreak")));
    QVERIFY(findItem(left.view(), QStringLiteral("dockRailPointerArea")));

    left.move(100, 100);
    left.show();
    QTest::qWait(40);
    QVERIFY(left.isVisible());
    QImage emptyShot = left.view()->grabWindow().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(emptyShot.size(), QSize(23, 23));
    // The offscreen software backing store grabs onto an opaque surface, so
    // verify the glass tint and layering through composited RGB rather than
    // alpha; QQuickView's transparent window color is checked separately.
    const QColor leadingGlass = emptyShot.pixelColor(11, 6);
    const QColor trailingGlass = emptyShot.pixelColor(11, 17);
    QVERIFY2(leadingGlass.blue() > leadingGlass.red(),
             qPrintable(QStringLiteral("leading color=%1")
                            .arg(leadingGlass.name(QColor::HexArgb))));
    QVERIFY2(trailingGlass.blue() > trailingGlass.red(),
             qPrintable(QStringLiteral("trailing color=%1")
                            .arg(trailingGlass.name(QColor::HexArgb))));
    QVERIFY2(leadingGlass.lightness() > trailingGlass.lightness(),
             qPrintable(QStringLiteral("leading lightness=%1 trailing=%2")
                            .arg(leadingGlass.lightness())
                            .arg(trailingGlass.lightness())));
    const QColor leadingRim = emptyShot.pixelColor(11, 1);
    const QColor trailingEdge = emptyShot.pixelColor(22, 11);
    QVERIFY2(leadingRim.lightness() > leadingGlass.lightness() + 20,
             qPrintable(QStringLiteral("rim lightness=%1 glass=%2")
                            .arg(leadingRim.lightness())
                            .arg(leadingGlass.lightness())));
    QVERIFY2(leadingRim.lightness() > 220,
             qPrintable(QStringLiteral("rim=%1").arg(leadingRim.name(QColor::HexArgb))));
    QVERIFY2(trailingEdge.lightness() < leadingGlass.lightness() + 20,
             qPrintable(QStringLiteral("edge=%1 glass=%2")
                            .arg(trailingEdge.name(QColor::HexArgb))
                            .arg(leadingGlass.name(QColor::HexArgb))));

    // Tabs keep the legacy painted geometry and paper tint.
    left.setTabs({makeDockTab(QStringLiteral("note-1"))});
    left.move(100, 100);
    left.show();
    QTest::qWait(40);
    QCOMPARE(left.view()->size(), QSize(23, 36));
    QQuickItem *tab0 = findVisualItem(qobject_cast<QQuickItem *>(left.view()->rootObject()),
                                      QStringLiteral("dockTab0"));
    QVERIFY(tab0);
    QCOMPARE(tab0->width(), 15.0);
    QCOMPARE(tab0->height(), 26.0);
    QCOMPARE(tab0->x(), 4.0);
    QCOMPARE(tab0->y(), 5.0);
    QCOMPARE(tab0->property("tabId").toString(), QStringLiteral("note-1"));
    QImage tabShot = left.view()->grabWindow().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(tabShot.size(), QSize(23, 36));
    const QColor tabCenter = tabShot.pixelColor(13, 18);
    QVERIFY2(tabCenter.red() > tabCenter.blue() + 10,
             qPrintable(QStringLiteral("tab color=%1")
                            .arg(tabCenter.name(QColor::HexArgb))));
    left.hide();
    QCoreApplication::processEvents();
    QVERIFY(!left.isVisible());

    // The horizontal top-edge capsule preserves the same glass treatment.
    QmlDockRail top(DockEdge::Top, QStringLiteral("TEST-1"));
    top.setAnimationsEnabled(false);
    top.setTabs({makeDockTab(QStringLiteral("a")), makeDockTab(QStringLiteral("b"))});
    QCOMPARE(top.view()->size(), QSize(67, 23));
    top.move(100, 100);
    top.show();
    QTest::qWait(40);
    QImage topImage = top.view()->grabWindow().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(topImage.size(), QSize(67, 23));
    const QColor topGlass = topImage.pixelColor(33, 11);
    QVERIFY2(topGlass.blue() > topGlass.red(),
             qPrintable(QStringLiteral("top glass color=%1")
                            .arg(topGlass.name(QColor::HexArgb))));
    top.hide();

    // Right and top hosts use the legacy centered rail geometry.
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect work = screen->availableGeometry();
        for (DockEdge edge : {DockEdge::Right, DockEdge::Top}) {
            QmlDockRail rail(edge, screen->name());
            rail.setAnimationsEnabled(false);
            rail.setTabs({makeDockTab(QStringLiteral("r1")), makeDockTab(QStringLiteral("r2"))});
            const QRect expected = QmlDockRail::railGeometry(work, edge, 2);
            rail.setGeometry(expected);
            rail.show();
            QTest::qWait(30);
            QCOMPARE(rail.geometry(), expected);
            QCOMPARE(rail.view()->size(), QmlDockRail::railSize(edge, 2));
            QVERIFY(rail.tabGlobalRect(QStringLiteral("r1")).isValid());
            QVERIFY(rail.loadErrors().isEmpty());
            rail.hide();
        }
    }

    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));
}

void TestQmlOverlays::dockPreviewContentRevealAndTiming()
{
    QmlDockPreview preview;
    QVERIFY2(preview.loadErrors().isEmpty(),
             qPrintable(preview.loadErrors().join(QStringLiteral("\n"))));
    QCOMPARE(preview.view()->objectName(), QStringLiteral("dockPreview"));
    QCOMPARE(preview.view()->rootObject()->objectName(), QStringLiteral("dockPreview"));
    QCOMPARE(preview.view()->size(), QSize(208, 58));
    QVERIFY(findItem(preview.view(), QStringLiteral("dockPreviewCard")));
    QVERIFY(findItem(preview.view(), QStringLiteral("dockPreviewStrip")));
    QQuickItem *textItem = findItem(preview.view(), QStringLiteral("dockPreviewText"));
    QVERIFY(textItem);

    const QColor paper(QStringLiteral("#D8F6E5"));
    preview.setContent(QStringLiteral("第一行\n\t第二行"), paper, DockEdge::Top);
    QCOMPARE(preview.previewText(), QStringLiteral("第一行 第二行"));
    QCOMPARE(preview.paper(), paper);
    QCOMPARE(preview.edge(), DockEdge::Top);
    QVERIFY(preview.cardColor().isValid());
    QVERIFY(preview.cardColor() != paper);
    QCoreApplication::processEvents();
    QCOMPARE(textItem->property("text").toString(), QStringLiteral("第一行 第二行"));
    QCOMPARE(textItem->property("maximumLineCount").toInt(), 2);
    QQuickItem *strip = findItem(preview.view(), QStringLiteral("dockPreviewStrip"));
    QVERIFY(strip);
    QCOMPARE(strip->property("color").value<QColor>(), paper);

    preview.setContent(QStringLiteral("   "), paper, DockEdge::Left);
    QCOMPARE(preview.previewText(), QStringLiteral("空白便签"));
    QCOMPARE(preview.edge(), DockEdge::Left);

    QString longText(399, QLatin1Char('a'));
    longText.append(QStringLiteral("😀尾巴"));
    preview.setContent(longText, paper, DockEdge::Left);
    QVERIFY(preview.previewText().size() <= 401);
    QVERIFY(preview.previewText().endsWith(QStringLiteral("…")));
    QVERIFY(!preview.previewText().at(preview.previewText().size() - 2).isHighSurrogate());

    preview.setRevealDuration(40);
    preview.setHideDuration(80);
    preview.setContent(QStringLiteral("预览文字"), paper, DockEdge::Left);
    preview.setProgress(0.0);
    preview.setGeometry(QRect(100, 100, 208, 58));
    preview.animateIn();
    QVERIFY(preview.isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(preview.progress() >= 0.999, 1000);
    QCOMPARE(preview.geometry(), QRect(100, 100, 208, 58));

    preview.animateOut();
    QVERIFY(preview.isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!preview.isVisible(), 1000);
    QCOMPARE(preview.progress(), 0.0);

    preview.show();
    QVERIFY(preview.isVisible());
    preview.hideImmediately();
    QVERIFY(!preview.isVisible());
    QCOMPARE(preview.progress(), 0.0);
}

void TestQmlOverlays::dockRailHoverPreviewDelaysContentAndBounds()
{
    LoadMessageCapture capture;
    QmlDockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
    rail.setAnimationsEnabled(false);
    rail.setPreviewHoverDelay(150);
    rail.setPreviewRevealDuration(40);
    rail.setPreviewHideDuration(120);
    QmlDockTab tab = makeDockTab(QStringLiteral("note-1"), QStringLiteral("标题"),
                                 QStringLiteral("第一行\n第二行"),
                                 QStringLiteral("#D8F6E5"));
    rail.setTabs({tab});
    rail.move(100, 100);
    rail.show();
    QTest::qWait(30);
    QVERIFY(rail.isVisible());
    QVERIFY(!rail.preview());

    // Hover only schedules the preview; it is not shown before the delay.
    const QPoint local(10, 18);
    const QPoint global = rail.view()->position() + local;
    QElapsedTimer elapsed;
    elapsed.start();
    sendMouse(rail.view(), QEvent::MouseMove, local, global, Qt::NoButton, Qt::NoButton);
    QVERIFY(!rail.preview());
    QTest::qWait(20);
    QCoreApplication::processEvents();
    QVERIFY(elapsed.elapsed() < 150);
    QVERIFY(!rail.preview());

    QmlDockPreview *preview = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((preview = rail.preview()) != nullptr, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(preview->isVisible(), 1000);
    QTRY_VERIFY_WITH_TIMEOUT(preview->progress() >= 0.999, 1000);
    QCOMPARE(preview->previewText(), QStringLiteral("第一行 第二行"));
    QCOMPARE(preview->paper(), tab.paper);
    QCOMPARE(preview->edge(), DockEdge::Left);

    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    const QRect railRect(rail.view()->position(), rail.view()->size());
    const QRect localTab(3, 4, 17, 28);
    const QRect globalTab(rail.view()->position() + localTab.topLeft(), localTab.size());
    QCOMPARE(preview->geometry(),
             QmlDockRail::previewGeometry(railRect, globalTab, DockEdge::Left,
                                          screen->availableGeometry()));
    QQuickItem *previewText = findItem(preview->view(), QStringLiteral("dockPreviewText"));
    QVERIFY(previewText);
    QCOMPARE(previewText->property("text").toString(), QStringLiteral("第一行 第二行"));
    QVERIFY2(preview->loadErrors().isEmpty(),
             qPrintable(preview->loadErrors().join(QStringLiteral("\n"))));

    // Leaving fades the preview out over the configured hide duration.
    rail.pointerExited();
    QVERIFY(preview->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!preview->isVisible(), 1000);
    QCOMPARE(preview->progress(), 0.0);

    // Hovering again and pressing a tab hides the preview immediately.
    const QPoint localAgain(12, 18);
    sendMouse(rail.view(), QEvent::MouseMove, localAgain,
              rail.view()->position() + localAgain, Qt::NoButton, Qt::NoButton);
    QTRY_VERIFY_WITH_TIMEOUT(preview->isVisible(), 1000);
    QTRY_VERIFY_WITH_TIMEOUT(preview->progress() >= 0.999, 1000);
    rail.pointerPressed(localAgain.x(), localAgain.y(), 1);
    QVERIFY(!preview->isVisible());
    rail.pointerReleased(localAgain.x(), localAgain.y(), 1);

    // Switching hover straight to another tab also fades the old card.
    QmlDockRail twoTabs(DockEdge::Left, QStringLiteral("TEST-1"));
    twoTabs.setAnimationsEnabled(false);
    twoTabs.setPreviewHoverDelay(10);
    twoTabs.setPreviewRevealDuration(20);
    twoTabs.setPreviewHideDuration(100);
    twoTabs.setTabs({makeDockTab(QStringLiteral("a"), QStringLiteral("A"),
                                 QStringLiteral("甲")),
                     makeDockTab(QStringLiteral("b"), QStringLiteral("B"),
                                 QStringLiteral("乙"))});
    twoTabs.move(100, 100);
    twoTabs.show();
    QTest::qWait(20);
    sendMouse(twoTabs.view(), QEvent::MouseMove, QPoint(10, 18),
              twoTabs.view()->position() + QPoint(10, 18), Qt::NoButton, Qt::NoButton);
    QTRY_VERIFY_WITH_TIMEOUT(twoTabs.preview() && twoTabs.preview()->isVisible(), 1000);
    QTRY_COMPARE_WITH_TIMEOUT(twoTabs.preview()->previewText(), QStringLiteral("甲"), 1000);
    sendMouse(twoTabs.view(), QEvent::MouseMove, QPoint(10, 49),
              twoTabs.view()->position() + QPoint(10, 49), Qt::NoButton, Qt::NoButton);
    QTRY_COMPARE_WITH_TIMEOUT(twoTabs.preview()->previewText(), QStringLiteral("乙"), 1000);
    twoTabs.hide();

    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));
}

void TestQmlOverlays::dockRailClickDragSnapAndMenu()
{
    QmlDockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
    rail.setAnimationsEnabled(false);
    rail.setTabs({makeDockTab(QStringLiteral("note-1"))});
    rail.move(100, 100);
    rail.show();
    QTest::qWait(30);
    QVERIFY(rail.isVisible());

    QStringList expandedIds;
    QStringList storedIds;
    QStringList deletedIds;
    QList<DockEdge> movedEdges;
    QStringList movedScreens;
    connect(&rail, &QmlDockRail::expandRequested, this,
            [&expandedIds](const QString &id) { expandedIds.append(id); });
    connect(&rail, &QmlDockRail::storeRequested, this,
            [&storedIds](const QString &id) { storedIds.append(id); });
    connect(&rail, &QmlDockRail::deleteRequested, this,
            [&deletedIds](const QString &id) { deletedIds.append(id); });
    connect(&rail, &QmlDockRail::moveRequested, this,
            [&movedEdges, &movedScreens](DockEdge edge, const QString &screen) {
                movedEdges.append(edge);
                movedScreens.append(screen);
            });

    // A real click on the tab expands the note through the QML mouse path.
    const QPoint pressLocal(10, 18);
    const QPoint pressGlobal = rail.view()->position() + pressLocal;
    sendMouse(rail.view(), QEvent::MouseButtonPress, pressLocal, pressGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(rail.view(), QEvent::MouseButtonRelease, pressLocal, pressGlobal,
              Qt::LeftButton, Qt::NoButton);
    QCOMPARE(expandedIds, QStringList{QStringLiteral("note-1")});
    QVERIFY(movedEdges.isEmpty());

    // Dragging past the threshold moves the rail and snaps to the nearest edge.
    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    const QRect work = screen->availableGeometry();
    rail.move(100, 100);
    QCoreApplication::processEvents();
    const QPoint startGlobal = rail.view()->position() + pressLocal;
    const QPoint targetGlobal(work.right(), work.center().y());
    const QPoint localBeforeMove = targetGlobal - rail.view()->position();
    sendMouse(rail.view(), QEvent::MouseButtonPress, pressLocal, startGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(rail.view(), QEvent::MouseMove, localBeforeMove, targetGlobal,
              Qt::NoButton, Qt::LeftButton);
    QCOMPARE(rail.view()->position(), targetGlobal - pressLocal);
    const QPoint releaseLocal = targetGlobal - rail.view()->position();
    sendMouse(rail.view(), QEvent::MouseButtonRelease, releaseLocal, targetGlobal,
              Qt::LeftButton, Qt::NoButton);
    QCOMPARE(movedEdges.size(), 1);
    QCOMPARE(movedEdges.first(), DockEdge::Right);
    QCOMPARE(movedScreens.first(), screen->name());
    QCOMPARE(expandedIds.size(), 1);
    QVERIFY(!rail.isDragging());

    // A tiny drag under the threshold still activates the pressed tab.
    rail.move(100, 100);
    QCoreApplication::processEvents();
    const QPoint smallStart = rail.view()->position() + pressLocal;
    sendMouse(rail.view(), QEvent::MouseButtonPress, pressLocal, smallStart,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(rail.view(), QEvent::MouseMove, pressLocal + QPoint(2, 0),
              smallStart + QPoint(2, 0), Qt::NoButton, Qt::LeftButton);
    sendMouse(rail.view(), QEvent::MouseButtonRelease, pressLocal + QPoint(2, 0),
              smallStart + QPoint(2, 0), Qt::LeftButton, Qt::NoButton);
    QCOMPARE(movedEdges.size(), 1);
    QCOMPARE(expandedIds.size(), 2);

    // Right click opens the QML context menu; real QML menu clicks route actions.
    auto openContextMenu = [&]() {
        rail.move(100, 100);
        QCoreApplication::processEvents();
        const QPoint global = rail.view()->position() + pressLocal;
        sendMouse(rail.view(), QEvent::MouseButtonPress, pressLocal, global,
                  Qt::RightButton, Qt::RightButton);
        sendMouse(rail.view(), QEvent::MouseButtonRelease, pressLocal, global,
                  Qt::RightButton, Qt::NoButton);
        QTest::qWait(20);
        QCoreApplication::processEvents();
    };

    openContextMenu();
    QVERIFY(rail.isContextMenuOpen());
    QQuickView *menuView = rail.contextMenuView();
    QVERIFY(menuView);
    QVERIFY(menuView->isVisible());
    QVERIFY(rail.contextMenuGeometry().isValid());
    QVERIFY(work.contains(rail.contextMenuGeometry()));
    QVERIFY2(rail.loadErrors().isEmpty(),
             qPrintable(rail.loadErrors().join(QStringLiteral("\n"))));
    // Pressing inside the menu keeps it open; releasing on the item activates it.
    const QPoint storeLocal = itemCenter(menuView, QStringLiteral("dockMenuStore"));
    QVERIFY(storeLocal.x() >= 0 && storeLocal.y() >= 0);
    const QPoint storeGlobal = menuView->position() + storeLocal;
    sendMouse(menuView, QEvent::MouseButtonPress, storeLocal, storeGlobal,
              Qt::LeftButton, Qt::LeftButton);
    QVERIFY(rail.isContextMenuOpen());
    QVERIFY(menuView->isVisible());
    sendMouse(menuView, QEvent::MouseButtonRelease, storeLocal, storeGlobal,
              Qt::LeftButton, Qt::NoButton);
    QVERIFY(!rail.isContextMenuOpen());
    QVERIFY(!menuView->isVisible());
    QCOMPARE(storedIds, QStringList{QStringLiteral("note-1")});

    openContextMenu();
    QVERIFY(rail.isContextMenuOpen());
    menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    QVERIFY(clickItemGlobal(menuView, QStringLiteral("dockMenuDelete")));
    QVERIFY(!rail.isContextMenuOpen());
    QCOMPARE(deletedIds, QStringList{QStringLiteral("note-1")});

    openContextMenu();
    QVERIFY(rail.isContextMenuOpen());
    menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    QVERIFY(clickItemGlobal(menuView, QStringLiteral("dockMenuExpand")));
    QVERIFY(!rail.isContextMenuOpen());
    QCOMPARE(expandedIds.size(), 3);

    // Hiding the rail cancels any in-progress drag state.
    rail.pointerPressed(pressLocal.x(), pressLocal.y(), 1);
    QVERIFY(rail.isDragging());
    rail.hide();
    QVERIFY(!rail.isDragging());
    QVERIFY(!rail.isVisible());
}

void TestQmlOverlays::dockRailContextMenuDismissesOnOutsideEscAndDeactivate()
{
    QmlDockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
    rail.setAnimationsEnabled(false);
    rail.setTabs({makeDockTab(QStringLiteral("note-1"))});
    rail.move(100, 100);
    rail.show();
    QTest::qWait(30);
    QVERIFY(rail.isVisible());

    const QPoint local(10, 18);
    auto openMenu = [&]() -> bool {
        QCoreApplication::processEvents();
        const QPoint global = rail.view()->position() + local;
        sendMouse(rail.view(), QEvent::MouseButtonPress, local, global,
                  Qt::RightButton, Qt::RightButton);
        sendMouse(rail.view(), QEvent::MouseButtonRelease, local, global,
                  Qt::RightButton, Qt::NoButton);
        QTest::qWait(15);
        QCoreApplication::processEvents();
        return rail.isContextMenuOpen();
    };

    // A click on another window closes the menu without swallowing that press.
    QQuickView outsideTarget;
    outsideTarget.resize(80, 80);
    outsideTarget.setPosition(0, 0);
    outsideTarget.show();
    PressCounter outsidePressCounter;
    outsideTarget.installEventFilter(&outsidePressCounter);
    outsideTarget.requestActivate();
    QTest::qWait(30);
    QCoreApplication::processEvents();
    QCOMPARE(QGuiApplication::focusWindow(), &outsideTarget);

    // The activatable menu takes focus even when another window was active.
    QVERIFY(openMenu());
    QQuickView *menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    QVERIFY2(!(menuView->flags() & Qt::WindowDoesNotAcceptFocus),
             "context menu must be activatable");
    QVERIFY(rail.contextMenuActivationRequested());
    QVERIFY(rail.contextMenuGrabRequested());
    QVERIFY(QGuiApplication::focusWindow() == menuView || menuView->isActive());
    const QRect menuRect = rail.contextMenuGeometry();
    QVERIFY(menuRect.isValid());
    const QPoint outsideGlobal = menuRect.bottomRight() + QPoint(30, 30);
    QVERIFY(!menuRect.contains(outsideGlobal));
    sendMouse(&outsideTarget, QEvent::MouseButtonPress, QPoint(5, 5), outsideGlobal,
              Qt::LeftButton, Qt::LeftButton);
    QVERIFY(!rail.isContextMenuOpen());
    QVERIFY(!menuView->isVisible());
    QVERIFY(!rail.contextMenuActivationRequested());
    QVERIFY(!rail.contextMenuGrabRequested());
    QVERIFY(!rail.contextMenuGrabActive());
    QCOMPARE(outsidePressCounter.presses, 1);
    sendMouse(&outsideTarget, QEvent::MouseButtonRelease, QPoint(5, 5), outsideGlobal,
              Qt::LeftButton, Qt::NoButton);
    outsideTarget.hide();

    // Escape closes the menu and is consumed by the event filter.
    QVERIFY(openMenu());
    menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QVERIFY(QCoreApplication::sendEvent(rail.view(), &escape));
    QVERIFY(!rail.isContextMenuOpen());
    QVERIFY(!menuView->isVisible());

    // FocusOut on the menu window closes and releases activation/grab state.
    QVERIFY(openMenu());
    menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    QEvent focusOut(QEvent::FocusOut);
    QCoreApplication::sendEvent(menuView, &focusOut);
    QVERIFY(!rail.isContextMenuOpen());
    QVERIFY(!menuView->isVisible());
    QVERIFY(!rail.contextMenuActivationRequested());
    QVERIFY(!rail.contextMenuGrabRequested());

    // WindowDeactivate on the menu window closes it.
    QVERIFY(openMenu());
    menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    QEvent menuDeactivate(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(menuView, &menuDeactivate);
    QVERIFY(!rail.isContextMenuOpen());

    // Close and externally-triggered Hide events also clean up the menu.
    QVERIFY(openMenu());
    menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    QEvent closeEvent(QEvent::Close);
    QCoreApplication::sendEvent(menuView, &closeEvent);
    QVERIFY(!rail.isContextMenuOpen());

    QVERIFY(openMenu());
    menuView = rail.contextMenuView();
    QVERIFY(menuView && menuView->isVisible());
    menuView->hide();
    QCoreApplication::processEvents();
    QVERIFY(!rail.isContextMenuOpen());
    QVERIFY(!rail.contextMenuActivationRequested());
    QVERIFY(!rail.contextMenuGrabRequested());

    // Application deactivation closes the menu.
    QVERIFY(openMenu());
    QEvent appDeactivate(QEvent::ApplicationDeactivate);
    QCoreApplication::sendEvent(rail.view(), &appDeactivate);
    QVERIFY(!rail.isContextMenuOpen());

    // Losing active-window status to another window closes the menu.
    QVERIFY(openMenu());
    outsideTarget.setPosition(200, 200);
    outsideTarget.show();
    outsideTarget.requestActivate();
    QTest::qWait(30);
    QCoreApplication::processEvents();
    QVERIFY(!rail.isContextMenuOpen());
    outsideTarget.hide();

    // Reopening after dismissal still works and the filter stays clean.
    QVERIFY(openMenu());
    QCOMPARE(rail.loadErrors(), QStringList());
    QKeyEvent escape2(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QVERIFY(QCoreApplication::sendEvent(rail.view(), &escape2));
    QVERIFY(!rail.isContextMenuOpen());

    // A non-Escape key after closing is harmless and the menu stays closed.
    QKeyEvent otherKey(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier);
    QCoreApplication::sendEvent(rail.view(), &otherKey);
    QVERIFY(!rail.isContextMenuOpen());

    // Destroying a rail with an open menu removes the application filter.
    {
        auto *temporary = new QmlDockRail(DockEdge::Left, QStringLiteral("TEST-1"));
        temporary->setAnimationsEnabled(false);
        temporary->setTabs({makeDockTab(QStringLiteral("temp"))});
        temporary->move(100, 100);
        temporary->show();
        QTest::qWait(20);
        const QPoint global = temporary->view()->position() + local;
        sendMouse(temporary->view(), QEvent::MouseButtonPress, local, global,
                  Qt::RightButton, Qt::RightButton);
        sendMouse(temporary->view(), QEvent::MouseButtonRelease, local, global,
                  Qt::RightButton, Qt::NoButton);
        QVERIFY(temporary->isContextMenuOpen());
        delete temporary;
    }
    QMouseEvent strayPress(QEvent::MouseButtonPress, QPointF(1, 1), QPointF(300, 300),
                           Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(QCoreApplication::instance(), &strayPress);

    // The rail window itself keeps its non-activating overlay flags.
    QVERIFY(rail.view()->flags() & Qt::WindowDoesNotAcceptFocus);
    QVERIFY(!(rail.view()->flags() & Qt::WindowTransparentForInput));
}

void TestQmlOverlays::dockRailCollapseGuardsAndCleansTransientState()
{
    QmlDockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
    rail.setAnimationsEnabled(true);
    rail.setExpandDuration(40);
    rail.setPreviewHoverDelay(20);
    rail.setPreviewRevealDuration(20);
    rail.setPreviewHideDuration(20);
    rail.setTabs({makeDockTab(QStringLiteral("note-1"), QStringLiteral("标题"),
                              QStringLiteral("预览内容"))});
    rail.move(100, 100);
    rail.show();
    QTRY_COMPARE_WITH_TIMEOUT(rail.expandProgress(), 1.0, 1000);
    QTest::qWait(20);

    const QPoint local(10, 18);
    const QPoint global = rail.view()->position() + local;
    sendMouse(rail.view(), QEvent::MouseMove, local, global, Qt::NoButton, Qt::NoButton);
    QTRY_VERIFY_WITH_TIMEOUT(rail.preview() && rail.preview()->isVisible(), 1000);
    QCOMPARE(rail.hoverIndex(), 0);
    QTimer *previewTimer = rail.findChild<QTimer *>(QStringLiteral("dockRailPreviewTimer"));
    QVERIFY(previewTimer);

    // Start a drag, then collapse: all transient state is cleared immediately.
    rail.pointerPressed(local.x(), local.y(), 1);
    QVERIFY(rail.isDragging());
    rail.setExpandDuration(300);
    QSignalSpy collapseStarted(&rail, &QmlDockRail::collapseStarted);
    QSignalSpy collapsed(&rail, &QmlDockRail::collapsed);
    rail.hide();
    QCOMPARE(collapseStarted.count(), 1);
    QVERIFY(rail.isCollapsing());
    QVERIFY(rail.isVisible());
    QVERIFY(!rail.isDragging());
    QVERIFY(!rail.isContextMenuOpen());
    QCOMPARE(rail.hoverIndex(), -1);
    QVERIFY(!previewTimer->isActive());
    if (rail.preview())
        QVERIFY(!rail.preview()->isVisible());

    // Direct and QML pointer events are ignored while collapsing.
    rail.pointerMoved(local.x(), local.y(), 0);
    rail.pointerPressed(local.x(), local.y(), 1);
    rail.pointerPressed(local.x(), local.y(), 2);
    QCOMPARE(rail.hoverIndex(), -1);
    QVERIFY(!rail.isDragging());
    QVERIFY(!rail.isContextMenuOpen());

    sendMouse(rail.view(), QEvent::MouseMove, local, global, Qt::NoButton, Qt::NoButton);
    sendMouse(rail.view(), QEvent::MouseButtonPress, local, global,
              Qt::LeftButton, Qt::LeftButton);
    QVERIFY(!rail.isDragging());
    sendMouse(rail.view(), QEvent::MouseButtonRelease, local, global,
              Qt::LeftButton, Qt::NoButton);
    sendMouse(rail.view(), QEvent::MouseButtonPress, local, global,
              Qt::RightButton, Qt::RightButton);
    sendMouse(rail.view(), QEvent::MouseButtonRelease, local, global,
              Qt::RightButton, Qt::NoButton);
    QVERIFY(!rail.isContextMenuOpen());
    QCOMPARE(rail.hoverIndex(), -1);
    QVERIFY(!previewTimer->isActive());

    QTRY_COMPARE_WITH_TIMEOUT(collapsed.count(), 1, 2000);
    QVERIFY(!rail.isVisible());
    QVERIFY(!rail.isCollapsing());
    QCOMPARE(rail.expandProgress(), 0.0);
    QVERIFY(!rail.isDragging());
    QCOMPARE(rail.hoverIndex(), -1);
    QVERIFY(!rail.isContextMenuOpen());
    QVERIFY(!previewTimer->isActive());
    QTest::qWait(80);
    QCoreApplication::processEvents();
    if (rail.preview())
        QVERIFY(!rail.preview()->isVisible());

    // The rail recovers after collapsing and can hover normally again.
    rail.setExpandDuration(40);
    rail.show();
    QTRY_COMPARE_WITH_TIMEOUT(rail.expandProgress(), 1.0, 1000);
    rail.pointerMoved(local.x(), local.y(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(rail.preview() && rail.preview()->isVisible(), 1000);
    rail.hideImmediately();

    // A pending hover timer is stopped by hiding; no delayed preview appears.
    QmlDockRail hiddenRail(DockEdge::Left, QStringLiteral("TEST-2"));
    hiddenRail.setAnimationsEnabled(false);
    hiddenRail.setPreviewHoverDelay(60);
    hiddenRail.setTabs({makeDockTab(QStringLiteral("hidden"))});
    hiddenRail.move(100, 100);
    hiddenRail.show();
    QTest::qWait(20);
    hiddenRail.pointerMoved(local.x(), local.y(), 0);
    hiddenRail.hideImmediately();
    QTest::qWait(120);
    QCoreApplication::processEvents();
    QVERIFY(!hiddenRail.isVisible());
    QCOMPARE(hiddenRail.hoverIndex(), -1);
    if (hiddenRail.preview())
        QVERIFY(!hiddenRail.preview()->isVisible());
    hiddenRail.pointerMoved(local.x(), local.y(), 0);
    QCOMPARE(hiddenRail.hoverIndex(), -1);
}

void TestQmlOverlays::dockRailPreviewAndMenuGeometryEdges()
{
    const QRect rightScreen(1920, 40, 1280, 900);
    // Left-edge rail on a second monitor clamps a tab near the top edge.
    QCOMPARE(QmlDockRail::previewGeometry(QRect(1920, 200, 23, 100),
                                          QRect(1923, 40, 17, 28),
                                          DockEdge::Left, rightScreen),
             QRect(1951, 40, 208, 58));
    // Right-edge rail near the bottom clamps inside the second monitor.
    QCOMPARE(QmlDockRail::previewGeometry(QRect(3177, 800, 23, 100),
                                          QRect(3180, 910, 17, 28),
                                          DockEdge::Right, rightScreen),
             QRect(2961, 882, 208, 58));
    // Top-edge rail near the left edge of the second monitor clamps in x.
    QCOMPARE(QmlDockRail::previewGeometry(QRect(1920, 40, 100, 23),
                                          QRect(1924, 43, 28, 17),
                                          DockEdge::Top, rightScreen),
             QRect(1920, 71, 208, 58));
    // A preview on the left monitor stays inside its own available rect.
    const QRect leftScreen(0, 0, 1920, 1080);
    QCOMPARE(QmlDockRail::previewGeometry(QRect(1897, 500, 23, 100),
                                          QRect(1900, 504, 17, 28),
                                          DockEdge::Right, leftScreen),
             QRect(1681, 488, 208, 58));

    // Menu geometry clamps to any given work area, including secondary screens.
    const QRect available(100, 50, 1000, 800);
    QCOMPARE(QmlDockRail::contextMenuGeometry(QPoint(500, 300), available),
             QRect(500, 300, 132, 108));
    QCOMPARE(QmlDockRail::contextMenuGeometry(QPoint(0, 0), available),
             QRect(100, 50, 132, 108));
    QCOMPARE(QmlDockRail::contextMenuGeometry(QPoint(1200, 900), available),
             QRect(968, 742, 132, 108));
    QCOMPARE(QmlDockRail::contextMenuGeometry(QPoint(1920 + 1270, 40 + 890),
                                              rightScreen),
             QRect(3068, 832, 132, 108));

    // Opening a real menu near the bottom-right corner yields clamped geometry.
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect work = screen->availableGeometry();
        QmlDockRail rail(DockEdge::Left, screen->name());
        rail.setAnimationsEnabled(false);
        rail.setTabs({makeDockTab(QStringLiteral("corner"))});
        rail.move(work.right() - 23, work.bottom() - 80);
        rail.show();
        QTest::qWait(20);
        const QPoint local(10, 18);
        const QPoint global = rail.view()->position() + local;
        sendMouse(rail.view(), QEvent::MouseButtonPress, local, global,
                  Qt::RightButton, Qt::RightButton);
        sendMouse(rail.view(), QEvent::MouseButtonRelease, local, global,
                  Qt::RightButton, Qt::NoButton);
        QTest::qWait(15);
        QVERIFY(rail.isContextMenuOpen());
        QCOMPARE(rail.contextMenuGeometry(),
                 QmlDockRail::contextMenuGeometry(global, work));
        QVERIFY(work.contains(rail.contextMenuGeometry()));
        rail.hideImmediately();
    }
}

void TestQmlOverlays::dockRailExpandCollapseSignalsAndEdges()
{
    QmlDockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
    rail.setAnimationsEnabled(true);
    rail.setExpandDuration(40);
    rail.setTabs({makeDockTab(QStringLiteral("note-1"))});
    rail.move(100, 100);

    QSignalSpy expandStarted(&rail, &QmlDockRail::expandStarted);
    QSignalSpy expanded(&rail, &QmlDockRail::expanded);
    QSignalSpy collapseStarted(&rail, &QmlDockRail::collapseStarted);
    QSignalSpy collapsed(&rail, &QmlDockRail::collapsed);

    rail.show();
    QCOMPARE(expandStarted.count(), 1);
    QCOMPARE(expanded.count(), 0);
    QVERIFY(rail.isVisible());
    QTRY_COMPARE_WITH_TIMEOUT(expanded.count(), 1, 1000);
    QCOMPARE(rail.expandProgress(), 1.0);

    rail.hide();
    QCOMPARE(collapseStarted.count(), 1);
    QCOMPARE(collapsed.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(collapsed.count(), 1, 1000);
    QVERIFY(!rail.isVisible());
    QCOMPARE(rail.expandProgress(), 0.0);

    // Immediate hide completes without waiting for an animation.
    rail.show();
    QTRY_COMPARE_WITH_TIMEOUT(expanded.count(), 2, 1000);
    rail.hideImmediately();
    QVERIFY(!rail.isVisible());
    QCOMPARE(collapsed.count(), 2);

    // Each docked edge slides the capsule in from its own screen edge.
    for (DockEdge edge : {DockEdge::Left, DockEdge::Right, DockEdge::Top}) {
        QmlDockRail edgeRail(edge, QStringLiteral("TEST-1"));
        edgeRail.setAnimationsEnabled(true);
        edgeRail.setExpandDuration(200);
        edgeRail.setTabs({makeDockTab(QStringLiteral("n"), QStringLiteral("N"))});
        edgeRail.move(100, 100);
        edgeRail.show();
        QCoreApplication::processEvents();
        QQuickItem *root = qobject_cast<QQuickItem *>(edgeRail.view()->rootObject());
        QVERIFY(root);
        const qreal width = root->width();
        const qreal height = root->height();
        if (edge == DockEdge::Left)
            QVERIFY(root->property("hiddenOffsetX").toReal() < 0);
        else if (edge == DockEdge::Right)
            QVERIFY(root->property("hiddenOffsetX").toReal() > 0);
        else
            QVERIFY(root->property("hiddenOffsetY").toReal() < 0);
        QVERIFY(width > 0 && height > 0);
        edgeRail.hideImmediately();
        QVERIFY(!edgeRail.isVisible());
    }
}

void TestQmlOverlays::magicLampGeometryRenderAndFinish()
{
    LoadMessageCapture capture;

    const QRect start(100, 100, 240, 160);
    const QRect end(10, 200, 17, 28);
    const QRect bounds = QmlMagicLampOverlay::animationBounds(start, end);
    QVERIFY(bounds.contains(start));
    QVERIFY(bounds.contains(end));
    const QRect area(100, 100, 400, 300);
    const QRect leftBounds = QmlMagicLampOverlay::animationBounds(
        area, QRect(10, 300, 17, 28), DockEdge::Left);
    QVERIFY(leftBounds.left() < area.left());
    const QRect topBounds = QmlMagicLampOverlay::animationBounds(
        area, QRect(500, 20, 17, 28), DockEdge::Top);
    QVERIFY(topBounds.top() < area.top());

    QImage snapshot(120, 80, QImage::Format_ARGB32_Premultiplied);
    snapshot.fill(QColor(QStringLiteral("#FFF3C4")));
    auto *animation = new QmlMagicLampOverlay(snapshot, QRect(100, 100, 120, 80),
                                              QRect(20, 200, 17, 28), DockEdge::Left);
    QCOMPARE(animation->startRect(), QRect(100, 100, 120, 80));
    QCOMPARE(animation->endRect(), QRect(20, 200, 17, 28));
    QCOMPARE(animation->edge(), DockEdge::Left);
    const QRect animationBounds = QmlMagicLampOverlay::animationBounds(
        QRect(100, 100, 120, 80), QRect(20, 200, 17, 28), DockEdge::Left);
    QCOMPARE(animation->view()->geometry(), animationBounds);
    QVERIFY2(animation->loadErrors().isEmpty(),
             qPrintable(animation->loadErrors().join(QStringLiteral("\n"))));
    QCOMPARE(animation->view()->rootObject()->objectName(), QStringLiteral("magicLampOverlay"));
    QVERIFY(findItem(animation->view(), QStringLiteral("magicLampCanvas")));
    QVERIFY(findItem(animation->view(), QStringLiteral("magicLampSnapshot")));
    QVERIFY(animation->view()->flags() & Qt::WindowTransparentForInput);
    QVERIFY(animation->view()->flags() & Qt::WindowDoesNotAcceptFocus);
    QVERIFY(animation->view()->color().alpha() == 0);

    QPointer<QmlMagicLampOverlay> guard(animation);
    QSignalSpy finished(animation, &QmlMagicLampOverlay::finished);
    bool hiddenOnFinished = false;
    connect(animation, &QmlMagicLampOverlay::finished, this, [&hiddenOnFinished, &guard] {
        hiddenOnFinished = guard && !guard->isVisible();
    });
    animation->setDuration(80);
    animation->start();
    QVERIFY(guard);
    QVERIFY(guard->isVisible());
    QVERIFY(guard->overlay().platformStatePrepared());
    QCOMPARE(guard->overlay().scheduleRefreshCount(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(guard && guard->progress() > 0.0, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(guard.isNull(), 2000);
    QCOMPARE(finished.count(), 1);
    QVERIFY(hiddenOnFinished);

    // Manual progress keeps the overlay visible and renders the snapshot mesh.
    QmlMagicLampOverlay rendered(snapshot, QRect(100, 100, 120, 80),
                                 QRect(20, 200, 17, 28), DockEdge::Left);
    rendered.setAutoDelete(false);
    rendered.setDuration(60000);
    rendered.start();
    rendered.stop();
    rendered.setProgress(0.35);
    QTest::qWait(120);
    QCoreApplication::processEvents();
    QVERIFY(rendered.isVisible());
    const QImage frame = rendered.view()->grabWindow()
                             .convertToFormat(QImage::Format_ARGB32);
    QVERIFY(!frame.isNull());
    int visiblePixels = 0;
    for (int y = 0; y < frame.height(); y += 2) {
        for (int x = 0; x < frame.width(); x += 2) {
            if (qAlpha(frame.pixel(x, y)) > 0)
                ++visiblePixels;
        }
    }
    QVERIFY2(visiblePixels > 50,
             qPrintable(QStringLiteral("MagicLamp frame looks empty: %1").arg(visiblePixels)));
    rendered.view()->hide();
    QVERIFY(rendered.overlay().platformStatePrepared());
    QCOMPARE(rendered.overlay().scheduleRefreshCount(), 1);

    // Adjacent mesh triangles must not double-blend translucent snapshots.
    QImage translucent(80, 80, QImage::Format_ARGB32_Premultiplied);
    translucent.fill(QColor(255, 0, 0, 100));
    QmlMagicLampOverlay semi(translucent, QRect(100, 100, 80, 80),
                             QRect(10, 200, 17, 28), DockEdge::Left);
    semi.setAutoDelete(false);
    semi.setDuration(60000);
    semi.start();
    semi.stop();
    semi.setProgress(0.0);
    QTest::qWait(120);
    QCoreApplication::processEvents();
    const QImage semiFrame = semi.view()->grabWindow()
                                 .convertToFormat(QImage::Format_ARGB32);
    int maxRed = 0;
    int translucentPixels = 0;
    for (int y = 0; y < semiFrame.height(); ++y) {
        for (int x = 0; x < semiFrame.width(); ++x) {
            const QRgb pixel = semiFrame.pixel(x, y);
            maxRed = std::max(maxRed, qRed(pixel));
            if (qRed(pixel) > 0)
                ++translucentPixels;
        }
    }
    QVERIFY2(translucentPixels > 1000,
             qPrintable(QStringLiteral("translucent pixels=%1").arg(translucentPixels)));
    QVERIFY2(maxRed <= 105,
             qPrintable(QStringLiteral("shared triangle edge doubled alpha to %1").arg(maxRed)));
    semi.view()->hide();

    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));
}

void TestQmlOverlays::magicLampFormulaParityAndReentrancy()
{
    LoadMessageCapture capture;
    QImage snapshot(64, 64, QImage::Format_ARGB32_Premultiplied);
    snapshot.fill(QColor(QStringLiteral("#FFF3C4")));
    const QRect start(100, 100, 240, 160);

    struct FormulaCase {
        DockEdge edge;
        QRect end;
    };
    const FormulaCase cases[] = {
        {DockEdge::Left, QRect(10, 160, 17, 28)},
        {DockEdge::Right, QRect(700, 160, 17, 28)},
        {DockEdge::Top, QRect(180, 10, 28, 17)},
        {DockEdge::None, QRect(200, 520, 28, 17)},
        {DockEdge::None, QRect(10, 160, 17, 28)},
    };
    const QList<QPointF> points = {
        QPointF(0, 0),
        QPointF(73, 91),
        QPointF(start.width(), start.height()),
        QPointF(start.width() / 2.0, start.height() / 3.0),
    };
    const qreal progresses[] = {0.0, 0.25, 0.5, 0.75, 1.0};

    for (const FormulaCase &item : cases) {
        QmlMagicLampOverlay overlay(snapshot, start, item.end, item.edge);
        overlay.setAutoDelete(false);
        QVERIFY2(overlay.loadErrors().isEmpty(),
                 qPrintable(overlay.loadErrors().join(QStringLiteral("\n"))));
        QObject *root = overlay.view()->rootObject();
        QVERIFY(root);
        for (qreal progress : progresses) {
            for (const QPointF &point : points) {
                QVariant result;
                const bool invoked = QMetaObject::invokeMethod(
                    root, "globalMeshPoint", Qt::DirectConnection,
                    Q_RETURN_ARG(QVariant, result),
                    Q_ARG(QVariant, point.x()),
                    Q_ARG(QVariant, point.y()),
                    Q_ARG(QVariant, progress));
                QVERIFY(invoked);
                QVariantList values = result.toList();
                if (values.size() != 2 && result.canConvert<QJSValue>())
                    values = result.value<QJSValue>().toVariant().toList();
                QVERIFY2(values.size() == 2,
                         qPrintable(QStringLiteral("unexpected QML result type %1")
                                        .arg(QString::fromLatin1(result.typeName()))));
                const QPointF actual(values.at(0).toDouble(), values.at(1).toDouble());
                const QPointF expected = QmlMagicLampOverlay::deformedGlobalPoint(
                    start, item.end, item.edge, point.x(), point.y(), progress);
                QVERIFY2(qAbs(actual.x() - expected.x()) <= 1e-3
                             && qAbs(actual.y() - expected.y()) <= 1e-3,
                         qPrintable(QStringLiteral("edge=%1 p=%2 local=(%3,%4) qml=(%5,%6) cpp=(%7,%8)")
                                        .arg(overlay.edgeInt())
                                        .arg(progress)
                                        .arg(point.x()).arg(point.y())
                                        .arg(actual.x()).arg(actual.y())
                                        .arg(expected.x()).arg(expected.y())));
            }
        }
    }

    // Recursive setProgress from progressChanged is safe and keeps the latest value.
    QmlMagicLampOverlay progressOverlay(snapshot, start, QRect(10, 160, 17, 28),
                                        DockEdge::Left);
    progressOverlay.setAutoDelete(false);
    bool nestedProgress = false;
    connect(&progressOverlay, &QmlMagicLampOverlay::progressChanged, &progressOverlay,
            [&] {
                if (!nestedProgress) {
                    nestedProgress = true;
                    progressOverlay.setProgress(0.75);
                }
            });
    progressOverlay.setProgress(0.25);
    QVERIFY(nestedProgress);
    QCOMPARE(progressOverlay.progress(), 0.75);

    // Calling start() from finished() restarts without the old finish deleting
    // the restarted animation; the second finish then auto-deletes normally.
    auto *reentrant = new QmlMagicLampOverlay(snapshot, start, QRect(10, 160, 17, 28),
                                              DockEdge::Left);
    QPointer<QmlMagicLampOverlay> guard(reentrant);
    int finishedCount = 0;
    bool restarted = false;
    connect(reentrant, &QmlMagicLampOverlay::finished, reentrant, [&] {
        ++finishedCount;
        if (!restarted) {
            restarted = true;
            reentrant->setDuration(20);
            reentrant->start();
        }
    });
    reentrant->setDuration(20);
    reentrant->start();
    QTRY_VERIFY_WITH_TIMEOUT(finishedCount >= 1, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(finishedCount >= 2, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(guard.isNull(), 1000);
    QCOMPARE(finishedCount, 2);

    // Calling start() while already running replaces the old animation cleanly.
    QmlMagicLampOverlay chained(snapshot, start, QRect(10, 160, 17, 28), DockEdge::Left);
    chained.setAutoDelete(false);
    chained.setDuration(1000);
    QSignalSpy chainedFinished(&chained, &QmlMagicLampOverlay::finished);
    chained.start();
    QTest::qWait(10);
    chained.setDuration(20);
    chained.start();
    QTRY_COMPARE_WITH_TIMEOUT(chainedFinished.count(), 1, 1000);
    QVERIFY(!chained.isVisible());
    QTest::qWait(40);
    QCoreApplication::processEvents();
    QCOMPARE(chainedFinished.count(), 1);

    QVERIFY2(capture.warnings().isEmpty(),
             qPrintable(capture.warnings().join(QStringLiteral("\n"))));
}

void TestQmlOverlays::overlayHostFlagsAndPlatformState()
{
    QmlDockPreview preview;
    QQuickView *previewView = preview.view();
    QVERIFY(previewView);
    Qt::WindowFlags previewFlags = previewView->flags();
    QVERIFY(previewFlags & Qt::Tool);
    QVERIFY(previewFlags & Qt::FramelessWindowHint);
    QVERIFY(previewFlags & Qt::WindowStaysOnTopHint);
    QVERIFY(previewFlags & Qt::NoDropShadowWindowHint);
    QVERIFY(previewFlags & Qt::WindowDoesNotAcceptFocus);
    QVERIFY(previewFlags & Qt::WindowTransparentForInput);
    QCOMPARE(previewView->color().alpha(), 0);
    QVERIFY(!preview.overlay().platformStatePrepared());
    QCOMPARE(preview.overlay().scheduleRefreshCount(), 0);

    preview.show();
    QVERIFY(preview.isVisible());
    QVERIFY(preview.overlay().platformStatePrepared());
    QCOMPARE(preview.overlay().scheduleRefreshCount(), 1);
    preview.hide();
    QVERIFY(!preview.isVisible());
    preview.show();
    QCOMPARE(preview.overlay().scheduleRefreshCount(), 2);
    preview.hide();

    // The interactive rail accepts pointer input but still never takes focus.
    QmlDockRail rail(DockEdge::Left, QStringLiteral("TEST-1"));
    rail.setAnimationsEnabled(false);
    QTest::qWait(10);
    Qt::WindowFlags railFlags = rail.view()->flags();
    QVERIFY(railFlags & Qt::FramelessWindowHint);
    QVERIFY(railFlags & Qt::WindowStaysOnTopHint);
    QVERIFY(railFlags & Qt::WindowDoesNotAcceptFocus);
    QVERIFY(!(railFlags & Qt::WindowTransparentForInput));
    QCOMPARE(rail.view()->color().alpha(), 0);
    rail.show();
    QVERIFY(rail.overlay().platformStatePrepared());
    QCOMPARE(rail.view()->flags(), QmlOverlayHost::overlayFlags(false, false));
    rail.hideImmediately();

    // Focus-accepting overlays drop the no-focus flag but keep click-through.
    const Qt::WindowFlags focusable = QmlOverlayHost::overlayFlags(true, true);
    QVERIFY(focusable & Qt::WindowTransparentForInput);
    QVERIFY(!(focusable & Qt::WindowDoesNotAcceptFocus));

    // Capability helpers mirror the Platform::Window QWindow backend.
    QCOMPARE(QmlOverlayHost::supportsNonActivatingOverlay(),
             Platform::Window::supports(Platform::Window::Capability::NonActivatingOverlay));
    QCOMPARE(QmlOverlayHost::supportsKeepOnAllDesktops(),
             Platform::Window::supports(Platform::Window::Capability::KeepOnAllDesktops));
    QCOMPARE(QmlOverlayHost::supportsSkipTaskbar(),
             Platform::Window::supports(Platform::Window::Capability::SkipTaskbar));
    QCOMPARE(QmlOverlayHost::supportsAlwaysOnTop(),
             Platform::Window::supports(Platform::Window::Capability::AlwaysOnTop));
}

QTEST_MAIN(TestQmlOverlays)
#include "tst_qml_overlays.moc"
