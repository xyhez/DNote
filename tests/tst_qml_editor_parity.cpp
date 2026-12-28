#include "NoteEditorItem.h"
#include "NoteEditorMetrics.h"
#include "theme/Theme.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFocusEvent>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGlyphRun>
#include <QGuiApplication>
#include <QImage>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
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
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace NoteEditorMetrics;

/*
 * Phase 3 parity migration for the removed Widgets editor suite (155 cases)
 * and the editor-side contracts of the removed transfer suite (11 cases).
 *
 * This parity suite complements tst_qml_editor_item.cpp (38 slots), which
 * already carries the core QML-editor coverage; the slots below focus on
 * porting the legacy assertion-level cases (including pixel/geometry, undo,
 * font/layout and link-token regressions) that were not yet exercised there.
 *
 * The legacy Widgets editor used QTextEdit/QWidget subclasses. The native QML
 * editor keeps the same QTextDocument semantics but intentionally moves chrome
 * to QML. The following legacy cases are therefore N/A here and are documented
 * instead of being silently dropped:
 *
 *  - slashMenuLivesInsideViewport: QML overlay is a sibling in the shell, not
 *    a child widget of a QTextEdit viewport. This file still verifies the
 *    slashMenuAnchor stays inside the item viewport (editor-side geometry).
 *  - manualInsertMenuFiltersAndInsertsTable's QLineEdit part and
 *    slashMenuStaysVisibleWhileFiltering's widget focus: the overlay text field
 *    belongs to the QML shell. The filtering/activation API is covered here.
 *  - selectionDoesNotShowFloatingToolBar: the old QTextEdit child widget was
 *    removed with Widgets; QML shell owns any selection UI.
 *  - ctrlFSearchHighlightsMatchesYellow's find bar QLineEdit/QLabel/focus and
 *    Ctrl+EInsideFindBarDoesNotReachEditor: the find bar is a QML shell widget
 *    and events addressed to it never enter NoteEditorItem. This file covers
 *    find API/count/cycle, view-mode search, highlights and pixel colors.
 *  - lucideIconsRenderEveryTypeWithRequestedColor and
 *    lucideIconsKeepColorAlphaAndHiDpiDetail: IconFactory was removed with the
 *    Widgets UI and is not part of the editor core (dnote_editor), so these
 *    icon-font checks are intentionally not migrated here.
 *  - Widgets transfer controller/dialog cases (file naming, asset copying,
 *    progress dialog, export selection dialog): MarkdownTransfer is covered by
 *    tests/tst_markdown_transfer.cpp, and NoteManager import/export/dialog
 *    wiring is covered by tests/tst_qml_integration.cpp. The editor-side
 *    Markdown/HTML/image source contract is covered by
 *    transferEditorContractParity below.
 */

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
};

void sendKey(TestEditorItem &item, int key, Qt::KeyboardModifiers mods = Qt::NoModifier,
             const QString &text = QString())
{
    QKeyEvent press(QEvent::KeyPress, key, mods, text);
    item.keyPressEvent(&press);
}

int keyForChar(QChar ch)
{
    if (ch == QLatin1Char(' '))
        return Qt::Key_Space;
    if (ch == QLatin1Char('/'))
        return Qt::Key_Slash;
    if (ch == QLatin1Char('.'))
        return Qt::Key_Period;
    if (ch == QLatin1Char('-'))
        return Qt::Key_Minus;
    if (ch == QLatin1Char('`'))
        return Qt::Key_QuoteLeft;
    if (ch == QLatin1Char('='))
        return Qt::Key_Equal;
    if (ch == QLatin1Char('['))
        return Qt::Key_BracketLeft;
    if (ch == QLatin1Char(']'))
        return Qt::Key_BracketRight;
    if (ch == QLatin1Char(';'))
        return Qt::Key_Semicolon;
    if (ch == QLatin1Char('\''))
        return Qt::Key_Apostrophe;
    if (ch == QLatin1Char(','))
        return Qt::Key_Comma;
    if (ch == QLatin1Char('+'))
        return Qt::Key_Plus;
    if (ch.isLetterOrNumber())
        return ch.toUpper().unicode();
    return 0;
}

void sendChar(TestEditorItem &item, QChar ch, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    sendKey(item, keyForChar(ch), mods, QString(ch));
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

void commitIme(TestEditorItem &item, const QString &text)
{
    QInputMethodEvent ime;
    ime.setCommitString(text);
    item.inputMethodEvent(&ime);
}

void pasteText(TestEditorItem &item, const QString &text)
{
    auto *mime = new QMimeData;
    mime->setText(text);
    QGuiApplication::clipboard()->setMimeData(mime);
    item.paste();
}

void pasteRich(TestEditorItem &item, const QString &html, const QString &text)
{
    auto *mime = new QMimeData;
    mime->setHtml(html);
    mime->setText(text);
    QGuiApplication::clipboard()->setMimeData(mime);
    item.paste();
}

QTextCharFormat charFormatAt(NoteEditorItem &item, int index)
{
    QTextCursor probe(item.document());
    probe.setPosition(std::clamp(index + 1, 0, item.document()->characterCount() - 1));
    return probe.charFormat();
}

bool charIsInlineCode(NoteEditorItem &item, int index)
{
    return charFormatAt(item, index).fontFixedPitch();
}

qreal minimumLineHeight(const QTextBlock &block)
{
    const QTextBlockFormat format = block.blockFormat();
    return format.lineHeightType() == QTextBlockFormat::MinimumHeight
            || format.lineHeightType() == QTextBlockFormat::FixedHeight
        ? format.lineHeight()
        : -1.0;
}

bool hasVisibleBackgroundForTest(const QBrush &brush)
{
    return brush.style() != Qt::NoBrush && brush.color().alpha() > 0;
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

QTextImageFormat imageFormatOf(NoteEditorItem &item, const QTextCursor &imageCursor)
{
    QTextCursor probe = imageCursor;
    if (!probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return QTextImageFormat();
    return probe.charFormat().toImageFormat();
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
    const QTextBlock block = item.document()->findBlockByNumber(blockNumber);
    QTextCursor cursor(block);
    QTextBlockFormat format = cursor.blockFormat();
    format.setLeftMargin(NoteEditorMetrics::TodoGutter
                        + level * NoteEditorMetrics::TodoIndentStep);
    applyBlockLineHeight(format, item.baseFontPointSize());
    cursor.setBlockFormat(format);
}

int listIndentAt(NoteEditorItem &item, int blockNumber)
{
    const QTextBlock block = item.document()->findBlockByNumber(blockNumber);
    return block.textList() ? block.textList()->format().indent() : 0;
}

void moveCursorToBlock(NoteEditorItem &item, int blockNumber)
{
    const QTextBlock block = item.document()->findBlockByNumber(blockNumber);
    item.setTextCursor(QTextCursor(block));
}

void selectRange(NoteEditorItem &item, int start, int length)
{
    QTextCursor cursor(item.document());
    cursor.setPosition(start);
    cursor.setPosition(start + length, QTextCursor::KeepAnchor);
    item.setTextCursor(cursor);
}

QImage renderItem(NoteEditorItem &item, int width, int height)
{
    item.setPaintBackground(true);
    return item.renderToImage(QSize(width, height), 1.0, false);
}

QTextBlock blockWithText(NoteEditorItem &item, const QString &text)
{
    for (QTextBlock block = item.document()->firstBlock(); block.isValid(); block = block.next()) {
        if (block.text().trimmed() == text)
            return block;
    }
    return QTextBlock();
}

} // namespace

class TestQmlEditorParity : public QObject
{
    Q_OBJECT
private slots:
    void formattingFontsAndPaletteParity();
    void blockEditingCodeAndInlineParity();
    void markdownPasteAndExportParity();
    void markdownEscapesAndTableParity();
    void inlineCodeEditingParity();
    void inlineCodePixelGeometryParity();
    void todoHierarchyParity();
    void listHierarchyParity();
    void todoCollapseAndKeyboardParity();
    void imageResizeAndGeometryParity();
    void imageHandlePixelParity();
    void tableEditingParity();
    void linkPasteAndFormatParity();
    void plainPasteDefaultColorParity();
    void linkEditingUndoAndBoundariesParity();
    void linkEditingHtmlRoundTripParity();
    void findAndViewModeParity();
    void themeFontsAndFallbackParity();
    void lineHeightAndYuqueParity();
    void legacyLayoutAndNormalizationParity();
    void transferEditorContractParity();
};

// Legacy: loadAndRoundTrip, formatting, todoBlock, editingAndFontSize,
// nestedTodoIndent, selectionTextColorAppliesAndClears,
// selectionFontSizeAppliesAndClears, textColorAndSizeSurviveHtmlRoundTrip,
// darkCustomColorRecolorsQuoteText, baseSizeChangePreservesSelectionSize,
// customPaletteUsesContrastingInk, selectionColorsDeriveFromPaperWithReadableContrast,
// noteFontFamilySurvivesBaseSizeChange, darkCustomColorRecolorsTextAndLinks.
void TestQmlEditorParity::formattingFontsAndPaletteParity()
{
    TestEditorItem editor;
    editor.loadHtml(QStringLiteral("<p>你好 DNote</p>"));
    QCOMPARE(editor.toPlainText().trimmed(), QStringLiteral("你好 DNote"));
    QVERIFY(editor.noteHtml().contains(QStringLiteral("你好 DNote")));

    editor.setPlainText(QStringLiteral("hello"));
    editor.selectAll();
    editor.toggleBold();
    QVERIFY(editor.bold());
    const QString html = editor.noteHtml();
    QVERIFY(html.contains(QStringLiteral("font-weight:700"))
            || html.contains(QStringLiteral("font-weight:bold")));
    editor.setHeadingLevel(1);
    QCOMPARE(editor.headingLevel(), 1);
    editor.setHeadingLevel(0);
    QCOMPARE(editor.headingLevel(), 0);

    TestEditorItem todo;
    todo.setPlainText(QStringLiteral("task"));
    todo.setCursorPosition(0);
    todo.toggleTodo();
    QVERIFY(todo.toPlainText().startsWith(QStringLiteral("☐ ")));
    QVERIFY(todo.inTodo());
    sendKey(todo, Qt::Key_Tab);
    QVERIFY(todo.textCursor().blockFormat().leftMargin() >= 24);
    sendKey(todo, Qt::Key_Backtab);
    QVERIFY(todo.textCursor().blockFormat().leftMargin() < 24);

    TestEditorItem editing;
    editing.loadHtml(QStringLiteral("<p>hello</p>"));
    editing.setEditing(false);
    QVERIFY(editing.isReadOnly());
    editing.setEditing(true);
    QVERIFY(!editing.isReadOnly());

    TestEditorItem colors;
    colors.setPlainText(QStringLiteral("abc"));
    selectRange(colors, 1, 1);
    colors.setTextColor(QColor(QStringLiteral("#A3273A")));
    QCOMPARE(charFormatAt(colors, 1).foreground().color(), QColor(QStringLiteral("#A3273A")));
    colors.setTextColor(QColor());
    QCOMPARE(charFormatAt(colors, 1).foreground().color(),
             Theme::notePalette(NoteColor::Yellow).ink);

    TestEditorItem sizes;
    sizes.setPlainText(QStringLiteral("abc"));
    selectRange(sizes, 1, 1);
    sizes.setSelectionFontPointSize(20);
    QCOMPARE(qRound(charFormatAt(sizes, 1).fontPointSize()), 20);
    QCOMPARE(qRound(sizes.currentTextPointSize()), 20);
    sizes.setSelectionFontPointSize(0);
    QCOMPARE(qRound(charFormatAt(sizes, 1).fontPointSize()), 11);
    QCOMPARE(qRound(sizes.currentTextPointSize()), 11);

    TestEditorItem roundTrip;
    roundTrip.setPlainText(QStringLiteral("abc"));
    selectRange(roundTrip, 1, 1);
    roundTrip.setTextColor(QColor(QStringLiteral("#1657AD")));
    roundTrip.setSelectionFontPointSize(24);
    TestEditorItem restored;
    restored.loadHtml(roundTrip.noteHtml());
    const int position = restored.toPlainText().indexOf(QStringLiteral("abc")) + 2;
    QTextCursor restoredProbe(restored.document());
    restoredProbe.setPosition(position);
    QCOMPARE(restoredProbe.charFormat().foreground().color(), QColor(QStringLiteral("#1657AD")));
    QCOMPARE(qRound(restoredProbe.charFormat().fontPointSize()), 24);

    TestEditorItem darkQuote;
    darkQuote.setPlainText(QStringLiteral("quoted"));
    darkQuote.toggleQuote();
    darkQuote.setNoteColor(NoteColor::Yellow, QStringLiteral("#202126"));
    const Theme::NotePalette dark =
        Theme::notePalette(NoteColor::Yellow, QStringLiteral("#202126"));
    QTextCursor quoteProbe(darkQuote.document());
    quoteProbe.setPosition(1);
    QCOMPARE(quoteProbe.charFormat().foreground().color(), dark.ink);

    TestEditorItem baseSize;
    baseSize.setPlainText(QStringLiteral("abc"));
    selectRange(baseSize, 1, 1);
    baseSize.setSelectionFontPointSize(24);
    baseSize.setBaseFontPointSize(16);
    QCOMPARE(qRound(charFormatAt(baseSize, 1).fontPointSize()), 24);
    QCOMPARE(qRound(charFormatAt(baseSize, 0).fontPointSize()), 16);

    const Theme::NotePalette preset = Theme::notePalette(NoteColor::Yellow);
    QCOMPARE(preset.paper, QColor(QStringLiteral("#FFF3C4")));
    QCOMPARE(preset.ink, QColor(QStringLiteral("#2B2B2B")));
    QVERIFY(Theme::isDarkPaper(dark.paper));
    QVERIFY(dark.ink.lightness() > 128);
    QCOMPARE(dark.paper, QColor(QStringLiteral("#202126")));
    QCOMPARE(Theme::notePalette(NoteColor::Pink, QStringLiteral("bad")).paper,
             Theme::notePalette(NoteColor::Pink).paper);

    auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92
                                  : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    auto luminance = [&linear](const QColor &color) {
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
            + 0.0722 * linear(color.blueF());
    };
    auto contrast = [&luminance](const QColor &left, const QColor &right) {
        const qreal a = luminance(left);
        const qreal b = luminance(right);
        return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
    };
    for (NoteColor color : {NoteColor::Yellow, NoteColor::Mint,
                            NoteColor::Blue, NoteColor::Pink}) {
        const Theme::NotePalette palette = Theme::notePalette(color);
        QVERIFY(palette.selection != palette.paper);
        QVERIFY2(contrast(palette.selection, palette.paper) >= 1.5,
                 qPrintable(Theme::colorName(color)));
        QVERIFY2(contrast(palette.selectionText, palette.selection) >= 7.0,
                 qPrintable(Theme::colorName(color)));
        QVERIFY(contrast(palette.selectionText, palette.paper)
                > contrast(palette.ink, palette.paper));
    }
    const QStringList customColors = {
        QStringLiteral("#3E4254"), QStringLiteral("#777777"),
        QStringLiteral("#757575"), QStringLiteral("#7F7F7F"),
        QStringLiteral("#808080"), QStringLiteral("#0000A0"),
        QStringLiteral("#000000"), QStringLiteral("#FFFFFF"),
    };
    for (const QString &custom : customColors) {
        const Theme::NotePalette palette = Theme::notePalette(NoteColor::Yellow, custom);
        QVERIFY2(contrast(palette.selection, palette.paper) >= 1.5, qPrintable(custom));
        QVERIFY2(contrast(palette.selectionText, palette.selection) >= 4.5, qPrintable(custom));
    }
    QCOMPARE(Theme::notePalette(NoteColor::Yellow, QStringLiteral("#3E4254")).selectionText,
             QColor(Qt::white));

    TestEditorItem selectionItem;
    const Theme::NotePalette yellow = Theme::notePalette(NoteColor::Yellow);
    QCOMPARE(selectionItem.selectionColor(), yellow.selection);
    selectionItem.setNoteColor(NoteColor::Pink);
    QCOMPARE(selectionItem.selectionColor(), Theme::notePalette(NoteColor::Pink).selection);
    selectionItem.setNoteColor(NoteColor::Yellow, QStringLiteral("#3E4254"));
    QCOMPARE(selectionItem.selectionColor(),
             Theme::notePalette(NoteColor::Yellow, QStringLiteral("#3E4254")).selection);

    TestEditorItem family;
    family.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    QCOMPARE(family.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
    family.setBaseFontPointSize(16);
    QCOMPARE(family.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));

    TestEditorItem darkLinks;
    darkLinks.loadHtml(QStringLiteral(
        "<p>plain <a href=\"https://example.com\">link</a></p>"));
    darkLinks.setNoteColor(NoteColor::Yellow, QStringLiteral("#202126"));
    QCOMPARE(charFormatAt(darkLinks, 0).foreground().color(), dark.ink);
    const int linkPosition = darkLinks.toPlainText().indexOf(QStringLiteral("link"));
    QVERIFY(linkPosition >= 0);
    const QTextCharFormat linkFormat = charFormatAt(darkLinks, linkPosition);
    QVERIFY(linkFormat.isAnchor());
    QCOMPARE(linkFormat.foreground().color(), dark.link);
}

// Legacy: codeBlockCanBeEnabled, codeBlockDoesNotContinueAfterEnter,
// enterCreatesMultipleBlankLines, shiftEnterOnEmptyParagraphInsertsSoftBreak,
// ctrlIIsNotItalicShortcut, inlineCodeAppliesAfterClearFormatting,
// numberedHeadingCoexistsWithOrderedLists, quoteBlockToggles,
// quoteContinuesAndEndsOnEnter, headingSizeFollowsBodySize,
// markdownPrefixWorksWithIndent.
void TestQmlEditorParity::blockEditingCodeAndInlineParity()
{
    TestEditorItem code;
    code.setPlainText(QStringLiteral("code"));
    code.setCursorPosition(0);
    QVERIFY(!code.inCodeBlock());
    code.toggleCodeBlock();
    QVERIFY(code.inCodeBlock());
    const QBrush background = code.textCursor().blockFormat().background();
    QVERIFY(background.style() != Qt::NoBrush);
    QVERIFY(background.color().alpha() > 0);
    sendKey(code, Qt::Key_Return);
    QCOMPARE(code.textCursor().blockFormat().background().color().alpha(), 0);
    QCOMPARE(minimumLineHeight(code.textCursor().block()), 26.1);

    TestEditorItem lines;
    lines.setWidth(400);
    lines.setHeight(300);
    typeText(lines, QStringLiteral("line1"));
    for (int i = 0; i < 3; ++i)
        sendKey(lines, Qt::Key_Return);
    QCOMPARE(lines.document()->blockCount(), 4);
    QCOMPARE(lines.toPlainText(), QStringLiteral("line1\n\n\n"));
    for (QTextBlock block = lines.document()->firstBlock(); block.isValid(); block = block.next()) {
        QVERIFY(block.isVisible());
        QCOMPARE(minimumLineHeight(block), 26.1);
    }
    typeText(lines, QStringLiteral("line2"));
    QCOMPARE(lines.toPlainText(), QStringLiteral("line1\n\n\nline2"));
    QCOMPARE(lines.document()->blockCount(), 4);

    TestEditorItem empty;
    empty.setWidth(400);
    empty.setHeight(300);
    sendKey(empty, Qt::Key_Return);
    sendKey(empty, Qt::Key_Return);
    QCOMPARE(empty.document()->blockCount(), 3);
    QCOMPARE(empty.toPlainText(), QStringLiteral("\n\n"));
    empty.undo();
    QCOMPARE(empty.document()->blockCount(), 2);

    TestEditorItem softBreak;
    softBreak.setWidth(400);
    softBreak.setHeight(300);
    typeText(softBreak, QStringLiteral("line1"));
    sendKey(softBreak, Qt::Key_Return);
    sendKey(softBreak, Qt::Key_Return, Qt::ShiftModifier);
    QCOMPARE(softBreak.document()->blockCount(), 2);
    const QTextBlock softLine = softBreak.document()->findBlockByNumber(1);
    QVERIFY(softLine.isValid());
    QCOMPARE(softLine.text(), QString(QChar(0x2028)));
    sendKey(softBreak, Qt::Key_Return);
    QCOMPARE(softBreak.document()->blockCount(), 3);

    TestEditorItem shortcuts;
    shortcuts.loadHtml(QStringLiteral("<p>hello</p>"));
    shortcuts.selectAll();
    sendKey(shortcuts, Qt::Key_I, Qt::ControlModifier);
    QVERIFY(!shortcuts.italic());
    QCOMPARE(shortcuts.toPlainText(), QStringLiteral("hello"));
    sendKey(shortcuts, Qt::Key_B, Qt::ControlModifier);
    QVERIFY(shortcuts.bold());

    TestEditorItem inlineAfterClear;
    inlineAfterClear.setPlainText(QStringLiteral("code"));
    inlineAfterClear.selectAll();
    inlineAfterClear.clearFormatting();
    inlineAfterClear.selectAll();
    inlineAfterClear.toggleInlineCode();
    const QStringList families = inlineAfterClear.currentCharFormat().fontFamilies().toStringList();
    QVERIFY(!families.isEmpty());
    QVERIFY(families.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));

    TestEditorItem numbering;
    sendChar(numbering, QLatin1Char('#'));
    sendChar(numbering, QLatin1Char(' '));
    QCOMPARE(numbering.headingLevel(), 1);
    typeText(numbering, QStringLiteral("1. "));
    typeText(numbering, QStringLiteral("项目概述"));
    QCOMPARE(numbering.headingLevel(), 1);
    QVERIFY(!numbering.inList());
    QCOMPARE(numbering.toPlainText(), QStringLiteral("1. 项目概述"));

    TestEditorItem slashNumbering;
    sendChar(slashNumbering, QLatin1Char('/'));
    sendChar(slashNumbering, QLatin1Char('2'));
    sendKey(slashNumbering, Qt::Key_Return);
    QCOMPARE(slashNumbering.headingLevel(), 2);
    typeText(slashNumbering, QStringLiteral("1. "));
    typeText(slashNumbering, QStringLiteral("标题"));
    QCOMPARE(slashNumbering.headingLevel(), 2);
    QVERIFY(!slashNumbering.inList());
    QCOMPARE(slashNumbering.toPlainText(), QStringLiteral("1. 标题"));

    TestEditorItem list;
    typeText(list, QStringLiteral("1."));
    sendChar(list, QLatin1Char(' '));
    QVERIFY(list.inList());
    QCOMPARE(list.listStyle(), int(QTextListFormat::ListDecimal));
    typeText(list, QStringLiteral("第一项"));
    QCOMPARE(list.toPlainText(), QStringLiteral("第一项"));

    TestEditorItem quote;
    quote.setPlainText(QStringLiteral("quote"));
    QVERIFY(!quote.inQuote());
    quote.toggleQuote();
    QVERIFY(quote.inQuote());
    QCOMPARE(quote.textCursor().blockFormat().leftMargin(), 10.0);
    quote.toggleQuote();
    QVERIFY(!quote.inQuote());
    QCOMPARE(quote.textCursor().blockFormat().leftMargin(), 0.0);

    TestEditorItem quoteEnter;
    quoteEnter.setPlainText(QStringLiteral("quote"));
    quoteEnter.toggleQuote();
    quoteEnter.setCursorPosition(quoteEnter.toPlainText().size());
    sendKey(quoteEnter, Qt::Key_Return);
    QVERIFY(quoteEnter.inQuote());
    sendKey(quoteEnter, Qt::Key_Return);
    QVERIFY(!quoteEnter.inQuote());

    TestEditorItem headingSize;
    headingSize.setPlainText(QStringLiteral("title"));
    headingSize.setBaseFontPointSize(20);
    headingSize.setHeadingLevel(1);
    QTextCursor headingProbe(headingSize.document()->firstBlock());
    headingProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(headingProbe.charFormat().fontPointSize(), qRound(20 * 28.0 / 15.0));

    TestEditorItem indentedPrefix;
    indentedPrefix.setPlainText(QStringLiteral("  #"));
    indentedPrefix.setCursorPosition(3);
    sendKey(indentedPrefix, Qt::Key_Space);
    QCOMPARE(indentedPrefix.headingLevel(), 1);
    QCOMPARE(indentedPrefix.toPlainText(), QStringLiteral("  "));

    // markdownPrefixConsumesTextAndHidesPlaceholder: "- " / "1. " consume
    // the marker and an empty list item keeps the placeholder hidden.
    TestEditorItem bulletPlaceholder;
    bulletPlaceholder.setWidth(400);
    bulletPlaceholder.setHeight(300);
    QVERIFY(bulletPlaceholder.showsPlaceholder());
    sendChar(bulletPlaceholder, QLatin1Char('-'));
    QVERIFY(!bulletPlaceholder.showsPlaceholder());
    sendChar(bulletPlaceholder, QLatin1Char(' '));
    QVERIFY(bulletPlaceholder.inList());
    QCOMPARE(bulletPlaceholder.toPlainText(), QString());
    QVERIFY(!bulletPlaceholder.showsPlaceholder());

    TestEditorItem numberedPlaceholder;
    numberedPlaceholder.setWidth(400);
    numberedPlaceholder.setHeight(300);
    typeText(numberedPlaceholder, QStringLiteral("1."));
    sendChar(numberedPlaceholder, QLatin1Char(' '));
    QVERIFY(numberedPlaceholder.inList());
    QCOMPARE(numberedPlaceholder.toPlainText(), QString());
    QVERIFY(!numberedPlaceholder.showsPlaceholder());

    // slashCommandIgnoredInsideWord: the command stays literal after "a".
    TestEditorItem wordSlash;
    wordSlash.setPlainText(QStringLiteral("a"));
    wordSlash.setCursorPosition(1);
    sendChar(wordSlash, QLatin1Char('/'));
    sendChar(wordSlash, QLatin1Char('1'));
    sendKey(wordSlash, Qt::Key_Return);
    QCOMPARE(wordSlash.headingLevel(), 0);
    QCOMPARE(wordSlash.document()->firstBlock().text(), QStringLiteral("a/1"));
}

// Legacy: pasteMarkdownConvertsBlocks, pasteRichClipboardPrefersMarkdownText,
// noteMarkdownExportsBlocksAndInlineFormatting,
// noteMarkdownExportsImageSoftBreakAndFoldedTodos,
// replaceSelectionWithMarkdownIsSingleUndo, pasteMarkdownConvertsQuoteTodoAndCode,
// pasteMarkdownConvertsInlineMarks, pastePlainTextStaysLiteral,
// pasteMarkdownKeepsUnsafeLinkLiteral, pasteMarkdownSupportsDeepHeadings,
// pasteMarkdownSkipsBlankLines, pasteMarkdownKeepsBlankLinesInsideCodeFence,
// pasteMarkdownDoesNotAccumulateIndent.
void TestQmlEditorParity::markdownPasteAndExportParity()
{
    TestEditorItem blocks;
    blocks.setWidth(400);
    blocks.setHeight(300);
    pasteText(blocks, QStringLiteral("# 标题\n- 甲\n- 乙"));
    QCOMPARE(blocks.document()->blockCount(), 3);
    QCOMPARE(blocks.document()->firstBlock().blockFormat().headingLevel(), 1);
    QCOMPARE(blocks.document()->firstBlock().text(), QStringLiteral("标题"));
    const QTextBlock second = blocks.document()->findBlockByNumber(1);
    const QTextBlock third = blocks.document()->findBlockByNumber(2);
    QCOMPARE(second.text(), QStringLiteral("甲"));
    QCOMPARE(third.text(), QStringLiteral("乙"));
    QVERIFY(second.textList());
    QCOMPARE(second.textList(), third.textList());

    TestEditorItem rich;
    rich.setWidth(500);
    rich.setHeight(400);
    pasteRich(rich,
              QStringLiteral("<h2 style=\"color:#ff0000\">HTML 标题</h2>"
                             "<p><span style=\"color:#ff0000\">HTML 文本</span></p>"),
              QStringLiteral("# Markdown 标题\n\n- 甲\n- 乙\n\n**粗体**\n\n"
                             "| A | B |\n| --- | --- |\n| 1 | 2 |\n\n"
                             "```cpp\nint x = 1;\n```"));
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
    QCOMPARE(richTable->cellAt(1, 1).firstCursorPosition().block().text(), QStringLiteral("2"));
    rich.undo();
    QVERIFY(rich.toPlainText().isEmpty());

    TestEditorItem exportBlocks;
    exportBlocks.setWidth(500);
    exportBlocks.setHeight(400);
    pasteText(exportBlocks, QStringLiteral(
        "# 标题\n\n"
        "**粗体** 与 [链接](https://example.com)\n\n"
        "- 甲\n- 乙\n\n"
        "> 引用\n\n"
        "- [ ] 待办\n- [x] 完成\n\n"
        "| 名称 | 值 |\n| --- | --- |\n| A | 1 |\n\n"
        "```cpp\nint x = 1;\n```\n\n"
        "---"));
    QCOMPARE(exportBlocks.noteMarkdown(), QStringLiteral(
        "# 标题\n\n"
        "**粗体** 与 [链接](https://example.com)\n\n"
        "- 甲\n- 乙\n\n"
        "> 引用\n\n"
        "- [ ] 待办\n- [x] 完成\n\n"
        "| 名称 | 值 |\n| --- | --- |\n| A | 1 |\n\n"
        "```\nint x = 1;\n```\n\n"
        "---"));

    TestEditorItem ordered;
    ordered.setWidth(400);
    ordered.setHeight(300);
    pasteText(ordered, QStringLiteral("1. 一\n2. 二"));
    QCOMPARE(ordered.noteMarkdown(), QStringLiteral("1. 一\n2. 二"));

    TestEditorItem nested;
    nested.setWidth(400);
    nested.setHeight(300);
    pasteText(nested, QStringLiteral("- 父\n- 子"));
    moveCursorToBlock(nested, 1);
    sendKey(nested, Qt::Key_Tab);
    QCOMPARE(nested.noteMarkdown(), QStringLiteral("- 父\n    - 子"));

    TestEditorItem inlineEditor;
    inlineEditor.setWidth(500);
    inlineEditor.setHeight(300);
    inlineEditor.setPlainText(QStringLiteral("粗体 斜体 删除 下划线 链接"));
    for (int start : {0, 3, 6, 9, 13}) {
        const int length = start == 9 ? 3 : 2;
        QTextCursor cursor(inlineEditor.document());
        cursor.setPosition(start);
        cursor.setPosition(start + length, QTextCursor::KeepAnchor);
        switch (start) {
        case 0: {
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            cursor.mergeCharFormat(bold);
            break;
        }
        case 3: {
            QTextCharFormat italic;
            italic.setFontItalic(true);
            cursor.mergeCharFormat(italic);
            break;
        }
        case 6: {
            QTextCharFormat strike;
            strike.setFontStrikeOut(true);
            cursor.mergeCharFormat(strike);
            break;
        }
        case 9: {
            QTextCharFormat underline;
            underline.setFontUnderline(true);
            cursor.mergeCharFormat(underline);
            break;
        }
        case 13: {
            QTextCharFormat link;
            link.setAnchor(true);
            link.setAnchorHref(QStringLiteral("https://example.com"));
            link.setForeground(Theme::notePalette(NoteColor::Yellow).link);
            link.setFontUnderline(true);
            cursor.mergeCharFormat(link);
            break;
        }
        default: break;
        }
    }
    QCOMPARE(inlineEditor.noteMarkdown(),
             QStringLiteral("**粗体** *斜体* ~~删除~~ <u>下划线</u> "
                            "[链接](https://example.com)"));

    TestEditorItem codeEditor;
    codeEditor.setWidth(400);
    codeEditor.setHeight(300);
    codeEditor.setPlainText(QStringLiteral("前 代码 后"));
    selectRange(codeEditor, 2, 2);
    codeEditor.toggleInlineCode();
    QCOMPARE(codeEditor.noteMarkdown(), QStringLiteral("前 `代码` 后"));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath = directory.path() + QStringLiteral("/image.png");
    QImage image(20, 20, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(imagePath));
    TestEditorItem imageEditor;
    imageEditor.setWidth(400);
    imageEditor.setHeight(300);
    QVERIFY(imageEditor.insertImagePath(imagePath));
    QCOMPARE(imageEditor.noteMarkdown(), QStringLiteral("![](%1)").arg(imagePath));

    TestEditorItem soft;
    soft.setWidth(400);
    soft.setHeight(300);
    soft.setPlainText(QStringLiteral("第一行"));
    soft.setCursorPosition(soft.toPlainText().size());
    sendKey(soft, Qt::Key_Return, Qt::ShiftModifier);
    typeText(soft, QStringLiteral("第二行"));
    QCOMPARE(soft.noteMarkdown(), QStringLiteral("第一行  \n第二行"));

    TestEditorItem softHeading;
    softHeading.setWidth(400);
    softHeading.setHeight(300);
    softHeading.setPlainText(QStringLiteral("第一行"));
    softHeading.setCursorPosition(softHeading.toPlainText().size());
    sendKey(softHeading, Qt::Key_Return, Qt::ShiftModifier);
    typeText(softHeading, QStringLiteral("# 标题"));
    QCOMPARE(softHeading.noteMarkdown(), QStringLiteral("第一行  \n\\# 标题"));

    TestEditorItem softOrdered;
    softOrdered.setWidth(400);
    softOrdered.setHeight(300);
    softOrdered.setPlainText(QStringLiteral("第一行"));
    softOrdered.setCursorPosition(softOrdered.toPlainText().size());
    sendKey(softOrdered, Qt::Key_Return, Qt::ShiftModifier);
    typeText(softOrdered, QStringLiteral("1. 说明"));
    QCOMPARE(softOrdered.noteMarkdown(), QStringLiteral("第一行  \n1\\. 说明"));

    TestEditorItem todoEditor;
    todoEditor.setWidth(400);
    todoEditor.setHeight(300);
    todoEditor.setPlainText(QStringLiteral("☐ 父\n☐ 子\n普通"));
    setTodoLevel(todoEditor, 1, 1);
    moveCursorToBlock(todoEditor, 0);
    sendKey(todoEditor, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(!todoEditor.document()->findBlockByNumber(1).isVisible());
    QCOMPARE(todoEditor.noteMarkdown(),
             QStringLiteral("- [ ] 父\n    - [ ] 子\n\n普通"));

    TestEditorItem replace;
    replace.setWidth(460);
    replace.setHeight(320);
    replace.setPlainText(QStringLiteral("旧内容"));
    replace.selectAll();
    replace.replaceSelectionWithMarkdown(QStringLiteral("- **第一项**\n- 第二项"));
    QVERIFY(replace.toPlainText().contains(QStringLiteral("第一项")));
    QVERIFY(replace.toPlainText().contains(QStringLiteral("第二项")));
    QVERIFY(!replace.toPlainText().contains(QStringLiteral("旧内容")));
    QVERIFY(replace.document()->availableUndoSteps() >= 1);
    replace.undo();
    QCOMPARE(replace.toPlainText(), QStringLiteral("旧内容"));

    TestEditorItem quoteTodoCode;
    quoteTodoCode.setWidth(400);
    quoteTodoCode.setHeight(300);
    pasteText(quoteTodoCode, QStringLiteral("> 引用\n[ ] 任务\n```\nlet x = 1;\n```"));
    const QTextDocument *qdoc = quoteTodoCode.document();
    QCOMPARE(qdoc->blockCount(), 3);
    QCOMPARE(qdoc->findBlockByNumber(0).blockFormat().leftMargin(), 10.0);
    QCOMPARE(qdoc->findBlockByNumber(1).text(), QStringLiteral("☐ 任务"));
    const QTextBlock codeBlock = qdoc->findBlockByNumber(2);
    QCOMPARE(codeBlock.text(), QStringLiteral("let x = 1;"));
    QVERIFY(codeBlock.blockFormat().background().color().alpha() > 0);

    TestEditorItem marks;
    marks.setWidth(400);
    marks.setHeight(300);
    pasteText(marks, QStringLiteral("**粗** 与 `代码` 与 [链接](https://example.com)"));
    QCOMPARE(marks.toPlainText(), QStringLiteral("粗 与 代码 与 链接"));
    const QTextBlock markBlock = marks.document()->firstBlock();
    QTextCursor boldProbe(markBlock);
    boldProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(boldProbe.charFormat().fontWeight() >= QFont::Bold);
    QTextCursor codeProbe(markBlock);
    codeProbe.setPosition(markBlock.position() + 4);
    codeProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    const QStringList markFamilies = codeProbe.charFormat().fontFamilies().toStringList();
    QVERIFY(!markFamilies.isEmpty());
    QVERIFY(markFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    QTextCursor linkProbe(markBlock);
    linkProbe.setPosition(markBlock.position() + 9);
    linkProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(linkProbe.charFormat().isAnchor());
    QCOMPARE(linkProbe.charFormat().anchorHref(), QStringLiteral("https://example.com"));

    TestEditorItem literal;
    literal.setWidth(400);
    literal.setHeight(300);
    const QString literalText = QStringLiteral("普通文本 2*3*4 与 a*b");
    pasteText(literal, literalText);
    QCOMPARE(literal.toPlainText(), literalText);
    QCOMPARE(literal.document()->firstBlock().blockFormat().headingLevel(), 0);

    TestEditorItem unsafe;
    unsafe.setWidth(400);
    unsafe.setHeight(300);
    pasteText(unsafe, QStringLiteral("[点我](file:///etc/passwd)"));
    QCOMPARE(unsafe.toPlainText(), QStringLiteral("[点我](file:///etc/passwd)"));
    QTextCursor unsafeProbe(unsafe.document()->firstBlock());
    unsafeProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(!unsafeProbe.charFormat().isAnchor());

    TestEditorItem deep;
    deep.setWidth(400);
    deep.setHeight(300);
    pasteText(deep, QStringLiteral("#### V20 主线（张丁元）"));
    QCOMPARE(deep.document()->firstBlock().blockFormat().headingLevel(), 3);
    QCOMPARE(deep.document()->firstBlock().text(), QStringLiteral("V20 主线（张丁元）"));

    TestEditorItem skipBlank;
    skipBlank.setWidth(400);
    skipBlank.setHeight(300);
    pasteText(skipBlank, QStringLiteral("# 标题\n\n- 甲\n\n正文"));
    QCOMPARE(skipBlank.document()->blockCount(), 3);
    QCOMPARE(skipBlank.document()->findBlockByNumber(0).blockFormat().headingLevel(), 1);
    QVERIFY(skipBlank.document()->findBlockByNumber(1).textList());
    QCOMPARE(skipBlank.document()->findBlockByNumber(2).text(), QStringLiteral("正文"));

    TestEditorItem fenceBlank;
    fenceBlank.setWidth(400);
    fenceBlank.setHeight(300);
    pasteText(fenceBlank, QStringLiteral("```\na\n\nb\n```"));
    QCOMPARE(fenceBlank.document()->blockCount(), 3);
    QCOMPARE(fenceBlank.document()->findBlockByNumber(1).text(), QString());

    TestEditorItem noIndent;
    noIndent.setWidth(600);
    noIndent.setHeight(400);
    pasteText(noIndent, QStringLiteral("# 标题\n\n- 无\n\n## 二级\n\n- 甲\n- 乙\n\n正文"));
    const QTextDocument *indentDoc = noIndent.document();
    QCOMPARE(indentDoc->blockCount(), 6);
    for (int i = 0; i < indentDoc->blockCount(); ++i) {
        const QTextBlock block = indentDoc->findBlockByNumber(i);
        QCOMPARE(block.blockFormat().indent(), 0);
        QCOMPARE(block.blockFormat().leftMargin(), 0.0);
    }
    QCOMPARE(indentDoc->findBlockByNumber(3).textList(),
             indentDoc->findBlockByNumber(4).textList());
    QVERIFY(indentDoc->findBlockByNumber(3).textList());
}

// Legacy: noteMarkdownEscapesEdgeCases, pasteMarkdownTable,
// pasteMarkdownTableKeepsSurroundingText,
// pasteMarkdownTableAtParagraphMiddleKeepsText.
void TestQmlEditorParity::markdownEscapesAndTableParity()
{
    TestEditorItem empty;
    QVERIFY(empty.noteMarkdown().isEmpty());

    TestEditorItem blockStart;
    blockStart.setPlainText(QStringLiteral("2. 说明\n2) 说明\n---"));
    QCOMPARE(blockStart.noteMarkdown(),
             QStringLiteral("2\\. 说明\n\n2\\) 说明\n\n\\---"));

    TestEditorItem boldWithSpace;
    boldWithSpace.setPlainText(QStringLiteral("粗体 "));
    boldWithSpace.selectAll();
    boldWithSpace.toggleBold();
    QCOMPARE(boldWithSpace.noteMarkdown(), QStringLiteral("**粗体** "));

    TestEditorItem quoteMarker;
    quoteMarker.setPlainText(QStringLiteral("2. 说明"));
    quoteMarker.setCursorPosition(0);
    quoteMarker.toggleQuote();
    QCOMPARE(quoteMarker.noteMarkdown(), QStringLiteral("> 2\\. 说明"));

    TestEditorItem headingBreak;
    sendChar(headingBreak, QLatin1Char('#'));
    sendChar(headingBreak, QLatin1Char(' '));
    typeText(headingBreak, QStringLiteral("第一行"));
    sendKey(headingBreak, Qt::Key_Return, Qt::ShiftModifier);
    typeText(headingBreak, QStringLiteral("第二行"));
    QCOMPARE(headingBreak.noteMarkdown(), QStringLiteral("# 第一行<br>第二行"));

    TestEditorItem tableEditor;
    tableEditor.setWidth(400);
    tableEditor.setHeight(300);
    tableEditor.insertTable(2, 2);
    QTextTable *table = findTable(tableEditor);
    QVERIFY(table);
    QTextCursor c00 = table->cellAt(0, 0).firstCursorPosition();
    c00.insertText(QStringLiteral("A|B"));
    c00.insertBlock();
    c00.insertText(QStringLiteral("第二行"));
    table->cellAt(0, 1).firstCursorPosition().insertText(QStringLiteral("H2"));
    table->cellAt(1, 0).firstCursorPosition().insertText(QStringLiteral("1"));
    table->cellAt(1, 1).firstCursorPosition().insertText(QStringLiteral("2"));
    QTextCursor headerRight = table->cellAt(0, 1).firstCursorPosition();
    QTextBlockFormat headerFormat = headerRight.blockFormat();
    headerFormat.setAlignment(Qt::AlignHCenter);
    headerRight.setBlockFormat(headerFormat);
    const QString tableMarkdown = tableEditor.noteMarkdown();
    QVERIFY2(tableMarkdown.contains(QStringLiteral("| A\\|B<br>第二行 | H2 |")),
             qPrintable(tableMarkdown));
    QVERIFY2(tableMarkdown.contains(QStringLiteral("| --- | :---: |")),
             qPrintable(tableMarkdown));
    QVERIFY2(tableMarkdown.contains(QStringLiteral("| 1 | 2 |")), qPrintable(tableMarkdown));

    TestEditorItem tail;
    tail.setPlainText(QStringLiteral("-"));
    QCOMPARE(tail.noteMarkdown(), QStringLiteral("\\-"));
    tail.setPlainText(QStringLiteral("+"));
    QCOMPARE(tail.noteMarkdown(), QStringLiteral("\\+"));
    tail.setPlainText(QStringLiteral("1."));
    QCOMPARE(tail.noteMarkdown(), QStringLiteral("1\\."));
    tail.setPlainText(QStringLiteral("~~x~~"));
    QCOMPARE(tail.noteMarkdown(), QStringLiteral("\\~\\~x\\~\\~"));

    TestEditorItem listMarker;
    listMarker.setWidth(400);
    listMarker.setHeight(300);
    pasteText(listMarker, QStringLiteral("- 2. 说明"));
    QCOMPARE(listMarker.noteMarkdown(), QStringLiteral("- 2\\. 说明"));

    TestEditorItem todoMarker;
    todoMarker.setWidth(400);
    todoMarker.setHeight(300);
    pasteText(todoMarker, QStringLiteral("- [ ] + 说明"));
    QCOMPARE(todoMarker.noteMarkdown(), QStringLiteral("- [ ] \\+ 说明"));

    TestEditorItem listBreak;
    listBreak.setWidth(400);
    listBreak.setHeight(300);
    pasteText(listBreak, QStringLiteral("- 项目"));
    listBreak.setCursorPosition(listBreak.toPlainText().size());
    sendKey(listBreak, Qt::Key_Return, Qt::ShiftModifier);
    typeText(listBreak, QStringLiteral("2. 续行"));
    QCOMPARE(listBreak.noteMarkdown(), QStringLiteral("- 项目  \n  2\\. 续行"));

    TestEditorItem mdTable;
    mdTable.setWidth(400);
    mdTable.setHeight(300);
    pasteText(mdTable, QStringLiteral("| 名称 | 数量 |\n| --- | ---: |\n| 苹果 | 3 |\n| 梨 | 5 |"));
    QTextTable *mdTablePtr = findTable(mdTable);
    QVERIFY(mdTablePtr);
    QCOMPARE(mdTablePtr->rows(), 3);
    QCOMPARE(mdTablePtr->columns(), 2);
    QCOMPARE(mdTablePtr->cellAt(0, 0).firstCursorPosition().block().text(), QStringLiteral("名称"));
    QCOMPARE(mdTablePtr->cellAt(2, 1).firstCursorPosition().block().text(), QStringLiteral("5"));
    QCOMPARE(mdTablePtr->cellAt(1, 1).firstCursorPosition().block().blockFormat().alignment(),
             Qt::AlignRight);
    QTextCursor header = mdTablePtr->cellAt(0, 0).firstCursorPosition();
    header.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(header.charFormat().fontWeight(), int(QFont::Normal));
    TestEditorItem mdTableRestored;
    mdTableRestored.loadHtml(mdTable.noteHtml());
    QTextTable *restoredTable = findTable(mdTableRestored);
    QVERIFY(restoredTable);
    QCOMPARE(restoredTable->format().toTableFormat().headerRowCount(), 1);
    QCOMPARE(restoredTable->cellAt(1, 1).firstCursorPosition().block().blockFormat().alignment()
                 & (Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter | Qt::AlignJustify),
             Qt::AlignRight);

    TestEditorItem surrounding;
    surrounding.setWidth(500);
    surrounding.setHeight(400);
    pasteText(surrounding, QStringLiteral("前面\n| A | B |\n| --- | --- |\n| 1 | 2 |\n后面"));
    QTextTable *surroundTable = findTable(surrounding);
    QVERIFY(surroundTable);
    QCOMPARE(surroundTable->rows(), 2);
    QCOMPARE(surroundTable->columns(), 2);
    const QString text = surrounding.toPlainText();
    QVERIFY(text.contains(QStringLiteral("前面")));
    QVERIFY(text.contains(QStringLiteral("后面")));
    QCOMPARE(surrounding.document()->lastBlock().text(), QStringLiteral("后面"));
    QCOMPARE(surrounding.document()->lastBlock().blockFormat().topMargin(), 7.83);

    TestEditorItem middle;
    middle.setWidth(500);
    middle.setHeight(400);
    middle.setPlainText(QStringLiteral("abcdef"));
    middle.setCursorPosition(3);
    pasteText(middle, QStringLiteral("| A | B |\n| --- | --- |\n| 1 | 2 |"));
    QTextTable *middleTable = findTable(middle);
    QVERIFY(middleTable);
    QCOMPARE(middle.toPlainText().contains(QStringLiteral("abcdef")), true);
    QCOMPARE(middleTable->cellAt(0, 0).firstCursorPosition().block().text(), QStringLiteral("A"));
}

// Legacy: autoSpaceBetweenChineseAndLatin, autoSpaceSkipsCodeBlocks,
// inlineCodeExitBoundaryResetsTypingFormat, inlineCodeForcedSpacesEditing,
// autoSpaceRespectsReadOnly, autoSpaceAfterUrlKeepsAnchor.
void TestQmlEditorParity::inlineCodeEditingParity()
{
    TestEditorItem autoSpace;
    autoSpace.setWidth(500);
    autoSpace.setHeight(300);
    typeText(autoSpace, QStringLiteral("中文"));
    typeText(autoSpace, QStringLiteral("abc"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 abc"));
    typeText(autoSpace, QStringLiteral(" def"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 abc def"));
    typeText(autoSpace, QStringLiteral("中文"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 abc def 中文"));

    autoSpace.setPlainText(QStringLiteral("中文abc"));
    autoSpace.setCursorPosition(2);
    typeText(autoSpace, QStringLiteral("x"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 xabc"));

    autoSpace.setPlainText(QStringLiteral("中文"));
    autoSpace.setCursorPosition(2);
    typeText(autoSpace, QStringLiteral("a"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 a"));
    autoSpace.undo();
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文"));
    autoSpace.redo();
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 a"));

    autoSpace.setPlainText(QStringLiteral("abc"));
    autoSpace.setCursorPosition(3);
    commitIme(autoSpace, QStringLiteral("中文"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc 中文"));
    autoSpace.undo();
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc"));
    autoSpace.redo();
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc 中文"));

    autoSpace.setPlainText(QStringLiteral("中文"));
    autoSpace.setCursorPosition(2);
    commitIme(autoSpace, QStringLiteral("abc"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文 abc"));

    autoSpace.setPlainText(QStringLiteral("abc"));
    autoSpace.setCursorPosition(3);
    sendIme(autoSpace, QStringLiteral("zhong"), QString());
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc"));
    sendIme(autoSpace, QStringLiteral("zhongwen"), QString());
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc"));
    commitIme(autoSpace, QStringLiteral("中文"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc 中文"));
    autoSpace.undo();
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc"));
    autoSpace.redo();
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc 中文"));

    autoSpace.setPlainText(QStringLiteral("abc"));
    autoSpace.setCursorPosition(3);
    commitIme(autoSpace, QStringLiteral("𠮷"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc 𠮷"));
    typeText(autoSpace, QStringLiteral("x"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("abc 𠮷 x"));

    autoSpace.setPlainText(QStringLiteral("中文abc"));
    selectRange(autoSpace, 2, 3);
    typeText(autoSpace, QStringLiteral("x"));
    QCOMPARE(autoSpace.toPlainText(), QStringLiteral("中文x"));

    TestEditorItem codeBlock;
    codeBlock.setWidth(500);
    codeBlock.setHeight(300);
    codeBlock.setPlainText(QStringLiteral("中文"));
    codeBlock.setCursorPosition(2);
    codeBlock.toggleCodeBlock();
    typeText(codeBlock, QStringLiteral("abc"));
    QCOMPARE(codeBlock.toPlainText(), QStringLiteral("中文abc"));

    TestEditorItem imeCode;
    imeCode.setWidth(500);
    imeCode.setHeight(300);
    imeCode.setPlainText(QStringLiteral("abc"));
    imeCode.setCursorPosition(3);
    imeCode.toggleCodeBlock();
    commitIme(imeCode, QStringLiteral("中文"));
    QCOMPARE(imeCode.toPlainText(), QStringLiteral("abc中文"));

    TestEditorItem inlineEditor;
    inlineEditor.setWidth(500);
    inlineEditor.setHeight(300);
    inlineEditor.setPlainText(QStringLiteral("中文"));
    inlineEditor.selectAll();
    inlineEditor.toggleInlineCode();
    QCOMPARE(inlineEditor.toPlainText(), QStringLiteral(" 中文 "));
    inlineEditor.setCursorPosition(3);
    typeText(inlineEditor, QStringLiteral("abc"));
    QCOMPARE(inlineEditor.toPlainText(), QStringLiteral(" 中文 abc "));
    QVERIFY(inlineEditor.currentCharFormat().fontFixedPitch());
    QVERIFY(!charIsInlineCode(inlineEditor, 0));
    for (int i = 1; i < inlineEditor.toPlainText().size() - 1; ++i)
        QVERIFY(charIsInlineCode(inlineEditor, i));
    QVERIFY(!charIsInlineCode(inlineEditor, inlineEditor.toPlainText().size() - 1));

    TestEditorItem inlineIme;
    inlineIme.setWidth(500);
    inlineIme.setHeight(300);
    inlineIme.setPlainText(QStringLiteral("abc"));
    inlineIme.selectAll();
    inlineIme.toggleInlineCode();
    QCOMPARE(inlineIme.toPlainText(), QStringLiteral(" abc "));
    inlineIme.setCursorPosition(4);
    commitIme(inlineIme, QStringLiteral("中文"));
    QCOMPARE(inlineIme.toPlainText(), QStringLiteral(" abc 中文 "));
    QVERIFY(inlineIme.currentCharFormat().fontFixedPitch());
    QVERIFY(!charIsInlineCode(inlineIme, 0));
    for (int i = 1; i < inlineIme.toPlainText().size() - 1; ++i)
        QVERIFY(charIsInlineCode(inlineIme, i));
    QVERIFY(!charIsInlineCode(inlineIme, inlineIme.toPlainText().size() - 1));

    auto selectAllCode = [](TestEditorItem &item) {
        item.setPlainText(QStringLiteral("code"));
        selectRange(item, 0, 4);
        item.toggleInlineCode();
    };
    TestEditorItem exitBoundary;
    exitBoundary.setWidth(500);
    exitBoundary.setHeight(300);
    selectAllCode(exitBoundary);
    QCOMPARE(exitBoundary.toPlainText(), QStringLiteral(" code "));
    QCOMPARE(exitBoundary.selectedText(), QStringLiteral("code"));
    QVERIFY(exitBoundary.currentCharFormat().fontFixedPitch());
    QVERIFY(!charIsInlineCode(exitBoundary, 0));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(charIsInlineCode(exitBoundary, i));
    QVERIFY(!charIsInlineCode(exitBoundary, 5));

    exitBoundary.setCursorPosition(1);
    sendKey(exitBoundary, Qt::Key_Backspace);
    QCOMPARE(exitBoundary.toPlainText(), QStringLiteral(" code "));
    exitBoundary.setCursorPosition(0);
    sendKey(exitBoundary, Qt::Key_Delete);
    QCOMPARE(exitBoundary.toPlainText(), QStringLiteral(" code "));
    exitBoundary.setCursorPosition(5);
    sendKey(exitBoundary, Qt::Key_Delete);
    QCOMPARE(exitBoundary.toPlainText(), QStringLiteral(" code "));
    exitBoundary.setCursorPosition(6);
    sendKey(exitBoundary, Qt::Key_Backspace);
    QCOMPARE(exitBoundary.toPlainText(), QStringLiteral(" code "));
    selectRange(exitBoundary, 0, 1);
    sendKey(exitBoundary, Qt::Key_Delete);
    QCOMPARE(exitBoundary.toPlainText(), QStringLiteral(" code "));

    exitBoundary.setCursorPosition(5);
    sendKey(exitBoundary, Qt::Key_Right);
    QCOMPARE(exitBoundary.cursorPosition(), 6);
    QVERIFY(!exitBoundary.currentCharFormat().fontFixedPitch());
    typeText(exitBoundary, QStringLiteral("x"));
    QCOMPARE(exitBoundary.toPlainText(), QStringLiteral(" code x"));
    QVERIFY(!charIsInlineCode(exitBoundary, 6));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(charIsInlineCode(exitBoundary, i));

    TestEditorItem clickEditor;
    clickEditor.setWidth(500);
    clickEditor.setHeight(300);
    selectAllCode(clickEditor);
    QTextCursor clickEnd(clickEditor.document());
    clickEnd.setPosition(6);
    const QRectF caret = clickEditor.cursorRect(clickEnd);
    sendMouse(clickEditor, QEvent::MouseButtonPress,
              QPointF(caret.left() + 20, caret.center().y()), Qt::LeftButton, Qt::LeftButton);
    sendMouse(clickEditor, QEvent::MouseButtonRelease,
              QPointF(caret.left() + 20, caret.center().y()), Qt::LeftButton, Qt::NoButton);
    QCOMPARE(clickEditor.toPlainText(), QStringLiteral(" code "));
    QVERIFY(!clickEditor.currentCharFormat().fontFixedPitch());
    typeText(clickEditor, QStringLiteral("y"));
    QCOMPARE(clickEditor.toPlainText(), QStringLiteral(" code y"));
    QVERIFY(!charIsInlineCode(clickEditor, 6));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(charIsInlineCode(clickEditor, i));

    TestEditorItem toggle;
    toggle.setWidth(500);
    toggle.setHeight(300);
    selectAllCode(toggle);
    QCOMPARE(toggle.toPlainText(), QStringLiteral(" code "));
    toggle.toggleInlineCode();
    QCOMPARE(toggle.toPlainText(), QStringLiteral("code"));
    for (int i = 0; i < 4; ++i)
        QVERIFY(!charIsInlineCode(toggle, i));

    TestEditorItem undoItem;
    undoItem.setWidth(500);
    undoItem.setHeight(300);
    selectAllCode(undoItem);
    QCOMPARE(undoItem.toPlainText(), QStringLiteral(" code "));
    undoItem.undo();
    QCOMPARE(undoItem.toPlainText(), QStringLiteral("code"));
    undoItem.redo();
    QCOMPARE(undoItem.toPlainText(), QStringLiteral(" code "));

    TestEditorItem typing;
    typing.setWidth(500);
    typing.setHeight(300);
    typing.setPlainText(QString());
    typing.toggleInlineCode();
    typeText(typing, QStringLiteral("abc"));
    QCOMPARE(typing.toPlainText(), QStringLiteral(" abc "));
    QVERIFY(typing.currentCharFormat().fontFixedPitch());
    QVERIFY(!charIsInlineCode(typing, 0));
    for (int i = 1; i <= 3; ++i)
        QVERIFY(charIsInlineCode(typing, i));
    QVERIFY(!charIsInlineCode(typing, 4));

    TestEditorItem legacy;
    legacy.setWidth(500);
    QTextDocument source;
    QTextCharFormat codeFormat;
    codeFormat.setFontFamilies(Theme::codeFontFamilies());
    codeFormat.setFontFixedPitch(true);
    codeFormat.setBackground(QColor(0, 0, 0, 1));
    QTextCursor sourceCursor(&source);
    sourceCursor.insertText(QStringLiteral("code"), codeFormat);
    legacy.loadHtml(source.toHtml());
    QCOMPARE(legacy.toPlainText(), QStringLiteral(" code "));

    TestEditorItem markdownEditor;
    markdownEditor.setWidth(500);
    markdownEditor.setHeight(300);
    typeText(markdownEditor, QStringLiteral("`code`"));
    QCOMPARE(markdownEditor.toPlainText(), QStringLiteral(" code "));
    QVERIFY(!charIsInlineCode(markdownEditor, 0));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(charIsInlineCode(markdownEditor, i));
    QVERIFY(!charIsInlineCode(markdownEditor, 5));

    TestEditorItem innerEditor;
    innerEditor.setWidth(500);
    innerEditor.setHeight(300);
    innerEditor.setPlainText(QStringLiteral("a b"));
    innerEditor.selectAll();
    innerEditor.toggleInlineCode();
    QCOMPARE(innerEditor.toPlainText(), QStringLiteral(" a b "));
    innerEditor.setCursorPosition(3);
    sendKey(innerEditor, Qt::Key_Backspace);
    QCOMPARE(innerEditor.toPlainText(), QStringLiteral(" ab "));
    QVERIFY(charIsInlineCode(innerEditor, 1));
    QVERIFY(charIsInlineCode(innerEditor, 2));
    QVERIFY(!charIsInlineCode(innerEditor, 0));
    QVERIFY(!charIsInlineCode(innerEditor, 3));

    TestEditorItem deleteEditor;
    deleteEditor.setWidth(500);
    deleteEditor.setHeight(300);
    deleteEditor.setPlainText(QStringLiteral("a"));
    deleteEditor.selectAll();
    deleteEditor.toggleInlineCode();
    QCOMPARE(deleteEditor.toPlainText(), QStringLiteral(" a "));
    sendKey(deleteEditor, Qt::Key_Delete);
    QVERIFY(deleteEditor.toPlainText().isEmpty());

    TestEditorItem enterEditor;
    enterEditor.setWidth(500);
    enterEditor.setHeight(300);
    enterEditor.setPlainText(QString());
    enterEditor.toggleInlineCode();
    typeText(enterEditor, QStringLiteral("abc"));
    QCOMPARE(enterEditor.toPlainText(), QStringLiteral(" abc "));
    sendKey(enterEditor, Qt::Key_Return);
    typeText(enterEditor, QStringLiteral("x"));
    QCOMPARE(enterEditor.toPlainText(), QStringLiteral(" abc \nx"));

    // Enter inside an inline-code run splits the code while keeping forced
    // separators on both resulting blocks.
    TestEditorItem enterMiddle;
    enterMiddle.setWidth(500);
    enterMiddle.setHeight(300);
    enterMiddle.setPlainText(QStringLiteral("code"));
    enterMiddle.selectAll();
    enterMiddle.toggleInlineCode();
    QCOMPARE(enterMiddle.toPlainText(), QStringLiteral(" code "));
    enterMiddle.setCursorPosition(3);
    sendKey(enterMiddle, Qt::Key_Return);
    QCOMPARE(enterMiddle.toPlainText(), QStringLiteral(" co \n de "));
    QCOMPARE(enterMiddle.document()->blockCount(), 2);
    QVERIFY(charIsInlineCode(enterMiddle, 1));
    QVERIFY(charIsInlineCode(enterMiddle, 2));
    QVERIFY(!charIsInlineCode(enterMiddle, 0));
    QVERIFY(!charIsInlineCode(enterMiddle, 3));
    const QTextBlock secondEnterBlock = enterMiddle.document()->findBlockByNumber(1);
    QVERIFY(secondEnterBlock.isValid());
    const int secondEnterPos = secondEnterBlock.position();
    QVERIFY(!charIsInlineCode(enterMiddle, secondEnterPos));
    QVERIFY(charIsInlineCode(enterMiddle, secondEnterPos + 1));
    QVERIFY(charIsInlineCode(enterMiddle, secondEnterPos + 2));
    QVERIFY(!charIsInlineCode(enterMiddle, secondEnterPos + 3));

    TestEditorItem pasteEditor;
    pasteEditor.setWidth(500);
    pasteEditor.setHeight(300);
    pasteText(pasteEditor, QStringLiteral("`code`"));
    QCOMPARE(pasteEditor.toPlainText(), QStringLiteral(" code "));
    pasteEditor.undo();
    QVERIFY(pasteEditor.toPlainText().isEmpty());
    pasteEditor.redo();
    QCOMPARE(pasteEditor.toPlainText(), QStringLiteral(" code "));
    selectRange(pasteEditor, 0, 1);
    sendKey(pasteEditor, Qt::Key_X, Qt::ControlModifier);
    QCOMPARE(pasteEditor.toPlainText(), QStringLiteral(" code "));

    TestEditorItem rightEditor;
    rightEditor.setWidth(500);
    rightEditor.setHeight(300);
    rightEditor.setPlainText(QStringLiteral("code"));
    rightEditor.selectAll();
    rightEditor.toggleInlineCode();
    rightEditor.setCursorPosition(5);
    sendKey(rightEditor, Qt::Key_Right);
    QCOMPARE(rightEditor.cursorPosition(), 6);
    typeText(rightEditor, QStringLiteral("x y"));
    QCOMPARE(rightEditor.toPlainText(), QStringLiteral(" code x y"));

    TestEditorItem clickSpaceEditor;
    clickSpaceEditor.setWidth(500);
    clickSpaceEditor.setHeight(300);
    clickSpaceEditor.setPlainText(QStringLiteral("code"));
    clickSpaceEditor.selectAll();
    clickSpaceEditor.toggleInlineCode();
    QTextCursor blankEnd(clickSpaceEditor.document());
    blankEnd.setPosition(6);
    const QRectF blankCaret = clickSpaceEditor.cursorRect(blankEnd);
    sendMouse(clickSpaceEditor, QEvent::MouseButtonPress,
              QPointF(blankCaret.left() + 20, blankCaret.center().y()),
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(clickSpaceEditor, QEvent::MouseButtonRelease,
              QPointF(blankCaret.left() + 20, blankCaret.center().y()),
              Qt::LeftButton, Qt::NoButton);
    typeText(clickSpaceEditor, QStringLiteral("x y"));
    QCOMPARE(clickSpaceEditor.toPlainText(), QStringLiteral(" code x y"));

    TestEditorItem enterSpaceEditor;
    enterSpaceEditor.setWidth(500);
    enterSpaceEditor.setHeight(300);
    enterSpaceEditor.setPlainText(QString());
    enterSpaceEditor.toggleInlineCode();
    typeText(enterSpaceEditor, QStringLiteral("abc"));
    sendKey(enterSpaceEditor, Qt::Key_Return);
    typeText(enterSpaceEditor, QStringLiteral(" x"));
    QCOMPARE(enterSpaceEditor.toPlainText(), QStringLiteral(" abc \n x"));

    TestEditorItem selectionEditor;
    selectionEditor.setWidth(500);
    selectionEditor.setHeight(300);
    selectionEditor.setPlainText(QStringLiteral("code"));
    selectionEditor.selectAll();
    selectionEditor.toggleInlineCode();
    selectRange(selectionEditor, 1, 5);
    const QString selectionHtml = selectionEditor.noteHtml();
    sendKey(selectionEditor, Qt::Key_C, Qt::ControlModifier);
    QCOMPARE(selectionEditor.noteHtml(), selectionHtml);
    QCOMPARE(selectionEditor.toPlainText(), QStringLiteral(" code "));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(charIsInlineCode(selectionEditor, i));
    sendKey(selectionEditor, Qt::Key_B, Qt::ControlModifier);
    QCOMPARE(selectionEditor.toPlainText(), QStringLiteral(" code "));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(charIsInlineCode(selectionEditor, i));
    sendKey(selectionEditor, Qt::Key_Backspace);
    QVERIFY(selectionEditor.toPlainText().isEmpty());

    TestEditorItem ruleEditor;
    ruleEditor.setWidth(500);
    ruleEditor.setHeight(300);
    ruleEditor.setPlainText(QStringLiteral("code"));
    ruleEditor.selectAll();
    ruleEditor.toggleInlineCode();
    selectRange(ruleEditor, 0, 1);
    ruleEditor.insertHorizontalRule();
    QVERIFY(ruleEditor.toPlainText().contains(QStringLiteral(" code ")));

    TestEditorItem readOnly;
    readOnly.setWidth(500);
    readOnly.setHeight(300);
    readOnly.setPlainText(QStringLiteral("中文"));
    readOnly.setEditing(false);
    commitIme(readOnly, QStringLiteral("abc"));
    QCOMPARE(readOnly.toPlainText(), QStringLiteral("中文"));

    const QString url = QStringLiteral("https://example.com");
    TestEditorItem urlEditor;
    urlEditor.setWidth(500);
    urlEditor.setHeight(300);
    pasteText(urlEditor, url);
    urlEditor.setCursorPosition(url.size());
    commitIme(urlEditor, QStringLiteral("中文"));
    QCOMPARE(urlEditor.toPlainText(), url + QStringLiteral(" 中文"));
    for (int i = 0; i < url.size(); ++i)
        QVERIFY(charFormatAt(urlEditor, i).isAnchor());
    for (int i = url.size(); i < urlEditor.toPlainText().size(); ++i)
        QVERIFY(!charFormatAt(urlEditor, i).isAnchor());
    urlEditor.undo();
    QCOMPARE(urlEditor.toPlainText(), url);
}

// Legacy: inlineCodePillCentersOnCodeText,
// inlineCodePillDoesNotOverlapFollowingText. Adapted from viewport()->render()
// to NoteEditorItem::renderToImage() while asserting the same pixel geometry.
void TestQmlEditorParity::inlineCodePixelGeometryParity()
{
    {
        TestEditorItem editor;
        editor.setWidth(300);
        editor.setHeight(220);
        editor.setPlainText(QStringLiteral(
            "doc/Phase3_1_单路MediaPipeline抽取实现报告.md、"
            "doc/Phase3_2_多路管理实现报告.md"));
        editor.selectAll();
        editor.toggleInlineCode();
        editor.setCursorPosition(0);
        const QColor paper = Theme::notePalette(NoteColor::Yellow).paper;
        const QImage image = renderItem(editor, 300, 220);
        QCOMPARE(image.pixelColor(0, 0), paper);

        const QTextBlock block = editor.document()->firstBlock();
        QVERIFY(block.layout());
        QVERIFY(block.layout()->lineCount() >= 2);
        QTextFragment fragment;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && it.fragment().charFormat().fontFixedPitch()) {
                fragment = it.fragment();
                break;
            }
        }
        QVERIFY(fragment.isValid());
        const QFontMetricsF metrics(fragment.charFormat().font());
        const qreal pillHeight = QFontInfo(Theme::editorFont(11)).pixelSize() + 4.0;
        const int fragmentStart = fragment.position() - block.position();
        const int fragmentEnd = fragmentStart + fragment.length();

        for (int lineIndex = 0;
             lineIndex < std::min(2, block.layout()->lineCount()); ++lineIndex) {
            const QTextLine line = block.layout()->lineAt(lineIndex);
            const int lineStart = line.textStart();
            const int lineEnd = lineStart + line.textLength();
            const int segStart = std::max(fragmentStart, lineStart);
            const int segEnd = std::min(fragmentEnd, lineEnd);
            if (segStart >= segEnd)
                continue;
            QTextCursor startCursor(block);
            startCursor.setPosition(block.position() + lineStart);
            const QRectF lineRect = editor.cursorRect(startCursor);
            const qreal baseX = lineRect.x() - line.cursorToX(lineStart);
            const qreal x2 = baseX + line.cursorToX(segEnd);
            const int x = qRound(x2 + 2.0);
            QVERIFY(x >= 0 && x < image.width());

            int top = -1;
            int bottom = -1;
            const int yMin = std::max(0, qRound(lineRect.top()) - 2);
            const int yMax = std::min(image.height() - 1, qRound(lineRect.bottom()) + 4);
            for (int y = yMin; y <= yMax; ++y) {
                const QColor pixel = image.pixelColor(x, y);
                if (qAbs(pixel.red() - paper.red()) > 4
                    || qAbs(pixel.green() - paper.green()) > 4
                    || qAbs(pixel.blue() - paper.blue()) > 4) {
                    if (top < 0)
                        top = y;
                    bottom = y;
                }
            }
            QVERIFY2(top >= 0 && bottom > top,
                     qPrintable(QStringLiteral("pill not found on line %1").arg(lineIndex)));

            const qreal expectedCenter = lineRect.top() + line.ascent()
                + (metrics.descent() - metrics.ascent()) / 2.0;
            const qreal measuredCenter = (top + bottom) / 2.0;
            QVERIFY2(qAbs(measuredCenter - expectedCenter) <= 1.2,
                     qPrintable(QStringLiteral("line %1 pill center %2 expected %3")
                                    .arg(lineIndex).arg(measuredCenter).arg(expectedCenter)));
            QVERIFY2((bottom - top + 1) >= static_cast<int>(pillHeight) - 1,
                     qPrintable(QStringLiteral("line %1 pill height %2")
                                    .arg(lineIndex).arg(bottom - top + 1)));
        }
    }

    {
        TestEditorItem editor;
        editor.setWidth(400);
        editor.setHeight(200);
        editor.setPlainText(QStringLiteral("code。"));
        selectRange(editor, 0, 4);
        editor.toggleInlineCode();
        QCOMPARE(editor.toPlainText(), QStringLiteral(" code 。"));
        editor.setCursorPosition(0);
        const QImage image = renderItem(editor, 400, 200);
        const QColor paper = Theme::notePalette(NoteColor::Yellow).paper;

        const QTextBlock block = editor.document()->firstBlock();
        QVERIFY(block.layout());
        const QTextLine line = block.layout()->lineAt(0);
        QTextFragment fragment;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && it.fragment().charFormat().fontFixedPitch()) {
                fragment = it.fragment();
                break;
            }
        }
        QVERIFY(fragment.isValid());
        const QFontMetricsF codeMetrics(fragment.charFormat().font());
        const QRectF lineRect = editor.cursorRect(QTextCursor(block));
        QTextCursor codeEnd(block);
        codeEnd.setPosition(fragment.position() + fragment.length());
        QTextCursor periodStart(block);
        periodStart.setPosition(fragment.position() + fragment.length() + 1);
        const qreal pillRight = editor.cursorRect(codeEnd).x()
            + NoteEditorMetrics::InlineCodePillOverhang;
        const qreal periodX = editor.cursorRect(periodStart).x();
        QVERIFY2(pillRight <= periodX,
                 "pill padding must stay inside the forced separator space");
        const qreal pillHeight = QFontInfo(Theme::editorFont(11)).pixelSize() + 4.0;
        const qreal codeCenter = lineRect.top() + line.ascent()
            + (codeMetrics.descent() - codeMetrics.ascent()) / 2.0;
        const int sampleY = qRound(codeCenter - pillHeight / 2.0 + 3.0);
        const int firstGapX = qFloor(pillRight) + 1;
        for (int x = firstGapX; x <= qRound(periodX); ++x) {
            QVERIFY(x >= 0 && x < image.width());
            const QColor pixel = image.pixelColor(x, sampleY);
            QVERIFY2(qAbs(pixel.red() - paper.red()) <= 4
                         && qAbs(pixel.green() - paper.green()) <= 4
                         && qAbs(pixel.blue() - paper.blue()) <= 4,
                     qPrintable(QStringLiteral("pill overlaps following text at x=%1, pixel=(%2,%3,%4)")
                                    .arg(x).arg(pixel.red()).arg(pixel.green()).arg(pixel.blue())));
        }
    }
}

// Legacy: todoIndentMovesSubtree, todoIndentCannotSkipALevel,
// todoCheckboxKeepsTextLength.
void TestQmlEditorParity::todoHierarchyParity()
{
    TestEditorItem moveSubtree;
    moveSubtree.setPlainText(QStringLiteral("☐ a\n☐ b\n☐ c"));
    setTodoLevel(moveSubtree, 1, 1);
    setTodoLevel(moveSubtree, 2, 2);
    moveCursorToBlock(moveSubtree, 0);
    sendKey(moveSubtree, Qt::Key_Tab);
    QCOMPARE(moveSubtree.todoLevel(moveSubtree.document()->findBlockByNumber(0)), 1);
    QCOMPARE(moveSubtree.todoLevel(moveSubtree.document()->findBlockByNumber(1)), 2);
    QCOMPARE(moveSubtree.todoLevel(moveSubtree.document()->findBlockByNumber(2)), 3);

    TestEditorItem noSkip;
    noSkip.setPlainText(QStringLiteral("☐ a\n☐ b"));
    moveCursorToBlock(noSkip, 1);
    sendKey(noSkip, Qt::Key_Tab);
    QCOMPARE(noSkip.todoLevel(noSkip.document()->findBlockByNumber(1)), 1);
    sendKey(noSkip, Qt::Key_Tab);
    QCOMPARE(noSkip.todoLevel(noSkip.document()->findBlockByNumber(1)), 1);

    TestEditorItem checkbox;
    checkbox.setWidth(400);
    checkbox.setHeight(300);
    checkbox.loadHtml(QStringLiteral("<p>☐ task</p>"));
    checkbox.setEditing(false);
    const QString original = checkbox.document()->firstBlock().text();
    const int before = original.size();
    for (int i = 0; i < 3; ++i) {
        const QTextCursor cursor(checkbox.document()->firstBlock());
        const QRectF rect = checkbox.cursorRect(cursor);
        const QPointF position(rect.left() + 5.0, rect.center().y());
        sendMouse(checkbox, QEvent::MouseButtonPress, position, Qt::LeftButton, Qt::LeftButton);
        sendMouse(checkbox, QEvent::MouseButtonRelease, position, Qt::LeftButton, Qt::NoButton);
    }
    const QString text = checkbox.document()->firstBlock().text();
    QVERIFY2(text != original, qPrintable(text));
    QCOMPARE(text.size(), before);
    QVERIFY(text.startsWith(QStringLiteral("☑")) || text.startsWith(QStringLiteral("☐")));
}

// Legacy: listTabIndentsAndShiftTabOutdents, listIndentMovesNestedSubtree,
// listIndentStopsAtMaximumLevel, listTabRequiresPreviousItemAndHandlesTopLevel,
// listIndentSurvivesHtmlRoundTrip. (listIndentRespectsTableCellBoundaries is
// already covered by tst_qml_editor_item::listIndentRespectsTableBoundaries.)
void TestQmlEditorParity::listHierarchyParity()
{
    for (const QString &markdown : {QStringLiteral("- one\n- two\n- three"),
                                    QStringLiteral("1. one\n2. two\n3. three")}) {
        TestEditorItem editor;
        editor.setWidth(400);
        editor.setHeight(300);
        pasteText(editor, markdown);
        QVERIFY(editor.document()->findBlockByNumber(0).textList());
        QCOMPARE(listIndentAt(editor, 0), 1);
        QCOMPARE(listIndentAt(editor, 1), 1);
        QCOMPARE(editor.document()->findBlockByNumber(1).textList(),
                 editor.document()->findBlockByNumber(0).textList());
        moveCursorToBlock(editor, 1);
        sendKey(editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 0), 1);
        QCOMPARE(listIndentAt(editor, 1), 2);
        QCOMPARE(listIndentAt(editor, 2), 1);
        QVERIFY(editor.document()->findBlockByNumber(1).textList()
                != editor.document()->findBlockByNumber(0).textList());
        QCOMPARE(editor.document()->findBlockByNumber(2).textList(),
                 editor.document()->findBlockByNumber(0).textList());
        QCOMPARE(editor.toPlainText(), QStringLiteral("one\ntwo\nthree"));

        editor.undo();
        QCOMPARE(listIndentAt(editor, 1), 1);
        QCOMPARE(editor.document()->findBlockByNumber(1).textList(),
                 editor.document()->findBlockByNumber(0).textList());
        moveCursorToBlock(editor, 1);
        sendKey(editor, Qt::Key_Tab);
        QCOMPARE(listIndentAt(editor, 1), 2);
        sendKey(editor, Qt::Key_Backtab);
        QCOMPARE(listIndentAt(editor, 1), 1);
        QCOMPARE(editor.document()->findBlockByNumber(1).textList(),
                 editor.document()->findBlockByNumber(0).textList());
    }

    TestEditorItem subtree;
    subtree.setWidth(400);
    subtree.setHeight(300);
    pasteText(subtree, QStringLiteral("- a\n- b\n- c\n- d"));
    moveCursorToBlock(subtree, 2);
    sendKey(subtree, Qt::Key_Tab);
    QCOMPARE(listIndentAt(subtree, 2), 2);
    moveCursorToBlock(subtree, 1);
    sendKey(subtree, Qt::Key_Tab);
    QCOMPARE(listIndentAt(subtree, 0), 1);
    QCOMPARE(listIndentAt(subtree, 1), 2);
    QCOMPARE(listIndentAt(subtree, 2), 3);
    QCOMPARE(listIndentAt(subtree, 3), 1);
    subtree.undo();
    QCOMPARE(listIndentAt(subtree, 0), 1);
    QCOMPARE(listIndentAt(subtree, 1), 1);
    QCOMPARE(listIndentAt(subtree, 2), 2);
    QCOMPARE(listIndentAt(subtree, 3), 1);
    moveCursorToBlock(subtree, 1);
    sendKey(subtree, Qt::Key_Tab);
    QCOMPARE(listIndentAt(subtree, 1), 2);
    QCOMPARE(listIndentAt(subtree, 2), 3);
    sendKey(subtree, Qt::Key_Backtab);
    QCOMPARE(listIndentAt(subtree, 0), 1);
    QCOMPARE(listIndentAt(subtree, 1), 1);
    QCOMPARE(listIndentAt(subtree, 2), 2);
    QCOMPARE(listIndentAt(subtree, 3), 1);

    TestEditorItem maxLevel;
    maxLevel.setPlainText(QStringLiteral("a\nb\nc"));
    QTextListFormat format;
    format.setStyle(QTextListFormat::ListDisc);
    format.setIndent(8);
    QTextCursor first(maxLevel.document()->firstBlock());
    QTextList *outer = first.createList(format);
    QTextBlock second = maxLevel.document()->findBlockByNumber(1);
    outer->add(second);
    QTextCursor third(maxLevel.document()->findBlockByNumber(2));
    QTextListFormat deep = format;
    deep.setIndent(9);
    third.createList(deep);
    moveCursorToBlock(maxLevel, 1);
    sendKey(maxLevel, Qt::Key_Tab);
    QCOMPARE(listIndentAt(maxLevel, 1), 8);
    QCOMPARE(listIndentAt(maxLevel, 2), 9);

    TestEditorItem maxEditor;
    maxEditor.setPlainText(QStringLiteral("x\ny"));
    QTextCursor mx(maxEditor.document()->firstBlock());
    QTextListFormat maxFormat;
    maxFormat.setStyle(QTextListFormat::ListDisc);
    maxFormat.setIndent(9);
    QTextList *maxList = mx.createList(maxFormat);
    QTextBlock my = maxEditor.document()->findBlockByNumber(1);
    maxList->add(my);
    moveCursorToBlock(maxEditor, 1);
    sendKey(maxEditor, Qt::Key_Tab);
    QCOMPARE(listIndentAt(maxEditor, 1), 9);

    TestEditorItem topLevel;
    topLevel.setWidth(400);
    topLevel.setHeight(300);
    pasteText(topLevel, QStringLiteral("- a\n- b"));
    moveCursorToBlock(topLevel, 0);
    sendKey(topLevel, Qt::Key_Tab);
    QCOMPARE(listIndentAt(topLevel, 0), 1);
    QCOMPARE(topLevel.toPlainText(), QStringLiteral("a\nb"));
    moveCursorToBlock(topLevel, 1);
    sendKey(topLevel, Qt::Key_Tab);
    QCOMPARE(listIndentAt(topLevel, 1), 2);
    sendKey(topLevel, Qt::Key_Tab);
    QCOMPARE(listIndentAt(topLevel, 1), 2);
    moveCursorToBlock(topLevel, 0);
    sendKey(topLevel, Qt::Key_Backtab);
    QCOMPARE(listIndentAt(topLevel, 0), 1);

    TestEditorItem roundTrip;
    roundTrip.setWidth(400);
    roundTrip.setHeight(300);
    pasteText(roundTrip, QStringLiteral("- a\n- b"));
    moveCursorToBlock(roundTrip, 1);
    sendKey(roundTrip, Qt::Key_Tab);
    QCOMPARE(listIndentAt(roundTrip, 1), 2);
    TestEditorItem restored;
    restored.loadHtml(roundTrip.noteHtml());
    QCOMPARE(listIndentAt(restored, 0), 1);
    QCOMPARE(listIndentAt(restored, 1), 2);
}

// Legacy: todoEnterOnParentInsertsAfterSubtree,
// todoCollapseMovesCaretOutOfHiddenSubtree, todoCollapseArrowKeysCrossHiddenSubtree,
// modifiedEnterUndoStaysOneStep.
void TestQmlEditorParity::todoCollapseAndKeyboardParity()
{
    TestEditorItem parentEnter;
    parentEnter.setWidth(400);
    parentEnter.setHeight(300);
    parentEnter.setPlainText(QStringLiteral("☐ a\n☐ b"));
    setTodoLevel(parentEnter, 1, 1);
    moveCursorToBlock(parentEnter, 0);
    sendKey(parentEnter, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(!parentEnter.document()->findBlockByNumber(1).isVisible());
    sendKey(parentEnter, Qt::Key_Return);
    QCOMPARE(parentEnter.document()->blockCount(), 3);
    QCOMPARE(parentEnter.todoLevel(parentEnter.document()->findBlockByNumber(1)), 1);
    QCOMPARE(parentEnter.todoLevel(parentEnter.document()->findBlockByNumber(2)), 0);
    QVERIFY(parentEnter.isTodoCollapsed(parentEnter.document()->findBlockByNumber(0)));
    QVERIFY(!parentEnter.document()->findBlockByNumber(1).isVisible());
    QVERIFY(parentEnter.document()->findBlockByNumber(2).isVisible());
    QCOMPARE(parentEnter.textCursor().block().blockNumber(), 2);

    TestEditorItem caretOut;
    caretOut.setWidth(400);
    caretOut.setHeight(300);
    caretOut.setPlainText(QStringLiteral("☐ a\n☐ b"));
    setTodoLevel(caretOut, 1, 1);
    moveCursorToBlock(caretOut, 1);
    const QTextBlock parent = caretOut.document()->findBlockByNumber(0);
    const QRectF parentRect = caretOut.cursorRect(QTextCursor(parent));
    const QPointF triangle(parentRect.left() - 6.0, parentRect.top() + parentRect.height() / 2.0);
    sendMouse(caretOut, QEvent::MouseButtonPress, triangle, Qt::LeftButton, Qt::LeftButton);
    sendMouse(caretOut, QEvent::MouseButtonRelease, triangle, Qt::LeftButton, Qt::NoButton);
    QVERIFY(!caretOut.document()->findBlockByNumber(1).isVisible());
    QVERIFY(caretOut.textCursor().block().isVisible());
    QCOMPARE(caretOut.textCursor().block().blockNumber(), 0);

    TestEditorItem arrows;
    arrows.setWidth(400);
    arrows.setHeight(300);
    arrows.setPlainText(QStringLiteral("☐ a\n☐ b\nbelow"));
    setTodoLevel(arrows, 1, 1);
    moveCursorToBlock(arrows, 0);
    sendKey(arrows, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(!arrows.document()->findBlockByNumber(1).isVisible());
    const QTextBlock foldedParent = arrows.document()->findBlockByNumber(0);
    const QTextBlock below = arrows.document()->findBlockByNumber(2);
    const int parentEnd = foldedParent.position() + foldedParent.length() - 1;
    QTextCursor cursor(foldedParent);
    cursor.movePosition(QTextCursor::EndOfBlock);
    arrows.setTextCursor(cursor);
    sendKey(arrows, Qt::Key_Right);
    QCOMPARE(arrows.textCursor().block(), below);
    QCOMPARE(arrows.textCursor().position(), below.position());
    sendKey(arrows, Qt::Key_Left);
    QCOMPARE(arrows.textCursor().block(), foldedParent);
    QCOMPARE(arrows.textCursor().position(), parentEnd);
    sendKey(arrows, Qt::Key_Down);
    QCOMPARE(arrows.textCursor().block(), below);
    sendKey(arrows, Qt::Key_Up);
    QCOMPARE(arrows.textCursor().block(), foldedParent);
    cursor = QTextCursor(foldedParent);
    cursor.movePosition(QTextCursor::EndOfBlock);
    arrows.setTextCursor(cursor);
    sendKey(arrows, Qt::Key_Right, Qt::ShiftModifier);
    QVERIFY(arrows.textCursor().hasSelection());
    QCOMPARE(arrows.textCursor().anchor(), parentEnd);
    QCOMPARE(arrows.textCursor().position(), below.position());

    TestEditorItem tail;
    tail.setPlainText(QStringLiteral("☐ a\n☐ b"));
    setTodoLevel(tail, 1, 1);
    moveCursorToBlock(tail, 0);
    sendKey(tail, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(!tail.document()->findBlockByNumber(1).isVisible());
    QTextCursor tailEnd = tail.textCursor();
    tailEnd.movePosition(QTextCursor::EndOfBlock);
    tail.setTextCursor(tailEnd);
    sendKey(tail, Qt::Key_Right);
    QCOMPARE(tail.textCursor().block().blockNumber(), 0);
    QCOMPARE(tail.textCursor().position(), 3);

    TestEditorItem modifiedEnter;
    modifiedEnter.setWidth(400);
    modifiedEnter.setHeight(300);
    modifiedEnter.setPlainText(QStringLiteral("☐ a"));
    modifiedEnter.setCursorPosition(3);
    const int before = modifiedEnter.document()->availableUndoSteps();
    sendKey(modifiedEnter, Qt::Key_Return, Qt::ControlModifier);
    const QString edited = modifiedEnter.toPlainText();
    QVERIFY(edited != QStringLiteral("☐ a"));
    QVERIFY(modifiedEnter.document()->availableUndoSteps() > before);
    modifiedEnter.undo();
    QCOMPARE(modifiedEnter.toPlainText(), QStringLiteral("☐ a"));
}

// Legacy: onlyBottomRightImageHandleResizes,
// blockImageGeometrySurvivesHtmlRoundTrip,
// inlineImageWithWrappedTextKeepsResizeHandles. (imageResizeByCornerHandle,
// imageResizeClampsToMinimumWidth, insertedImageOwnsItsParagraph and
// stale image cursor tests are already covered by tst_qml_editor_item.)
void TestQmlEditorParity::imageResizeAndGeometryParity()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.path() + QStringLiteral("/image.png");
    QImage image(200, 100, QImage::Format_ARGB32);
    image.fill(Qt::green);
    QVERIFY(image.save(path));

    TestEditorItem handles;
    handles.setWidth(400);
    handles.setHeight(300);
    QVERIFY(handles.insertImagePath(path));
    QTextCursor imageCursor = findImageCursor(handles);
    QVERIFY(!imageCursor.isNull());
    const QTextImageFormat before = imageFormatOf(handles, imageCursor);
    QCOMPARE(qRound(before.width()), 200);
    QCOMPARE(qRound(before.height()), 100);
    const QRectF frame = handles.imageRectAt(imageCursor);
    QCOMPARE(qRound(frame.width()), 200);
    QCOMPARE(qRound(frame.height()), 100);
    auto selectImage = [&handles, frame] {
        sendMouse(handles, QEvent::MouseButtonPress, frame.center(),
                  Qt::LeftButton, Qt::LeftButton);
        sendMouse(handles, QEvent::MouseButtonRelease, frame.center(),
                  Qt::LeftButton, Qt::NoButton);
    };
    const QPointF unsupportedCorners[] = {frame.topLeft(), frame.topRight(), frame.bottomLeft()};
    for (const QPointF &corner : unsupportedCorners) {
        selectImage();
        QVERIFY(handles.hasSelectedImage());
        sendMouse(handles, QEvent::MouseButtonPress, corner, Qt::LeftButton, Qt::LeftButton);
        sendMouse(handles, QEvent::MouseMove, corner + QPointF(40, 20),
                  Qt::NoButton, Qt::LeftButton);
        sendMouse(handles, QEvent::MouseButtonRelease, corner + QPointF(40, 20),
                  Qt::LeftButton, Qt::NoButton);
        QTextCursor current = findImageCursor(handles);
        QVERIFY(!current.isNull());
        const QTextImageFormat after = imageFormatOf(handles, current);
        QCOMPARE(qRound(after.width()), qRound(before.width()));
        QCOMPARE(qRound(after.height()), qRound(before.height()));
        QCOMPARE(current.block().blockFormat().leftMargin(), 0.0);
    }

    TestEditorItem roundTrip;
    roundTrip.setWidth(400);
    roundTrip.setHeight(300);
    QVERIFY(roundTrip.insertImagePath(path));
    QTextCursor rtCursor = findImageCursor(roundTrip);
    QVERIFY(!rtCursor.isNull());
    const QRectF rtFrame = roundTrip.imageRectAt(rtCursor);
    const QPointF rtCorner(rtFrame.left() + rtFrame.width() - 1.0,
                           rtFrame.top() + rtFrame.height() - 1.0);
    sendMouse(roundTrip, QEvent::MouseButtonPress, rtFrame.center(),
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(roundTrip, QEvent::MouseButtonRelease, rtFrame.center(),
              Qt::LeftButton, Qt::NoButton);
    sendMouse(roundTrip, QEvent::MouseButtonPress, rtCorner, Qt::LeftButton, Qt::LeftButton);
    sendMouse(roundTrip, QEvent::MouseMove, rtCorner + QPointF(40, 0),
              Qt::NoButton, Qt::LeftButton);
    sendMouse(roundTrip, QEvent::MouseButtonRelease, rtCorner + QPointF(40, 0),
              Qt::LeftButton, Qt::NoButton);
    TestEditorItem restored;
    restored.loadHtml(roundTrip.noteHtml());
    QTextCursor restoredCursor = findImageCursor(restored);
    QVERIFY(!restoredCursor.isNull());
    const QTextImageFormat restoredFormat = imageFormatOf(restored, restoredCursor);
    QCOMPARE(qRound(restoredFormat.width()), 240);
    QCOMPARE(qRound(restoredFormat.height()), 120);
    QTextCursor restoredAfter = restoredCursor;
    QVERIFY(restoredAfter.movePosition(QTextCursor::Right));
    QCOMPARE(restoredAfter.block().blockFormat().leftMargin(), 0.0);

    TestEditorItem inlineImage;
    inlineImage.setWidth(210);
    inlineImage.setHeight(300);
    const QString html = QStringLiteral(
        "<p><img src=\"%1\" width=\"200\" height=\"100\">"
        "这是一段会换行的后续文字，用来验证内联图片的几何位置。</p>")
                             .arg(QUrl::fromLocalFile(path).toString());
    inlineImage.loadHtml(html);
    QTextCursor inlineCursor = findImageCursor(inlineImage);
    QVERIFY(!inlineCursor.isNull());
    const QRectF inlineFrame = inlineImage.imageRectAt(inlineCursor);
    const QPointF inlineCorner(inlineFrame.left() + inlineFrame.width() - 1.0,
                               inlineFrame.top() + inlineFrame.height() - 1.0);
    sendMouse(inlineImage, QEvent::MouseButtonPress, inlineCorner,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(inlineImage, QEvent::MouseMove, inlineCorner - QPointF(20, 0),
              Qt::NoButton, Qt::LeftButton);
    sendMouse(inlineImage, QEvent::MouseButtonRelease, inlineCorner - QPointF(20, 0),
              Qt::LeftButton, Qt::NoButton);
    QCOMPARE(qRound(imageFormatOf(inlineImage, findImageCursor(inlineImage)).width()), 180);

    // insertedImageOwnsItsParagraph: only the image object character remains
    // in its block, followed by an empty block.
    TestEditorItem imageOwns;
    imageOwns.setWidth(400);
    imageOwns.setHeight(300);
    imageOwns.setPlainText(QStringLiteral("before"));
    imageOwns.setCursorPosition(6);
    QVERIFY(imageOwns.insertImagePath(path));
    QTextCursor ownsCursor = findImageCursor(imageOwns);
    QVERIFY(!ownsCursor.isNull());
    QTextCursor ownsAfter = ownsCursor;
    QVERIFY(ownsAfter.movePosition(QTextCursor::Right));
    const QTextBlock imageBlock = ownsAfter.block();
    QString blockText = imageBlock.text();
    blockText.remove(QChar::ObjectReplacementCharacter);
    QVERIFY2(blockText.trimmed().isEmpty(), qPrintable(blockText.toUtf8().toHex()));
    QVERIFY(imageBlock.previous().text().contains(QStringLiteral("before")));
    QVERIFY(imageBlock.next().isValid());
    QVERIFY(imageBlock.next().text().isEmpty());
}

// Legacy: imageResizeKeepsTopLeftFixedDuringDragAndUndo. Uses renderToImage
// rather than viewport()->grab() and checks the same red-pixel bounding box and
// undo state while the drag is in progress.
void TestQmlEditorParity::imageHandlePixelParity()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.path() + QStringLiteral("/image.png");
    QImage source(120, 120, QImage::Format_ARGB32);
    source.fill(Qt::red);
    QVERIFY(source.save(path));

    TestEditorItem editor;
    editor.setWidth(500);
    editor.setHeight(300);
    QVERIFY(editor.insertImagePath(path));
    auto redBox = [&editor]() {
        const QImage shot = renderItem(editor, 500, 300).convertToFormat(QImage::Format_ARGB32);
        int minX = shot.width();
        int minY = shot.height();
        int maxX = -1;
        int maxY = -1;
        for (int y = 0; y < shot.height(); ++y) {
            for (int x = 0; x < shot.width(); ++x) {
                const QColor color = shot.pixelColor(x, y);
                if (color.red() > 200 && color.green() < 80 && color.blue() < 80) {
                    minX = std::min(minX, x);
                    minY = std::min(minY, y);
                    maxX = std::max(maxX, x);
                    maxY = std::max(maxY, y);
                }
            }
        }
        return QRect(QPoint(minX, minY), QPoint(maxX, maxY));
    };

    const QRect initialImage = redBox();
    QVERIFY(initialImage.isValid());
    sendMouse(editor, QEvent::MouseButtonPress, initialImage.center(),
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(editor, QEvent::MouseButtonRelease, initialImage.center(),
              Qt::LeftButton, Qt::NoButton);
    const QRect selectedImage = redBox();
    QVERIFY(selectedImage.isValid());
    const QPoint fixedTopLeft = selectedImage.topLeft();

    QTextCursor imageCursor = findImageCursor(editor);
    QVERIFY(!imageCursor.isNull());
    const QRectF frame = editor.imageRectAt(imageCursor);
    QCOMPARE(qRound(frame.width()), 120);
    QCOMPARE(qRound(frame.height()), 120);
    const QPointF handle(frame.left() + 119.0 + 4.0, frame.top() + 119.0 + 4.0);
    sendMouse(editor, QEvent::MouseButtonPress, handle, Qt::LeftButton, Qt::LeftButton);
    for (int step = 1; step <= 3; ++step) {
        sendMouse(editor, QEvent::MouseMove, handle + QPointF(step * 10, step * 10),
                  Qt::NoButton, Qt::LeftButton);
        const QTextImageFormat current = imageFormatOf(editor, findImageCursor(editor));
        QCOMPARE(qRound(current.width()), 120 + step * 10);
        QCOMPARE(qRound(current.height()), 120 + step * 10);
        const QRect box = redBox();
        QVERIFY(box.isValid());
        QCOMPARE(box.topLeft(), fixedTopLeft);
    }
    sendMouse(editor, QEvent::MouseButtonRelease, handle + QPointF(30, 30),
              Qt::LeftButton, Qt::NoButton);
    const QTextImageFormat resized = imageFormatOf(editor, findImageCursor(editor));
    QCOMPARE(qRound(resized.width()), 150);
    QCOMPARE(qRound(resized.height()), 150);
    QCOMPARE(redBox().topLeft(), fixedTopLeft);
    editor.undo();
    const QTextImageFormat undone = imageFormatOf(editor, findImageCursor(editor));
    QCOMPARE(qRound(undone.width()), 120);
    QCOMPARE(qRound(undone.height()), 120);
}

// Legacy: tableInsertEditAndDelete, tableDeleteKeepsLastRowAndColumn,
// tableInsertReplacesSelection, tableInsertIsOneUndoStep,
// manualInsertMenuClosesWhenEditingStops. (manualInsertMenuFiltersAndInsertsTable
// and ctrlSlashOpensInsertMenu are already covered by
// tst_qml_editor_item::slashMenuManualInsert; QML overlay widget placement is
// N/A and the editor-side anchor is checked here.)
void TestQmlEditorParity::tableEditingParity()
{
    TestEditorItem editor;
    editor.setPlainText(QStringLiteral("before"));
    editor.setCursorPosition(6);
    editor.insertTable(3, 3);
    QVERIFY(editor.inTable());
    QTextTable *table = findTable(editor);
    QVERIFY(table);
    QCOMPARE(table->rows(), 3);
    QCOMPARE(table->columns(), 3);
    QCOMPARE(table->format().toTableFormat().headerRowCount(), 1);
    editor.addTableRowAfter();
    QCOMPARE(table->rows(), 4);
    editor.addTableColumnAfter();
    QCOMPARE(table->columns(), 4);
    editor.toggleTableHeaderRow();
    QCOMPARE(table->format().toTableFormat().headerRowCount(), 0);
    editor.deleteTableRow();
    QCOMPARE(table->rows(), 3);
    editor.deleteTableColumn();
    QCOMPARE(table->columns(), 3);
    editor.setTextCursor(table->cellAt(1, 1).firstCursorPosition());
    editor.insertPlainText(QStringLiteral("cell"));
    const QString html = editor.noteHtml();
    QVERIFY(html.contains(QStringLiteral("<table")));
    TestEditorItem restored;
    restored.loadHtml(html);
    QTextTable *restoredTable = findTable(restored);
    QVERIFY(restoredTable);
    QCOMPARE(restoredTable->rows(), 3);
    QCOMPARE(restoredTable->columns(), 3);
    QCOMPARE(restoredTable->cellAt(1, 1).firstCursorPosition().block().text(),
             QStringLiteral("cell"));
    restored.setTextCursor(restoredTable->cellAt(1, 1).firstCursorPosition());
    restored.deleteTable();
    QVERIFY(!restored.inTable());
    QVERIFY(!findTable(restored));

    TestEditorItem lastCell;
    lastCell.insertTable(1, 1);
    QTextTable *single = findTable(lastCell);
    QVERIFY(single);
    lastCell.deleteTableRow();
    lastCell.deleteTableColumn();
    QCOMPARE(single->rows(), 1);
    QCOMPARE(single->columns(), 1);

    TestEditorItem replaces;
    replaces.setPlainText(QStringLiteral("selected"));
    replaces.selectAll();
    replaces.insertTable(2, 2);
    QVERIFY(findTable(replaces));
    QVERIFY(!replaces.toPlainText().contains(QStringLiteral("selected")));

    TestEditorItem undoTable;
    undoTable.setPlainText(QStringLiteral("before"));
    undoTable.setCursorPosition(undoTable.toPlainText().size());
    undoTable.insertTable(3, 3);
    QVERIFY(findTable(undoTable));
    undoTable.undo();
    QVERIFY(!findTable(undoTable));
    QCOMPARE(undoTable.toPlainText().trimmed(), QStringLiteral("before"));

    TestEditorItem menu;
    menu.setWidth(400);
    menu.setHeight(300);
    menu.setPlainText(QStringLiteral("hello"));
    menu.setCursorPosition(5);
    menu.openInsertMenu();
    QVERIFY(menu.isSlashMenuVisible());
    const QPointF anchor = menu.slashMenuAnchor();
    QVERIFY(anchor.x() >= 0.0 && anchor.x() <= menu.width());
    QVERIFY(anchor.y() >= 0.0 && anchor.y() <= menu.height());
    sendKey(menu, Qt::Key_Escape);
    QVERIFY(!menu.isSlashMenuVisible());
    menu.openInsertMenu();
    QVERIFY(menu.isSlashMenuVisible());
    menu.setEditing(false);
    QVERIFY(!menu.isSlashMenuVisible());
    menu.openInsertMenu();
    QVERIFY(!menu.isSlashMenuVisible());
}

// Legacy: pastedUrlAndEmailBecomeLinks, pastedLinkTrimReplaceAndRichHtml,
// pastedLinksRespectTokenAndBracketBoundaries, codeBlockMarkdownPasteStaysLiteral,
// pastingPlainTextKeepsActiveCharacterFormat.
void TestQmlEditorParity::linkPasteAndFormatParity()
{
    auto pastedProbe = [](TestEditorItem &editor, const QString &text) {
        pasteText(editor, text);
        QTextCursor probe(editor.document()->firstBlock());
        probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        return probe;
    };

    TestEditorItem httpsEditor;
    httpsEditor.setWidth(400);
    httpsEditor.setHeight(300);
    const QString url = QStringLiteral("https://example.com/path");
    const QTextCursor httpsProbe = pastedProbe(httpsEditor, url);
    QCOMPARE(httpsEditor.toPlainText(), url);
    QVERIFY(httpsProbe.charFormat().isAnchor());
    QCOMPARE(httpsProbe.charFormat().anchorHref(), url);
    QVERIFY(httpsProbe.charFormat().fontUnderline());
    QCOMPARE(httpsProbe.charFormat().foreground().color(),
             Theme::notePalette(NoteColor::Yellow).link);
    QCOMPARE(httpsEditor.document()->availableUndoSteps(), 1);
    httpsEditor.undo();
    QVERIFY(httpsEditor.document()->isEmpty());

    TestEditorItem wwwEditor;
    wwwEditor.setWidth(400);
    wwwEditor.setHeight(300);
    const QTextCursor wwwProbe = pastedProbe(wwwEditor, QStringLiteral("www.example.com/docs"));
    QCOMPARE(wwwEditor.toPlainText(), QStringLiteral("www.example.com/docs"));
    QVERIFY(wwwProbe.charFormat().isAnchor());
    QCOMPARE(wwwProbe.charFormat().anchorHref(), QStringLiteral("https://www.example.com/docs"));

    TestEditorItem mailEditor;
    mailEditor.setWidth(400);
    mailEditor.setHeight(300);
    const QTextCursor mailProbe = pastedProbe(mailEditor, QStringLiteral("mail@example.com"));
    QCOMPARE(mailEditor.toPlainText(), QStringLiteral("mail@example.com"));
    QVERIFY(mailProbe.charFormat().isAnchor());
    QCOMPARE(mailProbe.charFormat().anchorHref(), QStringLiteral("mailto:mail@example.com"));

    TestEditorItem unsafeEditor;
    unsafeEditor.setWidth(400);
    unsafeEditor.setHeight(300);
    const QTextCursor unsafeProbe = pastedProbe(unsafeEditor, QStringLiteral("file:///etc/passwd"));
    QCOMPARE(unsafeEditor.toPlainText(), QStringLiteral("file:///etc/passwd"));
    QVERIFY(!unsafeProbe.charFormat().isAnchor());

    TestEditorItem proseEditor;
    proseEditor.setWidth(400);
    proseEditor.setHeight(300);
    const QString prose = QStringLiteral("https://example.com and more text");
    pastedProbe(proseEditor, prose);
    QCOMPARE(proseEditor.toPlainText(), prose);
    QTextCursor proseLink(proseEditor.document());
    proseLink.setPosition(1);
    QVERIFY(proseLink.charFormat().isAnchor());
    QCOMPARE(proseLink.charFormat().anchorHref(), QStringLiteral("https://example.com"));
    QTextCursor proseText(proseEditor.document());
    proseText.setPosition(prose.indexOf(QStringLiteral("and")) + 1);
    QVERIFY(!proseText.charFormat().isAnchor());

    TestEditorItem codeEditor;
    codeEditor.setWidth(400);
    codeEditor.setHeight(300);
    codeEditor.toggleCodeBlock();
    const QTextCursor codeProbe = pastedProbe(codeEditor, url);
    QVERIFY(codeEditor.inCodeBlock());
    QCOMPARE(codeEditor.toPlainText(), url);
    QVERIFY(!codeProbe.charFormat().isAnchor());

    TestEditorItem typingEditor;
    typingEditor.setWidth(400);
    typingEditor.setHeight(300);
    pasteText(typingEditor, url);
    typingEditor.setCursorPosition(url.size());
    typeText(typingEditor, QStringLiteral(" next"));
    const int nextPosition = typingEditor.toPlainText().indexOf(QStringLiteral("next"));
    QVERIFY(nextPosition >= 0);
    const QTextCharFormat nextFormat = charFormatAt(typingEditor, nextPosition);
    QVERIFY(!nextFormat.isAnchor());
    QVERIFY(!nextFormat.fontUnderline());
    QCOMPARE(nextFormat.foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);

    TestEditorItem trimmedEditor;
    trimmedEditor.setWidth(400);
    trimmedEditor.setHeight(300);
    pasteText(trimmedEditor, QStringLiteral("  http://example.com  "));
    QCOMPARE(trimmedEditor.toPlainText(), QStringLiteral("http://example.com"));
    QTextCursor trimmedProbe(trimmedEditor.document()->firstBlock());
    trimmedProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(trimmedProbe.charFormat().isAnchor());
    QCOMPARE(trimmedProbe.charFormat().anchorHref(), QStringLiteral("http://example.com"));

    TestEditorItem replaceEditor;
    replaceEditor.setWidth(400);
    replaceEditor.setHeight(300);
    replaceEditor.setPlainText(QStringLiteral("old"));
    replaceEditor.selectAll();
    pasteText(replaceEditor, url);
    QCOMPARE(replaceEditor.toPlainText(), url);
    QTextCursor replaceProbe(replaceEditor.document()->firstBlock());
    replaceProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(replaceProbe.charFormat().isAnchor());
    replaceEditor.undo();
    QCOMPARE(replaceEditor.toPlainText(), QStringLiteral("old"));
    QCOMPARE(replaceEditor.document()->availableUndoSteps(), 0);
    QTextCursor restoredProbe(replaceEditor.document()->firstBlock());
    restoredProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(!restoredProbe.charFormat().isAnchor());

    TestEditorItem htmlEditor;
    htmlEditor.setWidth(400);
    htmlEditor.setHeight(300);
    pasteRich(htmlEditor,
              QStringLiteral("<a href=\"https://example.com/target\"><b>https://example.com</b></a>"),
              QStringLiteral("https://example.com"));
    QTextCursor htmlProbe(htmlEditor.document()->firstBlock());
    htmlProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(htmlProbe.charFormat().isAnchor());
    QCOMPARE(htmlProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));

    TestEditorItem tokens;
    tokens.setWidth(600);
    tokens.setHeight(300);
    const QString unsupported = QStringLiteral(
        "file:///home/user@example.com mailto:user@example.com "
        "git@github.com:org/repo.git ssh://git@github.com/org/repo "
        "file:///home/www.example.com/index.html ftp://www.example.com/file");
    const QString mail = QStringLiteral("mail@example.com");
    pasteText(tokens, unsupported + QStringLiteral(" ") + mail);
    auto formatAt = [&tokens](int position) {
        QTextCursor probe(tokens.document());
        probe.setPosition(position + 1);
        return probe.charFormat();
    };
    const QStringList hiddenTokens = {
        QStringLiteral("user@example.com"), QStringLiteral("git@github.com"),
        QStringLiteral("org/repo"), QStringLiteral("www.example.com"),
        QStringLiteral("www.example.com/file"),
    };
    for (const QString &token : hiddenTokens) {
        int from = 0;
        while (true) {
            const int position = tokens.toPlainText().indexOf(token, from);
            if (position < 0)
                break;
            QVERIFY2(!formatAt(position).isAnchor(), qPrintable(token));
            from = position + token.size();
        }
    }
    const int mailPosition = tokens.toPlainText().indexOf(mail);
    QVERIFY(mailPosition >= 0);
    QVERIFY(formatAt(mailPosition).isAnchor());
    QCOMPARE(formatAt(mailPosition).anchorHref(), QStringLiteral("mailto:mail@example.com"));

    TestEditorItem bracketEditor;
    bracketEditor.setWidth(600);
    bracketEditor.setHeight(300);
    const QString bracketed = QStringLiteral(
        "参见 https://en.wikipedia.org/wiki/Foo_(bar). 说明");
    pasteText(bracketEditor, bracketed);
    const int urlPosition = bracketed.indexOf(QStringLiteral("https://"));
    QTextCursor bracketedProbe(bracketEditor.document());
    bracketedProbe.setPosition(urlPosition + 1);
    QVERIFY(bracketedProbe.charFormat().isAnchor());
    QCOMPARE(bracketedProbe.charFormat().anchorHref(),
             QStringLiteral("https://en.wikipedia.org/wiki/Foo_(bar)"));
    QTextCursor periodProbe(bracketEditor.document());
    periodProbe.setPosition(bracketed.indexOf(QStringLiteral(").")) + 2);
    QVERIFY(!periodProbe.charFormat().isAnchor());

    TestEditorItem codeMarkdown;
    codeMarkdown.setWidth(500);
    codeMarkdown.setHeight(300);
    codeMarkdown.toggleCodeBlock();
    const QString literalMarkdown = QStringLiteral("# https://example.com\n[x](https://example.com)");
    pasteText(codeMarkdown, literalMarkdown);
    QCOMPARE(codeMarkdown.toPlainText(), literalMarkdown);
    for (int i = 0; i < codeMarkdown.toPlainText().size(); ++i)
        QVERIFY(!charFormatAt(codeMarkdown, i).isAnchor());

    TestEditorItem activeFormat;
    activeFormat.setWidth(500);
    activeFormat.setHeight(300);
    const QColor color(QStringLiteral("#123456"));
    activeFormat.toggleUnderline();
    activeFormat.setTextColor(color);
    pasteText(activeFormat, QStringLiteral("hello"));
    typeText(activeFormat, QStringLiteral("x"));
    QCOMPARE(activeFormat.toPlainText(), QStringLiteral("hellox"));
    for (int i = 0; i < 5; ++i) {
        const QTextCharFormat pastedFormat = charFormatAt(activeFormat, i);
        QCOMPARE(pastedFormat.foreground().color(), color);
    }
    const QTextCharFormat plainPasteFormat = charFormatAt(activeFormat,
                                                          activeFormat.toPlainText().size() - 1);
    QVERIFY(plainPasteFormat.fontUnderline());
    QCOMPARE(plainPasteFormat.foreground().color(), color);
    QVERIFY(!plainPasteFormat.isAnchor());
}

// Regression for plain paste on a fresh editor where the default cursor
// foreground brush is unset (NoBrush). No setTextColor and no link boundary
// are involved, so this exercises insertMimeData's palette.ink fallback
// directly for both the default light palette and a dark custom background.
void TestQmlEditorParity::plainPasteDefaultColorParity()
{
    {
        TestEditorItem light;
        light.setWidth(400);
        light.setHeight(300);
        const Theme::NotePalette palette = Theme::notePalette(NoteColor::Yellow);
        const QString text = QStringLiteral("plain pasted text");
        // Precondition: a fresh item's cursor has no explicit foreground brush,
        // so the insertMimeData palette.ink fallback branch is really taken.
        QVERIFY(light.currentCharFormat().foreground().style() == Qt::NoBrush);
        QVERIFY(!light.currentCharFormat().isAnchor());
        pasteText(light, text);
        QCOMPARE(light.toPlainText(), text);
        for (int i = 0; i < text.size(); ++i) {
            const QTextCharFormat format = charFormatAt(light, i);
            QVERIFY(format.foreground().style() != Qt::NoBrush);
            QCOMPARE(format.foreground().color(), palette.ink);
        }
        light.setCursorPosition(text.size());
        typeText(light, QStringLiteral("x"));
        QCOMPARE(light.toPlainText(), text + QStringLiteral("x"));
        const QTextCharFormat typed = charFormatAt(light, text.size());
        QVERIFY(typed.foreground().style() != Qt::NoBrush);
        QCOMPARE(typed.foreground().color(), palette.ink);
    }

    {
        TestEditorItem dark;
        dark.setWidth(400);
        dark.setHeight(300);
        dark.setNoteColor(NoteColor::Yellow, QStringLiteral("#202126"));
        const Theme::NotePalette palette =
            Theme::notePalette(NoteColor::Yellow, QStringLiteral("#202126"));
        const QString text = QStringLiteral("暗色纯文本");
        QVERIFY(dark.currentCharFormat().foreground().style() == Qt::NoBrush);
        QVERIFY(!dark.currentCharFormat().isAnchor());
        pasteText(dark, text);
        QCOMPARE(dark.toPlainText(), text);
        for (int i = 0; i < text.size(); ++i) {
            const QTextCharFormat format = charFormatAt(dark, i);
            QVERIFY(format.foreground().style() != Qt::NoBrush);
            QCOMPARE(format.foreground().color(), palette.ink);
        }
        dark.setCursorPosition(text.size());
        typeText(dark, QStringLiteral("文"));
        QCOMPARE(dark.toPlainText(), text + QStringLiteral("文"));
        const QTextCharFormat typed = charFormatAt(dark, text.size());
        QVERIFY(typed.foreground().style() != Qt::NoBrush);
        QCOMPARE(typed.foreground().color(), palette.ink);
    }
}

// Legacy: editingUrlAtEndUndoRedoRestoresAnchorTarget,
// replacingMiddleUrlTextWithNonUrlUnlinksTail,
// insertingNonUrlTextInsideUrlUnlinksTailAndUpdatesPrefix,
// unrelatedEditsAndNavigationPreserveCustomTarget,
// editingCustomLabelKeepsTargetAndUpdatesWwwEmailTargets,
// pastedProseLinksBareUrlsAndKeepsOtherText, typingAtEndOfLinkStaysPlain,
// typedUrlAndEmailBecomeLinks, systemdUnitNamesAreNotLinked,
// inlineCodeClearsLinkFormatting, emailEnterDoesNotLeakLinkFormat.
// (typingUrlCharAtLinkEndUpdatesTarget, editingUrlTextUpdatesAnchorTarget,
// replacingUrlSuffixWithTextUnlinksTailAndUpdatesPrefix,
// replacingWholeUrlByTypingUpdatesTarget, shorterReplacementKeepsFollowingLinkTarget,
// replacingUrlLabelWithMultilineLabelKeepsTarget and paste anchors are already
// covered by tst_qml_editor_item::linkEditingSynchronizesAnchors.)
void TestQmlEditorParity::linkEditingUndoAndBoundariesParity()
{
    auto formatAt = [](TestEditorItem &item, int index) {
        QTextCursor probe(item.document());
        probe.setPosition(index + 1);
        return probe.charFormat();
    };

    {
        const QString original = QStringLiteral("https://example.com/path/1855");
        const QString shortened = QStringLiteral("https://example.com/path/185");
        const QString updated = QStringLiteral("https://example.com/path/1856");
        TestEditorItem editor;
        editor.setWidth(500);
        editor.setHeight(300);
        pasteText(editor, original);
        editor.setCursorPosition(original.size());
        sendKey(editor, Qt::Key_Backspace);
        QCOMPARE(editor.toPlainText(), shortened);
        auto checkTarget = [&editor](const QString &text, const QString &href) {
            QCOMPARE(editor.toPlainText(), text);
            for (int i = 0; i < text.size(); ++i) {
                QTextCursor probe(editor.document());
                probe.setPosition(i + 1);
                QVERIFY(probe.charFormat().isAnchor());
                QCOMPARE(probe.charFormat().anchorHref(), href);
            }
        };
        checkTarget(shortened, shortened);
        typeText(editor, QStringLiteral("6"));
        checkTarget(updated, updated);
        editor.undo();
        checkTarget(shortened, shortened);
        editor.undo();
        checkTarget(original, original);
        editor.redo();
        checkTarget(shortened, shortened);
        editor.redo();
        checkTarget(updated, updated);
    }

    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/");
        const QString tail = QStringLiteral("ath/1855");
        const int replacePosition = url.indexOf(QStringLiteral("path"));
        auto checkResult = [&formatAt, &prefix, &tail](TestEditorItem &editor,
                                                       const QString &inserted) {
            QCOMPARE(editor.toPlainText(), prefix + inserted + tail);
            for (int i = 0; i < prefix.size(); ++i) {
                const QTextCharFormat format = formatAt(editor, i);
                QVERIFY(format.isAnchor());
                QCOMPARE(format.anchorHref(), prefix);
            }
            for (int i = prefix.size(); i < editor.toPlainText().size(); ++i) {
                const QTextCharFormat format = formatAt(editor, i);
                QVERIFY(!format.isAnchor());
                QVERIFY(!format.fontUnderline());
            }
        };
        TestEditorItem spaceEditor;
        spaceEditor.setWidth(500);
        spaceEditor.setHeight(300);
        pasteText(spaceEditor, url);
        selectRange(spaceEditor, replacePosition, 1);
        sendChar(spaceEditor, QLatin1Char(' '));
        checkResult(spaceEditor, QStringLiteral(" "));

        TestEditorItem imeEditor;
        imeEditor.setWidth(500);
        imeEditor.setHeight(300);
        pasteText(imeEditor, url);
        selectRange(imeEditor, replacePosition, 1);
        commitIme(imeEditor, QStringLiteral("中文"));
        checkResult(imeEditor, QStringLiteral("中文"));

        TestEditorItem deleteEditor;
        deleteEditor.setWidth(500);
        deleteEditor.setHeight(300);
        pasteText(deleteEditor, url);
        selectRange(deleteEditor, 0, QStringLiteral("https://").size());
        sendKey(deleteEditor, Qt::Key_Delete);
        QCOMPARE(deleteEditor.toPlainText(), QStringLiteral("example.com/path/1855"));
        for (int i = 0; i < deleteEditor.toPlainText().size(); ++i) {
            QVERIFY(!formatAt(deleteEditor, i).isAnchor());
            QVERIFY(!formatAt(deleteEditor, i).fontUnderline());
        }
    }

    {
        const QString url = QStringLiteral("https://example.com/path/1855");
        const QString prefix = QStringLiteral("https://example.com/path/");
        const QString tail = QStringLiteral("1855");
        auto checkPrefixAndTail = [&formatAt, &prefix, &tail](TestEditorItem &editor,
                                                              const QString &inserted) {
            QCOMPARE(editor.toPlainText(), prefix + inserted + tail);
            QVERIFY(formatAt(editor, 0).isAnchor());
            QCOMPARE(formatAt(editor, 0).anchorHref(), prefix);
            for (int i = prefix.size(); i < editor.toPlainText().size(); ++i) {
                QVERIFY(!formatAt(editor, i).isAnchor());
                QVERIFY(!formatAt(editor, i).fontUnderline());
            }
        };
        TestEditorItem spaceEditor;
        spaceEditor.setWidth(500);
        spaceEditor.setHeight(300);
        pasteText(spaceEditor, url);
        spaceEditor.setCursorPosition(prefix.size());
        sendChar(spaceEditor, QLatin1Char(' '));
        checkPrefixAndTail(spaceEditor, QStringLiteral(" "));

        TestEditorItem imeEditor;
        imeEditor.setWidth(500);
        imeEditor.setHeight(300);
        pasteText(imeEditor, url);
        imeEditor.setCursorPosition(prefix.size());
        commitIme(imeEditor, QStringLiteral("中文"));
        checkPrefixAndTail(imeEditor, QStringLiteral("中文"));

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

    {
        TestEditorItem editor;
        editor.setWidth(500);
        editor.setHeight(300);
        pasteRich(editor,
                  QStringLiteral("<a href=\"https://example.com/target\">https://example.com</a>"),
                  QStringLiteral("https://example.com"));
        auto checkTarget = [&formatAt, &editor] {
            const QTextCharFormat format = formatAt(editor, 0);
            QVERIFY(format.isAnchor());
            QCOMPARE(format.anchorHref(), QStringLiteral("https://example.com/target"));
        };
        checkTarget();
        sendKey(editor, Qt::Key_Left);
        checkTarget();
        sendKey(editor, Qt::Key_End);
        sendChar(editor, QLatin1Char(' '));
        typeText(editor, QStringLiteral("next"));
        QCOMPARE(editor.toPlainText(), QStringLiteral("https://example.com next"));
        checkTarget();

        TestEditorItem labelEditor;
        labelEditor.setWidth(500);
        labelEditor.setHeight(300);
        pasteText(labelEditor, QStringLiteral("[see https://example.com](https://example.com/target)"));
        selectRange(labelEditor, 0, 3);
        typeText(labelEditor, QStringLiteral("read"));
        QCOMPARE(labelEditor.toPlainText(), QStringLiteral("read https://example.com"));
        const QTextCharFormat labelFormat = formatAt(labelEditor, 0);
        QVERIFY(labelFormat.isAnchor());
        QCOMPARE(labelFormat.anchorHref(), QStringLiteral("https://example.com/target"));
    }

    {
        TestEditorItem custom;
        custom.setWidth(500);
        custom.setHeight(300);
        pasteText(custom, QStringLiteral("[docs](https://example.com/target)"));
        QCOMPARE(custom.toPlainText(), QStringLiteral("docs"));
        selectRange(custom, 0, 4);
        typeText(custom, QStringLiteral("guide"));
        QCOMPARE(custom.toPlainText(), QStringLiteral("guide"));
        for (int i = 0; i < 5; ++i) {
            QVERIFY(formatAt(custom, i).isAnchor());
            QCOMPARE(formatAt(custom, i).anchorHref(), QStringLiteral("https://example.com/target"));
        }

        TestEditorItem www;
        www.setWidth(500);
        www.setHeight(300);
        pasteText(www, QStringLiteral("www.example.com/docs"));
        selectRange(www, 16, 4);
        typeText(www, QStringLiteral("guide"));
        QCOMPARE(www.toPlainText(), QStringLiteral("www.example.com/guide"));
        QVERIFY(formatAt(www, 0).isAnchor());
        QCOMPARE(formatAt(www, 0).anchorHref(), QStringLiteral("https://www.example.com/guide"));

        TestEditorItem mail;
        mail.setWidth(500);
        mail.setHeight(300);
        pasteText(mail, QStringLiteral("mail@example.com"));
        selectRange(mail, 0, 4);
        typeText(mail, QStringLiteral("admin"));
        QCOMPARE(mail.toPlainText(), QStringLiteral("admin@example.com"));
        QVERIFY(formatAt(mail, 0).isAnchor());
        QCOMPARE(formatAt(mail, 0).anchorHref(), QStringLiteral("mailto:admin@example.com"));
    }

    {
        TestEditorItem prose;
        prose.setWidth(500);
        prose.setHeight(400);
        const QString first = QStringLiteral("https://github.com/linuxdeepin/treeland/pull/1859");
        const QString second = QStringLiteral("www.example.com/docs");
        const QString mail = QStringLiteral("mail@example.com");
        const QString text = first + QStringLiteral(" 隐藏复制屏幕漏掉的部分\n")
            + second + QStringLiteral(" 与 ") + mail + QStringLiteral(" 以及 file:///etc/passwd");
        pasteText(prose, text);
        QCOMPARE(prose.toPlainText(), text);
        for (int i = 0; i < first.size(); ++i) {
            const QTextCharFormat format = formatAt(prose, i);
            QVERIFY(format.isAnchor());
            QCOMPARE(format.anchorHref(), first);
        }
        const int descriptionPosition = text.indexOf(QStringLiteral("隐藏"));
        QVERIFY(descriptionPosition > 0);
        QVERIFY(!formatAt(prose, descriptionPosition).isAnchor());
        const int secondPosition = text.indexOf(second);
        QVERIFY(formatAt(prose, secondPosition).isAnchor());
        QCOMPARE(formatAt(prose, secondPosition).anchorHref(),
                 QStringLiteral("https://www.example.com/docs"));
        const int mailPosition = text.indexOf(mail);
        QVERIFY(formatAt(prose, mailPosition).isAnchor());
        QCOMPARE(formatAt(prose, mailPosition).anchorHref(),
                 QStringLiteral("mailto:mail@example.com"));
        const int filePosition = text.indexOf(QStringLiteral("file:///etc/passwd"));
        QVERIFY(!formatAt(prose, filePosition).isAnchor());
        prose.undo();
        QVERIFY(prose.document()->isEmpty());

        TestEditorItem code;
        code.setWidth(500);
        code.setHeight(300);
        code.toggleCodeBlock();
        pasteText(code, text);
        QVERIFY(code.inCodeBlock());
        QVERIFY(!formatAt(code, 0).isAnchor());

        TestEditorItem markdown;
        markdown.setWidth(500);
        markdown.setHeight(300);
        pasteText(markdown, QStringLiteral("# 标题\n参见 https://example.com/docs 说明"));
        QCOMPARE(markdown.document()->blockCount(), 2);
        const QTextBlock body = markdown.document()->findBlockByNumber(1);
        const int urlOffset = body.text().indexOf(QStringLiteral("https://example.com/docs"));
        QVERIFY(urlOffset >= 0);
        QTextCursor bodyProbe(markdown.document());
        bodyProbe.setPosition(body.position() + urlOffset + 1);
        QVERIFY(bodyProbe.charFormat().isAnchor());
        QCOMPARE(bodyProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/docs"));
        QTextCursor bodyTail(markdown.document());
        bodyTail.setPosition(body.position() + urlOffset + 1 + QStringLiteral("https://example.com/docs").size());
        QVERIFY(!bodyTail.charFormat().isAnchor());
    }

    {
        const QString url = QStringLiteral("https://github.com/linuxdeepin/treeland/pull/1855");
        const Theme::NotePalette palette = Theme::notePalette(NoteColor::Yellow);
        auto verifyPlainTail = [&formatAt, &palette](TestEditorItem &editor, int linkLength) {
            const QString text = editor.toPlainText();
            for (int i = 0; i < linkLength; ++i)
                QVERIFY(formatAt(editor, i).isAnchor());
            for (int i = linkLength; i < text.size(); ++i) {
                const QTextCharFormat format = formatAt(editor, i);
                QVERIFY(!format.isAnchor());
                QVERIFY(!format.fontUnderline());
                QCOMPARE(format.foreground().color(), palette.ink);
            }
        };
        TestEditorItem endEditor;
        endEditor.setWidth(500);
        endEditor.setHeight(300);
        pasteText(endEditor, url);
        sendKey(endEditor, Qt::Key_End);
        sendChar(endEditor, QLatin1Char(' '));
        commitIme(endEditor, QStringLiteral("打字测试"));
        QCOMPARE(endEditor.toPlainText(), url + QStringLiteral(" 打字测试"));
        verifyPlainTail(endEditor, url.size());

        TestEditorItem saved;
        saved.setWidth(500);
        saved.setHeight(300);
        pasteText(saved, url);
        const QString html = saved.noteHtml();
        TestEditorItem restored;
        restored.setWidth(500);
        restored.setHeight(300);
        restored.loadHtml(html);
        restored.setCursorPosition(restored.document()->characterCount() - 1);
        sendIme(restored, QStringLiteral("dazi"), QString());
        sendIme(restored, QString(), QStringLiteral("打字测试"));
        QCOMPARE(restored.toPlainText(), url + QStringLiteral("打字测试"));
        verifyPlainTail(restored, url.size());

        TestEditorItem markdown;
        markdown.setWidth(500);
        markdown.setHeight(300);
        pasteText(markdown, QStringLiteral("[x](https://example.com)"));
        sendChar(markdown, QLatin1Char(' '));
        commitIme(markdown, QStringLiteral("打字测试"));
        QCOMPARE(markdown.toPlainText(), QStringLiteral("x 打字测试"));
        verifyPlainTail(markdown, 1);

        TestEditorItem prose;
        prose.setWidth(500);
        prose.setHeight(300);
        pasteText(prose, url + QStringLiteral(" 描述"));
        prose.setCursorPosition(prose.toPlainText().size());
        sendChar(prose, QLatin1Char(' '));
        commitIme(prose, QStringLiteral("追加"));
        QCOMPARE(prose.toPlainText(), url + QStringLiteral(" 描述 追加"));
        verifyPlainTail(prose, url.size());
    }

    {
        TestEditorItem editor;
        editor.setWidth(400);
        editor.setHeight(300);
        typeText(editor, QStringLiteral("https://example.com"));
        sendChar(editor, QLatin1Char(' '));
        const int urlPosition = editor.toPlainText().indexOf(QStringLiteral("example"));
        QVERIFY(urlPosition >= 0);
        QVERIFY(formatAt(editor, urlPosition).isAnchor());
        QCOMPARE(formatAt(editor, urlPosition).anchorHref(), QStringLiteral("https://example.com"));
        typeText(editor, QStringLiteral("mail@example.com"));
        sendChar(editor, QLatin1Char(' '));
        const int mailPosition = editor.toPlainText().indexOf(QStringLiteral("mail@example.com"));
        QVERIFY(mailPosition >= 0);
        QVERIFY(formatAt(editor, mailPosition).isAnchor());
        QCOMPARE(formatAt(editor, mailPosition).anchorHref(),
                 QStringLiteral("mailto:mail@example.com"));
        typeText(editor, QStringLiteral(" next"));
        const int nextPosition = editor.toPlainText().indexOf(QStringLiteral("next"));
        QVERIFY(nextPosition >= 0);
        QVERIFY(!formatAt(editor, nextPosition).isAnchor());
    }

    {
        TestEditorItem editor;
        editor.setWidth(500);
        editor.setHeight(300);
        typeText(editor, QStringLiteral("1."));
        sendChar(editor, QLatin1Char(' '));
        typeText(editor, QStringLiteral("systemctl --user restart dde-session@x11.service"));
        sendKey(editor, Qt::Key_Return);
        QVERIFY(editor.document()->findBlockByNumber(0).textList());
        const QTextBlock nextBlock = editor.document()->findBlockByNumber(1);
        QVERIFY(nextBlock.isValid());
        QVERIFY(nextBlock.textList());
        const QString token = QStringLiteral("dde-session@x11.service");
        const int position = editor.toPlainText().indexOf(token);
        QVERIFY(position >= 0);
        const QColor linkColor = Theme::notePalette(NoteColor::Yellow).link;
        for (int i = 0; i < token.size(); ++i) {
            const QTextCharFormat format = formatAt(editor, position + i);
            QVERIFY(!format.isAnchor());
            QVERIFY(!format.fontUnderline());
            QVERIFY(format.foreground().color() != linkColor);
        }
        const QTextCharFormat nextFormat = nextBlock.charFormat();
        QVERIFY(!nextFormat.isAnchor());
        QVERIFY(!nextFormat.fontUnderline());
        QVERIFY(nextFormat.foreground().color() != linkColor);
        QVERIFY(!editor.currentCharFormat().isAnchor());
        QVERIFY(!editor.currentCharFormat().fontUnderline());
        typeText(editor, QStringLiteral("next"));
        const int nextPosition = editor.toPlainText().indexOf(QStringLiteral("next"));
        QVERIFY(nextPosition >= 0);
        const QTextCharFormat nextProbeFormat = formatAt(editor, nextPosition);
        QVERIFY(!nextProbeFormat.isAnchor());
        QVERIFY(!nextProbeFormat.fontUnderline());
        QVERIFY(nextProbeFormat.foreground().color() != linkColor);

        TestEditorItem pasteEditor;
        pasteEditor.setWidth(500);
        pasteEditor.setHeight(300);
        pasteText(pasteEditor, QStringLiteral("systemctl --user restart dde-session@x11.service"));
        const int pastePosition = pasteEditor.toPlainText().indexOf(token);
        QVERIFY(pastePosition >= 0);
        const QTextCharFormat pasteFormat = formatAt(pasteEditor, pastePosition);
        QVERIFY(!pasteFormat.isAnchor());
        QVERIFY(!pasteFormat.fontUnderline());
    }

    {
        TestEditorItem editor;
        editor.setWidth(400);
        editor.setHeight(300);
        pasteText(editor, QStringLiteral("https://example.com"));
        editor.selectAll();
        sendKey(editor, Qt::Key_E, Qt::ControlModifier);
        QCOMPARE(editor.toPlainText(), QStringLiteral(" https://example.com "));
        QVERIFY(!charIsInlineCode(editor, 0));
        const QTextCharFormat codeFormat = formatAt(editor, 1);
        QVERIFY(codeFormat.fontFixedPitch());
        QVERIFY(!codeFormat.isAnchor());
        QVERIFY(!codeFormat.fontUnderline());
        QCOMPARE(codeFormat.foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);
        QVERIFY(!charIsInlineCode(editor, editor.toPlainText().size() - 1));
    }

    {
        TestEditorItem editor;
        editor.setWidth(400);
        editor.setHeight(300);
        typeText(editor, QStringLiteral("mail@example.com"));
        sendKey(editor, Qt::Key_Return);
        QVERIFY(formatAt(editor, 0).isAnchor());
        QCOMPARE(formatAt(editor, 0).anchorHref(), QStringLiteral("mailto:mail@example.com"));
        const QTextBlock secondBlock = editor.document()->findBlockByNumber(1);
        QVERIFY(secondBlock.isValid());
        const QTextCharFormat secondFormat = secondBlock.charFormat();
        QVERIFY(!secondFormat.isAnchor());
        QVERIFY(!secondFormat.fontUnderline());
        QCOMPARE(secondFormat.foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);
        QVERIFY(!editor.currentCharFormat().isAnchor());
        QVERIFY(!editor.currentCharFormat().fontUnderline());
        typeText(editor, QStringLiteral("next"));
        const int nextPosition = editor.toPlainText().indexOf(QStringLiteral("next"));
        QVERIFY(nextPosition >= 0);
        const QTextCharFormat nextFormat = formatAt(editor, nextPosition);
        QVERIFY(!nextFormat.isAnchor());
        QVERIFY(!nextFormat.fontUnderline());
        QCOMPARE(nextFormat.foreground().color(), Theme::notePalette(NoteColor::Yellow).ink);
    }
}

// Legacy: editingUrlTextUpdatesAnchorTarget HTML export/reload contract,
// editingCustomLabelKeepsTargetAndUpdatesWwwEmailTargets custom label typing.
void TestQmlEditorParity::linkEditingHtmlRoundTripParity()
{
    const QString oldUrl = QStringLiteral("https://example.com/path/1855");
    const QString newUrl = QStringLiteral("https://example.com/path/1860");
    TestEditorItem editor;
    editor.setWidth(500);
    editor.setHeight(300);
    pasteText(editor, oldUrl);
    const int suffixStart = oldUrl.indexOf(QStringLiteral("1855"));
    selectRange(editor, suffixStart, 4);
    typeText(editor, QStringLiteral("1860"));
    QCOMPARE(editor.toPlainText(), newUrl);
    for (int i = 0; i < newUrl.size(); ++i) {
        QTextCursor probe(editor.document());
        probe.setPosition(i + 1);
        QVERIFY(probe.charFormat().isAnchor());
        QCOMPARE(probe.charFormat().anchorHref(), newUrl);
        QVERIFY(probe.charFormat().fontUnderline());
    }
    const QString html = editor.noteHtml();
    QVERIFY(html.contains(QStringLiteral("href=\"https://example.com/path/1860\"")));
    QVERIFY(!html.contains(QStringLiteral("href=\"https://example.com/path/1855\"")));
    TestEditorItem reloaded;
    reloaded.loadHtml(html);
    QTextCursor reloadProbe(reloaded.document()->firstBlock());
    reloadProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QVERIFY(reloadProbe.charFormat().isAnchor());
    QCOMPARE(reloadProbe.charFormat().anchorHref(), newUrl);

    TestEditorItem labelEditor;
    labelEditor.setWidth(500);
    labelEditor.setHeight(300);
    pasteText(labelEditor, QStringLiteral("[see https://example.com](https://example.com/target)"));
    selectRange(labelEditor, 0, 3);
    typeText(labelEditor, QStringLiteral("read"));
    QCOMPARE(labelEditor.toPlainText(), QStringLiteral("read https://example.com"));
    QTextCursor labelProbe(labelEditor.document());
    labelProbe.setPosition(1);
    QVERIFY(labelProbe.charFormat().isAnchor());
    QCOMPARE(labelProbe.charFormat().anchorHref(), QStringLiteral("https://example.com/target"));

    // replacingUrlLabelWithMultilineLabelKeepsTarget (word-typed label).
    TestEditorItem wordsEditor;
    wordsEditor.setWidth(500);
    wordsEditor.setHeight(300);
    pasteText(wordsEditor, QStringLiteral("[see https://example.com](https://example.com/target)"));
    wordsEditor.selectAll();
    typeText(wordsEditor, QStringLiteral("new label"));
    QCOMPARE(wordsEditor.toPlainText(), QStringLiteral("new label"));
    for (int i = 0; i < 9; ++i) {
        const QTextCharFormat format = charFormatAt(wordsEditor, i);
        QVERIFY(format.isAnchor());
        QCOMPARE(format.anchorHref(), QStringLiteral("https://example.com/target"));
    }
}

// Legacy: ctrlFSearchHighlightsMatchesYellow (find bar widgets are QML shell,
// N/A; API, count/cycle, cursor focus, exact highlight colors via rendered
// pixels and view-mode search are verified), ctrlFSearchWorksInViewMode,
// firstViewModeClickOnBlankAreaGoesToLineOrDocumentEnd,
// ctrlETogglesInlineCode, ctrlECollapsedInInlineCodeRestoresPlainText.
void TestQmlEditorParity::findAndViewModeParity()
{
    auto countColor = [](const QImage &image, const QColor &color) {
        const QRgb target = color.rgb();
        int count = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if ((image.pixel(x, y) & 0x00ffffff) == (target & 0x00ffffff))
                    ++count;
            }
        }
        return count;
    };

    TestEditorItem editor;
    editor.setWidth(420);
    editor.setHeight(300);
    editor.setPlainText(QStringLiteral("Alpha beta ALPHA gamma alpha"));
    QSignalSpy findSpy(&editor, &NoteEditorItem::findRequested);
    QSignalSpy finishSpy(&editor, &NoteEditorItem::editFinished);
    const QString originalHtml = editor.noteHtml();
    const QString originalText = editor.toPlainText();
    const int undoSteps = editor.document()->availableUndoSteps();
    const bool modified = editor.document()->isModified();

    sendKey(editor, Qt::Key_F, Qt::ControlModifier);
    QCOMPARE(findSpy.count(), 1);
    editor.showFindBar();
    QCOMPARE(findSpy.count(), 2);

    QVERIFY(editor.findText(QStringLiteral("alpha")));
    QCOMPARE(editor.findMatchCount(), 3);
    QCOMPARE(editor.findCurrentIndex(), 0);
    QCOMPARE(editor.findCountText(), QStringLiteral("1/3"));
    QCOMPARE(editor.cursorPosition(), 0);
    const QColor currentColor(QStringLiteral("#FFD43B"));
    const QColor otherColor(QStringLiteral("#FFE58A"));
    const QImage firstHighlight = renderItem(editor, 420, 300);
    QVERIFY(countColor(firstHighlight, currentColor) > 0);
    QVERIFY(countColor(firstHighlight, otherColor) > 0);
    auto regionColorCount = [](const QImage &image, const QRectF &rect, const QColor &color) {
        const int left = std::clamp(qFloor(rect.left()) + 1, 0, image.width() - 1);
        const int right = std::clamp(qCeil(rect.right()) - 1, 0, image.width() - 1);
        const int top = std::clamp(qFloor(rect.top()) + 1, 0, image.height() - 1);
        const int bottom = std::clamp(qCeil(rect.bottom()) - 1, 0, image.height() - 1);
        const QRgb target = color.rgb() & 0x00ffffff;
        int count = 0;
        for (int y = top; y <= bottom; ++y) {
            for (int x = left; x <= right; ++x) {
                if ((image.pixel(x, y) & 0x00ffffff) == target)
                    ++count;
            }
        }
        return count;
    };
    auto matchRect = [&editor](int start, int length) {
        QTextCursor startCursor(editor.document());
        startCursor.setPosition(start);
        QTextCursor endCursor(editor.document());
        endCursor.setPosition(start + length);
        const QRectF left = editor.cursorRect(startCursor);
        const QRectF right = editor.cursorRect(endCursor);
        return QRectF(left.left(), left.top(),
                      std::max<qreal>(1.0, right.left() - left.left()), left.height());
    };
    const QRectF firstMatchRect = matchRect(0, 5);
    const QRectF secondMatchRect = matchRect(11, 5);
    QVERIFY(regionColorCount(firstHighlight, firstMatchRect, currentColor) > 0);
    QCOMPARE(regionColorCount(firstHighlight, firstMatchRect, otherColor), 0);
    QVERIFY(regionColorCount(firstHighlight, secondMatchRect, otherColor) > 0);
    QCOMPARE(regionColorCount(firstHighlight, secondMatchRect, currentColor), 0);

    QVERIFY(editor.findNext());
    QCOMPARE(editor.findCurrentIndex(), 1);
    QCOMPARE(editor.findCountText(), QStringLiteral("2/3"));
    QCOMPARE(editor.cursorPosition(), 11);
    const QImage secondHighlight = renderItem(editor, 420, 300);
    QVERIFY(regionColorCount(secondHighlight, firstMatchRect, otherColor) > 0);
    QCOMPARE(regionColorCount(secondHighlight, firstMatchRect, currentColor), 0);
    QVERIFY(regionColorCount(secondHighlight, secondMatchRect, currentColor) > 0);
    QCOMPARE(regionColorCount(secondHighlight, secondMatchRect, otherColor), 0);
    QVERIFY(editor.findPrev());
    QCOMPARE(editor.findCountText(), QStringLiteral("1/3"));
    QVERIFY(editor.findPrev());
    QCOMPARE(editor.findCountText(), QStringLiteral("3/3"));
    QCOMPARE(editor.cursorPosition(), 23);
    QVERIFY(editor.findNext());
    QCOMPARE(editor.findCountText(), QStringLiteral("1/3"));
    QCOMPARE(editor.cursorPosition(), 0);

    QVERIFY(!editor.findText(QStringLiteral("missing")));
    QCOMPARE(editor.findMatchCount(), 0);
    QCOMPARE(editor.findCountText(), QStringLiteral("无匹配"));
    const QImage noHighlight = renderItem(editor, 420, 300);
    QCOMPARE(countColor(noHighlight, currentColor), 0);
    QCOMPARE(countColor(noHighlight, otherColor), 0);

    QVERIFY(editor.findText(QStringLiteral("alpha")));
    QCOMPARE(editor.findMatchCount(), 3);
    editor.clearFind();
    QVERIFY(editor.findQuery().isEmpty());
    QCOMPARE(editor.findMatchCount(), 0);
    QCOMPARE(editor.toPlainText(), originalText);
    QCOMPARE(editor.noteHtml(), originalHtml);
    QCOMPARE(editor.document()->availableUndoSteps(), undoSteps);
    QCOMPARE(editor.document()->isModified(), modified);
    QCOMPARE(finishSpy.count(), 0);
    QVERIFY(!editor.isReadOnly());

    TestEditorItem viewFind;
    viewFind.setWidth(400);
    viewFind.setHeight(300);
    viewFind.setPlainText(QStringLiteral("Hello world hello"));
    viewFind.setEditing(false);
    QVERIFY(viewFind.findText(QStringLiteral("hello")));
    QCOMPARE(viewFind.findMatchCount(), 2);
    QVERIFY(viewFind.isReadOnly());
    viewFind.clearFind();
    QVERIFY(viewFind.isReadOnly());
    QSignalSpy viewFindSpy(&viewFind, &NoteEditorItem::findRequested);
    sendKey(viewFind, Qt::Key_F, Qt::ShiftModifier);
    QCOMPARE(viewFindSpy.count(), 0);
    QCOMPARE(viewFind.toPlainText(), QStringLiteral("Hello world hello"));

    TestEditorItem lineEditor;
    lineEditor.setWidth(400);
    lineEditor.setHeight(300);
    lineEditor.setPlainText(QStringLiteral("hello world\nsecond line"));
    lineEditor.setEditing(false);
    QObject::connect(&lineEditor, &NoteEditorItem::editRequested, &lineEditor, [&lineEditor] {
        lineEditor.setEditing(true);
    });
    const QTextBlock firstBlock = lineEditor.document()->firstBlock();
    QTextCursor firstLineProbe(firstBlock);
    firstLineProbe.movePosition(QTextCursor::EndOfBlock);
    const QRectF firstLineRect = lineEditor.cursorRect(firstLineProbe);
    const QPointF lineEndClick(380.0, firstLineRect.center().y());
    const int expectedLineEnd = lineEditor.cursorForPosition(lineEndClick).position();
    QCOMPARE(expectedLineEnd, firstBlock.position() + firstBlock.length() - 1);
    sendMouse(lineEditor, QEvent::MouseButtonPress, lineEndClick, Qt::LeftButton, Qt::LeftButton);
    sendMouse(lineEditor, QEvent::MouseButtonRelease, lineEndClick, Qt::LeftButton, Qt::NoButton);
    QVERIFY(!lineEditor.isReadOnly());
    QCOMPARE(lineEditor.cursorPosition(), expectedLineEnd);

    TestEditorItem ctrlE;
    ctrlE.setWidth(400);
    ctrlE.setHeight(300);
    ctrlE.setPlainText(QStringLiteral("hello world"));
    selectRange(ctrlE, 0, 5);
    sendKey(ctrlE, Qt::Key_E, Qt::ControlModifier);
    QVERIFY(ctrlE.currentCharFormat().fontFixedPitch());
    QVERIFY(ctrlE.currentCharFormat().fontFamilies().toStringList().value(0)
                .contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    QVERIFY(ctrlE.currentCharFormat().background().color().alpha() > 0);
    QCOMPARE(ctrlE.toPlainText(), QStringLiteral(" hello world"));
    QVERIFY(charIsInlineCode(ctrlE, 1));
    QVERIFY(!charIsInlineCode(ctrlE, 0));
    sendKey(ctrlE, Qt::Key_E, Qt::ControlModifier);
    QVERIFY(!ctrlE.currentCharFormat().fontFixedPitch());
    QCOMPARE(ctrlE.currentCharFormat().background().color().alpha(), 0);
    QCOMPARE(ctrlE.textAlignment(), Qt::AlignLeft);
    QCOMPARE(ctrlE.toPlainText(), QStringLiteral("hello world"));
    ctrlE.setEditing(false);
    const QString htmlBefore = ctrlE.noteHtml();
    sendKey(ctrlE, Qt::Key_E, Qt::ControlModifier);
    QCOMPARE(ctrlE.noteHtml(), htmlBefore);
    QVERIFY(ctrlE.isReadOnly());

    TestEditorItem collapsed;
    collapsed.setWidth(400);
    collapsed.setHeight(300);
    collapsed.setPlainText(QStringLiteral("hello world"));
    const auto toggleFirstWord = [&collapsed] {
        selectRange(collapsed, 0, 5);
        sendKey(collapsed, Qt::Key_E, Qt::ControlModifier);
    };
    const auto verifyFirstWordIsCode = [&collapsed](bool expected) {
        const int codeStart = collapsed.toPlainText().indexOf(QStringLiteral("hello"));
        QVERIFY(codeStart >= 0);
        for (int i = 0; i < 5; ++i) {
            QTextCursor probe(collapsed.document());
            probe.setPosition(codeStart + i + 1);
            const QTextCharFormat format = probe.charFormat();
            QCOMPARE(format.fontFixedPitch(), expected);
            QCOMPARE(format.background().color().alpha() > 0, expected);
        }
    };
    toggleFirstWord();
    verifyFirstWordIsCode(true);
    QCOMPARE(collapsed.toPlainText(), QStringLiteral(" hello world"));
    QVERIFY(!charIsInlineCode(collapsed, 0));
    collapsed.setCursorPosition(3);
    sendKey(collapsed, Qt::Key_E, Qt::ControlModifier);
    verifyFirstWordIsCode(false);
    QCOMPARE(collapsed.toPlainText(), QStringLiteral("hello world"));
    toggleFirstWord();
    verifyFirstWordIsCode(true);
    collapsed.setCursorPosition(6);
    sendKey(collapsed, Qt::Key_E, Qt::ControlModifier);
    verifyFirstWordIsCode(false);
    QCOMPARE(collapsed.toPlainText(), QStringLiteral("hello world"));

    // arrowKeysMoveAcrossSoftWrappedLines: Down/Up move between wrapped visual
    // lines and the caret geometry follows.
    TestEditorItem softWrap;
    softWrap.setWidth(300);
    softWrap.setHeight(300);
    softWrap.setPlainText(QString(240, QLatin1Char('a')));
    const QTextLayout *layout = softWrap.document()->firstBlock().layout();
    QVERIFY(layout);
    QVERIFY(layout->lineCount() >= 3);
    const int secondLinePosition = layout->lineAt(1).textStart() + 4;
    const int thirdLinePosition = layout->lineAt(2).textStart() + 4;
    softWrap.setCursorPosition(secondLinePosition);
    const qreal startTop = softWrap.cursorRect().top();
    sendKey(softWrap, Qt::Key_Down);
    const qreal downTop = softWrap.cursorRect().top();
    QCOMPARE(softWrap.cursorPosition(), thirdLinePosition);
    QVERIFY(downTop > startTop);
    sendKey(softWrap, Qt::Key_Up);
    QCOMPARE(softWrap.cursorPosition(), secondLinePosition);
    QVERIFY(softWrap.cursorRect().top() < downTop);

    // enterKeepsCursorVisibleInLongDocument: Enter on the last visible line
    // scrolls only by the new line and keeps the caret inside the viewport.
    TestEditorItem enterBottom;
    enterBottom.setWidth(420);
    enterBottom.setHeight(220);
    QStringList longLines;
    for (int i = 0; i < 40; ++i)
        longLines.append(QStringLiteral("Line %1 of a long note").arg(i));
    enterBottom.setPlainText(longLines.join(QLatin1Char('\n')));
    QTextCursor lastVisible = enterBottom.cursorForPosition(
        QPointF(4.0, enterBottom.height() - 2.0));
    lastVisible.movePosition(QTextCursor::EndOfBlock);
    enterBottom.setTextCursor(lastVisible);
    enterBottom.ensureCursorVisible();
    const qreal scrollBeforeBottom = enterBottom.contentY();
    const qreal lineHeight = enterBottom.cursorRect().height();
    sendKey(enterBottom, Qt::Key_Return);
    QVERIFY(enterBottom.contentY() > scrollBeforeBottom);
    QVERIFY(enterBottom.contentY() - scrollBeforeBottom <= lineHeight * 2.0);
    QVERIFY(enterBottom.cursorRect().center().y() >= 0.0);
    QVERIFY(enterBottom.cursorRect().center().y() <= enterBottom.height());

    // chromeVisibilityKeepsViewportWidthAndWrapping: content loaded while
    // chrome is hidden keeps the same width/wrapping when shown later.
    TestEditorItem lazyChrome;
    lazyChrome.setWidth(500);
    lazyChrome.setHeight(320);
    lazyChrome.setChromeVisible(false);
    QString longChinese;
    for (int i = 0; i < 30; ++i) {
        longChinese += QStringLiteral(
            "这是一个比较长的中文段落，用来验证隐藏和显示滚动条时不会改变视口宽度或重新换行。第%1段。\n")
                           .arg(i);
    }
    lazyChrome.setPlainText(longChinese);
    auto layoutSignature = [](NoteEditorItem &item) {
        QStringList signature;
        for (QTextBlock block = item.document()->firstBlock(); block.isValid();
             block = block.next()) {
            QStringList widths;
            if (block.layout()) {
                for (int i = 0; i < block.layout()->lineCount(); ++i)
                    widths.append(QString::number(block.layout()->lineAt(i).width(), 'f', 2));
            }
            signature.append(QStringLiteral("%1:%2")
                                 .arg(block.layout() ? block.layout()->lineCount() : 0)
                                 .arg(widths.join(QLatin1Char(','))));
        }
        return signature;
    };
    const QStringList hiddenLayout = layoutSignature(lazyChrome);
    lazyChrome.setChromeVisible(true);
    QCOMPARE(layoutSignature(lazyChrome), hiddenLayout);
    QVERIFY(lazyChrome.maxContentY() > 0.0);
}

// Legacy: bundledFontsRegisterAndProvideCjkFallback,
// cjkFallbackMatchesLatinLineMetrics, defaultFontFallsBackAndNoteOverrideWins,
// defaultFontReachesLoadedCharacterFormats, defaultFontKeepsCodeRunsMonospaced,
// repeatedFontFamilyDoesNotAddUndoSteps.
void TestQmlEditorParity::themeFontsAndFallbackParity()
{
    QVERIFY(Theme::ensureFontsLoaded());
    QVERIFY(Theme::ensureFontsLoaded());
    QCOMPARE(Theme::defaultFontFamily(), QStringLiteral("JetBrains Mono"));
    QCOMPARE(Theme::builtinFontDisplayName(), QStringLiteral("JetBrains Mono（内置）"));
#ifdef Q_OS_WIN
    const QStringList expectedFamilies = {
        QStringLiteral("JetBrains Mono"), QStringLiteral("Microsoft YaHei UI"),
        QStringLiteral("Microsoft YaHei"), QStringLiteral("SimHei"),
    };
#else
    const QStringList expectedFamilies = {
        QStringLiteral("JetBrains Mono"), QStringLiteral("WenQuanYi Micro Hei"),
        QStringLiteral("Source Han Sans SC"), QStringLiteral("Noto Sans CJK SC"),
    };
#endif
    QCOMPARE(Theme::defaultFontFamilies(), expectedFamilies);
    const QStringList families = QFontDatabase::families();
    QVERIFY(families.contains(QStringLiteral("JetBrains Mono")));
    const QStringList styles = QFontDatabase::styles(QStringLiteral("JetBrains Mono"));
    QVERIFY(styles.contains(QStringLiteral("Regular"), Qt::CaseInsensitive));
    QVERIFY(styles.contains(QStringLiteral("Bold"), Qt::CaseInsensitive));
    QVERIFY(styles.contains(QStringLiteral("Italic"), Qt::CaseInsensitive));
    QVERIFY(styles.contains(QStringLiteral("Bold Italic"), Qt::CaseInsensitive));

    const QFont font = Theme::editorFont(13);
    QCOMPARE(font.families(), Theme::defaultFontFamilies());
    QCOMPARE(QFontInfo(font).family(), QStringLiteral("JetBrains Mono"));
    int availableFallbacks = 0;
    for (const QString &family : Theme::defaultFontFamilies().mid(1)) {
        if (families.contains(family))
            ++availableFallbacks;
    }
    QVERIFY(QFontMetricsF(font).horizontalAdvance(QStringLiteral("你好 DNote")) > 0);
    if (availableFallbacks > 0) {
        QTextLayout layout(QStringLiteral("A你"), font);
        layout.beginLayout();
        QTextLine line = layout.createLine();
        QVERIFY(line.isValid());
        line.setLineWidth(200);
        layout.endLayout();
        const QList<QGlyphRun> runs = line.glyphRuns();
        QVERIFY(runs.size() >= 2);
        bool usedFallback = false;
        for (const QGlyphRun &run : runs) {
            QVERIFY(!run.glyphIndexes().isEmpty());
            if (run.rawFont().familyName() != Theme::defaultFontFamily())
                usedFallback = true;
        }
        QVERIFY(usedFallback);
    } else {
        QWARN("No CJK fallback font installed; skipping glyph fallback assertion");
    }

    TestEditorItem editor;
    QCOMPARE(editor.document()->defaultFont().families(), Theme::defaultFontFamilies());
    editor.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    QCOMPARE(editor.document()->defaultFont().families(),
             Theme::fontFamiliesFor(QStringLiteral("DejaVu Sans")));
    QCOMPARE(editor.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
    editor.setBaseFontPointSize(16);
    QCOMPARE(editor.document()->defaultFont().families(),
             Theme::fontFamiliesFor(QStringLiteral("DejaVu Sans")));
    QVERIFY(Theme::codeFontFamilies().first().contains(QStringLiteral("Mono")));

    TestEditorItem source;
    source.setPlainText(QStringLiteral("hello"));
    source.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    TestEditorItem loaded;
    loaded.loadHtml(source.noteHtml());
    loaded.setDefaultFontFamily(QStringLiteral("Noto Sans"));
    QTextCursor probe(loaded.document());
    probe.setPosition(1);
    QCOMPARE(probe.charFormat().fontFamilies().toStringList(),
             Theme::fontFamiliesFor(QStringLiteral("Noto Sans")));

    TestEditorItem codeSource;
    codeSource.setPlainText(QStringLiteral("code"));
    codeSource.toggleCodeBlock();
    TestEditorItem codeLoaded;
    codeLoaded.loadHtml(codeSource.noteHtml());
    codeLoaded.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
    QTextCursor codeProbe(codeLoaded.document());
    codeProbe.setPosition(1);
    const QStringList codeFamilies = codeProbe.charFormat().fontFamilies().toStringList();
    QVERIFY(!codeFamilies.isEmpty());
    QVERIFY(codeFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    QVERIFY(codeFamilies.first() != QStringLiteral("DejaVu Sans"));

    TestEditorItem inlineSource;
    inlineSource.setPlainText(QStringLiteral("a code b"));
    selectRange(inlineSource, 2, 4);
    inlineSource.toggleInlineCode();
    QVERIFY(inlineSource.currentCharFormat().fontFixedPitch());
    TestEditorItem inlineLoaded;
    inlineLoaded.loadHtml(inlineSource.noteHtml());
    inlineLoaded.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
    QTextCursor inlineProbe(inlineLoaded.document());
    inlineProbe.setPosition(3);
    const QStringList inlineFamilies = inlineProbe.charFormat().fontFamilies().toStringList();
    QVERIFY(!inlineFamilies.isEmpty());
    QVERIFY(inlineFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    QVERIFY(inlineFamilies.first() != QStringLiteral("DejaVu Sans"));
    QVERIFY(inlineProbe.charFormat().background().color().alpha() > 0);

    TestEditorItem highlightSource;
    highlightSource.setPlainText(QStringLiteral("hello"));
    highlightSource.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    TestEditorItem highlighted;
    highlighted.loadHtml(highlightSource.noteHtml());
    highlighted.selectAll();
    highlighted.setHighlight(QColor(QStringLiteral("#FFE58A")));
    highlighted.setDefaultFontFamily(QStringLiteral("Noto Sans"));
    QTextCursor highlightProbe(highlighted.document());
    highlightProbe.setPosition(1);
    QCOMPARE(highlightProbe.charFormat().fontFamilies().toStringList().value(0),
             QStringLiteral("Noto Sans"));
    QCOMPARE(highlightProbe.charFormat().background().color(), QColor(QStringLiteral("#FFE58A")));

    TestEditorItem highlightCode;
    highlightCode.setPlainText(QStringLiteral("hello"));
    highlightCode.selectAll();
    highlightCode.setHighlight(QColor(QStringLiteral("#FFE58A")));
    QVERIFY(highlightCode.currentCharFormat().background().color().alpha() > 32);
    highlightCode.toggleInlineCode();
    QVERIFY(highlightCode.currentCharFormat().fontFixedPitch());
    QVERIFY(highlightCode.currentCharFormat().fontFamilies().toStringList().first()
                .contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    QVERIFY(highlightCode.currentCharFormat().background().color().alpha() <= 32);
    highlightCode.toggleInlineCode();
    QVERIFY(!highlightCode.currentCharFormat().fontFixedPitch());

    TestEditorItem codeHighlightSource;
    codeHighlightSource.setPlainText(QStringLiteral("a code b"));
    selectRange(codeHighlightSource, 2, 4);
    codeHighlightSource.toggleInlineCode();
    selectRange(codeHighlightSource, 2, 4);
    codeHighlightSource.setHighlight(QColor(QStringLiteral("#FFE58A")));
    TestEditorItem codeHighlightLoaded;
    codeHighlightLoaded.loadHtml(codeHighlightSource.noteHtml());
    codeHighlightLoaded.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
    QTextCursor codeHighlightProbe(codeHighlightLoaded.document());
    codeHighlightProbe.setPosition(3);
    const QStringList codeHighlightFamilies =
        codeHighlightProbe.charFormat().fontFamilies().toStringList();
    QVERIFY(!codeHighlightFamilies.isEmpty());
    QVERIFY(codeHighlightFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));
    QVERIFY(codeHighlightFamilies.first() != QStringLiteral("DejaVu Sans"));

    TestEditorItem defaultFallback;
    defaultFallback.setDefaultFontFamily(QStringLiteral("DejaVu Sans"));
    QCOMPARE(defaultFallback.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
    defaultFallback.setNoteFontFamily(QStringLiteral("Noto Sans"));
    QCOMPARE(defaultFallback.document()->defaultFont().family(), QStringLiteral("Noto Sans"));
    defaultFallback.setBaseFontPointSize(16);
    QCOMPARE(defaultFallback.document()->defaultFont().family(), QStringLiteral("Noto Sans"));
    defaultFallback.setNoteFontFamily(QString());
    QCOMPARE(defaultFallback.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));

    TestEditorItem codeDefault;
    codeDefault.setPlainText(QStringLiteral("code"));
    codeDefault.selectAll();
    codeDefault.toggleCodeBlock();
    codeDefault.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    QTextCursor codeDefaultProbe(codeDefault.document());
    codeDefaultProbe.setPosition(1);
    const QStringList codeDefaultFamilies =
        codeDefaultProbe.charFormat().fontFamilies().toStringList();
    QVERIFY(!codeDefaultFamilies.isEmpty());
    QVERIFY(codeDefaultFamilies.first().contains(QStringLiteral("Mono"), Qt::CaseInsensitive));

    TestEditorItem repeated;
    repeated.setPlainText(QStringLiteral("abc"));
    const int before = repeated.document()->availableUndoSteps();
    repeated.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    QCOMPARE(repeated.document()->availableUndoSteps(), before);
    QCOMPARE(repeated.document()->defaultFont().family(), QStringLiteral("DejaVu Sans"));
    repeated.setBaseFontPointSize(16);
    const int afterSize = repeated.document()->availableUndoSteps();
    repeated.setNoteFontFamily(QStringLiteral("DejaVu Sans"));
    QCOMPARE(repeated.document()->availableUndoSteps(), afterSize);

    auto checkBlocks = [](TestEditorItem &item, int expectedBlocks) {
        QCOMPARE(item.document()->blockCount(), expectedBlocks);
        const QTextBlock first = item.document()->firstBlock();
        QVERIFY(first.layout());
        const QTextLine reference = first.layout()->lineAt(0);
        QVERIFY(reference.isValid());
        for (int i = 0; i < expectedBlocks; ++i) {
            const QTextBlock block = item.document()->findBlockByNumber(i);
            QVERIFY(block.isValid());
            QVERIFY(block.textList());
            QVERIFY(block.layout());
            const QTextLine line = block.layout()->lineAt(0);
            QVERIFY(line.isValid());
            QCOMPARE(line.height(), reference.height());
            QCOMPARE(line.ascent(), reference.ascent());
            QCOMPARE(line.descent(), reference.descent());
            QCOMPARE(line.y(), reference.y());
            const QRectF cursor = item.cursorRect(QTextCursor(block));
            QCOMPARE(qRound(cursor.height()), qRound(reference.height()));
        }
    };
    TestEditorItem ordered;
    ordered.setWidth(800);
    ordered.setHeight(400);
    pasteText(ordered, QStringLiteral(
        "1. abcdefg\n"
        "2. 中文展示\n"
        "3. https://github.com/linuxdeepin/treeland/pull/1859 中文说明\n"
        "4. zhong'wen'zhan'shi"));
    checkBlocks(ordered, 4);
    const QTextLine reference = ordered.document()->firstBlock().layout()->lineAt(0);
    QVERIFY(reference.height() <= 20.5);
    QVERIFY(reference.ascent() <= 15.5);

    TestEditorItem bullet;
    bullet.setWidth(500);
    bullet.setHeight(400);
    pasteText(bullet, QStringLiteral("- aasdb\n- 中文展示\n- 链接说明"));
    checkBlocks(bullet, 3);
}

// Legacy: lineHeightsApplyToBodyHeadingsAndCodeAndSurviveRoundTrip,
// lineHeightsFollowBlockConversionsAndNewBlocks,
// lineHeightsApplyToTablesImagesAndMarkdownBlocks,
// pastedBlocksGetStandardLineHeightsInOneUndoStep,
// yuqueTypographyAndBlockSpacing, yuqueListsTodosQuoteInlineCodeAndRule,
// yuqueCodeBlockAndTableStyling, foldAndUnfoldRenormalizeSpacing.
void TestQmlEditorParity::lineHeightAndYuqueParity()
{
    TestEditorItem editor;
    QCOMPARE(minimumLineHeight(editor.document()->firstBlock()), 26.1);
    editor.setPlainText(QStringLiteral("body\nheading\ncode"));
    QCOMPARE(editor.document()->blockCount(), 3);
    for (QTextBlock block = editor.document()->firstBlock(); block.isValid(); block = block.next())
        QCOMPARE(minimumLineHeight(block), 26.1);
    moveCursorToBlock(editor, 1);
    editor.setHeadingLevel(2);
    moveCursorToBlock(editor, 2);
    editor.toggleCodeBlock();
    QCOMPARE(minimumLineHeight(editor.document()->findBlockByNumber(0)), 26.1);
    QCOMPARE(minimumLineHeight(editor.document()->findBlockByNumber(1)), 34.0);
    QCOMPARE(minimumLineHeight(editor.document()->findBlockByNumber(2)), 20.3);
    TestEditorItem restored;
    restored.loadHtml(editor.noteHtml());
    QVERIFY(restored.document()->blockCount() >= 3);
    QCOMPARE(minimumLineHeight(restored.document()->findBlockByNumber(0)), 26.1);
    QCOMPARE(minimumLineHeight(restored.document()->findBlockByNumber(1)), 34.0);
    QCOMPARE(minimumLineHeight(restored.document()->findBlockByNumber(2)), 20.3);
    QCOMPARE(restored.document()->availableUndoSteps(), 0);
    QCOMPARE(restored.document()->isModified(), false);
    TestEditorItem legacy;
    legacy.loadHtml(QStringLiteral("<p>old</p><h1>title</h1>"));
    QCOMPARE(minimumLineHeight(legacy.document()->findBlockByNumber(0)), 26.1);
    QCOMPARE(minimumLineHeight(legacy.document()->findBlockByNumber(1)), 38.0);
    QCOMPARE(legacy.document()->availableUndoSteps(), 0);
    QCOMPARE(legacy.document()->isModified(), false);
    TestEditorItem empty;
    empty.loadHtml(QString());
    QCOMPARE(minimumLineHeight(empty.document()->firstBlock()), 26.1);
    QCOMPARE(empty.document()->availableUndoSteps(), 0);
    QCOMPARE(empty.document()->isModified(), false);

    TestEditorItem conversions;
    conversions.setPlainText(QStringLiteral("one\ntwo\nthree"));
    moveCursorToBlock(conversions, 0);
    conversions.toggleCodeBlock();
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 20.3);
    conversions.clearFormatting();
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 26.1);
    moveCursorToBlock(conversions, 1);
    conversions.toggleBulletList();
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 26.1);
    conversions.toggleBulletList();
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 26.1);
    conversions.toggleTodo();
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 26.1);
    conversions.toggleQuote();
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 26.1);
    moveCursorToBlock(conversions, 2);
    conversions.setHeadingLevel(1);
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 38.0);
    conversions.setHeadingLevel(0);
    QCOMPARE(minimumLineHeight(conversions.textCursor().block()), 26.1);

    TestEditorItem headingEnter;
    headingEnter.setPlainText(QStringLiteral("title"));
    headingEnter.setCursorPosition(5);
    headingEnter.setHeadingLevel(1);
    QCOMPARE(minimumLineHeight(headingEnter.textCursor().block()), 38.0);
    sendKey(headingEnter, Qt::Key_Return);
    QCOMPARE(headingEnter.document()->blockCount(), 2);
    QCOMPARE(minimumLineHeight(headingEnter.document()->findBlockByNumber(0)), 38.0);
    QCOMPARE(minimumLineHeight(headingEnter.document()->findBlockByNumber(1)), 26.1);

    TestEditorItem codeEnter;
    codeEnter.setPlainText(QStringLiteral("code"));
    codeEnter.setCursorPosition(4);
    codeEnter.toggleCodeBlock();
    QCOMPARE(minimumLineHeight(codeEnter.textCursor().block()), 20.3);
    sendKey(codeEnter, Qt::Key_Return);
    QCOMPARE(codeEnter.document()->blockCount(), 2);
    QCOMPARE(minimumLineHeight(codeEnter.document()->findBlockByNumber(0)), 20.3);
    QCOMPARE(minimumLineHeight(codeEnter.document()->findBlockByNumber(1)), 26.1);

    TestEditorItem codeExit;
    codeExit.setPlainText(QStringLiteral("code"));
    codeExit.setCursorPosition(4);
    codeExit.toggleCodeBlock();
    sendKey(codeExit, Qt::Key_Return, Qt::ControlModifier);
    QCOMPARE(codeExit.document()->blockCount(), 2);
    QCOMPARE(minimumLineHeight(codeExit.document()->findBlockByNumber(1)), 26.1);

    TestEditorItem headingExit;
    headingExit.setPlainText(QStringLiteral("title"));
    headingExit.setHeadingLevel(2);
    headingExit.setCursorPosition(0);
    sendKey(headingExit, Qt::Key_Backspace);
    QCOMPARE(headingExit.headingLevel(), 0);
    QCOMPARE(minimumLineHeight(headingExit.document()->firstBlock()), 26.1);

    TestEditorItem cleared;
    cleared.setPlainText(QStringLiteral("☐ task"));
    cleared.setCursorPosition(0);
    sendKey(cleared, Qt::Key_Tab);
    sendKey(cleared, Qt::Key_Tab);
    QVERIFY(cleared.textCursor().blockFormat().leftMargin() > 0);
    cleared.selectAll();
    sendKey(cleared, Qt::Key_Delete);
    QVERIFY(cleared.document()->isEmpty());
    QCOMPARE(cleared.textCursor().blockFormat().leftMargin(), 0.0);
    QCOMPARE(minimumLineHeight(cleared.document()->firstBlock()), 26.1);

    TestEditorItem tableEditor;
    tableEditor.insertTable(2, 2);
    QTextTable *table = findTable(tableEditor);
    QVERIFY(table);
    for (int row = 0; row < table->rows(); ++row) {
        for (int column = 0; column < table->columns(); ++column) {
            const QTextBlock block = table->cellAt(row, column).firstCursorPosition().block();
            QCOMPARE(minimumLineHeight(block), 26.1);
        }
    }
    tableEditor.addTableRowAfter();
    tableEditor.addTableColumnAfter();
    QCOMPARE(table->rows(), 3);
    QCOMPARE(table->columns(), 3);
    for (int row = 0; row < table->rows(); ++row) {
        for (int column = 0; column < table->columns(); ++column) {
            const QTextBlock block = table->cellAt(row, column).firstCursorPosition().block();
            QCOMPARE(minimumLineHeight(block), 26.1);
        }
    }
    TestEditorItem restoredTable;
    restoredTable.loadHtml(tableEditor.noteHtml());
    QTextTable *restoredTablePtr = findTable(restoredTable);
    QVERIFY(restoredTablePtr);
    for (int row = 0; row < restoredTablePtr->rows(); ++row) {
        for (int column = 0; column < restoredTablePtr->columns(); ++column) {
            const QTextBlock block =
                restoredTablePtr->cellAt(row, column).firstCursorPosition().block();
            QCOMPARE(minimumLineHeight(block), 26.1);
        }
    }

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = directory.path() + QStringLiteral("/image.png");
    QImage image(40, 20, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path));
    TestEditorItem imageEditor;
    imageEditor.setWidth(400);
    imageEditor.setHeight(300);
    QVERIFY(imageEditor.insertImagePath(path));
    for (QTextBlock block = imageEditor.document()->firstBlock(); block.isValid(); block = block.next())
        QCOMPARE(minimumLineHeight(block), 26.1);

    TestEditorItem markdown;
    markdown.setWidth(500);
    markdown.setHeight(400);
    pasteText(markdown, QStringLiteral(
        "# 标题\n正文\n- 列表\n> 引用\n```\ncode\n```\n"
        "| A | B |\n| --- | --- |\n| 1 | 2 |"));
    QVERIFY(markdown.document()->blockCount() >= 8);
    QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(0)), 38.0);
    QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(1)), 26.1);
    QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(2)), 26.1);
    QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(3)), 26.1);
    QCOMPARE(minimumLineHeight(markdown.document()->findBlockByNumber(4)), 20.3);
    QTextTable *markdownTable = findTable(markdown);
    QVERIFY(markdownTable);
    QCOMPARE(minimumLineHeight(markdownTable->cellAt(0, 0).firstCursorPosition().block()), 26.1);
    QCOMPARE(minimumLineHeight(markdownTable->cellAt(1, 0).firstCursorPosition().block()), 26.1);

    TestEditorItem richEditor;
    richEditor.setWidth(500);
    richEditor.setHeight(400);
    pasteRich(richEditor,
              QStringLiteral("<h2>heading</h2>"
                             "<p style=\"line-height:300%\">body</p>"
                             "<p style=\"background-color:rgba(0,0,0,0.06)\">code</p>"),
              QStringLiteral("heading\nbody\ncode"));
    const QTextBlock headingBlock = blockWithText(richEditor, QStringLiteral("heading"));
    const QTextBlock bodyBlock = blockWithText(richEditor, QStringLiteral("body"));
    const QTextBlock codeBlock = blockWithText(richEditor, QStringLiteral("code"));
    QVERIFY(headingBlock.isValid());
    QVERIFY(bodyBlock.isValid());
    QVERIFY(codeBlock.isValid());
    QCOMPARE(minimumLineHeight(headingBlock), 34.0);
    QCOMPARE(minimumLineHeight(bodyBlock), 26.1);
    QCOMPARE(minimumLineHeight(codeBlock), 20.3);
    QVERIFY(richEditor.document()->availableUndoSteps() > 0);
    richEditor.undo();
    QVERIFY(richEditor.toPlainText().isEmpty());

    TestEditorItem plainEditor;
    plainEditor.setWidth(500);
    plainEditor.setHeight(400);
    pasteText(plainEditor, QStringLiteral("plain one\nplain two"));
    QCOMPARE(plainEditor.document()->blockCount(), 2);
    QCOMPARE(minimumLineHeight(plainEditor.document()->findBlockByNumber(0)), 26.1);
    QCOMPARE(minimumLineHeight(plainEditor.document()->findBlockByNumber(1)), 26.1);
    QVERIFY(plainEditor.document()->availableUndoSteps() > 0);
    plainEditor.undo();
    QVERIFY(plainEditor.toPlainText().isEmpty());

    TestEditorItem typography;
    typography.setPlainText(QStringLiteral("Title\nSub\nSection\nBody one\nBody two"));
    moveCursorToBlock(typography, 0);
    typography.setHeadingLevel(1);
    moveCursorToBlock(typography, 1);
    typography.setHeadingLevel(2);
    moveCursorToBlock(typography, 2);
    typography.setHeadingLevel(3);
    QCOMPARE(typography.document()->defaultFont().pointSizeF(), 11.0);
    const QTextBlock h1 = typography.document()->findBlockByNumber(0);
    const QTextBlock h2 = typography.document()->findBlockByNumber(1);
    const QTextBlock h3 = typography.document()->findBlockByNumber(2);
    const QTextBlock body1 = typography.document()->findBlockByNumber(3);
    const QTextBlock body2 = typography.document()->findBlockByNumber(4);
    auto blockFont = [](const QTextBlock &block) {
        QTextCursor probe(block);
        probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        return probe.charFormat();
    };
    QCOMPARE(blockFont(h1).fontPointSize(), 21.0);
    QCOMPARE(blockFont(h2).fontPointSize(), 18.0);
    QCOMPARE(blockFont(h3).fontPointSize(), 15.0);
    QCOMPARE(minimumLineHeight(h1), 38.0);
    QCOMPARE(minimumLineHeight(h2), 34.0);
    QCOMPARE(minimumLineHeight(h3), 30.0);
    QCOMPARE(minimumLineHeight(body1), 26.1);
    QCOMPARE(h1.blockFormat().bottomMargin(), 0.0);
    QCOMPARE(h2.blockFormat().topMargin(), 34.0);
    QCOMPARE(h3.blockFormat().topMargin(), 30.0);
    QCOMPARE(body1.blockFormat().topMargin(), 15.0);
    QCOMPARE(body2.blockFormat().topMargin(), 7.83);

    TestEditorItem todoQuote;
    todoQuote.setWidth(400);
    todoQuote.setHeight(500);
    QCOMPARE(todoQuote.document()->indentWidth(), 30.0);
    todoQuote.setPlainText(QStringLiteral("☐ task\n☐ done"));
    QTextBlock first = todoQuote.document()->findBlockByNumber(0);
    QCOMPARE(first.blockFormat().leftMargin(), 12.0);
    QCOMPARE(todoQuote.document()->findBlockByNumber(1).blockFormat().topMargin(), 3.915);
    QTextCursor glyphProbe(first);
    glyphProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(glyphProbe.charFormat().foreground().color().alpha(), 0);
    const QRectF line = todoQuote.cursorRect(QTextCursor(first));
    const QPointF checkPoint(line.left() + 5, line.center().y());
    sendMouse(todoQuote, QEvent::MouseButtonPress, checkPoint, Qt::LeftButton, Qt::LeftButton);
    QVERIFY(todoQuote.document()->findBlockByNumber(0).text().startsWith(QStringLiteral("☑ ")));
    QTextCursor bodyProbe(todoQuote.document()->findBlockByNumber(0));
    bodyProbe.setPosition(first.position() + 2);
    QVERIFY(!bodyProbe.charFormat().fontStrikeOut());
    QCOMPARE(bodyProbe.charFormat().foreground().color(),
             Theme::notePalette(NoteColor::Yellow).ink);

    TestEditorItem quoteEditor;
    quoteEditor.setPlainText(QStringLiteral("> quote"));
    quoteEditor.selectAll();
    quoteEditor.toggleQuote();
    QCOMPARE(quoteEditor.document()->firstBlock().blockFormat().leftMargin(), 10.0);
    QCOMPARE(quoteEditor.document()->firstBlock().blockFormat().topMargin(), 10.0);
    QTextCursor quoteProbe(quoteEditor.document()->firstBlock());
    quoteProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(quoteProbe.charFormat().foreground().color(),
             Theme::notePalette(NoteColor::Yellow).ink);

    TestEditorItem inlineEditor;
    inlineEditor.setPlainText(QStringLiteral("code"));
    inlineEditor.selectAll();
    inlineEditor.toggleInlineCode();
    const QTextCharFormat inlineFormat = inlineEditor.currentCharFormat();
    QCOMPARE(inlineFormat.fontPointSize(), 11.0);
    QVERIFY(inlineFormat.fontFixedPitch());
    QCOMPARE(inlineFormat.background().color().alpha(), 1);

    TestEditorItem ruleEditor;
    ruleEditor.setPlainText(QStringLiteral("before\n---\nafter"));
    moveCursorToBlock(ruleEditor, 1);
    ruleEditor.insertHorizontalRule();
    QTextBlock rule;
    for (QTextBlock block = ruleEditor.document()->firstBlock(); block.isValid(); block = block.next()) {
        if (block.text() == NoteEditorMetrics::horizontalRuleText())
            rule = block;
    }
    QVERIFY(rule.isValid());
    QCOMPARE(minimumLineHeight(rule), 31.0);
    QTextCursor ruleProbe(rule);
    ruleProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(ruleProbe.charFormat().foreground().color().alpha(), 0);

    TestEditorItem codeStyle;
    codeStyle.setWidth(500);
    codeStyle.setHeight(500);
    pasteText(codeStyle, QStringLiteral("```\nline1\nline2\n```"));
    QCOMPARE(codeStyle.document()->blockCount(), 2);
    for (int i = 0; i < 2; ++i) {
        const QTextBlock block = codeStyle.document()->findBlockByNumber(i);
        QCOMPARE(block.blockFormat().leftMargin(), 48.0);
        QCOMPARE(block.blockFormat().rightMargin(), 0.0);
        QCOMPARE(block.blockFormat().background().color().alpha(), 1);
        QCOMPARE(minimumLineHeight(block), 20.3);
        QTextCursor probe(block);
        probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        QCOMPARE(probe.charFormat().fontPointSize(), 10.5);
        QVERIFY(probe.charFormat().fontFixedPitch());
    }
    QCOMPARE(codeStyle.document()->findBlockByNumber(0).blockFormat().topMargin(), 11.0);
    QCOMPARE(codeStyle.document()->findBlockByNumber(1).blockFormat().bottomMargin(), 9.0);

    TestEditorItem tableStyle;
    tableStyle.insertTable(2, 2);
    QTextTable *styledTable = findTable(tableStyle);
    QVERIFY(styledTable);
    const QTextTableFormat tableFormat = styledTable->format().toTableFormat();
    QVERIFY(tableFormat.borderCollapse());
    QCOMPARE(tableFormat.cellPadding(), 0.0);
    QCOMPARE(tableFormat.topMargin(), 7.83);
    QCOMPARE(tableFormat.bottomMargin(), 0.0);
    const QTextTableCellFormat cellFormat =
        styledTable->cellAt(0, 0).format().toTableCellFormat();
    QCOMPARE(cellFormat.topPadding(), 5.0);
    QCOMPARE(cellFormat.bottomPadding(), 5.0);
    QCOMPARE(cellFormat.leftPadding(), 8.0);
    QCOMPARE(cellFormat.rightPadding(), 8.0);
    QCOMPARE(cellFormat.topBorder(), 1.0);
    QVERIFY(cellFormat.background().style() == Qt::NoBrush
            || cellFormat.background().color().alpha() == 0);
    const QTextBlock cellBlock = styledTable->cellAt(0, 0).firstCursorPosition().block();
    QCOMPARE(cellBlock.blockFormat().topMargin(), 0.0);
    QCOMPARE(minimumLineHeight(cellBlock), 26.1);

    TestEditorItem fold;
    fold.setWidth(400);
    fold.setHeight(400);
    fold.setPlainText(QStringLiteral("☐ parent\nHeading\nbody"));
    moveCursorToBlock(fold, 1);
    fold.setHeadingLevel(2);
    QTextCursor childCursor(fold.document()->findBlockByNumber(1));
    QTextBlockFormat childFormat = childCursor.blockFormat();
    childFormat.setLeftMargin(42.0);
    childCursor.setBlockFormat(childFormat);
    moveCursorToBlock(fold, 0);
    QCOMPARE(fold.document()->findBlockByNumber(2).blockFormat().topMargin(), 17.0);
    sendKey(fold, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(!fold.document()->findBlockByNumber(1).isVisible());
    QCOMPARE(fold.document()->findBlockByNumber(2).blockFormat().topMargin(), 3.915);
    sendKey(fold, Qt::Key_Period, Qt::ControlModifier);
    QVERIFY(fold.document()->findBlockByNumber(1).isVisible());
    QCOMPARE(fold.document()->findBlockByNumber(1).blockFormat().topMargin(), 34.0);
    QCOMPARE(fold.document()->findBlockByNumber(2).blockFormat().topMargin(), 17.0);
}

// Legacy: legacyLayoutMigratesFontsAndBlocks,
// legacyColoredQuoteAndTableHeaderMigrate,
// monospaceBodyFontIsNotMistakenForInlineCode,
// layoutNormalizationStaysInOneUndoStep,
// replacingStructuredTextRenormalizesLayout,
// tablePaletteRefreshDoesNotAddUndoOnLoad.
void TestQmlEditorParity::legacyLayoutAndNormalizationParity()
{
    TestEditorItem legacy;
    legacy.setLegacyLayout(true);
    legacy.loadHtml(QStringLiteral(
        "<p><span style=\"font-size:13pt\">body</span></p>"
        "<h1><span style=\"font-size:19pt\">title</span></h1>"
        "<p style=\"margin-left:16px\">quote</p>"
        "<p style=\"margin-left:60px\">☐ task</p>"
        "<p style=\"background-color:rgba(0,0,0,0.06)\"><span style=\"font-size:11.5pt\">code</span></p>"));
    QCOMPARE(legacy.document()->blockCount(), 5);
    QTextCursor body(legacy.document()->findBlockByNumber(0));
    body.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(body.charFormat().fontPointSize(), 11.0);
    QCOMPARE(legacy.document()->findBlockByNumber(1).blockFormat().leftMargin(), 0.0);
    QTextCursor heading(legacy.document()->findBlockByNumber(1));
    heading.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(heading.charFormat().fontPointSize(), 21.0);
    QCOMPARE(legacy.document()->findBlockByNumber(2).blockFormat().leftMargin(), 10.0);
    QCOMPARE(legacy.todoLevel(legacy.document()->findBlockByNumber(3)), 2);
    const QTextBlock code = legacy.document()->findBlockByNumber(4);
    QVERIFY(code.blockFormat().boolProperty(NoteEditorMetrics::CodeBlockProperty));
    QTextCursor codeProbe(code);
    codeProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(codeProbe.charFormat().fontPointSize(), 10.5);
    QVERIFY(codeProbe.charFormat().fontFixedPitch());

    const Theme::NotePalette blue = Theme::notePalette(NoteColor::Blue);
    TestEditorItem quoteEditor;
    quoteEditor.setNoteColor(NoteColor::Blue);
    quoteEditor.setLegacyLayout(true);
    quoteEditor.loadHtml(QStringLiteral(
        "<p style=\"margin-left:16px; color:%1\">quote</p>").arg(blue.secondary.name()));
    QTextCursor quoteProbe(quoteEditor.document()->firstBlock());
    quoteProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(quoteProbe.charFormat().foreground().color(), blue.ink);

    TestEditorItem sourceTable;
    sourceTable.insertTable(2, 2);
    QTextTable *source = findTable(sourceTable);
    QVERIFY(source);
    QTextCursor headerCell = source->cellAt(0, 0).firstCursorPosition();
    headerCell.insertText(QStringLiteral("head"));
    QTextCursor headerSelection(headerCell.block());
    headerSelection.select(QTextCursor::BlockUnderCursor);
    QTextCharFormat bold;
    bold.setFontWeight(QFont::Bold);
    headerSelection.mergeCharFormat(bold);
    QTextTableCellFormat oldCellFormat = source->cellAt(0, 0).format().toTableCellFormat();
    oldCellFormat.setBackground(QColor(QStringLiteral("#DDDDDD")));
    source->cellAt(0, 0).setFormat(oldCellFormat);
    QString html = sourceTable.noteHtml();
    QVERIFY(html.contains(QStringLiteral("dddddd"), Qt::CaseInsensitive));
    TestEditorItem migratedTable;
    migratedTable.setLegacyLayout(true);
    migratedTable.loadHtml(html);
    QTextTable *migrated = findTable(migratedTable);
    QVERIFY(migrated);
    const QTextBlock migratedCellBlock = migrated->cellAt(0, 0).firstCursorPosition().block();
    for (int position = migratedCellBlock.position();
         position < migratedCellBlock.position() + migratedCellBlock.length() - 1; ++position) {
        QTextCursor ch(migratedCellBlock);
        ch.setPosition(position + 1);
        QCOMPARE(ch.charFormat().fontWeight(), int(QFont::Normal));
    }
    const QBrush cellBackground = migrated->cellAt(0, 0).format().background();
    QVERIFY(cellBackground.style() == Qt::NoBrush || cellBackground.color().alpha() == 0);

    TestEditorItem monoSource;
    monoSource.setNoteFontFamily(QStringLiteral("DejaVu Sans Mono"));
    monoSource.setPlainText(QStringLiteral("hello"));
    TestEditorItem monoLoaded;
    monoLoaded.loadHtml(monoSource.noteHtml());
    QTextCursor monoProbe(monoLoaded.document());
    monoProbe.setPosition(2);
    QVERIFY(!monoProbe.charFormat().fontFixedPitch());
    QVERIFY(!hasVisibleBackgroundForTest(monoProbe.charFormat().background()));
    monoLoaded.selectAll();
    monoLoaded.toggleInlineCode();
    QVERIFY(monoLoaded.currentCharFormat().fontFixedPitch());
    QCOMPARE(monoLoaded.currentCharFormat().background().color().alpha(), 1);
    QCOMPARE(monoLoaded.currentCharFormat().fontFamilies().toStringList(),
             Theme::codeFontFamilies());
    TestEditorItem monoLegacy;
    monoLegacy.setLegacyLayout(true);
    monoLegacy.loadHtml(QStringLiteral(
        "<p><span style=\"font-family:'DejaVu Sans Mono'; font-size:13pt\">body</span></p>"));
    QTextCursor monoLegacyProbe(monoLegacy.document()->firstBlock());
    monoLegacyProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(monoLegacyProbe.charFormat().fontPointSize(), 11.0);
    QVERIFY(!monoLegacyProbe.charFormat().fontFixedPitch());
    QVERIFY(monoLegacyProbe.charFormat().fontFamilies().toStringList()
            != Theme::codeFontFamilies());

    TestEditorItem quoteUndo;
    quoteUndo.setPlainText(QStringLiteral("quote"));
    quoteUndo.toggleQuote();
    quoteUndo.undo();
    QVERIFY(!quoteUndo.inQuote());
    QCOMPARE(quoteUndo.document()->availableUndoSteps(), 0);
    QCOMPARE(quoteUndo.document()->firstBlock().blockFormat().leftMargin(), 0.0);
    QCOMPARE(quoteUndo.document()->firstBlock().blockFormat().topMargin(), 0.0);

    TestEditorItem codeUndo;
    codeUndo.setPlainText(QStringLiteral("code"));
    codeUndo.toggleCodeBlock();
    codeUndo.undo();
    QVERIFY(!codeUndo.inCodeBlock());
    QCOMPARE(codeUndo.document()->availableUndoSteps(), 0);
    QVERIFY(!hasVisibleBackgroundForTest(codeUndo.document()->firstBlock().blockFormat().background()));
    QCOMPARE(codeUndo.document()->firstBlock().blockFormat().leftMargin(), 0.0);

    TestEditorItem ruleUndo;
    ruleUndo.setPlainText(QStringLiteral("text"));
    ruleUndo.setCursorPosition(ruleUndo.toPlainText().size());
    const int blocksBefore = ruleUndo.document()->blockCount();
    ruleUndo.insertHorizontalRule();
    ruleUndo.undo();
    QCOMPARE(ruleUndo.document()->blockCount(), blocksBefore);
    QCOMPARE(ruleUndo.document()->availableUndoSteps(), 0);

    TestEditorItem fontEditor;
    fontEditor.setPlainText(QStringLiteral("body"));
    typeText(fontEditor, QStringLiteral("x"));
    QCOMPARE(fontEditor.toPlainText(), QStringLiteral("xbody"));
    fontEditor.setBaseFontPointSize(16);
    QTextCursor fontProbe(fontEditor.document());
    fontProbe.setPosition(2);
    fontProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(fontProbe.charFormat().fontPointSize(), 16.0);
    fontEditor.undo();
    QCOMPARE(fontEditor.toPlainText(), QStringLiteral("xbody"));
    fontProbe.setPosition(2);
    fontProbe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    QCOMPARE(fontProbe.charFormat().fontPointSize(), 0.0);
    QCOMPARE(fontEditor.document()->availableUndoSteps(), 1);

    TestEditorItem emptyFont;
    QCOMPARE(minimumLineHeight(emptyFont.document()->firstBlock()), 26.1);
    emptyFont.setBaseFontPointSize(16);
    QVERIFY(minimumLineHeight(emptyFont.document()->firstBlock()) > 30.0);
    QCOMPARE(emptyFont.document()->availableUndoSteps(), 0);
    QVERIFY(!emptyFont.document()->isModified());
    emptyFont.setWidth(400);
    emptyFont.setHeight(300);
    typeText(emptyFont, QStringLiteral("x"));
    QVERIFY(minimumLineHeight(emptyFont.document()->firstBlock()) > 30.0);

    TestEditorItem shortcutUndo;
    shortcutUndo.setWidth(400);
    shortcutUndo.setHeight(300);
    shortcutUndo.setPlainText(QStringLiteral("quote"));
    shortcutUndo.toggleQuote();
    QVERIFY(shortcutUndo.inQuote());
    sendKey(shortcutUndo, Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(!shortcutUndo.inQuote());
    sendKey(shortcutUndo, Qt::Key_Y, Qt::ControlModifier);
    QVERIFY(shortcutUndo.inQuote());

    TestEditorItem exitEditor;
    exitEditor.setPlainText(QStringLiteral("code"));
    exitEditor.setCursorPosition(4);
    exitEditor.toggleCodeBlock();
    sendKey(exitEditor, Qt::Key_Return, Qt::ControlModifier);
    QCOMPARE(exitEditor.document()->blockCount(), 2);
    QVERIFY(!exitEditor.inCodeBlock());
    exitEditor.undo();
    QCOMPARE(exitEditor.document()->blockCount(), 1);
    QVERIFY(exitEditor.inCodeBlock());

    TestEditorItem todoEditor;
    todoEditor.setPlainText(QStringLiteral("☐ task\nbody"));
    QVERIFY(todoEditor.document()->findBlockByNumber(1).blockFormat().topMargin() < 5.0);
    selectRange(todoEditor, 0, todoEditor.document()->firstBlock().length() - 1);
    sendChar(todoEditor, QLatin1Char('x'));
    QCOMPARE(todoEditor.document()->firstBlock().text(), QStringLiteral("x"));
    QCOMPARE(todoEditor.document()->findBlockByNumber(1).blockFormat().topMargin(), 7.83);

    TestEditorItem ruleReplace;
    ruleReplace.setPlainText(QStringLiteral("before"));
    ruleReplace.setCursorPosition(ruleReplace.toPlainText().size());
    ruleReplace.insertHorizontalRule();
    QTextBlock ruleBlock;
    for (QTextBlock block = ruleReplace.document()->firstBlock(); block.isValid();
         block = block.next()) {
        if (block.text() == NoteEditorMetrics::horizontalRuleText())
            ruleBlock = block;
    }
    QVERIFY(ruleBlock.isValid());
    QCOMPARE(minimumLineHeight(ruleBlock), 31.0);
    selectRange(ruleReplace, ruleBlock.position(), ruleBlock.length() - 1);
    sendChar(ruleReplace, QLatin1Char('x'));
    const QTextBlock replaced = ruleReplace.document()->findBlockByNumber(ruleBlock.blockNumber());
    QCOMPARE(replaced.text(), QStringLiteral("x"));
    QCOMPARE(minimumLineHeight(replaced), 26.1);

    TestEditorItem imeEditor;
    imeEditor.setPlainText(QStringLiteral("☐ task\nbody"));
    selectRange(imeEditor, 0, imeEditor.document()->firstBlock().length() - 1);
    commitIme(imeEditor, QStringLiteral("x"));
    QCOMPARE(imeEditor.document()->firstBlock().text(), QStringLiteral("x"));
    QCOMPARE(imeEditor.document()->findBlockByNumber(1).blockFormat().topMargin(), 7.83);

    TestEditorItem paletteSource;
    paletteSource.insertTable(2, 2);
    TestEditorItem paletteEditor;
    paletteEditor.loadHtml(paletteSource.noteHtml());
    paletteEditor.setNoteColor(NoteColor::Blue);
    QCOMPARE(paletteEditor.document()->availableUndoSteps(), 0);
    QCOMPARE(paletteEditor.document()->isModified(), false);
    TestEditorItem sameColor;
    sameColor.loadHtml(paletteSource.noteHtml());
    sameColor.setNoteColor(NoteColor::Yellow);
    QCOMPARE(sameColor.document()->availableUndoSteps(), 0);
    QCOMPARE(sameColor.document()->isModified(), false);
}

// Legacy: editor-side contract of tst_transfer::exportsMarkdownAndCopiesImages
// and importsMarkdownAndCopiesImages. MarkdownTransfer asset copying, file
// naming, error handling, progress dialog and export selection dialog remain
// controller/widget tests and are N/A for dnote_editor.
void TestQmlEditorParity::transferEditorContractParity()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath = directory.path() + QStringLiteral("/photo.png");
    QImage image(24, 16, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(imagePath));

    TestEditorItem editor;
    editor.setWidth(500);
    editor.setHeight(400);
    editor.loadMarkdown(QStringLiteral(
        "# 标题\n\n**粗体** 与 [链接](https://example.com)\n\n- 甲\n- 乙"));
    QVERIFY2(editor.noteMarkdown().contains(QStringLiteral("- 甲")),
             qPrintable(editor.noteMarkdown()));
    QVERIFY(editor.insertImagePath(imagePath));
    const QString html = editor.noteHtml();
    const QString plain = editor.toPlainText();
    QVERIFY(html.contains(QStringLiteral("<img")));
    QVERIFY(plain.contains(QStringLiteral("标题")));
    QVERIFY(editor.noteMarkdown().contains(QStringLiteral("# 标题")));
    QVERIFY(editor.noteMarkdown().contains(QStringLiteral("**粗体**")));
    QVERIFY(editor.noteMarkdown().contains(QStringLiteral("[链接](https://example.com)")));
    QVERIFY(editor.noteMarkdown().contains(QStringLiteral("![](")));

    TestEditorItem imported;
    imported.loadMarkdown(QStringLiteral(
        "# 导入标题\n\n- 项目一\n- 项目二\n\n**加粗**\n"));
    const QString importedHtml = imported.noteHtml();
    const QString importedPlain = imported.toPlainText();
    QVERIFY(importedHtml.contains(QStringLiteral("导入标题")));
    QVERIFY(importedHtml.contains(QStringLiteral("项目一")));
    QVERIFY(importedHtml.contains(QStringLiteral("加粗")));
    QVERIFY(importedPlain.contains(QStringLiteral("导入标题")));
    QVERIFY(importedPlain.contains(QStringLiteral("项目一")));
}

QTEST_MAIN(TestQmlEditorParity)
#include "tst_qml_editor_parity.moc"
