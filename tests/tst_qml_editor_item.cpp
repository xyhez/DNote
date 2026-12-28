#include "NoteEditorItem.h"
#include "NoteEditorMetrics.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFocusEvent>
#include <QGuiApplication>
#include <QImage>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QScopedPointer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextLayout>
#include <QTextList>
#include <QTextTable>
#include <QWheelEvent>
#include <qqml.h>

using namespace NoteEditorMetrics;

namespace {

class TestEditorItem : public NoteEditorItem
{
public:
    using NoteEditorItem::NoteEditorItem;
    using NoteEditorItem::dragEnterEvent;
    using NoteEditorItem::dropEvent;
    using NoteEditorItem::focusInEvent;
    using NoteEditorItem::focusOutEvent;
    using NoteEditorItem::inputMethodEvent;
    using NoteEditorItem::keyPressEvent;
    using NoteEditorItem::mouseDoubleClickEvent;
    using NoteEditorItem::mouseMoveEvent;
    using NoteEditorItem::mousePressEvent;
    using NoteEditorItem::mouseReleaseEvent;
    using NoteEditorItem::wheelEvent;

    QSGTexture *createTextureForImage(const QImage &image) override
    {
        if (m_failNextTextureUploads > 0) {
            --m_failNextTextureUploads;
            ++m_textureUploadFailures;
            return nullptr;
        }
        return NoteEditorItem::createTextureForImage(image);
    }

    int m_failNextTextureUploads = 0;
    int m_textureUploadFailures = 0;
};

void sendKey(TestEditorItem &item, int key, Qt::KeyboardModifiers mods = Qt::NoModifier,
             const QString &text = QString())
{
    QKeyEvent press(QEvent::KeyPress, key, mods, text);
    item.keyPressEvent(&press);
}

void sendChar(TestEditorItem &item, QChar ch, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    int key = 0;
    if (ch == QLatin1Char(' '))
        key = Qt::Key_Space;
    else if (ch == QLatin1Char('/'))
        key = Qt::Key_Slash;
    else if (ch == QLatin1Char('.'))
        key = Qt::Key_Period;
    else if (ch == QLatin1Char('-'))
        key = Qt::Key_Minus;
    else if (ch == QLatin1Char('`'))
        key = Qt::Key_QuoteLeft;
    else if (ch.isLetterOrNumber())
        key = ch.toUpper().unicode();
    sendKey(item, key, mods, QString(ch));
}

void typeText(TestEditorItem &item, const QString &text)
{
    for (const QChar ch : text)
        sendChar(item, ch);
}

void sendMouse(TestEditorItem &item, QEvent::Type type, const QPointF &pos,
               Qt::MouseButton button, Qt::MouseButtons buttons,
               Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent event(type, pos, pos, pos, button, buttons, mods);
    switch (type) {
    case QEvent::MouseButtonPress: item.mousePressEvent(&event); break;
    case QEvent::MouseButtonRelease: item.mouseReleaseEvent(&event); break;
    case QEvent::MouseMove: item.mouseMoveEvent(&event); break;
    case QEvent::MouseButtonDblClick: item.mouseDoubleClickEvent(&event); break;
    default: break;
    }
}

void sendIme(TestEditorItem &item, const QString &preedit, const QString &commit)
{
    if (!preedit.isEmpty()) {
        QList<QInputMethodEvent::Attribute> attrs;
        attrs.append(QInputMethodEvent::Attribute(QInputMethodEvent::Cursor,
                                                  int(preedit.size()), 1, QVariant()));
        QInputMethodEvent ime(preedit, attrs);
        if (!commit.isEmpty())
            ime.setCommitString(commit);
        item.inputMethodEvent(&ime);
        return;
    }
    QInputMethodEvent ime;
    if (!commit.isEmpty())
        ime.setCommitString(commit);
    item.inputMethodEvent(&ime);
}

QTextCursor findImageCursor(NoteEditorItem &item)
{
    for (QTextBlock block = item.document()->firstBlock(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (fragment.isValid() && fragment.charFormat().isImageFormat()) {
                QTextCursor cursor(item.document());
                cursor.setPosition(fragment.position());
                return cursor;
            }
        }
    }
    return QTextCursor();
}

QTextTable *findTable(NoteEditorItem &item)
{
    for (QTextFrame *frame : item.document()->rootFrame()->childFrames()) {
        if (auto *table = qobject_cast<QTextTable *>(frame))
            return table;
    }
    return nullptr;
}

void setTodoLevel(NoteEditorItem &item, int blockNumber, int level)
{
    QTextBlock block = item.document()->findBlockByNumber(blockNumber);
    QTextCursor cursor(block);
    QTextBlockFormat format = cursor.blockFormat();
    format.setLeftMargin(TodoGutter + level * TodoIndentStep);
    applyBlockLineHeight(format, 11);
    cursor.setBlockFormat(format);
}

void selectRange(NoteEditorItem &item, int start, int length)
{
    QTextCursor cursor(item.document());
    cursor.setPosition(start);
    cursor.setPosition(start + length, QTextCursor::KeepAnchor);
    item.setTextCursor(cursor);
}

} // namespace

class TestQmlEditorItem : public QObject
{
    Q_OBJECT
private slots:
    void loadHtmlAndPlainTextRoundTrip();
    void formattingCommands();
    void markdownRoundTripAndPaste();
    void markdownEdgeCases();
    void clipboardCopyCutAndMarkdown();
    void todoFoldingAndCollapseRoundTrip();
    void todoEnterAndTriangleClick();
    void findTextNavigationAndHighlights();
    void slashMenuTypingAndUndo();
    void slashMenuManualInsert();
    void keyboardEditingAndSelection();
    void keyboardShortcutsAndMarkdownShortcuts();
    void markdownPrefixShortcuts();
    void viewModeReadOnlyAndEditRequests();
    void enterKeepsViewportPosition();
    void enterAfterHeadingStartsBody();
    void mouseSelectionAndDoubleClick();
    void mouseWheelAndContentY();
    void inputMethodPreeditCommitAndQueries();
    void imageInsertSelectResizeReplaceRoundTrip();
    void imageMissingPlaceholderAndPasteSignal();
    void noteColorPaletteAndBackground();
    void signalsDirtyAndSave();
    void renderingAndQmlRegistration();
    void linkActivationAndInsertion();
    void fontsLineHeightsAndLegacyLayout();
    void chromeVisibilityAndDocumentLayout();
    void quickWindowRendersAndReceivesIme();
    void htmlSanitizationBlocksBypassVectors();
    void staleImageCursorState();
    void linkEditingSynchronizesAnchors();
    void todoCheckboxInViewAndFoldedParent();
    void listIndentRespectsTableBoundaries();
    void readOnlyReleasesFocusAndHidesCaret();
    void renderCacheAndPerformanceCounters();
    void dragDropAndPreeditSelectionNewline();
    void paintNodeRebuildAndUploadRetry();
    void longCodeBlockScrollGeometryAndLineNumbers();
};

void TestQmlEditorItem::loadHtmlAndPlainTextRoundTrip()
{
    TestEditorItem item;
    item.loadHtml(QStringLiteral("<p>你好 DNote</p>"));
    QCOMPARE(item.toPlainText().trimmed(), QStringLiteral("你好 DNote"));
    QVERIFY(item.noteHtml().contains(QStringLiteral("你好 DNote")));

    item.loadHtml(QStringLiteral("<script>alert(1)</script><p><a href=\"javascript:alert(1)\">bad</a>"
                                 "<a href=\"https://example.com\">good</a></p>"));
    QVERIFY(!item.noteHtml().contains(QStringLiteral("<script")));
    QTextDocument *doc = item.document();
    bool foundGood = false;
    bool foundUnsafeAnchor = false;
    for (QTextBlock block = doc->firstBlock(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            if (fragment.text().contains(QStringLiteral("good"))
                && fragment.charFormat().anchorHref() == QStringLiteral("https://example.com")) {
                foundGood = true;
            }
            if (fragment.text().contains(QStringLiteral("bad"))
                && fragment.charFormat().anchorHref().contains(QStringLiteral("javascript"))) {
                foundUnsafeAnchor = true;
            }
        }
    }
    QVERIFY(foundGood);
    QVERIFY(!foundUnsafeAnchor);

    item.setPlainText(QStringLiteral("第一行\n第二行"));
    QCOMPARE(item.document()->blockCount(), 2);
    QCOMPARE(item.toPlainText(), QStringLiteral("第一行\n第二行"));

    item.loadHtml(QString());
    QVERIFY(item.toPlainText().isEmpty());
    QVERIFY(item.showsPlaceholder());
}

void TestQmlEditorItem::formattingCommands()
{
    TestEditorItem item;
    item.setPlainText(QStringLiteral("hello"));
    item.selectAll();
    item.toggleBold();
    QVERIFY(item.bold());
    const QString html = item.noteHtml();
    QVERIFY(html.contains(QStringLiteral("font-weight:700"))
            || html.contains(QStringLiteral("font-weight:bold")));

    item.toggleItalic();
    item.toggleUnderline();
    item.toggleStrike();
    QVERIFY(item.italic());
    QVERIFY(item.underline());
    QVERIFY(item.strike());
    item.clearFormatting();
    QVERIFY(!item.bold());
    QVERIFY(!item.italic());
    QVERIFY(!item.underline());
    QVERIFY(!item.strike());

    item.setHeadingLevel(1);
    QCOMPARE(item.headingLevel(), 1);
    item.setHeadingLevel(0);
    QCOMPARE(item.headingLevel(), 0);

    item.setPlainText(QStringLiteral("task"));
    item.setCursorPosition(0);
    item.toggleTodo();
    QVERIFY(item.toPlainText().startsWith(QStringLiteral("☐ ")));
    QVERIFY(item.inTodo());

    TestEditorItem listItem;
    listItem.setPlainText(QStringLiteral("one\ntwo"));
    listItem.selectAll();
    listItem.toggleBulletList();
    QVERIFY(listItem.inList());
    QCOMPARE(listItem.listStyle(), int(QTextListFormat::ListDisc));
    for (QTextBlock block = listItem.document()->firstBlock(); block.isValid(); block = block.next())
        QVERIFY(block.textList() != nullptr);

    TestEditorItem ordered;
    ordered.setPlainText(QStringLiteral("一\n二"));
    ordered.selectAll();
    ordered.toggleNumberList();
    QVERIFY(ordered.inList());
    QCOMPARE(ordered.listStyle(), int(QTextListFormat::ListDecimal));

    TestEditorItem quoted;
    quoted.setPlainText(QStringLiteral("quoted"));
    quoted.toggleQuote();
    QVERIFY(quoted.inQuote());
    QVERIFY(!quoted.showsPlaceholder());
    quoted.toggleQuote();
    QVERIFY(!quoted.inQuote());

    TestEditorItem code;
    code.setPlainText(QStringLiteral("code"));
    code.toggleCodeBlock();
    QVERIFY(code.inCodeBlock());
    code.toggleCodeBlock();
    QVERIFY(!code.inCodeBlock());

    TestEditorItem inlineCode;
    inlineCode.setPlainText(QStringLiteral("前 代码 后"));
    QTextCursor selection(inlineCode.document());
    selection.setPosition(2);
    selection.setPosition(4, QTextCursor::KeepAnchor);
    inlineCode.setTextCursor(selection);
    inlineCode.toggleInlineCode();
    QCOMPARE(inlineCode.toPlainText(), QStringLiteral("前 代码 后"));
    QTextDocument *doc = inlineCode.document();
    bool fixed = false;
    for (int i = 0; i < doc->characterCount(); ++i) {
        QTextCursor p(doc);
        p.setPosition(i + 1);
        if (p.charFormat().fontFixedPitch()) {
            fixed = true;
            break;
        }
    }
    QVERIFY(fixed);
    QCOMPARE(inlineCode.noteMarkdown(), QStringLiteral("前 `代码` 后"));

    TestEditorItem aligned;
    aligned.setPlainText(QStringLiteral("first\nsecond"));
    aligned.selectAll();
    aligned.setTextAlignment(Qt::AlignHCenter);
    QCOMPARE(aligned.textAlignment(), Qt::AlignHCenter);
    for (QTextBlock block = aligned.document()->firstBlock(); block.isValid(); block = block.next())
        QCOMPARE(block.blockFormat().alignment() & Qt::AlignHCenter, Qt::AlignHCenter);
    TestEditorItem restored;
    restored.loadHtml(aligned.noteHtml());
    restored.setTextCursor(QTextCursor(restored.document()->firstBlock()));
    QCOMPARE(restored.textAlignment(), Qt::AlignHCenter);

    TestEditorItem undoItem;
    undoItem.setPlainText(QStringLiteral("abc"));
    undoItem.selectAll();
    undoItem.toggleBold();
    QVERIFY(undoItem.bold());
    undoItem.undo();
    QTextCursor boldProbe(undoItem.document());
    boldProbe.setPosition(1);
    QVERIFY(boldProbe.charFormat().fontWeight() < QFont::Bold);
    undoItem.redo();
    boldProbe.setPosition(1);
    QVERIFY(boldProbe.charFormat().fontWeight() >= QFont::Bold);

    // Fonts and font sizes.
    TestEditorItem fontItem;
    fontItem.setPlainText(QStringLiteral("abc"));
    QTextCursor colorSelection(fontItem.document());
    colorSelection.setPosition(1);
    colorSelection.setPosition(2, QTextCursor::KeepAnchor);
    fontItem.setTextCursor(colorSelection);
    fontItem.setTextColor(QColor(QStringLiteral("#A3273A")));
    fontItem.setSelectionFontPointSize(20);
    QTextCursor colored(fontItem.document());
    colored.setPosition(2);
    QCOMPARE(colored.charFormat().foreground().color(), QColor(QStringLiteral("#A3273A")));
    QCOMPARE(qRound(colored.charFormat().fontPointSize()), 20);
    fontItem.setTextColor(QColor());
    fontItem.setSelectionFontPointSize(0);
    colored.setPosition(2);
    QCOMPARE(colored.charFormat().foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);
    QCOMPARE(qRound(colored.charFormat().fontPointSize()), 11);
    fontItem.setHighlight(QColor(QStringLiteral("#FFE58A")));
    colored.setPosition(2);
    QCOMPARE(colored.charFormat().background().color(), QColor(QStringLiteral("#FFE58A")));

    TestEditorItem baseSize;
    baseSize.loadHtml(QStringLiteral("<p>hello</p>"));
    baseSize.setBaseFontPointSize(18);
    QTextCursor sizeProbe(baseSize.document()->firstBlock());
    sizeProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(sizeProbe.charFormat().fontPointSize(), 18.0);

    TestEditorItem tableItem;
    tableItem.setPlainText(QStringLiteral("before"));
    tableItem.setCursorPosition(6);
    tableItem.insertTable(3, 3);
    QVERIFY(tableItem.inTable());
    QTextTable *table = findTable(tableItem);
    QVERIFY(table);
    QCOMPARE(table->rows(), 3);
    QCOMPARE(table->columns(), 3);
    QCOMPARE(table->format().toTableFormat().headerRowCount(), 1);
    tableItem.addTableRowAfter();
    QCOMPARE(table->rows(), 4);
    tableItem.addTableColumnAfter();
    QCOMPARE(table->columns(), 4);
    tableItem.toggleTableHeaderRow();
    QCOMPARE(table->format().toTableFormat().headerRowCount(), 0);
    tableItem.deleteTableRow();
    QCOMPARE(table->rows(), 3);
    tableItem.deleteTableColumn();
    QCOMPARE(table->columns(), 3);
    tableItem.setTextCursor(table->cellAt(1, 1).firstCursorPosition());
    tableItem.insertPlainText(QStringLiteral("cell"));
    TestEditorItem tableRestored;
    tableRestored.loadHtml(tableItem.noteHtml());
    QTextTable *restoredTable = findTable(tableRestored);
    QVERIFY(restoredTable);
    QCOMPARE(restoredTable->cellAt(1, 1).firstCursorPosition().block().text(),
             QStringLiteral("cell"));
    tableRestored.setTextCursor(restoredTable->cellAt(1, 1).firstCursorPosition());
    tableRestored.deleteTable();
    QVERIFY(!tableRestored.inTable());
    QVERIFY(!findTable(tableRestored));
}

void TestQmlEditorItem::markdownRoundTripAndPaste()
{
    TestEditorItem editor;
    const QString source = QStringLiteral(
        "# 标题\n\n"
        "**粗体** 与 [链接](https://example.com)\n\n"
        "- 甲\n- 乙\n\n"
        "> 引用\n\n"
        "- [ ] 待办\n- [x] 完成\n\n"
        "| 名称 | 值 |\n| --- | --- |\n| A | 1 |\n\n"
        "```cpp\nint x = 1;\n```\n\n"
        "---");
    editor.loadMarkdown(source);
    QCOMPARE(editor.noteMarkdown(), QStringLiteral(
        "# 标题\n\n"
        "**粗体** 与 [链接](https://example.com)\n\n"
        "- 甲\n- 乙\n\n"
        "> 引用\n\n"
        "- [ ] 待办\n- [x] 完成\n\n"
        "| 名称 | 值 |\n| --- | --- |\n| A | 1 |\n\n"
        "```\nint x = 1;\n```\n\n"
        "---"));
    QTextTable *table = findTable(editor);
    QVERIFY(table);
    QCOMPARE(table->rows(), 2);
    QCOMPARE(table->columns(), 2);
    QCOMPARE(table->cellAt(1, 1).firstCursorPosition().block().text(), QStringLiteral("1"));

    TestEditorItem pasted;
    pasted.setWidth(400);
    pasted.setHeight(300);
    auto *mime = new QMimeData;
    mime->setText(QStringLiteral("# 标题\n- 甲\n- 乙"));
    QGuiApplication::clipboard()->setMimeData(mime);
    pasted.paste();
    QCOMPARE(pasted.document()->blockCount(), 3);
    QCOMPARE(pasted.document()->firstBlock().blockFormat().headingLevel(), 1);
    QCOMPARE(pasted.document()->firstBlock().text(), QStringLiteral("标题"));
    QTextBlock second = pasted.document()->findBlockByNumber(1);
    QTextBlock third = pasted.document()->findBlockByNumber(2);
    QVERIFY(second.textList());
    QCOMPARE(second.textList(), third.textList());

    TestEditorItem rich;
    rich.setWidth(500);
    rich.setHeight(400);
    auto *richMime = new QMimeData;
    richMime->setHtml(QStringLiteral(
        "<h2 style=\"color:#ff0000\">HTML 标题</h2>"
        "<p><span style=\"color:#ff0000\">HTML 文本</span></p>"));
    richMime->setText(QStringLiteral(
        "# Markdown 标题\n\n- 甲\n- 乙\n\n**粗体**\n\n"
        "| A | B |\n| --- | --- |\n| 1 | 2 |\n\n"
        "```cpp\nint x = 1;\n```"));
    QGuiApplication::clipboard()->setMimeData(richMime);
    rich.paste();
    QCOMPARE(rich.document()->firstBlock().text(), QStringLiteral("Markdown 标题"));
    QCOMPARE(rich.document()->firstBlock().blockFormat().headingLevel(), 1);
    QVERIFY(!rich.toPlainText().contains(QStringLiteral("HTML 标题")));
    QVERIFY(!rich.toPlainText().contains(QStringLiteral("```")));
    QVERIFY(!rich.toPlainText().contains(QStringLiteral("| ---")));
    bool foundList = false;
    bool foundBold = false;
    bool foundCode = false;
    for (QTextBlock block = rich.document()->firstBlock(); block.isValid(); block = block.next()) {
        if (block.text() == QStringLiteral("甲") && block.textList())
            foundList = true;
        if (block.text() == QStringLiteral("粗体")) {
            QTextCursor probe(block);
            probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            foundBold = probe.charFormat().fontWeight() >= QFont::Bold;
            QCOMPARE(probe.charFormat().foreground().color(),
                     Theme::notePalette(NoteColor::Yellow).ink);
        }
        if (block.text() == QStringLiteral("int x = 1;")) {
            QTextCursor probe(block);
            probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            foundCode = probe.charFormat().fontFixedPitch();
        }
    }
    QVERIFY(foundList);
    QVERIFY(foundBold);
    QVERIFY(foundCode);
    QTextTable *richTable = findTable(rich);
    QVERIFY(richTable);
    QCOMPARE(richTable->rows(), 2);
    QCOMPARE(richTable->columns(), 2);
    QCOMPARE(richTable->cellAt(1, 0).firstCursorPosition().block().text(), QStringLiteral("1"));
    rich.undo();
    QVERIFY(rich.toPlainText().isEmpty());
}

void TestQmlEditorItem::markdownEdgeCases()
{
    TestEditorItem imageEditor;
    imageEditor.setWidth(400);
    imageEditor.setHeight(300);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath = directory.path() + QStringLiteral("/mdimage.png");
    QImage image(20, 20, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(imagePath));
    QVERIFY(imageEditor.insertImagePath(imagePath));
    QCOMPARE(imageEditor.noteMarkdown(), QStringLiteral("![](%1)").arg(imagePath));

    TestEditorItem soft;
    soft.setPlainText(QStringLiteral("第一行"));
    soft.setCursorPosition(soft.toPlainText().size());
    sendKey(soft, Qt::Key_Return, Qt::ShiftModifier);
    typeText(soft, QStringLiteral("第二行"));
    QCOMPARE(soft.noteMarkdown(), QStringLiteral("第一行  \n第二行"));

    TestEditorItem softHeading;
    softHeading.setPlainText(QStringLiteral("第一行"));
    softHeading.setCursorPosition(softHeading.toPlainText().size());
    sendKey(softHeading, Qt::Key_Return, Qt::ShiftModifier);
    typeText(softHeading, QStringLiteral("# 标题"));
    QCOMPARE(softHeading.noteMarkdown(), QStringLiteral("第一行  \n\\# 标题"));

    TestEditorItem todoEditor;
    todoEditor.setPlainText(QStringLiteral("☐ 父\n☐ 子\n普通"));
    setTodoLevel(todoEditor, 1, 1);
    todoEditor.setCursorPosition(todoEditor.document()->findBlockByNumber(0).position());
    sendKey(todoEditor, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(!todoEditor.document()->findBlockByNumber(1).isVisible());
    QVERIFY(todoEditor.noteMarkdown().contains(QStringLiteral("- [ ] 父\n    - [ ] 子")));

    TestEditorItem strict;
    strict.setPlainText(QStringLiteral("第一行"));
    strict.setCursorPosition(strict.toPlainText().size());
    sendKey(strict, Qt::Key_Return, Qt::ShiftModifier);
    sendChar(strict, QLatin1Char('#'));
    sendChar(strict, QLatin1Char(' '));
    typeText(strict, QStringLiteral("标题"));
    QCOMPARE(strict.noteMarkdown(), QStringLiteral("第一行  \n\\# 标题"));

    TestEditorItem slashLiteral;
    slashLiteral.setPlainText(QStringLiteral("a"));
    slashLiteral.setCursorPosition(1);
    auto *mime = new QMimeData;
    mime->setText(QStringLiteral("[x](javascript:alert(1))"));
    QGuiApplication::clipboard()->setMimeData(mime);
    slashLiteral.paste();
    QVERIFY(slashLiteral.toPlainText().contains(QStringLiteral("[x](javascript:alert(1))")));
}

void TestQmlEditorItem::clipboardCopyCutAndMarkdown()
{
    TestEditorItem item;
    item.setPlainText(QStringLiteral("first line\nsecond line"));
    QTextCursor selection(item.document());
    selection.setPosition(0);
    selection.setPosition(5, QTextCursor::KeepAnchor);
    item.setTextCursor(selection);
    item.copy();
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    QVERIFY(mime);
    QCOMPARE(mime->text(), QStringLiteral("first"));
    QVERIFY(mime->hasHtml());
    QVERIFY(mime->html().contains(QStringLiteral("first")));

    item.copyMarkdown();
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("first line\n\nsecond line"));

    item.cut();
    QCOMPARE(item.toPlainText(), QStringLiteral(" line\nsecond line"));
    item.undo();
    QCOMPARE(item.toPlainText(), QStringLiteral("first line\nsecond line"));

    selectRange(item, 0, 5);
    sendKey(item, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("first"));
    item.setCursorPosition(item.toPlainText().size());
    sendKey(item, Qt::Key_V, Qt::ControlModifier);
    QCOMPARE(item.toPlainText(), QStringLiteral("first line\nsecond linefirst"));
    sendKey(item, Qt::Key_X, Qt::ControlModifier);
    // Cursor is collapsed, so Ctrl+X does not remove anything.
    QCOMPARE(item.toPlainText(), QStringLiteral("first line\nsecond linefirst"));

    auto *mimePaste = new QMimeData;
    mimePaste->setText(QStringLiteral("https://example.com/docs"));
    QGuiApplication::clipboard()->setMimeData(mimePaste);
    TestEditorItem pasteItem;
    pasteItem.paste();
    QTextCursor linkProbe(pasteItem.document());
    linkProbe.setPosition(1);
    QVERIFY(linkProbe.charFormat().isAnchor());
    QCOMPARE(linkProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/docs"));

    auto *prose = new QMimeData;
    prose->setText(QStringLiteral("参见 https://example.com/docs 说明"));
    QGuiApplication::clipboard()->setMimeData(prose);
    pasteItem.setPlainText(QString());
    pasteItem.paste();
    QTextCursor proseProbe(pasteItem.document());
    proseProbe.setPosition(4);
    QVERIFY(proseProbe.charFormat().isAnchor());
    QCOMPARE(proseProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/docs"));
}

void TestQmlEditorItem::todoFoldingAndCollapseRoundTrip()
{
    TestEditorItem editor;
    editor.setWidth(400);
    editor.setHeight(300);
    editor.setPlainText(QStringLiteral("☐ a\n☐ b\n☐ c"));
    setTodoLevel(editor, 1, 1);
    setTodoLevel(editor, 2, 2);
    editor.setCursorPosition(editor.document()->findBlockByNumber(0).position());
    QVERIFY(!editor.isTodoCollapsed(editor.document()->findBlockByNumber(0)));
    const qreal expandedHeight = editor.document()->size().height();

    sendKey(editor, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(editor.document()->findBlockByNumber(0).isVisible());
    QVERIFY(!editor.document()->findBlockByNumber(1).isVisible());
    QVERIFY(!editor.document()->findBlockByNumber(2).isVisible());
    QCOMPARE(editor.collapsedTodoIndexes(), QStringList{QStringLiteral("0")});
    QVERIFY(editor.document()->size().height() < expandedHeight);

    const QString html = editor.noteHtml();
    TestEditorItem restored;
    restored.loadHtml(html);
    QCOMPARE(restored.todoLevel(restored.document()->findBlockByNumber(1)), 1);
    QCOMPARE(restored.todoLevel(restored.document()->findBlockByNumber(2)), 2);
    QVERIFY(restored.document()->findBlockByNumber(1).isVisible());
    restored.applyCollapsedTodos(editor.collapsedTodoIndexes());
    QVERIFY(!restored.document()->findBlockByNumber(1).isVisible());
    QVERIFY(!restored.document()->findBlockByNumber(2).isVisible());

    restored.applyCollapsedTodos({QStringLiteral("0"), QStringLiteral("7"), QStringLiteral("x")});
    // This snippet only validates invalid ordinals are ignored on a fresh doc.
    TestEditorItem stale;
    stale.setPlainText(QStringLiteral("☐ a\n☐ b"));
    stale.applyCollapsedTodos({QStringLiteral("0"), QStringLiteral("7"), QStringLiteral("x")});
    QVERIFY(stale.document()->findBlockByNumber(1).isVisible());
    QCOMPARE(stale.collapsedTodoIndexes(), QStringList());

    TestEditorItem undoItem;
    undoItem.setPlainText(QStringLiteral("☐ a\n☐ b"));
    setTodoLevel(undoItem, 1, 1);
    undoItem.setCursorPosition(0);
    sendKey(undoItem, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(!undoItem.document()->findBlockByNumber(1).isVisible());
    undoItem.undo();
    QVERIFY(undoItem.document()->findBlockByNumber(1).isVisible());
}

void TestQmlEditorItem::todoEnterAndTriangleClick()
{
    TestEditorItem nested;
    nested.setPlainText(QStringLiteral("☐ a\n☐ "));
    setTodoLevel(nested, 1, 2);
    nested.setCursorPosition(nested.document()->findBlockByNumber(1).position()
                             + nested.document()->findBlockByNumber(1).length() - 1);
    sendKey(nested, Qt::Key_Return);
    QCOMPARE(nested.todoLevel(nested.document()->findBlockByNumber(1)), 1);
    QVERIFY(nested.inTodo());
    QCOMPARE(nested.textCursor().positionInBlock(), 2);
    sendKey(nested, Qt::Key_Return);
    QCOMPARE(nested.todoLevel(nested.document()->findBlockByNumber(1)), 0);
    sendKey(nested, Qt::Key_Return);
    QVERIFY(!nested.inTodo());

    TestEditorItem fold;
    fold.setWidth(400);
    fold.setHeight(300);
    fold.setPlainText(QStringLiteral("☐ a\n☐ b"));
    setTodoLevel(fold, 1, 1);
    fold.setCursorPosition(0);
    const QTextBlock parent = fold.document()->findBlockByNumber(0);
    const QRectF rect = fold.cursorRect(QTextCursor(parent));
    const QPointF triangle(rect.left() - TodoGutter / 2.0, rect.top() + rect.height() / 2.0);
    sendMouse(fold, QEvent::MouseButtonPress, triangle, Qt::LeftButton, Qt::LeftButton);
    sendMouse(fold, QEvent::MouseButtonRelease, triangle, Qt::LeftButton, Qt::NoButton);
    QVERIFY(!fold.document()->findBlockByNumber(1).isVisible());
    QCOMPARE(fold.collapsedTodoIndexes(), QStringList{QStringLiteral("0")});
    QCOMPARE(parent.text(), QStringLiteral("☐ a"));
    QVERIFY(fold.isDirty());

    TestEditorItem tab;
    tab.setPlainText(QStringLiteral("☐ task"));
    tab.setCursorPosition(0);
    for (int i = 0; i < 5; ++i)
        sendKey(tab, Qt::Key_Tab);
    QCOMPARE(tab.textCursor().blockFormat().leftMargin(), 162.0);
    tab.selectAll();
    sendKey(tab, Qt::Key_Delete);
    QVERIFY(tab.document()->isEmpty());
    QCOMPARE(tab.textCursor().blockFormat().leftMargin(), 0.0);
    QVERIFY(tab.showsPlaceholder());

    TestEditorItem listTab;
    listTab.loadMarkdown(QStringLiteral("- 父\n- 子"));
    listTab.setCursorPosition(listTab.document()->findBlockByNumber(1).position() + 1);
    sendKey(listTab, Qt::Key_Tab);
    QVERIFY(listTab.document()->findBlockByNumber(1).textList() != nullptr);
    QCOMPARE(listTab.document()->findBlockByNumber(1).textList()->format().indent(), 2);
    QCOMPARE(listTab.noteMarkdown(), QStringLiteral("- 父\n    - 子"));
    sendKey(listTab, Qt::Key_Backtab);
    QVERIFY(listTab.document()->findBlockByNumber(1).textList() != nullptr);
    QCOMPARE(listTab.document()->findBlockByNumber(1).textList()->format().indent(), 1);
    QCOMPARE(listTab.noteMarkdown(), QStringLiteral("- 父\n- 子"));
}

void TestQmlEditorItem::findTextNavigationAndHighlights()
{
    TestEditorItem item;
    item.setPlainText(QStringLiteral("Alpha beta ALPHA gamma alpha"));
    QSignalSpy stateSpy(&item, &NoteEditorItem::findStateChanged);
    QVERIFY(item.findText(QStringLiteral("alpha")));
    QCOMPARE(item.findMatchCount(), 3);
    QCOMPARE(item.findCountText(), QStringLiteral("1/3"));
    QVERIFY(stateSpy.count() >= 1);
    QVERIFY(item.findNext());
    QCOMPARE(item.findCountText(), QStringLiteral("2/3"));
    QVERIFY(item.findPrev());
    QCOMPARE(item.findCountText(), QStringLiteral("1/3"));
    QVERIFY(item.findPrev());
    QCOMPARE(item.findCountText(), QStringLiteral("3/3"));
    QVERIFY(item.findNext());
    QCOMPARE(item.findCountText(), QStringLiteral("1/3"));

    item.findText(QStringLiteral("missing"));
    QCOMPARE(item.findMatchCount(), 0);
    QCOMPARE(item.findCountText(), QStringLiteral("无匹配"));
    item.clearFind();
    QCOMPARE(item.findQuery(), QString());
    QCOMPARE(item.findMatchCount(), 0);

    item.setEditing(false);
    QVERIFY(item.findText(QStringLiteral("hello")) == false);
    QVERIFY(item.findText(QStringLiteral("beta")));
    QCOMPARE(item.findMatchCount(), 1);
    QVERIFY(item.isReadOnly());
    item.clearFind();

    TestEditorItem unchanged;
    unchanged.setPlainText(QStringLiteral("Alpha beta"));
    const QString htmlBefore = unchanged.noteHtml();
    QVERIFY(!unchanged.isDirty());
    unchanged.findText(QStringLiteral("beta"));
    unchanged.clearFind();
    QCOMPARE(unchanged.noteHtml(), htmlBefore);
    QVERIFY(!unchanged.isDirty());
}

void TestQmlEditorItem::slashMenuTypingAndUndo()
{
    TestEditorItem item;
    item.setPlainText(QString());
    QSignalSpy slashSpy(&item, &NoteEditorItem::slashMenuChanged);
    QSignalSpy requestedSpy(&item, &NoteEditorItem::slashMenuRequested);
    sendChar(item, QLatin1Char('/'));
    QVERIFY(item.isSlashMenuVisible());
    QCOMPARE(item.slashMenuRowCount(), 16);
    QVERIFY(item.slashMenuTitles().contains(QStringLiteral("标题 1")));
    QVERIFY(item.slashMenuHints().contains(QStringLiteral("/1")));
    QCOMPARE(item.slashMenuFilter(), QString());
    QVERIFY(requestedSpy.count() >= 1);
    QVERIFY(slashSpy.count() >= 1);

    sendChar(item, QLatin1Char('1'));
    QVERIFY(item.isSlashMenuVisible());
    QCOMPARE(item.slashMenuRowCount(), 1);
    QCOMPARE(item.slashMenuFilter(), QStringLiteral("1"));
    sendKey(item, Qt::Key_Return);
    QVERIFY(!item.isSlashMenuVisible());
    QCOMPARE(item.headingLevel(), 1);
    QCOMPARE(item.toPlainText(), QString());

    item.undo();
    QCOMPARE(item.headingLevel(), 0);
    QCOMPARE(item.toPlainText(), QStringLiteral("/1"));

    TestEditorItem filter;
    filter.setPlainText(QString());
    sendChar(filter, QLatin1Char('/'));
    typeText(filter, QStringLiteral("代码"));
    QCOMPARE(filter.slashMenuRowCount(), 1);
    sendKey(filter, Qt::Key_Return);
    QVERIFY(!filter.isSlashMenuVisible());
    QVERIFY(filter.inCodeBlock());

    TestEditorItem escape;
    escape.setPlainText(QString());
    sendChar(escape, QLatin1Char('/'));
    QVERIFY(escape.isSlashMenuVisible());
    sendKey(escape, Qt::Key_Escape);
    QVERIFY(!escape.isSlashMenuVisible());

    TestEditorItem url;
    url.setPlainText(QStringLiteral("https:"));
    url.setCursorPosition(6);
    sendChar(url, QLatin1Char('/'));
    QVERIFY(!url.isSlashMenuVisible());
    QCOMPARE(url.toPlainText(), QStringLiteral("https:/"));

    TestEditorItem word;
    word.setPlainText(QStringLiteral("word"));
    word.setCursorPosition(4);
    sendChar(word, QLatin1Char('/'));
    QVERIFY(!word.isSlashMenuVisible());

    TestEditorItem view;
    view.setPlainText(QStringLiteral("text"));
    view.setEditing(false);
    const QString before = view.toPlainText();
    sendChar(view, QLatin1Char('/'));
    QVERIFY(!view.isSlashMenuVisible());
    QCOMPARE(view.toPlainText(), before);
}

void TestQmlEditorItem::slashMenuManualInsert()
{
    TestEditorItem item;
    item.setPlainText(QStringLiteral("abc"));
    item.setCursorPosition(3);
    item.openInsertMenu();
    QVERIFY(item.isSlashMenuVisible());
    QCOMPARE(item.slashMenuRowCount(), 16);
    item.setSlashSearchFilter(QStringLiteral("表格"));
    QCOMPARE(item.slashMenuRowCount(), 1);
    QCOMPARE(item.slashMenuTitles().value(0), QStringLiteral("表格"));
    item.activateSlashRow(0);
    QVERIFY(!item.isSlashMenuVisible());
    QVERIFY(item.inTable());
    QVERIFY(findTable(item));

    TestEditorItem shortcut;
    shortcut.setPlainText(QString());
    sendKey(shortcut, Qt::Key_Slash, Qt::ControlModifier);
    QVERIFY(shortcut.isSlashMenuVisible());
    QCOMPARE(shortcut.slashMenuRowCount(), 16);
    shortcut.closeSlashMenu();
    QVERIFY(!shortcut.isSlashMenuVisible());

    TestEditorItem remove;
    remove.setPlainText(QString());
    sendChar(remove, QLatin1Char('/'));
    sendChar(remove, QLatin1Char('1'));
    QCOMPARE(remove.toPlainText(), QStringLiteral("/1"));
    sendKey(remove, Qt::Key_Slash, Qt::ControlModifier);
    QCOMPARE(remove.toPlainText(), QString());
    QVERIFY(remove.isSlashMenuVisible());
    QVERIFY(remove.slashMenuFilter().isEmpty());
}

void TestQmlEditorItem::keyboardEditingAndSelection()
{
    TestEditorItem item;
    item.setPlainText(QStringLiteral("hello"));
    item.setCursorPosition(5);
    sendKey(item, Qt::Key_Backspace);
    QCOMPARE(item.toPlainText(), QStringLiteral("hell"));
    sendChar(item, QLatin1Char('o'));
    QCOMPARE(item.toPlainText(), QStringLiteral("hello"));
    sendKey(item, Qt::Key_Home);
    QCOMPARE(item.cursorPosition(), 0);
    sendKey(item, Qt::Key_End);
    QCOMPARE(item.cursorPosition(), 5);
    sendKey(item, Qt::Key_Left);
    QCOMPARE(item.cursorPosition(), 4);
    sendKey(item, Qt::Key_Left, Qt::ShiftModifier);
    QCOMPARE(item.selectedText(), QStringLiteral("l"));
    sendChar(item, QLatin1Char('X'));
    QCOMPARE(item.toPlainText(), QStringLiteral("helXo"));
    sendKey(item, Qt::Key_Delete);
    QCOMPARE(item.toPlainText(), QStringLiteral("helX"));
    sendKey(item, Qt::Key_Home);
    sendKey(item, Qt::Key_Delete);
    QCOMPARE(item.toPlainText(), QStringLiteral("elX"));

    TestEditorItem multi;
    multi.setPlainText(QStringLiteral("line1"));
    multi.setCursorPosition(5);
    sendKey(multi, Qt::Key_Return);
    QCOMPARE(multi.document()->blockCount(), 2);
    typeText(multi, QStringLiteral("line2"));
    QCOMPARE(multi.toPlainText(), QStringLiteral("line1\nline2"));
    sendKey(multi, Qt::Key_Return, Qt::ShiftModifier);
    QCOMPARE(multi.document()->blockCount(), 2);
    const QTextBlock softLine = multi.document()->findBlockByNumber(1);
    QVERIFY(softLine.isValid());
    QCOMPARE(softLine.text(), QStringLiteral("line2") + QChar(0x2028));
    sendKey(multi, Qt::Key_Return);
    QCOMPARE(multi.document()->blockCount(), 3);

    TestEditorItem selectItem;
    selectItem.setPlainText(QStringLiteral("select me"));
    sendKey(selectItem, Qt::Key_A, Qt::ControlModifier);
    QVERIFY(selectItem.hasSelection());
    QCOMPARE(selectItem.selectedText(), QStringLiteral("select me"));
    sendChar(selectItem, QLatin1Char('z'));
    QCOMPARE(selectItem.toPlainText(), QStringLiteral("z"));
    sendKey(selectItem, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(selectItem.toPlainText(), QStringLiteral("select me"));
    sendKey(selectItem, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(selectItem.toPlainText(), QStringLiteral("z"));
    sendKey(selectItem, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(selectItem.toPlainText(), QStringLiteral("select me"));
    sendKey(selectItem, Qt::Key_Y, Qt::ControlModifier);
    QCOMPARE(selectItem.toPlainText(), QStringLiteral("z"));
    sendKey(selectItem, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(selectItem.toPlainText(), QStringLiteral("select me"));

    TestEditorItem autoSpace;
    autoSpace.setPlainText(QStringLiteral("中文"));
    autoSpace.setCursorPosition(2);
    sendChar(autoSpace, QLatin1Char('a'));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 a"));
    autoSpace.setCursorPosition(4);
    sendChar(autoSpace, QChar(0x6587)); // CJK after Latin needs a space
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 a 文"));

    TestEditorItem autoLink;
    autoLink.setPlainText(QString());
    typeText(autoLink, QStringLiteral("https://example.com"));
    sendChar(autoLink, QLatin1Char(' '));
    QTextCursor probe(autoLink.document());
    probe.setPosition(1);
    QVERIFY(probe.charFormat().isAnchor());
    QCOMPARE(probe.charFormat().anchorHref(), QStringLiteral("https://example.com"));

    TestEditorItem softWrap;
    softWrap.setWidth(300);
    softWrap.setHeight(300);
    softWrap.setPlainText(QString(240, QLatin1Char('a')));
    QTextLayout *layout = softWrap.document()->firstBlock().layout();
    QVERIFY(layout && layout->lineCount() >= 3);
    const int secondLinePosition = layout->lineAt(1).textStart() + 4;
    const int thirdLinePosition = layout->lineAt(2).textStart() + 4;
    softWrap.setCursorPosition(secondLinePosition);
    sendKey(softWrap, Qt::Key_Down);
    QCOMPARE(softWrap.cursorPosition(), thirdLinePosition);
    sendKey(softWrap, Qt::Key_Up);
    QCOMPARE(softWrap.cursorPosition(), secondLinePosition);
}

void TestQmlEditorItem::keyboardShortcutsAndMarkdownShortcuts()
{
    TestEditorItem item;
    item.setPlainText(QStringLiteral("hello world"));
    selectRange(item, 0, 5);
    sendKey(item, Qt::Key_B, Qt::ControlModifier);
    QVERIFY(item.bold());
    sendKey(item, Qt::Key_U, Qt::ControlModifier);
    QVERIFY(item.underline());
    sendKey(item, Qt::Key_E, Qt::ControlModifier);
    QVERIFY(item.currentCharFormat().fontFixedPitch());
    sendKey(item, Qt::Key_E, Qt::ControlModifier);
    QVERIFY(!item.currentCharFormat().fontFixedPitch());
    sendKey(item, Qt::Key_B, Qt::ControlModifier);
    sendKey(item, Qt::Key_U, Qt::ControlModifier);

    TestEditorItem lists;
    lists.setPlainText(QStringLiteral("a"));
    lists.setCursorPosition(1);
    sendKey(lists, Qt::Key_7, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(lists.listStyle(), int(QTextListFormat::ListDecimal));
    sendKey(lists, Qt::Key_8, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(lists.listStyle(), int(QTextListFormat::ListDisc));
    sendKey(lists, Qt::Key_9, Qt::ControlModifier | Qt::ShiftModifier);
    QVERIFY(lists.inTodo());

    QSignalSpy findSpy(&item, &NoteEditorItem::findRequested);
    sendKey(item, Qt::Key_F, Qt::ControlModifier);
    QCOMPARE(findSpy.count(), 1);
    sendKey(item, Qt::Key_F, Qt::ShiftModifier);
    QCOMPARE(findSpy.count(), 1);

    TestEditorItem markdown;
    markdown.setPlainText(QString());
    typeText(markdown, QStringLiteral("`code`"));
    QCOMPARE(markdown.toPlainText(), QStringLiteral(" code "));
    QTextDocument *doc = markdown.document();
    auto charIsCode = [doc](int index) {
        QTextCursor probe(doc);
        probe.setPosition(index + 1);
        return probe.charFormat().fontFixedPitch();
    };
    QVERIFY(!charIsCode(0));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(charIsCode(i));
    QVERIFY(!charIsCode(5));

    TestEditorItem italics;
    italics.setPlainText(QString());
    typeText(italics, QStringLiteral("*it*"));
    QCOMPARE(italics.toPlainText(), QStringLiteral("it"));
    QTextCursor italicProbe(italics.document());
    italicProbe.setPosition(1);
    QVERIFY(italicProbe.charFormat().fontItalic());

    TestEditorItem strikethrough;
    strikethrough.setPlainText(QString());
    typeText(strikethrough, QStringLiteral("~~del~~"));
    QCOMPARE(strikethrough.toPlainText(), QStringLiteral("del"));
    QTextCursor strikeProbe(strikethrough.document());
    strikeProbe.setPosition(1);
    QVERIFY(strikeProbe.charFormat().fontStrikeOut());

    QSignalSpy linkSpy(&item, &NoteEditorItem::linkInsertRequested);
    selectRange(item, 0, 5);
    sendKey(item, Qt::Key_K, Qt::ControlModifier);
    QCOMPARE(linkSpy.count(), 1);
}

void TestQmlEditorItem::markdownPrefixShortcuts()
{
    TestEditorItem item;
    item.setPlainText(QString());
    sendChar(item, QLatin1Char('#'));
    sendChar(item, QLatin1Char(' '));
    QCOMPARE(item.headingLevel(), 1);
    QCOMPARE(item.toPlainText(), QString());
    QVERIFY(!item.showsPlaceholder());

    TestEditorItem h2;
    h2.setPlainText(QString());
    typeText(h2, QStringLiteral("##"));
    sendChar(h2, QLatin1Char(' '));
    QCOMPARE(h2.headingLevel(), 2);

    TestEditorItem bullet;
    bullet.setPlainText(QString());
    sendChar(bullet, QLatin1Char('-'));
    sendChar(bullet, QLatin1Char(' '));
    QVERIFY(bullet.inList());
    QCOMPARE(bullet.listStyle(), int(QTextListFormat::ListDisc));
    QVERIFY(!bullet.showsPlaceholder());

    TestEditorItem numbered;
    numbered.setPlainText(QString());
    typeText(numbered, QStringLiteral("1."));
    sendChar(numbered, QLatin1Char(' '));
    QVERIFY(numbered.inList());
    QCOMPARE(numbered.listStyle(), int(QTextListFormat::ListDecimal));

    TestEditorItem todo;
    todo.setPlainText(QString());
    typeText(todo, QStringLiteral("[ ]"));
    sendChar(todo, QLatin1Char(' '));
    QVERIFY(todo.inTodo());

    TestEditorItem quote;
    quote.setPlainText(QString());
    sendChar(quote, QLatin1Char('>'));
    sendChar(quote, QLatin1Char(' '));
    QVERIFY(quote.inQuote());
    QVERIFY(!quote.showsPlaceholder());

    TestEditorItem code;
    code.setPlainText(QString());
    typeText(code, QStringLiteral("```"));
    sendChar(code, QLatin1Char(' '));
    QVERIFY(code.inCodeBlock());
    QVERIFY(!code.showsPlaceholder());
    sendKey(code, Qt::Key_Return);
    // A toolbar code block is single-paragraph; the typed fence keeps code mode.
    QVERIFY(code.inCodeBlock());

    TestEditorItem rule;
    rule.setPlainText(QString());
    typeText(rule, QStringLiteral("---"));
    sendChar(rule, QLatin1Char(' '));
    QVERIFY(rule.document()->blockCount() >= 2);

    TestEditorItem insideList;
    insideList.setPlainText(QStringLiteral("item"));
    insideList.setCursorPosition(0);
    insideList.toggleBulletList();
    typeText(insideList, QStringLiteral("#"));
    sendChar(insideList, QLatin1Char(' '));
    QCOMPARE(insideList.headingLevel(), 1);

    TestEditorItem soft;
    soft.setPlainText(QStringLiteral("first"));
    soft.setCursorPosition(5);
    sendKey(soft, Qt::Key_Return, Qt::ShiftModifier);
    typeText(soft, QStringLiteral("1. note"));
    QCOMPARE(soft.noteMarkdown(), QStringLiteral("first  \n1\\. note"));
}

void TestQmlEditorItem::viewModeReadOnlyAndEditRequests()
{
    TestEditorItem editor;
    editor.setWidth(400);
    editor.setHeight(300);
    editor.setPlainText(QStringLiteral("hello world\nsecond line"));
    editor.setEditing(false);
    QVERIFY(editor.isReadOnly());
    QVERIFY(!editor.isEditing());
    QSignalSpy editFinishedSpy(&editor, &NoteEditorItem::editFinished);
    const QString before = editor.toPlainText();
    sendKey(editor, Qt::Key_Return);
    sendKey(editor, Qt::Key_B, Qt::ControlModifier);
    sendKey(editor, Qt::Key_E, Qt::ControlModifier);
    sendKey(editor, Qt::Key_Slash, Qt::ControlModifier);
    sendChar(editor, QLatin1Char('x'));
    QCOMPARE(editor.toPlainText(), before);
    QCOMPARE(editFinishedSpy.count(), 0);

    editor.setEditing(true);
    QVERIFY(!editor.isReadOnly());
    sendKey(editor, Qt::Key_Escape);
    QCOMPARE(editFinishedSpy.count(), 1);

    editor.setEditing(false);
    QSignalSpy editSpy(&editor, &NoteEditorItem::editRequested);
    QObject::connect(&editor, &NoteEditorItem::editRequested, &editor, [&editor] {
        editor.setEditing(true);
    });
    QTextCursor probe(editor.document()->firstBlock());
    probe.setPosition(probe.position() + 6);
    const QRectF rect = editor.cursorRect(probe);
    const QPointF click(rect.center().x() + 2.0, rect.center().y());
    const int expected = editor.cursorForPosition(click).position();
    QVERIFY(expected > 0);
    QVERIFY(expected < editor.document()->firstBlock().length() - 1);
    sendMouse(editor, QEvent::MouseButtonPress, click, Qt::LeftButton, Qt::LeftButton);
    sendMouse(editor, QEvent::MouseButtonRelease, click, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(editSpy.count(), 1);
    QVERIFY(!editor.isReadOnly());
    QCOMPARE(editor.cursorPosition(), expected);
    QVERIFY(!editor.hasSelection());

    TestEditorItem below;
    below.setWidth(400);
    below.setHeight(300);
    below.setPlainText(QStringLiteral("hello\nworld"));
    below.setEditing(false);
    QObject::connect(&below, &NoteEditorItem::editRequested, &below, [&below] {
        below.setEditing(true);
    });
    const QPointF belowClick(200.0, 270.0);
    sendMouse(below, QEvent::MouseButtonPress, belowClick, Qt::LeftButton, Qt::LeftButton);
    sendMouse(below, QEvent::MouseButtonRelease, belowClick, Qt::LeftButton, Qt::NoButton);
    QVERIFY(!below.isReadOnly());
    QCOMPARE(below.cursorPosition(),
             below.document()->characterCount() - 1);

    TestEditorItem emptyView;
    emptyView.setWidth(400);
    emptyView.setHeight(300);
    emptyView.setPlainText(QString());
    emptyView.setEditing(false);
    QObject::connect(&emptyView, &NoteEditorItem::editRequested, &emptyView, [&emptyView] {
        emptyView.setEditing(true);
    });
    sendMouse(emptyView, QEvent::MouseButtonPress, QPointF(200, 150), Qt::LeftButton, Qt::LeftButton);
    QVERIFY(!emptyView.isReadOnly());
    QCOMPARE(emptyView.cursorPosition(), 0);
}

void TestQmlEditorItem::enterKeepsViewportPosition()
{
    TestEditorItem editor;
    editor.setWidth(420);
    editor.setHeight(220);
    QStringList lines;
    for (int i = 0; i < 40; ++i)
        lines.append(QStringLiteral("Line %1 of a long note").arg(i));
    editor.setPlainText(lines.join(QLatin1Char('\n')));
    QVERIFY(editor.maxContentY() > 0);
    QTextBlock middle = editor.document()->findBlockByNumber(20);
    QTextCursor cursor(middle);
    cursor.movePosition(QTextCursor::EndOfBlock);
    editor.setTextCursor(cursor);
    editor.ensureCursorVisible();
    QVERIFY(editor.contentY() > 0);
    const qreal lineHeight = editor.cursorRect().height();
    editor.setContentY(std::min(editor.maxContentY(), editor.contentY() + lineHeight * 2));
    QVERIFY(editor.cursorRect().center().y() >= 0);
    QVERIFY(editor.cursorRect().center().y() <= editor.height());
    const qreal scrollBefore = editor.contentY();
    QVERIFY(editor.cursorRect().bottom() + lineHeight < editor.height());
    sendKey(editor, Qt::Key_Return);
    QCOMPARE(editor.contentY(), scrollBefore);
    QVERIFY(editor.cursorRect().center().y() >= 0);
    QVERIFY(editor.cursorRect().center().y() <= editor.height());

    editor.setContentY(std::min(editor.maxContentY(), editor.contentY() + lineHeight * 2));
    const qreal scrollBeforeSecond = editor.contentY();
    sendKey(editor, Qt::Key_Return);
    QCOMPARE(editor.contentY(), scrollBeforeSecond);
    QVERIFY(editor.cursorRect().center().y() >= 0);
    QVERIFY(editor.cursorRect().center().y() <= editor.height());

    editor.setCursorPosition(editor.document()->characterCount() - 1);
    editor.ensureCursorVisible();
    QVERIFY(editor.contentY() > 0);
    sendKey(editor, Qt::Key_Return);
    QVERIFY(editor.contentY() > 0);
    QVERIFY(editor.cursorRect().center().y() >= 0);
    QVERIFY(editor.cursorRect().center().y() <= editor.height());
}

void TestQmlEditorItem::enterAfterHeadingStartsBody()
{
    TestEditorItem editor;
    editor.setPlainText(QStringLiteral("title"));
    editor.setCursorPosition(5);
    editor.setHeadingLevel(1);
    QVERIFY(editor.bold());
    sendKey(editor, Qt::Key_Return);
    QCOMPARE(editor.textCursor().blockFormat().headingLevel(), 0);
    QVERIFY(!editor.bold());
    QTextCursor first(editor.document()->firstBlock());
    first.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(first.charFormat().fontWeight() >= QFont::Bold);

    TestEditorItem code;
    code.setPlainText(QStringLiteral("code"));
    code.setCursorPosition(4);
    code.toggleCodeBlock();
    QVERIFY(code.inCodeBlock());
    sendKey(code, Qt::Key_Return, Qt::ControlModifier);
    QVERIFY(!code.inCodeBlock());
    QCOMPARE(code.document()->blockCount(), 2);
}

void TestQmlEditorItem::mouseSelectionAndDoubleClick()
{
    TestEditorItem item;
    item.setWidth(400);
    item.setHeight(300);
    item.setPlainText(QStringLiteral("hello world"));
    QTextCursor probe(item.document());
    probe.setPosition(6);
    const QPointF click = item.cursorRect(probe).center();
    sendMouse(item, QEvent::MouseButtonPress, click, Qt::LeftButton, Qt::LeftButton);
    sendMouse(item, QEvent::MouseButtonRelease, click, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(item.cursorPosition(), 6);
    QVERIFY(!item.hasSelection());

    QTextCursor endProbe(item.document());
    endProbe.setPosition(11);
    const QPointF dragEnd = item.cursorRect(endProbe).center();
    sendMouse(item, QEvent::MouseButtonPress, click, Qt::LeftButton, Qt::LeftButton);
    sendMouse(item, QEvent::MouseMove, dragEnd, Qt::NoButton, Qt::LeftButton);
    sendMouse(item, QEvent::MouseButtonRelease, dragEnd, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(item.selectedText(), QStringLiteral("world"));

    QTextCursor wordProbe(item.document());
    wordProbe.setPosition(2);
    const QPointF wordClick = item.cursorRect(wordProbe).center();
    sendMouse(item, QEvent::MouseButtonDblClick, wordClick, Qt::LeftButton, Qt::LeftButton);
    QCOMPARE(item.selectedText(), QStringLiteral("hello"));
    const QRectF selRect = item.selectionRect();
    QVERIFY(selRect.isValid() && selRect.width() > 0.0 && selRect.height() > 0.0);

    QSignalSpy selectionSpy(&item, &NoteEditorItem::selectionChanged);
    item.selectAll();
    QVERIFY(selectionSpy.count() >= 1);
    QCOMPARE(item.selectedText(), QStringLiteral("hello world"));
    item.replaceSelection(QStringLiteral("replaced"));
    QCOMPARE(item.toPlainText(), QStringLiteral("replaced"));
}

void TestQmlEditorItem::mouseWheelAndContentY()
{
    TestEditorItem item;
    item.setWidth(300);
    item.setHeight(150);
    QStringList lines;
    for (int i = 0; i < 30; ++i)
        lines.append(QStringLiteral("Line %1").arg(i));
    item.setPlainText(lines.join(QLatin1Char('\n')));
    QVERIFY(item.contentHeight() > item.height());
    QVERIFY(item.maxContentY() > 0);
    item.setContentY(50);
    QCOMPARE(item.contentY(), 50.0);
    const qreal before = item.contentY();
    QWheelEvent wheel(QPointF(20, 20), QPointF(20, 20), QPoint(), QPoint(0, -120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    item.wheelEvent(&wheel);
    QVERIFY(item.contentY() > before);
    const qreal beforeUp = item.contentY();
    QWheelEvent wheelUp(QPointF(20, 20), QPointF(20, 20), QPoint(), QPoint(0, 120),
                        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    item.wheelEvent(&wheelUp);
    QVERIFY(item.contentY() < beforeUp);
    item.setContentY(-100);
    QCOMPARE(item.contentY(), 0.0);
    item.setContentY(100000);
    QCOMPARE(item.contentY(), item.maxContentY());
}

void TestQmlEditorItem::inputMethodPreeditCommitAndQueries()
{
    TestEditorItem item;
    item.setWidth(400);
    item.setHeight(300);
    item.setPlainText(QStringLiteral("hello"));
    item.setCursorPosition(5);
    const QImage baseline = item.renderToImage(QSize(400, 300), 1.0, false);
    QSignalSpy contentSpy(&item, &NoteEditorItem::contentChanged);
    sendIme(item, QStringLiteral("ni"), QString());
    QVERIFY(item.isPreeditActive());
    QCOMPARE(item.preeditString(), QStringLiteral("ni"));
    QCOMPARE(item.toPlainText(), QStringLiteral("hello"));
    const QImage preeditImage = item.renderToImage(QSize(400, 300), 1.0, false);
    QVERIFY(!preeditImage.isNull());
    QVERIFY(preeditImage != baseline);
    const QVariant cursorRect = item.inputMethodQuery(Qt::ImCursorRectangle);
    QVERIFY(cursorRect.canConvert<QRectF>());
    QVERIFY(cursorRect.toRectF().isValid());
    QCOMPARE(item.inputMethodQuery(Qt::ImSurroundingText).toString(), QStringLiteral("hello"));
    QCOMPARE(item.inputMethodQuery(Qt::ImCursorPosition).toInt(), 5);
    QVERIFY(item.inputMethodQuery(Qt::ImEnabled).toBool());

    sendIme(item, QString(), QStringLiteral("你"));
    QVERIFY(!item.isPreeditActive());
    QCOMPARE(item.preeditString(), QString());
    QCOMPARE(item.toPlainText(), QStringLiteral("hello 你"));
    QVERIFY(contentSpy.count() >= 1);

    item.setPlainText(QStringLiteral("中"));
    item.setCursorPosition(1);
    sendIme(item, QString(), QStringLiteral("a"));
    QCOMPARE(item.toPlainText(), QStringLiteral("中 a"));

    item.setPlainText(QStringLiteral("abcdef"));
    QTextCursor selection(item.document());
    selection.setPosition(1);
    selection.setPosition(4, QTextCursor::KeepAnchor);
    item.setTextCursor(selection);
    QCOMPARE(item.inputMethodQuery(Qt::ImCurrentSelection).toString(), QStringLiteral("bcd"));
    sendIme(item, QString(), QStringLiteral("X"));
    QCOMPARE(item.toPlainText(), QStringLiteral("aXef"));

    item.setEditing(false);
    sendIme(item, QStringLiteral("zz"), QString());
    QVERIFY(!item.isPreeditActive());
    QCOMPARE(item.toPlainText(), QStringLiteral("aXef"));
}

void TestQmlEditorItem::imageInsertSelectResizeReplaceRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.path() + QStringLiteral("/image.png");
    QImage image(200, 100, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path));
    const QString replacementPath = directory.path() + QStringLiteral("/replacement.png");
    QImage replacement(100, 100, QImage::Format_ARGB32);
    replacement.fill(Qt::blue);
    QVERIFY(replacement.save(replacementPath));

    TestEditorItem editor;
    editor.setWidth(400);
    editor.setHeight(300);
    QSignalSpy insertedSpy(&editor, &NoteEditorItem::imageInserted);
    editor.setPlainText(QStringLiteral("before"));
    editor.setCursorPosition(6);
    QVERIFY(editor.insertImagePath(path));
    QCOMPARE(insertedSpy.count(), 1);
    QTextCursor imageCursor = findImageCursor(editor);
    QVERIFY(!imageCursor.isNull());
    QTextCursor formatProbe = imageCursor;
    QVERIFY(formatProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor));
    QTextImageFormat format = formatProbe.charFormat().toImageFormat();
    QCOMPARE(qRound(format.width()), 200);
    QCOMPARE(qRound(format.height()), 100);
    QVERIFY(formatProbe.block().previous().text().contains(QStringLiteral("before")));
    QVERIFY(formatProbe.block().next().isValid());
    QVERIFY(formatProbe.block().next().text().isEmpty());

    TestEditorItem restored;
    restored.loadHtml(editor.noteHtml());
    QTextCursor restoredCursor = findImageCursor(restored);
    QVERIFY(!restoredCursor.isNull());
    QTextCursor restoredAfter = restoredCursor;
    QVERIFY(restoredAfter.movePosition(QTextCursor::Right));
    QCOMPARE(restoredAfter.block().blockFormat().leftMargin(), 0.0);
    QTextImageFormat restoredFormat = restoredAfter.charFormat().toImageFormat();
    QCOMPARE(qRound(restoredFormat.width()), 200);
    QCOMPARE(qRound(restoredFormat.height()), 100);

    const QRectF imageRect = editor.imageRectAt(imageCursor);
    QVERIFY(imageRect.isValid());
    QVERIFY(editor.selectImageAt(imageRect.center()));
    QVERIFY(editor.hasSelectedImage());
    QSignalSpy replaceRequestSpy(&editor, &NoteEditorItem::imageReplaceRequested);
    editor.requestImageReplace();
    QCOMPARE(replaceRequestSpy.count(), 1);
    editor.setSelectedImageWidth(50);
    QTextCursor afterResize = findImageCursor(editor);
    QVERIFY(afterResize.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor));
    const QTextImageFormat resized = afterResize.charFormat().toImageFormat();
    QCOMPARE(qRound(resized.width()), 180);
    QCOMPARE(qRound(resized.height()), 90);

    QSignalSpy replacedSpy(&editor, &NoteEditorItem::imageReplaced);
    QVERIFY(editor.replaceImagePath(replacementPath));
    QCOMPARE(replacedSpy.count(), 1);
    QTextCursor replacedProbe = findImageCursor(editor);
    QVERIFY(replacedProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor));
    const QTextImageFormat replaced = replacedProbe.charFormat().toImageFormat();
    QVERIFY(replaced.name().contains(QStringLiteral("replacement.png")));
    QCOMPARE(qRound(replaced.width()), 180);
    QCOMPARE(qRound(replaced.height()), 90);

    editor.removeSelectedImage();
    QVERIFY(findImageCursor(editor).isNull());
    QVERIFY(!editor.hasSelectedImage());
    editor.undo();
    QVERIFY(editor.document()->characterCount() > 1);

    // Resize drag through the bottom-right handle with one undo step.
    TestEditorItem dragEditor;
    dragEditor.setWidth(400);
    dragEditor.setHeight(300);
    QVERIFY(dragEditor.insertImagePath(path));
    QTextCursor dragCursor = findImageCursor(dragEditor);
    QVERIFY(!dragCursor.isNull());
    const QRectF dragRect = dragEditor.imageRectAt(dragCursor);
    const QPointF corner(dragRect.left() + dragRect.width() - 1.0,
                         dragRect.top() + dragRect.height() - 1.0);
    sendMouse(dragEditor, QEvent::MouseButtonPress, dragRect.center(),
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(dragEditor, QEvent::MouseButtonRelease, dragRect.center(),
              Qt::LeftButton, Qt::NoButton);
    QVERIFY(dragEditor.hasSelectedImage());
    sendMouse(dragEditor, QEvent::MouseButtonPress, corner,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(dragEditor, QEvent::MouseMove, corner + QPointF(40.0, 0.0),
              Qt::NoButton, Qt::LeftButton);
    sendMouse(dragEditor, QEvent::MouseButtonRelease, corner + QPointF(40.0, 0.0),
              Qt::LeftButton, Qt::NoButton);
    QTextCursor resizedCursor = findImageCursor(dragEditor);
    QVERIFY(resizedCursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor));
    const QTextImageFormat dragFormat = resizedCursor.charFormat().toImageFormat();
    QCOMPARE(qRound(dragFormat.width()), 240);
    QCOMPARE(qRound(dragFormat.height()), 120);
    dragEditor.undo();
    resizedCursor = findImageCursor(dragEditor);
    QVERIFY(resizedCursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor));
    QCOMPARE(qRound(resizedCursor.charFormat().toImageFormat().width()), 200);

    // Minimum-size clamp.
    TestEditorItem clampEditor;
    clampEditor.setWidth(400);
    clampEditor.setHeight(300);
    QVERIFY(clampEditor.insertImagePath(path));
    QTextCursor clampCursor = findImageCursor(clampEditor);
    const QRectF clampRect = clampEditor.imageRectAt(clampCursor);
    const QPointF clampCorner(clampRect.left() + clampRect.width() - 1.0,
                              clampRect.top() + clampRect.height() - 1.0);
    sendMouse(clampEditor, QEvent::MouseButtonPress, clampRect.center(),
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(clampEditor, QEvent::MouseButtonRelease, clampRect.center(),
              Qt::LeftButton, Qt::NoButton);
    sendMouse(clampEditor, QEvent::MouseButtonPress, clampCorner,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(clampEditor, QEvent::MouseMove, clampCorner - QPointF(1000.0, 0.0),
              Qt::NoButton, Qt::LeftButton);
    sendMouse(clampEditor, QEvent::MouseButtonRelease, clampCorner - QPointF(1000.0, 0.0),
              Qt::LeftButton, Qt::NoButton);
    clampCursor = findImageCursor(clampEditor);
    QVERIFY(clampCursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor));
    const QTextImageFormat clamped = clampCursor.charFormat().toImageFormat();
    QCOMPARE(qRound(clamped.width()), 48);
    QCOMPARE(qRound(clamped.height()), 24);
}

void TestQmlEditorItem::imageMissingPlaceholderAndPasteSignal()
{
    TestEditorItem item;
    item.setWidth(300);
    item.setHeight(200);
    const QString missingPath = QStringLiteral("/tmp/opencode/does-not-exist-image.png");
    const QString html = QStringLiteral("<p><img src=\"%1\" width=\"120\" height=\"60\"></p>")
                             .arg(QUrl::fromLocalFile(missingPath).toString());
    item.loadHtml(html);
    const QImage rendered = item.renderToImage(QSize(300, 200), 1.0, false);
    int nonTransparent = 0;
    for (int y = 0; y < rendered.height(); ++y) {
        for (int x = 0; x < rendered.width(); ++x) {
            if (rendered.pixelColor(x, y).alpha() > 0)
                ++nonTransparent;
        }
    }
    QVERIFY(nonTransparent > 0);

    QSignalSpy pastedSpy(&item, &NoteEditorItem::imagePasted);
    auto *mime = new QMimeData;
    QImage clipboardImage(10, 10, QImage::Format_ARGB32);
    clipboardImage.fill(Qt::green);
    mime->setImageData(clipboardImage);
    QGuiApplication::clipboard()->setMimeData(mime);
    item.paste();
    QCOMPARE(pastedSpy.count(), 1);

    QSignalSpy fileSpy(&item, &NoteEditorItem::imageFileRequested);
    auto *urlMime = new QMimeData;
    urlMime->setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/opencode/some.png"))});
    QGuiApplication::clipboard()->setMimeData(urlMime);
    item.paste();
    QCOMPARE(fileSpy.count(), 1);
}

void TestQmlEditorItem::noteColorPaletteAndBackground()
{
    TestEditorItem item;
    const Theme::NotePalette yellow = Theme::notePalette(NoteColor::Yellow);
    QCOMPARE(item.paperColor(), yellow.paper);
    QCOMPARE(item.inkColor(), yellow.ink);
    QCOMPARE(item.selectionColor(), yellow.selection);

    item.setNoteColor(NoteColor::Mint);
    QCOMPARE(item.paperColor(), Theme::notePalette(NoteColor::Mint).paper);
    QCOMPARE(item.noteColorIndex(), int(NoteColor::Mint));

    item.loadHtml(QStringLiteral("<p>plain <a href=\"https://example.com\">link</a></p>"));
    item.setNoteColor(NoteColor::Yellow, QStringLiteral("#202126"));
    const Theme::NotePalette dark = Theme::notePalette(NoteColor::Yellow, QStringLiteral("#202126"));
    QCOMPARE(item.paperColor(), dark.paper);
    QCOMPARE(item.inkColor(), dark.ink);
    QCOMPARE(item.customColor(), QStringLiteral("#202126"));
    QTextCursor plain(item.document());
    plain.setPosition(1);
    QCOMPARE(plain.charFormat().foreground().color(), dark.ink);
    const int linkPosition = item.toPlainText().indexOf(QStringLiteral("link"));
    QVERIFY(linkPosition >= 0);
    QTextCursor link(item.document());
    link.setPosition(linkPosition + 1);
    QVERIFY(link.charFormat().isAnchor());
    QCOMPARE(link.charFormat().foreground().color(), dark.link);
    QVERIFY(dark.ink.lightness() > 128);

    item.setWidth(200);
    item.setHeight(80);
    item.setPlainText(QStringLiteral("paper"));
    const QImage transparent = item.renderToImage(QSize(200, 80), 1.0, false);
    QCOMPARE(transparent.pixelColor(0, 0).alpha(), 0);
    item.setPaintBackground(true);
    const QImage painted = item.renderToImage(QSize(200, 80), 1.0, false);
    QCOMPARE(painted.pixelColor(0, 0), dark.paper);
    QCOMPARE(item.selectionColor(), dark.selection);

    item.setCustomColor(QStringLiteral("bad"));
    QCOMPARE(item.paperColor(), Theme::notePalette(NoteColor::Yellow).paper);
}

void TestQmlEditorItem::signalsDirtyAndSave()
{
    TestEditorItem item;
    QSignalSpy contentSpy(&item, &NoteEditorItem::contentChanged);
    QSignalSpy formatSpy(&item, &NoteEditorItem::formatStateChanged);
    QSignalSpy dirtySpy(&item, &NoteEditorItem::dirtyChanged);
    QSignalSpy saveSpy(&item, &NoteEditorItem::saveRequested);
    QSignalSpy selectionSpy(&item, &NoteEditorItem::selectionChanged);
    QSignalSpy cursorSpy(&item, &NoteEditorItem::cursorPositionChanged);
    item.setPlainText(QString());
    QVERIFY(!item.isDirty());
    const int contentBefore = contentSpy.count();
    typeText(item, QStringLiteral("abc"));
    QVERIFY(contentSpy.count() > contentBefore);
    QVERIFY(formatSpy.count() >= 1);
    QVERIFY(item.isDirty());
    QVERIFY(dirtySpy.count() >= 1);
    item.markClean();
    QVERIFY(!item.isDirty());
    sendKey(item, Qt::Key_S, Qt::ControlModifier);
    QCOMPARE(saveSpy.count(), 1);
    selectRange(item, 0, 2);
    QVERIFY(selectionSpy.count() >= 1);
    const int cursorSpyBefore = cursorSpy.count();
    item.setCursorPosition(2);
    QVERIFY(cursorSpy.count() > cursorSpyBefore);
    item.selectAll();
    item.toggleBold();
    QVERIFY(item.isDirty());
}

void TestQmlEditorItem::renderingAndQmlRegistration()
{
    TestEditorItem item;
    item.setWidth(360);
    item.setHeight(240);
    item.paintBackground();
    item.setPaintBackground(true);
    item.loadHtml(QStringLiteral("<h1>Title</h1><p>Hello <b>world</b> "
                                 "<span style=\"font-family:monospace\">code</span></p>"
                                 "<p>☐ task</p><pre>int x = 1;</pre>"));
    const QImage image = item.renderToImage(QSize(360, 240), 1.0, true);
    QVERIFY(!image.isNull());
    int opaque = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y).alpha() > 0)
                ++opaque;
        }
    }
    QVERIFY(opaque > 1000);
    const QImage paperImage = item.renderToImage(QSize(360, 240), 1.0, false);
    QCOMPARE(paperImage.pixelColor(359, 239), item.paperColor());

    item.setCursorPosition(0);
    selectRange(item, 1, 4);
    const QImage selectionImage = item.renderToImage(QSize(360, 240), 1.0, false);
    QVERIFY(!selectionImage.isNull());
    QVERIFY(selectionImage != paperImage);

    item.setCursorPosition(0);
    QVERIFY(item.findText(QStringLiteral("Hello")));
    const QImage findImage = item.renderToImage(QSize(360, 240), 1.0, false);
    QVERIFY(!findImage.isNull());
    QVERIFY(findImage != paperImage);
    item.clearFind();

    QTextDocument *doc = item.document();
    Q_UNUSED(doc);
    item.setTextCursor(QTextCursor(item.document()));
    item.setHeadingLevel(1);
    sendIme(item, QStringLiteral("pin"), QString());
    const QImage preeditImage = item.renderToImage(QSize(360, 240), 1.0, false);
    QVERIFY(!preeditImage.isNull());
    sendIme(item, QString(), QStringLiteral("拼"));
    item.setEditing(false);

    // QML type registration and instantiation through QQmlEngine.
    static bool registered = false;
    if (!registered) {
        qmlRegisterType<NoteEditorItem>("DNote.Editor", 1, 0, "NoteEditorItem");
        registered = true;
    }
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport DNote.Editor 1.0\n"
                      "NoteEditorItem { width: 220; height: 120; noteColorIndex: 2 }",
                      QUrl());
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errorString()));
    QScopedPointer<QObject> object(component.create());
    QVERIFY(object);
    QCOMPARE(object->property("width").toReal(), 220.0);
    QCOMPARE(object->property("noteColorIndex").toInt(), 2);
    QVERIFY(QMetaObject::invokeMethod(object.data(), "setPlainText",
                                      Q_ARG(QString, QStringLiteral("from qml"))));
    QString plain;
    QVERIFY(QMetaObject::invokeMethod(object.data(), "toPlainText",
                                      Q_RETURN_ARG(QString, plain)));
    QCOMPARE(plain, QStringLiteral("from qml"));
    QVERIFY(QMetaObject::invokeMethod(object.data(), "noteHtml",
                                      Q_RETURN_ARG(QString, plain)));
    QVERIFY(plain.contains(QStringLiteral("from qml")));
    QVERIFY(QMetaObject::invokeMethod(object.data(), "selectAll"));
    QVERIFY(QMetaObject::invokeMethod(object.data(), "toggleBold"));
    QCOMPARE(object->property("bold").toBool(), true);
    QVERIFY(QMetaObject::invokeMethod(object.data(), "setHeadingLevel", Q_ARG(int, 2)));
    QCOMPARE(object->property("headingLevel").toInt(), 2);
    QVERIFY(QMetaObject::invokeMethod(object.data(), "insertTable", Q_ARG(int, 2), Q_ARG(int, 2)));
    bool inTable = false;
    QVERIFY(QMetaObject::invokeMethod(object.data(), "inTable", Q_RETURN_ARG(bool, inTable)));
    QVERIFY(inTable);
}

void TestQmlEditorItem::linkActivationAndInsertion()
{
    TestEditorItem editor;
    editor.setWidth(400);
    editor.setHeight(200);
    editor.loadHtml(QStringLiteral("<p>go <a href=\"https://example.com\">link</a></p>"));
    QSignalSpy linkSpy(&editor, &NoteEditorItem::linkActivated);
    const int linkStart = editor.toPlainText().indexOf(QStringLiteral("link"));
    QVERIFY(linkStart >= 0);
    QTextCursor linkProbe(editor.document());
    linkProbe.setPosition(linkStart + 1);
    const QPointF linkPoint = editor.cursorRect(linkProbe).center();
    QCOMPARE(editor.anchorAt(linkPoint), QStringLiteral("https://example.com"));
    QMouseEvent ctrlClick(QEvent::MouseButtonPress, linkPoint, linkPoint, linkPoint,
                          Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
    editor.mousePressEvent(&ctrlClick);
    QCOMPARE(linkSpy.count(), 1);
    QCOMPARE(linkSpy.takeFirst().first().toString(), QStringLiteral("https://example.com"));

    QTextCursor plainProbe(editor.document());
    plainProbe.setPosition(1);
    const QPointF plainPoint = editor.cursorRect(plainProbe).center();
    QMouseEvent plainCtrlClick(QEvent::MouseButtonPress, plainPoint, plainPoint, plainPoint,
                               Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
    editor.mousePressEvent(&plainCtrlClick);
    QCOMPARE(linkSpy.count(), 0);

    editor.setPlainText(QStringLiteral("label"));
    selectRange(editor, 0, 5);
    editor.insertLinkWithUrl(QStringLiteral("https://example.com"));
    QCOMPARE(editor.toPlainText(), QStringLiteral("label"));
    QTextCursor labelProbe(editor.document());
    labelProbe.setPosition(1);
    QVERIFY(labelProbe.charFormat().isAnchor());
    QCOMPARE(labelProbe.charFormat().anchorHref(), QStringLiteral("https://example.com"));
}

void TestQmlEditorItem::fontsLineHeightsAndLegacyLayout()
{
    TestEditorItem item;
    item.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
    QCOMPARE(item.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
    item.setNoteFontFamily(QStringLiteral("Noto Sans"));
    QCOMPARE(item.document()->defaultFont().family(), QStringLiteral("Noto Sans"));
    item.setBaseFontPointSize(16);
    QCOMPARE(item.document()->defaultFont().family(), QStringLiteral("Noto Sans"));
    item.setNoteFontFamily(QString());
    QCOMPARE(item.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));

    TestEditorItem original;
    original.setPlainText(QStringLiteral("hello"));
    original.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    TestEditorItem restored;
    restored.loadHtml(original.noteHtml());
    restored.setDefaultFontFamily(QStringLiteral("Noto Sans"));
    QTextCursor probe(restored.document());
    probe.setPosition(1);
    QCOMPARE(probe.charFormat().fontFamilies().toStringList().value(0),
             QStringLiteral("Noto Sans"));

    TestEditorItem baseSize;
    baseSize.setPlainText(QStringLiteral("abc"));
    selectRange(baseSize, 1, 1);
    baseSize.setSelectionFontPointSize(24);
    baseSize.setBaseFontPointSize(16);
    QTextCursor selectionProbe(baseSize.document());
    selectionProbe.setPosition(2);
    QCOMPARE(qRound(selectionProbe.charFormat().fontPointSize()), 24);
    selectionProbe.setPosition(1);
    QCOMPARE(qRound(selectionProbe.charFormat().fontPointSize()), 16);

    auto minimumLineHeight = [](const QTextBlock &block) {
        const QTextBlockFormat format = block.blockFormat();
        return format.lineHeightType() == QTextBlockFormat::MinimumHeight
                || format.lineHeightType() == QTextBlockFormat::FixedHeight
            ? format.lineHeight()
            : -1.0;
    };
    TestEditorItem layout;
    layout.loadHtml(QStringLiteral("<h1>Head</h1><p>Body</p>"));
    QCOMPARE(minimumLineHeight(layout.document()->findBlockByNumber(0)), 38.0);
    QCOMPARE(minimumLineHeight(layout.document()->findBlockByNumber(1)), 26.1);
    TestEditorItem code;
    code.setPlainText(QStringLiteral("code"));
    code.toggleCodeBlock();
    QCOMPARE(minimumLineHeight(code.document()->firstBlock()), 20.3);
    TestEditorItem layoutRestored;
    layoutRestored.loadHtml(code.noteHtml());
    QCOMPARE(minimumLineHeight(layoutRestored.document()->firstBlock()), 20.3);

    TestEditorItem legacy;
    legacy.setLegacyLayout(true);
    legacy.loadHtml(QStringLiteral("<p style=\"margin-left:16px;\">legacy quote</p>"));
    legacy.setCursorPosition(1);
    QVERIFY(legacy.inQuote());
    QCOMPARE(legacy.textCursor().blockFormat().leftMargin(), NoteEditorMetrics::QuoteLeftMargin);
}

void TestQmlEditorItem::chromeVisibilityAndDocumentLayout()
{
    TestEditorItem editor;
    editor.setWidth(500);
    editor.setHeight(320);
    QString text;
    for (int i = 0; i < 30; ++i) {
        text += QStringLiteral("这是一个比较长的中文段落，用来验证隐藏和显示滚动条时不会改变视口宽度或重新换行。第%1段。\n")
                    .arg(i);
    }
    editor.setPlainText(text);
    auto layoutSignature = [](const NoteEditorItem &item) {
        QStringList signature;
        for (QTextBlock block = item.document()->firstBlock(); block.isValid(); block = block.next()) {
            QStringList lineWidths;
            if (block.layout()) {
                for (int i = 0; i < block.layout()->lineCount(); ++i)
                    lineWidths.append(QString::number(block.layout()->lineAt(i).width(), 'f', 2));
            }
            signature.append(QStringLiteral("%1:%2").arg(block.layout() ? block.layout()->lineCount() : 0)
                                 .arg(lineWidths.join(QLatin1Char(','))));
        }
        return signature;
    };
    QVERIFY(editor.chromeVisible());
    const QStringList activeLayout = layoutSignature(editor);
    editor.setChromeVisible(false);
    QVERIFY(!editor.chromeVisible());
    QCOMPARE(layoutSignature(editor), activeLayout);
    editor.setChromeVisible(true);
    QVERIFY(editor.chromeVisible());
    QCOMPARE(layoutSignature(editor), activeLayout);
}

void TestQmlEditorItem::quickWindowRendersAndReceivesIme()
{
    QQuickWindow window;
    window.setColor(Qt::transparent);
    window.resize(320, 200);
    auto *item = new TestEditorItem(window.contentItem());
    item->setWidth(320);
    item->setHeight(200);
    item->setPlainText(QStringLiteral("QQuickWindow render"));
    item->setCursorPosition(item->toPlainText().size());
    window.show();
    QCoreApplication::processEvents();
    item->forceActiveFocus(Qt::OtherFocusReason);
    QTest::qWait(50);
    QCoreApplication::processEvents();
    const QImage shot = window.grabWindow();
    QVERIFY(!shot.isNull());
    int nonTransparent = 0;
    for (int y = 0; y < shot.height(); ++y) {
        for (int x = 0; x < shot.width(); ++x) {
            if (shot.pixelColor(x, y).alpha() > 0)
                ++nonTransparent;
        }
    }
    QVERIFY(nonTransparent > 0);

    QInputMethodEvent ime;
    ime.setCommitString(QStringLiteral("!"));
    item->inputMethodEvent(&ime);
    QCoreApplication::processEvents();
    QVERIFY(item->toPlainText().endsWith(QStringLiteral("!")));

    item->setPlainText(QStringLiteral("second frame"));
    QCoreApplication::processEvents();
    QTest::qWait(30);
    QCoreApplication::processEvents();
    const QImage secondShot = window.grabWindow();
    QVERIFY(!secondShot.isNull());
    int secondOpaque = 0;
    for (int y = 0; y < secondShot.height(); ++y) {
        for (int x = 0; x < secondShot.width(); ++x) {
            if (secondShot.pixelColor(x, y).alpha() > 0)
                ++secondOpaque;
        }
    }
    QVERIFY(secondOpaque > 0);
    QVERIFY(secondShot != shot);
    window.close();
}

void TestQmlEditorItem::htmlSanitizationBlocksBypassVectors()
{
    const QStringList vectors = {
        QStringLiteral("<p><a href=javascript:alert(1)>x</a></p>"),
        QStringLiteral("<p><a href='javascript:alert(1)'>x</a></p>"),
        QStringLiteral("<p><a href=\"javascript:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a HREF=\"JaVaScRiPt:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"&#106;avascript:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"&#x6a;avascript:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"&#106&#97&#118&#97&#115&#99&#114&#105&#112&#116&#58alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"java&#115;cript:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"java&#x09;script:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"java&#10;script:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"java&#x0D;script:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"javascript&colon;alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"javascript&colonalert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"&amp;#106;avascript:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"javascript&#00000000000000000000000000058;alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\" javascript:alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"vbscript:msgbox(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"data:text/html,alert(1)\">x</a></p>"),
        QStringLiteral("<p><a href=\"file:///etc/passwd\">x</a></p>"),
        QStringLiteral("<p><a href=\"blob:https://example.com/id\">x</a></p>"),
        QStringLiteral("<p><a href=&#106;avascript:alert(1)>x</a></p>"),
        QStringLiteral("<p><a href=jAvAsCrIpT:alert(1)>x</a></p>"),
        QStringLiteral("<p><a href='javascript:\\'alert(1)'>x</a></p>"),
        QString::fromUtf8(R"html(<p><a href="javascript:\"alert(1)">x</a></p>)html"),
        QStringLiteral("<p><a href='javascript:alert(1)>x</a></p>"),
        QStringLiteral("<p><a href=\"javascript:alert(1)>x</a></p>"),
        QStringLiteral("<p>before</p><!-- <a href=javascript:alert(1)>x</a>"),
        QStringLiteral("<p>before</p><!-- <a href=javascript:alert(1)>x</a> --><p>after</p>"),
        QStringLiteral("<p>ok</p><a href=\"javascript:alert(1)\""),
        QString::fromUtf8(R"html(<p>ok</p><a href="https://safe.example" onclick="alert(1)">safe</a>)html"),
        QStringLiteral("<scr<script>ipt>alert(1)</script><p>text</p>"),
    };
    auto hrefs = [](NoteEditorItem &item) {
        QStringList result;
        for (QTextBlock block = item.document()->firstBlock(); block.isValid(); block = block.next()) {
            for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (!fragment.isValid() || !fragment.charFormat().isAnchor())
                    continue;
                const QString href = fragment.charFormat().anchorHref();
                if (!href.isEmpty())
                    result.append(href);
            }
        }
        return result;
    };
    auto isUnsafe = [](const QString &href) {
        const QString lower = href.trimmed().toLower();
        return lower.contains(QStringLiteral("javascript"))
            || lower.contains(QStringLiteral("vbscript"))
            || lower.startsWith(QStringLiteral("data:"))
            || lower.startsWith(QStringLiteral("file:"))
            || lower.startsWith(QStringLiteral("blob:"));
    };
    for (const QString &html : vectors) {
        TestEditorItem item;
        item.loadHtml(html);
        for (const QString &href : hrefs(item)) {
            QVERIFY2(!isUnsafe(href), qPrintable(html + QStringLiteral(" -> ") + href));
        }
        const QString exported = item.noteHtml().toLower();
        QVERIFY2(!exported.contains(QStringLiteral("javascript:")), qPrintable(html));
        QVERIFY2(!exported.contains(QStringLiteral("vbscript:")), qPrintable(html));
        QVERIFY2(!exported.contains(QStringLiteral("onerror=")), qPrintable(html));
        item.clear();
    }

    TestEditorItem valid;
    valid.loadHtml(QStringLiteral(
        "<p><a href=\"https://example.com\">a</a> "
        "<a href='http://example.org/x'>b</a> "
        "<a href=mailto:user@example.com>c</a> "
        "<a href=\"#section\">d</a> "
        "<a href=\"/relative/path?q=1#frag\">e</a> "
        "<a href=\"relative/page\">f</a></p>"));
    const QStringList validHrefs = hrefs(valid);
    QVERIFY(validHrefs.contains(QStringLiteral("https://example.com")));
    QVERIFY(validHrefs.contains(QStringLiteral("http://example.org/x")));
    QVERIFY(validHrefs.contains(QStringLiteral("mailto:user@example.com")));
    QVERIFY(validHrefs.contains(QStringLiteral("#section")));
    QVERIFY(validHrefs.contains(QStringLiteral("/relative/path?q=1#frag")));

    TestEditorItem mimeItem;
    mimeItem.setPlainText(QString());
    auto *mime = new QMimeData;
    mime->setText(QStringLiteral("bad safe"));
    mime->setHtml(QStringLiteral("<a href=&#106;avascript:alert(1)>bad</a> "
                                 "<a href=\"https://safe.example\">safe</a>"));
    QGuiApplication::clipboard()->setMimeData(mime);
    mimeItem.paste();
    const QStringList pastedHrefs = hrefs(mimeItem);
    QVERIFY(pastedHrefs.contains(QStringLiteral("https://safe.example")));
    for (const QString &href : pastedHrefs)
        QVERIFY(!isUnsafe(href));
    QVERIFY(!mimeItem.noteHtml().toLower().contains(QStringLiteral("javascript:")));

    TestEditorItem pasteBackslash;
    pasteBackslash.setPlainText(QString());
    auto *backslashMime = new QMimeData;
    backslashMime->setText(QStringLiteral("bad2"));
    backslashMime->setHtml(QStringLiteral("<a href='javascript:\\'alert(2)'>bad2</a>"));
    QGuiApplication::clipboard()->setMimeData(backslashMime);
    pasteBackslash.paste();
    for (const QString &href : hrefs(pasteBackslash))
        QVERIFY2(!isUnsafe(href), qPrintable(href));
    QVERIFY(!pasteBackslash.noteHtml().toLower().contains(QStringLiteral("javascript:")));

    TestEditorItem markdown;
    markdown.loadMarkdown(QStringLiteral("[bad](javascript:alert(1)) and [ok](https://ok.example)"));
    const QStringList markdownHrefs = hrefs(markdown);
    QCOMPARE(markdownHrefs, QStringList{QStringLiteral("https://ok.example")});
    QVERIFY(markdown.toPlainText().contains(QStringLiteral("[bad](javascript:alert(1))")));
    QVERIFY(!markdown.noteMarkdown().contains(QStringLiteral("[bad](")));

    TestEditorItem eventItem;
    eventItem.loadHtml(QStringLiteral("<p><img src=\"file:///tmp/opencode/no.png\" "
                                      "onerror=\"alert(1)\" width=\"20\" height=\"20\"></p>"));
    QVERIFY(!eventItem.noteHtml().toLower().contains(QStringLiteral("onerror")));

    // A double-quoted attribute whose value ends with a backslash must close
    // at the next double quote, matching QTextHtmlParser::parseWord. Content
    // after the tag must not be truncated.
    TestEditorItem doubleQuote;
    doubleQuote.loadHtml(QStringLiteral("<p title=\"C:\\\">before</p><p>after</p>"));
    QCOMPARE(doubleQuote.document()->blockCount(), 2);
    QVERIFY(doubleQuote.toPlainText().contains(QStringLiteral("before")));
    QVERIFY(doubleQuote.toPlainText().contains(QStringLiteral("after")));
    QVERIFY(doubleQuote.noteHtml().contains(QStringLiteral("before")));
    QVERIFY(doubleQuote.noteHtml().contains(QStringLiteral("after")));

    TestEditorItem doubleAlt;
    doubleAlt.loadHtml(QString::fromUtf8(
        R"html(<p><img src="file:///tmp/opencode/no.png" alt="C:\" width="20" height="20"></p><p>after-img</p>)html"));
    QVERIFY(doubleAlt.toPlainText().contains(QStringLiteral("after-img")));
    QVERIFY(!findImageCursor(doubleAlt).isNull());
    QVERIFY(doubleAlt.noteHtml().contains(QStringLiteral("after-img")));

    // Single-quoted values still honor backslash-escaped quotes without
    // losing the rest of the document.
    TestEditorItem singleQuote;
    singleQuote.loadHtml(QString::fromUtf8(
        R"html(<p title='C:\'x'>before</p><p>after</p>)html"));
    QCOMPARE(singleQuote.document()->blockCount(), 2);
    QVERIFY(singleQuote.toPlainText().contains(QStringLiteral("before")));
    QVERIFY(singleQuote.toPlainText().contains(QStringLiteral("after")));

    // Named anchors (<a name="...">) have an empty href and must survive the
    // post-parse anchor sanitizer.
    TestEditorItem named;
    named.loadHtml(QStringLiteral("<p><a name=\"section\">mark</a> "
                                  "<a href=\"https://example.com\">link</a></p>"));
    QVERIFY(named.toPlainText().contains(QStringLiteral("mark")));
    QVERIFY(named.toPlainText().contains(QStringLiteral("link")));
    bool foundNamedAnchor = false;
    bool foundHrefAnchor = false;
    for (QTextBlock block = named.document()->firstBlock(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            if (fragment.charFormat().anchorNames().contains(QStringLiteral("section")))
                foundNamedAnchor = true;
            if (fragment.charFormat().isAnchor()
                && fragment.charFormat().anchorHref() == QStringLiteral("https://example.com")) {
                foundHrefAnchor = true;
            }
        }
    }
    QVERIFY(foundNamedAnchor);
    QVERIFY(foundHrefAnchor);
    QVERIFY(named.noteHtml().contains(QStringLiteral("name=\"section\"")));
}

void TestQmlEditorItem::staleImageCursorState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imageA = directory.path() + QStringLiteral("/a.png");
    const QString imageB = directory.path() + QStringLiteral("/b.png");
    QImage first(120, 80, QImage::Format_ARGB32);
    first.fill(Qt::red);
    QVERIFY(first.save(imageA));
    QImage second(90, 60, QImage::Format_ARGB32);
    second.fill(Qt::blue);
    QVERIFY(second.save(imageB));

    auto selectInsertedImage = [&imageA](TestEditorItem &item) {
        QVERIFY(item.insertImagePath(imageA));
        QTextCursor image = findImageCursor(item);
        QVERIFY(!image.isNull());
        const QRectF rect = item.imageRectAt(image);
        QVERIFY(item.selectImageAt(rect.center()));
        QVERIFY(item.hasSelectedImage());
    };

    TestEditorItem htmlItem;
    htmlItem.setWidth(400);
    htmlItem.setHeight(300);
    selectInsertedImage(htmlItem);
    htmlItem.loadHtml(QStringLiteral("<p>new note</p>"));
    QVERIFY(!htmlItem.hasSelectedImage());
    QVERIFY(!htmlItem.replaceImagePath(imageB));
    QCOMPARE(htmlItem.toPlainText(), QStringLiteral("new note"));
    QVERIFY(findImageCursor(htmlItem).isNull());
    QSignalSpy staleReplaceSpy(&htmlItem, &NoteEditorItem::imageReplaceRequested);
    htmlItem.requestImageReplace();
    QCOMPARE(staleReplaceSpy.count(), 0);
    htmlItem.setSelectedImageWidth(50);
    QCOMPARE(htmlItem.toPlainText(), QStringLiteral("new note"));

    TestEditorItem plainItem;
    plainItem.setWidth(400);
    plainItem.setHeight(300);
    selectInsertedImage(plainItem);
    plainItem.setPlainText(QStringLiteral("plain only"));
    QVERIFY(!plainItem.hasSelectedImage());
    QVERIFY(!plainItem.replaceImagePath(imageB));
    QCOMPARE(plainItem.toPlainText(), QStringLiteral("plain only"));
    QVERIFY(findImageCursor(plainItem).isNull());

    TestEditorItem markdownItem;
    markdownItem.setWidth(400);
    markdownItem.setHeight(300);
    selectInsertedImage(markdownItem);
    markdownItem.loadMarkdown(QStringLiteral("# md title"));
    QVERIFY(!markdownItem.hasSelectedImage());
    QVERIFY(!markdownItem.replaceImagePath(imageB));
    QCOMPARE(markdownItem.toPlainText(), QStringLiteral("md title"));
    QVERIFY(findImageCursor(markdownItem).isNull());

    TestEditorItem clearItem;
    clearItem.setWidth(400);
    clearItem.setHeight(300);
    selectInsertedImage(clearItem);
    clearItem.clear();
    QVERIFY(!clearItem.hasSelectedImage());
    QVERIFY(!clearItem.replaceImagePath(imageB));
    QVERIFY(clearItem.toPlainText().isEmpty());

    TestEditorItem focusItem;
    focusItem.setWidth(400);
    focusItem.setHeight(300);
    selectInsertedImage(focusItem);
    QFocusEvent focusOut(QEvent::FocusOut);
    focusItem.focusOutEvent(&focusOut);
    QVERIFY(!focusItem.hasSelectedImage());
    QVERIFY(!focusItem.replaceImagePath(imageB));
    QVERIFY(!findImageCursor(focusItem).isNull());

    TestEditorItem rightClickItem;
    rightClickItem.setWidth(400);
    rightClickItem.setHeight(300);
    selectInsertedImage(rightClickItem);
    const QString beforeHtml = rightClickItem.noteHtml();
    sendMouse(rightClickItem, QEvent::MouseButtonPress, QPointF(380.0, 280.0),
              Qt::RightButton, Qt::RightButton);
    QVERIFY(!rightClickItem.hasSelectedImage());
    QVERIFY(!rightClickItem.replaceImagePath(imageB));
    QCOMPARE(rightClickItem.noteHtml(), beforeHtml);

    NoteDocumentCore core;
    QVERIFY(core.insertImagePath(imageA));
    QTextCursor staleImage;
    for (QTextBlock block = core.document()->firstBlock(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && it.fragment().charFormat().isImageFormat()) {
                staleImage = QTextCursor(core.document());
                staleImage.setPosition(it.fragment().position());
            }
        }
    }
    QVERIFY(!staleImage.isNull());
    QVERIFY(!core.imageFormatAt(staleImage).name().isEmpty());
    core.loadHtml(QStringLiteral("<p>plain core</p>"));
    QVERIFY(core.imageFormatAt(staleImage).name().isEmpty());
    QVERIFY(!core.replaceImagePath(imageB, staleImage));
    core.applyImageSize(staleImage, 40, 40);
    core.setImageWidthPercent(staleImage, 50, 400.0);
    QCOMPARE(core.toPlainText().trimmed(), QStringLiteral("plain core"));
    QVERIFY(core.imageFormatAt(staleImage).name().isEmpty());
}

void TestQmlEditorItem::linkEditingSynchronizesAnchors()
{
    auto pasteText = [](TestEditorItem &item, const QString &text) {
        auto *mime = new QMimeData;
        mime->setText(text);
        QGuiApplication::clipboard()->setMimeData(mime);
        item.paste();
    };
    auto sendImeCommit = [](TestEditorItem &item, const QString &text) {
        QInputMethodEvent ime;
        ime.setCommitString(text);
        item.inputMethodEvent(&ime);
    };
    auto formatAt = [](TestEditorItem &item, int index) {
        QTextCursor probe(item.document());
        probe.setPosition(index + 1);
        return probe.charFormat();
    };

    // Typing at the end of an auto-linked URL updates its anchor target.
    {
        const QString url = QStringLiteral("https://example.com/path");
        TestEditorItem item;
        item.setWidth(500);
        item.setHeight(300);
        pasteText(item, url + QStringLiteral(" tail"));
        item.setCursorPosition(url.size());
        typeText(item, QStringLiteral("x"));
        QCOMPARE(item.toPlainText(), url + QStringLiteral("x tail"));
        QVERIFY(formatAt(item, 0).isAnchor());
        QCOMPARE(formatAt(item, 0).anchorHref(), url + QStringLiteral("x"));
        QVERIFY(!formatAt(item, url.size() + 1).isAnchor());
        QVERIFY(!formatAt(item, url.size() + 1).fontUnderline());
    }

    // Editing URL text updates the anchor target, including undo/redo.
    {
        const QString oldUrl = QStringLiteral("https://example.com/path/1855");
        const QString newUrl = QStringLiteral("https://example.com/path/1860");
        TestEditorItem item;
        item.setWidth(500);
        item.setHeight(300);
        pasteText(item, oldUrl);
        const int suffixStart = oldUrl.indexOf(QStringLiteral("1855"));
        selectRange(item, suffixStart, 4);
        typeText(item, QStringLiteral("1860"));
        QCOMPARE(item.toPlainText(), newUrl);
        QVERIFY(formatAt(item, 0).isAnchor());
        QCOMPARE(formatAt(item, 0).anchorHref(), newUrl);
        item.undo();
        item.undo();
        item.undo();
        item.undo();
        QCOMPARE(item.toPlainText(), oldUrl);
        QCOMPARE(formatAt(item, 0).anchorHref(), oldUrl);
    }

    // Replacing the URL suffix with spaces or IME text unlinks the tail and
    // keeps the remaining prefix anchored to that prefix.
    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/path/");
        auto verify = [&](TestEditorItem &item, const QString &tail) {
            QCOMPARE(item.toPlainText(), prefix + tail);
            for (int i = 0; i < prefix.size(); ++i) {
                const QTextCharFormat format = formatAt(item, i);
                QVERIFY(format.isAnchor());
                QCOMPARE(format.anchorHref(), prefix);
            }
            for (int i = prefix.size(); i < item.toPlainText().size(); ++i) {
                const QTextCharFormat format = formatAt(item, i);
                QVERIFY(!format.isAnchor());
                QVERIFY(!format.fontUnderline());
            }
        };
        TestEditorItem spaceEditor;
        spaceEditor.setWidth(500);
        spaceEditor.setHeight(300);
        pasteText(spaceEditor, url);
        selectRange(spaceEditor, prefix.size(), url.size() - prefix.size());
        sendChar(spaceEditor, QLatin1Char(' '));
        verify(spaceEditor, QStringLiteral(" "));

        TestEditorItem imeEditor;
        imeEditor.setWidth(500);
        imeEditor.setHeight(300);
        pasteText(imeEditor, url);
        selectRange(imeEditor, prefix.size(), url.size() - prefix.size());
        sendImeCommit(imeEditor, QStringLiteral("中文"));
        verify(imeEditor, QStringLiteral("中文"));
    }

    // Deleting a selection inside a URL and editing a middle segment unlinks
    // the tail and updates the prefix.
    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/");
        const QString tail = QStringLiteral("ath/1855");
        const int replacePosition = url.indexOf(QStringLiteral("path"));
        TestEditorItem item;
        item.setWidth(500);
        item.setHeight(300);
        pasteText(item, url);
        selectRange(item, replacePosition, 1);
        sendChar(item, QLatin1Char(' '));
        QCOMPARE(item.toPlainText(), prefix + QStringLiteral(" ") + tail);
        for (int i = 0; i < prefix.size(); ++i) {
            QVERIFY(formatAt(item, i).isAnchor());
            QCOMPARE(formatAt(item, i).anchorHref(), prefix);
        }
        for (int i = prefix.size(); i < item.toPlainText().size(); ++i) {
            QVERIFY(!formatAt(item, i).isAnchor());
            QVERIFY(!formatAt(item, i).fontUnderline());
        }

        TestEditorItem deleteItem;
        deleteItem.setWidth(500);
        deleteItem.setHeight(300);
        pasteText(deleteItem, url);
        selectRange(deleteItem, 0, QStringLiteral("https://").size());
        sendKey(deleteItem, Qt::Key_Delete);
        QCOMPARE(deleteItem.toPlainText(), QStringLiteral("example.com/path/1855"));
        for (int i = 0; i < deleteItem.toPlainText().size(); ++i) {
            QVERIFY(!formatAt(deleteItem, i).isAnchor());
            QVERIFY(!formatAt(deleteItem, i).fontUnderline());
        }
    }

    // Inserting non-URL text inside an auto URL, including splitting with
    // Enter, updates the prefix anchor and leaves the tail plain.
    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/path/");
        const QString tail = QStringLiteral("1855");
        TestEditorItem spaceEditor;
        spaceEditor.setWidth(500);
        spaceEditor.setHeight(300);
        pasteText(spaceEditor, url);
        spaceEditor.setCursorPosition(prefix.size());
        sendChar(spaceEditor, QLatin1Char(' '));
        QCOMPARE(spaceEditor.toPlainText(), prefix + QStringLiteral(" ") + tail);
        QVERIFY(formatAt(spaceEditor, 0).isAnchor());
        QCOMPARE(formatAt(spaceEditor, 0).anchorHref(), prefix);
        for (int i = prefix.size(); i < spaceEditor.toPlainText().size(); ++i)
            QVERIFY(!formatAt(spaceEditor, i).isAnchor());

        TestEditorItem enterEditor;
        enterEditor.setWidth(500);
        enterEditor.setHeight(300);
        pasteText(enterEditor, url);
        enterEditor.setCursorPosition(prefix.size());
        sendKey(enterEditor, Qt::Key_Return);
        QCOMPARE(enterEditor.document()->blockCount(), 2);
        QCOMPARE(enterEditor.document()->findBlockByNumber(0).text(), prefix);
        QCOMPARE(enterEditor.document()->findBlockByNumber(1).text(), tail);
        QTextCursor splitPrefix(enterEditor.document()->findBlockByNumber(0));
        splitPrefix.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(splitPrefix.charFormat().isAnchor());
        QCOMPARE(splitPrefix.charFormat().anchorHref(), prefix);
        QTextCursor splitTail(enterEditor.document()->findBlockByNumber(1));
        splitTail.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QVERIFY(!splitTail.charFormat().isAnchor());
        QVERIFY(!splitTail.charFormat().fontUnderline());
    }

    // Replacing a whole URL or a custom label keeps/updates the target.
    {
        const QString oldUrl = QStringLiteral("https://example.com/old");
        const QString newUrl = QStringLiteral("https://new.example/path");
        TestEditorItem whole;
        whole.setWidth(500);
        whole.setHeight(300);
        pasteText(whole, oldUrl);
        whole.selectAll();
        typeText(whole, newUrl);
        QCOMPARE(whole.toPlainText(), newUrl);
        for (int i = 0; i < newUrl.size(); ++i) {
            QVERIFY(formatAt(whole, i).isAnchor());
            QCOMPARE(formatAt(whole, i).anchorHref(), newUrl);
        }

        TestEditorItem custom;
        custom.setWidth(500);
        custom.setHeight(300);
        pasteText(custom, QStringLiteral("[docs](https://example.com/target)"));
        QCOMPARE(custom.toPlainText(), QStringLiteral("docs"));
        custom.selectAll();
        typeText(custom, QStringLiteral("guide"));
        QCOMPARE(custom.toPlainText(), QStringLiteral("guide"));
        for (int i = 0; i < 5; ++i) {
            QVERIFY(formatAt(custom, i).isAnchor());
            QCOMPARE(formatAt(custom, i).anchorHref(), QStringLiteral("https://example.com/target"));
        }

        TestEditorItem multiline;
        multiline.setWidth(500);
        multiline.setHeight(300);
        pasteText(multiline, QStringLiteral("[see https://example.com](https://example.com/target)"));
        multiline.selectAll();
        sendImeCommit(multiline, QStringLiteral("新标签"));
        QCOMPARE(multiline.toPlainText(), QStringLiteral("新标签"));
        for (int i = 0; i < 3; ++i) {
            QVERIFY(formatAt(multiline, i).isAnchor());
            QCOMPARE(formatAt(multiline, i).anchorHref(), QStringLiteral("https://example.com/target"));
        }
    }

    // Pasting/replacing text inside a rich link keeps the other link's custom
    // target, and typing after a link stays plain.
    {
        TestEditorItem editor;
        editor.setWidth(600);
        editor.setHeight(300);
        auto *richMime = new QMimeData;
        richMime->setHtml(QStringLiteral(
            "<a href=\"https://example.com/longpath\">https://example.com/longpath</a> "
            "<a href=\"https://target.com\">https://other.com</a>"));
        richMime->setText(QStringLiteral("https://example.com/longpath https://other.com"));
        QGuiApplication::clipboard()->setMimeData(richMime);
        editor.paste();
        selectRange(editor, QStringLiteral("https://example.com").size(), 9);
        typeText(editor, QStringLiteral("x"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("https://example.comx https://other.com"));
        QVERIFY(formatAt(editor, 0).isAnchor());
        QCOMPARE(formatAt(editor, 0).anchorHref(), QStringLiteral("https://example.comx"));
        const int secondStart = editor.toPlainText().indexOf(QStringLiteral("https://other.com"));
        QVERIFY(secondStart > 0);
        QVERIFY(formatAt(editor, secondStart + 1).isAnchor());
        QCOMPARE(formatAt(editor, secondStart + 1).anchorHref(), QStringLiteral("https://target.com"));

        TestEditorItem endEditor;
        endEditor.setWidth(500);
        endEditor.setHeight(300);
        const QString url = QStringLiteral("https://github.com/linuxdeepin/treeland/pull/1855");
        pasteText(endEditor, url);
        endEditor.setCursorPosition(url.size());
        sendChar(endEditor, QLatin1Char(' '));
        sendImeCommit(endEditor, QStringLiteral("打字测试"));
        QCOMPARE(endEditor.toPlainText(), url + QStringLiteral(" 打字测试"));
        for (int i = 0; i < url.size(); ++i)
            QVERIFY(formatAt(endEditor, i).isAnchor());
        for (int i = url.size(); i < endEditor.toPlainText().size(); ++i) {
            QVERIFY(!formatAt(endEditor, i).isAnchor());
            QVERIFY(!formatAt(endEditor, i).fontUnderline());
        }
    }

    // Paste inside an auto URL and selection replacement via IME also sync.
    {
        const QString url = QStringLiteral("https://example.com/path");
        TestEditorItem pasteInside;
        pasteInside.setWidth(500);
        pasteInside.setHeight(300);
        pasteText(pasteInside, url);
        pasteInside.setCursorPosition(QStringLiteral("https://example.com/").size());
        auto *insideMime = new QMimeData;
        insideMime->setText(QStringLiteral("x"));
        QGuiApplication::clipboard()->setMimeData(insideMime);
        pasteInside.paste();
        QCOMPARE(pasteInside.toPlainText(), QStringLiteral("https://example.com/xpath"));
        QVERIFY(formatAt(pasteInside, 0).isAnchor());
        QCOMPARE(formatAt(pasteInside, 0).anchorHref(), QStringLiteral("https://example.com/xpath"));
    }

    // Pasting plain text at the end of a link must not inherit the old anchor.
    {
        const QString url = QStringLiteral("https://example.com/path");
        TestEditorItem endPaste;
        endPaste.setWidth(500);
        endPaste.setHeight(300);
        pasteText(endPaste, url);
        endPaste.setCursorPosition(url.size());
        auto *tailMime = new QMimeData;
        tailMime->setText(QStringLiteral(" tail"));
        QGuiApplication::clipboard()->setMimeData(tailMime);
        endPaste.paste();
        QCOMPARE(endPaste.toPlainText(), url + QStringLiteral(" tail"));
        QVERIFY(formatAt(endPaste, 0).isAnchor());
        QCOMPARE(formatAt(endPaste, 0).anchorHref(), url);
        for (int i = url.size(); i < endPaste.toPlainText().size(); ++i) {
            const QTextCharFormat format = formatAt(endPaste, i);
            QVERIFY(!format.isAnchor());
            QVERIFY(!format.fontUnderline());
            QCOMPARE(format.foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);
        }
        // The next typed character also stays plain after the paste.
        typeText(endPaste, QStringLiteral("!"));
        QVERIFY(!formatAt(endPaste, endPaste.toPlainText().size() - 1).isAnchor());
        QVERIFY(!formatAt(endPaste, endPaste.toPlainText().size() - 1).fontUnderline());
    }
}

void TestQmlEditorItem::todoCheckboxInViewAndFoldedParent()
{
    TestEditorItem viewItem;
    viewItem.setWidth(400);
    viewItem.setHeight(300);
    viewItem.setPlainText(QStringLiteral("☐ task"));
    viewItem.setEditing(false);
    QVERIFY(viewItem.isReadOnly());
    QSignalSpy editSpy(&viewItem, &NoteEditorItem::editRequested);
    const QRectF blockRect = viewItem.cursorRect(QTextCursor(viewItem.document()->firstBlock()));
    const QPointF checkboxPoint(blockRect.left() + 5.0, blockRect.center().y());
    sendMouse(viewItem, QEvent::MouseButtonPress, checkboxPoint, Qt::LeftButton, Qt::LeftButton);
    sendMouse(viewItem, QEvent::MouseButtonRelease, checkboxPoint, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(viewItem.toPlainText(), QStringLiteral("☑ task"));
    QCOMPARE(editSpy.count(), 0);
    QVERIFY(viewItem.isReadOnly());
    sendMouse(viewItem, QEvent::MouseButtonPress, checkboxPoint, Qt::LeftButton, Qt::LeftButton);
    sendMouse(viewItem, QEvent::MouseButtonRelease, checkboxPoint, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(viewItem.toPlainText(), QStringLiteral("☐ task"));
    QCOMPARE(editSpy.count(), 0);

    TestEditorItem folded;
    folded.setWidth(400);
    folded.setHeight(300);
    folded.setPlainText(QStringLiteral("☐ a\n☐ b"));
    setTodoLevel(folded, 1, 1);
    folded.setCursorPosition(folded.document()->findBlockByNumber(0).position());
    sendKey(folded, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(folded.isTodoCollapsed(folded.document()->findBlockByNumber(0)));
    QVERIFY(!folded.document()->findBlockByNumber(1).isVisible());
    const QRectF foldedRect = folded.cursorRect(QTextCursor(folded.document()->findBlockByNumber(0)));
    const QPointF parentCheckbox(foldedRect.left() + 6.0, foldedRect.center().y());
    sendMouse(folded, QEvent::MouseButtonPress, parentCheckbox, Qt::LeftButton, Qt::LeftButton);
    sendMouse(folded, QEvent::MouseButtonRelease, parentCheckbox, Qt::LeftButton, Qt::NoButton);
    QCOMPARE(folded.document()->findBlockByNumber(0).text(), QStringLiteral("☑ a"));
    QVERIFY(folded.isTodoCollapsed(folded.document()->findBlockByNumber(0)));
    QVERIFY(!folded.document()->findBlockByNumber(1).isVisible());
}

void TestQmlEditorItem::listIndentRespectsTableBoundaries()
{
    TestEditorItem editor;
    editor.setWidth(500);
    editor.setHeight(400);
    editor.insertTable(2, 2);
    QTextTable *table = findTable(editor);
    QVERIFY(table);
    QTextCursor cell = table->cellAt(1, 0).firstCursorPosition();
    cell.insertText(QStringLiteral("a"));
    cell.insertBlock();
    cell.insertText(QStringLiteral("b"));
    QTextListFormat listFormat;
    listFormat.setStyle(QTextListFormat::ListDisc);
    listFormat.setIndent(1);
    QTextCursor first(table->cellAt(1, 0).firstCursorPosition());
    QTextList *cellList = first.createList(listFormat);
    QTextBlock second = table->cellAt(1, 0).firstCursorPosition().block().next();
    cellList->add(second);

    QTextCursor other(table->cellAt(1, 1).firstCursorPosition());
    other.insertText(QStringLiteral("x"));
    other.createList(listFormat);
    QTextBlock otherBlock = table->cellAt(1, 1).firstCursorPosition().block();
    editor.setTextCursor(QTextCursor(otherBlock));
    sendKey(editor, Qt::Key_Tab);
    QVERIFY(otherBlock.textList() != nullptr);
    QCOMPARE(otherBlock.textList()->format().indent(), 1);

    QTextList *otherList = otherBlock.textList();
    QTextListFormat deep = otherList->format();
    deep.setIndent(2);
    otherList->setFormat(deep);
    QTextBlock shifted = table->cellAt(1, 0).firstCursorPosition().block().next();
    editor.setTextCursor(QTextCursor(shifted));
    sendKey(editor, Qt::Key_Tab);
    QVERIFY(table->cellAt(1, 0).firstCursorPosition().block().next().textList() != nullptr);
    QCOMPARE(table->cellAt(1, 0).firstCursorPosition().block().next().textList()->format().indent(), 2);
    QCOMPARE(table->cellAt(1, 1).firstCursorPosition().block().textList()->format().indent(), 2);
}

void TestQmlEditorItem::readOnlyReleasesFocusAndHidesCaret()
{
    QQuickWindow window;
    window.setColor(Qt::transparent);
    window.resize(320, 200);
    auto *item = new TestEditorItem(window.contentItem());
    item->setWidth(320);
    item->setHeight(200);
    item->setPlainText(QStringLiteral("focus test"));
    window.show();
    QCoreApplication::processEvents();
    item->forceActiveFocus(Qt::OtherFocusReason);
    QTest::qWait(30);
    QCoreApplication::processEvents();

    const QImage editingWithCursor = item->renderToImage(QSize(320, 200), 1.0, true);
    const QImage editingWithoutCursor = item->renderToImage(QSize(320, 200), 1.0, false);
    QVERIFY(editingWithCursor != editingWithoutCursor);

    item->setEditing(false);
    QVERIFY(item->isReadOnly());
    QVERIFY(!item->hasActiveFocus());
    QVERIFY(window.activeFocusItem() != item);
    const QImage readOnlyWithCursorFlag = item->renderToImage(QSize(320, 200), 1.0, true);
    const QImage readOnlyWithoutCursor = item->renderToImage(QSize(320, 200), 1.0, false);
    QCOMPARE(readOnlyWithCursorFlag, readOnlyWithoutCursor);
    window.close();
}

void TestQmlEditorItem::renderCacheAndPerformanceCounters()
{
    QQuickWindow window;
    window.setColor(Qt::transparent);
    window.resize(360, 220);
    auto *item = new TestEditorItem(window.contentItem());
    item->setWidth(360);
    item->setHeight(220);
    QStringList lines;
    for (int i = 0; i < 80; ++i)
        lines.append(QStringLiteral("Line %1 with some text for a long document").arg(i));
    item->setPlainText(lines.join(QLatin1Char('\n')));
    item->setCursorPosition(0);
    window.show();
    QCoreApplication::processEvents();
    item->forceActiveFocus(Qt::OtherFocusReason);
    QTest::qWait(60);
    QCoreApplication::processEvents();

    QTRY_VERIFY(item->basePaintCount() >= 1);
    const quint64 basePaintBefore = item->basePaintCount();
    const quint64 baseUploadBefore = item->baseTextureUploadCount();
    const quint64 baseVersionBefore = item->baseImageVersion();
    const quint64 overlayVersionBefore = item->overlayImageVersion();
    const quint64 overlayPaintBefore = item->overlayPaintCount();

    // Navigation moves only the caret overlay and reuses the base texture.
    sendKey(*item, Qt::Key_Right);
    QTest::qWait(40);
    QCoreApplication::processEvents();
    QCOMPARE(item->basePaintCount(), basePaintBefore);
    QCOMPARE(item->baseTextureUploadCount(), baseUploadBefore);
    QCOMPARE(item->baseImageVersion(), baseVersionBefore);
    QVERIFY(item->overlayImageVersion() > overlayVersionBefore);
    QVERIFY(item->overlayPaintCount() > overlayPaintBefore);

    // IME preedit updates only the local overlay; no base repaint/upload.
    const quint64 overlayVersionAfterNav = item->overlayImageVersion();
    sendIme(*item, QStringLiteral("ni"), QString());
    QTest::qWait(40);
    QCoreApplication::processEvents();
    QCOMPARE(item->basePaintCount(), basePaintBefore);
    QCOMPARE(item->baseTextureUploadCount(), baseUploadBefore);
    QCOMPARE(item->baseImageVersion(), baseVersionBefore);
    QVERIFY(item->overlayImageVersion() > overlayVersionAfterNav);

    // Committing changes the document, so the base image/texture updates once.
    sendIme(*item, QString(), QStringLiteral("你"));
    QTest::qWait(40);
    QCoreApplication::processEvents();
    QVERIFY(item->basePaintCount() > basePaintBefore);
    QVERIFY(item->baseTextureUploadCount() > baseUploadBefore);
    QVERIFY(item->baseImageVersion() > baseVersionBefore);

    // Cancelling a preedit clears the local overlay without touching the base.
    const quint64 basePaintAfterCommit = item->basePaintCount();
    const quint64 baseUploadAfterCommit = item->baseTextureUploadCount();
    sendIme(*item, QStringLiteral("cancel"), QString());
    QTest::qWait(30);
    QCoreApplication::processEvents();
    sendIme(*item, QString(), QString());
    QTest::qWait(30);
    QCoreApplication::processEvents();
    QCOMPARE(item->basePaintCount(), basePaintAfterCommit);
    QCOMPARE(item->baseTextureUploadCount(), baseUploadAfterCommit);
    window.close();
}

void TestQmlEditorItem::dragDropAndPreeditSelectionNewline()
{
    TestEditorItem editor;
    editor.setWidth(400);
    editor.setHeight(300);
    editor.setPlainText(QString());
    editor.setCursorPosition(0);
    auto *mime = new QMimeData;
    mime->setText(QStringLiteral("# Drop\n\n- one\n- two"));
    QDragEnterEvent enter(QPoint(10, 10), Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
    editor.dragEnterEvent(&enter);
    QVERIFY(enter.isAccepted());
    QDropEvent drop(QPointF(10, 15), Qt::CopyAction, mime, Qt::NoButton, Qt::NoModifier);
    editor.dropEvent(&drop);
    QVERIFY(drop.isAccepted());
    QVERIFY(editor.toPlainText().contains(QStringLiteral("Drop")));
    QVERIFY(editor.toPlainText().contains(QStringLiteral("one")));
    bool foundHeading = false;
    for (QTextBlock block = editor.document()->firstBlock(); block.isValid(); block = block.next()) {
        if (block.text() == QStringLiteral("Drop")
            && block.blockFormat().headingLevel() == 1) {
            foundHeading = true;
        }
    }
    QVERIFY(foundHeading);

    editor.setEditing(false);
    QDragEnterEvent readOnlyEnter(QPoint(10, 10), Qt::CopyAction, mime,
                                  Qt::LeftButton, Qt::NoModifier);
    editor.dragEnterEvent(&readOnlyEnter);
    QVERIFY(!readOnlyEnter.isAccepted());

    TestEditorItem preeditItem;
    preeditItem.setWidth(400);
    preeditItem.setHeight(300);
    preeditItem.setPlainText(QStringLiteral("abc"));
    preeditItem.setCursorPosition(3);
    const QImage baseline = preeditItem.renderToImage(QSize(400, 300), 1.0, false);
    const int cursorTop = int(preeditItem.cursorRect().top());
    QList<QInputMethodEvent::Attribute> attrs;
    attrs.append(QInputMethodEvent::Attribute(QInputMethodEvent::Cursor, 8, 1, QVariant()));
    attrs.append(QInputMethodEvent::Attribute(QInputMethodEvent::Selection, 2, 5, QVariant()));
    QInputMethodEvent ime(QStringLiteral("first\nsecond"), attrs);
    preeditItem.inputMethodEvent(&ime);
    QVERIFY(preeditItem.isPreeditActive());
    QCOMPARE(preeditItem.preeditString(), QStringLiteral("first\nsecond"));
    QCOMPARE(preeditItem.inputMethodQuery(Qt::ImCurrentSelection).toString(),
             QStringLiteral("rst\ns"));
    const QRectF imeCursor = preeditItem.inputMethodQuery(Qt::ImCursorRectangle).toRectF();
    QVERIFY(imeCursor.top() > cursorTop);
    const QImage preeditImage = preeditItem.renderToImage(QSize(400, 300), 1.0, false);
    QVERIFY(preeditImage != baseline);
    QCOMPARE(preeditItem.toPlainText(), QStringLiteral("abc"));
    QInputMethodEvent cancel;
    preeditItem.inputMethodEvent(&cancel);
    QVERIFY(!preeditItem.isPreeditActive());
    QCOMPARE(preeditItem.renderToImage(QSize(400, 300), 1.0, false), baseline);
}

void TestQmlEditorItem::paintNodeRebuildAndUploadRetry()
{
    QQuickWindow window;
    window.setColor(Qt::transparent);
    window.resize(320, 200);
    auto *item = new TestEditorItem;
    item->m_failNextTextureUploads = 1;
    item->setParentItem(window.contentItem());
    item->setWidth(320);
    item->setHeight(200);
    item->setPlainText(QStringLiteral("upload retry"));
    window.show();
    QCoreApplication::processEvents();
    item->forceActiveFocus(Qt::OtherFocusReason);
    QTest::qWait(40);
    QCoreApplication::processEvents();

    QTRY_VERIFY(item->m_textureUploadFailures >= 1);
    QTRY_VERIFY(item->baseTextureUploadCount() >= 1);
    const QImage firstShot = window.grabWindow();
    QVERIFY(!firstShot.isNull());
    int firstOpaque = 0;
    for (int y = 0; y < firstShot.height(); ++y) {
        for (int x = 0; x < firstShot.width(); ++x) {
            if (firstShot.pixelColor(x, y).alpha() > 0)
                ++firstOpaque;
        }
    }
    QVERIFY(firstOpaque > 0);

    const quint64 uploadsBefore = item->baseTextureUploadCount();
    QQuickWindow window2;
    window2.setColor(Qt::transparent);
    window2.resize(300, 180);
    item->setParentItem(window2.contentItem());
    item->setWidth(300);
    item->setHeight(180);
    window2.show();
    QCoreApplication::processEvents();
    item->forceActiveFocus(Qt::OtherFocusReason);
    QTest::qWait(50);
    QCoreApplication::processEvents();
    QTRY_VERIFY(item->baseTextureUploadCount() > uploadsBefore);
    const QImage secondShot = window2.grabWindow();
    QVERIFY(!secondShot.isNull());
    int secondOpaque = 0;
    for (int y = 0; y < secondShot.height(); ++y) {
        for (int x = 0; x < secondShot.width(); ++x) {
            if (secondShot.pixelColor(x, y).alpha() > 0)
                ++secondOpaque;
        }
    }
    QVERIFY(secondOpaque > 0);

    window.close();
    window2.close();
    QCoreApplication::processEvents();
    item->setParentItem(nullptr);
    delete item;
}

void TestQmlEditorItem::longCodeBlockScrollGeometryAndLineNumbers()
{
    TestEditorItem item;
    item.setWidth(400);
    item.setHeight(140);
    QStringList lines;
    for (int i = 0; i < 60; ++i)
        lines.append(QStringLiteral("code line %1").arg(i));
    item.loadMarkdown(QStringLiteral("```\n") + lines.join(QLatin1Char('\n'))
                      + QStringLiteral("\n```"));
    auto findBlockByText = [&item](const QString &text) {
        for (QTextBlock block = item.document()->firstBlock(); block.isValid();
             block = block.next()) {
            if (block.text() == text)
                return block;
        }
        return QTextBlock();
    };
    const QTextBlock block0 = findBlockByText(QStringLiteral("code line 0"));
    const QTextBlock block25 = findBlockByText(QStringLiteral("code line 25"));
    const QTextBlock block30 = findBlockByText(QStringLiteral("code line 30"));
    QVERIFY(block0.isValid());
    QVERIFY(block25.isValid());
    QVERIFY(block30.isValid());
    QCOMPARE(item.codeBlockLineNumber(block0), 1);
    QCOMPARE(item.codeBlockLineNumber(block25), 26);
    const QRectF fullCard = item.codeBlockCardRect(block0);
    QVERIFY(fullCard.isValid());
    QVERIFY(fullCard.height() > item.height());
    const qreal lineTop25 = item.cursorRect(QTextCursor(block25)).top();
    const qreal scrollTarget = std::max<qreal>(0.0, lineTop25 - 4.0);
    QVERIFY(scrollTarget > 20.0);
    item.setContentY(scrollTarget);
    QVERIFY(item.contentY() > 0.0);
    const QRectF visibleLine25 = item.cursorRect(QTextCursor(block25));
    QVERIFY(visibleLine25.top() >= 0.0);
    QVERIFY(visibleLine25.bottom() <= item.height());
    QCOMPARE(item.codeBlockLineNumber(block25), 26);
    QCOMPARE(item.codeBlockLineNumber(block30), 31);
    const QRectF scrolledCard = item.codeBlockCardRect(block25);
    QCOMPARE(scrolledCard.height(), fullCard.height());
    QCOMPARE(scrolledCard.top(), fullCard.top() - item.contentY());
    QVERIFY(scrolledCard.top() < 0.0);
    QVERIFY(scrolledCard.top() + CodeBlockPadding < 0.0);
    const QImage shot = item.renderToImage(QSize(400, 140), 1.0, false);
    int opaque = 0;
    for (int y = 0; y < shot.height(); ++y) {
        for (int x = 0; x < shot.width(); ++x) {
            if (shot.pixelColor(x, y).alpha() > 0)
                ++opaque;
        }
    }
    QVERIFY(opaque > 0);
}

QTEST_MAIN(TestQmlEditorItem)
#include "tst_qml_editor_item.moc"
