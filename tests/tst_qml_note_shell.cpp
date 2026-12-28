#include "NoteEditorItem.h"
#include "NoteIconImageProvider.h"
#include "NoteWindowViewModel.h"
#include "QmlAiResultPopup.h"
#include "QmlNoteWindowShell.h"
#include "QmlReminderPopup.h"
#include "controller/AiController.h"
#include "model/Note.h"
#include "model/NoteStore.h"
#include "theme/Theme.h"

#include <QClipboard>
#include <QColor>
#include <QDateTime>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QList>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextListFormat>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QWindow>

#include <cmath>

namespace {

void settle(int ms = 15)
{
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents();
    if (ms > 0)
        QTest::qWait(ms);
    QCoreApplication::processEvents();
}

void collectVisualItems(QQuickItem *item, const QString &name, QList<QObject *> &out)
{
    if (!item)
        return;
    if (item->objectName() == name)
        out.append(item);
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        collectVisualItems(child, name, out);
}

QList<QObject *> findAllByObjectName(QmlNoteWindowShell &shell, const QString &name)
{
    QList<QObject *> found;
    if (!shell.view() || !shell.view()->rootObject())
        return found;
    collectVisualItems(qobject_cast<QQuickItem *>(shell.view()->rootObject()), name, found);
    return found;
}

QObject *findByObjectName(QmlNoteWindowShell &shell, const QString &name)
{
    const QList<QObject *> found = findAllByObjectName(shell, name);
    return found.isEmpty() ? nullptr : found.first();
}

QObject *findByObjectName(QObject *root, const QString &name)
{
    QList<QObject *> found;
    collectVisualItems(qobject_cast<QQuickItem *>(root), name, found);
    return found.isEmpty() ? nullptr : found.first();
}

QList<QObject *> findAllByObjectName(QObject *root, const QString &name)
{
    QList<QObject *> found;
    collectVisualItems(qobject_cast<QQuickItem *>(root), name, found);
    return found;
}

QPoint itemCenter(QObject *object)
{
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item)
        return QPoint();
    return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0)).toPoint();
}

void hoverItem(QmlNoteWindowShell &shell, QObject *object)
{
    if (!object || !shell.view())
        return;
    QTest::mouseMove(shell.view(), itemCenter(object));
    settle(5);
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

void unhover(QmlNoteWindowShell &shell)
{
    if (!shell.view())
        return;
    QTest::mouseMove(shell.view(),
                     QPoint(shell.view()->width() / 2, shell.view()->height() / 2));
    settle(5);
}

bool clickItem(QmlNoteWindowShell &shell, QObject *object)
{
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item || !item->isVisible() || !shell.view() || !shell.view()->isVisible())
        return false;
    const QPointF center = item->mapToScene(QPointF(item->width() / 2.0,
                                                     item->height() / 2.0));
    if (center.x() < 0 || center.y() < 0
        || center.x() >= shell.view()->width() || center.y() >= shell.view()->height()) {
        return false;
    }
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier, center.toPoint());
    settle();
    return true;
}

bool clickQuickItem(QQuickView *view, QObject *object)
{
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item || !item->isVisible() || !view || !view->isVisible())
        return false;
    const QPointF center = item->mapToScene(QPointF(item->width() / 2.0,
                                                     item->height() / 2.0));
    if (center.x() < 0 || center.y() < 0
        || center.x() >= view->width() || center.y() >= view->height()) {
        return false;
    }
    QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, center.toPoint());
    settle();
    return true;
}

void sendMouse(QQuickView *view, QEvent::Type type, const QPoint &local,
               const QPoint &global, Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, QPointF(local), QPointF(global), button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(view, &event);
    QCoreApplication::processEvents();
}

void scrollMoreToBottom(QmlNoteWindowShell &shell)
{
    auto *scroll = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteMoreScroll")));
    if (!scroll)
        return;
    const qreal maxY = std::max(0.0, scroll->property("contentHeight").toReal()
                                         - scroll->height());
    scroll->setProperty("contentY", maxY);
    settle(10);
}

bool itemVisible(QmlNoteWindowShell &shell, const QString &name)
{
    QObject *object = findByObjectName(shell, name);
    auto *item = qobject_cast<QQuickItem *>(object);
    return item && item->isVisible();
}

Note makeNote(const QString &id = QStringLiteral("note-1"))
{
    Note note;
    note.id = id;
    note.color = NoteColor::Yellow;
    note.pinned = true;
    note.opacity = 1.0;
    note.fontPointSize = 11;
    note.plainText = QStringLiteral("第一行便签\n第二行内容");
    note.contentHtml = QStringLiteral("<p>第一行便签</p><p>第二行内容</p>");
    note.inLibrary = false;
    note.location = QStringLiteral("工作");
    return note;
}

void verifyClean(QmlNoteWindowShell &shell)
{
    QVERIFY2(shell.loadErrors().isEmpty(),
             qPrintable(shell.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY2(shell.warnings().isEmpty(),
             qPrintable(shell.warnings().join(QStringLiteral("\n"))));
}

bool colorNear(const QColor &left, const QColor &right, int tolerance = 2)
{
    return std::abs(left.red() - right.red()) <= tolerance
        && std::abs(left.green() - right.green()) <= tolerance
        && std::abs(left.blue() - right.blue()) <= tolerance
        && std::abs(left.alpha() - right.alpha()) <= tolerance;
}

void showShell(QmlNoteWindowShell &shell, int waitMs = 40)
{
    shell.show();
    shell.view()->requestActivate();
    QTest::qWait(waitMs);
    settle();
}

class ConsumingEditor : public NoteEditorItem
{
public:
    using NoteEditorItem::NoteEditorItem;

    bool consumedEscape = false;
    int escapeCount = 0;

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event && event->key() == Qt::Key_Escape) {
            ++escapeCount;
            consumedEscape = true;
            event->accept();
            return;
        }
        NoteEditorItem::keyPressEvent(event);
    }
};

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

QTextCursor findImageCursor(NoteEditorItem *editor)
{
    if (!editor || !editor->document())
        return QTextCursor();
    QTextDocument *document = editor->document();
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        for (int position = block.position();
             position < block.position() + block.length() - 1; ++position) {
            QTextCursor probe(document);
            probe.setPosition(position);
            if (!probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
                continue;
            if (probe.charFormat().isImageFormat()) {
                QTextCursor cursor(document);
                cursor.setPosition(position);
                return cursor;
            }
        }
    }
    return QTextCursor();
}

QTextImageFormat imageFormatFor(NoteEditorItem *editor, const QTextCursor &cursor)
{
    QTextCursor probe = cursor;
    if (probe.isNull() || !probe.movePosition(QTextCursor::Right,
                                              QTextCursor::KeepAnchor)) {
        return QTextImageFormat();
    }
    const QTextCharFormat format = probe.charFormat();
    return format.isImageFormat() ? format.toImageFormat() : QTextImageFormat();
}

} // namespace

class TestQmlNoteShell : public QObject
{
    Q_OBJECT

private slots:
    void loadsCleanlyAndWindowConfiguration();
    void iconsUseBundledSvgResources();
    void colorPresetsCustomColorAndOpacity();
    void appearancePanelAndFontSize();
    void customColorDraftAndFontFamilySync();
    void topBarButtonsPinnedReminderAndRequests();
    void editorToolBarActionsAndNarrowCollapse();
    void editingChromeAndViewModeSemantics();
    void dragFallbackMovesWindowAndEmitsSignal();
    void dragSnapsToScreenEdges();
    void resizeFallbackAndMinimumClamp();
    void geometryRestoreSaveAndEnsureOnScreen();
    void hideStoreCollapseCloseAndEscape();
    void hideFlushesPendingGeometrySave();
    void pinnedHostStateAndNoRebuild();
    void editorSlotAndPlaceholder();
    void copyMarkdownWritesClipboard();
    void reminderVisibilitySignalOnSetNote();
    void morePanelFitsMinimumHeightAndScrolls();
    void toolTipsShowOnHoverAndHide();
    void panelsCloseOnOutsideClickAndAppearanceSignalOnce();
    void layoutVersionPreservedForLegacyNote();
    void placeholderReadOnlyAndEditingFocus();
    void reminderPopupSetsClearsDismisses();
    void installEditorContractAndWiring();
    void escapeForwardedToInjectedEditorFirst();
    void popupFocusKeepsNoteActive();
    void deactivateHideAndCloseCleanupPopups();
    void reminderPopupWindowCloseRestoresFocus();
    void editorOwnershipReplacementUninstallAndExternalDelete();
    void escapeClosesPanelsBeforeEditor();
    void injectedEditorScrollBarTracksContentAndScroll();
    void popupActionsKeepEditingWithoutManualActivate();
    void hiddenPopupFocusTransitionKeepsEditing();
    void focusNullDeactivatesEditingAndPopups();
    void pendingFocusRestoreTimeoutDeactivates();
    void slashMenuUiManualTypingAndMouse();
    void slashMenuTypingModeAndReadOnlyNoSwallow();
    void findBarKeyboardNavigationAndReadOnly();
    void linkPopupToolbarKeyboardValidationAndCancel();
    void linkAndManualSlashOutsideClickClose();
    void escapePriorityPanelsBeforeOverlays();
    void contextMenuTextImageActionsAndOutsideClose();
    void savingSyncsHtmlForColorFontAndDebounce();
    void escapeCancelsAiPopupBeforeLeavingEditing();
    void inlineCodeToolbarCheckedTracksEditorFormat();
    void editorScrollBarDragAndTrackClick();
    void imageDialogExternalFocusGuardAndPersistence();
};

void TestQmlNoteShell::loadsCleanlyAndWindowConfiguration()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    verifyClean(shell);
    QVERIFY(shell.view());
    QVERIFY(shell.view()->rootObject());
    QCOMPARE(shell.view()->rootObject()->objectName(), QStringLiteral("noteWindowRoot"));
    QCOMPARE(shell.view()->color(), QColor(Qt::transparent));
    QVERIFY(shell.view()->flags().testFlag(Qt::FramelessWindowHint));
    QVERIFY(shell.view()->flags().testFlag(Qt::Window));
    QVERIFY(shell.view()->flags().testFlag(Qt::WindowStaysOnTopHint));
    QCOMPARE(shell.view()->title(), QStringLiteral("DNote"));
    QCOMPARE(shell.view()->width(), Theme::NoteDefaultWidth);
    QCOMPARE(shell.view()->height(), Theme::NoteDefaultHeight);
    QCOMPARE(shell.view()->width(), 520);
    QCOMPARE(shell.view()->height(), 620);
    const QSize expectedMinimum(Theme::NoteMinWidth + Theme::ShadowMargin * 2,
                                Theme::NoteMinHeight + Theme::ShadowMargin * 2);
    QCOMPARE(shell.view()->minimumSize(), expectedMinimum);
    QCOMPARE(shell.view()->minimumSize(), QSize(468, 408));
    QCOMPARE(shell.view()->objectName(), QStringLiteral("noteWindow"));

    NoteWindowViewModel *model = shell.model();
    QVERIFY(model);
    QCOMPARE(model->defaultWindowWidth(), Theme::NoteDefaultWidth);
    QCOMPARE(model->defaultWindowHeight(), Theme::NoteDefaultHeight);
    QCOMPARE(model->minWindowWidth(), expectedMinimum.width());
    QCOMPARE(model->minWindowHeight(), expectedMinimum.height());
    QCOMPARE(model->cornerRadius(), Theme::CornerRadius);
    QCOMPARE(model->cornerRadius(), 16);
    QCOMPARE(model->shadowMargin(), Theme::ShadowMargin);
    QCOMPARE(model->shadowMargin(), 14);
    QCOMPARE(model->topBarHeight(), Theme::TopBarHeight);
    QCOMPARE(model->topBarHeight(), 60);
    QCOMPARE(model->toolBarHeight(), Theme::ToolBarHeight);
    QCOMPARE(model->toolBarHeight(), 50);
    QCOMPARE(model->resizeGrabMargin(), Theme::ShadowMargin + 6);

    QObject *card = findByObjectName(shell, QStringLiteral("noteCard"));
    QObject *cardBackground = findByObjectName(shell, QStringLiteral("noteCardBackground"));
    QVERIFY(card && cardBackground);
    QCOMPARE(card->property("radius").toReal(), 16.0);
    QCOMPARE(cardBackground->property("radius").toReal(), 16.0);
    QCOMPARE(card->property("paperColor").value<QColor>(), QColor(QStringLiteral("#FFF3C4")));
    QVERIFY(colorNear(cardBackground->property("color").value<QColor>(),
                      QColor(QStringLiteral("#FFF3C4")), 1));

    QObject *topBar = findByObjectName(shell, QStringLiteral("noteTopBar"));
    QObject *toolBar = findByObjectName(shell, QStringLiteral("noteToolBar"));
    QVERIFY(topBar && toolBar);
    QCOMPARE(qobject_cast<QQuickItem *>(topBar)->height(), 60.0);
    QCOMPARE(qobject_cast<QQuickItem *>(toolBar)->height(), 50.0);
    QVERIFY(findByObjectName(shell, QStringLiteral("noteDragGrip")));
    QCOMPARE(findAllByObjectName(shell, QStringLiteral("noteColorDot")).size(), 4);

    const QStringList expectedButtons = {
        QStringLiteral("noteAppearanceButton"),
        QStringLiteral("noteCopyMarkdownButton"),
        QStringLiteral("noteNewButton"),
        QStringLiteral("notePinButton"),
        QStringLiteral("noteReminderButton"),
        QStringLiteral("noteStoreButton"),
        QStringLiteral("noteCollapseButton"),
        QStringLiteral("noteToolInsertButton"),
        QStringLiteral("noteToolBoldButton"),
        QStringLiteral("noteToolItalicButton"),
        QStringLiteral("noteToolBulletListButton"),
        QStringLiteral("noteToolTodoButton"),
        QStringLiteral("noteToolUndoButton"),
        QStringLiteral("noteToolRedoButton"),
        QStringLiteral("noteToolLinkButton"),
        QStringLiteral("noteToolImageButton"),
        QStringLiteral("noteToolUnderlineButton"),
        QStringLiteral("noteToolStrikeButton"),
        QStringLiteral("noteToolInlineCodeButton"),
        QStringLiteral("noteToolCodeBlockButton"),
        QStringLiteral("noteToolHorizontalRuleButton"),
        QStringLiteral("noteToolClearFormatButton"),
        QStringLiteral("noteToolMoreButton"),
        QStringLiteral("noteToolSaveState"),
        QStringLiteral("noteMorePanel"),
        QStringLiteral("noteAppearancePanel"),
        QStringLiteral("noteReminderLabel"),
        QStringLiteral("noteEditorScrollBar"),
        QStringLiteral("noteOpacitySlider"),
        QStringLiteral("noteOpacityValue"),
        QStringLiteral("noteCustomColorEdit"),
        QStringLiteral("noteCustomColorApplyButton"),
        QStringLiteral("noteResetColorButton"),
        QStringLiteral("noteFontFamilyEdit"),
        QStringLiteral("noteFontFamilyApplyButton"),
        QStringLiteral("noteFontResetFamilyButton"),
        QStringLiteral("noteEditToggleButton"),
        QStringLiteral("noteAppearanceCloseButton"),
        QStringLiteral("noteEditToggleButton"),
        QStringLiteral("noteMoreDismissArea"),
        QStringLiteral("noteAppearanceDismissArea")
    };
    for (const QString &name : expectedButtons) {
        QVERIFY2(findByObjectName(shell, name),
                 qPrintable(QStringLiteral("missing objectName: %1").arg(name)));
    }
    const QList<QObject *> fontButtons =
        findAllByObjectName(shell, QStringLiteral("noteFontSizeButton"));
    QCOMPARE(fontButtons.size(), model->fontSizePresets().size());
    QCOMPARE(fontButtons.size(), 7);

    // Visual dimensions match the legacy Theme layout: top-bar buttons 34px
    // with 22px icons, toolbar buttons 28px with 20px icons and 50/18/50/6
    // editor margins.
    QObject *pinButton = findByObjectName(shell, QStringLiteral("notePinButton"));
    QObject *boldButton = findByObjectName(shell, QStringLiteral("noteToolBoldButton"));
    QVERIFY(pinButton && boldButton);
    QCOMPARE(qobject_cast<QQuickItem *>(pinButton)->width(), 34.0);
    QCOMPARE(qobject_cast<QQuickItem *>(pinButton)->height(), 34.0);
    QCOMPARE(pinButton->property("iconSize").toInt(), 22);
    QCOMPARE(qobject_cast<QQuickItem *>(boldButton)->width(), 28.0);
    QCOMPARE(toolBar->property("iconSize").toInt(), 20);
    auto *slotItem = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("editorSlot")));
    QVERIFY(slotItem);
    QCOMPARE(slotItem->x(), 50.0);
    QCOMPARE(slotItem->y(), 18.0);

    QCOMPARE(findByObjectName(shell, QStringLiteral("notePinButton"))->property("toolTip").toString(),
             QStringLiteral("取消置顶"));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteReminderButton"))->property("toolTip").toString(),
             QStringLiteral("设置提醒"));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteToolSaveState"))->property("text").toString(),
             QStringLiteral("已保存"));

    // The transparent window renders a non-empty card with transparent corners.
    showShell(shell, 120);
    QImage frame = shell.view()->grabWindow();
    QVERIFY(!frame.isNull());
    QVERIFY(frame.width() > 0 && frame.height() > 0);
    int visiblePixels = 0;
    for (int y = 4; y < frame.height(); y += 6) {
        for (int x = 4; x < frame.width(); x += 6) {
            if (qAlpha(frame.pixel(x, y)) > 0)
                ++visiblePixels;
        }
    }
    QVERIFY(visiblePixels > 500);
    verifyClean(shell);
}

void TestQmlNoteShell::iconsUseBundledSvgResources()
{
    NoteIconImageProvider provider;
    QSize renderedSize;
    const QImage redPin = provider.requestImage(QStringLiteral("ff0000/pin"),
                                                &renderedSize, QSize(48, 48));
    QVERIFY(!redPin.isNull());
    QCOMPARE(renderedSize, QSize(48, 48));
    QVERIFY(redPin.hasAlphaChannel());
    int tintedPixels = 0;
    for (int y = 0; y < redPin.height(); ++y) {
        for (int x = 0; x < redPin.width(); ++x) {
            const QColor pixel = redPin.pixelColor(x, y);
            if (pixel.alpha() > 100 && pixel.red() > 180 && pixel.green() < 90
                && pixel.blue() < 90) {
                ++tintedPixels;
            }
        }
    }
    QVERIFY(tintedPixels > 20);
    QVERIFY(provider.requestImage(QStringLiteral("bad/pin"), nullptr, QSize(24, 24)).isNull());
    QVERIFY(provider.requestImage(QStringLiteral("2b2b2b/missing"), nullptr,
                                  QSize(24, 24)).isNull());

    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    showShell(shell);
    QObject *pinButton = findByObjectName(shell, QStringLiteral("notePinButton"));
    QVERIFY(pinButton);
    int iconImages = 0;
    const QList<QObject *> children = pinButton->findChildren<QObject *>();
    for (QObject *child : children) {
        const QString source = child->property("source").toString();
        if (source.startsWith(QStringLiteral("image://noteicon/"))) {
            QVERIFY(source.endsWith(QStringLiteral("/pin"))
                    || source.endsWith(QStringLiteral("/pin-off")));
            QTRY_VERIFY_WITH_TIMEOUT(child->property("status").toInt() == 1, 1000);
            QVERIFY(child->property("implicitWidth").toReal() > 0);
            ++iconImages;
        }
    }
    QVERIFY(iconImages >= 1);
    verifyClean(shell);
}

void TestQmlNoteShell::colorPresetsCustomColorAndOpacity()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    int saveCount = 0;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &saved) {
                         ++saveCount;
                         lastSaved = saved;
                     });
    QSignalSpy colorSpy(model, &NoteWindowViewModel::colorChanged);
    QSignalSpy opacitySpy(model, &NoteWindowViewModel::opacityChanged);
    QSignalSpy fillSpy(model, &NoteWindowViewModel::fillColorChanged);

    const QVariantList presets = model->colorPresets();
    QCOMPARE(presets.size(), 4);
    const QStringList expectedColors = {
        QStringLiteral("#FFF3C4"), QStringLiteral("#D8F6E5"),
        QStringLiteral("#DDE8FF"), QStringLiteral("#FFD8E4")
    };
    const QStringList expectedNames = {
        QStringLiteral("黄色"), QStringLiteral("薄荷绿"),
        QStringLiteral("蓝色"), QStringLiteral("粉色")
    };
    for (int i = 0; i < 4; ++i) {
        const QVariantMap entry = presets.at(i).toMap();
        QCOMPARE(entry.value(QStringLiteral("index")).toInt(), i);
        QCOMPARE(entry.value(QStringLiteral("hex")).toString(), expectedColors.at(i));
        QCOMPARE(entry.value(QStringLiteral("name")).toString(), expectedNames.at(i));
    }
    QCOMPARE(model->colorIndex(), 0);
    QCOMPARE(model->paperColor(), QColor(QStringLiteral("#FFF3C4")));
    QVERIFY(!model->hasCustomColor());

    // Click the four color dots through the real QML buttons.
    const QList<QObject *> dots = findAllByObjectName(shell, QStringLiteral("noteColorDot"));
    QCOMPARE(dots.size(), 4);
    for (int i = 0; i < 4; ++i) {
        QCOMPARE(dots.at(i)->property("noteColor").toInt(), i);
        QCOMPARE(dots.at(i)->property("dotColor").value<QColor>(),
                 QColor(expectedColors.at(i)));
        QCOMPARE(dots.at(i)->property("toolTip").toString(), expectedNames.at(i));
    }
    for (int i = 1; i < 4; ++i) {
        const int savesBefore = saveCount;
        QVERIFY(clickItem(shell, dots.at(i)));
        QCOMPARE(model->colorIndex(), i);
        QCOMPARE(model->paperColor(), QColor(expectedColors.at(i)));
        QVERIFY(!model->hasCustomColor());
        QCOMPARE(saveCount, savesBefore + 1);
        QCOMPARE(lastSaved.color, static_cast<NoteColor>(i));
        QVERIFY(lastSaved.customColor.isEmpty());
        for (int j = 0; j < 4; ++j) {
            QCOMPARE(dots.at(j)->property("selected").toBool(), j == i);
        }
    }
    QVERIFY(colorSpy.count() >= 3);
    QVERIFY(fillSpy.count() >= 3);

    // Custom color overrides the preset and deselects every dot.
    int savesBefore = saveCount;
    model->setCustomColor(QStringLiteral("#123456"));
    QCOMPARE(model->customColor(), QStringLiteral("#123456"));
    QVERIFY(model->hasCustomColor());
    QCOMPARE(model->paperColor(), QColor(QStringLiteral("#123456")));
    QVERIFY(colorNear(model->cardColor(), QColor(0x12, 0x34, 0x56, 0xFF), 1));
    QCOMPARE(saveCount, savesBefore + 1);
    QVERIFY(lastSaved.customColor == QStringLiteral("#123456"));
    for (QObject *dot : dots)
        QVERIFY(!dot->property("selected").toBool());

    model->setCustomColor(QStringLiteral("not-a-color"));
    QCOMPARE(model->customColor(), QStringLiteral("#123456"));
    model->setCustomColor(QStringLiteral("#abcdef"));
    QCOMPARE(model->customColor(), QStringLiteral("#ABCDEF"));

    model->clearCustomColor();
    QVERIFY(!model->hasCustomColor());
    QCOMPARE(model->paperColor(), QColor(QStringLiteral("#FFD8E4")));
    QCOMPARE(dots.at(3)->property("selected").toBool(), true);

    // Opacity is clamped to [0.35, 1.0] and reflected in card/top-bar fills.
    savesBefore = saveCount;
    model->setOpacity(0.5);
    QCOMPARE(model->opacity(), 0.5);
    QVERIFY(std::abs(model->cardColor().alphaF() - 0.5) < 0.01);
    QVERIFY(std::abs(model->topBarFillColor().alphaF() - 0.5) < 0.01);
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteCard"))->property("cardOpacity").toReal(),
             0.5);
    QVERIFY(std::abs(findByObjectName(shell, QStringLiteral("noteCardBackground"))
                         ->property("color").value<QColor>().alphaF() - 0.5) < 0.01);
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteOpacityValue"))->property("text").toString(),
             QStringLiteral("50%"));
    model->setOpacity(0.1);
    QCOMPARE(model->opacity(), 0.35);
    model->setOpacity(1.5);
    QCOMPARE(model->opacity(), 1.0);
    QVERIFY(opacitySpy.count() >= 3);
    QVERIFY(fillSpy.count() >= 5);
    // Direct opacity changes do not emit save; UI release triggers save.
    QCOMPARE(saveCount, savesBefore);

    verifyClean(shell);
}

void TestQmlNoteShell::appearancePanelAndFontSize()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    int saveCount = 0;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &saved) {
                         ++saveCount;
                         lastSaved = saved;
                     });
    QSignalSpy appearanceSpy(&shell, &QmlNoteWindowShell::appearanceRequested);
    int savesBefore = 0;

    QObject *appearanceButton = findByObjectName(shell, QStringLiteral("noteAppearanceButton"));
    QVERIFY(clickItem(shell, appearanceButton));
    QVERIFY(model->appearanceOpen());
    QCOMPARE(appearanceSpy.count(), 1);
    QVERIFY(itemVisible(shell, QStringLiteral("noteAppearancePanel")));
    QCOMPARE(appearanceButton->property("checked").toBool(), true);

    // Custom color through the appearance panel input and apply button.
    QObject *customEdit = findByObjectName(shell, QStringLiteral("noteCustomColorEdit"));
    QVERIFY(customEdit);
    customEdit->setProperty("text", QStringLiteral("#336699"));
    QObject *applyButton = findByObjectName(shell, QStringLiteral("noteCustomColorApplyButton"));
    QVERIFY(clickItem(shell, applyButton));
    QCOMPARE(model->customColor(), QStringLiteral("#336699"));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteResetColorButton"))
                 ->property("visible").toBool(), true);
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteResetColorButton"))));
    QVERIFY(!model->hasCustomColor());
    QCOMPARE(customEdit->property("text").toString(), QString());

    // Opacity slider click updates the model and saves on release.
    const int savesBeforeSlider = saveCount;
    QObject *slider = findByObjectName(shell, QStringLiteral("noteOpacitySlider"));
    QVERIFY(slider);
    QVERIFY(clickItem(shell, slider));
    QVERIFY(model->opacity() > 0.60 && model->opacity() < 0.76);
    QCOMPARE(saveCount, savesBeforeSlider + 1);
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteOpacityValue"))->property("text").toString(),
             QStringLiteral("%1%").arg(qRound(model->opacity() * 100)));

    // Font-size presets.
    QCOMPARE(model->fontSizePresets().size(), 7);
    QObject *fontButton16 = nullptr;
    for (QObject *object : findAllByObjectName(shell, QStringLiteral("noteFontSizeButton"))) {
        if (object->property("fontSizeValue").toInt() == 16)
            fontButton16 = object;
    }
    QVERIFY(fontButton16);
    savesBefore = saveCount;
    QVERIFY(clickItem(shell, fontButton16));
    QCOMPARE(model->fontPointSize(), 16);
    QCOMPARE(fontButton16->property("selected").toBool(), true);
    QCOMPARE(saveCount, savesBefore + 1);
    QCOMPARE(lastSaved.fontPointSize, 16);
    QObject *placeholder = findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"));
    QVERIFY(placeholder);
    QVERIFY(std::abs(placeholder->property("font").value<QFont>().pointSize() - 16) <= 1);

    model->setFontPointSize(13);
    QCOMPARE(model->fontPointSize(), 13);
    model->setFontPointSize(-5);
    QCOMPARE(model->fontPointSize(), 13);

    // Edit toggle enters editing, closes the panel and focuses the editor slot.
    QObject *editToggle = findByObjectName(shell, QStringLiteral("noteEditToggleButton"));
    QVERIFY(clickItem(shell, editToggle));
    QVERIFY(model->editing());
    QVERIFY(!model->appearanceOpen());
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolBar")));
    // The placeholder is a read-only preview; it still receives focus.
    QCOMPARE(placeholder->property("readOnly").toBool(), true);
    QTRY_VERIFY_WITH_TIMEOUT(qobject_cast<QQuickItem *>(placeholder)->hasActiveFocus(),
                             500);

    // Escape closes the appearance panel before collapsing.
    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);
    QVERIFY(clickItem(shell, appearanceButton));
    QVERIFY(model->appearanceOpen());
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QVERIFY(!model->appearanceOpen());
    QCOMPARE(collapseSpy.count(), 0);
    verifyClean(shell);
}

void TestQmlNoteShell::customColorDraftAndFontFamilySync()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });
    QObject *appearanceButton = findByObjectName(shell, QStringLiteral("noteAppearanceButton"));
    QVERIFY(clickItem(shell, appearanceButton));
    QVERIFY(itemVisible(shell, QStringLiteral("noteAppearancePanel")));

    QObject *customEdit = findByObjectName(shell, QStringLiteral("noteCustomColorEdit"));
    QVERIFY(customEdit);
    // Type a stale draft, then reset the model color from outside the field;
    // the input must resynchronize instead of resurrecting the old value.
    customEdit->setProperty("text", QStringLiteral("#AABBCC"));
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                               QStringLiteral("noteCustomColorApplyButton"))));
    QCOMPARE(model->customColor(), QStringLiteral("#AABBCC"));
    QCOMPARE(customEdit->property("text").toString(), QStringLiteral("#AABBCC"));

    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteResetColorButton"))));
    QVERIFY(!model->hasCustomColor());
    QCOMPARE(customEdit->property("text").toString(), QString());

    customEdit->setProperty("text", QStringLiteral("#112233"));
    model->selectColor(1);
    QCOMPARE(model->colorIndex(), 1);
    QVERIFY(!model->hasCustomColor());
    QCOMPARE(customEdit->property("text").toString(), QString());
    const int savesBefore = saveCount;
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                               QStringLiteral("noteCustomColorApplyButton"))));
    QVERIFY(!model->hasCustomColor());
    QCOMPARE(saveCount, savesBefore);
    QCOMPARE(customEdit->property("text").toString(), QString());

    // Font-family input entry and reset sync both the model and the draft.
    QObject *fontEdit = findByObjectName(shell, QStringLiteral("noteFontFamilyEdit"));
    QObject *fontApply = findByObjectName(shell, QStringLiteral("noteFontFamilyApplyButton"));
    QObject *fontReset = findByObjectName(shell, QStringLiteral("noteFontResetFamilyButton"));
    QVERIFY(fontEdit && fontApply && fontReset);
    QVERIFY(!fontReset->property("visible").toBool());
    fontEdit->setProperty("text", QStringLiteral("WenQuanYi Micro Hei"));
    QVERIFY(clickItem(shell, fontApply));
    QCOMPARE(model->fontFamily(), QStringLiteral("WenQuanYi Micro Hei"));
    QCOMPARE(model->effectiveFontFamily(), QStringLiteral("WenQuanYi Micro Hei"));
    QVERIFY(fontReset->property("visible").toBool());
    QCOMPARE(fontEdit->property("text").toString(), QStringLiteral("WenQuanYi Micro Hei"));

    QObject *placeholder = findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"));
    QVERIFY(placeholder);
    QCOMPARE(placeholder->property("font").value<QFont>().family(),
             QStringLiteral("WenQuanYi Micro Hei"));

    QVERIFY(clickItem(shell, fontReset));
    QCOMPARE(model->fontFamily(), QString());
    QVERIFY(!fontReset->property("visible").toBool());
    QCOMPARE(fontEdit->property("text").toString(), QString());
    QCOMPARE(placeholder->property("font").value<QFont>().family(),
             model->effectiveFontFamily());

    model->setDefaultFontFamily(QStringLiteral("Noto Sans CJK SC"));
    QCOMPARE(model->effectiveFontFamily(), QStringLiteral("Noto Sans CJK SC"));
    QCOMPARE(placeholder->property("font").value<QFont>().family(),
             QStringLiteral("Noto Sans CJK SC"));
    verifyClean(shell);
}

void TestQmlNoteShell::topBarButtonsPinnedReminderAndRequests()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    QSignalSpy newSpy(&shell, &QmlNoteWindowShell::newNoteRequested);
    QSignalSpy markdownSpy(&shell, &QmlNoteWindowShell::markdownCopied);
    QSignalSpy storeSpy(&shell, &QmlNoteWindowShell::storeRequested);
    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);
    QSignalSpy reminderSpy(&shell, &QmlNoteWindowShell::reminderRequested);
    QSignalSpy reminderChangedSpy(&shell, &QmlNoteWindowShell::reminderChanged);
    QSignalSpy pinnedSpy(model, &NoteWindowViewModel::pinnedChanged);
    int savesBefore = 0;

    int saveCount = 0;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &saved) {
                         ++saveCount;
                         lastSaved = saved;
                     });

    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteNewButton"))));
    QCOMPARE(newSpy.count(), 1);
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteCopyMarkdownButton"))));
    QCOMPARE(markdownSpy.count(), 1);
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteStoreButton"))));
    QCOMPARE(storeSpy.count(), 1);
    QCOMPARE(storeSpy.first().first().toString(), QStringLiteral("note-1"));
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteCollapseButton"))));
    QCOMPARE(collapseSpy.count(), 1);
    QCOMPARE(collapseSpy.first().first().toString(), QStringLiteral("note-1"));
    QVERIFY(model->collapsed());

    // Pin button toggles state and icon/tooltip without rebuilding the window.
    QObject *pinButton = findByObjectName(shell, QStringLiteral("notePinButton"));
    QVERIFY(pinButton);
    QVERIFY(model->pinned());
    QCOMPARE(pinButton->property("checked").toBool(), true);
    QVERIFY(clickItem(shell, pinButton));
    QVERIFY(!model->pinned());
    QCOMPARE(pinButton->property("checked").toBool(), false);
    QCOMPARE(pinButton->property("toolTip").toString(), QStringLiteral("置顶"));
    QCOMPARE(pinnedSpy.count(), 1);
    QCOMPARE(pinnedSpy.first().first().toBool(), false);
    QCOMPARE(lastSaved.pinned, false);
    QVERIFY(clickItem(shell, pinButton));
    QVERIFY(model->pinned());
    QCOMPARE(pinButton->property("toolTip").toString(), QStringLiteral("取消置顶"));
    QCOMPARE(pinnedSpy.count(), 2);

    // Reminder button and label states.
    QObject *reminderButton = findByObjectName(shell, QStringLiteral("noteReminderButton"));
    QObject *reminderLabel = findByObjectName(shell, QStringLiteral("noteReminderLabel"));
    QVERIFY(reminderButton && reminderLabel);
    QVERIFY(!model->reminderActive());
    QVERIFY(!reminderLabel->property("visible").toBool());
    QVERIFY(clickItem(shell, reminderButton));
    QCOMPARE(reminderSpy.count(), 1);
    QVERIFY(shell.reminderPopup());
    QVERIFY(shell.reminderPopup()->view()->isVisible());
    QVERIFY(shell.reminderPopup()->loadErrors().isEmpty());
    shell.reminderPopup()->dismiss();
    settle();

    const QDateTime today(QDate::currentDate(), QTime(14, 30));
    shell.setReminder(today, false);
    QVERIFY(model->reminderActive());
    QCOMPARE(model->reminderText(), QStringLiteral("提醒 今天 14:30"));
    QCOMPARE(reminderButton->property("checked").toBool(), true);
    QCOMPARE(reminderButton->property("toolTip").toString(), QStringLiteral("修改提醒"));
    QVERIFY(reminderLabel->property("visible").toBool());
    QCOMPARE(reminderLabel->property("text").toString(), QStringLiteral("提醒 今天 14:30"));
    QCOMPARE(reminderChangedSpy.count(), 0);

    shell.setReminder(today, true);
    QCOMPARE(model->reminderText(), QStringLiteral("提醒 已到"));

    const QDateTime tomorrow(QDate::currentDate().addDays(1), QTime(9, 5));
    shell.setReminder(tomorrow, false);
    QCOMPARE(model->reminderText(), QStringLiteral("提醒 明天 09:05"));

    const QDateTime later(QDate::currentDate().addDays(3), QTime(8, 0));
    shell.setReminder(later, false);
    QCOMPARE(model->reminderText(), QStringLiteral("提醒 %1")
                 .arg(later.toString(QStringLiteral("yyyy/MM/dd HH:mm"))));

    savesBefore = saveCount;
    model->applyReminder(later);
    QCOMPARE(reminderChangedSpy.count(), 1);
    QCOMPARE(reminderChangedSpy.first().at(0).toString(), QStringLiteral("note-1"));
    QCOMPARE(reminderChangedSpy.first().at(1).toDateTime(), later);
    QCOMPARE(saveCount, savesBefore + 1);

    shell.setReminder(QDateTime(), false);
    QVERIFY(!model->reminderActive());
    QCOMPARE(reminderButton->property("checked").toBool(), false);
    QCOMPARE(reminderButton->property("toolTip").toString(), QStringLiteral("设置提醒"));
    QVERIFY(!reminderLabel->property("visible").toBool());

    model->applyReminder(today);
    model->clearReminder();
    QCOMPARE(reminderChangedSpy.count(), 3);
    QVERIFY(!reminderChangedSpy.at(2).at(1).toDateTime().isValid());

    shell.showReminderPopup();
    QCOMPARE(reminderSpy.count(), 1);
    QVERIFY(shell.reminderPopup()->view()->isVisible());
    shell.reminderPopup()->dismiss();
    settle();

    verifyClean(shell);
}

void TestQmlNoteShell::editorToolBarActionsAndNarrowCollapse()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    model->setEditing(true);
    settle();

    QSignalSpy actionSpy(model, &NoteWindowViewModel::actionTriggered);
    QSignalSpy formatSpy(model, &NoteWindowViewModel::formatStateChanged);
    QSignalSpy insertSpy(model, &NoteWindowViewModel::insertMenuRequested);
    QSignalSpy tableSpy(model, &NoteWindowViewModel::tableActionRequested);
    QSignalSpy alignSpy(model, &NoteWindowViewModel::alignmentRequested);
    QSignalSpy highlightSpy(model, &NoteWindowViewModel::highlightRequested);
    QSignalSpy textColorSpy(model, &NoteWindowViewModel::textColorRequested);

    QVERIFY(itemVisible(shell, QStringLiteral("noteToolBar")));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteToolBar"))->property("height").toReal(),
             50.0);

    // Default 492px card width: medium buttons visible, wide-only buttons hidden.
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteToolBar"))->property("medium").toBool(),
             true);
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteToolBar"))->property("wide").toBool(),
             false);
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolBoldButton")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolUndoButton")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolLinkButton")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolImageButton")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolMoreButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolUnderlineButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolStrikeButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolInlineCodeButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolCodeBlockButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolHorizontalRuleButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolClearFormatButton")));

    QObject *boldButton = findByObjectName(shell, QStringLiteral("noteToolBoldButton"));
    QVERIFY(clickItem(shell, boldButton));
    QCOMPARE(actionSpy.count(), 1);
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::Bold));
    QVERIFY(model->formatBold());
    QCOMPARE(boldButton->property("checked").toBool(), true);

    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolItalicButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::Italic));
    QVERIFY(model->formatItalic());

    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolBulletListButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::BulletList));
    QVERIFY(model->formatBullet());

    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolTodoButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::Todo));
    QVERIFY(model->formatTodo());

    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolUndoButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::Undo));
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolRedoButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::Redo));
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolLinkButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::Link));
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolImageButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::Image));
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolInsertButton"))));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::InsertMenu));

    // Overflow panel keeps every action reachable and closes after selection.
    QObject *moreButton = findByObjectName(shell, QStringLiteral("noteToolMoreButton"));
    QVERIFY(clickItem(shell, moreButton));
    QVERIFY(model->moreMenuOpen());
    QVERIFY(itemVisible(shell, QStringLiteral("noteMorePanel")));
    QObject *numberEntry = nullptr;
    QObject *insertEntry = nullptr;
    for (QObject *entry : findAllByObjectName(shell, QStringLiteral("noteMoreActionButton"))) {
        if (entry->property("actionId").toInt() == 6)
            numberEntry = entry;
        if (entry->property("actionId").toInt() == 0)
            insertEntry = entry;
    }
    QVERIFY(numberEntry && insertEntry);
    QVERIFY(clickItem(shell, numberEntry));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::NumberList));
    QVERIFY(model->formatNumber());
    QVERIFY(!model->formatBullet());
    QVERIFY(!model->moreMenuOpen());

    QVERIFY(clickItem(shell, moreButton));
    QVERIFY(clickItem(shell, insertEntry));
    QCOMPARE(insertSpy.count(), 1);

    // Highlight, text colors, alignment and table commands in the overflow panel.
    QVERIFY(clickItem(shell, moreButton));
    scrollMoreToBottom(shell);
    const QList<QObject *> highlightButtons =
        findAllByObjectName(shell, QStringLiteral("noteMoreHighlightButton"));
    QCOMPARE(highlightButtons.size(), 5);
    QVERIFY(clickItem(shell, highlightButtons.first()));
    QCOMPARE(highlightSpy.count(), 1);
    QVERIFY(highlightSpy.first().first().value<QColor>().isValid());
    QVERIFY(!model->moreMenuOpen());

    QVERIFY(clickItem(shell, moreButton));
    scrollMoreToBottom(shell);
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                               QStringLiteral("noteMoreDefaultTextColorButton"))));
    QCOMPARE(textColorSpy.count(), 1);
    QVERIFY(!textColorSpy.first().first().value<QColor>().isValid());

    QVERIFY(clickItem(shell, moreButton));
    scrollMoreToBottom(shell);
    const QList<QObject *> textColors =
        findAllByObjectName(shell, QStringLiteral("noteMoreTextColorButton"));
    QCOMPARE(textColors.size(), 6);
    QVERIFY(clickItem(shell, textColors.first()));
    QCOMPARE(textColorSpy.count(), 2);

    QVERIFY(clickItem(shell, moreButton));
    scrollMoreToBottom(shell);
    QObject *centerAlign = nullptr;
    for (QObject *button : findAllByObjectName(shell, QStringLiteral("noteMoreAlignmentButton"))) {
        if (button->property("alignmentValue").toInt() == 4)
            centerAlign = button;
    }
    QVERIFY(centerAlign);
    QVERIFY(clickItem(shell, centerAlign));
    QCOMPARE(alignSpy.count(), 1);
    QCOMPARE(alignSpy.first().first().toInt(), 4);
    QCOMPARE(model->textAlignment(), 4);

    QVERIFY(clickItem(shell, moreButton));
    scrollMoreToBottom(shell);
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                               QStringLiteral("noteMoreTableInsertButton"))));
    QCOMPARE(tableSpy.count(), 1);
    QCOMPARE(tableSpy.first().first().toInt(), 0);

    model->setTableState(true);
    settle();
    QVERIFY(clickItem(shell, moreButton));
    scrollMoreToBottom(shell);
    const QList<QObject *> tableActions =
        findAllByObjectName(shell, QStringLiteral("noteMoreTableActionButton"));
    QCOMPARE(tableActions.size(), 6);
    for (QObject *action : tableActions)
        QVERIFY(action->property("visible").toBool());
    scrollMoreToBottom(shell);
    QVERIFY(clickItem(shell, tableActions.first()));
    QCOMPARE(tableSpy.count(), 2);
    QCOMPARE(tableSpy.last().first().toInt(), 1);
    model->setTableState(false);

    // Format state mirrors the legacy toolbar synchronization API.
    model->setFormatState(true, true, true, true, false, true, true, true);
    QVERIFY(model->formatUnderline());
    QVERIFY(model->formatStrike());
    QVERIFY(model->formatNumber());
    QVERIFY(model->formatCode());
    QVERIFY(!model->formatBullet());
    QVERIFY(formatSpy.count() >= 4);

    // Minimum width hides medium/wide buttons and keeps More reachable.
    shell.setGeometry(QRect(60, 60, Theme::NoteMinWidth + Theme::ShadowMargin * 2,
                            Theme::NoteMinHeight + Theme::ShadowMargin * 2));
    settle(30);
    QCOMPARE(shell.view()->size(), QSize(468, 408));
    QObject *toolBar = findByObjectName(shell, QStringLiteral("noteToolBar"));
    QCOMPARE(toolBar->property("medium").toBool(), false);
    QCOMPARE(toolBar->property("wide").toBool(), false);
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolBoldButton")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolBulletListButton")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolMoreButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolUndoButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolLinkButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolImageButton")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolUnderlineButton")));
    auto *moreItem = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteToolMoreButton")));
    auto *saveLabel = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteToolSaveState")));
    QVERIFY(moreItem && saveLabel);
    const QPointF moreRight =
        moreItem->mapToScene(QPointF(moreItem->width(), moreItem->height() / 2.0));
    const QPointF saveLeft =
        saveLabel->mapToScene(QPointF(0, saveLabel->height() / 2.0));
    QVERIFY(moreRight.x() <= saveLeft.x());

    // Wide width reveals all direct toolbar buttons.
    shell.setGeometry(QRect(20, 20, 720, 520));
    settle(30);
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteToolBar"))
                 ->property("wide").toBool(), true);
    const QList<QPair<QString, int>> wideButtons = {
        {QStringLiteral("noteToolUnderlineButton"), int(NoteWindowViewModel::Action::Underline)},
        {QStringLiteral("noteToolStrikeButton"), int(NoteWindowViewModel::Action::Strike)},
        {QStringLiteral("noteToolInlineCodeButton"), int(NoteWindowViewModel::Action::InlineCode)},
        {QStringLiteral("noteToolCodeBlockButton"), int(NoteWindowViewModel::Action::CodeBlock)},
        {QStringLiteral("noteToolHorizontalRuleButton"),
         int(NoteWindowViewModel::Action::HorizontalRule)},
        {QStringLiteral("noteToolClearFormatButton"), int(NoteWindowViewModel::Action::ClearFormat)}
    };
    for (const auto &entry : wideButtons) {
        QVERIFY2(itemVisible(shell, entry.first), qPrintable(entry.first));
        QVERIFY(clickItem(shell, findByObjectName(shell, entry.first)));
        QCOMPARE(actionSpy.last().first().toInt(), entry.second);
    }

    shell.setSaveState(QStringLiteral("保存中"));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteToolSaveState"))->property("text").toString(),
             QStringLiteral("保存中"));
    shell.setSaveState(QStringLiteral("保存失败"));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteToolSaveState"))->property("text").toString(),
             QStringLiteral("保存失败"));

    verifyClean(shell);
}

void TestQmlNoteShell::editingChromeAndViewModeSemantics()
{
    Note note = makeNote();
    QStringList lines;
    QStringList htmlLines;
    for (int i = 0; i < 40; ++i) {
        lines.append(QStringLiteral("line %1").arg(i));
        htmlLines.append(QStringLiteral("<p>line %1</p>").arg(i));
    }
    note.plainText = lines.join(QLatin1Char('\n'));
    note.contentHtml = htmlLines.join(QString());
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });
    QSignalSpy toolbarSpy(model, &NoteWindowViewModel::toolBarVisibleChanged);
    QSignalSpy scrollSpy(model, &NoteWindowViewModel::editorScrollBarVisibleChanged);
    QSignalSpy windowActivatedSpy(&shell, &QmlNoteWindowShell::windowActivated);

    QVERIFY(!model->editing());
    QVERIFY(!model->toolBarVisible());
    QVERIFY(!model->editorScrollBarVisible());
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteEditorScrollBar")));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"))
                 ->property("readOnly").toBool(), true);

    model->setEditing(true);
    settle();
    QVERIFY(model->editing());
    QVERIFY(model->toolBarVisible());
    QVERIFY(model->editorScrollBarVisible());
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteEditorScrollBar")));
    QObject *placeholder = findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"));
    QCOMPARE(placeholder->property("readOnly").toBool(), true);
    QTRY_VERIFY_WITH_TIMEOUT(qobject_cast<QQuickItem *>(placeholder)->hasActiveFocus(),
                             500);
    QVERIFY(toolbarSpy.count() >= 1);
    QVERIFY(scrollSpy.count() >= 1);

    // Chrome hidden (focus loss) hides both toolbar and scrollbar while top bar stays visible.
    model->setChromeVisible(false);
    settle();
    QVERIFY(!model->toolBarVisible());
    QVERIFY(!model->editorScrollBarVisible());
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteEditorScrollBar")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteTopBar")));
    QVERIFY(model->editing());

    model->setChromeVisible(true);
    settle();
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(itemVisible(shell, QStringLiteral("noteEditorScrollBar")));

    // Hiding chrome in appearance panel also closes the panel/menu.
    model->requestAppearance();
    QVERIFY(model->appearanceOpen());
    model->setChromeVisible(false);
    QVERIFY(!model->appearanceOpen());
    model->setChromeVisible(true);

    // Deactivation exits editing (persisting) and hides chrome; activation shows chrome.
    model->setEditing(true);
    settle();
    saveCount = 0;
    if (model->active())
        model->setActive(false);
    settle();
    windowActivatedSpy.clear();
    model->setActive(true);
    QVERIFY(model->active());
    QVERIFY(itemVisible(shell, QStringLiteral("noteTopBar")));
    QVERIFY(windowActivatedSpy.count() >= 1);
    QCOMPARE(windowActivatedSpy.last().first().toString(), QStringLiteral("note-1"));
    model->setActive(false);
    QVERIFY(!model->active());
    QVERIFY(!model->editing());
    QVERIFY(!model->chromeVisible());
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteEditorScrollBar")));
    QVERIFY(saveCount >= 1); // leaving edit mode persists before hiding

    model->setActive(true);
    QVERIFY(model->chromeVisible());
    model->setEditing(true);
    settle();
    model->setEditing(false);
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(!itemVisible(shell, QStringLiteral("noteEditorScrollBar")));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"))
                 ->property("readOnly").toBool(), true);

    // setEditing(false) while already in view mode still persists, matching
    // the legacy NoteWindow::setEditing(false) behavior.
    saveCount = 0;
    model->setEditing(false);
    QCOMPARE(saveCount, 1);

    verifyClean(shell);
}

void TestQmlNoteShell::dragFallbackMovesWindowAndEmitsSignal()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    showShell(shell);
    shell.setGeometry(QRect(120, 100, 520, 620));
    settle();

    QSignalSpy dragSpy(&shell, &QmlNoteWindowShell::dragFinished);
    const QPoint startPos = shell.view()->position();
    QCOMPARE(startPos, QPoint(120, 100));

    // Empty stretch area of the top bar, away from dots and buttons.
    const QPoint local(220, 44);
    const QPoint global = startPos + local;
    const QPoint delta(70, 45);
    sendMouse(shell.view(), QEvent::MouseButtonPress, local, global,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseMove, local + delta, global + delta,
              Qt::NoButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseButtonRelease, local + delta, global + delta,
              Qt::LeftButton, Qt::NoButton);
    settle(30);

    QCOMPARE(shell.view()->position(), startPos + delta);
    QCOMPARE(shell.geometry(), QRect(startPos + delta, QSize(520, 620)));
    QCOMPARE(shell.model()->geometry(), shell.geometry());
    QCOMPARE(shell.model()->pinned(), true); // dragging does not toggle pin
    QCOMPARE(dragSpy.count(), 1);
    QCOMPARE(dragSpy.first().at(0).toString(), QStringLiteral("note-1"));
    QCOMPARE(dragSpy.first().at(1).toPoint(), global + delta);

    Note snapshot = shell.snapshot();
    QCOMPARE(snapshot.geometry, shell.geometry());

    // A click on a top-bar button must not move the window or emit dragFinished.
    dragSpy.clear();
    const QPoint before = shell.view()->position();
    QObject *pinButton = findByObjectName(shell, QStringLiteral("notePinButton"));
    QVERIFY(clickItem(shell, pinButton));
    QCOMPARE(shell.view()->position(), before);
    QCOMPARE(dragSpy.count(), 0);

    verifyClean(shell);
}

void TestQmlNoteShell::resizeFallbackAndMinimumClamp()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    showShell(shell);
    shell.setGeometry(QRect(100, 100, 520, 620));
    settle();

    const QSize minimumSize(Theme::NoteMinWidth + Theme::ShadowMargin * 2,
                            Theme::NoteMinHeight + Theme::ShadowMargin * 2);
    // Bottom-right corner shrinks below the minimum -> clamped to 468x408.
    const QPoint brLocal(518, 618);
    const QPoint brGlobal = shell.view()->position() + brLocal;
    sendMouse(shell.view(), QEvent::MouseButtonPress, brLocal, brGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseMove, brLocal - QPoint(300, 300),
              brGlobal - QPoint(300, 300), Qt::NoButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseButtonRelease, brLocal - QPoint(300, 300),
              brGlobal - QPoint(300, 300), Qt::LeftButton, Qt::NoButton);
    settle(30);
    QCOMPARE(shell.geometry(), QRect(QPoint(100, 100), minimumSize));
    QCOMPARE(shell.model()->geometry(), QRect(QPoint(100, 100), minimumSize));

    // Top-left corner clamps while keeping right/bottom anchored.
    shell.setGeometry(QRect(100, 100, 520, 620));
    settle();
    const QPoint tlLocal(2, 2);
    const QPoint tlGlobal = shell.view()->position() + tlLocal;
    sendMouse(shell.view(), QEvent::MouseButtonPress, tlLocal, tlGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseMove, tlLocal + QPoint(300, 300),
              tlGlobal + QPoint(300, 300), Qt::NoButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseButtonRelease, tlLocal + QPoint(300, 300),
              tlGlobal + QPoint(300, 300), Qt::LeftButton, Qt::NoButton);
    settle(30);
    QRect clamped = shell.geometry();
    QCOMPARE(clamped.size(), minimumSize);
    QCOMPARE(clamped.right(), 100 + 520 - 1);
    QCOMPARE(clamped.bottom(), 100 + 620 - 1);

    // Right edge expands horizontally only.
    shell.setGeometry(QRect(100, 100, 520, 620));
    settle();
    const QPoint rLocal(518, 310);
    const QPoint rGlobal = shell.view()->position() + rLocal;
    sendMouse(shell.view(), QEvent::MouseButtonPress, rLocal, rGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseMove, rLocal + QPoint(80, 0),
              rGlobal + QPoint(80, 0), Qt::NoButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseButtonRelease, rLocal + QPoint(80, 0),
              rGlobal + QPoint(80, 0), Qt::LeftButton, Qt::NoButton);
    settle(30);
    QCOMPARE(shell.geometry(), QRect(100, 100, 600, 620));

    // Programmatic resize and setGeometry also clamp to the minimum size.
    shell.resize(100, 100);
    QCOMPARE(shell.view()->size(), minimumSize);
    shell.setGeometry(QRect(50, 50, 200, 150));
    QCOMPARE(shell.geometry(), QRect(QPoint(50, 50), minimumSize));
    QCOMPARE(shell.model()->geometry(), QRect(QPoint(50, 50), minimumSize));

    verifyClean(shell);
}

void TestQmlNoteShell::geometryRestoreSaveAndEnsureOnScreen()
{
    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    const QRect available = screen->availableGeometry();

    // Valid stored geometry is restored.
    Note restoredNote = makeNote(QStringLiteral("restored"));
    const QRect stored(available.left() + 40, available.top() + 30, 480, 420);
    restoredNote.geometry = stored;
    {
        QmlNoteWindowShell shell(restoredNote);
        QCOMPARE(shell.geometry(), stored);
        QCOMPARE(shell.model()->geometry(), stored);
        QCOMPARE(shell.view()->size(), stored.size());
        QCOMPARE(shell.snapshot().geometry, stored);
        verifyClean(shell);
    }

    // Too-small/invalid geometry falls back to default 520x620 centered.
    Note invalidNote = makeNote(QStringLiteral("invalid"));
    invalidNote.geometry = QRect(available.left() + 10, available.top() + 10, 200, 120);
    {
        QmlNoteWindowShell shell(invalidNote);
        const QSize defaultSize(Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
        const QRect expected(available.center()
                                 - QPoint(defaultSize.width() / 2, defaultSize.height() / 2),
                             defaultSize);
        QCOMPARE(shell.geometry(), expected);
        QCOMPARE(shell.model()->geometry(), expected);
        verifyClean(shell);
    }

    // Moved/resized geometry updates model and snapshot; ensureOnScreen recovers
    // a window placed entirely off every screen.
    QmlNoteWindowShell shell(makeNote(QStringLiteral("geometry")));
    showShell(shell);
    const QRect moved(available.left() + 40, available.top() + 30, 500, 420);
    shell.setGeometry(moved);
    settle();
    QCOMPARE(shell.geometry(), moved);
    QCOMPARE(shell.model()->geometry(), moved);
    Note snapshot = shell.snapshot();
    QCOMPARE(snapshot.geometry, moved);
    QVERIFY(snapshot.updatedAt.isValid());

    const QRect offscreen(available.right() + 500, available.bottom() + 500, 500, 420);
    shell.setGeometry(offscreen);
    QCOMPARE(shell.geometry().topLeft(), offscreen.topLeft());
    shell.ensureOnScreen();
    settle();
    QVERIFY(screen->availableGeometry().intersects(shell.geometry()));
    QCOMPARE(shell.model()->geometry(), shell.geometry());

    // Geometry changes are persisted through the debounced save path.
    int saveCount = 0;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &note) {
                         ++saveCount;
                         lastSaved = note;
                     });
    shell.setGeometry(QRect(available.left() + 50, available.top() + 40, 520, 430));
    QTRY_VERIFY_WITH_TIMEOUT(saveCount >= 1, 1200);
    QCOMPARE(lastSaved.geometry, shell.geometry());

    shell.suspendSaving();
    saveCount = 0;
    shell.setGeometry(QRect(available.left() + 60, available.top() + 50, 520, 440));
    QTest::qWait(500);
    QCOMPARE(saveCount, 0);
    shell.flushSave();
    QCOMPARE(saveCount, 0);

    verifyClean(shell);
}

void TestQmlNoteShell::hideStoreCollapseCloseAndEscape()
{
    Note note = makeNote(QStringLiteral("signals-note"));
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    QSignalSpy hideSpy(&shell, &QmlNoteWindowShell::hideRequested);
    QSignalSpy closeSpy(&shell, &QmlNoteWindowShell::closeRequested);
    QSignalSpy storeSpy(&shell, &QmlNoteWindowShell::storeRequested);
    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);
    QSignalSpy manualSaveSpy(&shell, &QmlNoteWindowShell::manualSaveRequested);

    // requestHide hides the window, marks it hidden and persists.
    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });
    model->requestHide();
    settle();
    QCOMPARE(hideSpy.count(), 1);
    QCOMPARE(hideSpy.first().first().toString(), QStringLiteral("signals-note"));
    QVERIFY(model->hidden());
    QVERIFY(!shell.isVisible());
    QVERIFY(saveCount >= 1);

    showShell(shell);
    QVERIFY(shell.isVisible());
    // Showing the window does not mutate the persisted hidden flag; the
    // controller clears it before showing a note again.
    QVERIFY(model->hidden());

    // Store request only emits; the controller decides lifecycle.
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteStoreButton"))));
    QCOMPARE(storeSpy.count(), 1);
    QCOMPARE(storeSpy.first().first().toString(), QStringLiteral("signals-note"));
    QVERIFY(shell.isVisible());

    // Escape collapses the note.
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QCOMPARE(collapseSpy.count(), 1);
    QCOMPARE(collapseSpy.first().first().toString(), QStringLiteral("signals-note"));
    QVERIFY(model->collapsed());
    QVERIFY(shell.isVisible());

    // Ctrl+S requests manual save extraction.
    QTest::keyClick(shell.view(), Qt::Key_S, Qt::ControlModifier);
    settle();
    QCOMPARE(manualSaveSpy.count(), 1);

    // Window-manager close hides and emits hideRequested unless allowClose.
    shell.view()->close();
    settle();
    QCOMPARE(closeSpy.count(), 1);
    QCOMPARE(hideSpy.count(), 2);
    QVERIFY(!shell.isVisible());

    // Allow-close path persists and lets the window close without hideRequested.
    shell.setAllowClose(true);
    showShell(shell);
    closeSpy.clear();
    hideSpy.clear();
    saveCount = 0;
    shell.view()->close();
    settle();
    QCOMPARE(closeSpy.count(), 1);
    QCOMPARE(hideSpy.count(), 0);
    QVERIFY(saveCount >= 1);
    QVERIFY(!shell.isVisible());

    verifyClean(shell);
}

void TestQmlNoteShell::pinnedHostStateAndNoRebuild()
{
    Note note = makeNote(QStringLiteral("pinned-note"));
    note.pinned = true;
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    verifyClean(shell);
    QVERIFY(shell.platformPrepared());
    QCOMPARE(shell.platformPinned(), true);

    showShell(shell);
    QObject *rootBefore = shell.view()->rootObject();
    const WId widBefore = shell.view()->winId();
    const Qt::WindowFlags flagsBefore = shell.view()->flags();
    QCOMPARE(shell.model()->pinned(), true);
    QCOMPARE(shell.platformPinned(), true);

    QSignalSpy pinnedSpy(model, &NoteWindowViewModel::pinnedChanged);
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("notePinButton"))));
    QCOMPARE(pinnedSpy.count(), 1);
    QCOMPARE(pinnedSpy.first().first().toBool(), false);
    QVERIFY(!model->pinned());
    QCOMPARE(shell.platformPinned(), false);
    QCOMPARE(shell.view()->rootObject(), rootBefore);
    QCOMPARE(shell.view()->winId(), widBefore);
    QCOMPARE(shell.view()->flags(), flagsBefore);

    // setNote applies pinned state without recreating the native window.
    Note updated = note;
    updated.pinned = true;
    updated.color = NoteColor::Mint;
    updated.plainText = QStringLiteral("更新后的正文");
    updated.contentHtml = QStringLiteral("<p>更新后的正文</p>");
    shell.setNote(updated);
    QVERIFY(model->pinned());
    QCOMPARE(shell.platformPinned(), true);
    QCOMPARE(shell.view()->rootObject(), rootBefore);
    QCOMPARE(shell.view()->winId(), widBefore);
    QCOMPARE(model->colorIndex(), 1);
    QCOMPARE(model->paperColor(), QColor(QStringLiteral("#D8F6E5")));
    QCOMPARE(model->plainText(), QStringLiteral("更新后的正文"));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"))
                 ->property("text").toString(), QStringLiteral("更新后的正文"));

    verifyClean(shell);
}

void TestQmlNoteShell::editorSlotAndPlaceholder()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    QObject *root = shell.view()->rootObject();
    QObject *slot = findByObjectName(shell, QStringLiteral("editorSlot"));
    QVERIFY(slot);
    auto *slotItem = qobject_cast<QQuickItem *>(slot);
    QVERIFY(slotItem);
    QVERIFY(slotItem->width() > 0 && slotItem->height() > 0);
    QVERIFY(root->property("editorSlot").value<QObject *>() == slot);

    QObject *placeholder = findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"));
    QVERIFY(placeholder);
    QCOMPARE(placeholder->property("text").toString(), model->plainText());

    // Injecting a replacement editor item reparents it into editorSlot and hides
    // the placeholder; clearing it restores the placeholder.
    auto *replacement = new QQuickItem;
    replacement->setObjectName(QStringLiteral("testInjectedEditor"));
    QVERIFY(QMetaObject::invokeMethod(root, "installEditorItem",
                                      Q_ARG(QVariant, QVariant::fromValue(replacement))));
    settle();
    QCOMPARE(replacement->parentItem(), slotItem);
    QVERIFY(!qobject_cast<QQuickItem *>(placeholder)->isVisible());
    QVERIFY(QMetaObject::invokeMethod(root, "installEditorItem",
                                      Q_ARG(QVariant, QVariant::fromValue<QObject *>(nullptr))));
    settle();
    QVERIFY(qobject_cast<QQuickItem *>(placeholder)->isVisible());
    delete replacement;

    // The placeholder stays a read-only preview in both view and edit modes, so
    // it can never desynchronize plainText from contentHtml.
    const QString originalHtml = model->contentHtml();
    const QString originalPlain = model->plainText();
    model->setEditing(true);
    settle();
    QCOMPARE(placeholder->property("readOnly").toBool(), true);
    QTRY_VERIFY_WITH_TIMEOUT(qobject_cast<QQuickItem *>(placeholder)->hasActiveFocus(),
                             500);
    typeTextIntoView(shell.view(), QStringLiteral("cannot edit"));
    settle();
    QCOMPARE(model->plainText(), originalPlain);
    QCOMPARE(model->contentHtml(), originalHtml);
    QCOMPARE(shell.snapshot().plainText, originalPlain);
    QCOMPARE(shell.snapshot().contentHtml, originalHtml);
    model->setEditing(false);
    settle();
    QCOMPARE(placeholder->property("readOnly").toBool(), true);

    verifyClean(shell);
}

void TestQmlNoteShell::copyMarkdownWritesClipboard()
{
    Note note = makeNote(QStringLiteral("copy-note"));
    note.contentHtml = QStringLiteral("<p>Hello <b>bold</b></p>");
    note.plainText = QStringLiteral("Hello bold");
    QmlNoteWindowShell shell(note);
    showShell(shell);

    QClipboard *clipboard = QGuiApplication::clipboard();
    QVERIFY(clipboard);
    clipboard->setText(QStringLiteral("before"));
    QSignalSpy copiedSpy(&shell, &QmlNoteWindowShell::markdownCopied);
    QString clipboardAtSignal;
    QObject::connect(&shell, &QmlNoteWindowShell::markdownCopied, &shell, [&] {
        clipboardAtSignal = clipboard->text();
    });

    // Without an injected editor, Markdown is generated from the current
    // contentHtml/plainText document and actually written to the clipboard.
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteCopyMarkdownButton"))));
    QCOMPARE(copiedSpy.count(), 1);
    const QString generated = clipboard->text();
    QVERIFY(!generated.isEmpty());
    QVERIFY(!generated.contains(QStringLiteral("<p>")));
    QVERIFY(generated.contains(QStringLiteral("Hello")));
    QVERIFY(generated.contains(QStringLiteral("bold")));
    QCOMPARE(clipboardAtSignal, generated);

    // With an injected editor its noteMarkdown() is the clipboard source.
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    editor->setPlainText(QStringLiteral("Editor body"));
    settle();
    copiedSpy.clear();
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteCopyMarkdownButton"))));
    QCOMPARE(copiedSpy.count(), 1);
    QCOMPARE(clipboard->text(), editor->noteMarkdown());
    QVERIFY(clipboard->text().contains(QStringLiteral("Editor body")));
    QVERIFY(shell.copyMarkdownToClipboard());
    QCOMPARE(copiedSpy.count(), 2);

    verifyClean(shell);
}

void TestQmlNoteShell::reminderVisibilitySignalOnSetNote()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QSignalSpy labelSpy(model, &NoteWindowViewModel::reminderLabelVisibleChanged);

    Note withReminder = note;
    withReminder.reminderAt = QDateTime::currentDateTime().addSecs(3600);
    shell.setNote(withReminder);
    settle();
    QCOMPARE(labelSpy.count(), 1);
    QVERIFY(model->reminderActive());
    QVERIFY(model->reminderLabelVisible());
    QVERIFY(itemVisible(shell, QStringLiteral("noteReminderLabel")));
    QVERIFY(findByObjectName(shell, QStringLiteral("noteReminderLabel"))
                ->property("text").toString().startsWith(QStringLiteral("提醒 ")));

    Note withoutReminder = withReminder;
    withoutReminder.reminderAt = QDateTime();
    withoutReminder.reminderFired = false;
    shell.setNote(withoutReminder);
    settle();
    QCOMPARE(labelSpy.count(), 2);
    QVERIFY(!model->reminderActive());
    QVERIFY(!model->reminderLabelVisible());
    QVERIFY(!itemVisible(shell, QStringLiteral("noteReminderLabel")));

    // Changing only unrelated fields does not emit a spurious visibility change.
    Note same = withoutReminder;
    same.color = NoteColor::Blue;
    shell.setNote(same);
    settle();
    QCOMPARE(labelSpy.count(), 2);
    verifyClean(shell);
}

void TestQmlNoteShell::morePanelFitsMinimumHeightAndScrolls()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    model->setEditing(true);
    const QSize minimumSize(Theme::NoteMinWidth + Theme::ShadowMargin * 2,
                            Theme::NoteMinHeight + Theme::ShadowMargin * 2);
    shell.setGeometry(QRect(60, 60, minimumSize.width(), minimumSize.height()));
    settle(30);

    QSignalSpy actionSpy(model, &NoteWindowViewModel::actionTriggered);
    QSignalSpy tableSpy(model, &NoteWindowViewModel::tableActionRequested);
    QObject *moreButton = findByObjectName(shell, QStringLiteral("noteToolMoreButton"));
    QVERIFY(clickItem(shell, moreButton));
    QVERIFY(model->moreMenuOpen());
    QVERIFY(itemVisible(shell, QStringLiteral("noteMorePanel")));

    auto *panel = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteMorePanel")));
    auto *toolBar = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteToolBar")));
    QVERIFY(panel && toolBar);
    const QPointF panelTop = panel->mapToScene(QPointF(0, 0));
    const QPointF panelBottom = panel->mapToScene(QPointF(panel->width(), panel->height()));
    const QPointF toolbarTop = toolBar->mapToScene(QPointF(0, 0));
    QVERIFY2(panelTop.y() >= 0, qPrintable(QString::number(panelTop.y())));
    QVERIFY2(panelBottom.y() <= toolbarTop.y() + 0.5,
             qPrintable(QString::number(panelBottom.y())));
    QVERIFY(panel->height() >= 140);

    // Every action remains reachable via scrolling at the minimum height.
    scrollMoreToBottom(shell);
    QObject *clearFormatEntry = nullptr;
    for (QObject *entry : findAllByObjectName(shell, QStringLiteral("noteMoreActionButton"))) {
        if (entry->property("actionId").toInt()
            == int(NoteWindowViewModel::Action::ClearFormat)) {
            clearFormatEntry = entry;
        }
    }
    QVERIFY(clearFormatEntry);
    QVERIFY(clickItem(shell, clearFormatEntry));
    QCOMPARE(actionSpy.last().first().toInt(),
             int(NoteWindowViewModel::Action::ClearFormat));
    QVERIFY(!model->moreMenuOpen());

    QVERIFY(clickItem(shell, moreButton));
    scrollMoreToBottom(shell);
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                               QStringLiteral("noteMoreTableInsertButton"))));
    QCOMPARE(tableSpy.count(), 1);
    QCOMPARE(tableSpy.first().first().toInt(), 0);

    verifyClean(shell);
}

void TestQmlNoteShell::toolTipsShowOnHoverAndHide()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    showShell(shell);

    auto tipBoxFor = [&](QObject *owner) -> QObject * {
        return owner ? findByObjectName(owner, QStringLiteral("noteToolTipBox")) : nullptr;
    };
    auto tipTextFor = [](QObject *owner, QObject *box) -> QString {
        if (!owner || !box)
            return QString();
        const QString expected = owner->property("toolTip").toString();
        const QList<QObject *> children = box->findChildren<QObject *>();
        for (QObject *child : children) {
            if (child->property("text").toString() == expected && !expected.isEmpty())
                return expected;
        }
        return QString();
    };

    QObject *pinButton = findByObjectName(shell, QStringLiteral("notePinButton"));
    QObject *pinTip = tipBoxFor(pinButton);
    QVERIFY(pinButton && pinTip);
    QVERIFY(!pinTip->property("visible").toBool());
    hoverItem(shell, pinButton);
    QTest::qWait(100);
    QVERIFY(!pinTip->property("visible").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(pinTip->property("visible").toBool(), 1200);
    QCOMPARE(tipTextFor(pinButton, pinTip), pinButton->property("toolTip").toString());
    QCOMPARE(pinButton->property("z").toReal(), 100.0);
    auto *pinBoxItem = qobject_cast<QQuickItem *>(pinTip);
    QVERIFY(pinBoxItem);
    const QPointF pinBoxLeft = pinBoxItem->mapToScene(QPointF(0, 0));
    const QPointF pinBoxRight = pinBoxItem->mapToScene(
        QPointF(pinBoxItem->width(), pinBoxItem->height()));
    QVERIFY(pinBoxLeft.x() >= 3.0);
    QVERIFY(pinBoxRight.x() <= shell.view()->width() - 3.0);
    unhover(shell);
    QTRY_VERIFY_WITH_TIMEOUT(!pinTip->property("visible").toBool(), 200);

    // Rightmost button tooltip is clamped inside the window bounds and elevated
    // above sibling top-bar items while shown.
    QObject *collapseButton = findByObjectName(shell, QStringLiteral("noteCollapseButton"));
    QObject *collapseTip = tipBoxFor(collapseButton);
    QVERIFY(collapseButton && collapseTip);
    hoverItem(shell, collapseButton);
    QTRY_VERIFY_WITH_TIMEOUT(collapseTip->property("visible").toBool(), 1200);
    auto *collapseBoxItem = qobject_cast<QQuickItem *>(collapseTip);
    QVERIFY(collapseBoxItem);
    const QPointF collapseLeft = collapseBoxItem->mapToScene(QPointF(0, 0));
    const QPointF collapseRight = collapseBoxItem->mapToScene(
        QPointF(collapseBoxItem->width(), collapseBoxItem->height()));
    QVERIFY2(collapseLeft.x() >= 3.0, qPrintable(QString::number(collapseLeft.x())));
    QVERIFY2(collapseRight.x() <= shell.view()->width() - 3.0,
             qPrintable(QString::number(collapseRight.x())));
    QCOMPARE(collapseButton->property("z").toReal(), 100.0);
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteTopBar"))->property("z").toReal(),
             30.0);
    unhover(shell);
    QTRY_VERIFY_WITH_TIMEOUT(!collapseTip->property("visible").toBool(), 200);

    QObject *dot = findAllByObjectName(shell, QStringLiteral("noteColorDot")).first();
    QObject *dotTip = tipBoxFor(dot);
    QVERIFY(dot && dotTip);
    hoverItem(shell, dot);
    QTRY_VERIFY_WITH_TIMEOUT(dotTip->property("visible").toBool(), 1200);
    QCOMPARE(tipTextFor(dot, dotTip), QStringLiteral("黄色"));
    unhover(shell);
    QTRY_VERIFY_WITH_TIMEOUT(!dotTip->property("visible").toBool(), 200);

    QObject *grip = findByObjectName(shell, QStringLiteral("noteDragGrip"));
    QObject *gripTip = tipBoxFor(grip);
    QVERIFY(grip && gripTip);
    hoverItem(shell, grip);
    QTRY_VERIFY_WITH_TIMEOUT(gripTip->property("visible").toBool(), 1200);
    QCOMPARE(tipTextFor(grip, gripTip), QStringLiteral("拖动便签"));
    unhover(shell);
    QTRY_VERIFY_WITH_TIMEOUT(!gripTip->property("visible").toBool(), 200);

    // Toolbar tooltips appear above the toolbar buttons.
    shell.model()->setEditing(true);
    settle();
    QObject *boldButton = findByObjectName(shell, QStringLiteral("noteToolBoldButton"));
    QObject *boldTip = tipBoxFor(boldButton);
    QVERIFY(boldButton && boldTip);
    hoverItem(shell, boldButton);
    QTRY_VERIFY_WITH_TIMEOUT(boldTip->property("visible").toBool(), 1200);
    QObject *boldTipRoot = findByObjectName(boldButton, QStringLiteral("noteToolTip"));
    QVERIFY(boldTipRoot && boldTipRoot->property("above").toBool());
    unhover(shell);
    QTRY_VERIFY_WITH_TIMEOUT(!boldTip->property("visible").toBool(), 200);

    verifyClean(shell);
}

void TestQmlNoteShell::panelsCloseOnOutsideClickAndAppearanceSignalOnce()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QSignalSpy appearanceSpy(&shell, &QmlNoteWindowShell::appearanceRequested);
    QObject *appearanceButton = findByObjectName(shell, QStringLiteral("noteAppearanceButton"));

    QVERIFY(clickItem(shell, appearanceButton));
    QVERIFY(model->appearanceOpen());
    QCOMPARE(appearanceSpy.count(), 1);
    // Closing by pressing the button again does not emit appearanceRequested.
    QVERIFY(clickItem(shell, appearanceButton));
    QVERIFY(!model->appearanceOpen());
    QCOMPARE(appearanceSpy.count(), 1);

    QVERIFY(clickItem(shell, appearanceButton));
    QVERIFY(model->appearanceOpen());
    QCOMPARE(appearanceSpy.count(), 2);
    // Click outside the panel in the editor area closes it.
    auto *slot = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("editorSlot")));
    QVERIFY(slot);
    const QPoint outside = slot->mapToScene(QPointF(10, 10)).toPoint();
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier, outside);
    settle();
    QVERIFY(!model->appearanceOpen());
    QCOMPARE(appearanceSpy.count(), 2);

    model->setEditing(true);
    settle();
    QObject *moreButton = findByObjectName(shell, QStringLiteral("noteToolMoreButton"));
    QVERIFY(clickItem(shell, moreButton));
    QVERIFY(model->moreMenuOpen());
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier, outside);
    settle();
    QVERIFY(!model->moreMenuOpen());

    // Critical wide threshold: content width 522 must still hide wide controls,
    // while 524 reveals them without overlapping the save-state label.
    const int shadow = Theme::ShadowMargin;
    shell.setGeometry(QRect(20, 20, 522 + shadow * 2, 520));
    settle(30);
    auto *criticalToolBar = findByObjectName(shell, QStringLiteral("noteToolBar"));
    QVERIFY(criticalToolBar);
    QCOMPARE(criticalToolBar->property("wide").toBool(), false);
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolClearFormatButton")));

    shell.setGeometry(QRect(20, 20, 524 + shadow * 2, 520));
    settle(30);
    QCOMPARE(criticalToolBar->property("wide").toBool(), true);
    QVERIFY(itemVisible(shell, QStringLiteral("noteToolClearFormatButton")));
    auto *moreItem = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteToolMoreButton")));
    auto *saveLabel = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteToolSaveState")));
    QVERIFY(moreItem && saveLabel);
    const QPointF moreRight =
        moreItem->mapToScene(QPointF(moreItem->width(), moreItem->height() / 2.0));
    const QPointF saveLeft =
        saveLabel->mapToScene(QPointF(0, saveLabel->height() / 2.0));
    QVERIFY2(moreRight.x() <= saveLeft.x() + 0.5,
             qPrintable(QStringLiteral("moreRight=%1 saveLeft=%2")
                            .arg(moreRight.x()).arg(saveLeft.x())));

    verifyClean(shell);
}

void TestQmlNoteShell::hideFlushesPendingGeometrySave()
{
    Note note = makeNote(QStringLiteral("hide-flush"));
    QmlNoteWindowShell shell(note);
    showShell(shell);
    int saveCount = 0;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &saved) {
                         ++saveCount;
                         lastSaved = saved;
                     });

    const QRect target(90, 80, 540, 480);
    shell.setGeometry(target);
    // The 400ms geometry debounce timer is still pending; hidding must flush it.
    shell.hide();
    settle();
    QVERIFY(saveCount >= 1);
    QCOMPARE(lastSaved.geometry, target);
    QVERIFY(!shell.isVisible());
    verifyClean(shell);
}

void TestQmlNoteShell::dragSnapsToScreenEdges()
{
    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    const QRect available = screen->availableGeometry();

    Note note = makeNote(QStringLiteral("snap-note"));
    QmlNoteWindowShell shell(note);
    showShell(shell);
    const QSize size(Theme::NoteDefaultWidth, Theme::NoteDefaultHeight);
    const int margin = Theme::ShadowMargin;
    const QPoint startPos(available.left() + 100, available.top() + 100);
    shell.setGeometry(QRect(startPos, size));
    settle();

    QSignalSpy dragSpy(&shell, &QmlNoteWindowShell::dragFinished);
    const QPoint local(220, 44);
    const QPoint global = startPos + local;
    // Move visually within 20px of the left available edge; old snapToEdges
    // aligns the visible card with the screen edge (window x = -ShadowMargin).
    const int targetX = available.left() + 5;
    const QPoint delta(targetX - startPos.x(), 0);
    sendMouse(shell.view(), QEvent::MouseButtonPress, local, global,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseMove, local + delta, global + delta,
              Qt::NoButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseButtonRelease, local + delta, global + delta,
              Qt::LeftButton, Qt::NoButton);
    settle(30);

    QCOMPARE(shell.view()->x(), available.left() - margin);
    QCOMPARE(shell.view()->y(), startPos.y());
    QCOMPARE(shell.geometry(),
             QRect(QPoint(available.left() - margin, startPos.y()), size));
    QCOMPARE(shell.model()->geometry(), shell.geometry());
    QCOMPARE(dragSpy.count(), 1);
    QCOMPARE(dragSpy.first().at(1).toPoint(), global + delta);
    verifyClean(shell);
}

void TestQmlNoteShell::layoutVersionPreservedForLegacyNote()
{
    Note legacy = makeNote(QStringLiteral("legacy-note"));
    legacy.layoutVersion = 1;
    // Legacy quote paragraph uses left margin 16; the editor's legacy
    // migration maps it to the current QuoteLeftMargin of 10.
    legacy.contentHtml = QStringLiteral("<p style=\"margin-left:16px\">legacy quote</p>");
    legacy.plainText = QStringLiteral("legacy quote");

    QmlNoteWindowShell shell(legacy);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QCOMPARE(model->layoutVersion(), 1);
    Note snapshot = shell.snapshot();
    QCOMPARE(snapshot.layoutVersion, 2);
    // Snapshot output is upgraded without mutating the in-memory original flag.
    QCOMPARE(model->layoutVersion(), 1);

    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    QVERIFY(editor->document() && editor->document()->firstBlock().isValid());
    // The legacy layout flag was applied before loadHtml so migration ran.
    QVERIFY(std::abs(editor->document()->firstBlock().blockFormat().leftMargin() - 10.0)
            < 0.5);
    QVERIFY(editor->toPlainText().contains(QStringLiteral("legacy quote")));
    QCOMPARE(model->layoutVersion(), 1);
    // The migrated HTML was flushed back to the model, so a v2 snapshot never
    // pairs upgraded layoutVersion with unmigrated legacy content.
    const Note migratedSnapshot = shell.snapshot();
    QCOMPARE(migratedSnapshot.layoutVersion, 2);
    QCOMPARE(migratedSnapshot.contentHtml, editor->noteHtml());
    QCOMPARE(model->contentHtml(), editor->noteHtml());
    QVERIFY(migratedSnapshot.contentHtml.contains(QStringLiteral("margin-left:10")));
    QVERIFY(migratedSnapshot.contentHtml != legacy.contentHtml);

    // setNote also preserves the incoming original layoutVersion for reload
    // and writes the migrated content back to the model snapshot.
    Note legacyAgain = legacy;
    shell.setNote(legacyAgain);
    settle();
    QCOMPARE(model->layoutVersion(), 1);
    const Note reloadedSnapshot = shell.snapshot();
    QCOMPARE(reloadedSnapshot.layoutVersion, 2);
    QCOMPARE(reloadedSnapshot.contentHtml, editor->noteHtml());
    QCOMPARE(model->contentHtml(), editor->noteHtml());

    verifyClean(shell);
}

void TestQmlNoteShell::placeholderReadOnlyAndEditingFocus()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QObject *placeholder = findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"));
    QVERIFY(placeholder);
    QCOMPARE(placeholder->property("readOnly").toBool(), true);

    const QString html = model->contentHtml();
    const QString plain = model->plainText();
    model->setEditing(true);
    settle(20);
    QCOMPARE(placeholder->property("readOnly").toBool(), true);
    QTRY_VERIFY_WITH_TIMEOUT(qobject_cast<QQuickItem *>(placeholder)->hasActiveFocus(),
                             500);
    typeTextIntoView(shell.view(), QStringLiteral("typed text"));
    settle();
    QCOMPARE(model->plainText(), plain);
    QCOMPARE(model->contentHtml(), html);
    QCOMPARE(shell.snapshot().plainText, plain);
    QCOMPARE(shell.snapshot().contentHtml, html);

    model->setEditing(false);
    settle();
    QCOMPARE(placeholder->property("readOnly").toBool(), true);
    verifyClean(shell);
}

void TestQmlNoteShell::reminderPopupSetsClearsDismisses()
{
    Note note = makeNote(QStringLiteral("reminder-note"));
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);

    QSignalSpy reminderChangedSpy(&shell, &QmlNoteWindowShell::reminderChanged);
    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });

    shell.showReminderPopup();
    settle();
    QmlReminderPopup *popup = shell.reminderPopup();
    QVERIFY(popup);
    QVERIFY(popup->loadErrors().isEmpty());
    QVERIFY(popup->view() && popup->view()->isVisible());
    const QRect anchor = shell.geometry();
    QCOMPARE(popup->view()->geometry(),
             QRect(anchor.x() + anchor.width() - 16 - 360,
                   anchor.y() + Theme::TopBarHeight + 4, 360, 204));
    QCOMPARE(popup->view()->transientParent(), shell.view());

    const QDateTime target(QDate::currentDate().addDays(2), QTime(10, 30));
    popup->setReminder(target);
    popup->confirm();
    settle();
    QCOMPARE(model->reminderAt(), target);
    QVERIFY(model->reminderActive());
    QVERIFY(!model->reminderFired());
    QCOMPARE(reminderChangedSpy.count(), 1);
    QCOMPARE(reminderChangedSpy.first().at(0).toString(), QStringLiteral("reminder-note"));
    QCOMPARE(reminderChangedSpy.first().at(1).toDateTime(), target);
    QVERIFY(saveCount >= 1);
    QVERIFY(!popup->view()->isVisible());
    QVERIFY(itemVisible(shell, QStringLiteral("noteReminderLabel")));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteReminderButton"))
                 ->property("toolTip").toString(), QStringLiteral("修改提醒"));

    shell.showReminderPopup();
    settle();
    QVERIFY(popup->view()->isVisible());
    popup->clearReminder();
    settle();
    QCOMPARE(reminderChangedSpy.count(), 2);
    QVERIFY(!reminderChangedSpy.at(1).at(1).toDateTime().isValid());
    QVERIFY(!model->reminderActive());
    QVERIFY(!popup->view()->isVisible());
    QVERIFY(!itemVisible(shell, QStringLiteral("noteReminderLabel")));
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteReminderButton"))
                 ->property("toolTip").toString(), QStringLiteral("设置提醒"));

    // Escape dismisses the popup without modifying the reminder.
    shell.showReminderPopup();
    settle();
    QVERIFY(popup->view()->isVisible());
    QSignalSpy dismissedSpy(popup, &QmlReminderPopup::dismissed);
    QTest::keyClick(popup->view(), Qt::Key_Escape);
    settle();
    QCOMPARE(dismissedSpy.count(), 1);
    QVERIFY(!popup->view()->isVisible());
    QCOMPARE(reminderChangedSpy.count(), 2);

    // Hiding the note also hides a visible reminder popup.
    shell.showReminderPopup();
    settle();
    QVERIFY(popup->view()->isVisible());
    shell.hide();
    settle();
    QVERIFY(!popup->view()->isVisible());
    verifyClean(shell);
}

void TestQmlNoteShell::installEditorContractAndWiring()
{
    Note note = makeNote(QStringLiteral("wired-note"));
    note.contentHtml = QStringLiteral("<p>Initial <b>bold</b></p>");
    note.plainText = QStringLiteral("Initial bold");
    note.color = NoteColor::Yellow;
    note.fontFamily = QStringLiteral("WenQuanYi Micro Hei");
    note.fontPointSize = 13;

    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QObject *placeholder = findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"));
    QObject *slot = findByObjectName(shell, QStringLiteral("editorSlot"));
    auto *slotItem = qobject_cast<QQuickItem *>(slot);
    QVERIFY(placeholder && slotItem);

    // Unsupported objects are rejected and leave the read-only placeholder.
    QObject unsupported;
    QVERIFY(!shell.installEditor(&unsupported));
    QVERIFY(!shell.editor());
    QVERIFY(qobject_cast<QQuickItem *>(placeholder)->isVisible());

    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    QCOMPARE(shell.editor(), editor);
    settle();
    QCOMPARE(editor->parentItem(), slotItem);
    QCOMPARE(editor->width(), slotItem->width());
    QCOMPARE(editor->height(), slotItem->height());
    QVERIFY(editor->isVisible());
    QVERIFY(!qobject_cast<QQuickItem *>(placeholder)->isVisible());

    // Document, palette, typography and layout are synchronized on install.
    QVERIFY(editor->noteHtml().contains(QStringLiteral("Initial")));
    QVERIFY(editor->toPlainText().contains(QStringLiteral("Initial bold")));
    QCOMPARE(editor->noteColorIndex(), model->colorIndex());
    QCOMPARE(editor->customColor(), model->customColor());
    QCOMPARE(editor->baseFontPointSize(), 13);
    QVERIFY(editor->document()->defaultFont().families().contains(note.fontFamily));
    QVERIFY(!editor->paintBackground());
    QVERIFY(!editor->isEditing());

    // Model palette/font updates propagate to the injected editor.
    model->selectColor(2);
    settle();
    QCOMPARE(editor->noteColorIndex(), 2);
    QCOMPARE(editor->customColor(), QString());
    model->setCustomColor(QStringLiteral("#123456"));
    settle();
    QCOMPARE(editor->customColor(), QStringLiteral("#123456"));
    model->setFontPointSize(15);
    settle();
    QCOMPARE(editor->baseFontPointSize(), 15);
    model->setDefaultFontFamily(QStringLiteral("Noto Sans CJK SC"));
    model->setFontFamily(QStringLiteral("Source Han Sans SC"));
    settle();
    QVERIFY(editor->document()->defaultFont().families().contains(
        QStringLiteral("Source Han Sans SC")));

    // Entering edit mode focuses the injected editor.
    model->setEditing(true);
    settle(20);
    QVERIFY(editor->isEditing());
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    // Editor format state flows back into the model.
    editor->toggleBold();
    settle();
    QCOMPARE(model->formatBold(), editor->bold());
    QObject *boldButton = findByObjectName(shell, QStringLiteral("noteToolBoldButton"));
    const bool boldBefore = model->formatBold();
    QVERIFY(clickItem(shell, boldButton));
    QCOMPARE(model->formatBold(), !boldBefore);
    QCOMPARE(editor->bold(), !boldBefore);
    QVERIFY(editor->hasActiveFocus());

    // Toolbar/table/alignment/highlight/text-color requests are forwarded to
    // both host signals and the injected editor.
    QSignalSpy actionSpy(&shell, &QmlNoteWindowShell::actionTriggered);
    QSignalSpy insertSpy(&shell, &QmlNoteWindowShell::insertMenuRequested);
    QSignalSpy tableSpy(&shell, &QmlNoteWindowShell::tableActionRequested);
    QSignalSpy alignSpy(&shell, &QmlNoteWindowShell::alignmentRequested);
    QSignalSpy highlightSpy(&shell, &QmlNoteWindowShell::highlightRequested);
    QSignalSpy textColorSpy(&shell, &QmlNoteWindowShell::textColorRequested);
    QSignalSpy imageSpy(&shell, &QmlNoteWindowShell::imageInsertRequested);
    QSignalSpy linkSpy(&shell, &QmlNoteWindowShell::linkInsertRequested);

    model->requestInsertMenu();
    settle();
    QCOMPARE(insertSpy.count(), 1);
    QVERIFY(editor->isSlashMenuVisible());
    editor->closeSlashMenu();
    settle();

    model->requestTableAction(0);
    settle();
    QCOMPARE(tableSpy.count(), 1);
    QVERIFY(editor->inTable());
    QCOMPARE(model->inTable(), true);

    model->requestAlignment(int(Qt::AlignHCenter));
    settle();
    QCOMPARE(alignSpy.count(), 1);
    QCOMPARE(alignSpy.first().first().toInt(), int(Qt::AlignHCenter));
    QCOMPARE(editor->textAlignment(), Qt::AlignHCenter);

    model->requestHighlight(QColor(QStringLiteral("#FFE58A")));
    settle();
    QCOMPARE(highlightSpy.count(), 1);
    QCOMPARE(highlightSpy.first().first().value<QColor>(), QColor(QStringLiteral("#FFE58A")));
    model->requestTextColor(QColor(QStringLiteral("#A3273A")));
    settle();
    QCOMPARE(textColorSpy.count(), 1);
    QCOMPARE(editor->currentCharFormat().foreground().color(),
             QColor(QStringLiteral("#A3273A")));

    model->triggerAction(int(NoteWindowViewModel::Action::Image));
    settle();
    QCOMPARE(actionSpy.count(), 1);
    QCOMPARE(imageSpy.count(), 1);
    model->triggerAction(int(NoteWindowViewModel::Action::Link));
    settle();
    QCOMPARE(linkSpy.count(), 1);
    QCOMPARE(actionSpy.count(), 2);

    // Editor content changes update the model snapshot and trigger a debounced save.
    int saveCount = 0;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &saved) {
                         ++saveCount;
                         lastSaved = saved;
                     });
    const int endPosition = editor->document()->characterCount() - 1;
    editor->setCursorPosition(endPosition);
    editor->insertPlainText(QStringLiteral(" Changed in editor"));
    settle();
    QVERIFY(model->plainText().contains(QStringLiteral("Changed in editor")));
    QVERIFY(model->contentHtml().contains(QStringLiteral("Changed in editor")));
    QCOMPARE(model->saveState(), QStringLiteral("保存中"));
    QTRY_VERIFY_WITH_TIMEOUT(saveCount >= 1, 1400);
    QVERIFY(lastSaved.plainText.contains(QStringLiteral("Changed in editor")));
    QVERIFY(lastSaved.contentHtml.contains(QStringLiteral("Changed in editor")));
    QCOMPARE(lastSaved.layoutVersion, 2);

    // Local image savers hook the editor's image signals.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString pastedPath = directory.filePath(QStringLiteral("pasted.png"));
    bool imageSaverCalled = false;
    shell.setImageSaver([&](const QImage &image) {
        imageSaverCalled = true;
        return image.save(pastedPath) ? pastedPath : QString();
    });
    QImage pasted(12, 12, QImage::Format_ARGB32);
    pasted.fill(Qt::red);
    QVERIFY(QMetaObject::invokeMethod(editor, "imagePasted",
                                      Q_ARG(QImage, pasted)));
    settle();
    QVERIFY(imageSaverCalled);
    QVERIFY(QFile::exists(pastedPath));
    QVERIFY(editor->noteHtml().contains(QStringLiteral("<img")));

    const QString sourcePath = directory.filePath(QStringLiteral("source.png"));
    QVERIFY(pasted.save(sourcePath));
    const QString savedPath = directory.filePath(QStringLiteral("saved.png"));
    QVERIFY(pasted.save(savedPath));
    bool fileSaverCalled = false;
    shell.setAttachmentFileSaver([&](const QString &path) {
        fileSaverCalled = (path == sourcePath);
        return savedPath;
    });
    QVERIFY(QMetaObject::invokeMethod(editor, "imageFileRequested",
                                      Q_ARG(QString, sourcePath)));
    settle();
    QVERIFY(fileSaverCalled);
    QVERIFY(editor->noteHtml().contains(savedPath));
    QVERIFY(model->contentHtml().contains(QStringLiteral("<img")));

    // AI popup and shortcut wiring. Missing config produces a controlled error
    // without network access, proving the controller/popup path is connected.
    QmlAiResultPopup *popup = shell.aiPopup();
    QVERIFY(popup);
    QVERIFY(popup->loadErrors().isEmpty());
    shell.setAiShortcuts(QKeySequence(QStringLiteral("Ctrl+Alt+T")),
                         QKeySequence(QStringLiteral("Ctrl+Alt+E")));
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    editor->setCursorPosition(0);
    QTextCursor clearSelection = editor->textCursor();
    clearSelection.clearSelection();
    editor->setTextCursor(clearSelection);
    QTest::keyClick(shell.view(), Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
    settle();
    QVERIFY(popup->isVisible());
    QCOMPARE(popup->title(), QStringLiteral("AI 助手"));
    QVERIFY(popup->contentText().contains(QStringLiteral("请先选中")));
    popup->requestCancel();
    settle();
    QVERIFY(!popup->isVisible());

    AiController controller;
    controller.setOpenCodeConfigPath(directory.filePath(QStringLiteral("missing.json")));
    controller.setSelectionStorePath(directory.filePath(QStringLiteral("selection.json")));
    shell.setAiController(&controller);
    QTextCursor selectAll = editor->textCursor();
    selectAll.setPosition(0);
    selectAll.setPosition(7, QTextCursor::KeepAnchor);
    editor->setTextCursor(selectAll);
    QTest::keyClick(shell.view(), Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
    settle();
    QVERIFY(popup->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(!popup->isLoading(), 1000);
    QVERIFY(!popup->contentText().isEmpty());
    popup->requestCancel();
    settle();
    QVERIFY(!popup->isVisible());

    // Uninstalling restores the placeholder; ownership stays with the window.
    QVERIFY(shell.installEditor(nullptr));
    settle();
    QVERIFY(!shell.editor());
    QVERIFY(qobject_cast<QQuickItem *>(placeholder)->isVisible());
    verifyClean(shell);
}

void TestQmlNoteShell::escapeForwardedToInjectedEditorFirst()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);

    // In view mode the read-only editor does not consume Escape; it bubbles to
    // the note and collapses the note as before.
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QVERIFY(!model->editing());
    QCOMPARE(collapseSpy.count(), 1);
    collapseSpy.clear();

    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    // Slash menu open: Escape closes the slash menu and must not collapse.
    editor->openInsertMenu();
    settle();
    QVERIFY(editor->isSlashMenuVisible());
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QVERIFY(!editor->isSlashMenuVisible());
    QCOMPARE(collapseSpy.count(), 0);
    QVERIFY(model->editing());

    // Normal editing Escape exits edit mode (via editor editFinished), not preempted.
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QVERIFY(!model->editing());
    QCOMPARE(collapseSpy.count(), 1);

    // A consuming editor (as used by IME/find overlays) receives Escape first.
    QmlNoteWindowShell consumingShell(makeNote(QStringLiteral("consume-note")));
    showShell(consumingShell);
    auto *consuming = new ConsumingEditor;
    QVERIFY(consumingShell.installEditor(consuming));
    settle();
    consumingShell.model()->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(consuming->hasActiveFocus(), 500);
    QSignalSpy consumingCollapseSpy(&consumingShell,
                                    &QmlNoteWindowShell::collapseRequested);
    QTest::keyClick(consumingShell.view(), Qt::Key_Escape);
    settle();
    QCOMPARE(consuming->escapeCount, 1);
    QVERIFY(consuming->consumedEscape);
    QCOMPARE(consumingCollapseSpy.count(), 0);
    QVERIFY(consumingShell.model()->editing());

    verifyClean(shell);
    verifyClean(consumingShell);
}

void TestQmlNoteShell::popupFocusKeepsNoteActive()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    shell.view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    model->setEditing(true);
    settle(20);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });

    // Focus transfer to the reminder popup must keep the note active/editing.
    shell.showReminderPopup();
    settle();
    QmlReminderPopup *reminder = shell.reminderPopup();
    QVERIFY(reminder && reminder->view()->isVisible());
    reminder->view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == reminder->view(), 1000);
    settle();
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    QCOMPARE(saveCount, 0);
    reminder->dismiss();
    settle(30);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    QCOMPARE(saveCount, 0);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    // Focus transfer to the AI popup must also keep the note active/editing.
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    editor->setCursorPosition(0);
    QTextCursor emptySelection = editor->textCursor();
    emptySelection.clearSelection();
    editor->setTextCursor(emptySelection);
    QTest::keyClick(shell.view(), Qt::Key_4, Qt::AltModifier);
    settle();
    QmlAiResultPopup *ai = shell.aiPopup();
    QVERIFY(ai && ai->isVisible());
    if (QGuiApplication::focusWindow() != ai->view())
        ai->view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == ai->view(), 1000);
    settle();
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    QCOMPARE(saveCount, 0);
    ai->requestCancel();
    settle(30);
    QVERIFY(!ai->isVisible());
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    QCOMPARE(saveCount, 0);
    verifyClean(shell);
}

void TestQmlNoteShell::deactivateHideAndCloseCleanupPopups()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();

    auto showAiHint = [&] {
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle(5);
        QTest::keyClick(shell.view(), Qt::Key_4, Qt::AltModifier);
        settle();
    };
    showAiHint();
    QmlAiResultPopup *ai = shell.aiPopup();
    QVERIFY(ai && ai->isVisible());
    shell.showReminderPopup();
    settle();
    QmlReminderPopup *reminder = shell.reminderPopup();
    QVERIFY(reminder && reminder->view()->isVisible());

    // hide() cancels/hides both transient popups and exits editing.
    shell.hide();
    settle();
    QVERIFY(!ai->isVisible());
    QVERIFY(!reminder->view()->isVisible());
    QVERIFY(!model->active());
    QVERIFY(!model->editing());

    // Deactivation to another application also cleans both popups and must not
    // steal focus back from that application.
    showShell(shell);
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    showAiHint();
    QVERIFY(ai->isVisible());
    shell.showReminderPopup();
    settle();
    QVERIFY(reminder->view()->isVisible());

    QWindow other;
    other.setTitle(QStringLiteral("other-window"));
    other.resize(160, 120);
    other.show();
    other.requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == &other, 1000);
    settle(30);
    QVERIFY(!ai->isVisible());
    QVERIFY(!reminder->view()->isVisible());
    QVERIFY(!model->active());
    QVERIFY(!model->editing());
    QCOMPARE(QGuiApplication::focusWindow(), &other);
    other.close();
    settle();

    // Closing the AI popup window clears the transient popup as well and
    // preserves active/editing/chrome state.
    showShell(shell);
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    showAiHint();
    QVERIFY(ai->isVisible());
    ai->view()->close();
    settle(30);
    QVERIFY(!ai->isVisible());
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    verifyClean(shell);
}

void TestQmlNoteShell::reminderPopupWindowCloseRestoresFocus()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    const QDateTime target(QDate::currentDate(), QTime(18, 45));
    shell.setReminder(target, false);
    QVERIFY(model->reminderActive());

    model->setEditing(true);
    settle(20);
    shell.showReminderPopup();
    settle();
    QmlReminderPopup *popup = shell.reminderPopup();
    QVERIFY(popup && popup->view()->isVisible());
    QSignalSpy dismissedSpy(popup, &QmlReminderPopup::dismissed);

    popup->view()->close();
    settle(30);
    QCOMPARE(dismissedSpy.count(), 1);
    QVERIFY(!popup->view()->isVisible());
    QCOMPARE(model->reminderAt(), target);
    QVERIFY(model->reminderActive());
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteReminderButton"))
                 ->property("checked").toBool(), true);
    QCOMPARE(findByObjectName(shell, QStringLiteral("noteReminderButton"))
                 ->property("toolTip").toString(), QStringLiteral("修改提醒"));
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    QVERIFY(model->toolBarVisible());
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    verifyClean(shell);
}

void TestQmlNoteShell::editorOwnershipReplacementUninstallAndExternalDelete()
{
    QmlNoteWindowShell shell(makeNote());
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    auto *slotItem = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("editorSlot")));
    QObject *placeholder = findByObjectName(shell, QStringLiteral("noteEditorPlaceholder"));
    QVERIFY(slotItem && placeholder);

    auto countEditors = [slotItem] {
        int count = 0;
        for (QQuickItem *child : slotItem->childItems()) {
            if (qobject_cast<NoteEditorItem *>(child))
                ++count;
        }
        return count;
    };

    QPointer<NoteEditorItem> first = new NoteEditorItem;
    QVERIFY(shell.installEditor(first));
    settle();
    QCOMPARE(shell.editor(), first.data());
    QCOMPARE(countEditors(), 1);
    // Reinstalling the same editor is idempotent and does not create children.
    QVERIFY(shell.installEditor(first));
    QCOMPARE(countEditors(), 1);

    // Replacing deletes the previous shell-owned editor and leaves one child.
    QPointer<NoteEditorItem> second = new NoteEditorItem;
    QVERIFY(shell.installEditor(second));
    settle();
    QVERIFY(first.isNull());
    QVERIFY(!second.isNull());
    QCOMPARE(shell.editor(), second.data());
    QCOMPARE(countEditors(), 1);

    // Uninstalling deletes the owned editor and restores the placeholder.
    QVERIFY(shell.installEditor(nullptr));
    settle();
    QVERIFY(second.isNull());
    QVERIFY(!shell.editor());
    QVERIFY(qobject_cast<QQuickItem *>(placeholder)->isVisible());
    QCOMPARE(countEditors(), 0);

    // External deletion (contract violation) is handled defensively: the
    // pointer is cleared and the placeholder restored without dangling access.
    QPointer<NoteEditorItem> third = new NoteEditorItem;
    QVERIFY(shell.installEditor(third));
    settle();
    delete third.data();
    settle();
    QVERIFY(third.isNull());
    QVERIFY(!shell.editor());
    QVERIFY(qobject_cast<QQuickItem *>(placeholder)->isVisible());
    QCOMPARE(countEditors(), 0);
    QVERIFY(shell.installEditor(new NoteEditorItem));
    settle();
    QCOMPARE(countEditors(), 1);

    // Shell destruction deletes its installed editor safely.
    QPointer<NoteEditorItem> scopedEditor;
    {
        QmlNoteWindowShell inner(makeNote(QStringLiteral("inner")));
        inner.show();
        settle();
        scopedEditor = new NoteEditorItem;
        QVERIFY(inner.installEditor(scopedEditor));
        settle();
        QVERIFY(!scopedEditor.isNull());
    }
    QVERIFY(scopedEditor.isNull());

    // Editing/focus state survives the ownership transitions cleanly.
    model->setEditing(true);
    settle();
    verifyClean(shell);
}

void TestQmlNoteShell::escapeClosesPanelsBeforeEditor()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);
    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);

    // Editing + more panel open + editor focused: Escape closes the panel.
    model->toggleMoreMenu();
    QVERIFY(model->moreMenuOpen());
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QVERIFY(!model->moreMenuOpen());
    QVERIFY(model->editing());
    QCOMPARE(collapseSpy.count(), 0);
    QVERIFY(editor->hasActiveFocus());

    // Editing + appearance panel open + editor focused: Escape closes panel.
    model->requestAppearance();
    QVERIFY(model->appearanceOpen());
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QVERIFY(!model->appearanceOpen());
    QVERIFY(model->editing());
    QCOMPARE(collapseSpy.count(), 0);
    QVERIFY(editor->hasActiveFocus());

    // With no panel open, the editor now gets Escape (editFinished -> collapse).
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle();
    QVERIFY(!model->editing());
    QCOMPARE(collapseSpy.count(), 1);
    verifyClean(shell);
}

void TestQmlNoteShell::injectedEditorScrollBarTracksContentAndScroll()
{
    Note note = makeNote();
    note.plainText = QStringLiteral("short");
    note.contentHtml = QStringLiteral("<p>short</p>");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QObject *barObject = findByObjectName(shell, QStringLiteral("noteEditorScrollBar"));
    auto *bar = qobject_cast<QQuickItem *>(barObject);
    auto *slot = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("editorSlot")));
    QVERIFY(bar && slot);
    QVERIFY(editor->contentHeight() <= editor->height() + 1.0);
    QVERIFY(editor->maxContentY() <= 0.5);
    QVERIFY(!bar->isVisible());

    QStringList lines;
    for (int i = 0; i < 60; ++i)
        lines.append(QStringLiteral("<p>Line %1</p>").arg(i));
    editor->loadHtml(lines.join(QString()));
    settle(30);
    QVERIFY(editor->contentHeight() > editor->height() + 20.0);
    QVERIFY(editor->maxContentY() > 20.0);
    QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), 500);
    const qreal thumbHeight = bar->height();
    const qreal topY = bar->y();
    QVERIFY(thumbHeight >= 20.0);
    QVERIFY(thumbHeight < slot->height());
    QVERIFY(std::abs(topY) < 1.0);

    // Scrolling the injected editor moves the thumb and reaches the bottom.
    editor->setContentY(editor->maxContentY());
    settle(20);
    QVERIFY(bar->y() > topY + 10.0);
    QVERIFY(bar->y() + bar->height() <= slot->height() + 1.0);
    editor->setContentY(0);
    settle(20);
    QVERIFY(std::abs(bar->y() - topY) < 1.0);

    // Chrome visibility still gates the scrollbar.
    model->setChromeVisible(false);
    settle();
    QVERIFY(!bar->isVisible());
    model->setChromeVisible(true);
    settle();
    QVERIFY(bar->isVisible());

    verifyClean(shell);
}

void TestQmlNoteShell::popupActionsKeepEditingWithoutManualActivate()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    // Drain the initial show/geometry debounce so only popup-driven saves are
    // counted below.
    shell.flushSave();
    settle();

    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });
    auto editingPreserved = [&] {
        return model->active() && model->editing() && model->chromeVisible()
            && model->toolBarVisible() && itemVisible(shell, QStringLiteral("noteToolBar"));
    };

    // Reminder confirm via the real set button.
    saveCount = 0;
    shell.showReminderPopup();
    settle();
    QmlReminderPopup *reminder = shell.reminderPopup();
    QVERIFY(reminder && reminder->view()->isVisible());
    QVERIFY(editingPreserved());
    QObject *setButton = findByObjectName(reminder->view()->rootObject(),
                                          QStringLiteral("reminderSetButton"));
    QVERIFY(setButton);
    QVERIFY(clickQuickItem(reminder->view(), setButton));
    settle(30);
    QVERIFY(!reminder->view()->isVisible());
    QVERIFY(model->reminderActive());
    QCOMPARE(saveCount, 1); // only the reminder model write, no deactivation save
    QVERIFY(editingPreserved());
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    // Reminder clear via the real clear button.
    saveCount = 0;
    shell.showReminderPopup();
    settle();
    QVERIFY(reminder->view()->isVisible());
    QObject *clearButton = findByObjectName(reminder->view()->rootObject(),
                                            QStringLiteral("reminderClearButton"));
    QVERIFY(clearButton);
    QVERIFY(clickQuickItem(reminder->view(), clearButton));
    settle(30);
    QVERIFY(!reminder->view()->isVisible());
    QVERIFY(!model->reminderActive());
    QCOMPARE(saveCount, 1);
    QVERIFY(editingPreserved());
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    // Reminder close button (dismiss, no model write / no save).
    saveCount = 0;
    shell.showReminderPopup();
    settle();
    QVERIFY(reminder->view()->isVisible());
    QObject *closeButton = findByObjectName(reminder->view()->rootObject(),
                                            QStringLiteral("reminderCloseButton"));
    QVERIFY(closeButton);
    QVERIFY(clickQuickItem(reminder->view(), closeButton));
    settle(30);
    QVERIFY(!reminder->view()->isVisible());
    QCOMPARE(saveCount, 0);
    QVERIFY(editingPreserved());
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    // Reminder WM Close.
    saveCount = 0;
    shell.showReminderPopup();
    settle();
    QVERIFY(reminder->view()->isVisible());
    QSignalSpy dismissedSpy(reminder, &QmlReminderPopup::dismissed);
    reminder->view()->close();
    settle(30);
    QCOMPARE(dismissedSpy.count(), 1);
    QVERIFY(!reminder->view()->isVisible());
    QCOMPARE(saveCount, 0);
    QVERIFY(editingPreserved());
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    // AI popup cancel via the real cancel button.
    auto showAiHint = [&] {
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle(5);
        QTest::keyClick(shell.view(), Qt::Key_4, Qt::AltModifier);
        settle();
    };
    saveCount = 0;
    showAiHint();
    QmlAiResultPopup *ai = shell.aiPopup();
    QVERIFY(ai && ai->isVisible());
    QVERIFY(editingPreserved());
    QObject *cancelButton = findByObjectName(ai->view()->rootObject(),
                                             QStringLiteral("aiCancelButton"));
    QVERIFY(cancelButton);
    QVERIFY(clickQuickItem(ai->view(), cancelButton));
    settle(30);
    QVERIFY(!ai->isVisible());
    QCOMPARE(saveCount, 0);
    QVERIFY(editingPreserved());
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    // AI popup WM Close.
    saveCount = 0;
    showAiHint();
    QVERIFY(ai->isVisible());
    ai->view()->close();
    settle(30);
    QVERIFY(!ai->isVisible());
    QCOMPARE(saveCount, 0);
    QVERIFY(editingPreserved());
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    // After popup close restored editing, a real focus switch to another
    // visible external window still deactivates and persists.
    const int savesBeforeExternal = saveCount;
    QWindow external;
    external.setTitle(QStringLiteral("external-after-popup"));
    external.resize(160, 120);
    external.show();
    external.requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == &external, 1000);
    settle(30);
    QVERIFY(!model->active());
    QVERIFY(!model->editing());
    QVERIFY(!model->chromeVisible());
    QVERIFY(saveCount >= savesBeforeExternal + 1);
    QCOMPARE(QGuiApplication::focusWindow(), &external);
    external.close();
    settle();

    verifyClean(shell);
}

void TestQmlNoteShell::hiddenPopupFocusTransitionKeepsEditing()
{
    Note note = makeNote();
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    shell.flushSave();
    settle();

    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });
    auto editingPreserved = [&] {
        return model->active() && model->editing() && model->chromeVisible()
            && model->toolBarVisible() && itemVisible(shell, QStringLiteral("noteToolBar"));
    };

    // Hidden own-popup focus pointer: focus moves to the popup, then the popup
    // is hidden without dismissing. The pointer may still reference the hidden
    // own popup; the closing-popup guard must keep editing/active.
    shell.showReminderPopup();
    settle();
    QmlReminderPopup *reminder = shell.reminderPopup();
    QVERIFY(reminder && reminder->view()->isVisible());
    reminder->view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == reminder->view(), 1000);
    settle();
    QVERIFY(editingPreserved());
    reminder->view()->hide();
    settle(30);
    QVERIFY(!reminder->view()->isVisible());
    QCOMPARE(QGuiApplication::focusWindow(), reminder->view());
    shell.handleWindowFocusChanged();
    settle(30);
    QVERIFY(editingPreserved());
    QCOMPARE(saveCount, 0);

    // Popup confirm without manual requestActivate: the short pending-focus
    // grace keeps editing through the async restore transition.
    shell.showReminderPopup();
    settle();
    QVERIFY(reminder->view()->isVisible());
    reminder->setReminder(QDateTime::currentDateTime().addSecs(3600));
    reminder->confirm();
    QVERIFY(editingPreserved());
    settle(30);
    QVERIFY(editingPreserved());
    QCOMPARE(saveCount, 1);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);

    verifyClean(shell);
}

void TestQmlNoteShell::focusNullDeactivatesEditingAndPopups()
{
    Note note = makeNote(QStringLiteral("focus-null-note"));
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    model->setEditing(true);
    settle(20);
    shell.flushSave();
    settle();

    // Editing state with both transient popups visible.
    QmlAiResultPopup *ai = shell.aiPopup();
    QVERIFY(ai);
    ai->showHint(QStringLiteral("hint"));
    ai->show();
    settle();
    shell.showReminderPopup();
    settle();
    QmlReminderPopup *reminder = shell.reminderPopup();
    QVERIFY(reminder && reminder->view()->isVisible());
    QVERIFY(ai->isVisible());
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());

    int saveCount = 0;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &saved) {
                         ++saveCount;
                         lastSaved = saved;
                     });

    // Simulate the X11/Windows switch to another application/desktop: the
    // note window becomes inactive and focusWindow() is nullptr with no
    // pending restore. Must deactivate, save, hide chrome and close popups.
    shell.applyWindowFocusState(nullptr, true);
    settle(30);
    QVERIFY(!model->active());
    QVERIFY(!model->editing());
    QVERIFY(!model->chromeVisible());
    QVERIFY(!model->toolBarVisible());
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(!ai->isVisible());
    QVERIFY(!reminder->view()->isVisible());
    QVERIFY(saveCount >= 1);
    QCOMPARE(lastSaved.id, note.id);

    // Also verify the real focusWindow()==nullptr path with an actually
    // inactive QWindow: focus a temporary window, delete it, re-arm the note's
    // logical editing state, then let the real focus handler run.
    shell.show();
    settle();
    auto *tempFocus = new QWindow;
    tempFocus->setTitle(QStringLiteral("temp-focus-null"));
    tempFocus->resize(100, 80);
    tempFocus->show();
    tempFocus->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == tempFocus, 1000);
    settle(30);
    delete tempFocus;
    settle(30);
    QCOMPARE(QGuiApplication::focusWindow(), nullptr);
    QVERIFY(!shell.view()->isActive());
    model->setActive(true);
    model->setEditing(true);
    settle(30);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    saveCount = 0;
    shell.handleWindowFocusChanged();
    settle(30);
    QVERIFY(!model->active());
    QVERIFY(!model->editing());
    QVERIFY(!model->chromeVisible());
    QVERIFY(!model->toolBarVisible());
    QVERIFY(saveCount >= 1);

    verifyClean(shell);
}

void TestQmlNoteShell::pendingFocusRestoreTimeoutDeactivates()
{
    Note note = makeNote(QStringLiteral("pending-timeout-note"));
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    model->setEditing(true);
    settle(20);
    shell.flushSave();
    settle();

    auto *tempFocus = new QWindow;
    tempFocus->setTitle(QStringLiteral("temp-focus-2"));
    tempFocus->resize(100, 80);
    tempFocus->show();
    tempFocus->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == tempFocus, 1000);
    settle(30);
    delete tempFocus;
    settle(30);
    QCOMPARE(QGuiApplication::focusWindow(), nullptr);
    QVERIFY(!shell.view()->isActive());

    model->setActive(true);
    model->setEditing(true);
    settle(30);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());

    int saveCount = 0;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &) { ++saveCount; });

    // Simulate a restore activation that never completes: the pending guard
    // holds editing initially, then its short timeout deactivates.
    shell.beginFocusRestoreGuard();
    QVERIFY(shell.m_pendingFocusRestore);
    shell.handleWindowFocusChanged();
    settle(30);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());

    QTRY_VERIFY_WITH_TIMEOUT(!model->active(), 800);
    QVERIFY(!shell.m_pendingFocusRestore);
    QVERIFY(!model->editing());
    QVERIFY(!model->chromeVisible());
    QVERIFY(!model->toolBarVisible());
    QVERIFY(!itemVisible(shell, QStringLiteral("noteToolBar")));
    QVERIFY(saveCount >= 1);
    verifyClean(shell);
}

void TestQmlNoteShell::slashMenuUiManualTypingAndMouse()
{
    Note note = makeNote(QStringLiteral("slash-ui-note"));
    note.plainText.clear();
    note.contentHtml = QStringLiteral("<p></p>");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);
    editor->setPlainText(QString());
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();

    QObject *menuObject = findByObjectName(shell, QStringLiteral("noteSlashMenu"));
    auto *menu = qobject_cast<QQuickItem *>(menuObject);
    QObject *searchObject = findByObjectName(shell, QStringLiteral("noteSlashSearch"));
    auto *search = qobject_cast<QQuickItem *>(searchObject);
    QVERIFY(menu && search);
    QVERIFY(!menu->isVisible());

    // Manual open (toolbar/model path) shows the search field and lets typing
    // filter the slash commands without leaking characters into the document.
    editor->openInsertMenu();
    settle(30);
    QVERIFY(editor->isSlashMenuVisible());
    QVERIFY(menu->isVisible());
    QVERIFY(search->isEnabled());
    QVERIFY(search->hasActiveFocus());
    QCOMPARE(findAllByObjectName(shell, QStringLiteral("noteSlashRow")).size(), 16);

    typeTextIntoView(shell.view(), QStringLiteral("table"));
    settle(30);
    QCOMPARE(editor->slashMenuFilter(), QStringLiteral("table"));
    QCOMPARE(editor->slashMenuTitles().size(), 1);
    QCOMPARE(editor->slashMenuTitles().value(0), QStringLiteral("表格"));
    QCOMPARE(findAllByObjectName(shell, QStringLiteral("noteSlashRow")).size(), 1);

    // Esc closes the palette and returns focus to the editor without exiting
    // edit mode.
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!editor->isSlashMenuVisible());
    QVERIFY(!menu->isVisible());
    QVERIFY(editor->hasActiveFocus());
    QVERIFY(model->editing());
    QVERIFY(editor->toPlainText().isEmpty());

    // Keyboard navigation and mouse hover/click selection.
    editor->openInsertMenu();
    settle(30);
    QCOMPARE(findAllByObjectName(shell, QStringLiteral("noteSlashRow")).size(), 16);
    QTest::keyClick(shell.view(), Qt::Key_Down);
    settle(15);
    QCOMPARE(editor->slashMenuCurrentRow(), 1);
    QTest::keyClick(shell.view(), Qt::Key_Up);
    settle(15);
    QCOMPARE(editor->slashMenuCurrentRow(), 0);

    QList<QObject *> rows = findAllByObjectName(shell, QStringLiteral("noteSlashRow"));
    QVERIFY(rows.size() >= 2);
    hoverItem(shell, rows.at(1));
    settle(20);
    QCOMPARE(editor->slashMenuCurrentRow(), 1);
    QVERIFY(clickItem(shell, rows.at(1)));
    settle(30);
    QVERIFY(!editor->isSlashMenuVisible());
    QVERIFY(!menu->isVisible());
    QCOMPARE(editor->headingLevel(), 2);
    QVERIFY(editor->hasActiveFocus());

    // Model/toolbar request path uses the same QML palette + search UI.
    model->requestInsertMenu();
    settle(30);
    QVERIFY(editor->isSlashMenuVisible());
    QVERIFY(menu->isVisible());
    QVERIFY(search->hasActiveFocus());
    typeTextIntoView(shell.view(), QStringLiteral("code"));
    settle(30);
    QVERIFY(editor->slashMenuTitles().size() >= 1);
    QVERIFY(editor->slashMenuTitles().contains(QStringLiteral("代码块")));
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!editor->isSlashMenuVisible());
    verifyClean(shell);
}

void TestQmlNoteShell::slashMenuTypingModeAndReadOnlyNoSwallow()
{
    Note note = makeNote(QStringLiteral("slash-typing-note"));
    note.plainText.clear();
    note.contentHtml = QStringLiteral("<p></p>");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    editor->setPlainText(QString());
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();

    QObject *menuObject = findByObjectName(shell, QStringLiteral("noteSlashMenu"));
    auto *menu = qobject_cast<QQuickItem *>(menuObject);
    QObject *searchObject = findByObjectName(shell, QStringLiteral("noteSlashSearch"));
    auto *search = qobject_cast<QQuickItem *>(searchObject);
    QVERIFY(menu && search);

    // Typing "/" in the editor opens the palette while focus stays in the
    // editor, so subsequent characters filter the document trigger normally.
    typeTextIntoView(shell.view(), QStringLiteral("/"));
    settle(30);
    QVERIFY(editor->isSlashMenuVisible());
    QVERIFY(menu->isVisible());
    QVERIFY(!menu->property("manualMode").toBool());
    QVERIFY(!search->hasActiveFocus());
    QCOMPARE(findAllByObjectName(shell, QStringLiteral("noteSlashRow")).size(), 16);

    typeTextIntoView(shell.view(), QStringLiteral("1"));
    settle(30);
    QVERIFY(editor->isSlashMenuVisible());
    QCOMPARE(editor->slashMenuFilter(), QStringLiteral("1"));
    QCOMPARE(editor->slashMenuTitles().size(), 1);
    QCOMPARE(editor->slashMenuTitles().value(0), QStringLiteral("标题 1"));
    QTest::keyClick(shell.view(), Qt::Key_Return);
    settle(30);
    QVERIFY(!editor->isSlashMenuVisible());
    QVERIFY(!menu->isVisible());
    QCOMPARE(editor->headingLevel(), 1);
    QVERIFY(editor->toPlainText().isEmpty());

    // Read-only mode never opens the palette or swallows typed input.
    editor->setPlainText(QStringLiteral("readonly body"));
    editor->forceActiveFocus(Qt::OtherFocusReason);
    model->setEditing(false);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    const QString before = editor->toPlainText();
    typeTextIntoView(shell.view(), QStringLiteral("/1"));
    settle(20);
    QVERIFY(!editor->isSlashMenuVisible());
    QVERIFY(!menu->isVisible());
    QCOMPARE(editor->toPlainText(), before);
    model->requestInsertMenu();
    settle(20);
    QVERIFY(!editor->isSlashMenuVisible());
    QVERIFY(!menu->isVisible());
    verifyClean(shell);
}

void TestQmlNoteShell::findBarKeyboardNavigationAndReadOnly()
{
    Note note = makeNote(QStringLiteral("find-bar-note"));
    note.contentHtml = QStringLiteral("<p>alpha beta alpha</p><p>gamma alpha</p>");
    note.plainText = QStringLiteral("alpha beta alpha\ngamma alpha");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    QObject *barObject = findByObjectName(shell, QStringLiteral("noteFindBar"));
    auto *bar = qobject_cast<QQuickItem *>(barObject);
    QObject *inputObject = findByObjectName(shell, QStringLiteral("noteFindInput"));
    auto *input = qobject_cast<QQuickItem *>(inputObject);
    QObject *countObject = findByObjectName(shell, QStringLiteral("noteFindCount"));
    QVERIFY(bar && input && countObject);
    QVERIFY(!bar->isVisible());

    // Ctrl+F opens the QML find bar and focuses the query input.
    QSignalSpy findSpy(&shell, &QmlNoteWindowShell::findRequested);
    QTest::keyClick(shell.view(), Qt::Key_F, Qt::ControlModifier);
    settle(30);
    QCOMPARE(findSpy.count(), 1);
    QVERIFY(bar->isVisible());
    QVERIFY(input->hasActiveFocus());

    // Real-time search updates match count and current index.
    typeTextIntoView(shell.view(), QStringLiteral("alpha"));
    settle(30);
    QCOMPARE(editor->findQuery(), QStringLiteral("alpha"));
    QCOMPARE(editor->findMatchCount(), 3);
    QCOMPARE(editor->findCountText(), QStringLiteral("1/3"));
    QCOMPARE(countObject->property("text").toString(), QStringLiteral("1/3"));

    QTest::keyClick(shell.view(), Qt::Key_Return);
    settle(20);
    QCOMPARE(editor->findCountText(), QStringLiteral("2/3"));
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteFindNextButton"))));
    settle(20);
    QCOMPARE(editor->findCountText(), QStringLiteral("3/3"));
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteFindPrevButton"))));
    settle(20);
    QCOMPARE(editor->findCountText(), QStringLiteral("2/3"));

    // Esc closes the bar, clears highlights and restores editor focus.
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!bar->isVisible());
    QCOMPARE(editor->findQuery(), QString());
    QCOMPARE(editor->findMatchCount(), 0);
    QVERIFY(editor->hasActiveFocus());
    QVERIFY(model->editing());

    // Read-only mode still supports the find bar.
    model->setEditing(false);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    QTest::keyClick(shell.view(), Qt::Key_F, Qt::ControlModifier);
    settle(30);
    QVERIFY(bar->isVisible());
    QVERIFY(input->hasActiveFocus());
    typeTextIntoView(shell.view(), QStringLiteral("beta"));
    settle(30);
    QCOMPARE(editor->findQuery(), QStringLiteral("beta"));
    QCOMPARE(editor->findMatchCount(), 1);
    QCOMPARE(editor->findCountText(), QStringLiteral("1/1"));

    QVERIFY(clickItem(shell, findByObjectName(shell,
                                            QStringLiteral("noteFindCloseButton"))));
    settle(30);
    QVERIFY(!bar->isVisible());
    QCOMPARE(editor->findQuery(), QString());
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    // Direct editor.showFindBar() also opens the same QML UI.
    editor->showFindBar();
    settle(30);
    QVERIFY(bar->isVisible());
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(20);
    QVERIFY(!bar->isVisible());
    verifyClean(shell);
}

void TestQmlNoteShell::linkPopupToolbarKeyboardValidationAndCancel()
{
    Note note = makeNote(QStringLiteral("link-popup-note"));
    note.contentHtml = QStringLiteral("<p>alpha beta</p>");
    note.plainText = QStringLiteral("alpha beta");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    QCOMPARE(shell.normalizeLinkUrl(QStringLiteral("example.com")),
             QStringLiteral("https://example.com"));
    QCOMPARE(shell.normalizeLinkUrl(QStringLiteral("mailto:user@example.com")),
             QStringLiteral("mailto:user@example.com"));
    QVERIFY(shell.normalizeLinkUrl(QStringLiteral("javascript:alert(1)")).isEmpty());
    QVERIFY(shell.normalizeLinkUrl(QStringLiteral("ftp://example.com")).isEmpty());
    QVERIFY(shell.normalizeLinkUrl(QStringLiteral("https://")).isEmpty());

    QObject *popupObject = findByObjectName(shell, QStringLiteral("noteLinkPopup"));
    auto *popup = qobject_cast<QQuickItem *>(popupObject);
    QObject *urlObject = findByObjectName(shell, QStringLiteral("noteLinkUrlInput"));
    auto *urlInput = qobject_cast<QQuickItem *>(urlObject);
    QObject *labelObject = findByObjectName(shell, QStringLiteral("noteLinkLabelInput"));
    auto *labelInput = qobject_cast<QQuickItem *>(labelObject);
    QObject *confirmObject = findByObjectName(shell, QStringLiteral("noteLinkConfirmButton"));
    QObject *cancelObject = findByObjectName(shell, QStringLiteral("noteLinkCancelButton"));
    QVERIFY(popup && urlInput && labelInput && confirmObject && cancelObject);
    QVERIFY(!popup->isVisible());

    // Toolbar link button opens the QML link popup; cancel must not change the
    // document and should return focus to the editor.
    const QString initialHtml = editor->noteHtml();
    QVERIFY(clickItem(shell, findByObjectName(shell, QStringLiteral("noteToolLinkButton"))));
    settle(30);
    QVERIFY(popup->isVisible());
    QVERIFY(urlInput->hasActiveFocus());
    typeTextIntoView(shell.view(), QStringLiteral("example.com"));
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!popup->isVisible());
    QCOMPARE(editor->noteHtml(), initialHtml);
    QVERIFY(editor->hasActiveFocus());

    // Ctrl+K with selected text pre-fills the optional label from the
    // selection; cancel leaves both text and selection untouched.
    QTextCursor selection(editor->document());
    selection.setPosition(0);
    selection.setPosition(5, QTextCursor::KeepAnchor);
    editor->setTextCursor(selection);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    QTest::keyClick(shell.view(), Qt::Key_K, Qt::ControlModifier);
    settle(30);
    QVERIFY(popup->isVisible());
    QCOMPARE(labelInput->property("text").toString(), QStringLiteral("alpha"));
    const QString beforeCancel = editor->noteHtml();
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!popup->isVisible());
    QCOMPARE(editor->noteHtml(), beforeCancel);
    QVERIFY(editor->hasActiveFocus());

    // Slash command Link opens the same popup. Invalid schemes are rejected
    // without modifying the document.
    QTest::keyClick(shell.view(), Qt::Key_Slash, Qt::ControlModifier);
    settle(30);
    QVERIFY(editor->isSlashMenuVisible());
    typeTextIntoView(shell.view(), QStringLiteral("link"));
    settle(30);
    QCOMPARE(editor->slashMenuTitles().size(), 1);
    QCOMPARE(editor->slashMenuTitles().value(0), QStringLiteral("链接"));
    QTest::keyClick(shell.view(), Qt::Key_Return);
    settle(30);
    QVERIFY(popup->isVisible());
    QVERIFY(urlInput->hasActiveFocus());
    QCOMPARE(labelInput->property("text").toString(), QStringLiteral("alpha"));
    typeTextIntoView(shell.view(), QStringLiteral("javascript:alert(1)"));
    QTest::keyClick(shell.view(), Qt::Key_Return);
    settle(20);
    QVERIFY(popup->isVisible());
    QObject *errorObject = findByObjectName(shell, QStringLiteral("noteLinkError"));
    QVERIFY(errorObject);
    QVERIFY(!errorObject->property("text").toString().isEmpty());
    QCOMPARE(editor->noteHtml(), beforeCancel);
    QVERIFY(firstAnchorCursor(editor).isNull());

    // Confirming a valid URL produces an anchor with the selected label.
    urlInput->setProperty("text", QString());
    QVERIFY(clickItem(shell, urlObject));
    typeTextIntoView(shell.view(), QStringLiteral("example.com"));
    QTest::keyClick(shell.view(), Qt::Key_Return);
    settle(30);
    QVERIFY(!popup->isVisible());
    QString href;
    const QTextCursor anchor = firstAnchorCursor(editor, &href);
    QVERIFY(!anchor.isNull());
    QCOMPARE(href, QStringLiteral("https://example.com"));
    QCOMPARE(editor->toPlainText(), QStringLiteral("alpha beta"));
    QVERIFY(editor->hasActiveFocus());

    // Optional display text without a selection: mailto link with custom label.
    QTextCursor endCursor(editor->document());
    endCursor.movePosition(QTextCursor::End);
    editor->setTextCursor(endCursor);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    QTest::keyClick(shell.view(), Qt::Key_K, Qt::ControlModifier);
    settle(30);
    QVERIFY(popup->isVisible());
    QVERIFY(labelInput->property("text").toString().isEmpty());
    QVERIFY(urlInput->hasActiveFocus());
    typeTextIntoView(shell.view(), QStringLiteral("mailto:user@example.com"));
    QVERIFY(clickItem(shell, labelObject));
    typeTextIntoView(shell.view(), QStringLiteral("Mail"));
    QVERIFY(clickItem(shell, confirmObject));
    settle(30);
    QVERIFY(!popup->isVisible());
    QVERIFY(hasAnchorWithHref(editor, QStringLiteral("mailto:user@example.com")));
    QVERIFY(editor->toPlainText().contains(QStringLiteral("Mail")));
    verifyClean(shell);
}

void TestQmlNoteShell::contextMenuTextImageActionsAndOutsideClose()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath = directory.filePath(QStringLiteral("context-image.png"));
    QImage image(300, 150, QImage::Format_ARGB32);
    image.fill(QColor(QStringLiteral("#3366CC")));
    QVERIFY(image.save(imagePath));

    Note note = makeNote(QStringLiteral("context-menu-note"));
    note.contentHtml = QStringLiteral("<p>alpha beta</p>");
    note.plainText = QStringLiteral("alpha beta");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    QObject *menuObject = findByObjectName(shell, QStringLiteral("noteContextMenu"));
    auto *menu = qobject_cast<QQuickItem *>(menuObject);
    QVERIFY(menu);
    QVERIFY(!menu->isVisible());

    auto rightClickAtLocal = [&](const QPointF &local) {
        const QPoint scene = editor->mapToScene(local).toPoint();
        QTest::mouseClick(shell.view(), Qt::RightButton, Qt::NoModifier, scene);
        settle(30);
    };
    auto rightClickText = [&] {
        rightClickAtLocal(QPointF(editor->width() * 0.5, editor->height() * 0.5));
    };

    // Insert and select an image; right-click it to expose image actions.
    QTextCursor endCursor(editor->document());
    endCursor.movePosition(QTextCursor::End);
    editor->setTextCursor(endCursor);
    QVERIFY(editor->insertImagePath(imagePath));
    settle(30);
    QTextCursor imageCursor = findImageCursor(editor);
    QVERIFY(!imageCursor.isNull());
    const QRectF imageRect = editor->imageRectAt(imageCursor);
    QVERIFY(!imageRect.isNull());
    QVERIFY(editor->selectImageAt(imageRect.center()));
    QVERIFY(editor->hasSelectedImage());
    const qreal widthBefore = imageFormatFor(editor, imageCursor).width();
    QVERIFY(widthBefore > 0.0);

    rightClickAtLocal(imageRect.center());
    QVERIFY(menu->isVisible());
    QObject *imageSection = findByObjectName(shell, QStringLiteral("noteContextImageSection"));
    QVERIFY(imageSection && imageSection->property("visible").toBool());
    for (const QString &name : {
             QStringLiteral("noteContextCopyButton"),
             QStringLiteral("noteContextCutButton"),
             QStringLiteral("noteContextPasteButton"),
             QStringLiteral("noteContextSelectAllButton"),
             QStringLiteral("noteContextImageWidth25"),
             QStringLiteral("noteContextImageWidth50"),
             QStringLiteral("noteContextImageWidth75"),
             QStringLiteral("noteContextImageWidth100"),
             QStringLiteral("noteContextImageReplaceButton"),
             QStringLiteral("noteContextImageRemoveButton")}) {
        QVERIFY2(findByObjectName(shell, name), qPrintable(name));
    }
    QVERIFY(menu->x() >= 0.0);
    QVERIFY(menu->y() >= 0.0);
    QVERIFY(menu->x() + menu->width() <= shell.view()->width() + 0.5);
    QVERIFY(menu->y() + menu->height() <= shell.view()->height() + 0.5);

    // Image width 50% updates the actual image format and closes the menu.
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                              QStringLiteral("noteContextImageWidth50"))));
    settle(30);
    QVERIFY(!menu->isVisible());
    imageCursor = findImageCursor(editor);
    QVERIFY(!imageCursor.isNull());
    const qreal widthAfter = imageFormatFor(editor, imageCursor).width();
    QVERIFY(widthAfter > 0.0);
    QVERIFY(std::abs(widthAfter - widthBefore) > 1.0);

    // Replace image emits the existing editor/host signal.
    QSignalSpy replaceSpy(&shell, &QmlNoteWindowShell::imageReplaceRequested);
    rightClickAtLocal(editor->imageRectAt(imageCursor).center());
    QVERIFY(menu->isVisible());
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                              QStringLiteral("noteContextImageReplaceButton"))));
    settle(30);
    QCOMPARE(replaceSpy.count(), 1);
    QVERIFY(!menu->isVisible());

    // Delete image removes it from the document.
    imageCursor = findImageCursor(editor);
    QVERIFY(!imageCursor.isNull());
    rightClickAtLocal(editor->imageRectAt(imageCursor).center());
    QVERIFY(menu->isVisible());
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                              QStringLiteral("noteContextImageRemoveButton"))));
    settle(30);
    QVERIFY(!menu->isVisible());
    QVERIFY(findImageCursor(editor).isNull());
    QVERIFY(!editor->noteHtml().contains(QStringLiteral("<img")));

    // Text context menu has all base actions and no image section.
    rightClickText();
    QVERIFY(menu->isVisible());
    QVERIFY(!imageSection->property("visible").toBool());
    QVERIFY(findByObjectName(shell, QStringLiteral("noteContextSelectAllButton")));

    // Outside click closes the menu.
    const QPoint outside(shell.view()->width() / 2,
                         int(Theme::ShadowMargin) + 28);
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier, outside);
    settle(30);
    QVERIFY(!menu->isVisible());
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    QVERIFY(model->toolBarVisible());
    QCOMPARE(editor->toPlainText().contains(QStringLiteral("alpha beta")), true);

    // Esc closes the menu before the editor's Esc exit/collapse handling.
    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);
    rightClickText();
    QVERIFY(menu->isVisible());
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!menu->isVisible());
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(model->chromeVisible());
    QVERIFY(model->toolBarVisible());
    QVERIFY(editor->hasActiveFocus());
    QCOMPARE(collapseSpy.count(), 0);

    // Select all/copy/cut/paste actions operate on the editor.
    rightClickText();
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                              QStringLiteral("noteContextSelectAllButton"))));
    settle(20);
    QVERIFY(editor->hasSelection());
    QVERIFY(editor->selectedText().contains(QStringLiteral("alpha beta")));
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->clear();
    rightClickText();
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                              QStringLiteral("noteContextCopyButton"))));
    settle(20);
    QVERIFY(QGuiApplication::clipboard()->text().contains(QStringLiteral("alpha beta")));
    rightClickText();
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                              QStringLiteral("noteContextCutButton"))));
    settle(20);
    QVERIFY(!editor->toPlainText().contains(QStringLiteral("alpha beta")));
    rightClickText();
    QVERIFY(clickItem(shell, findByObjectName(shell,
                                              QStringLiteral("noteContextPasteButton"))));
    settle(20);
    QVERIFY(editor->toPlainText().contains(QStringLiteral("alpha beta")));

    // Menu position is clamped inside the window even near the bottom-right.
    rightClickAtLocal(QPointF(editor->width() - 4, editor->height() - 4));
    QVERIFY(menu->isVisible());
    QVERIFY(menu->x() >= 0.0);
    QVERIFY(menu->y() >= 0.0);
    QVERIFY(menu->x() + menu->width() <= shell.view()->width() + 0.5);
    QVERIFY(menu->y() + menu->height() <= shell.view()->height() + 0.5);
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(20);

    // Read-only mode hides destructive cut/paste actions while keeping
    // copy/select-all available.
    model->setEditing(false);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    rightClickText();
    QVERIFY(menu->isVisible());
    QObject *cutButton = findByObjectName(shell, QStringLiteral("noteContextCutButton"));
    QObject *pasteButton = findByObjectName(shell, QStringLiteral("noteContextPasteButton"));
    QObject *copyButton = findByObjectName(shell, QStringLiteral("noteContextCopyButton"));
    QObject *selectAllButton = findByObjectName(
        shell, QStringLiteral("noteContextSelectAllButton"));
    QVERIFY(cutButton && pasteButton && copyButton && selectAllButton);
    QVERIFY(!cutButton->property("visible").toBool());
    QVERIFY(!pasteButton->property("visible").toBool());
    QVERIFY(copyButton->property("visible").toBool());
    QVERIFY(selectAllButton->property("visible").toBool());
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(20);
    QVERIFY(!menu->isVisible());
    QVERIFY(!model->editing());
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();

    // Window focus loss closes the context menu; refocusing restores normal
    // editing without a stale overlay blocking input.
    rightClickText();
    QVERIFY(menu->isVisible());
    shell.applyWindowFocusState(nullptr, true);
    settle(30);
    QVERIFY(!menu->isVisible());
    shell.show();
    shell.view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    model->setActive(true);
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    QVERIFY(!menu->isVisible());
    QVERIFY(model->active());
    QVERIFY(model->editing());
    verifyClean(shell);
}

void TestQmlNoteShell::savingSyncsHtmlForColorFontAndDebounce()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    Note note = makeNote(QStringLiteral("12345678-1234-4234-8234-123456789012"));
    note.contentHtml = QStringLiteral("<p>hello sync</p>");
    note.plainText = QStringLiteral("hello sync");
    QVERIFY(store.save(note));

    int saveCount = 0;
    Note lastSaved;
    {
        QmlNoteWindowShell shell(note);
        NoteWindowViewModel *model = shell.model();
        showShell(shell);
        QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
        auto *editor = new NoteEditorItem;
        QVERIFY(shell.installEditor(editor));
        settle();
        model->setEditing(true);
        settle(20);
        QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);
        shell.flushSave();
        settle();

        QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                         [&](const Note &saved) {
                             ++saveCount;
                             lastSaved = saved;
                             store.save(saved);
                         });

        // snapshot()/flush-save paths also pull the live editor HTML even when
        // a model caller bypasses the debounce timer.
        editor->insertPlainText(QStringLiteral(" snapshot-only"));
        const Note snapped = model->snapshot();
        QVERIFY(snapped.plainText.contains(QStringLiteral("snapshot-only")));
        QCOMPARE(snapped.contentHtml, editor->noteHtml());
        shell.flushSave();
        settle();
        QVERIFY(saveCount >= 1);
        QCOMPARE(lastSaved.contentHtml, editor->noteHtml());

        // Editor typing keeps the 500ms debounce; color/font setters save
        // immediately with the edited document HTML synchronized.
        saveCount = 0;
        editor->insertPlainText(QStringLiteral(" debounce"));
        settle(40);
        QCOMPARE(saveCount, 0);
        QCOMPARE(model->saveState(), QStringLiteral("保存中"));
        QTRY_VERIFY_WITH_TIMEOUT(saveCount >= 1, 1500);
        QVERIFY(lastSaved.plainText.contains(QStringLiteral("debounce")));
        QCOMPARE(lastSaved.contentHtml, editor->noteHtml());

        saveCount = 0;
        model->selectColor(2);
        settle(30);
        QCOMPARE(saveCount, 1);
        QCOMPARE(lastSaved.color, NoteColor::Blue);
        QCOMPARE(editor->noteColorIndex(), 2);
        QCOMPARE(lastSaved.contentHtml, editor->noteHtml());

        saveCount = 0;
        const QString htmlBeforeCustom = editor->noteHtml();
        model->setCustomColor(QStringLiteral("#202126"));
        settle(30);
        QCOMPARE(saveCount, 1);
        QCOMPARE(lastSaved.customColor, QStringLiteral("#202126"));
        QCOMPARE(editor->customColor(), QStringLiteral("#202126"));
        QVERIFY2(lastSaved.contentHtml == editor->noteHtml(),
                 "custom color saved HTML differs from editor HTML");
        QVERIFY2(lastSaved.contentHtml != htmlBeforeCustom,
                 "custom dark palette must rewrite persisted ink colors");

        saveCount = 0;
        const QString htmlBeforeSize = editor->noteHtml();
        model->setFontPointSize(16);
        settle(30);
        QCOMPARE(saveCount, 1);
        QCOMPARE(lastSaved.fontPointSize, 16);
        QCOMPARE(editor->baseFontPointSize(), 16);
        QVERIFY2(lastSaved.contentHtml == editor->noteHtml(),
                 "font size saved HTML differs from editor HTML");
        QVERIFY2(lastSaved.contentHtml != htmlBeforeSize,
                 "font size change must be reflected in saved HTML");

        saveCount = 0;
        const QString htmlBeforeFamily = editor->noteHtml();
        model->setFontFamily(QStringLiteral("WenQuanYi Micro Hei"));
        settle(30);
        QCOMPARE(saveCount, 1);
        QCOMPARE(lastSaved.fontFamily, QStringLiteral("WenQuanYi Micro Hei"));
        QVERIFY(editor->document()->defaultFont().families().contains(
            QStringLiteral("WenQuanYi Micro Hei")));
        QVERIFY2(lastSaved.contentHtml == editor->noteHtml(),
                 "font family saved HTML differs from editor HTML");
        QVERIFY2(lastSaved.contentHtml != htmlBeforeFamily,
                 "font family change must be reflected in saved HTML");

        // hide() flushes any pending debounce and persists the final snapshot.
        saveCount = 0;
        editor->insertPlainText(QStringLiteral(" hide-flush"));
        settle(40);
        QCOMPARE(saveCount, 0);
        shell.hide();
        settle(30);
        QVERIFY(saveCount >= 1);
        QVERIFY(lastSaved.plainText.contains(QStringLiteral("hide-flush")));
        QCOMPARE(lastSaved.contentHtml, editor->noteHtml());
    }

    const QList<Note> storedNotes = store.loadAll();
    QCOMPARE(storedNotes.size(), 1);
    Note stored = storedNotes.first();
    QCOMPARE(stored.id, note.id);
    QCOMPARE(stored.color, NoteColor::Blue);
    QCOMPARE(stored.customColor, QStringLiteral("#202126"));
    QCOMPARE(stored.fontPointSize, 16);
    QCOMPARE(stored.fontFamily, QStringLiteral("WenQuanYi Micro Hei"));
    QVERIFY(stored.plainText.contains(QStringLiteral("hide-flush")));

    // Reloading a fresh shell/editor from the persisted note preserves the
    // colors, typography and synchronized rich-text HTML.
    QmlNoteWindowShell restored(stored);
    NoteWindowViewModel *restoredModel = restored.model();
    auto *restoredEditor = new NoteEditorItem;
    QVERIFY(restored.installEditor(restoredEditor));
    settle();
    QCOMPARE(restoredModel->noteColor(), NoteColor::Blue);
    QCOMPARE(restoredModel->customColor(), QStringLiteral("#202126"));
    QCOMPARE(restoredModel->fontPointSize(), 16);
    QCOMPARE(restoredEditor->noteColorIndex(), 2);
    QCOMPARE(restoredEditor->customColor(), QStringLiteral("#202126"));
    QCOMPARE(restoredEditor->baseFontPointSize(), 16);
    QVERIFY(restoredEditor->document()->defaultFont().families().contains(
        QStringLiteral("WenQuanYi Micro Hei")));
    QVERIFY(restoredEditor->toPlainText().contains(QStringLiteral("hide-flush")));
    QCOMPARE(restoredModel->contentHtml(), stored.contentHtml);
    QVERIFY(restoredEditor->noteHtml().contains(QStringLiteral("#f4f4f4"),
                                                Qt::CaseInsensitive));
    verifyClean(restored);
}

void TestQmlNoteShell::escapeCancelsAiPopupBeforeLeavingEditing()
{
    Note note = makeNote(QStringLiteral("ai-escape-note"));
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();
    QTextCursor emptyCursor(editor->document());
    emptyCursor.setPosition(0);
    emptyCursor.clearSelection();
    editor->setTextCursor(emptyCursor);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();

    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);
    QmlAiResultPopup *popup = shell.aiPopup();
    QVERIFY(popup);
    auto editingPreserved = [&] {
        return model->active() && model->editing() && model->chromeVisible()
            && itemVisible(shell, QStringLiteral("noteToolBar"));
    };

    // Visible hint popup; focus stays on the note window, Esc dismisses the
    // popup instead of exiting edit mode/collapsing.
    QTest::keyClick(shell.view(), Qt::Key_4, Qt::AltModifier);
    settle(30);
    QVERIFY(popup->isVisible());
    QVERIFY(!popup->isLoading());
    shell.view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!popup->isVisible());
    QVERIFY(editingPreserved());
    QCOMPARE(collapseSpy.count(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    // Loading state.
    popup->showLoading(AiAction::Translate);
    popup->show();
    settle(30);
    QVERIFY(popup->isVisible());
    QVERIFY(popup->isLoading());
    shell.view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!popup->isVisible());
    QVERIFY(editingPreserved());
    QCOMPARE(collapseSpy.count(), 0);

    // Result state.
    popup->showResult(AiAction::Translate, QStringLiteral("Hello result"));
    popup->show();
    settle(30);
    QVERIFY(popup->isVisible());
    QVERIFY(popup->copyVisible());
    shell.view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!popup->isVisible());
    QVERIFY(editingPreserved());
    QCOMPARE(collapseSpy.count(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    // Once no popup is active, Escape resumes the normal edit-exit/collapse.
    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!model->editing());
    QCOMPARE(collapseSpy.count(), 1);
    verifyClean(shell);
}

void TestQmlNoteShell::inlineCodeToolbarCheckedTracksEditorFormat()
{
    Note note = makeNote(QStringLiteral("inline-code-note"));
    note.contentHtml = QStringLiteral("<p>code word</p>");
    note.plainText = QStringLiteral("code word");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    shell.resize(600, 620);
    settle(20);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    QObject *inlineButtonObject = findByObjectName(
        shell, QStringLiteral("noteToolInlineCodeButton"));
    auto *inlineButton = qobject_cast<QQuickItem *>(inlineButtonObject);
    QObject *codeBlockObject = findByObjectName(
        shell, QStringLiteral("noteToolCodeBlockButton"));
    auto *codeBlockButton = qobject_cast<QQuickItem *>(codeBlockObject);
    QVERIFY(inlineButton && codeBlockButton);
    QVERIFY(inlineButton->isVisible());
    QVERIFY(codeBlockButton->isVisible());

    editor->selectAll();
    settle(20);
    QVERIFY(!model->formatInlineCode());
    QCOMPARE(inlineButton->property("checked").toBool(), false);

    QVERIFY(clickItem(shell, inlineButtonObject));
    settle(30);
    QVERIFY(editor->currentCharFormat().fontFixedPitch());
    QVERIFY(model->formatInlineCode());
    QCOMPARE(inlineButton->property("checked").toBool(), true);
    QCOMPARE(model->formatCode(), false);
    QCOMPARE(codeBlockButton->property("checked").toBool(), false);

    QVERIFY(clickItem(shell, inlineButtonObject));
    settle(30);
    QVERIFY(!editor->currentCharFormat().fontFixedPitch());
    QVERIFY(!model->formatInlineCode());
    QCOMPARE(inlineButton->property("checked").toBool(), false);

    // Code block state is reported separately from inline code.
    editor->setCursorPosition(0);
    QVERIFY(clickItem(shell, codeBlockObject));
    settle(30);
    QVERIFY(model->formatCode());
    QCOMPARE(codeBlockButton->property("checked").toBool(), true);
    QVERIFY(!model->formatInlineCode());
    QCOMPARE(inlineButton->property("checked").toBool(), false);
    verifyClean(shell);
}

void TestQmlNoteShell::editorScrollBarDragAndTrackClick()
{
    Note note = makeNote(QStringLiteral("scrollbar-interaction-note"));
    QStringList lines;
    for (int i = 0; i < 70; ++i)
        lines.append(QStringLiteral("<p>Scroll line %1</p>").arg(i));
    note.contentHtml = lines.join(QString());
    note.plainText = QStringLiteral("Scroll line 0");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle(30);
    model->setEditing(true);
    settle(30);

    auto *bar = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteEditorScrollBar")));
    auto *track = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteEditorScrollTrack")));
    auto *slot = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("editorSlot")));
    QVERIFY(bar && track && slot);
    QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), 500);
    QVERIFY(track->isVisible());
    const qreal maxY = editor->maxContentY();
    QVERIFY(maxY > 100.0);
    QCOMPARE(editor->contentY(), 0.0);

    // Dragging the thumb moves contentY proportionally and clamps at bounds.
    const QPoint barLocal = bar->mapToScene(
        QPointF(bar->width() / 2.0, bar->height() / 2.0)).toPoint();
    const QPoint barGlobal = shell.view()->position() + barLocal;
    const qreal travel = std::max(1.0, slot->height() - bar->height());
    const QPoint dragDelta(0, qRound(travel * 0.5));
    sendMouse(shell.view(), QEvent::MouseButtonPress, barLocal, barGlobal,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseMove, barLocal + dragDelta,
              barGlobal + dragDelta, Qt::NoButton, Qt::LeftButton);
    sendMouse(shell.view(), QEvent::MouseButtonRelease, barLocal + dragDelta,
              barGlobal + dragDelta, Qt::LeftButton, Qt::NoButton);
    settle(30);
    QVERIFY(editor->contentY() > maxY * 0.25);
    QVERIFY(editor->contentY() <= maxY + 0.5);
    const qreal afterDrag = editor->contentY();

    // Clicking the scrollbar track jumps to the clicked ratio.
    const QPoint trackLocal = track->mapToScene(
        QPointF(track->width() / 2.0, track->height() * 0.85)).toPoint();
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier, trackLocal);
    settle(30);
    QVERIFY(editor->contentY() > afterDrag);
    QVERIFY(editor->contentY() > maxY * 0.6);
    QVERIFY(editor->contentY() <= maxY + 0.5);

    const QPoint topTrackLocal = track->mapToScene(
        QPointF(track->width() / 2.0, track->height() * 0.1)).toPoint();
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier, topTrackLocal);
    settle(30);
    QVERIFY(editor->contentY() < maxY * 0.4);
    verifyClean(shell);
}

void TestQmlNoteShell::escapePriorityPanelsBeforeOverlays()
{
    Note note = makeNote(QStringLiteral("escape-priority-note"));
    note.contentHtml = QStringLiteral("<p>alpha beta</p>");
    note.plainText = QStringLiteral("alpha beta");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);
    shell.flushSave();
    settle();

    QSignalSpy collapseSpy(&shell, &QmlNoteWindowShell::collapseRequested);
    auto *findBar = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteFindBar")));
    auto *slashMenu = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteSlashMenu")));
    QVERIFY(findBar && slashMenu);

    // Find bar + appearance panel: Escape closes the panel first, leaving the
    // find bar and edit mode intact.
    QTest::keyClick(shell.view(), Qt::Key_F, Qt::ControlModifier);
    settle(30);
    QVERIFY(findBar->isVisible());
    model->requestAppearance();
    settle(20);
    QVERIFY(model->appearanceOpen());
    QVERIFY(findBar->isVisible());

    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!model->appearanceOpen());
    QVERIFY(findBar->isVisible());
    QVERIFY(model->editing());
    QCOMPARE(collapseSpy.count(), 0);

    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!findBar->isVisible());
    QVERIFY(model->editing());
    QCOMPARE(collapseSpy.count(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    // Manual slash palette + More panel: Escape closes More first, then the
    // slash palette, and does not exit editing until a further Escape.
    model->requestInsertMenu();
    settle(30);
    QVERIFY(editor->isSlashMenuVisible());
    QVERIFY(slashMenu->isVisible());
    model->toggleMoreMenu();
    settle(20);
    QVERIFY(model->moreMenuOpen());
    QVERIFY(slashMenu->isVisible());

    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!model->moreMenuOpen());
    QVERIFY(editor->isSlashMenuVisible());
    QVERIFY(slashMenu->isVisible());
    QVERIFY(model->editing());
    QCOMPARE(collapseSpy.count(), 0);

    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!editor->isSlashMenuVisible());
    QVERIFY(!slashMenu->isVisible());
    QVERIFY(model->editing());
    QCOMPARE(collapseSpy.count(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    QTest::keyClick(shell.view(), Qt::Key_Escape);
    settle(30);
    QVERIFY(!model->editing());
    QCOMPARE(collapseSpy.count(), 1);
    verifyClean(shell);
}

void TestQmlNoteShell::linkAndManualSlashOutsideClickClose()
{
    Note note = makeNote(QStringLiteral("outside-click-overlay-note"));
    note.contentHtml = QStringLiteral("<p>alpha beta</p>");
    note.plainText = QStringLiteral("alpha beta");
    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    auto *popup = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteLinkPopup")));
    auto *slashMenu = qobject_cast<QQuickItem *>(
        findByObjectName(shell, QStringLiteral("noteSlashMenu")));
    QObject *boldObject = findByObjectName(shell, QStringLiteral("noteToolBoldButton"));
    auto *boldButton = qobject_cast<QQuickItem *>(boldObject);
    QVERIFY(popup && slashMenu && boldButton);
    QVERIFY(!popup->isVisible());
    QVERIFY(!slashMenu->isVisible());

    auto selectAlpha = [&] {
        QTextCursor selection(editor->document());
        selection.setPosition(0);
        selection.setPosition(5, QTextCursor::KeepAnchor);
        editor->setTextCursor(selection);
        editor->forceActiveFocus(Qt::OtherFocusReason);
        settle(10);
    };
    auto openLinkPopup = [&] {
        selectAlpha();
        QTest::keyClick(shell.view(), Qt::Key_K, Qt::ControlModifier);
        settle(30);
    };
    auto editorOutsidePoint = [&] {
        return editor->mapToScene(
            QPointF(editor->width() - 12.0,
                    editor->height() - 12.0)).toPoint();
    };
    auto topBarOutsidePoint = [&] {
        return QPoint(shell.view()->width() / 2,
                      int(Theme::ShadowMargin) + 30);
    };

    // Link popup: click editor outside the popup closes it without moving the
    // cursor or inserting a link with the stale URL/label.
    const QString initialHtml = editor->noteHtml();
    const QString initialPlainText = editor->toPlainText();
    openLinkPopup();
    QVERIFY(popup->isVisible());
    typeTextIntoView(shell.view(), QStringLiteral("example.com"));
    settle(10);
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier,
                      editorOutsidePoint());
    settle(30);
    QVERIFY(!popup->isVisible());
    QCOMPARE(editor->noteHtml(), initialHtml);
    QCOMPARE(editor->toPlainText(), initialPlainText);
    QVERIFY(firstAnchorCursor(editor).isNull());
    QVERIFY(model->editing());

    // Click top bar closes the link popup without starting a drag/pass-through.
    openLinkPopup();
    QVERIFY(popup->isVisible());
    const QRect geometryBeforeTopBarClick = shell.geometry();
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier,
                      topBarOutsidePoint());
    settle(30);
    QVERIFY(!popup->isVisible());
    QCOMPARE(shell.geometry(), geometryBeforeTopBarClick);
    QCOMPARE(editor->noteHtml(), initialHtml);
    QVERIFY(firstAnchorCursor(editor).isNull());

    // Click toolbar button closes the link popup and does not trigger the button.
    openLinkPopup();
    QVERIFY(popup->isVisible());
    QVERIFY(!editor->bold());
    QVERIFY(clickItem(shell, boldObject));
    settle(30);
    QVERIFY(!popup->isVisible());
    QVERIFY(!editor->bold());
    QVERIFY(!model->formatBold());
    QCOMPARE(editor->noteHtml(), initialHtml);
    QVERIFY(firstAnchorCursor(editor).isNull());

    // Window focus loss closes the link popup.
    openLinkPopup();
    QVERIFY(popup->isVisible());
    {
        QWindow external;
        external.setTitle(QStringLiteral("link-popup-focus-loss"));
        external.resize(160, 120);
        external.show();
        external.requestActivate();
        QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == &external, 1000);
        settle(30);
        QVERIFY(!popup->isVisible());
        external.close();
        settle(30);
    }
    shell.show();
    shell.view()->requestActivate();
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    model->setEditing(true);
    settle(20);
    editor->forceActiveFocus(Qt::OtherFocusReason);
    settle();

    // Manual slash palette: clicking editor/top bar/toolbar closes it and is
    // consumed, so no command or toolbar action runs and the document is intact.
    model->requestInsertMenu();
    settle(30);
    QVERIFY(editor->isSlashMenuVisible());
    QVERIFY(slashMenu->isVisible());
    QVERIFY(slashMenu->property("manualMode").toBool());
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier,
                      editorOutsidePoint());
    settle(30);
    QVERIFY(!editor->isSlashMenuVisible());
    QVERIFY(!slashMenu->isVisible());
    QCOMPARE(editor->noteHtml(), initialHtml);
    QCOMPARE(editor->toPlainText(), initialPlainText);
    QVERIFY(model->editing());
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);

    model->requestInsertMenu();
    settle(30);
    QVERIFY(slashMenu->isVisible());
    const QRect geometryBeforeSlashTopBar = shell.geometry();
    QTest::mouseClick(shell.view(), Qt::LeftButton, Qt::NoModifier,
                      topBarOutsidePoint());
    settle(30);
    QVERIFY(!slashMenu->isVisible());
    QCOMPARE(shell.geometry(), geometryBeforeSlashTopBar);
    QCOMPARE(editor->noteHtml(), initialHtml);
    QCOMPARE(editor->toPlainText(), initialPlainText);

    model->requestInsertMenu();
    settle(30);
    QVERIFY(slashMenu->isVisible());
    QVERIFY(clickItem(shell, boldObject));
    settle(30);
    QVERIFY(!slashMenu->isVisible());
    QVERIFY(!editor->bold());
    QVERIFY(!model->formatBold());
    QCOMPARE(editor->noteHtml(), initialHtml);
    QCOMPARE(editor->toPlainText(), initialPlainText);
    QVERIFY(model->editing());

    // Window focus loss also closes the manual slash palette.
    model->requestInsertMenu();
    settle(30);
    QVERIFY(slashMenu->isVisible());
    {
        QWindow external;
        external.setTitle(QStringLiteral("slash-focus-loss"));
        external.resize(160, 120);
        external.show();
        external.requestActivate();
        QTRY_VERIFY_WITH_TIMEOUT(QGuiApplication::focusWindow() == &external, 1000);
        settle(30);
        QVERIFY(!editor->isSlashMenuVisible());
        QVERIFY(!slashMenu->isVisible());
        external.close();
        settle(30);
    }
    verifyClean(shell);
}

void TestQmlNoteShell::imageDialogExternalFocusGuardAndPersistence()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NoteStore store(directory.path());
    const QString noteId = QStringLiteral("22345678-1234-4234-8234-123456789012");
    Note note = makeNote(noteId);
    note.contentHtml = QStringLiteral("<p>body text</p>");
    note.plainText = QStringLiteral("body text");
    QVERIFY(store.save(note));

    auto saveImage = [&](const QString &name, const QColor &color,
                         const QSize &size) -> QString {
        const QString path = directory.filePath(name);
        QImage image(size, QImage::Format_ARGB32);
        image.fill(color);
        return image.save(path) ? path : QString();
    };
    const QString originalSource = saveImage(
        QStringLiteral("original.png"), QColor(QStringLiteral("#3366CC")), QSize(160, 80));
    const QString replacementSource = saveImage(
        QStringLiteral("replacement.png"), QColor(QStringLiteral("#CC6633")), QSize(200, 100));
    const QString insertedSource = saveImage(
        QStringLiteral("inserted.png"), QColor(QStringLiteral("#33AA66")), QSize(140, 70));
    QVERIFY(!originalSource.isEmpty());
    QVERIFY(!replacementSource.isEmpty());
    QVERIFY(!insertedSource.isEmpty());

    QmlNoteWindowShell shell(note);
    NoteWindowViewModel *model = shell.model();
    showShell(shell);
    QTRY_VERIFY_WITH_TIMEOUT(shell.view()->isActive(), 1000);
    auto *editor = new NoteEditorItem;
    QVERIFY(shell.installEditor(editor));
    settle();
    model->setEditing(true);
    settle(20);
    QTRY_VERIFY_WITH_TIMEOUT(editor->hasActiveFocus(), 500);
    shell.flushSave();
    settle();

    QStringList attachmentPaths;
    Note lastSaved;
    QObject::connect(&shell, &QmlNoteWindowShell::saveRequested, &shell,
                     [&](const Note &saved) {
                         lastSaved = saved;
                         for (const QString &path : attachmentPaths) {
                             if (!lastSaved.attachments.contains(path))
                                 lastSaved.attachments.append(path);
                         }
                         store.save(lastSaved);
                     });
    shell.setAttachmentFileSaver([&](const QString &path) {
        const QString saved = store.addAttachment(noteId, path);
        if (!saved.isEmpty() && !attachmentPaths.contains(saved))
            attachmentPaths.append(saved);
        return saved;
    });

    const QString firstSaved = store.addAttachment(noteId, originalSource);
    QVERIFY(!firstSaved.isEmpty());
    attachmentPaths.append(firstSaved);
    QVERIFY(editor->insertImagePath(firstSaved));
    settle(30);
    shell.flushSave();
    settle();

    QTextCursor imageCursor = findImageCursor(editor);
    QVERIFY(!imageCursor.isNull());
    const QRectF imageRect = editor->imageRectAt(imageCursor);
    QVERIFY(!imageRect.isNull());
    QVERIFY(editor->selectImageAt(imageRect.center()));
    QVERIFY(editor->hasSelectedImage());
    QVERIFY(!editor->imageSelectionTarget().isNull());

    struct DialogProbe
    {
        bool called = false;
        bool focusMoved = false;
        bool statePreserved = false;
        bool selectionCleared = false;
        bool restored = false;
        bool changed = false;
        QString savedPath;
    };
    DialogProbe probe;
    enum class DialogStage { Replace, CancelReplace, Insert, CancelInsert };
    DialogStage stage = DialogStage::Replace;

    auto simulateNativeDialog = [&](const QString &sourcePath) {
        shell.beginExternalDialog();
        QWindow dialogWindow;
        dialogWindow.setTitle(QStringLiteral("native-image-dialog"));
        dialogWindow.resize(220, 140);
        dialogWindow.show();
        dialogWindow.requestActivate();
        for (int attempt = 0; attempt < 50
             && QGuiApplication::focusWindow() != &dialogWindow; ++attempt) {
            QTest::qWait(10);
        }
        settle(30);
        probe.focusMoved = QGuiApplication::focusWindow() == &dialogWindow;
        probe.statePreserved = model->active() && model->editing()
            && model->chromeVisible() && !editor->isReadOnly();
        probe.selectionCleared = !editor->hasSelectedImage();
        dialogWindow.hide();
        settle(20);
        shell.endExternalDialog();
        probe.restored = editor->hasSelectedImage();
        if (sourcePath.isEmpty())
            return;
        const QString saved = store.addAttachment(noteId, sourcePath);
        if (saved.isEmpty())
            return;
        bool mutated = false;
        if (!editor->isReadOnly()) {
            if (stage == DialogStage::Replace)
                mutated = editor->replaceImagePath(saved);
            else if (stage == DialogStage::Insert)
                mutated = editor->insertImagePath(saved);
        }
        if (mutated) {
            probe.changed = true;
            probe.savedPath = saved;
            if (!attachmentPaths.contains(saved))
                attachmentPaths.append(saved);
            shell.flushSave();
        }
    };

    QObject::connect(&shell, &QmlNoteWindowShell::imageReplaceRequested, &shell,
                     [&] {
                         probe = DialogProbe{};
                         probe.called = true;
                         simulateNativeDialog(stage == DialogStage::CancelReplace
                                                  ? QString() : replacementSource);
                     });
    QObject::connect(&shell, &QmlNoteWindowShell::imageInsertRequested, &shell,
                     [&] {
                         probe = DialogProbe{};
                         probe.called = true;
                         simulateNativeDialog(stage == DialogStage::CancelInsert
                                                  ? QString() : insertedSource);
                     });

    // Replacement: a native dialog steals focus while its provider runs.
    // Editing/chrome stay active, the saved image target is restored, and the
    // replacement writes the new <img> source and attachment through save.
    stage = DialogStage::Replace;
    editor->requestImageReplace();
    settle(30);
    QVERIFY(probe.called);
    QVERIFY(probe.focusMoved);
    QVERIFY(probe.statePreserved);
    QVERIFY(probe.selectionCleared);
    QVERIFY(probe.restored);
    QVERIFY(probe.changed);
    QVERIFY(!shell.externalDialogActive());
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(!editor->isReadOnly());
    QVERIFY(editor->hasSelectedImage());
    const QString replacementPath = probe.savedPath;
    QVERIFY(!replacementPath.isEmpty());
    QVERIFY(replacementPath != firstSaved);
    QVERIFY(QFile::exists(replacementPath));
    QVERIFY(editor->noteHtml().contains(QUrl::fromLocalFile(replacementPath).toString()));
    QVERIFY(!editor->noteHtml().contains(QUrl::fromLocalFile(firstSaved).toString()));
    {
        const QList<Note> stored = store.loadAll();
        QCOMPARE(stored.size(), 1);
        QVERIFY(stored.first().contentHtml.contains(
            QUrl::fromLocalFile(replacementPath).toString()));
        QVERIFY(stored.first().attachments.contains(replacementPath));
    }

    // Cancelled replacement: focus loss is guarded, selection is restored and
    // neither the document nor stored note changes.
    QTextCursor replacedCursor = findImageCursor(editor);
    QVERIFY(!replacedCursor.isNull());
    QVERIFY(editor->selectImageAt(editor->imageRectAt(replacedCursor).center()));
    QVERIFY(editor->hasSelectedImage());
    const QString htmlBeforeCancel = editor->noteHtml();
    const Note storedBeforeCancel = store.loadAll().first();
    stage = DialogStage::CancelReplace;
    editor->requestImageReplace();
    settle(30);
    QVERIFY(probe.called);
    QVERIFY(probe.focusMoved);
    QVERIFY(probe.statePreserved);
    QVERIFY(probe.selectionCleared);
    QVERIFY(probe.restored);
    QVERIFY(!probe.changed);
    QVERIFY(!shell.externalDialogActive());
    QCOMPARE(editor->noteHtml(), htmlBeforeCancel);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(!editor->isReadOnly());
    QVERIFY(editor->hasSelectedImage());
    {
        const QList<Note> stored = store.loadAll();
        QCOMPARE(stored.size(), 1);
        QCOMPARE(stored.first().contentHtml, storedBeforeCancel.contentHtml);
        QCOMPARE(stored.first().attachments, storedBeforeCancel.attachments);
    }

    // Insertion: same focus-loss guard keeps the document editable so the
    // selected file is inserted and persisted with its managed attachment.
    QTextCursor endCursor(editor->document());
    endCursor.movePosition(QTextCursor::End);
    editor->setTextCursor(endCursor);
    const QString htmlBeforeInsert = editor->noteHtml();
    stage = DialogStage::Insert;
    model->triggerAction(int(NoteWindowViewModel::Action::Image));
    settle(30);
    QVERIFY(probe.called);
    QVERIFY(probe.focusMoved);
    QVERIFY(probe.statePreserved);
    QVERIFY(probe.changed);
    QVERIFY(!shell.externalDialogActive());
    const QString insertedPath = probe.savedPath;
    QVERIFY(!insertedPath.isEmpty());
    QVERIFY(QFile::exists(insertedPath));
    QVERIFY(editor->noteHtml().contains(QUrl::fromLocalFile(insertedPath).toString()));
    QVERIFY(editor->noteHtml() != htmlBeforeInsert);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(!editor->isReadOnly());
    {
        const QList<Note> stored = store.loadAll();
        QCOMPARE(stored.size(), 1);
        QVERIFY(stored.first().contentHtml.contains(
            QUrl::fromLocalFile(insertedPath).toString()));
        QVERIFY(stored.first().attachments.contains(insertedPath));
    }

    // Cancelled insertion: no document/store change and editing remains usable.
    const QString htmlBeforeCancelInsert = editor->noteHtml();
    const Note storedBeforeCancelInsert = store.loadAll().first();
    stage = DialogStage::CancelInsert;
    model->triggerAction(int(NoteWindowViewModel::Action::Image));
    settle(30);
    QVERIFY(probe.called);
    QVERIFY(probe.focusMoved);
    QVERIFY(probe.statePreserved);
    QVERIFY(!probe.changed);
    QVERIFY(!shell.externalDialogActive());
    QCOMPARE(editor->noteHtml(), htmlBeforeCancelInsert);
    QVERIFY(model->active());
    QVERIFY(model->editing());
    QVERIFY(!editor->isReadOnly());
    {
        const QList<Note> stored = store.loadAll();
        QCOMPARE(stored.size(), 1);
        QCOMPARE(stored.first().contentHtml, storedBeforeCancelInsert.contentHtml);
        QCOMPARE(stored.first().attachments, storedBeforeCancelInsert.attachments);
    }

    // The editor remains editable after all dialog flows.
    editor->forceActiveFocus(Qt::OtherFocusReason);
    editor->setCursorPosition(0);
    editor->insertPlainText(QStringLiteral("Z"));
    settle(20);
    shell.flushSave();
    settle();
    QVERIFY(lastSaved.plainText.contains(QStringLiteral("Z")));
    QVERIFY(store.loadAll().first().plainText.contains(QStringLiteral("Z")));
    verifyClean(shell);
}

QTEST_MAIN(TestQmlNoteShell)
#include "tst_qml_note_shell.moc"
