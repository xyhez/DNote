#pragma once

#include "theme/Theme.h"

#include <QBrush>
#include <QColor>
#include <QFontInfo>
#include <QString>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextTable>

/**
 * @brief Shared document metrics and block-classification helpers.
 *
 * These constants come from the Widgets NoteEditor implementation so the
 * native QML editor keeps the same persisted HTML layout contract
 * (line heights, todo indentation, quote margins and code-block markers).
 */
namespace NoteEditorMetrics {

// Quote paragraphs are the only ones indented without a background brush.
constexpr qreal QuoteLeftMargin = 10;
constexpr qreal LegacyQuoteLeftMargin = 16;
constexpr int QuoteBarWidth = 2;
constexpr int MaxSlashFilterLength = 12;

// Todo nesting: the left margin is a post-HTML-round-trip encoding of depth.
constexpr qreal TodoIndentStep = 30;
constexpr qreal LegacyTodoIndentStep = 24;
constexpr qreal TodoGutter = 12;
constexpr int MaxTodoLevel = 6;
constexpr int TodoTriangleHalf = 4;
constexpr int TodoToggleHit = TodoGutter;
constexpr qreal TodoBoxSize = 16;
constexpr qreal TodoBoxGap = 5;
constexpr qreal TodoBoxRadius = 4;
constexpr int MaxListIndent = 9;

// Image selection frame and bottom-right resize handle.
constexpr int ImageHandleSize = 10;
constexpr int MinImageWidth = 36;
constexpr int MinImageHeight = 24;
constexpr int ImageEdgePadding = 20;

// Block properties survive in QTextDocument only; collapsed todos are stored
// separately in Note::collapsedTodos.
constexpr int TodoCollapsedProperty = QTextFormat::UserProperty + 1;
constexpr int CodeBlockProperty = QTextFormat::UserProperty + 2;
constexpr int InlineCodeSeparatorProperty = QTextFormat::UserProperty + 3;

constexpr qreal HeadingScale1 = 28.0 / 15.0;
constexpr qreal HeadingScale2 = 24.0 / 15.0;
constexpr qreal HeadingScale3 = 20.0 / 15.0;

constexpr qreal BodyLineHeightRatio = 26.1 / 15.0;
constexpr qreal Heading1LineHeightRatio = 38.0 / 28.0;
constexpr qreal Heading2LineHeightRatio = 34.0 / 24.0;
constexpr qreal Heading3LineHeightRatio = 30.0 / 20.0;

constexpr qreal ParagraphBottomSpacing = 7.83;
constexpr qreal ListItemBottomSpacing = 3.915;
constexpr qreal Heading1BottomSpacing = 19.0;
constexpr qreal Heading2TopSpacing = 34.0;
constexpr qreal Heading2BottomSpacing = 17.0;
constexpr qreal Heading3TopSpacing = 30.0;
constexpr qreal Heading3BottomSpacing = 15.0;
constexpr qreal QuoteVerticalSpacing = 10.0;
constexpr qreal RuleLineHeight = 31.0;

constexpr qreal CodeBlockPointSize = 10.5;
constexpr qreal CodeBlockLineHeightRatio = 20.3 / 14.0;
constexpr qreal CodeBlockLeftInset = 48.0;
constexpr qreal CodeBlockPadding = 9.0;
constexpr qreal CodeBlockOuterMargin = 2.0;
constexpr qreal CodeBlockRadius = 4.0;
constexpr qreal InlineCodePillOverhang = 5.0;

inline const QString &horizontalRuleText()
{
    static const QString text = QStringLiteral("────────────────────────────────");
    return text;
}

inline qreal fontPixelSizeFor(qreal pointSize)
{
    return QFontInfo(Theme::editorFont(pointSize)).pixelSize();
}

// QTextFormat::background() returns a null brush whose color() is opaque
// black, so an alpha test alone reports a background that was never set.
inline bool hasVisibleBackground(const QBrush &brush)
{
    return brush.style() != Qt::NoBrush && brush.color().alpha() > 0;
}

inline bool isCodeBlockFormat(const QTextBlockFormat &format)
{
    return format.boolProperty(CodeBlockProperty) || hasVisibleBackground(format.background());
}

inline bool isCodeBlockText(const QTextBlock &block)
{
    if (!block.isValid())
        return false;
    if (isCodeBlockFormat(block.blockFormat()))
        return true;
    if (block.length() <= 1)
        return false;
    QTextCursor probe(block);
    const int end = block.position() + block.text().size();
    for (int position = block.position(); position < end; ++position) {
        probe.setPosition(position + 1);
        const QTextCharFormat format = probe.charFormat();
        if (format.fontFixedPitch()
            && format.fontFamilies().toStringList() == Theme::codeFontFamilies()
            && qAbs(format.fontPointSize() - CodeBlockPointSize) < 0.01) {
            return true;
        }
    }
    return false;
}

inline bool isCodeCharFormat(const QTextCharFormat &format)
{
    if (format.fontFixedPitch())
        return true;
    const QBrush background = format.background();
    if (hasVisibleBackground(background) && background.color().alpha() <= 32)
        return true;
    // Inline code keeps the complete fallback family chain even when a user
    // highlight replaces its faint background marker. A monospace body font
    // uses the user family plus CJK fallbacks instead.
    return format.fontFamilies().toStringList() == Theme::codeFontFamilies();
}

inline qreal targetLineHeightPixels(const QTextBlockFormat &format, qreal basePointSize)
{
    switch (format.headingLevel()) {
    case 1:
        return fontPixelSizeFor(qRound(basePointSize * HeadingScale1)) * Heading1LineHeightRatio;
    case 2:
        return fontPixelSizeFor(qRound(basePointSize * HeadingScale2)) * Heading2LineHeightRatio;
    case 3:
        return fontPixelSizeFor(qRound(basePointSize * HeadingScale3)) * Heading3LineHeightRatio;
    default:
        break;
    }
    if (isCodeBlockFormat(format))
        return fontPixelSizeFor(CodeBlockPointSize) * CodeBlockLineHeightRatio;
    return fontPixelSizeFor(basePointSize) * BodyLineHeightRatio;
}

inline bool applyBlockLineHeight(QTextBlockFormat &format, qreal basePointSize)
{
    const qreal target = targetLineHeightPixels(format, basePointSize);
    // MinimumHeight keeps exact CSS pixel line boxes for Latin text while still
    // allowing taller CJK fallback glyphs or enlarged inline runs to expand
    // their line instead of clipping.
    if (format.lineHeightType() == QTextBlockFormat::MinimumHeight
        && qAbs(format.lineHeight() - target) < 0.01) {
        return false;
    }
    format.setLineHeight(target, QTextBlockFormat::MinimumHeight);
    return true;
}

inline bool isTodoTextBlock(const QTextBlock &block)
{
    if (!block.isValid())
        return false;
    const QString text = block.text();
    return text.startsWith(QStringLiteral("☐ ")) || text.startsWith(QStringLiteral("☑ "));
}

inline bool isRuleTextBlock(const QTextBlock &block)
{
    return block.isValid() && block.text() == horizontalRuleText();
}

inline bool isQuoteBlockFormat(const QTextBlockFormat &format)
{
    return qFuzzyCompare(format.leftMargin(), QuoteLeftMargin)
        && !hasVisibleBackground(format.background());
}

inline bool isLatinLetter(char32_t codePoint)
{
    return QChar::isLetter(codePoint) && QChar::script(codePoint) == QChar::Script_Latin;
}

inline bool isHanCharacter(char32_t codePoint)
{
    return QChar::script(codePoint) == QChar::Script_Han;
}

inline bool needsCjkLatinSpace(char32_t previous, char32_t next)
{
    return (isHanCharacter(previous) && isLatinLetter(next))
        || (isLatinLetter(previous) && isHanCharacter(next));
}

inline bool blocksShareContainer(const QTextBlock &left, const QTextBlock &right)
{
    if (!left.isValid() || !right.isValid())
        return false;
    const QTextCursor leftCursor(left);
    const QTextCursor rightCursor(right);
    QTextTable *leftTable = leftCursor.currentTable();
    QTextTable *rightTable = rightCursor.currentTable();
    if (leftTable || rightTable) {
        if (!leftTable || leftTable != rightTable)
            return false;
        return leftTable->cellAt(leftCursor.position()).firstPosition()
            == leftTable->cellAt(rightCursor.position()).firstPosition();
    }
    return leftCursor.currentFrame() == rightCursor.currentFrame();
}

inline bool isSinglePrintableCodePoint(const QString &text)
{
    if (text.size() == 1)
        return !text.at(0).isSurrogate() && QChar::isPrint(text.at(0).unicode());
    return text.size() == 2 && text.at(0).isHighSurrogate()
        && text.at(1).isLowSurrogate()
        && QChar::isPrint(QChar::surrogateToUcs4(text.at(0), text.at(1)));
}

inline char32_t leadingCodePoint(const QString &text)
{
    if (text.isEmpty())
        return 0;
    const QChar first = text.at(0);
    if (first.isHighSurrogate() && text.size() > 1) {
        const QChar second = text.at(1);
        if (second.isLowSurrogate())
            return QChar::surrogateToUcs4(first, second);
    }
    return first.unicode();
}

inline char32_t codePointBefore(const QString &text, int position)
{
    if (position <= 0 || position > text.size())
        return 0;
    const QChar last = text.at(position - 1);
    if (last.isLowSurrogate() && position > 1) {
        const QChar previous = text.at(position - 2);
        if (previous.isHighSurrogate())
            return QChar::surrogateToUcs4(previous, last);
    }
    return last.unicode();
}

} // namespace NoteEditorMetrics
