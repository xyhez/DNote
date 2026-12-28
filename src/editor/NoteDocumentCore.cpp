#include "NoteDocumentCore.h"

#include "NoteEditorMetrics.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QFontInfo>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QMimeData>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStringView>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextFrame>
#include <QTextImageFormat>
#include <QTextLayout>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextTableCellFormat>
#include <QUrl>

#include <algorithm>
#include <cmath>

using namespace NoteEditorMetrics;

namespace {

constexpr Qt::Alignment HorizontalAlignmentMask =
    Qt::AlignLeft | Qt::AlignRight | Qt::AlignHCenter | Qt::AlignJustify;

class NoteDocumentImpl : public QTextDocument
{
public:
    explicit NoteDocumentImpl(QObject *parent = nullptr)
        : QTextDocument(parent)
    {
    }

    void clearImageCache() { m_imageCache.clear(); }

protected:
    QVariant loadResource(int type, const QUrl &name) override
    {
        if (type == QTextDocument::ImageResource) {
            if (name.isLocalFile()) {
                const QString path = name.toLocalFile();
                auto it = m_imageCache.constFind(path);
                if (it != m_imageCache.constEnd())
                    return it.value();
                const QImage image(path);
                m_imageCache.insert(path, image);
                return image;
            }
            if (name.scheme().isEmpty()) {
                const QString path = name.toString();
                auto it = m_imageCache.constFind(path);
                if (it != m_imageCache.constEnd())
                    return it.value();
                const QImage image(path);
                m_imageCache.insert(path, image);
                return image;
            }
        }
        return QTextDocument::loadResource(type, name);
    }

private:
    QHash<QString, QImage> m_imageCache;
};

void mapTableBlocks(QTextTable *table, QTextDocument *document,
                    QHash<int, QTextTable *> &tableForBlock)
{
    if (!table)
        return;
    for (int row = 0; row < table->rows(); ++row) {
        for (int column = 0; column < table->columns(); ++column) {
            const QTextTableCell cell = table->cellAt(row, column);
            for (QTextBlock block = document->findBlock(cell.firstPosition());
                 block.isValid() && block.position() <= cell.lastPosition();
                 block = block.next()) {
                tableForBlock.insert(block.position(), table);
            }
        }
    }
}

QHash<int, QTextTable *> tableBlockMap(QTextDocument *document)
{
    QHash<int, QTextTable *> tableForBlock;
    if (!document || !document->rootFrame())
        return tableForBlock;
    for (QTextFrame *frame : document->rootFrame()->childFrames()) {
        if (auto *table = qobject_cast<QTextTable *>(frame))
            mapTableBlocks(table, document, tableForBlock);
    }
    return tableForBlock;
}

enum class LayoutRole {
    Body,
    Heading1,
    Heading2,
    Heading3,
    ListItem,
    Todo,
    Quote,
    Code,
    Rule,
    TableCell,
};

qreal bottomSpacingFor(LayoutRole role)
{
    switch (role) {
    case LayoutRole::Heading1:
        return Heading1BottomSpacing;
    case LayoutRole::Heading2:
        return Heading2BottomSpacing;
    case LayoutRole::Heading3:
        return Heading3BottomSpacing;
    case LayoutRole::ListItem:
    case LayoutRole::Todo:
        return ListItemBottomSpacing;
    case LayoutRole::Quote:
        return QuoteVerticalSpacing;
    case LayoutRole::Code:
    case LayoutRole::Rule:
    case LayoutRole::Body:
    default:
        return ParagraphBottomSpacing;
    }
}

qreal topSpacingFor(LayoutRole role)
{
    switch (role) {
    case LayoutRole::Heading2:
        return Heading2TopSpacing;
    case LayoutRole::Heading3:
        return Heading3TopSpacing;
    case LayoutRole::Quote:
        return QuoteVerticalSpacing;
    default:
        return 0.0;
    }
}

void applyTableCellFormat(QTextTableCellFormat &cellFormat, const QColor &border)
{
    cellFormat.clearBackground();
    cellFormat.setPadding(0);
    cellFormat.setTopPadding(5);
    cellFormat.setBottomPadding(5);
    cellFormat.setLeftPadding(8);
    cellFormat.setRightPadding(8);
    cellFormat.setBorder(1);
    cellFormat.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    cellFormat.setBorderBrush(border);
}

void styleTableCells(QTextTable *table, const QColor &border, qreal basePointSize)
{
    if (!table)
        return;
    for (int row = 0; row < table->rows(); ++row) {
        for (int column = 0; column < table->columns(); ++column) {
            QTextTableCell cell = table->cellAt(row, column);
            QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
            applyTableCellFormat(cellFormat, border);
            cell.setFormat(cellFormat);
            QTextCursor cursor = cell.firstCursorPosition();
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.setTopMargin(0);
            blockFormat.setBottomMargin(0);
            applyBlockLineHeight(blockFormat, basePointSize);
            cursor.setBlockFormat(blockFormat);
        }
    }
}

// Legacy table migration helper.
void migrateLegacyTableHeaders(QTextDocument *document)
{
    if (!document || !document->rootFrame())
        return;
    for (QTextFrame *frame : document->rootFrame()->childFrames()) {
        auto *table = qobject_cast<QTextTable *>(frame);
        if (!table || table->format().toTableFormat().headerRowCount() <= 0)
            continue;
        for (int column = 0; column < table->columns(); ++column) {
            QTextTableCell cell = table->cellAt(0, column);
            QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
            cellFormat.clearBackground();
            cell.setFormat(cellFormat);
            for (QTextBlock cellBlock = document->findBlock(cell.firstPosition());
                 cellBlock.isValid() && cellBlock.position() <= cell.lastPosition();
                 cellBlock = cellBlock.next()) {
                if (cellBlock.text().isEmpty())
                    continue;
                QTextCursor cursor(cellBlock);
                cursor.select(QTextCursor::BlockUnderCursor);
                QTextCharFormat plain;
                plain.setFontWeight(QFont::Normal);
                cursor.mergeCharFormat(plain);
            }
        }
    }
}

void updateTableTopMargin(QTextTable *table, bool prevVisible, LayoutRole prevRole)
{
    if (!table)
        return;
    QTextTableFormat tableFormat = table->format().toTableFormat();
    qreal topMargin = 0.0;
    if (prevVisible) {
        topMargin = prevRole == LayoutRole::Code
            ? CodeBlockOuterMargin + std::max(bottomSpacingFor(LayoutRole::Code), 0.0)
            : std::max(bottomSpacingFor(prevRole), 0.0);
    }
    if (qFuzzyCompare(tableFormat.topMargin() + 1.0, topMargin + 1.0)
        && qFuzzyCompare(tableFormat.bottomMargin() + 1.0, 1.0)) {
        return;
    }
    tableFormat.setTopMargin(topMargin);
    tableFormat.setBottomMargin(0.0);
    table->setFormat(tableFormat);
}

struct BlockLayoutEntry
{
    QTextBlock block;
    LayoutRole role = LayoutRole::Body;
    bool visible = false;
    bool inTable = false;
    QTextTable *table = nullptr;
};

QList<BlockLayoutEntry> collectBlockLayoutEntries(
    QTextDocument *document, const QHash<int, QTextTable *> &tableForBlock)
{
    QList<BlockLayoutEntry> entries;
    entries.reserve(document->blockCount());
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next()) {
        const QTextBlockFormat format = block.blockFormat();
        QTextTable *table = tableForBlock.value(block.position(), nullptr);
        const bool inTable = table != nullptr;
        const bool code = !inTable && isCodeBlockFormat(format);
        const QString text = block.text();
        const bool todo = !inTable && !code && isTodoTextBlock(block);
        const bool rule = !inTable && !code && text == horizontalRuleText();
        const bool quote = !inTable && !code && !todo && !rule
            && !hasVisibleBackground(format.background())
            && (qFuzzyCompare(format.leftMargin() + 1.0, QuoteLeftMargin + 1.0)
                || qFuzzyCompare(format.leftMargin() + 1.0, LegacyQuoteLeftMargin + 1.0))
            && !text.contains(QChar::ObjectReplacementCharacter);
        LayoutRole role = LayoutRole::Body;
        if (inTable)
            role = LayoutRole::TableCell;
        else if (code)
            role = LayoutRole::Code;
        else if (todo)
            role = LayoutRole::Todo;
        else if (rule)
            role = LayoutRole::Rule;
        else if (quote)
            role = LayoutRole::Quote;
        else if (block.textList() != nullptr)
            role = LayoutRole::ListItem;
        else if (format.headingLevel() == 1)
            role = LayoutRole::Heading1;
        else if (format.headingLevel() == 2)
            role = LayoutRole::Heading2;
        else if (format.headingLevel() == 3)
            role = LayoutRole::Heading3;
        entries.append({block, role, block.isVisible(), inTable, table});
    }
    return entries;
}

bool prepareBlockLayout(LayoutRole role, QTextBlockFormat &format, qreal basePointSize)
{
    bool changed = false;
    if (role == LayoutRole::Code) {
        if (!format.boolProperty(CodeBlockProperty)) {
            format.setProperty(CodeBlockProperty, true);
            changed = true;
        }
        const QColor marker(0, 0, 0, 1);
        const QBrush background = format.background();
        if (background.style() == Qt::NoBrush || background.color() != marker) {
            format.setBackground(marker);
            changed = true;
        }
        if (!qFuzzyCompare(format.leftMargin() + 1.0, CodeBlockLeftInset + 1.0)) {
            format.setLeftMargin(CodeBlockLeftInset);
            changed = true;
        }
        if (!qFuzzyCompare(format.rightMargin() + 1.0, 1.0)) {
            format.setRightMargin(0);
            changed = true;
        }
    } else if (format.boolProperty(CodeBlockProperty)) {
        format.clearProperty(CodeBlockProperty);
        changed = true;
    }

    if (role == LayoutRole::Quote
        && qFuzzyCompare(format.leftMargin() + 1.0, LegacyQuoteLeftMargin + 1.0)) {
        format.setLeftMargin(QuoteLeftMargin);
        changed = true;
    } else if (role == LayoutRole::Todo && format.leftMargin() < TodoGutter) {
        format.setLeftMargin(TodoGutter);
        changed = true;
    }

    if (role == LayoutRole::Rule) {
        const qreal target = RuleLineHeight * fontPixelSizeFor(basePointSize) / 15.0;
        if (format.lineHeightType() != QTextBlockFormat::MinimumHeight
            || qAbs(format.lineHeight() - target) > 0.01) {
            format.setLineHeight(target, QTextBlockFormat::MinimumHeight);
            changed = true;
        }
    } else if (applyBlockLineHeight(format, basePointSize)) {
        changed = true;
    }
    return changed;
}

void normalizeBlockCharFormat(const QTextBlock &block, LayoutRole role,
                              const QColor &ink, const QColor &muted)
{
    if (role == LayoutRole::Code) {
        QTextCharFormat expected;
        expected.setFontFamilies(Theme::codeFontFamilies());
        expected.setFontPointSize(CodeBlockPointSize);
        expected.setFontFixedPitch(true);
        expected.setForeground(ink);
        bool matches = false;
        if (block.length() > 1) {
            QTextCursor probe(block);
            probe.setPosition(block.position() + 1);
            const QTextCharFormat current = probe.charFormat();
            matches = current.fontFixedPitch()
                && qAbs(current.fontPointSize() - CodeBlockPointSize) < 0.01
                && current.fontFamilies().toStringList() == Theme::codeFontFamilies()
                && current.foreground().color().rgba() == ink.rgba();
        } else {
            const QTextCharFormat current = block.charFormat();
            matches = current.fontFixedPitch()
                && qAbs(current.fontPointSize() - CodeBlockPointSize) < 0.01
                && current.fontFamilies().toStringList() == Theme::codeFontFamilies();
        }
        if (!matches) {
            QTextCursor cursor(block);
            cursor.select(QTextCursor::BlockUnderCursor);
            if (cursor.hasSelection()) {
                cursor.mergeCharFormat(expected);
            } else {
                QTextCursor blockCursor(block);
                blockCursor.mergeCharFormat(expected);
            }
        }
    } else if (role == LayoutRole::Rule) {
        if (block.length() > 1) {
            QTextCursor probe(block);
            probe.setPosition(block.position() + 1);
            if (probe.charFormat().foreground().color().alpha() != 0) {
                QTextCursor cursor(block);
                cursor.select(QTextCursor::BlockUnderCursor);
                QTextCharFormat hidden;
                hidden.setForeground(QColor(0, 0, 0, 0));
                cursor.mergeCharFormat(hidden);
            }
        }
    } else if (role == LayoutRole::Todo) {
        QTextCursor probe(block);
        probe.setPosition(block.position() + 1);
        const QTextCharFormat first = probe.charFormat();
        if (first.foreground().color().alpha() != 0 || first.fontStrikeOut()) {
            QTextCursor cursor(block);
            cursor.setPosition(block.position());
            cursor.setPosition(block.position() + 1, QTextCursor::KeepAnchor);
            QTextCharFormat glyph;
            glyph.setForeground(QColor(0, 0, 0, 0));
            glyph.setFontStrikeOut(false);
            cursor.mergeCharFormat(glyph);
        }
        if (block.text().startsWith(QStringLiteral("☑ "))) {
            QTextCursor body(block);
            body.setPosition(block.position() + 1);
            body.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
            if (body.hasSelection()) {
                const QTextCharFormat current = body.charFormat();
                if (current.fontStrikeOut()
                    || (current.foreground().style() != Qt::NoBrush
                        && current.foreground().color().rgba() == muted.rgba())) {
                    QTextCharFormat fix;
                    fix.setFontStrikeOut(false);
                    fix.setForeground(ink);
                    body.mergeCharFormat(fix);
                }
            }
        }
    }
}

enum class MarkdownBlock {
    Body, Heading1, Heading2, Heading3, Bullet, Number, Todo, Quote, Code, Rule,
};

void applyMarkdownBlock(QTextCursor &cursor, MarkdownBlock kind, qreal basePointSize)
{
    const bool wantsList = kind == MarkdownBlock::Bullet || kind == MarkdownBlock::Number;
    const int style = kind == MarkdownBlock::Number ? QTextListFormat::ListDecimal
                                                    : QTextListFormat::ListDisc;
    QTextList *list = cursor.currentList();
    if (list && (!wantsList || list->format().style() != style)) {
        list->remove(cursor.block());
        list = nullptr;
    }

    QTextBlockFormat format = cursor.blockFormat();
    format.setHeadingLevel(0);
    format.setLeftMargin(0);
    format.setRightMargin(0);
    format.setTopMargin(0);
    format.setBottomMargin(0);
    format.setBackground(Qt::transparent);
    format.clearProperty(CodeBlockProperty);
    format.setIndent(0);
    switch (kind) {
    case MarkdownBlock::Heading1:
        format.setHeadingLevel(1);
        break;
    case MarkdownBlock::Heading2:
        format.setHeadingLevel(2);
        break;
    case MarkdownBlock::Heading3:
        format.setHeadingLevel(3);
        break;
    case MarkdownBlock::Quote:
        format.setLeftMargin(QuoteLeftMargin);
        break;
    case MarkdownBlock::Code:
        format.setProperty(CodeBlockProperty, true);
        format.setBackground(QColor(0, 0, 0, 1));
        format.setLeftMargin(CodeBlockLeftInset);
        format.setRightMargin(0);
        break;
    default:
        break;
    }
    applyBlockLineHeight(format, basePointSize);
    cursor.setBlockFormat(format);

    if (!wantsList || list)
        return;
    QTextList *previous = cursor.block().previous().textList();
    if (previous && previous->format().style() == style) {
        previous->add(cursor.block());
        return;
    }
    QTextListFormat listFormat;
    listFormat.setStyle(static_cast<QTextListFormat::Style>(style));
    listFormat.setIndent(1);
    cursor.createList(listFormat);
}

QString decodeHtmlEntities(const QString &input)
{
    static const QHash<QString, QString> named = {
        {QStringLiteral("amp"), QStringLiteral("&")},
        {QStringLiteral("quot"), QStringLiteral("\"")},
        {QStringLiteral("apos"), QStringLiteral("'")},
        {QStringLiteral("lt"), QStringLiteral("<")},
        {QStringLiteral("gt"), QStringLiteral(">")},
        {QStringLiteral("nbsp"), QStringLiteral(" ")},
        {QStringLiteral("colon"), QStringLiteral(":")},
        {QStringLiteral("tab"), QStringLiteral("\t")},
        {QStringLiteral("newline"), QStringLiteral("\n")},
        {QStringLiteral("sol"), QStringLiteral("/")},
        {QStringLiteral("bsol"), QStringLiteral("\\")},
    };
    auto isHexDigit = [](QChar ch) {
        const ushort code = ch.unicode();
        return (code >= '0' && code <= '9') || (code >= 'a' && code <= 'f')
            || (code >= 'A' && code <= 'F');
    };

    QString output;
    output.reserve(input.size());
    const int length = input.size();
    for (int i = 0; i < length; ++i) {
        const QChar ch = input.at(i);
        if (ch != QLatin1Char('&')) {
            output += ch;
            continue;
        }
        const int entityStart = i + 1;
        if (entityStart >= length) {
            output += ch;
            continue;
        }
        if (input.at(entityStart) == QLatin1Char('#')) {
            int digitsStart = entityStart + 1;
            bool hex = false;
            if (digitsStart < length
                && (input.at(digitsStart) == QLatin1Char('x')
                    || input.at(digitsStart) == QLatin1Char('X'))) {
                hex = true;
                ++digitsStart;
            }
            int end = digitsStart;
            while (end < length && (hex ? isHexDigit(input.at(end))
                                        : input.at(end).isDigit())) {
                ++end;
            }
            const int digitCount = end - digitsStart;
            if (digitCount > 0 && digitCount <= 64) {
                bool ok = false;
                const uint codePoint = input.mid(digitsStart, digitCount)
                                           .toUInt(&ok, hex ? 16 : 10);
                if (ok && codePoint > 0 && codePoint <= 0x10FFFF
                    && !(codePoint >= 0xD800 && codePoint <= 0xDFFF)) {
                    if (codePoint >= 0x10000) {
                        output += QChar(QChar::highSurrogate(codePoint));
                        output += QChar(QChar::lowSurrogate(codePoint));
                    } else {
                        output += QChar(ushort(codePoint));
                    }
                    i = (end < length && input.at(end) == QLatin1Char(';')) ? end : end - 1;
                    continue;
                }
            }
            output += ch;
            continue;
        }
        const int semicolon = input.indexOf(QLatin1Char(';'), entityStart);
        if (semicolon >= 0 && semicolon - entityStart <= 16) {
            const QString entity = input.mid(entityStart, semicolon - entityStart);
            const auto found = named.constFind(entity.toLower());
            if (found != named.constEnd()) {
                output += found.value();
                i = semicolon;
                continue;
            }
        }
        // Also recognize the dangerous named references without a trailing
        // semicolon while validating attributes; being conservative only
        // rejects more URLs and keeps the scheme check on the decoded text.
        QString matchedName;
        QString matchedValue;
        for (auto it = named.constBegin(); it != named.constEnd(); ++it) {
            if (it.key().size() <= matchedName.size())
                continue;
            if (input.mid(entityStart, it.key().size())
                    .compare(it.key(), Qt::CaseInsensitive) == 0) {
                matchedName = it.key();
                matchedValue = it.value();
            }
        }
        if (!matchedName.isEmpty()) {
            output += matchedValue;
            i = entityStart + matchedName.size() - 1;
            continue;
        }
        output += ch;
    }
    return output;
}

bool isAllowedHtmlHref(const QString &rawValue)
{
    QString decoded = rawValue;
    for (int pass = 0; pass < 5; ++pass) {
        const QString next = decodeHtmlEntities(decoded);
        if (next == decoded)
            break;
        decoded = next;
    }
    QString normalized;
    normalized.reserve(decoded.size());
    for (const QChar ch : decoded) {
        const ushort code = ch.unicode();
        if (ch.isSpace() || code <= 0x20 || (code >= 0x7F && code <= 0x9F)
            || code == 0x00AD || code == 0x200B || code == 0x200C || code == 0x200D
            || code == 0x2060 || code == 0xFEFF) {
            continue;
        }
        normalized += ch;
    }
    const QString lower = normalized.toLower();
    if (lower.isEmpty())
        return true;
    if (lower.startsWith(QLatin1Char('#')) || lower.startsWith(QLatin1Char('?'))
        || lower.startsWith(QLatin1Char('/')) || lower.startsWith(QStringLiteral("./"))
        || lower.startsWith(QStringLiteral("../"))) {
        return true;
    }
    const int colon = lower.indexOf(QLatin1Char(':'));
    if (colon < 0)
        return true;
    int firstSeparator = -1;
    for (const QChar sep : {QLatin1Char('/'), QLatin1Char('?'), QLatin1Char('#')}) {
        const int index = lower.indexOf(sep);
        if (index >= 0 && (firstSeparator < 0 || index < firstSeparator))
            firstSeparator = index;
    }
    if (firstSeparator >= 0 && firstSeparator < colon)
        return true;
    const QString scheme = lower.left(colon);
    return scheme == QLatin1String("http") || scheme == QLatin1String("https")
        || scheme == QLatin1String("mailto");
}

QString sanitizeTagAttributes(const QString &tag)
{
    const int length = tag.size();
    if (length < 2 || tag.at(0) != QLatin1Char('<'))
        return tag;
    if (tag.startsWith(QStringLiteral("</"))) {
        // Closing tags carry no attributes; keep simple closing tags only.
        return tag.indexOf(QLatin1Char('<'), 1) >= 0 ? QString() : tag;
    }
    int i = 1;
    while (i < length && tag.at(i).isSpace())
        ++i;
    const int nameStart = i;
    while (i < length && !tag.at(i).isSpace() && tag.at(i) != QLatin1Char('>')
           && tag.at(i) != QLatin1Char('/')) {
        ++i;
    }
    if (i == nameStart)
        return QString();
    const QString name = tag.mid(nameStart, i - nameStart).toLower();
    if (name == QLatin1String("script") || name == QLatin1String("object")
        || name == QLatin1String("embed") || name == QLatin1String("iframe")) {
        return QString();
    }

    QString output = tag.left(i);
    while (i < length) {
        const int wsStart = i;
        while (i < length && tag.at(i).isSpace())
            ++i;
        if (i >= length) {
            output += tag.mid(wsStart);
            break;
        }
        if (tag.at(i) == QLatin1Char('>')) {
            output += tag.mid(wsStart);
            break;
        }
        if (tag.at(i) == QLatin1Char('/')) {
            output += tag.mid(wsStart, i - wsStart + 1);
            ++i;
            continue;
        }
        if (tag.at(i) == QLatin1Char('"') || tag.at(i) == QLatin1Char('\'')) {
            // A quote where an attribute name must start is malformed; fail
            // closed by dropping the whole tag rather than guessing how a
            // downstream HTML parser will recover from it.
            return QString();
        }
        const int attrStart = i;
        while (i < length && !tag.at(i).isSpace() && tag.at(i) != QLatin1Char('=')
               && tag.at(i) != QLatin1Char('>')) {
            ++i;
        }
        if (i == attrStart) {
            output += tag.at(i);
            ++i;
            continue;
        }
        const QString attrName = tag.mid(attrStart, i - attrStart);
        bool hasValue = false;
        QString value;
        while (i < length && tag.at(i).isSpace())
            ++i;
        if (i < length && tag.at(i) == QLatin1Char('=')) {
            ++i;
            while (i < length && tag.at(i).isSpace())
                ++i;
            if (i >= length || tag.at(i) == QLatin1Char('>')) {
                // Missing attribute value before end of tag.
                return QString();
            }
            if (tag.at(i) == QLatin1Char('"') || tag.at(i) == QLatin1Char('\'')) {
                const QChar quote = tag.at(i++);
                const int valueStart = i;
                bool closed = false;
                while (i < length) {
                    if (quote == QLatin1Char('\'') && tag.at(i) == QLatin1Char('\\')
                        && i + 1 < length) {
                        // Qt's HTML parser only treats backslash as an escape
                        // inside single-quoted attributes. In double-quoted
                        // values the next quote always closes the attribute.
                        i += 2;
                        continue;
                    }
                    if (tag.at(i) == quote) {
                        closed = true;
                        break;
                    }
                    ++i;
                }
                if (!closed)
                    return QString();
                value = tag.mid(valueStart, i - valueStart);
                hasValue = true;
                ++i;
            } else {
                const int valueStart = i;
                while (i < length && !tag.at(i).isSpace() && tag.at(i) != QLatin1Char('>'))
                    ++i;
                value = tag.mid(valueStart, i - valueStart);
                hasValue = true;
            }
        }
        const int attrEnd = i;
        const QString lowerName = attrName.toLower();
        bool keep = true;
        if ((lowerName == QLatin1String("href") || lowerName == QLatin1String("xlink:href"))
            && hasValue) {
            if (!isAllowedHtmlHref(value))
                keep = false;
        } else if (lowerName.startsWith(QStringLiteral("on"))) {
            keep = false;
        }
        if (keep)
            output += tag.mid(wsStart, attrEnd - wsStart);
        else if (!output.endsWith(QLatin1Char(' ')))
            output += QLatin1Char(' ');
    }
    return output;
}

QString sanitizeHtml(const QString &html)
{
    static const QRegularExpression blocks(
        QStringLiteral("<(script|object|embed|iframe)\\b[^>]*>.*?</\\1\\s*>"
                       "|<(script|object|embed|iframe)\\b[^>]*/?>"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);

    QString result = html;
    // Remove dangerous elements repeatedly so nested/malformed tags cannot
    // reassemble into an executable tag after a single pass.
    for (int pass = 0; pass < 8; ++pass) {
        const QString next = QString(result).remove(blocks);
        if (next == result)
            break;
        result = next;
    }

    QString sanitized;
    sanitized.reserve(result.size());
    int i = 0;
    const int length = result.size();
    while (i < length) {
        if (result.at(i) != QLatin1Char('<')) {
            const int nextTag = result.indexOf(QLatin1Char('<'), i);
            if (nextTag < 0) {
                sanitized += result.mid(i);
                break;
            }
            sanitized += result.mid(i, nextTag - i);
            i = nextTag;
            continue;
        }
        if (result.mid(i, 4) == QStringLiteral("<!--")) {
            // Comments are removed entirely. An unclosed comment consumes the
            // remainder of the input (fail closed) instead of passing it on.
            const int end = result.indexOf(QStringLiteral("-->"), i + 4);
            if (end < 0)
                break;
            i = end + 3;
            continue;
        }
        if (i + 1 < length
            && (result.at(i + 1) == QLatin1Char('!') || result.at(i + 1) == QLatin1Char('?'))) {
            // Drop declarations/processing instructions; if unterminated, fail
            // closed and drop the rest.
            const int end = result.indexOf(QLatin1Char('>'), i + 2);
            if (end < 0)
                break;
            i = end + 1;
            continue;
        }
        int j = i + 1;
        QChar quote;
        while (j < length) {
            const QChar ch = result.at(j);
            if (!quote.isNull()) {
                if (quote == QLatin1Char('\'') && ch == QLatin1Char('\\') && j + 1 < length) {
                    // Qt's parseWord() only treats backslash as an escape
                    // inside single-quoted attributes; double-quoted values end
                    // at the next double quote even after a backslash.
                    j += 2;
                    continue;
                }
                if (ch == quote)
                    quote = QChar();
            } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                quote = ch;
            } else if (ch == QLatin1Char('>')) {
                break;
            }
            ++j;
        }
        if (j >= length) {
            // Unclosed tag or attribute quote: drop the malformed tail.
            break;
        }
        sanitized += sanitizeTagAttributes(result.mid(i, j - i + 1));
        i = j + 1;
    }
    return sanitized;
}

bool isSafeLinkUrl(const QUrl &url)
{
    const QString scheme = url.scheme();
    return scheme == QLatin1String("http") || scheme == QLatin1String("https")
        || scheme == QLatin1String("mailto");
}

bool isLikelyEmailToken(const QString &token)
{
    static const QRegularExpression email(
        QStringLiteral("^[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}$"));
    if (!email.match(token).hasMatch())
        return false;
    const int at = static_cast<int>(token.indexOf(QLatin1Char('@')));
    const QString local = token.left(at);
    if (local.startsWith(QLatin1Char('.')) || local.endsWith(QLatin1Char('.'))
        || local.contains(QStringLiteral(".."))) {
        return false;
    }
    const QStringList labels = token.mid(at + 1).split(QLatin1Char('.'));
    if (labels.size() < 2)
        return false;
    for (const QString &label : labels) {
        if (label.isEmpty() || label.size() > 63
            || label.startsWith(QLatin1Char('-')) || label.endsWith(QLatin1Char('-'))) {
            return false;
        }
    }
    static const QStringList nonEmailTlds = {
        QStringLiteral("service"), QStringLiteral("socket"), QStringLiteral("target"),
        QStringLiteral("timer"), QStringLiteral("mount"), QStringLiteral("automount"),
        QStringLiteral("swap"), QStringLiteral("path"), QStringLiteral("slice"),
        QStringLiteral("scope"), QStringLiteral("device"), QStringLiteral("local"),
        QStringLiteral("localhost"), QStringLiteral("localdomain"),
    };
    return !nonEmailTlds.contains(labels.last().toLower());
}

bool linkTargetForToken(const QString &token, QString *href)
{
    if (token.size() < 4)
        return false;
    QString target;
    if (token.startsWith(QStringLiteral("http://")) || token.startsWith(QStringLiteral("https://"))) {
        target = token;
    } else if (isLikelyEmailToken(token)) {
        target = QStringLiteral("mailto:") + token;
    } else if (token.startsWith(QStringLiteral("www."))) {
        target = QStringLiteral("https://") + token;
    } else {
        return false;
    }
    const QUrl url(target);
    if (!url.isValid() || !isSafeLinkUrl(url))
        return false;
    if ((url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))
        && url.host().isEmpty()) {
        return false;
    }
    if (url.scheme() == QLatin1String("mailto") && url.path().isEmpty())
        return false;
    if (href)
        *href = target;
    return true;
}

bool pastedLinkTarget(const QString &text, QString *label, QString *href)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return false;
    for (const QChar character : trimmed) {
        if (character.isSpace())
            return false;
    }
    QString target;
    if (!linkTargetForToken(trimmed, &target))
        return false;
    if (label)
        *label = trimmed;
    if (href)
        *href = target;
    return true;
}

QTextCharFormat makeLinkCharFormat(const QString &href, const QColor &linkColor)
{
    QTextCharFormat format;
    format.setAnchor(true);
    format.setAnchorHref(href);
    format.setForeground(linkColor);
    format.setFontUnderline(true);
    return format;
}

struct LinkSpan
{
    int start = 0;
    int length = 0;
    QString href;
};

bool isAsciiUrlChar(QChar character)
{
    const ushort code = character.unicode();
    if (code > 0x7f)
        return false;
    if ((code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z')
        || (code >= '0' && code <= '9')) {
        return true;
    }
    static const QString extra = QStringLiteral("-._~:/?#[]@!$&'()*+,;=%");
    return extra.contains(character);
}

bool isLinkStartBoundary(const QString &text, int index)
{
    if (index <= 0)
        return true;
    const QChar previous = text.at(index - 1);
    if (previous.unicode() > 0x7f)
        return true;
    return !(previous.isLetterOrNumber() || QStringLiteral("_@.-+%/:").contains(previous));
}

bool isEmailStartBoundary(const QString &text, int index)
{
    if (index <= 0)
        return true;
    const QChar previous = text.at(index - 1);
    if (previous.unicode() > 0x7f)
        return true;
    return !(previous.isLetterOrNumber() || QStringLiteral("._%+-@/:").contains(previous));
}

bool isEmailEndBoundary(const QString &text, int end)
{
    if (end >= static_cast<int>(text.size()))
        return true;
    const QChar next = text.at(end);
    if (next.unicode() > 0x7f)
        return true;
    return !(next.isLetterOrNumber() || QStringLiteral("_%+-@/:").contains(next));
}

bool hasUnmatchedClosing(const QString &text, int start, int end, QChar open, QChar close)
{
    int balance = 0;
    for (int index = start; index < end; ++index) {
        const QChar character = text.at(index);
        if (character == open)
            ++balance;
        else if (character == close) {
            if (balance == 0)
                return true;
            --balance;
        }
    }
    return false;
}

QList<LinkSpan> linkSpansInText(const QString &text)
{
    QList<LinkSpan> spans;
    const int length = static_cast<int>(text.size());
    const QStringView view(text);
    const QString trailingPunctuation =
        QStringLiteral(".,;:!?)]}>\"'，。；：！？、）》】”’");
    for (int index = 0; index < length;) {
        int prefixLength = 0;
        if (view.mid(index, 8) == QLatin1String("https://"))
            prefixLength = 8;
        else if (view.mid(index, 7) == QLatin1String("http://"))
            prefixLength = 7;
        else if (view.mid(index, 4) == QLatin1String("www."))
            prefixLength = 4;
        if (prefixLength > 0 && isLinkStartBoundary(text, index)) {
            int end = index + prefixLength;
            while (end < length && isAsciiUrlChar(text.at(end)))
                ++end;
            while (end > index) {
                const QChar last = text.at(end - 1);
                if (!trailingPunctuation.contains(last))
                    break;
                if (last == QLatin1Char(')')
                    && !hasUnmatchedClosing(text, index, end, QLatin1Char('('), last)) {
                    break;
                }
                if (last == QLatin1Char(']')
                    && !hasUnmatchedClosing(text, index, end, QLatin1Char('['), last)) {
                    break;
                }
                --end;
            }
            const QString token = text.mid(index, end - index);
            QString href;
            if (linkTargetForToken(token, &href)) {
                spans.append({index, end - index, href});
                index = end;
                continue;
            }
        }
        ++index;
    }

    static const QRegularExpression emailPattern(
        QStringLiteral("[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}"));
    QList<LinkSpan> emailSpans;
    int spanIndex = 0;
    auto matches = emailPattern.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const int start = match.capturedStart();
        const int end = match.capturedEnd();
        if (!isEmailStartBoundary(text, start) || !isEmailEndBoundary(text, end))
            continue;
        while (spanIndex < spans.size()
               && spans.at(spanIndex).start + spans.at(spanIndex).length <= start) {
            ++spanIndex;
        }
        if (spanIndex < spans.size() && spans.at(spanIndex).start < end)
            continue;
        QString href;
        if (linkTargetForToken(match.captured(0), &href))
            emailSpans.append({start, end - start, href});
    }
    spans += emailSpans;
    std::sort(spans.begin(), spans.end(), [](const LinkSpan &left, const LinkSpan &right) {
        return left.start < right.start;
    });
    return spans;
}

bool linkifyRange(QTextDocument *document, int rangeStart, int rangeEnd,
                  const QColor &linkColor)
{
    bool linked = false;
    if (!document || rangeEnd <= rangeStart)
        return false;
    for (QTextBlock block = document->findBlock(rangeStart); block.isValid();
         block = block.next()) {
        const int blockStart = block.position();
        if (blockStart >= rangeEnd)
            break;
        const QString blockText = block.text();
        const int segmentStart = std::max(rangeStart, blockStart);
        const int segmentEnd =
            std::min(rangeEnd, blockStart + static_cast<int>(blockText.size()));
        if (segmentStart >= segmentEnd)
            continue;
        const QString segment =
            blockText.mid(segmentStart - blockStart, segmentEnd - segmentStart);
        const QList<LinkSpan> spans = linkSpansInText(segment);
        for (const LinkSpan &span : spans) {
            const int absoluteStart = segmentStart + span.start;
            QTextCursor probe(document);
            probe.setPosition(absoluteStart + 1);
            if (probe.charFormat().isAnchor())
                continue;
            QTextCursor cursor(document);
            cursor.setPosition(absoluteStart);
            cursor.setPosition(absoluteStart + span.length, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(makeLinkCharFormat(span.href, linkColor));
            linked = true;
        }
    }
    return linked;
}

struct AnchorRun
{
    int start = 0;
    int end = 0;
    QString href;
};

QList<AnchorRun> anchorRunsInBlock(const QTextBlock &block)
{
    QList<AnchorRun> runs;
    int currentStart = -1;
    int currentEnd = -1;
    QString currentHref;
    auto flush = [&] {
        if (currentStart >= 0)
            runs.append({currentStart, currentEnd, currentHref});
        currentStart = -1;
        currentEnd = -1;
        currentHref.clear();
    };
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const int fragmentStart = fragment.position();
        const int fragmentEnd = fragmentStart + fragment.length();
        const QTextCharFormat format = fragment.charFormat();
        if (!format.isAnchor()) {
            flush();
            continue;
        }
        const QString href = format.anchorHref();
        if (currentStart >= 0 && fragmentStart == currentEnd && href == currentHref) {
            currentEnd = fragmentEnd;
        } else {
            flush();
            currentStart = fragmentStart;
            currentEnd = fragmentEnd;
            currentHref = href;
        }
    }
    flush();
    return runs;
}

bool looksLikeMarkdown(const QString &text)
{
    static const QRegularExpression blockMarker(
        QStringLiteral("(^|\\n)[ \\t]*(#{1,6}\\s|[-*+] |\\d+\\. |\\[[ xX]\\] |> |```|---)"));
    static const QRegularExpression inlineMarker(
        QStringLiteral("\\*\\*.+?\\*\\*|~~.+?~~|`[^`\\n]+`|\\[[^\\]\\n]+\\]\\([^)\\n]+\\)"));
    static const QRegularExpression tableMarker(
        QStringLiteral("(^|\\n)[^\\n]*\\|[^\\n]*\\n[^\\n]*\\|?\\s*:?-{3,}"));
    return blockMarker.match(text).hasMatch() || inlineMarker.match(text).hasMatch()
        || tableMarker.match(text).hasMatch();
}

bool isMarkdownTableSeparator(const QString &line)
{
    static const QRegularExpression separator(
        QStringLiteral("^\\s*\\|?\\s*:?-{3,}:?\\s*(\\|\\s*:?-{3,}:?\\s*)+\\|?\\s*$"));
    return separator.match(line).hasMatch();
}

QStringList splitMarkdownTableRow(const QString &line)
{
    QString text = line.trimmed();
    if (text.startsWith(QLatin1Char('|')))
        text.remove(0, 1);
    if (text.endsWith(QLatin1Char('|')))
        text.chop(1);
    QStringList cells = text.split(QLatin1Char('|'));
    for (QString &cell : cells)
        cell = cell.trimmed();
    return cells;
}

Qt::Alignment markdownColumnAlignment(const QString &separator)
{
    const QString cell = separator.trimmed();
    const bool left = cell.startsWith(QLatin1Char(':'));
    const bool right = cell.endsWith(QLatin1Char(':'));
    if (left && right)
        return Qt::AlignHCenter;
    if (right)
        return Qt::AlignRight;
    return Qt::AlignLeft;
}

QString escapeMarkdownInline(QString text)
{
    QString escaped;
    escaped.reserve(text.size() + 8);
    for (const QChar character : text) {
        if (character == QChar::LineSeparator || character == QChar::ParagraphSeparator) {
            escaped += QStringLiteral("  \n");
            continue;
        }
        if (character == QLatin1Char('\\') || character == QLatin1Char('`')
            || character == QLatin1Char('*') || character == QLatin1Char('_')
            || character == QLatin1Char('[') || character == QLatin1Char(']')
            || character == QLatin1Char('<') || character == QLatin1Char('>')
            || character == QLatin1Char('~')) {
            escaped += QLatin1Char('\\');
        }
        escaped += character;
    }
    return escaped;
}

QString markdownDestination(const QString &target)
{
    if (target.isEmpty())
        return QStringLiteral("<>");
    const bool needsBrackets = std::any_of(target.cbegin(), target.cend(), [](QChar character) {
        return character.isSpace() || character == QLatin1Char('(')
            || character == QLatin1Char(')') || character == QLatin1Char('<')
            || character == QLatin1Char('>');
    });
    if (!needsBrackets)
        return target;
    QString escaped = target;
    escaped.replace(QLatin1Char('<'), QStringLiteral("\\<"));
    escaped.replace(QLatin1Char('>'), QStringLiteral("\\>"));
    return QLatin1Char('<') + escaped + QLatin1Char('>');
}

QString escapeMarkdownBlockStart(QString text)
{
    int leading = 0;
    while (leading < text.size() && text.at(leading) == QLatin1Char(' '))
        ++leading;
    const QString rest = text.mid(leading);
    if (rest.isEmpty())
        return text;
    const QString trimmed = rest.trimmed();
    if (trimmed == QStringLiteral("-") || trimmed == QStringLiteral("+")
        || rest.startsWith(QLatin1Char('#')) || rest.startsWith(QLatin1Char('>'))
        || rest.startsWith(QStringLiteral("- ")) || rest.startsWith(QStringLiteral("+ "))
        || rest.startsWith(QStringLiteral("* ")) || rest.startsWith(QStringLiteral("---"))) {
        return text.left(leading) + QLatin1Char('\\') + rest;
    }
    if (rest.at(0).isDigit()) {
        int index = 1;
        while (index < rest.size() && rest.at(index).isDigit())
            ++index;
        if (index < rest.size()
            && (rest.at(index) == QLatin1Char('.') || rest.at(index) == QLatin1Char(')'))) {
            const bool hasSpace = index + 1 < rest.size()
                && rest.at(index + 1) == QLatin1Char(' ');
            const bool emptyMarker = rest.mid(index + 1).trimmed().isEmpty();
            if (hasSpace || emptyMarker) {
                return text.left(leading) + rest.left(index) + QLatin1Char('\\')
                    + rest.mid(index);
            }
        }
    }
    return text;
}

int longestBacktickRun(const QString &text)
{
    int longest = 0;
    int run = 0;
    for (const QChar character : text) {
        if (character == QLatin1Char('`')) {
            ++run;
            longest = std::max(longest, run);
        } else {
            run = 0;
        }
    }
    return longest;
}

} // namespace

NoteDocumentCore::NoteDocumentCore(QObject *parent)
    : QObject(parent)
{
    auto *document = new NoteDocumentImpl(this);
    m_document = document;
    m_palette = Theme::notePalette(m_color);
    m_cursor = QTextCursor(m_document);
    m_document->setDocumentMargin(0);
    m_document->setIndentWidth(30.0);
    QFont font = Theme::editorFont(m_baseFontPointSize);
    font.setFamilies(bodyFontFamilies());
    m_document->setDefaultFont(font);
    m_appliedFontFamily = bodyFontFamily();

    connect(m_document, &QTextDocument::contentsChange, this,
            [this](int position, int charsRemoved, int charsAdded) {
        Q_UNUSED(charsRemoved);
        if (m_inCleanTransaction || m_todoPresence != TodoPresence::None || charsAdded <= 0)
            return;
        const int start = std::max(0, position);
        const int end = std::min(position + charsAdded, m_document->characterCount());
        for (int pos = start; pos < end; ++pos) {
            const QChar ch = m_document->characterAt(pos);
            if (ch == QChar(0x2610) || ch == QChar(0x2611)) {
                m_todoPresence = TodoPresence::Unknown;
                break;
            }
        }
    });
    connect(m_document, &QTextDocument::contentsChanged, this, [this] {
        if (m_inCleanTransaction)
            return;
        applyTodoVisibility();
        if (!m_findQuery.isEmpty())
            updateFindMatches();
        emit contentChanged();
        emit layoutChanged();
    });
    connect(m_document, &QTextDocument::modificationChanged,
            this, &NoteDocumentCore::dirtyChanged);
    connect(m_document->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
            this, [this](const QSizeF &) {
        if (!m_inCleanTransaction)
            emit layoutChanged();
    });

    runCleanDocumentTransaction([this] { m_document->clear(); });
    m_cursor = QTextCursor(m_document);
    setPageWidth(m_pageWidth);
}

NoteDocumentCore::~NoteDocumentCore() = default;

QTextDocument *NoteDocumentCore::document() const
{
    return m_document;
}

void NoteDocumentCore::setPageWidth(qreal width)
{
    const qreal clamped = std::max<qreal>(80.0, width);
    if (qFuzzyCompare(m_pageWidth + 1.0, clamped + 1.0)
        && m_document && qFuzzyCompare(m_document->textWidth() + 1.0, clamped + 1.0)) {
        return;
    }
    m_pageWidth = clamped;
    if (m_document) {
        m_document->setTextWidth(m_pageWidth);
        emit layoutChanged();
    }
}

void NoteDocumentCore::setViewportHeight(qreal height)
{
    m_viewportHeight = std::max<qreal>(0.0, height);
}

void NoteDocumentCore::setReadOnly(bool readOnly)
{
    if (m_readOnly == readOnly)
        return;
    m_readOnly = readOnly;
    if (m_readOnly)
        m_codeBlockMode = false;
}

void NoteDocumentCore::setCursor(const QTextCursor &cursor)
{
    if (cursor.isNull() || cursor.document() != m_document)
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    m_cursor = cursor;
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

void NoteDocumentCore::setCursorPosition(int position)
{
    QTextCursor cursor = m_cursor;
    const int maxPosition = std::max(0, m_document->characterCount() - 1);
    cursor.setPosition(std::clamp(position, 0, maxPosition));
    setCursor(cursor);
}

QRectF NoteDocumentCore::documentCursorRect(const QTextCursor &cursor) const
{
    const QTextCursor target = cursor.isNull() ? m_cursor : cursor;
    if (target.isNull() || !target.document())
        return QRectF();
    const QTextBlock block = target.block();
    if (!block.isValid())
        return QRectF();
    const QRectF blockRect = m_document->documentLayout()->blockBoundingRect(block);
    const QString text = block.text();
    const int local = std::clamp(target.position() - block.position(), 0, int(text.size()));
    QTextLayout *layout = block.layout();
    if (!layout || layout->lineCount() <= 0) {
        return QRectF(blockRect.left(), blockRect.top(), 1.0, std::max<qreal>(1.0, blockRect.height()));
    }
    const QTextLine line = layout->lineForTextPosition(std::min(local, int(text.size())));
    if (!line.isValid())
        return QRectF(blockRect.left(), blockRect.top(), 1.0, std::max<qreal>(1.0, blockRect.height()));
    const qreal x = blockRect.left() + line.cursorToX(local);
    const qreal y = blockRect.top() + line.y();
    return QRectF(x, y, 1.0, line.height());
}

QTextCursor NoteDocumentCore::cursorForDocumentPoint(const QPointF &point) const
{
    const int maxPosition = std::max(0, m_document->characterCount() - 1);
    int hit = m_document->documentLayout()->hitTest(point, Qt::FuzzyHit);
    if (hit < 0)
        hit = point.y() > m_document->size().height() ? maxPosition : 0;
    hit = std::clamp(hit, 0, maxPosition);
    QTextCursor cursor(m_document);
    cursor.setPosition(hit);
    return cursor;
}

QString NoteDocumentCore::anchorAtDocumentPoint(const QPointF &point) const
{
    const QString href = m_document->documentLayout()->anchorAt(point);
    if (href.isEmpty())
        return QString();
    const QUrl url(href);
    return isSafeLinkUrl(url) ? href : QString();
}

void NoteDocumentCore::mergeCurrentCharFormat(const QTextCharFormat &format)
{
    m_cursor.mergeCharFormat(format);
}

void NoteDocumentCore::setCurrentCharFormat(const QTextCharFormat &format)
{
    m_cursor.setCharFormat(format);
}

void NoteDocumentCore::resetAnchorEditState()
{
    m_anchorEditHref.clear();
    m_anchorEditAutoUrl = false;
}

void NoteDocumentCore::sanitizeDocumentAnchors()
{
    if (!m_document)
        return;
    struct BadAnchor
    {
        int start = 0;
        int length = 0;
        QTextCharFormat format;
    };
    QList<BadAnchor> bad;
    for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid())
                continue;
            const QTextCharFormat format = fragment.charFormat();
            if (!format.isAnchor())
                continue;
            const QString href = format.anchorHref();
            // Empty href is a named anchor (<a name="...">), which is safe
            // and must be preserved; only non-empty non-whitelisted hrefs are
            // stripped.
            if (href.isEmpty() || isAllowedHtmlHref(href))
                continue;
            bad.append({fragment.position(), fragment.length(), format});
        }
    }
    if (bad.isEmpty())
        return;
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    for (const BadAnchor &anchor : bad) {
        QTextCursor cursor(m_document);
        cursor.setPosition(anchor.start);
        cursor.setPosition(anchor.start + anchor.length, QTextCursor::KeepAnchor);
        if (anchor.format.isImageFormat()) {
            QTextImageFormat image = anchor.format.toImageFormat();
            image.setAnchor(false);
            image.setAnchorHref(QString());
            cursor.setCharFormat(image);
        } else {
            QTextCharFormat plain;
            plain.setAnchor(false);
            plain.setAnchorHref(QString());
            plain.setFontUnderline(false);
            plain.setForeground(m_palette.ink);
            cursor.mergeCharFormat(plain);
        }
    }
    edit.endEditBlock();
}

QList<NoteDocumentCore::AnchorEditSnapshot> NoteDocumentCore::collectAnchorEditSnapshots(
    int editStart, int editEnd, bool collapsedInsertion, int insertPosition) const
{
    QList<AnchorEditSnapshot> snapshots;
    if (!m_document)
        return snapshots;
    const int maxPosition = std::max(0, m_document->characterCount() - 1);
    const int clampedStart = std::clamp(editStart, 0, maxPosition);
    const int lastPosition = collapsedInsertion || editEnd <= editStart
        ? clampedStart
        : std::clamp(editEnd - 1, 0, maxPosition);
    QTextBlock block = m_document->findBlock(clampedStart);
    const QTextBlock last = m_document->findBlock(lastPosition);
    while (block.isValid()) {
        const int blockStart = block.position();
        const QString text = block.text();
        const QList<AnchorRun> runs = anchorRunsInBlock(block);
        for (const AnchorRun &run : runs) {
            const bool boundaryInsertion = collapsedInsertion
                && (insertPosition == run.start || insertPosition == run.end);
            const bool activeMatch = boundaryInsertion && !m_anchorEditHref.isEmpty()
                && insertPosition == run.end
                && (m_anchorEditAutoUrl || run.href == m_anchorEditHref);
            bool touched = false;
            if (collapsedInsertion) {
                touched = (insertPosition > run.start && insertPosition < run.end)
                    || activeMatch;
                if (boundaryInsertion && !touched) {
                    if (insertPosition != run.end)
                        continue;
                    const QString runText =
                        text.mid(run.start - blockStart, run.end - run.start);
                    QString normalized;
                    if (!linkTargetForToken(runText, &normalized)
                        || normalized != run.href) {
                        continue;
                    }
                    touched = true;
                }
            } else {
                touched = editEnd > run.start && editStart < run.end;
            }
            if (!touched)
                continue;
            const QString runText =
                text.mid(run.start - blockStart, run.end - run.start);
            QString normalized;
            bool autoUrl = linkTargetForToken(runText, &normalized)
                && normalized == run.href;
            if (activeMatch)
                autoUrl = m_anchorEditAutoUrl;
            if (boundaryInsertion && insertPosition == run.start && !autoUrl)
                continue;
            snapshots.append({run.start, run.end, run.href, autoUrl});
        }
        if (block == last)
            break;
        block = block.next();
    }
    return snapshots;
}

void NoteDocumentCore::synchronizeAnchorsAfterEdit(const QList<AnchorEditSnapshot> &snapshots,
                                                   int editStart, int editEnd,
                                                   int oldCharCount)
{
    if (snapshots.isEmpty() || m_syncingAnchors)
        return;
    const int maxPosition = std::max(0, m_document->characterCount() - 1);
    const int delta = m_document->characterCount() - oldCharCount;
    const int oldRemoved = std::max(0, editEnd - editStart);
    const int newInserted = std::max(0, oldRemoved + delta);
    const int insertedStart = std::clamp(editStart, 0, maxPosition);
    const int insertedEnd =
        std::clamp(insertedStart + newInserted, insertedStart, maxPosition);
    struct MappedAnchor
    {
        AnchorEditSnapshot snapshot;
        int start = 0;
        int end = 0;
    };
    QList<MappedAnchor> mapped;
    QList<QPair<int, int>> protectedRanges;
    for (const AnchorEditSnapshot &snapshot : snapshots) {
        int start = snapshot.start;
        int end = snapshot.end;
        if (editStart == editEnd) {
            const int position = editStart;
            if (start > position)
                start += delta;
            if (end >= position)
                end += delta;
        } else {
            if (start > editStart && start < editEnd)
                start = editStart;
            else if (start >= editEnd)
                start += delta;
            if (end <= editStart)
                end = snapshot.end;
            else if (end >= editEnd)
                end += delta;
            else
                end = editStart + newInserted;
        }
        start = std::clamp(start, 0, maxPosition);
        end = std::clamp(end, 0, maxPosition);
        if (end <= start)
            continue;
        mapped.append({snapshot, start, end});
        if (!snapshot.autoUrl)
            protectedRanges.append({start, end});
    }
    if (mapped.isEmpty())
        return;
    m_syncingAnchors = true;
    for (const MappedAnchor &item : mapped) {
        QTextCursor cursor(m_document);
        cursor.setPosition(item.start);
        cursor.setPosition(item.end, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(linkCharFormat(item.snapshot.href));
    }
    for (const MappedAnchor &item : mapped) {
        if (!item.snapshot.autoUrl)
            continue;
        synchronizeAutoUrlAnchor(item.start, item.end, protectedRanges);
    }
    m_syncingAnchors = false;
}

void NoteDocumentCore::synchronizeAutoUrlAnchor(int mappedStart, int mappedEnd,
                                                const QList<QPair<int, int>> &protectedRanges)
{
    const int maxPosition = std::max(0, m_document->characterCount() - 1);
    mappedStart = std::clamp(mappedStart, 0, maxPosition);
    mappedEnd = std::clamp(mappedEnd, mappedStart, maxPosition);
    if (mappedEnd <= mappedStart)
        return;
    QList<QPair<int, int>> keptSpans;
    QTextBlock block = m_document->findBlock(mappedStart);
    const QTextBlock last = m_document->findBlock(std::max(mappedStart, mappedEnd - 1));
    while (block.isValid()) {
        const int blockStart = block.position();
        const QString blockText = block.text();
        const int blockEnd = blockStart + static_cast<int>(blockText.size());
        if (blockStart < mappedEnd && blockEnd > mappedStart) {
            const QList<LinkSpan> spans = linkSpansInText(blockText);
            for (const LinkSpan &span : spans) {
                const int absoluteStart = blockStart + span.start;
                const int absoluteEnd = absoluteStart + span.length;
                if (absoluteEnd <= mappedStart || absoluteStart >= mappedEnd)
                    continue;
                QTextCursor cursor(block);
                cursor.setPosition(absoluteStart);
                cursor.setPosition(absoluteEnd, QTextCursor::KeepAnchor);
                cursor.mergeCharFormat(linkCharFormat(span.href));
                keptSpans.append({absoluteStart, absoluteEnd});
            }
        }
        if (block == last)
            break;
        block = block.next();
    }
    const bool keepPartialUrl = !m_anchorEditHref.isEmpty() && m_anchorEditAutoUrl;
    QList<QPair<int, int>> sortedProtected = protectedRanges;
    std::sort(sortedProtected.begin(), sortedProtected.end());
    int keptIndex = 0;
    int protectedIndex = 0;
    QTextCursor probeCursor(m_document);
    QTextCursor clearCursor(m_document);
    for (int position = mappedStart; position < mappedEnd; ++position) {
        while (keptIndex < keptSpans.size() && keptSpans.at(keptIndex).second <= position)
            ++keptIndex;
        if (keptIndex < keptSpans.size() && keptSpans.at(keptIndex).first <= position
            && position < keptSpans.at(keptIndex).second) {
            continue;
        }
        while (protectedIndex < sortedProtected.size()
               && sortedProtected.at(protectedIndex).second <= position) {
            ++protectedIndex;
        }
        if (protectedIndex < sortedProtected.size()
            && sortedProtected.at(protectedIndex).first <= position
            && position < sortedProtected.at(protectedIndex).second) {
            continue;
        }
        probeCursor.setPosition(position + 1);
        if (!probeCursor.charFormat().isAnchor())
            continue;
        const QTextBlock charBlock = m_document->findBlock(position);
        const int local = position - charBlock.position();
        if (local < 0 || local >= charBlock.text().size())
            continue;
        const QChar character = charBlock.text().at(local);
        if (keepPartialUrl && isAsciiUrlChar(character))
            continue;
        clearCursor.setPosition(position);
        clearCursor.setPosition(position + 1, QTextCursor::KeepAnchor);
        QTextCharFormat plain;
        plain.setAnchor(false);
        plain.setAnchorHref(QString());
        plain.setFontUnderline(false);
        plain.setForeground(m_palette.ink);
        clearCursor.mergeCharFormat(plain);
    }
}

void NoteDocumentCore::notifyCursorChanged(int oldPosition, int oldAnchor, bool oldHasSelection)
{
    if (m_cursor.position() == oldPosition && m_cursor.anchor() == oldAnchor)
        return;
    emit cursorPositionChanged();
    const bool nowHasSelection = m_cursor.hasSelection();
    if (nowHasSelection != oldHasSelection || nowHasSelection)
        emit selectionChanged();
}

void NoteDocumentCore::markEdited(bool formatChanged)
{
    if (!m_document->isModified())
        m_document->setModified(true);
    if (formatChanged)
        emit formatStateChanged();
    emit contentChanged();
    emit layoutChanged();
}

void NoteDocumentCore::setNoteColor(NoteColor color, const QString &customColor)
{
    const Theme::NotePalette oldPalette = m_palette;
    m_color = color;
    m_customColor = customColor;
    m_palette = Theme::notePalette(color, customColor);
    if (oldPalette.ink != m_palette.ink || oldPalette.secondary != m_palette.secondary
        || oldPalette.muted != m_palette.muted || oldPalette.link != m_palette.link) {
        applyInkColor(oldPalette, m_palette);
    }
    refreshTablePalette();
    emit layoutChanged();
}

void NoteDocumentCore::applyInkColor(const Theme::NotePalette &oldPalette,
                                     const Theme::NotePalette &newPalette)
{
    if (m_document->isEmpty())
        return;
    const QColor oldInk = oldPalette.ink;
    const QColor newInk = newPalette.ink;
    const QColor legacyDefault = Theme::textPrimary();
    const bool hadUndo = m_document->availableUndoSteps() > 0;
    const bool previous = m_document->isUndoRedoEnabled();
    if (!hadUndo)
        m_document->setUndoRedoEnabled(false);
    {
        const QSignalBlocker blocker(this);
        QTextCursor edit(m_document);
        edit.beginEditBlock();
        for (int position = 0; position < m_document->characterCount() - 1; ++position) {
            QTextCursor probe(m_document);
            probe.setPosition(position + 1);
            const QTextCharFormat characterFormat = probe.charFormat();
            if (characterFormat.isImageFormat())
                continue;
            const QBrush foreground = characterFormat.foreground();
            const QColor current = foreground.color();
            QTextCharFormat patch;
            auto sameColor = [](const QColor &left, const QColor &right) {
                return left.rgba() == right.rgba();
            };
            if (characterFormat.isAnchor() || (foreground.style() != Qt::NoBrush
                                               && sameColor(current, oldPalette.link))) {
                patch.setForeground(newPalette.link);
            } else if (foreground.style() != Qt::NoBrush
                       && sameColor(current, oldPalette.secondary)) {
                patch.setForeground(newPalette.secondary);
            } else if (foreground.style() != Qt::NoBrush
                       && sameColor(current, oldPalette.muted)) {
                patch.setForeground(newPalette.muted);
            } else {
                const bool unset = foreground.style() == Qt::NoBrush;
                if (!unset && !sameColor(current, oldInk) && !sameColor(current, legacyDefault)
                    && !sameColor(current, QColor(Qt::black))
                    && !sameColor(current, QColor(Qt::white))) {
                    continue;
                }
                patch.setForeground(newInk);
            }
            QTextCursor cursor(m_document);
            cursor.setPosition(position);
            cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(patch);
        }
        edit.endEditBlock();
    }
    if (!hadUndo) {
        m_document->setUndoRedoEnabled(previous);
        m_document->clearUndoRedoStacks();
        m_document->setModified(false);
    }
    emit contentChanged();
    emit layoutChanged();
}

QString NoteDocumentCore::effectiveFontFamily() const
{
    return m_fontFamily.isEmpty() ? m_defaultFontFamily : m_fontFamily;
}

QString NoteDocumentCore::bodyFontFamily() const
{
    return bodyFontFamilies().value(0, Theme::defaultFontFamily());
}

QStringList NoteDocumentCore::bodyFontFamilies() const
{
    return Theme::fontFamiliesFor(effectiveFontFamily());
}

bool NoteDocumentCore::applyLineHeight(QTextBlockFormat &format) const
{
    return applyBlockLineHeight(format, m_baseFontPointSize);
}

void NoteDocumentCore::setNoteFontFamily(const QString &family)
{
    m_fontFamily = family;
    applyFontFamily();
}

void NoteDocumentCore::setDefaultFontFamily(const QString &family)
{
    if (m_defaultFontFamily == family)
        return;
    m_defaultFontFamily = family;
    if (m_fontFamily.isEmpty())
        applyFontFamily();
}

void NoteDocumentCore::applyFontFamily()
{
    const QString family = bodyFontFamily();
    const QStringList targetFamilies = bodyFontFamilies();
    const QString previousFamily = m_appliedFontFamily;
    m_appliedFontFamily = family;

    QFont font = Theme::editorFont(m_baseFontPointSize);
    font.setFamilies(targetFamilies);
    m_document->setDefaultFont(font);

    if (!m_document->isEmpty() && previousFamily != family) {
        const bool hadUndo = m_document->availableUndoSteps() > 0;
        const bool undoEnabled = m_document->isUndoRedoEnabled();
        if (!hadUndo)
            m_document->setUndoRedoEnabled(false);
        {
            const QSignalBlocker blocker(this);
            QTextCursor edit(m_document);
            edit.beginEditBlock();
            for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
                const int end = block.position() + block.length() - 1;
                for (int position = block.position(); position < end; ++position) {
                    QTextCursor probe(m_document);
                    probe.setPosition(position + 1);
                    const QTextCharFormat format = probe.charFormat();
                    const QStringList families = format.fontFamilies().toStringList();
                    if (families.isEmpty())
                        continue;
                    const QString current = families.first();
                    if (isCodeCharFormat(format)
                        || hasVisibleBackground(block.blockFormat().background())
                        || isCodeBlockFormat(block.blockFormat())) {
                        continue;
                    }
                    if (current == family && families == targetFamilies)
                        continue;
                    QTextCursor cursor(m_document);
                    cursor.setPosition(position);
                    cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                    QTextCharFormat patch;
                    patch.setFontFamilies(targetFamilies);
                    cursor.mergeCharFormat(patch);
                }
            }
            edit.endEditBlock();
        }
        if (!hadUndo) {
            m_document->setUndoRedoEnabled(undoEnabled);
            m_document->clearUndoRedoStacks();
            m_document->setModified(false);
        }
    }
    m_document->markContentsDirty(0, m_document->characterCount());
    emit layoutChanged();
}

void NoteDocumentCore::setBaseFontPointSize(int pointSize)
{
    const qreal oldBase = m_baseFontPointSize;
    m_baseFontPointSize = std::clamp(pointSize, 10, 22);
    QFont font = Theme::editorFont(m_baseFontPointSize);
    font.setFamilies(bodyFontFamilies());
    m_document->setDefaultFont(font);

    if (m_document->isEmpty()) {
        const bool hadUndo = m_document->availableUndoSteps() > 0;
        const bool previous = m_document->isUndoRedoEnabled();
        if (!hadUndo)
            m_document->setUndoRedoEnabled(false);
        {
            QSignalBlocker blocker(this);
            normalizeBlockLayout();
        }
        if (!hadUndo) {
            m_document->setUndoRedoEnabled(previous);
            m_document->clearUndoRedoStacks();
            m_document->setModified(false);
        }
        emit layoutChanged();
        return;
    }

    const bool hadUndo = m_document->availableUndoSteps() > 0;
    const bool previous = m_document->isUndoRedoEnabled();
    if (!hadUndo)
        m_document->setUndoRedoEnabled(false);
    {
        const QSignalBlocker blocker(this);
        QTextCursor edit(m_document);
        edit.beginEditBlock();
        for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
            const QTextBlockFormat blockFormat = block.blockFormat();
            if (blockFormat.headingLevel() != 0) {
                applyParagraphFont(blockFormat.headingLevel(), block);
                continue;
            }
            if (hasVisibleBackground(blockFormat.background())
                || blockFormat.boolProperty(CodeBlockProperty)) {
                continue;
            }
            const int end = block.position() + block.length() - 1;
            for (int position = block.position(); position < end; ++position) {
                QTextCursor probe(m_document);
                probe.setPosition(position + 1);
                const qreal size = probe.charFormat().fontPointSize();
                if (size > 0 && !qFuzzyCompare(size, oldBase))
                    continue;
                QTextCursor cursor(m_document);
                cursor.setPosition(position);
                cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                QTextCharFormat format;
                format.setFontPointSize(m_baseFontPointSize);
                cursor.mergeCharFormat(format);
            }
        }
        normalizeBlockLayout();
        edit.endEditBlock();
    }
    if (!hadUndo) {
        m_document->setUndoRedoEnabled(previous);
        m_document->clearUndoRedoStacks();
        m_document->setModified(false);
    }
    applyTodoVisibility();
    emit layoutChanged();
    emit contentChanged();
}

void NoteDocumentCore::setLegacyLayout(bool legacy)
{
    m_legacyLayout = legacy;
}

void NoteDocumentCore::applyParagraphFont(int level, const QTextBlock &block)
{
    QTextCharFormat format;
    switch (level) {
    case 1:
        format.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale1));
        format.setFontWeight(QFont::Bold);
        break;
    case 2:
        format.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale2));
        format.setFontWeight(QFont::Bold);
        break;
    case 3:
        format.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale3));
        format.setFontWeight(QFont::Bold);
        break;
    default:
        format.setFontPointSize(m_baseFontPointSize);
        format.setFontWeight(QFont::Normal);
        break;
    }
    QTextCursor blockCursor(block);
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection()) {
        blockCursor.mergeCharFormat(format);
        return;
    }
    mergeCurrentCharFormat(format);
}

void NoteDocumentCore::migrateLegacyLayout()
{
    if (!m_legacyLayout)
        return;
    m_legacyLayout = false;
    const QHash<int, QTextTable *> tableForBlock = tableBlockMap(m_document);
    migrateLegacyTableHeaders(m_document);
    for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
        QTextBlockFormat blockFormat = block.blockFormat();
        const bool inTable = tableForBlock.contains(block.position());
        const bool codeBlock = !inTable && isCodeBlockFormat(blockFormat);
        const QString text = block.text();
        const bool todo = !inTable && !codeBlock && isTodoTextBlock(block);
        bool formatChanged = false;
        if (todo) {
            const qreal oldMargin = blockFormat.leftMargin();
            const int level = oldMargin < TodoGutter ? 0
                : std::clamp(qRound((oldMargin - TodoGutter) / LegacyTodoIndentStep), 0, MaxTodoLevel);
            const qreal newMargin = TodoGutter + level * TodoIndentStep;
            if (!qFuzzyCompare(blockFormat.leftMargin() + 1.0, newMargin + 1.0)) {
                blockFormat.setLeftMargin(newMargin);
                formatChanged = true;
            }
        }
        const bool legacyQuote = !inTable && !codeBlock && !todo
            && !hasVisibleBackground(blockFormat.background())
            && qFuzzyCompare(blockFormat.leftMargin() + 1.0, LegacyQuoteLeftMargin + 1.0)
            && !text.contains(QChar::ObjectReplacementCharacter);
        if (legacyQuote) {
            blockFormat.setLeftMargin(QuoteLeftMargin);
            formatChanged = true;
        }
        if (formatChanged) {
            QTextCursor cursor(block);
            cursor.setBlockFormat(blockFormat);
        }
        if (codeBlock)
            continue;
        if (!inTable && blockFormat.headingLevel() > 0) {
            applyParagraphFont(blockFormat.headingLevel(), block);
            continue;
        }
        const int end = block.position() + block.length() - 1;
        for (int position = block.position(); position < end; ++position) {
            QTextCursor probe(m_document);
            probe.setPosition(position + 1);
            const QTextCharFormat current = probe.charFormat();
            QTextCharFormat patch;
            bool changed = false;
            if (isCodeCharFormat(current)) {
                if (current.fontFamilies().toStringList() != Theme::codeFontFamilies()) {
                    patch.setFontFamilies(Theme::codeFontFamilies());
                    changed = true;
                }
                if (!qFuzzyCompare(current.fontPointSize() + 1.0, qreal(m_baseFontPointSize) + 1.0)) {
                    patch.setFontPointSize(m_baseFontPointSize);
                    changed = true;
                }
                if (!current.fontFixedPitch()) {
                    patch.setFontFixedPitch(true);
                    changed = true;
                }
                const QBrush background = current.background();
                if (background.style() != Qt::NoBrush
                    && background.color().alpha() > 0
                    && background.color().alpha() <= 32
                    && background.color().alpha() != 1) {
                    patch.setBackground(QColor(0, 0, 0, 1));
                    changed = true;
                }
            } else {
                const qreal size = current.fontPointSize();
                if (size > 0 && qAbs(size - 13.0) < 0.01 && m_baseFontPointSize != 13) {
                    patch.setFontPointSize(m_baseFontPointSize);
                    changed = true;
                }
            }
            if (legacyQuote && current.foreground().style() != Qt::NoBrush
                && current.foreground().color().rgba() == m_palette.secondary.rgba()) {
                patch.setForeground(m_palette.ink);
                changed = true;
            }
            if (changed) {
                QTextCursor cursor(m_document);
                cursor.setPosition(position);
                cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
                cursor.mergeCharFormat(patch);
            }
        }
    }
}

void NoteDocumentCore::normalizeBlockLayout()
{
    if (m_normalizingLayout)
        return;
    m_normalizingLayout = true;

    QHash<int, QTextTable *> tableForBlock = tableBlockMap(m_document);
    for (QTextTable *table : m_pendingTables)
        mapTableBlocks(table, m_document, tableForBlock);
    const QList<BlockLayoutEntry> entries = collectBlockLayoutEntries(m_document, tableForBlock);

    QList<LayoutRole> nextVisibleRole(entries.size());
    QList<bool> hasNextVisible(entries.size());
    bool sawNext = false;
    LayoutRole nextRole = LayoutRole::Body;
    for (int i = entries.size() - 1; i >= 0; --i) {
        nextVisibleRole[i] = nextRole;
        hasNextVisible[i] = sawNext;
        if (entries.at(i).visible) {
            nextRole = entries.at(i).role;
            sawNext = true;
        }
    }

    bool prevVisible = false;
    bool inTableRun = false;
    LayoutRole prevRole = LayoutRole::Body;
    for (int i = 0; i < entries.size(); ++i) {
        const BlockLayoutEntry &entry = entries.at(i);
        QTextBlockFormat format = entry.block.blockFormat();
        bool formatChanged = false;

        if (entry.inTable) {
            if (!inTableRun) {
                inTableRun = true;
                updateTableTopMargin(entry.table, prevVisible, prevRole);
            }
        } else if (inTableRun) {
            inTableRun = false;
            prevVisible = true;
            prevRole = LayoutRole::TableCell;
        }

        if (prepareBlockLayout(entry.role, format, m_baseFontPointSize))
            formatChanged = true;

        qreal topMargin = 0.0;
        qreal bottomMargin = 0.0;
        if (!entry.inTable && entry.visible) {
            if (entry.role == LayoutRole::Code) {
                const bool previousIsCode = prevVisible && prevRole == LayoutRole::Code;
                if (!previousIsCode) {
                    topMargin = (prevVisible ? bottomSpacingFor(prevRole) : 0.0)
                        + CodeBlockOuterMargin + CodeBlockPadding;
                }
                const bool nextIsCode = hasNextVisible.at(i)
                    && nextVisibleRole.at(i) == LayoutRole::Code;
                bottomMargin = nextIsCode ? 0.0 : CodeBlockPadding;
            } else if (prevVisible && prevRole == LayoutRole::Quote
                       && entry.role == LayoutRole::Quote) {
                topMargin = 0.0;
            } else if (prevVisible && prevRole == LayoutRole::Code) {
                topMargin = CodeBlockOuterMargin
                    + std::max(bottomSpacingFor(LayoutRole::Code), topSpacingFor(entry.role));
            } else if (prevVisible) {
                topMargin = std::max(bottomSpacingFor(prevRole), topSpacingFor(entry.role));
            } else {
                topMargin = topSpacingFor(entry.role);
            }
        }
        if (!qFuzzyCompare(format.topMargin() + 1.0, topMargin + 1.0)) {
            format.setTopMargin(topMargin);
            formatChanged = true;
        }
        if (!qFuzzyCompare(format.bottomMargin() + 1.0, bottomMargin + 1.0)) {
            format.setBottomMargin(bottomMargin);
            formatChanged = true;
        }
        if (formatChanged) {
            QTextCursor cursor(entry.block);
            cursor.setBlockFormat(format);
        }
        normalizeBlockCharFormat(entry.block, entry.role, m_palette.ink, m_palette.muted);

        if (!entry.inTable && entry.visible) {
            prevVisible = true;
            prevRole = entry.role;
        }
    }
    m_pendingTables.clear();
    m_normalizingLayout = false;
    if (!m_inCleanTransaction)
        emit layoutChanged();
}

void NoteDocumentCore::rememberTableBlocks(QTextTable *table)
{
    if (table && !m_pendingTables.contains(table))
        m_pendingTables.append(table);
}

void NoteDocumentCore::refreshTablePalette()
{
    const QColor codeFill(0, 0, 0, 1);
    bool needsUpdate = false;
    if (m_document->rootFrame()) {
        for (QTextFrame *frame : m_document->rootFrame()->childFrames()) {
            auto *table = qobject_cast<QTextTable *>(frame);
            if (!table)
                continue;
            const QTextTableFormat format = table->format().toTableFormat();
            if (format.borderBrush().color() != m_palette.separator)
                needsUpdate = true;
            for (int row = 0; row < table->rows() && !needsUpdate; ++row) {
                for (int column = 0; column < table->columns(); ++column) {
                    const QTextTableCellFormat cellFormat =
                        table->cellAt(row, column).format().toTableCellFormat();
                    if (!qFuzzyCompare(cellFormat.topPadding() + 1.0, 6.0)
                        || !qFuzzyCompare(cellFormat.leftPadding() + 1.0, 9.0)
                        || !qFuzzyCompare(cellFormat.topBorder() + 1.0, 2.0)
                        || cellFormat.topBorderBrush().color() != m_palette.separator) {
                        needsUpdate = true;
                        break;
                    }
                }
            }
            if (needsUpdate)
                break;
        }
    }
    if (!needsUpdate) {
        for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
            if (!isCodeBlockFormat(block.blockFormat()))
                continue;
            const QBrush background = block.blockFormat().background();
            if (background.style() == Qt::NoBrush || background.color() != codeFill) {
                needsUpdate = true;
                break;
            }
        }
    }
    if (!needsUpdate)
        return;

    const bool hadUndo = m_document->availableUndoSteps() > 0;
    const bool undoEnabled = m_document->isUndoRedoEnabled();
    if (!hadUndo)
        m_document->setUndoRedoEnabled(false);
    {
        const QSignalBlocker blocker(this);
        if (m_document->rootFrame()) {
            for (QTextFrame *frame : m_document->rootFrame()->childFrames()) {
                auto *table = qobject_cast<QTextTable *>(frame);
                if (!table)
                    continue;
                QTextTableFormat format = table->format().toTableFormat();
                if (format.borderBrush().color() != m_palette.separator || !format.borderCollapse()) {
                    format.setBorderBrush(m_palette.separator);
                    format.setBorderCollapse(true);
                    table->setFormat(format);
                }
                for (int row = 0; row < table->rows(); ++row) {
                    for (int column = 0; column < table->columns(); ++column) {
                        QTextTableCellFormat cellFormat =
                            table->cellAt(row, column).format().toTableCellFormat();
                        applyTableCellFormat(cellFormat, m_palette.separator);
                        table->cellAt(row, column).setFormat(cellFormat);
                    }
                }
            }
        }
        for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
            if (!isCodeBlockFormat(block.blockFormat()))
                continue;
            QTextBlockFormat blockFormat = block.blockFormat();
            if (blockFormat.background().color() == codeFill
                && blockFormat.background().style() != Qt::NoBrush) {
                continue;
            }
            blockFormat.setBackground(codeFill);
            QTextCursor cursor(block);
            cursor.setBlockFormat(blockFormat);
        }
    }
    if (!hadUndo) {
        m_document->setUndoRedoEnabled(undoEnabled);
        m_document->clearUndoRedoStacks();
        m_document->setModified(false);
    }
}

void NoteDocumentCore::runCleanDocumentTransaction(const std::function<void()> &edit)
{
    const bool previous = m_document->isUndoRedoEnabled();
    m_document->setUndoRedoEnabled(false);
    m_inCleanTransaction = true;
    {
        const QSignalBlocker blocker(this);
        edit();
        normalizeBlockLayout();
        normalizeInlineCodeSpaces();
    }
    m_inCleanTransaction = false;
    m_document->setUndoRedoEnabled(previous);
    m_document->clearUndoRedoStacks();
    m_document->setModified(false);
}

void NoteDocumentCore::loadHtml(const QString &html)
{
    m_todoPresence = TodoPresence::Unknown;
    m_codeBlockMode = false;
    m_appliedFontFamily.clear();
    resetAnchorEditState();
    clearImageResourceCache();
    if (html.trimmed().isEmpty()) {
        m_legacyLayout = false;
        runCleanDocumentTransaction([this] { clear(); });
        m_cursor = QTextCursor(m_document);
        applyTodoVisibility();
        if (!m_findQuery.isEmpty())
            updateFindMatches();
        emit cursorPositionChanged();
        emit selectionChanged();
        emit layoutChanged();
        return;
    }
    runCleanDocumentTransaction([this, &html] {
        m_document->setHtml(sanitizeHtml(html));
        sanitizeDocumentAnchors();
        migrateLegacyLayout();
    });
    applyTodoVisibility();
    refreshTablePalette();
    m_document->clearUndoRedoStacks();
    m_document->setModified(false);
    m_cursor = QTextCursor(m_document);
    if (!m_findQuery.isEmpty())
        updateFindMatches();
    emit cursorPositionChanged();
    emit selectionChanged();
    emit layoutChanged();
}

void NoteDocumentCore::clear()
{
    m_todoPresence = TodoPresence::Unknown;
    resetAnchorEditState();
    m_cursor = QTextCursor(m_document);
    m_document->clear();
    m_cursor = QTextCursor(m_document);
    m_todoPresence = TodoPresence::None;
}

void NoteDocumentCore::setPlainText(const QString &text)
{
    m_todoPresence = TodoPresence::Unknown;
    m_codeBlockMode = false;
    m_appliedFontFamily.clear();
    resetAnchorEditState();
    clearImageResourceCache();
    runCleanDocumentTransaction([this, &text] { m_document->setPlainText(text); });
    applyTodoVisibility();
    refreshTablePalette();
    m_document->clearUndoRedoStacks();
    m_document->setModified(false);
    m_cursor = QTextCursor(m_document);
    if (!m_findQuery.isEmpty())
        updateFindMatches();
    emit cursorPositionChanged();
    emit selectionChanged();
    emit layoutChanged();
}

QString NoteDocumentCore::toPlainText() const
{
    return m_document->toPlainText();
}

QString NoteDocumentCore::noteHtml() const
{
    return m_document->toHtml();
}

QString NoteDocumentCore::markdownInline(const QTextBlock &block, int skipChars,
                                         bool suppressBold) const
{
    QString result;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid())
            continue;
        const int fragmentStart = fragment.position() - block.position();
        const int fragmentEnd = fragmentStart + fragment.length();
        if (fragmentEnd <= skipChars)
            continue;
        const int localSkip = std::max(0, skipChars - fragmentStart);
        const QTextCharFormat format = fragment.charFormat();
        if (format.isImageFormat()) {
            const QTextImageFormat image = format.toImageFormat();
            QString target = image.name();
            const QUrl url(target);
            if (url.isLocalFile())
                target = url.toLocalFile();
            result += QStringLiteral("![](%1)").arg(markdownDestination(target));
            continue;
        }
        QString text = fragment.text().mid(localSkip);
        if (text.isEmpty())
            continue;
        if (isCodeCharFormat(format)) {
            text.replace(QChar::LineSeparator, QLatin1Char(' '));
            const QString delimiter(longestBacktickRun(text) + 1, QLatin1Char('`'));
            const bool pad = text.startsWith(QLatin1Char('`'))
                || text.endsWith(QLatin1Char('`'))
                || (text.startsWith(QLatin1Char(' ')) && text.endsWith(QLatin1Char(' '))
                    && text.trimmed().size() > 0);
            if (pad)
                result += delimiter + QLatin1Char(' ') + text + QLatin1Char(' ') + delimiter;
            else
                result += delimiter + text + delimiter;
            continue;
        }
        const QString escaped = escapeMarkdownInline(text);
        int start = 0;
        while (start < escaped.size() && escaped.at(start).isSpace())
            ++start;
        int end = escaped.size();
        while (end > start && escaped.at(end - 1).isSpace())
            --end;
        QString core = escaped.mid(start, end - start);
        if (!core.isEmpty()) {
            if (format.fontStrikeOut())
                core = QStringLiteral("~~") + core + QStringLiteral("~~");
            if (format.fontItalic())
                core = QLatin1Char('*') + core + QLatin1Char('*');
            if (!suppressBold && format.fontWeight() >= QFont::Bold)
                core = QStringLiteral("**") + core + QStringLiteral("**");
            if (format.fontUnderline() && !format.isAnchor())
                core = QStringLiteral("<u>") + core + QStringLiteral("</u>");
            if (format.isAnchor() && !format.anchorHref().isEmpty()) {
                core = QLatin1Char('[') + core + QStringLiteral("](")
                    + markdownDestination(format.anchorHref()) + QLatin1Char(')');
            }
        }
        result += escaped.left(start) + core + escaped.mid(end);
    }
    return result;
}

QString NoteDocumentCore::markdownTable(const QTextTable *table) const
{
    if (!table || table->rows() <= 0 || table->columns() <= 0)
        return QString();
    const int rows = table->rows();
    const int columns = table->columns();
    auto cellText = [this](const QTextTableCell &cell) {
        QStringList parts;
        for (QTextBlock block = cell.firstCursorPosition().block(); block.isValid();
             block = block.next()) {
            if (block.position() > cell.lastPosition())
                break;
            QString part = markdownInline(block);
            part.replace(QStringLiteral("  \n"), QStringLiteral("<br>"));
            part.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
            part.replace(QLatin1Char('|'), QStringLiteral("\\|"));
            parts.append(part);
        }
        return parts.join(QStringLiteral("<br>"));
    };
    auto rowLine = [&cellText, columns](int row, const QTextTable *source) {
        QStringList cells;
        for (int column = 0; column < columns; ++column)
            cells.append(QStringLiteral(" ") + cellText(source->cellAt(row, column)) + QLatin1Char(' '));
        return QStringLiteral("|") + cells.join(QLatin1Char('|')) + QLatin1Char('|');
    };
    QStringList lines;
    lines.append(rowLine(0, table));
    QStringList separators;
    for (int column = 0; column < columns; ++column) {
        const QTextBlock header = table->cellAt(0, column).firstCursorPosition().block();
        const Qt::Alignment alignment = header.blockFormat().alignment();
        if (alignment & Qt::AlignHCenter)
            separators.append(QStringLiteral(":---:"));
        else if (alignment & Qt::AlignRight)
            separators.append(QStringLiteral("---:"));
        else
            separators.append(QStringLiteral("---"));
    }
    lines.append(QStringLiteral("| ") + separators.join(QStringLiteral(" | "))
                 + QStringLiteral(" |"));
    for (int row = 1; row < rows; ++row)
        lines.append(rowLine(row, table));
    return lines.join(QLatin1Char('\n'));
}

QString NoteDocumentCore::noteMarkdown() const
{
    struct Item
    {
        QTextBlock block;
        QTextTable *table = nullptr;
    };
    QList<Item> items;
    if (QTextFrame *root = m_document->rootFrame()) {
        for (QTextFrame::iterator it = root->begin(); !it.atEnd(); ++it) {
            if (QTextFrame *frame = it.currentFrame()) {
                if (auto *table = qobject_cast<QTextTable *>(frame))
                    items.append({QTextBlock(), table});
            } else if (QTextBlock block = it.currentBlock(); block.isValid()) {
                items.append({block, nullptr});
            }
        }
    }

    QStringList lines;
    bool previousWasList = false;
    bool previousWasQuote = false;
    auto addBlock = [&](const QString &text) {
        if (text.isEmpty())
            return;
        if (!lines.isEmpty() && !lines.last().isEmpty())
            lines.append(QString());
        lines.append(text.split(QLatin1Char('\n')));
        previousWasList = false;
        previousWasQuote = false;
    };
    auto addListLine = [&](const QString &text) {
        if (!previousWasList && !lines.isEmpty() && !lines.last().isEmpty())
            lines.append(QString());
        lines.append(text);
        previousWasList = true;
        previousWasQuote = false;
    };
    auto addQuoteLines = [&](const QStringList &quoteLines) {
        if (!previousWasQuote && !lines.isEmpty() && !lines.last().isEmpty())
            lines.append(QString());
        lines.append(quoteLines);
        previousWasList = false;
        previousWasQuote = true;
    };

    for (int index = 0; index < items.size(); ++index) {
        const Item &item = items.at(index);
        if (item.table) {
            addBlock(markdownTable(item.table));
            continue;
        }
        const QTextBlock block = item.block;
        if (isCodeBlockFormat(block.blockFormat())) {
            QStringList codeLines;
            codeLines.append(block.text());
            while (index + 1 < items.size() && !items.at(index + 1).table
                   && isCodeBlockFormat(items.at(index + 1).block.blockFormat())) {
                ++index;
                codeLines.append(items.at(index).block.text());
            }
            const int fenceLength = std::max(3, longestBacktickRun(codeLines.join(QLatin1Char('\n'))) + 1);
            const QString fence(fenceLength, QLatin1Char('`'));
            addBlock(fence + QLatin1Char('\n') + codeLines.join(QLatin1Char('\n'))
                     + QLatin1Char('\n') + fence);
            continue;
        }
        if (block.text() == horizontalRuleText()) {
            addBlock(QStringLiteral("---"));
            continue;
        }
        const int headingLevel = block.blockFormat().headingLevel();
        if (headingLevel > 0) {
            QString headingText = markdownInline(block, 0, true);
            headingText.replace(QStringLiteral("  \n"), QStringLiteral("<br>"));
            headingText.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
            addBlock(QString(headingLevel, QLatin1Char('#')) + QLatin1Char(' ')
                     + headingText);
            continue;
        }
        if (isTodoBlock(block)) {
            const bool checked = block.text().startsWith(QStringLiteral("☑"));
            const QString indent(todoLevel(block) * 4, QLatin1Char(' '));
            const QString marker = checked ? QStringLiteral("- [x] ") : QStringLiteral("- [ ] ");
            const QStringList contentLines = markdownInline(block, 2).split(QLatin1Char('\n'));
            for (int lineIndex = 0; lineIndex < contentLines.size(); ++lineIndex) {
                const QString prefix = lineIndex == 0
                    ? indent + marker
                    : indent + QString(marker.size(), QLatin1Char(' '));
                addListLine(prefix + escapeMarkdownBlockStart(contentLines.at(lineIndex)));
            }
            continue;
        }
        if (QTextList *list = block.textList()) {
            const int level = std::max(1, list->format().indent());
            const QString indent((level - 1) * 4, QLatin1Char(' '));
            const int style = list->format().style();
            QString marker = QStringLiteral("- ");
            if (style == QTextListFormat::ListDecimal
                || style == QTextListFormat::ListLowerAlpha
                || style == QTextListFormat::ListUpperAlpha
                || style == QTextListFormat::ListLowerRoman
                || style == QTextListFormat::ListUpperRoman) {
                int number = 1;
                for (int itemIndex = 0; itemIndex < list->count(); ++itemIndex) {
                    if (list->item(itemIndex) == block) {
                        number = itemIndex + 1;
                        break;
                    }
                }
                marker = QString::number(number) + QStringLiteral(". ");
            }
            const QStringList contentLines = markdownInline(block).split(QLatin1Char('\n'));
            for (int lineIndex = 0; lineIndex < contentLines.size(); ++lineIndex) {
                const QString prefix = lineIndex == 0
                    ? indent + marker
                    : indent + QString(marker.size(), QLatin1Char(' '));
                addListLine(prefix + escapeMarkdownBlockStart(contentLines.at(lineIndex)));
            }
            continue;
        }
        if (isQuoteBlock(block)) {
            const QString content = markdownInline(block);
            QStringList quoteLines = content.isEmpty()
                ? QStringList() : content.split(QLatin1Char('\n'));
            if (quoteLines.isEmpty())
                quoteLines.append(QString());
            for (QString &line : quoteLines)
                line = QStringLiteral("> ") + escapeMarkdownBlockStart(line);
            addQuoteLines(quoteLines);
            continue;
        }
        const QString content = markdownInline(block);
        if (!content.isEmpty()) {
            QStringList contentLines = content.split(QLatin1Char('\n'));
            for (QString &line : contentLines)
                line = escapeMarkdownBlockStart(line);
            addBlock(contentLines.join(QLatin1Char('\n')));
        }
    }
    return lines.join(QLatin1Char('\n'));
}

void NoteDocumentCore::loadMarkdown(const QString &markdown)
{
    m_todoPresence = TodoPresence::Unknown;
    m_codeBlockMode = false;
    m_appliedFontFamily.clear();
    resetAnchorEditState();
    clearImageResourceCache();
    if (markdown.trimmed().isEmpty()) {
        m_legacyLayout = false;
        runCleanDocumentTransaction([this] { clear(); });
        m_cursor = QTextCursor(m_document);
        applyTodoVisibility();
        emit cursorPositionChanged();
        emit selectionChanged();
        emit layoutChanged();
        return;
    }
    runCleanDocumentTransaction([this, &markdown] {
        clear();
        QTextCursor cursor(m_document);
        cursor.movePosition(QTextCursor::Start);
        m_cursor = cursor;
        insertMarkdownText(markdown);
    });
    applyTodoVisibility();
    refreshTablePalette();
    m_document->clearUndoRedoStacks();
    m_document->setModified(false);
    if (!m_findQuery.isEmpty())
        updateFindMatches();
    emit cursorPositionChanged();
    emit selectionChanged();
    emit layoutChanged();
}

void NoteDocumentCore::replaceSelectionWithMarkdown(const QString &markdown)
{
    QTextCursor cursor = m_cursor;
    if (!cursor.hasSelection() || markdown.trimmed().isEmpty())
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    const int editStart = cursor.selectionStart();
    const int editEnd = cursor.selectionEnd();
    const QList<AnchorEditSnapshot> snapshots =
        collectAnchorEditSnapshots(editStart, editEnd, false, editStart);
    for (const AnchorEditSnapshot &snapshot : snapshots) {
        const bool wholeAnchor = editStart <= snapshot.start && editEnd >= snapshot.end;
        if (!snapshot.autoUrl || wholeAnchor) {
            m_anchorEditHref = snapshot.href;
            m_anchorEditAutoUrl = snapshot.autoUrl;
            break;
        }
    }
    const int oldCharCount = m_document->characterCount();
    cursor.beginEditBlock();
    cursor.removeSelectedText();
    m_cursor = cursor;
    insertMarkdownText(markdown);
    cursor.endEditBlock();
    synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces(editStart, m_cursor.position());
    markEdited(true);
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

void NoteDocumentCore::insertPlainText(const QString &text)
{
    if (m_readOnly || text.isEmpty())
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    const QTextCursor beforeCursor = m_cursor;
    const int editStart = beforeCursor.selectionStart();
    const int editEnd = beforeCursor.selectionEnd();
    const bool collapsed = !beforeCursor.hasSelection();
    const int insertPosition = beforeCursor.position();
    const QList<AnchorEditSnapshot> snapshots =
        collectAnchorEditSnapshots(editStart, editEnd, collapsed, insertPosition);
    if (!collapsed && !snapshots.isEmpty()) {
        for (const AnchorEditSnapshot &snapshot : snapshots) {
            const bool wholeAnchor = editStart <= snapshot.start && editEnd >= snapshot.end;
            if (!snapshot.autoUrl || wholeAnchor) {
                m_anchorEditHref = snapshot.href;
                m_anchorEditAutoUrl = snapshot.autoUrl;
                break;
            }
        }
    }
    const int oldCharCount = m_document->characterCount();
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    preparePlainInputAfterLink();
    m_cursor.insertText(text, m_cursor.charFormat());
    synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces(beforeCursor.block().position(), m_cursor.position());
    edit.endEditBlock();
    markEdited(false);
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

void NoteDocumentCore::insertMarkdownText(const QString &text)
{
    static const QRegularExpression numberPrefix(QStringLiteral("^\\d+\\. "));
    static const QRegularExpression headingPrefix(QStringLiteral("^(#{1,6})\\s+"));

    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();

    QTextCursor cursor = m_cursor;
    cursor.beginEditBlock();

    const QStringList lines = text.split(QLatin1Char('\n'));
    bool inFence = false;
    bool first = true;
    bool reuseCursorBlock = false;
    for (int index = 0; index < lines.size(); ++index) {
        const QString &raw = lines.at(index);
        const QString line = raw.trimmed();
        if (line.isEmpty() && !inFence)
            continue;
        if (line.startsWith(QStringLiteral("```"))) {
            inFence = !inFence;
            continue;
        }
        if (!inFence && index + 1 < lines.size() && line.contains(QLatin1Char('|'))
            && isMarkdownTableSeparator(lines.at(index + 1))) {
            if (!first)
                cursor.movePosition(QTextCursor::EndOfBlock);
            first = false;
            if (insertMarkdownTable(lines, index, cursor)) {
                reuseCursorBlock = true;
                continue;
            }
        }

        if (!first && !(reuseCursorBlock && cursor.block().text().isEmpty())) {
            cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
        }
        reuseCursorBlock = false;
        first = false;

        MarkdownBlock kind = MarkdownBlock::Body;
        QString content = raw;
        bool todoChecked = false;
        if (inFence) {
            kind = MarkdownBlock::Code;
        } else if (const QRegularExpressionMatch match = headingPrefix.match(line); match.hasMatch()) {
            const int level = match.captured(1).size();
            kind = level <= 1 ? MarkdownBlock::Heading1
                              : level == 2 ? MarkdownBlock::Heading2 : MarkdownBlock::Heading3;
            content = line.mid(match.capturedLength());
        } else if (line.startsWith(QStringLiteral("- [ ] ")) || line.startsWith(QStringLiteral("* [ ] "))
                   || line.startsWith(QStringLiteral("- [x] ")) || line.startsWith(QStringLiteral("* [x] "))
                   || line.startsWith(QStringLiteral("- [X] ")) || line.startsWith(QStringLiteral("* [X] "))) {
            kind = MarkdownBlock::Todo;
            todoChecked = line.contains(QStringLiteral("[x] "))
                || line.contains(QStringLiteral("[X] "));
            content = line.mid(6);
        } else if (line.startsWith(QStringLiteral("- ")) || line.startsWith(QStringLiteral("* "))
                   || line.startsWith(QStringLiteral("+ "))) {
            kind = MarkdownBlock::Bullet;
            content = line.mid(2);
        } else if (const QRegularExpressionMatch match = numberPrefix.match(line); match.hasMatch()) {
            kind = MarkdownBlock::Number;
            content = line.mid(match.capturedLength());
        } else if (line.startsWith(QStringLiteral("[ ] ")) || line.startsWith(QStringLiteral("[x] "))
                   || line.startsWith(QStringLiteral("[X] "))) {
            kind = MarkdownBlock::Todo;
            todoChecked = line.startsWith(QStringLiteral("[x] "))
                || line.startsWith(QStringLiteral("[X] "));
            content = line.mid(4);
        } else if (line.startsWith(QStringLiteral("> "))) {
            kind = MarkdownBlock::Quote;
            content = line.mid(2);
        } else if (line == QStringLiteral("---") || line == QStringLiteral("***")) {
            kind = MarkdownBlock::Rule;
            content.clear();
        }

        QTextCharFormat neutral;
        cursor.setCharFormat(neutral);
        applyMarkdownBlock(cursor, kind, m_baseFontPointSize);

        QTextCharFormat base;
        base.setFontFamilies(bodyFontFamilies());
        base.setFontPointSize(m_baseFontPointSize);
        base.setForeground(m_palette.ink);
        switch (kind) {
        case MarkdownBlock::Heading1:
            base.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale1));
            base.setFontWeight(QFont::Bold);
            break;
        case MarkdownBlock::Heading2:
            base.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale2));
            base.setFontWeight(QFont::Bold);
            break;
        case MarkdownBlock::Heading3:
            base.setFontPointSize(qRound(m_baseFontPointSize * HeadingScale3));
            base.setFontWeight(QFont::Bold);
            break;
        case MarkdownBlock::Code:
            base.setFontFamilies(Theme::codeFontFamilies());
            base.setFontPointSize(CodeBlockPointSize);
            base.setFontFixedPitch(true);
            break;
        default:
            break;
        }

        if (kind == MarkdownBlock::Code) {
            cursor.insertText(content, base);
        } else if (kind == MarkdownBlock::Rule) {
            QTextCharFormat rule = base;
            rule.setForeground(QColor(0, 0, 0, 0));
            cursor.insertText(horizontalRuleText(), rule);
        } else {
            if (kind == MarkdownBlock::Todo) {
                QTextCharFormat glyph = base;
                glyph.setForeground(QColor(0, 0, 0, 0));
                cursor.insertText(todoChecked ? QStringLiteral("☑") : QStringLiteral("☐"), glyph);
                cursor.insertText(QStringLiteral(" "), base);
                QTextBlockFormat todoFormat = cursor.blockFormat();
                todoFormat.setLeftMargin(std::max<qreal>(todoFormat.leftMargin(), TodoGutter));
                applyLineHeight(todoFormat);
                cursor.setBlockFormat(todoFormat);
            }
            insertMarkdownInline(cursor, content, base);
        }
    }

    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    sanitizeDocumentAnchors();
    cursor.endEditBlock();
    m_cursor = cursor;
    normalizeEmptyDocument();
    markEdited(true);
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

bool NoteDocumentCore::insertMarkdownTable(const QStringList &lines, int &index, QTextCursor &cursor)
{
    const QStringList header = splitMarkdownTableRow(lines.at(index));
    const QStringList separators = splitMarkdownTableRow(lines.at(index + 1));
    if (header.isEmpty())
        return false;

    if (cursor.hasSelection())
        cursor.removeSelectedText();
    if (!cursor.block().text().isEmpty())
        cursor.movePosition(QTextCursor::EndOfBlock);

    QList<QStringList> rows;
    int next = index + 2;
    while (next < lines.size()) {
        const QString line = lines.at(next).trimmed();
        if (line.isEmpty() || !line.contains(QLatin1Char('|')))
            break;
        rows.append(splitMarkdownTableRow(line));
        ++next;
    }

    int columns = header.size();
    for (const QStringList &row : rows)
        columns = std::max(columns, int(row.size()));
    columns = std::min(columns, 12);
    if (columns <= 0)
        return false;

    QTextTableFormat format;
    format.setBorder(1);
    format.setBorderBrush(m_palette.separator);
    format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    format.setBorderCollapse(true);
    format.setCellPadding(0);
    format.setCellSpacing(0);
    format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    format.setHeaderRowCount(1);
    QTextTable *table = cursor.insertTable(rows.size() + 1, columns, format);

    auto fillCell = [this, table, &separators](int row, int column, const QString &value) {
        const QTextTableCell cell = table->cellAt(row, column);
        QTextTableCellFormat cellFormat = cell.format().toTableCellFormat();
        applyTableCellFormat(cellFormat, m_palette.separator);
        table->cellAt(row, column).setFormat(cellFormat);

        QTextCursor cellCursor = cell.firstCursorPosition();
        QTextBlockFormat blockFormat = cellCursor.blockFormat();
        blockFormat.setAlignment(column < separators.size()
                                     ? markdownColumnAlignment(separators.at(column))
                                     : Qt::AlignLeft);
        applyLineHeight(blockFormat);
        cellCursor.setBlockFormat(blockFormat);

        QTextCharFormat charFormat;
        charFormat.setFontPointSize(m_baseFontPointSize);
        charFormat.setFontFamilies(bodyFontFamilies());
        charFormat.setFontWeight(QFont::Normal);
        charFormat.setForeground(m_palette.ink);
        insertMarkdownInline(cellCursor, value, charFormat);
    };

    for (int column = 0; column < columns; ++column)
        fillCell(0, column, header.value(column));
    for (int row = 0; row < rows.size(); ++row) {
        for (int column = 0; column < columns; ++column)
            fillCell(row + 1, column, rows.at(row).value(column));
    }
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);

    QTextCursor after(m_document);
    after.setPosition(std::min(table->lastPosition() + 1, m_document->characterCount() - 1));
    if (!after.atEnd())
        after.movePosition(QTextCursor::StartOfBlock);
    QTextBlockFormat afterFormat = after.blockFormat();
    if (applyLineHeight(afterFormat))
        after.setBlockFormat(afterFormat);
    cursor = after;
    index = next - 1;
    return true;
}

void NoteDocumentCore::insertMarkdownInline(QTextCursor &cursor, const QString &text,
                                            const QTextCharFormat &base)
{
    static const QRegularExpression pattern(QStringLiteral(
        "(\\*\\*(.+?)\\*\\*)"                      // 1,2 bold
        "|(\\*(.+?)\\*)"                           // 3,4 italic
        "|(~~(.+?)~~)"                             // 5,6 strikethrough
        "|(`([^`\\n]+)`)"                          // 7,8 inline code
        "|(\\[([^\\]\\n]+)\\]\\(([^)\\n]+)\\))")); // 9,10,11 link

    int offset = 0;
    auto matches = pattern.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        if (match.capturedStart() > offset) {
            insertTextWithLinks(cursor, text.mid(offset, match.capturedStart() - offset), base);
        }

        QTextCharFormat format = base;
        if (!match.captured(2).isEmpty()) {
            format.setFontWeight(QFont::Bold);
            insertTextWithLinks(cursor, match.captured(2), format);
        } else if (!match.captured(4).isEmpty()) {
            format.setFontItalic(true);
            insertTextWithLinks(cursor, match.captured(4), format);
        } else if (!match.captured(6).isEmpty()) {
            format.setFontStrikeOut(true);
            insertTextWithLinks(cursor, match.captured(6), format);
        } else if (!match.captured(8).isEmpty()) {
            format.setFontFamilies(Theme::codeFontFamilies());
            format.setFontPointSize(m_baseFontPointSize);
            format.setFontFixedPitch(true);
            format.setBackground(QColor(0, 0, 0, 1));
            cursor.insertText(match.captured(8), format);
        } else if (!match.captured(10).isEmpty()) {
            const QUrl url(match.captured(11));
            if (isSafeLinkUrl(url)) {
                format.merge(makeLinkCharFormat(url.toString(), m_palette.link));
                cursor.insertText(match.captured(10), format);
            } else {
                cursor.insertText(match.captured(0), base);
            }
        }
        offset = match.capturedEnd();
    }
    if (offset < text.size())
        insertTextWithLinks(cursor, text.mid(offset), base);
}

void NoteDocumentCore::insertTextWithLinks(QTextCursor &cursor, const QString &text,
                                           const QTextCharFormat &base)
{
    if (text.isEmpty())
        return;
    const QList<LinkSpan> spans = linkSpansInText(text);
    if (spans.isEmpty()) {
        cursor.insertText(text, base);
        return;
    }
    int offset = 0;
    for (const LinkSpan &span : spans) {
        if (span.start > offset)
            cursor.insertText(text.mid(offset, span.start - offset), base);
        QTextCharFormat format = base;
        format.merge(makeLinkCharFormat(span.href, m_palette.link));
        cursor.insertText(text.mid(span.start, span.length), format);
        offset = span.start + span.length;
    }
    if (offset < text.size())
        cursor.insertText(text.mid(offset), base);
}

QTextCharFormat NoteDocumentCore::linkCharFormat(const QString &href) const
{
    return makeLinkCharFormat(href, m_palette.link);
}

void NoteDocumentCore::insertPastedLink(const QString &label, const QString &href)
{
    QTextCursor cursor = m_cursor;
    cursor.beginEditBlock();
    QTextCharFormat format = cursor.charFormat();
    format.merge(linkCharFormat(href));
    cursor.insertText(label, format);
    m_cursor = cursor;
    resetLinkCharFormat();
    normalizeBlockLayout();
    applyTodoVisibility();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    markEdited(true);
}

bool NoteDocumentCore::tryAutoLinkBeforeCursor()
{
    if (inCodeBlock())
        return false;
    QTextCursor cursor = m_cursor;
    if (cursor.hasSelection())
        return false;
    const QTextBlock block = cursor.block();
    const QString text = block.text();
    const int end = cursor.positionInBlock();
    int start = end;
    while (start > 0) {
        const QChar character = text.at(start - 1);
        if (character.isSpace()
            || QStringLiteral("([<{\"'（《【“‘，。；：！？、）》】”’").contains(character)) {
            break;
        }
        --start;
    }
    QString token = text.mid(start, end - start);
    while (!token.isEmpty()
           && QStringLiteral(".,;:!?)]}>\"'，。；：！？、）》】”’").contains(token.back())) {
        token.chop(1);
    }
    if (token.size() < 4)
        return false;

    QString href;
    if (!linkTargetForToken(token, &href))
        return false;

    QTextCursor startProbe(m_document);
    startProbe.setPosition(block.position() + start + 1);
    if (startProbe.charFormat().isAnchor())
        return false;
    QTextCursor probe(m_document);
    probe.setPosition(block.position() + end);
    if (probe.charFormat().isAnchor())
        return false;

    QTextCursor linkCursor(block);
    linkCursor.setPosition(block.position() + start);
    linkCursor.setPosition(block.position() + start + token.size(), QTextCursor::KeepAnchor);
    linkCursor.mergeCharFormat(linkCharFormat(href));
    resetLinkCharFormat();
    emit contentChanged();
    emit layoutChanged();
    return true;
}

void NoteDocumentCore::resetLinkCharFormat()
{
    QTextCharFormat plain = currentCharFormat();
    plain.setAnchor(false);
    plain.setAnchorHref(QString());
    plain.setFontUnderline(false);
    plain.setForeground(m_palette.ink);
    setCurrentCharFormat(plain);
}

bool NoteDocumentCore::atLinkEndBoundary() const
{
    const QTextCursor cursor = m_cursor;
    if (cursor.hasSelection())
        return false;
    const int position = cursor.position();
    const QTextBlock block = cursor.block();
    if (position <= block.position())
        return false;
    QTextCursor previous(m_document);
    previous.setPosition(position);
    if (!previous.charFormat().isAnchor())
        return false;
    const int blockTextEnd = block.position() + block.text().size();
    if (position < blockTextEnd) {
        QTextCursor next(m_document);
        next.setPosition(position + 1);
        if (next.charFormat().isAnchor())
            return false;
    }
    return true;
}

void NoteDocumentCore::preparePlainInputAfterLink()
{
    if (atLinkEndBoundary())
        resetLinkCharFormat();
}

bool NoteDocumentCore::shouldInsertCjkLatinSpace(char32_t next) const
{
    const QTextCursor cursor = m_cursor;
    if (m_readOnly || isCodeBlockText(cursor.block()))
        return false;
    if (cursor.hasSelection())
        return false;
    const QString text = cursor.block().text();
    const int position = cursor.positionInBlock();
    if (position <= 0 || position > text.size())
        return false;
    return needsCjkLatinSpace(codePointBefore(text, position), next);
}

bool NoteDocumentCore::tryInlineMarkdownAfterTyping(const QString &marker,
                                                    const std::function<void()> &apply)
{
    QTextCursor cursor = m_cursor;
    const QTextBlock block = cursor.block();
    const QString text = block.text();
    const int position = cursor.positionInBlock();
    if (position < marker.size() * 2)
        return false;
    const int closeStart = position - marker.size();
    if (text.mid(closeStart, marker.size()) != marker)
        return false;
    const int openStart = text.lastIndexOf(marker, closeStart - 1);
    if (openStart < 0 || openStart + marker.size() >= closeStart)
        return false;
    const QString content = text.mid(openStart + marker.size(), closeStart - openStart - marker.size());
    if (content.isEmpty())
        return false;

    QTextCursor edit(m_document);
    edit.beginEditBlock();
    QTextCursor removeClose(block);
    removeClose.setPosition(block.position() + closeStart);
    removeClose.setPosition(block.position() + closeStart + marker.size(), QTextCursor::KeepAnchor);
    removeClose.removeSelectedText();
    QTextCursor removeOpen(m_document);
    removeOpen.setPosition(block.position() + openStart);
    removeOpen.setPosition(block.position() + openStart + marker.size(), QTextCursor::KeepAnchor);
    removeOpen.removeSelectedText();

    const int contentStart = block.position() + openStart;
    QTextCursor contentCursor(m_document);
    contentCursor.setPosition(contentStart);
    contentCursor.setPosition(contentStart + content.size(), QTextCursor::KeepAnchor);
    m_cursor = contentCursor;
    apply();

    QTextCursor after = m_cursor;
    if (after.hasSelection())
        after.setPosition(after.selectionEnd());
    else
        after.setPosition(contentStart + content.size());
    m_cursor = after;
    edit.endEditBlock();
    return true;
}

void NoteDocumentCore::selectAll()
{
    if (m_readOnly) {
        // View mode still allows copy/select all, matching the old editor.
    }
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    m_cursor.select(QTextCursor::Document);
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

QString NoteDocumentCore::selectedText() const
{
    return m_cursor.hasSelection() ? m_cursor.selectedText() : QString();
}

void NoteDocumentCore::copy()
{
    if (!m_cursor.hasSelection())
        return;
    auto *mime = new QMimeData;
    mime->setText(m_cursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n')));
    QTextDocument fragmentDocument;
    fragmentDocument.setDefaultFont(m_document->defaultFont());
    QTextCursor fragmentCursor(&fragmentDocument);
    fragmentCursor.insertFragment(QTextDocumentFragment(m_cursor));
    mime->setHtml(fragmentDocument.toHtml());
    QGuiApplication::clipboard()->setMimeData(mime);
}

void NoteDocumentCore::cut()
{
    if (m_readOnly || !m_cursor.hasSelection())
        return;
    copy();
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    const int editStart = m_cursor.selectionStart();
    const int editEnd = m_cursor.selectionEnd();
    const QList<AnchorEditSnapshot> snapshots =
        collectAnchorEditSnapshots(editStart, editEnd, false, editStart);
    const int oldCharCount = m_document->characterCount();
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    m_cursor.removeSelectedText();
    synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
    normalizeBlockLayout();
    applyTodoVisibility();
    normalizeInlineCodeSpaces(editStart, m_cursor.position());
    edit.endEditBlock();
    markEdited(true);
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

void NoteDocumentCore::copyMarkdown() const
{
    QGuiApplication::clipboard()->setText(noteMarkdown());
}

void NoteDocumentCore::paste()
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (mime)
        insertMimeData(mime);
}

bool NoteDocumentCore::canInsertMimeData(const QMimeData *source) const
{
    if (!source)
        return false;
    return source->hasImage() || source->hasUrls() || source->hasHtml() || source->hasText();
}

bool NoteDocumentCore::insertMimeData(const QMimeData *source)
{
    if (!source || m_readOnly)
        return false;
    if (source->hasImage()) {
        const QImage image = qvariant_cast<QImage>(source->imageData());
        if (!image.isNull()) {
            emit imagePasted(image);
            return true;
        }
    }
    if (source->hasUrls()) {
        bool inserted = false;
        for (const QUrl &url : source->urls()) {
            if (!url.isLocalFile())
                continue;
            const QString path = url.toLocalFile();
            const QString suffix = QFileInfo(path).suffix().toLower();
            if (suffix == QLatin1String("png") || suffix == QLatin1String("jpg")
                || suffix == QLatin1String("jpeg") || suffix == QLatin1String("webp")
                || suffix == QLatin1String("gif")) {
                emit imageFileRequested(path);
                inserted = true;
            }
        }
        if (inserted)
            return true;
    }

    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    const QTextCursor beforeCursor = m_cursor;
    const int editStart = beforeCursor.selectionStart();
    const int editEnd = beforeCursor.selectionEnd();
    const bool collapsedInsertion = !beforeCursor.hasSelection();
    const int insertPosition = beforeCursor.position();
    resetAnchorEditState();
    const QList<AnchorEditSnapshot> snapshots =
        collectAnchorEditSnapshots(editStart, editEnd, collapsedInsertion, insertPosition);
    if (!collapsedInsertion && !snapshots.isEmpty()) {
        for (const AnchorEditSnapshot &snapshot : snapshots) {
            const bool wholeAnchor = editStart <= snapshot.start && editEnd >= snapshot.end;
            if (!snapshot.autoUrl || wholeAnchor) {
                m_anchorEditHref = snapshot.href;
                m_anchorEditAutoUrl = snapshot.autoUrl;
                break;
            }
        }
    }
    const int oldCharCount = m_document->characterCount();

    if (source->hasText() && !inCodeBlock() && looksLikeMarkdown(source->text())) {
        insertMarkdownText(source->text());
        synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
        normalizeBlockLayout();
        normalizeInlineCodeSpaces(editStart, m_cursor.position());
        notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
        return true;
    }
    if (source->hasHtml()) {
        QTextCursor edit(m_document);
        edit.beginEditBlock();
        preparePlainInputAfterLink();
        m_cursor.insertHtml(sanitizeHtml(source->html()));
        sanitizeDocumentAnchors();
        synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
        normalizeBlockLayout();
        normalizeInlineCodeSpaces(editStart, m_cursor.position());
        edit.endEditBlock();
        markEdited(true);
        notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
        return true;
    }
    if (source->hasText() && !inCodeBlock()) {
        QString label;
        QString href;
        if (pastedLinkTarget(source->text(), &label, &href)) {
            insertPastedLink(label, href);
            synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
            normalizeBlockLayout();
            normalizeInlineCodeSpaces(editStart, m_cursor.position());
            notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
            return true;
        }
    }
    if (source->hasText()) {
        QTextCursor edit(m_document);
        edit.beginEditBlock();
        const bool targetCode = inCodeBlock();
        preparePlainInputAfterLink();
        QTextCharFormat insertFormat = m_cursor.charFormat();
        // A fresh document cursor has no explicit foreground brush; the Widgets
        // editor initializes its current format to palette ink. Keep plain
        // pastes consistent instead of inserting default black text.
        if (insertFormat.foreground().style() == Qt::NoBrush)
            insertFormat.setForeground(m_palette.ink);
        const int rangeStart = m_cursor.selectionStart();
        m_cursor.insertText(source->text(), insertFormat);
        const int rangeEnd = m_cursor.position();
        if (!targetCode) {
            const bool linked = linkifyRange(m_document, rangeStart, rangeEnd, m_palette.link);
            if (linked || insertFormat.isAnchor()) {
                QTextCharFormat desired = insertFormat;
                if (desired.isAnchor()) {
                    desired.setAnchor(false);
                    desired.setAnchorHref(QString());
                    desired.setFontUnderline(false);
                    desired.setForeground(m_palette.ink);
                }
                setCurrentCharFormat(desired);
            }
        }
        synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);
        normalizeBlockLayout();
        applyTodoVisibility();
        normalizeInlineCodeSpaces(editStart, m_cursor.position());
        edit.endEditBlock();
        markEdited(true);
        notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
        return true;
    }
    return false;
}

void NoteDocumentCore::clearImageResourceCache()
{
    if (auto *impl = static_cast<NoteDocumentImpl *>(m_document))
        impl->clearImageCache();
}

void NoteDocumentCore::undo()
{
    if (!m_document->isUndoRedoEnabled() || m_document->availableUndoSteps() <= 0)
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    m_todoPresence = TodoPresence::Unknown;
    m_document->undo();
    applyTodoVisibility();
    if (!m_findQuery.isEmpty())
        updateFindMatches();
    emit contentChanged();
    emit formatStateChanged();
    emit layoutChanged();
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

void NoteDocumentCore::redo()
{
    if (!m_document->isUndoRedoEnabled())
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    m_todoPresence = TodoPresence::Unknown;
    m_document->redo();
    applyTodoVisibility();
    if (!m_findQuery.isEmpty())
        updateFindMatches();
    emit contentChanged();
    emit formatStateChanged();
    emit layoutChanged();
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

void NoteDocumentCore::markClean()
{
    m_document->setModified(false);
}

void NoteDocumentCore::setTextAlignment(Qt::Alignment alignment)
{
    QTextCursor cursor = m_cursor;
    int end = cursor.selectionEnd();
    if (end > cursor.selectionStart() && m_document->findBlock(end).position() == end)
        --end;
    QTextBlock block = m_document->findBlock(cursor.selectionStart());
    const QTextBlock lastBlock = m_document->findBlock(end);
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    for (; block.isValid(); block = block.next()) {
        QTextCursor blockCursor(block);
        QTextBlockFormat format = blockCursor.blockFormat();
        format.setAlignment(alignment & HorizontalAlignmentMask);
        applyLineHeight(format);
        blockCursor.setBlockFormat(format);
        if (block == lastBlock)
            break;
    }
    edit.endEditBlock();
    markEdited(true);
}

Qt::Alignment NoteDocumentCore::textAlignment() const
{
    return m_cursor.blockFormat().alignment() & HorizontalAlignmentMask;
}

void NoteDocumentCore::toggleBold()
{
    QTextCharFormat format;
    format.setFontWeight(bold() ? QFont::Normal : QFont::Bold);
    mergeCurrentCharFormat(format);
    markEdited(true);
}

void NoteDocumentCore::toggleItalic()
{
    QTextCharFormat format;
    format.setFontItalic(!italic());
    mergeCurrentCharFormat(format);
    markEdited(true);
}

void NoteDocumentCore::toggleUnderline()
{
    QTextCharFormat format;
    format.setFontUnderline(!underline());
    mergeCurrentCharFormat(format);
    markEdited(true);
}

void NoteDocumentCore::toggleStrike()
{
    QTextCharFormat format;
    format.setFontStrikeOut(!strike());
    mergeCurrentCharFormat(format);
    markEdited(true);
}

bool NoteDocumentCore::bold() const
{
    return m_cursor.charFormat().fontWeight() >= QFont::Bold;
}

bool NoteDocumentCore::italic() const
{
    return m_cursor.charFormat().fontItalic();
}

bool NoteDocumentCore::underline() const
{
    return m_cursor.charFormat().fontUnderline();
}

bool NoteDocumentCore::strike() const
{
    return m_cursor.charFormat().fontStrikeOut();
}

bool NoteDocumentCore::inList() const
{
    return m_cursor.currentList() != nullptr;
}

bool NoteDocumentCore::inTodo() const
{
    return isTodoBlock(m_cursor.block());
}

bool NoteDocumentCore::inCodeBlock() const
{
    const QTextBlockFormat blockFormat = m_cursor.blockFormat();
    if (hasVisibleBackground(blockFormat.background()))
        return true;
    const QTextCharFormat format = currentCharFormat();
    return format.fontFixedPitch() && !format.fontFamilies().toStringList().isEmpty();
}

bool NoteDocumentCore::inQuote() const
{
    return isQuoteBlock(m_cursor.block());
}

int NoteDocumentCore::headingLevel() const
{
    return m_cursor.blockFormat().headingLevel();
}

int NoteDocumentCore::listStyle() const
{
    if (QTextList *list = m_cursor.currentList())
        return static_cast<int>(list->format().style());
    return 0;
}

void NoteDocumentCore::setHeadingLevel(int level)
{
    const int clamped = std::clamp(level, 0, 3);
    QTextCursor cursor = m_cursor;
    int end = cursor.selectionEnd();
    if (end > cursor.selectionStart() && m_document->findBlock(end).position() == end)
        --end;
    QTextBlock block = m_document->findBlock(cursor.selectionStart());
    const QTextBlock lastBlock = m_document->findBlock(end);
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    for (; block.isValid(); block = block.next()) {
        QTextCursor blockCursor(block);
        QTextBlockFormat blockFormat = blockCursor.blockFormat();
        blockFormat.setHeadingLevel(clamped);
        applyLineHeight(blockFormat);
        blockCursor.setBlockFormat(blockFormat);
        applyParagraphFont(clamped, block);
        if (block == lastBlock)
            break;
    }
    normalizeBlockLayout();
    edit.endEditBlock();
    markEdited(true);
}

void NoteDocumentCore::toggleList(int style)
{
    QTextCursor cursor = m_cursor;
    QTextBlock block = cursor.block();
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    QTextList *current = cursor.currentList();
    if (current) {
        const bool sameStyle = current->format().style() == style;
        current->remove(block);
        QTextBlockFormat blockFormat = cursor.blockFormat();
        blockFormat.setIndent(0);
        applyLineHeight(blockFormat);
        cursor.setBlockFormat(blockFormat);
        m_cursor = cursor;
        if (sameStyle) {
            normalizeBlockLayout();
            edit.endEditBlock();
            markEdited(true);
            return;
        }
    }
    QTextBlockFormat lineFormat = cursor.blockFormat();
    if (applyLineHeight(lineFormat))
        cursor.setBlockFormat(lineFormat);
    QTextListFormat listFormat;
    listFormat.setStyle(static_cast<QTextListFormat::Style>(style));
    listFormat.setIndent(1);
    cursor.createList(listFormat);
    m_cursor = cursor;
    normalizeBlockLayout();
    edit.endEditBlock();
    markEdited(true);
}

void NoteDocumentCore::toggleBulletList()
{
    toggleList(QTextListFormat::ListDisc);
}

void NoteDocumentCore::toggleNumberList()
{
    toggleList(QTextListFormat::ListDecimal);
}

bool NoteDocumentCore::isTodoBlock(const QTextBlock &block) const
{
    return isTodoTextBlock(block);
}

int NoteDocumentCore::todoLevel(const QTextBlock &block) const
{
    if (!block.isValid())
        return 0;
    const qreal margin = block.blockFormat().leftMargin();
    return std::clamp(qRound((margin - TodoGutter) / TodoIndentStep), 0, MaxTodoLevel);
}

bool NoteDocumentCore::hasTodoChildren(const QTextBlock &block) const
{
    const QTextBlock next = block.next();
    return next.isValid() && todoLevel(next) > todoLevel(block);
}

bool NoteDocumentCore::isTodoCollapsed(const QTextBlock &block) const
{
    return block.isValid() && block.blockFormat().boolProperty(TodoCollapsedProperty);
}

void NoteDocumentCore::setTodoCollapsed(const QTextBlock &block, bool collapsed)
{
    if (!block.isValid())
        return;
    QTextCursor cursor(block);
    QTextBlockFormat format = cursor.blockFormat();
    if (format.leftMargin() < TodoGutter)
        format.setLeftMargin(TodoGutter);
    format.setProperty(TodoCollapsedProperty, collapsed);
    applyLineHeight(format);
    cursor.setBlockFormat(format);
}

void NoteDocumentCore::toggleTodoAtBlock(const QTextBlock &block)
{
    if (!block.isValid())
        return;
    const bool nowChecked = block.text().startsWith(QStringLiteral("☐ "));
    QTextCursor cursor(block);
    cursor.beginEditBlock();
    cursor.movePosition(QTextCursor::StartOfBlock);
    cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    QTextCharFormat glyph;
    glyph.setForeground(QColor(0, 0, 0, 0));
    cursor.insertText(nowChecked ? QStringLiteral("☑") : QStringLiteral("☐"), glyph);

    QTextCursor textCursor(block);
    textCursor.movePosition(QTextCursor::StartOfBlock);
    textCursor.movePosition(QTextCursor::NextCharacter);
    textCursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    QTextCharFormat format;
    format.setFontStrikeOut(false);
    format.setForeground(m_palette.ink);
    textCursor.mergeCharFormat(format);
    cursor.endEditBlock();
    normalizeBlockLayout();
    applyTodoVisibility();
    markEdited(true);
}

void NoteDocumentCore::shiftTodoLevel(const QTextBlock &block, int delta)
{
    if (!block.isValid() || delta == 0)
        return;
    const int baseLevel = todoLevel(block);
    QTextCursor cursor(block);
    cursor.beginEditBlock();
    for (QTextBlock current = block; current.isValid(); current = current.next()) {
        const int level = todoLevel(current);
        if (current != block && level <= baseLevel)
            break;
        QTextCursor blockCursor(current);
        QTextBlockFormat format = blockCursor.blockFormat();
        format.setLeftMargin(TodoGutter
                             + std::clamp(level + delta, 0, MaxTodoLevel) * TodoIndentStep);
        applyLineHeight(format);
        blockCursor.setBlockFormat(format);
    }
    applyTodoVisibility();
    cursor.endEditBlock();
    emit collapsedTodosChanged();
}

void NoteDocumentCore::shiftListLevel(const QTextBlock &block, int delta)
{
    if (!block.isValid() || delta == 0 || !block.textList())
        return;
    struct ListShift
    {
        QTextBlock block;
        QTextListFormat::Style style;
        int indent = 0;
    };
    QList<ListShift> shifts;
    const int baseLevel = block.textList()->format().indent();
    for (QTextBlock current = block; current.isValid(); current = current.next()) {
        if (current != block && !blocksShareContainer(block, current))
            break;
        QTextList *list = current.textList();
        if (!list)
            break;
        const int level = list->format().indent();
        if (current != block && level <= baseLevel)
            break;
        const int target = level + delta;
        if (target < 1 || target > MaxListIndent)
            return;
        shifts.append({current, list->format().style(), target});
    }
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    for (const ListShift &shift : shifts) {
        if (QTextList *list = shift.block.textList())
            list->remove(shift.block);
        QTextCursor cursor(shift.block);
        QTextBlockFormat format = cursor.blockFormat();
        if (format.indent() != 0) {
            format.setIndent(0);
            cursor.setBlockFormat(format);
        }
    }
    for (const ListShift &shift : shifts) {
        QTextList *target = nullptr;
        for (QTextBlock previous = shift.block.previous(); previous.isValid();
             previous = previous.previous()) {
            if (!blocksShareContainer(shift.block, previous))
                break;
            QTextList *list = previous.textList();
            if (!list)
                break;
            const int level = list->format().indent();
            if (level < shift.indent)
                break;
            if (level == shift.indent) {
                if (list->format().style() == shift.style)
                    target = list;
                break;
            }
        }
        if (target) {
            target->add(shift.block);
        } else {
            QTextListFormat format;
            format.setStyle(shift.style);
            format.setIndent(shift.indent);
            QTextCursor cursor(shift.block);
            cursor.createList(format);
        }
    }
    normalizeBlockLayout();
    edit.endEditBlock();
    emit collapsedTodosChanged();
}

void NoteDocumentCore::applyTodoVisibility()
{
    if (m_applyingTodoVisibility)
        return;
    if (m_todoPresence == TodoPresence::None)
        return;
    m_applyingTodoVisibility = true;
    QList<int> collapsedLevels;
    bool visibilityChanged = false;
    bool hasTodoBlock = false;
    for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
        if (isTodoBlock(block))
            hasTodoBlock = true;
        if (isTodoBlock(block) && hasTodoChildren(block)
            && block.blockFormat().leftMargin() < TodoGutter) {
            QTextCursor blockCursor(block);
            QTextBlockFormat format = blockCursor.blockFormat();
            format.setLeftMargin(TodoGutter);
            applyLineHeight(format);
            blockCursor.setBlockFormat(format);
        }
        const int level = todoLevel(block);
        while (!collapsedLevels.isEmpty() && level <= collapsedLevels.last())
            collapsedLevels.removeLast();
        const bool hidden = !collapsedLevels.isEmpty();
        if (block.isVisible() == hidden) {
            block.setVisible(!hidden);
            visibilityChanged = true;
        }
        if (isTodoBlock(block) && isTodoCollapsed(block) && hasTodoChildren(block))
            collapsedLevels.append(level);
    }

    const QTextBlock cursorBlock = m_cursor.block();
    if (!cursorBlock.isVisible()) {
        QTextBlock visible = cursorBlock.previous();
        while (visible.isValid() && !visible.isVisible())
            visible = visible.previous();
        if (visible.isValid()) {
            QTextCursor rescued(visible);
            rescued.movePosition(QTextCursor::EndOfBlock);
            m_cursor = rescued;
        }
    }

    if (visibilityChanged) {
        m_document->markContentsDirty(0, m_document->characterCount());
        normalizeBlockLayout();
        if (!m_inCleanTransaction)
            emit layoutChanged();
    }
    m_todoPresence = hasTodoBlock ? TodoPresence::Present : TodoPresence::None;
    m_applyingTodoVisibility = false;
}

void NoteDocumentCore::moveAcrossHiddenBlocks(bool forward)
{
    QTextCursor cursor = m_cursor;
    const QTextBlock hiddenBlock = cursor.block();
    if (!hiddenBlock.isValid() || hiddenBlock.isVisible())
        return;

    int position = -1;
    if (forward) {
        QTextBlock target = hiddenBlock;
        while (target.isValid() && !target.isVisible())
            target = target.next();
        if (target.isValid()) {
            position = target.position();
        } else {
            // No visible block after the hidden subtree: keep the caret at the
            // end of the preceding visible block instead of leaving it inside
            // hidden text.
            QTextBlock previousVisible = hiddenBlock.previous();
            while (previousVisible.isValid() && !previousVisible.isVisible())
                previousVisible = previousVisible.previous();
            if (!previousVisible.isValid())
                return;
            position = previousVisible.position() + previousVisible.length() - 1;
        }
    } else {
        QTextBlock target = hiddenBlock.previous();
        while (target.isValid() && !target.isVisible())
            target = target.previous();
        if (target.isValid()) {
            position = target.position() + target.length() - 1;
        } else {
            QTextBlock firstVisible = hiddenBlock.next();
            while (firstVisible.isValid() && !firstVisible.isVisible())
                firstVisible = firstVisible.next();
            if (!firstVisible.isValid())
                return;
            position = firstVisible.position();
        }
    }

    if (cursor.hasSelection()) {
        const int anchor = cursor.anchor();
        cursor.setPosition(anchor);
        cursor.setPosition(position, QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(position);
    }
    m_cursor = cursor;
}

QRectF NoteDocumentCore::todoToggleRect(const QTextBlock &block) const
{
    if (!block.isValid())
        return QRectF();
    const QRectF rect = documentCursorRect(QTextCursor(block));
    const QPointF center(rect.left() - TodoGutter / 2.0, rect.top() + rect.height() / 2.0);
    return QRectF(center.x() - TodoToggleHit / 2.0, center.y() - TodoToggleHit / 2.0,
                  TodoToggleHit, TodoToggleHit);
}

QRectF NoteDocumentCore::todoCheckboxRect(const QTextBlock &block) const
{
    if (!block.isValid())
        return QRectF();
    const QRectF lineRect = documentCursorRect(QTextCursor(block));
    QTextCursor textCursor(block);
    textCursor.setPosition(std::min(block.position() + 2, block.position() + block.length() - 1));
    const QRectF textRect = documentCursorRect(textCursor);
    const qreal lineHeight = targetLineHeightPixels(block.blockFormat(), m_baseFontPointSize);
    const qreal boxLeft = textRect.left() - TodoBoxGap - TodoBoxSize;
    const qreal boxTop = lineRect.top() + (lineHeight - TodoBoxSize) / 2.0;
    return QRectF(boxLeft, boxTop, TodoBoxSize, TodoBoxSize);
}

bool NoteDocumentCore::isQuoteBlock(const QTextBlock &block) const
{
    if (!block.isValid())
        return false;
    return isQuoteBlockFormat(block.blockFormat());
}

bool NoteDocumentCore::isCodeBlock(const QTextBlock &block) const
{
    return block.isValid() && isCodeBlockFormat(block.blockFormat());
}

bool NoteDocumentCore::isRuleBlock(const QTextBlock &block) const
{
    return isRuleTextBlock(block);
}

QStringList NoteDocumentCore::collapsedTodoIndexes() const
{
    QStringList indexes;
    int ordinal = 0;
    for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
        if (!isTodoBlock(block))
            continue;
        if (isTodoCollapsed(block) && hasTodoChildren(block))
            indexes.append(QString::number(ordinal));
        ++ordinal;
    }
    return indexes;
}

void NoteDocumentCore::applyCollapsedTodos(const QStringList &indexes)
{
    QList<int> wanted;
    for (const QString &index : indexes) {
        bool ok = false;
        const int value = index.toInt(&ok);
        if (ok && value >= 0)
            wanted.append(value);
    }
    const bool previous = m_document->isUndoRedoEnabled();
    m_document->setUndoRedoEnabled(false);
    int ordinal = 0;
    bool changed = false;
    for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
        if (!isTodoBlock(block))
            continue;
        const bool want = wanted.contains(ordinal) && hasTodoChildren(block);
        if (want && !isTodoCollapsed(block)) {
            setTodoCollapsed(block, true);
            changed = true;
        }
        ++ordinal;
    }
    applyTodoVisibility();
    m_document->setUndoRedoEnabled(previous);
    m_document->clearUndoRedoStacks();
    m_document->setModified(false);
    if (changed) {
        emit collapsedTodosChanged();
        emit layoutChanged();
    }
}

void NoteDocumentCore::toggleTodo()
{
    if (m_readOnly)
        return;
    QTextBlock block = m_cursor.block();
    QTextCursor cursor = m_cursor;
    cursor.beginEditBlock();
    QTextBlockFormat format = cursor.blockFormat();
    if (isTodoBlock(block)) {
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        if (!block.text().isEmpty() && block.text().at(0) == QLatin1Char(' '))
            cursor.deleteChar();
        QTextCharFormat reset;
        reset.setFontStrikeOut(false);
        reset.setForeground(m_palette.ink);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(reset);
        format.setProperty(TodoCollapsedProperty, false);
    } else {
        cursor.movePosition(QTextCursor::StartOfBlock);
        QTextCharFormat glyph;
        glyph.setForeground(QColor(0, 0, 0, 0));
        cursor.insertText(QStringLiteral("☐"), glyph);
        QTextCharFormat base;
        base.setForeground(m_palette.ink);
        cursor.insertText(QStringLiteral(" "), base);
        format.setLeftMargin(std::max<qreal>(format.leftMargin(), TodoGutter));
    }
    applyLineHeight(format);
    cursor.setBlockFormat(format);
    m_cursor = cursor;
    normalizeBlockLayout();
    cursor.endEditBlock();
    applyTodoVisibility();
    markEdited(true);
    emit collapsedTodosChanged();
}

void NoteDocumentCore::normalizeEmptyDocument()
{
    if (!m_document->isEmpty())
        return;
    const QTextBlock block = m_document->firstBlock();
    if (!block.isValid() || block.textList())
        return;
    const QTextBlockFormat format = block.blockFormat();
    if (format.headingLevel() != 0 || isQuoteBlock(block) || hasVisibleBackground(format.background()))
        return;
    if (format.leftMargin() == 0 && format.rightMargin() == 0 && format.indent() == 0
        && format.topMargin() == 0 && format.bottomMargin() == 0)
        return;
    QTextCursor cursor(block);
    QTextBlockFormat clean;
    applyLineHeight(clean);
    cursor.setBlockFormat(clean);
}

void NoteDocumentCore::toggleInlineCode()
{
    if (m_readOnly)
        return;
    QTextCursor cursor = m_cursor;
    const bool hadSelection = cursor.hasSelection();
    const int selectionStart = cursor.selectionStart();
    const int selectionEnd = cursor.selectionEnd();
    bool code = isCodeCharFormat(cursor.charFormat());
    int runStart = selectionStart;
    int runEnd = selectionEnd;
    if (hadSelection) {
        code = true;
        QTextCursor probe(m_document);
        for (int position = selectionStart; position < selectionEnd; ++position) {
            probe.setPosition(position + 1);
            if (!isCodeCharFormat(probe.charFormat())) {
                code = false;
                break;
            }
        }
    } else {
        const QTextBlock block = cursor.block();
        const int blockStart = block.position();
        const int blockEnd = blockStart + block.text().size();
        const int position = cursor.position();
        auto charIsCode = [this, blockStart, blockEnd](int charPosition) {
            if (charPosition < blockStart || charPosition >= blockEnd)
                return false;
            QTextCursor probe(m_document);
            probe.setPosition(charPosition + 1);
            return isCodeCharFormat(probe.charFormat());
        };
        runStart = position;
        runEnd = position;
        while (runStart > blockStart && charIsCode(runStart - 1))
            --runStart;
        while (runEnd < blockEnd && charIsCode(runEnd))
            ++runEnd;
        if (runStart < runEnd)
            code = true;
    }

    QTextCharFormat plain;
    plain.setFontFamilies(bodyFontFamilies());
    plain.setFontPointSize(m_baseFontPointSize);
    plain.setFontFixedPitch(false);
    plain.setBackground(Qt::transparent);
    plain.setAnchor(false);
    plain.setAnchorHref(QString());
    plain.setFontUnderline(false);
    plain.setForeground(m_palette.ink);

    QTextCharFormat codeFormat;
    codeFormat.setFontFamilies(Theme::codeFontFamilies());
    codeFormat.setFontPointSize(m_baseFontPointSize);
    codeFormat.setFontFixedPitch(true);
    codeFormat.setAnchor(false);
    codeFormat.setAnchorHref(QString());
    codeFormat.setFontUnderline(false);
    codeFormat.setForeground(m_palette.ink);
    codeFormat.setBackground(QColor(0, 0, 0, 1));

    QTextCursor edit(m_document);
    edit.beginEditBlock();

    auto removeAutoSeparators = [this](QList<int> positions, int &start, int &end) {
        std::sort(positions.begin(), positions.end(), std::greater<int>());
        positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
        for (int position : positions) {
            QTextCursor remove(m_document);
            remove.setPosition(position);
            remove.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            remove.removeSelectedText();
            if (position < start)
                --start;
            if (position < end)
                --end;
        }
    };

    if (hadSelection && code) {
        int start = selectionStart;
        int end = selectionEnd;
        QList<int> separators;
        if (isAutoInlineCodeSeparatorAt(start - 1))
            separators.append(start - 1);
        if (isAutoInlineCodeSeparatorAt(end))
            separators.append(end);
        removeAutoSeparators(separators, start, end);
        QTextCursor range(m_document);
        range.setPosition(start);
        range.setPosition(end, QTextCursor::KeepAnchor);
        range.mergeCharFormat(plain);
        m_cursor = range;
        normalizeInlineCodeSpaces(start, end);
    } else if (hadSelection) {
        QTextCursor range(m_document);
        range.setPosition(selectionStart);
        range.setPosition(selectionEnd, QTextCursor::KeepAnchor);
        range.mergeCharFormat(codeFormat);
        m_cursor = range;
        normalizeInlineCodeSpaces(selectionStart, selectionEnd);
    } else if (runStart < runEnd) {
        int start = runStart;
        int end = runEnd;
        int newCursor = cursor.position();
        QList<int> separators;
        if (isAutoInlineCodeSeparatorAt(start - 1))
            separators.append(start - 1);
        if (isAutoInlineCodeSeparatorAt(end))
            separators.append(end);
        removeAutoSeparators(separators, start, end);
        for (int position : separators) {
            if (position < newCursor)
                --newCursor;
        }
        QTextCursor range(m_document);
        range.setPosition(start);
        range.setPosition(end, QTextCursor::KeepAnchor);
        range.mergeCharFormat(plain);
        QTextCursor restored(m_document);
        restored.setPosition(std::clamp(newCursor, 0, m_document->characterCount() - 1));
        m_cursor = restored;
        normalizeInlineCodeSpaces(start, end);
    } else {
        mergeCurrentCharFormat(code ? plain : codeFormat);
    }
    edit.endEditBlock();
    markEdited(true);
}

bool NoteDocumentCore::isAutoInlineCodeSeparatorAt(int position) const
{
    if (!m_document || position < 0 || position >= m_document->characterCount() - 1)
        return false;
    if (m_document->characterAt(position) != QLatin1Char(' '))
        return false;
    QTextCursor probe(m_document);
    probe.setPosition(position + 1);
    return probe.charFormat().property(InlineCodeSeparatorProperty).toBool();
}

bool NoteDocumentCore::isProtectedInlineCodeSpaceAt(int position) const
{
    if (!m_document || position < 0 || position >= m_document->characterCount() - 1)
        return false;
    if (m_document->characterAt(position) != QLatin1Char(' '))
        return false;
    const QTextBlock block = m_document->findBlock(position);
    if (!block.isValid() || isCodeBlockText(block))
        return false;
    QTextCursor spaceProbe(m_document);
    spaceProbe.setPosition(position + 1);
    if (isCodeCharFormat(spaceProbe.charFormat()))
        return false;
    const int blockStart = block.position();
    const int blockEnd = blockStart + block.text().size();
    auto charIsCode = [this, blockStart, blockEnd](int charPosition) {
        if (charPosition < blockStart || charPosition >= blockEnd)
            return false;
        QTextCursor probe(m_document);
        probe.setPosition(charPosition + 1);
        return isCodeCharFormat(probe.charFormat());
    };
    return charIsCode(position - 1) || charIsCode(position + 1);
}

void NoteDocumentCore::normalizeInlineCodeSpaces(int rangeStart, int rangeEnd)
{
    if (!m_document)
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    QTextCursor edit(m_document);
    edit.beginEditBlock();

    auto forBlocks = [this](int start, int end, const std::function<void(const QTextBlock &)> &fn) {
        if (!m_document)
            return;
        QTextBlock first = m_document->firstBlock();
        QTextBlock last = m_document->lastBlock();
        if (start >= 0 && end >= 0 && m_document->characterCount() > 1) {
            const int maxPosition = m_document->characterCount() - 1;
            int clampedStart = std::clamp(std::min(start, end), 0, maxPosition);
            int clampedEnd = std::clamp(std::max(start, end), 0, maxPosition);
            first = m_document->findBlock(clampedStart);
            last = m_document->findBlock(clampedEnd);
        }
        for (QTextBlock block = first; block.isValid();) {
            fn(block);
            if (block == last)
                break;
            block = block.next();
        }
    };

    QList<int> orphans;
    forBlocks(rangeStart, rangeEnd, [this, &orphans](const QTextBlock &block) {
        if (isCodeBlockText(block))
            return;
        const QString text = block.text();
        const int blockStart = block.position();
        auto charIsCode = [this, blockStart, &text](int local) {
            if (local < 0 || local >= static_cast<int>(text.size()))
                return false;
            QTextCursor probe(m_document);
            probe.setPosition(blockStart + local + 1);
            return isCodeCharFormat(probe.charFormat());
        };
        for (int index = 0; index < static_cast<int>(text.size()); ++index) {
            if (text.at(index) != QLatin1Char(' '))
                continue;
            QTextCursor probe(m_document);
            probe.setPosition(blockStart + index + 1);
            if (!probe.charFormat().property(InlineCodeSeparatorProperty).toBool())
                continue;
            if (!charIsCode(index - 1) && !charIsCode(index + 1))
                orphans.append(blockStart + index);
        }
    });
    auto mapRemoved = [&orphans](int position) {
        int mapped = position;
        for (int removed : orphans) {
            if (removed < position)
                --mapped;
        }
        return mapped;
    };
    if (!orphans.isEmpty()) {
        std::sort(orphans.begin(), orphans.end(), std::greater<int>());
        for (int position : orphans) {
            QTextCursor remove(m_document);
            remove.setPosition(position);
            remove.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
            remove.removeSelectedText();
        }
        QTextCursor restored(m_document);
        restored.setPosition(std::clamp(mapRemoved(oldAnchor), 0, m_document->characterCount() - 1));
        restored.setPosition(std::clamp(mapRemoved(oldPosition), 0, m_document->characterCount() - 1),
                             QTextCursor::KeepAnchor);
        m_cursor = restored;
    }
    int mappedRangeStart = rangeStart;
    int mappedRangeEnd = rangeEnd;
    if (rangeStart >= 0 && rangeEnd >= 0 && !orphans.isEmpty()) {
        mappedRangeStart = mapRemoved(rangeStart);
        mappedRangeEnd = mapRemoved(rangeEnd);
    }

    struct Insertion
    {
        int position = 0;
        bool leading = false;
    };
    QList<Insertion> insertions;
    forBlocks(mappedRangeStart, mappedRangeEnd, [this, &insertions](const QTextBlock &block) {
        if (isCodeBlockText(block))
            return;
        const QString text = block.text();
        int index = 0;
        while (index < static_cast<int>(text.size())) {
            QTextCursor probe(m_document);
            probe.setPosition(block.position() + index + 1);
            if (!isCodeCharFormat(probe.charFormat())) {
                ++index;
                continue;
            }
            const int runStart = index;
            while (index < static_cast<int>(text.size())) {
                probe.setPosition(block.position() + index + 1);
                if (!isCodeCharFormat(probe.charFormat()))
                    break;
                ++index;
            }
            const int runEnd = index;
            const bool needsLeading = runStart == 0 || !text.at(runStart - 1).isSpace();
            const bool needsTrailing = runEnd == static_cast<int>(text.size())
                || !text.at(runEnd).isSpace();
            if (needsLeading)
                insertions.append({block.position() + runStart, true});
            if (needsTrailing)
                insertions.append({block.position() + runEnd, false});
        }
    });
    if (!insertions.isEmpty()) {
        const QTextCursor before = m_cursor;
        const int beforeAnchor = before.anchor();
        const int beforePosition = before.position();
        std::sort(insertions.begin(), insertions.end(),
                  [](const Insertion &left, const Insertion &right) {
                      if (left.position != right.position)
                          return left.position > right.position;
                      return left.leading > right.leading;
                  });

        QTextCharFormat separator;
        separator.setFontFamilies(bodyFontFamilies());
        separator.setFontPointSize(m_baseFontPointSize);
        separator.setFontFixedPitch(false);
        separator.setBackground(Qt::transparent);
        separator.setForeground(m_palette.ink);
        separator.setAnchor(false);
        separator.setAnchorHref(QString());
        separator.setFontUnderline(false);
        separator.setProperty(InlineCodeSeparatorProperty, true);

        for (const Insertion &insertion : insertions) {
            edit.setPosition(insertion.position);
            edit.insertText(QStringLiteral(" "), separator);
        }

        auto mapPosition = [&insertions](int position) {
            int mapped = position;
            for (const Insertion &insertion : insertions) {
                if (insertion.leading) {
                    if (insertion.position <= position)
                        ++mapped;
                } else if (insertion.position < position) {
                    ++mapped;
                }
            }
            return mapped;
        };
        QTextCursor restored(m_document);
        const int maxPosition = m_document->characterCount() - 1;
        restored.setPosition(std::clamp(mapPosition(beforeAnchor), 0, maxPosition));
        restored.setPosition(std::clamp(mapPosition(beforePosition), 0, maxPosition),
                             QTextCursor::KeepAnchor);
        m_cursor = restored;
    }
    edit.endEditBlock();
    clearInlineCodeSeparatorFormat();
}

void NoteDocumentCore::clearInlineCodeSeparatorFormat()
{
    const QTextCharFormat current = currentCharFormat();
    if (!current.hasProperty(InlineCodeSeparatorProperty))
        return;
    QTextCharFormat plain = current;
    plain.clearProperty(InlineCodeSeparatorProperty);
    const QTextCursor cursor = m_cursor;
    if (!cursor.hasSelection()) {
        setCurrentCharFormat(plain);
        return;
    }
    const int anchor = cursor.anchor();
    const int position = cursor.position();
    QTextCursor collapsed(m_document);
    collapsed.setPosition(position);
    m_cursor = collapsed;
    setCurrentCharFormat(plain);
    QTextCursor restored(m_document);
    restored.setPosition(anchor);
    restored.setPosition(position, QTextCursor::KeepAnchor);
    m_cursor = restored;
}

void NoteDocumentCore::toggleCodeBlock()
{
    if (m_readOnly)
        return;
    const bool enable = !inCodeBlock();
    m_codeBlockMode = enable;
    applyCodeBlockFormat();
    m_codeBlockMode = false;
}

void NoteDocumentCore::applyCodeBlockFormat()
{
    QTextCursor cursor = m_cursor;
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = cursor.blockFormat();
    if (m_codeBlockMode) {
        blockFormat.setProperty(CodeBlockProperty, true);
        blockFormat.setBackground(QColor(0, 0, 0, 1));
        blockFormat.setLeftMargin(CodeBlockLeftInset);
        blockFormat.setRightMargin(0);
    } else {
        blockFormat.clearProperty(CodeBlockProperty);
        blockFormat.setBackground(Qt::transparent);
        blockFormat.setLeftMargin(0);
        blockFormat.setRightMargin(0);
        blockFormat.setTopMargin(0);
        blockFormat.setBottomMargin(0);
    }
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);

    QTextCharFormat charFormat;
    if (m_codeBlockMode) {
        charFormat.setFontFamilies(Theme::codeFontFamilies());
        charFormat.setFontPointSize(CodeBlockPointSize);
        charFormat.setFontFixedPitch(true);
        charFormat.setForeground(m_palette.ink);
    } else {
        charFormat.setFontFamilies(bodyFontFamilies());
        charFormat.setFontPointSize(m_baseFontPointSize);
        charFormat.setFontFixedPitch(false);
        charFormat.setForeground(m_palette.ink);
    }
    QTextCursor blockCursor(cursor.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection()) {
        blockCursor.mergeCharFormat(charFormat);
        cursor.setPosition(blockCursor.selectionEnd());
    } else {
        mergeCurrentCharFormat(charFormat);
    }
    m_cursor = cursor;
    normalizeBlockLayout();
    edit.endEditBlock();
    markEdited(true);
}

void NoteDocumentCore::applyQuoteFormat(bool on)
{
    QTextCursor cursor = m_cursor;
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = cursor.blockFormat();
    blockFormat.setLeftMargin(on ? QuoteLeftMargin : 0);
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);

    QTextCharFormat charFormat;
    charFormat.setForeground(m_palette.ink);
    QTextCursor blockCursor(cursor.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection()) {
        blockCursor.mergeCharFormat(charFormat);
    } else {
        mergeCurrentCharFormat(charFormat);
    }
    m_cursor = cursor;
    normalizeBlockLayout();
    edit.endEditBlock();
}

void NoteDocumentCore::toggleQuote()
{
    if (m_readOnly)
        return;
    applyQuoteFormat(!inQuote());
    markEdited(true);
}

void NoteDocumentCore::convertBlockToBody()
{
    QTextCursor cursor = m_cursor;
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = cursor.blockFormat();
    blockFormat.setHeadingLevel(0);
    blockFormat.setLeftMargin(0);
    blockFormat.setRightMargin(0);
    blockFormat.setTopMargin(0);
    blockFormat.setBottomMargin(0);
    blockFormat.setBackground(Qt::transparent);
    blockFormat.clearProperty(CodeBlockProperty);
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);
    m_codeBlockMode = false;

    QTextCharFormat charFormat;
    charFormat.setFontFamilies(bodyFontFamilies());
    charFormat.setFontPointSize(m_baseFontPointSize);
    charFormat.setFontWeight(QFont::Normal);
    charFormat.setFontFixedPitch(false);
    charFormat.setForeground(m_palette.ink);
    QTextCursor blockCursor(cursor.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    if (blockCursor.hasSelection()) {
        blockCursor.mergeCharFormat(charFormat);
    } else {
        mergeCurrentCharFormat(charFormat);
    }
    cursor.setBlockCharFormat(charFormat);
    m_cursor = cursor;
    setCurrentCharFormat(charFormat);
    normalizeBlockLayout();
    edit.endEditBlock();
    markEdited(true);
}

void NoteDocumentCore::insertHorizontalRule()
{
    if (m_readOnly)
        return;
    QTextCursor cursor = m_cursor;
    cursor.beginEditBlock();
    cursor.insertBlock();
    QTextBlockFormat blockFormat;
    blockFormat.setTopMargin(0);
    blockFormat.setBottomMargin(0);
    applyLineHeight(blockFormat);
    cursor.setBlockFormat(blockFormat);
    QTextCharFormat format;
    format.setForeground(QColor(0, 0, 0, 0));
    cursor.insertText(horizontalRuleText(), format);
    cursor.insertBlock();
    QTextBlockFormat afterBlock;
    applyLineHeight(afterBlock);
    cursor.setBlockFormat(afterBlock);
    m_cursor = cursor;
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    m_cursor = cursor;
    markEdited(true);
}

void NoteDocumentCore::clearFormatting()
{
    if (m_readOnly)
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    QTextBlockFormat blockFormat = m_cursor.blockFormat();
    blockFormat.setBackground(Qt::transparent);
    blockFormat.clearProperty(CodeBlockProperty);
    blockFormat.setLeftMargin(0);
    blockFormat.setRightMargin(0);
    blockFormat.setTopMargin(0);
    blockFormat.setBottomMargin(0);
    blockFormat.setHeadingLevel(0);
    applyLineHeight(blockFormat);
    m_cursor.setBlockFormat(blockFormat);
    m_codeBlockMode = false;

    QTextCharFormat format;
    format.setFontFamilies(bodyFontFamilies());
    format.setFontPointSize(m_baseFontPointSize);
    format.setFontWeight(QFont::Normal);
    format.setFontItalic(false);
    format.setFontUnderline(false);
    format.setFontStrikeOut(false);
    format.setBackground(Qt::transparent);
    format.setAnchor(false);
    format.setAnchorHref(QString());
    format.setForeground(m_palette.ink);
    mergeCurrentCharFormat(format);
    if (QTextList *list = m_cursor.currentList())
        list->remove(m_cursor.block());
    setHeadingLevel(0);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    edit.endEditBlock();
    markEdited(true);
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

void NoteDocumentCore::setHighlight(const QColor &color)
{
    QTextCharFormat format;
    format.setBackground(color);
    mergeCurrentCharFormat(format);
    markEdited(true);
}

void NoteDocumentCore::setTextColor(const QColor &color)
{
    QTextCharFormat format;
    format.setForeground(color.isValid() ? color : m_palette.ink);
    mergeCurrentCharFormat(format);
    markEdited(true);
}

void NoteDocumentCore::setSelectionFontPointSize(int pointSize)
{
    const qreal size = pointSize <= 0 ? m_baseFontPointSize
                                      : std::clamp(qreal(pointSize), 8.0, 48.0);
    QTextCharFormat format;
    format.setFontPointSize(size);
    mergeCurrentCharFormat(format);
    markEdited(true);
}

qreal NoteDocumentCore::currentTextPointSize() const
{
    return m_cursor.charFormat().fontPointSize();
}

void NoteDocumentCore::insertLink()
{
    if (m_readOnly)
        return;
    emit linkInsertRequested();
}

void NoteDocumentCore::insertLink(const QString &urlText, const QString &label)
{
    if (m_readOnly)
        return;
    QString text = urlText.trimmed();
    if (text.isEmpty())
        return;
    QUrl url(text);
    if (url.scheme().isEmpty())
        url = QUrl(QStringLiteral("https://") + text);
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    QTextCursor cursor = m_cursor;
    if (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https")
        && url.scheme() != QLatin1String("mailto")) {
        cursor.insertText(text);
        m_cursor = cursor;
        normalizeInlineCodeSpaces();
        edit.endEditBlock();
        markEdited(true);
        return;
    }
    QString visible = label;
    if (visible.isEmpty())
        visible = url.scheme() == QLatin1String("mailto") ? url.path() : url.toString();
    if (cursor.hasSelection() && label.isEmpty()) {
        // Keep the selected text as the link label, matching the Widgets editor.
        cursor.mergeCharFormat(linkCharFormat(url.toString()));
        cursor.clearSelection();
    } else {
        if (cursor.hasSelection())
            cursor.removeSelectedText();
        cursor.insertText(visible);
        cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, visible.length());
        cursor.mergeCharFormat(linkCharFormat(url.toString()));
        cursor.clearSelection();
    }
    m_cursor = cursor;
    resetLinkCharFormat();
    normalizeInlineCodeSpaces();
    edit.endEditBlock();
    markEdited(true);
}

void NoteDocumentCore::applyLink(const QString &href, const QString &label)
{
    insertLink(href, label);
}

void NoteDocumentCore::insertTable(int rows, int columns)
{
    if (m_readOnly)
        return;
    const int rowCount = std::clamp(rows, 1, 20);
    const int columnCount = std::clamp(columns, 1, 12);
    QTextCursor cursor = m_cursor;
    cursor.beginEditBlock();
    if (cursor.hasSelection())
        cursor.removeSelectedText();
    if (!cursor.block().text().isEmpty()) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
    }

    QTextTableFormat format;
    format.setBorder(1);
    format.setBorderBrush(m_palette.separator);
    format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    format.setBorderCollapse(true);
    format.setCellPadding(0);
    format.setCellSpacing(0);
    format.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    format.setHeaderRowCount(1);
    QTextTable *table = cursor.insertTable(rowCount, columnCount, format);
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);
    cursor = table->cellAt(0, 0).firstCursorPosition();
    m_cursor = cursor;
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    m_cursor = cursor;
    markEdited(true);
}

void NoteDocumentCore::addTableRowAfter()
{
    QTextTable *table = m_cursor.currentTable();
    if (!table || m_readOnly)
        return;
    const int row = table->cellAt(m_cursor).row();
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    table->insertRows(row + 1, 1);
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);
    normalizeBlockLayout();
    edit.endEditBlock();
    markEdited(true);
}

void NoteDocumentCore::addTableColumnAfter()
{
    QTextTable *table = m_cursor.currentTable();
    if (!table || m_readOnly)
        return;
    const int column = table->cellAt(m_cursor).column();
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    table->insertColumns(column + 1, 1);
    styleTableCells(table, m_palette.separator, m_baseFontPointSize);
    rememberTableBlocks(table);
    normalizeBlockLayout();
    edit.endEditBlock();
    markEdited(true);
}

void NoteDocumentCore::toggleTableHeaderRow()
{
    QTextTable *table = m_cursor.currentTable();
    if (!table || m_readOnly)
        return;
    QTextTableFormat tableFormat = table->format().toTableFormat();
    const bool enable = tableFormat.headerRowCount() == 0;
    tableFormat.setHeaderRowCount(enable ? 1 : 0);
    table->setFormat(tableFormat);
    markEdited(true);
}

void NoteDocumentCore::deleteTableRow()
{
    QTextTable *table = m_cursor.currentTable();
    if (!table || table->rows() <= 1 || m_readOnly)
        return;
    const int row = table->cellAt(m_cursor).row();
    table->removeRows(row, 1);
    m_cursor = table->cellAt(std::min(row, table->rows() - 1), 0).firstCursorPosition();
    normalizeBlockLayout();
    markEdited(true);
}

void NoteDocumentCore::deleteTableColumn()
{
    QTextTable *table = m_cursor.currentTable();
    if (!table || table->columns() <= 1 || m_readOnly)
        return;
    const int column = table->cellAt(m_cursor).column();
    table->removeColumns(column, 1);
    m_cursor = table->cellAt(0, std::min(column, table->columns() - 1)).firstCursorPosition();
    normalizeBlockLayout();
    markEdited(true);
}

void NoteDocumentCore::deleteTable()
{
    QTextTable *table = m_cursor.currentTable();
    if (!table || m_readOnly)
        return;
    QTextCursor edit(m_document);
    edit.beginEditBlock();
    edit.setPosition(table->firstPosition());
    edit.setPosition(std::min(table->lastPosition() + 1, m_document->characterCount() - 1),
                     QTextCursor::KeepAnchor);
    edit.removeSelectedText();
    edit.endEditBlock();
    m_cursor = edit;
    normalizeEmptyDocument();
    markEdited(true);
}

bool NoteDocumentCore::inTable() const
{
    return m_cursor.currentTable() != nullptr;
}

// Images -----------------------------------------------------------------

bool NoteDocumentCore::insertImagePath(const QString &path)
{
    if (m_readOnly)
        return false;
    const QImage image(path);
    if (image.isNull())
        return false;
    const qreal maxWidth = std::max<qreal>(120.0, m_pageWidth - 48.0);
    int width = image.width();
    int height = image.height();
    if (width > maxWidth) {
        height = qRound(height * (maxWidth / width));
        width = qRound(maxWidth);
    }
    QTextImageFormat format;
    format.setName(QUrl::fromLocalFile(path).toString());
    format.setWidth(width);
    format.setHeight(height);

    QTextCursor cursor = m_cursor;
    cursor.beginEditBlock();
    if (cursor.hasSelection())
        cursor.removeSelectedText();
    if (!cursor.block().text().isEmpty()) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
    }
    if (QTextList *list = cursor.currentList())
        list->remove(cursor.block());
    QTextBlockFormat imageBlock;
    imageBlock.setAlignment(Qt::AlignLeft);
    imageBlock.setLeftMargin(0);
    imageBlock.setHeadingLevel(0);
    imageBlock.setBackground(Qt::transparent);
    applyLineHeight(imageBlock);
    cursor.setBlockFormat(imageBlock);
    cursor.insertImage(format);
    cursor.insertBlock();
    QTextBlockFormat afterBlock;
    afterBlock.setLeftMargin(0);
    applyLineHeight(afterBlock);
    cursor.setBlockFormat(afterBlock);
    normalizeBlockLayout();
    normalizeInlineCodeSpaces();
    cursor.endEditBlock();
    m_cursor = cursor;
    if (!m_document->isModified())
        m_document->setModified(true);
    emit imageInserted(path);
    markEdited(true);
    return true;
}

bool NoteDocumentCore::replaceImagePath(const QString &path, const QTextCursor &imageCursor)
{
    if (m_readOnly || imageCursor.isNull())
        return false;
    const QTextImageFormat oldFormat = imageFormatAt(imageCursor);
    if (oldFormat.name().isEmpty())
        return false;
    const QImage image(path);
    if (image.isNull())
        return false;
    QTextCursor cursor = imageCursor;
    if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return false;
    QTextImageFormat format;
    format.setName(QUrl::fromLocalFile(path).toString());
    if (!oldFormat.name().isEmpty() && oldFormat.width() > 0 && oldFormat.height() > 0) {
        format.setWidth(oldFormat.width());
        format.setHeight(oldFormat.height());
    } else {
        const qreal maxWidth = std::max<qreal>(120.0, m_pageWidth - 48.0);
        int width = image.width();
        int height = image.height();
        if (width > maxWidth) {
            height = qRound(height * (maxWidth / width));
            width = qRound(maxWidth);
        }
        format.setWidth(width);
        format.setHeight(height);
    }
    clearImageResourceCache();
    cursor.setCharFormat(format);
    if (!m_document->isModified())
        m_document->setModified(true);
    emit imageReplaced(path);
    emit contentChanged();
    emit layoutChanged();
    return true;
}

QTextCursor NoteDocumentCore::imageCursorAt(const QTextCursor &hitCursor) const
{
    if (hitCursor.isNull())
        return QTextCursor();
    const QTextCursor hit = hitCursor;
    for (int delta : {0, -1}) {
        QTextCursor candidate = hit;
        if (delta != 0 && !candidate.movePosition(QTextCursor::Left))
            continue;
        QTextCursor probe = candidate;
        if (!probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
            continue;
        if (probe.charFormat().isImageFormat())
            return candidate;
    }
    return QTextCursor();
}

QTextImageFormat NoteDocumentCore::imageFormatAt(const QTextCursor &imageCursor) const
{
    if (imageCursor.isNull() || imageCursor.document() != m_document)
        return QTextImageFormat();
    QTextCursor probe = imageCursor;
    if (!probe.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return QTextImageFormat();
    const QTextCharFormat format = probe.charFormat();
    if (!format.isImageFormat())
        return QTextImageFormat();
    return format.toImageFormat();
}

bool NoteDocumentCore::imageIsBlockLevel(const QTextCursor &imageCursor) const
{
    if (imageCursor.isNull())
        return false;
    QTextCursor after = imageCursor;
    if (!after.movePosition(QTextCursor::Right))
        return false;
    QTextCursor blockCursor(after.block());
    blockCursor.select(QTextCursor::BlockUnderCursor);
    const QString raw = blockCursor.selectedText();
    if (raw.count(QChar::ObjectReplacementCharacter) != 1)
        return false;
    QString text = raw;
    text.remove(QChar::ObjectReplacementCharacter);
    return text.trimmed().isEmpty();
}

QRectF NoteDocumentCore::imageRectAt(const QTextCursor &imageCursor) const
{
    if (imageCursor.isNull())
        return QRectF();
    const QTextImageFormat format = imageFormatAt(imageCursor);
    if (format.name().isEmpty())
        return QRectF();
    qreal width = format.width();
    qreal height = format.height();
    if (width <= 0 || height <= 0) {
        const QImage image(QUrl(format.name()).toLocalFile());
        width = image.width();
        height = image.height();
    }
    if (width <= 0 || height <= 0)
        return QRectF();

    if (!imageIsBlockLevel(imageCursor)) {
        const QRectF line = documentCursorRect(imageCursor);
        if (line.isNull())
            return QRectF();
        return QRectF(line.left(), line.top(), qRound(width), qRound(height));
    }
    QTextCursor after = imageCursor;
    if (!after.movePosition(QTextCursor::Right))
        return QRectF();
    const QRectF line = documentCursorRect(after);
    if (line.isNull())
        return QRectF();
    return QRectF(line.left() - qRound(width), line.top(), qRound(width), qRound(height));
}

void NoteDocumentCore::applyImageSize(const QTextCursor &imageCursor, qreal width, qreal height)
{
    if (m_readOnly || imageCursor.isNull())
        return;
    QTextImageFormat format = imageFormatAt(imageCursor);
    if (format.name().isEmpty())
        return;
    QTextCursor cursor = imageCursor;
    if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return;
    format.setWidth(qRound(width));
    format.setHeight(qRound(height));
    cursor.setCharFormat(format);
    if (!m_document->isModified())
        m_document->setModified(true);
    emit contentChanged();
    emit layoutChanged();
}

void NoteDocumentCore::setImageWidthPercent(const QTextCursor &imageCursor, int percent,
                                            qreal viewportWidth)
{
    if (m_readOnly || imageCursor.isNull())
        return;
    QTextImageFormat format = imageFormatAt(imageCursor);
    if (format.name().isEmpty())
        return;
    qreal ratio = 1.0;
    if (format.width() > 0 && format.height() > 0) {
        ratio = format.width() / format.height();
    } else {
        const QImage image(QUrl(format.name()).toLocalFile());
        if (!image.isNull() && image.height() > 0)
            ratio = qreal(image.width()) / image.height();
    }
    qreal margin = 0;
    QTextCursor imageAfter = imageCursor;
    if (imageAfter.movePosition(QTextCursor::Right))
        margin = imageAfter.block().blockFormat().leftMargin();
    const qreal minWidth = std::max<qreal>(MinImageWidth, MinImageHeight * ratio);
    const int width = std::max(qRound(minWidth),
                               qRound((viewportWidth - margin) * percent / 100.0 - 20.0));
    const int height = qRound(width / std::max<qreal>(ratio, 0.01));
    QTextCursor cursor = imageCursor;
    if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return;
    format.setWidth(width);
    format.setHeight(height);
    cursor.setCharFormat(format);
    if (!m_document->isModified())
        m_document->setModified(true);
    emit contentChanged();
    emit layoutChanged();
}

void NoteDocumentCore::removeImageAt(const QTextCursor &imageCursor)
{
    if (m_readOnly || imageCursor.isNull())
        return;
    if (imageFormatAt(imageCursor).name().isEmpty())
        return;
    QTextCursor cursor = imageCursor;
    if (!cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor))
        return;
    cursor.removeSelectedText();
    m_cursor = cursor;
    normalizeEmptyDocument();
    markEdited(true);
}

// Find -------------------------------------------------------------------

void NoteDocumentCore::updateFindHighlightFormat()
{
    // Find highlights are painted by NoteEditorItem from findMatches().
    emit findStateChanged();
}

void NoteDocumentCore::updateFindMatches()
{
    m_findMatches.clear();
    m_findCurrent = -1;
    const QString query = m_findQuery;
    if (!query.isEmpty()) {
        const int queryLength = static_cast<int>(query.size());
        for (QTextBlock block = m_document->firstBlock(); block.isValid(); block = block.next()) {
            if (!block.isVisible())
                continue;
            const QString text = block.text();
            int from = 0;
            while (true) {
                const int index = static_cast<int>(
                    text.indexOf(query, from, Qt::CaseInsensitive));
                if (index < 0)
                    break;
                const int start = block.position() + index;
                m_findMatches.append({start, start + queryLength});
                from = index + queryLength;
            }
        }
        if (!m_findMatches.isEmpty())
            m_findCurrent = 0;
    }
    updateFindHighlightFormat();
    focusFindMatch();
}

bool NoteDocumentCore::findText(const QString &query)
{
    m_findQuery = query;
    updateFindMatches();
    return !m_findMatches.isEmpty();
}

bool NoteDocumentCore::findNext()
{
    const int count = m_findMatches.size();
    if (count == 0)
        return false;
    if (m_findCurrent < 0)
        m_findCurrent = 0;
    else
        m_findCurrent = (m_findCurrent + 1) % count;
    emit findStateChanged();
    focusFindMatch();
    return true;
}

bool NoteDocumentCore::findPrev()
{
    const int count = m_findMatches.size();
    if (count == 0)
        return false;
    if (m_findCurrent < 0)
        m_findCurrent = count - 1;
    else
        m_findCurrent = (m_findCurrent - 1 + count) % count;
    emit findStateChanged();
    focusFindMatch();
    return true;
}

void NoteDocumentCore::clearFind()
{
    m_findQuery.clear();
    m_findMatches.clear();
    m_findCurrent = -1;
    emit findStateChanged();
    emit layoutChanged();
}

QString NoteDocumentCore::findCountText() const
{
    if (m_findQuery.isEmpty())
        return QString();
    if (m_findMatches.isEmpty())
        return QStringLiteral("无匹配");
    return QStringLiteral("%1/%2").arg(m_findCurrent + 1).arg(m_findMatches.size());
}

void NoteDocumentCore::focusFindMatch()
{
    if (m_findCurrent < 0 || m_findCurrent >= m_findMatches.size())
        return;
    const QPair<int, int> match = m_findMatches.at(m_findCurrent);
    const int maxPosition = std::max(0, m_document->characterCount() - 1);
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    m_cursor.setPosition(std::clamp(match.first, 0, maxPosition));
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}

bool NoteDocumentCore::showsPlaceholder() const
{
    if (!m_document->isEmpty())
        return false;
    const QTextBlock block = m_document->firstBlock();
    if (!block.isValid())
        return false;
    const QTextBlockFormat format = block.blockFormat();
    return !block.textList() && format.headingLevel() == 0 && !isQuoteBlock(block)
        && !hasVisibleBackground(format.background()) && !isCodeBlockFormat(format);
}

void NoteDocumentCore::setPlaceholder(const QString &text)
{
    m_placeholder = text;
    emit layoutChanged();
}
