#include "NoteDocumentCore.h"

#include "NoteEditorMetrics.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QClipboard>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextList>
#include <QTextListFormat>

#include <algorithm>

using namespace NoteEditorMetrics;

void NoteDocumentCore::moveVisualLine(int delta, bool keepAnchor)
{
    if (!m_cursor.document() || !m_cursor.block().isValid() || delta == 0)
        return;
    QTextBlock block = m_cursor.block();
    QTextLayout *layout = block.layout();
    if (!layout || layout->lineCount() <= 0) {
        m_cursor.movePosition(delta > 0 ? QTextCursor::Down : QTextCursor::Up,
                              keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
        return;
    }
    const int oldAnchor = keepAnchor ? m_cursor.anchor() : m_cursor.position();
    const int local = std::clamp(m_cursor.position() - block.position(), 0,
                                 int(block.text().size()));
    QTextLine line = layout->lineForTextPosition(local);
    int lineIndex = std::clamp(line.lineNumber(), 0, layout->lineCount() - 1);
    line = layout->lineAt(lineIndex);
    const qreal offsetX = line.cursorToX(local) - line.cursorToX(line.textStart());

    const int steps = std::abs(delta);
    const int direction = delta > 0 ? 1 : -1;
    for (int step = 0; step < steps; ++step) {
        if (direction > 0) {
            if (lineIndex + 1 < layout->lineCount()) {
                ++lineIndex;
                continue;
            }
            QTextBlock next = block.next();
            while (next.isValid() && !next.isVisible())
                next = next.next();
            if (!next.isValid())
                break;
            block = next;
            layout = block.layout();
            lineIndex = 0;
            if (!layout || layout->lineCount() <= 0)
                break;
        } else {
            if (lineIndex > 0) {
                --lineIndex;
                continue;
            }
            QTextBlock previous = block.previous();
            while (previous.isValid() && !previous.isVisible())
                previous = previous.previous();
            if (!previous.isValid())
                break;
            block = previous;
            layout = block.layout();
            if (!layout || layout->lineCount() <= 0)
                break;
            lineIndex = layout->lineCount() - 1;
        }
    }

    int targetPosition = block.position();
    if (layout && layout->lineCount() > 0) {
        lineIndex = std::clamp(lineIndex, 0, layout->lineCount() - 1);
        line = layout->lineAt(lineIndex);
        const qreal targetX = line.cursorToX(line.textStart()) + offsetX;
        int targetLocal = line.xToCursor(targetX);
        targetLocal = std::clamp(targetLocal, line.textStart(),
                                 line.textStart() + line.textLength());
        targetPosition = block.position() + targetLocal;
    }
    const int maxPosition = std::max(0, m_document->characterCount() - 1);
    targetPosition = std::clamp(targetPosition, 0, maxPosition);
    m_cursor.setPosition(std::clamp(oldAnchor, 0, maxPosition));
    m_cursor.setPosition(targetPosition,
                         keepAnchor ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
}

void NoteDocumentCore::applyDefaultKey(QKeyEvent *event)
{
    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool meta = mods.testFlag(Qt::MetaModifier);
    const QTextCursor::MoveMode mode = shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
    const QString text = event->text();

    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (shift && !ctrl && !alt) {
            // Shift+Enter inserts a soft line break inside the current block.
            if (m_cursor.hasSelection())
                m_cursor.removeSelectedText();
            m_cursor.insertText(QString(QChar::LineSeparator), m_cursor.charFormat());
            return;
        }
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        const QTextBlock before = m_cursor.block();
        const bool wasHeading = before.blockFormat().headingLevel() > 0;
        m_cursor.insertBlock();
        if (wasHeading) {
            QTextBlockFormat format = m_cursor.blockFormat();
            format.setHeadingLevel(0);
            applyLineHeight(format);
            m_cursor.setBlockFormat(format);
            QTextCharFormat body;
            body.setFontFamilies(bodyFontFamilies());
            body.setFontPointSize(m_baseFontPointSize);
            body.setFontWeight(QFont::Normal);
            body.setForeground(m_palette.ink);
            m_cursor.setBlockCharFormat(body);
            m_cursor.setCharFormat(body);
        }
        return;
    }

    if (ctrl && !alt && !meta) {
        switch (key) {
        case Qt::Key_A:
            m_cursor.select(QTextCursor::Document);
            return;
        case Qt::Key_C:
            copy();
            return;
        case Qt::Key_X:
            cut();
            return;
        case Qt::Key_V:
            paste();
            return;
        case Qt::Key_Z:
            if (shift)
                redo();
            else
                undo();
            return;
        case Qt::Key_Y:
            redo();
            return;
        case Qt::Key_Left:
            m_cursor.movePosition(QTextCursor::PreviousWord, mode);
            return;
        case Qt::Key_Right:
            m_cursor.movePosition(QTextCursor::NextWord, mode);
            return;
        case Qt::Key_Up:
            m_cursor.movePosition(QTextCursor::Start, mode);
            return;
        case Qt::Key_Down:
            m_cursor.movePosition(QTextCursor::End, mode);
            return;
        case Qt::Key_Home:
            m_cursor.movePosition(QTextCursor::Start, mode);
            return;
        case Qt::Key_End:
            m_cursor.movePosition(QTextCursor::End, mode);
            return;
        default:
            break;
        }
    }

    if (!ctrl && !alt && !meta && !text.isEmpty()
        && (isSinglePrintableCodePoint(text)
            || (text.size() == 1 && text.at(0) == QChar(' ')))) {
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        m_cursor.insertText(text, m_cursor.charFormat());
        return;
    }
    if (!ctrl && !alt && !meta && key == Qt::Key_Backspace) {
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        else
            m_cursor.deletePreviousChar();
        return;
    }
    if (!ctrl && !alt && !meta && key == Qt::Key_Delete) {
        if (m_cursor.hasSelection())
            m_cursor.removeSelectedText();
        else
            m_cursor.deleteChar();
        return;
    }

    switch (key) {
    case Qt::Key_Left:
        if (!shift && m_cursor.hasSelection()) {
            m_cursor.setPosition(m_cursor.selectionStart());
        } else {
            m_cursor.movePosition(QTextCursor::Left, mode);
        }
        return;
    case Qt::Key_Right:
        if (!shift && m_cursor.hasSelection()) {
            m_cursor.setPosition(m_cursor.selectionEnd());
        } else {
            m_cursor.movePosition(QTextCursor::Right, mode);
        }
        return;
    case Qt::Key_Up:
        moveVisualLine(-1, shift);
        return;
    case Qt::Key_Down:
        moveVisualLine(1, shift);
        return;
    case Qt::Key_Home:
        m_cursor.movePosition(ctrl ? QTextCursor::Start : QTextCursor::StartOfLine, mode);
        return;
    case Qt::Key_End:
        m_cursor.movePosition(ctrl ? QTextCursor::End : QTextCursor::EndOfLine, mode);
        return;
    case Qt::Key_PageUp: {
        const qreal lineHeight = std::max<qreal>(
            12.0, targetLineHeightPixels(m_cursor.blockFormat(), m_baseFontPointSize));
        const int lines = std::max(1, int(m_viewportHeight / lineHeight));
        m_cursor.movePosition(QTextCursor::Up, mode, lines);
        return;
    }
    case Qt::Key_PageDown: {
        const qreal lineHeight = std::max<qreal>(
            12.0, targetLineHeightPixels(m_cursor.blockFormat(), m_baseFontPointSize));
        const int lines = std::max(1, int(m_viewportHeight / lineHeight));
        m_cursor.movePosition(QTextCursor::Down, mode, lines);
        return;
    }
    case Qt::Key_Tab:
        if (!ctrl && !alt && !meta) {
            if (m_cursor.hasSelection())
                m_cursor.removeSelectedText();
            m_cursor.insertText(QStringLiteral("\t"), m_cursor.charFormat());
        }
        return;
    case Qt::Key_Backtab:
        return;
    default:
        break;
    }
}

void NoteDocumentCore::moveCursorForReadOnlyKey(QKeyEvent *event)
{
    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const QTextCursor::MoveMode mode = shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
    if (ctrl && key == Qt::Key_A) {
        m_cursor.select(QTextCursor::Document);
        return;
    }
    if (ctrl && key == Qt::Key_C) {
        copy();
        return;
    }
    switch (key) {
    case Qt::Key_Left:
        if (!shift && m_cursor.hasSelection())
            m_cursor.setPosition(m_cursor.selectionStart());
        else
            m_cursor.movePosition(QTextCursor::Left, mode);
        break;
    case Qt::Key_Right:
        if (!shift && m_cursor.hasSelection())
            m_cursor.setPosition(m_cursor.selectionEnd());
        else
            m_cursor.movePosition(QTextCursor::Right, mode);
        break;
    case Qt::Key_Up:
        moveVisualLine(-1, shift);
        break;
    case Qt::Key_Down:
        moveVisualLine(1, shift);
        break;
    case Qt::Key_Home:
        m_cursor.movePosition(ctrl ? QTextCursor::Start : QTextCursor::StartOfLine, mode);
        break;
    case Qt::Key_End:
        m_cursor.movePosition(ctrl ? QTextCursor::End : QTextCursor::EndOfLine, mode);
        break;
    case Qt::Key_PageUp:
        m_cursor.movePosition(QTextCursor::Up, mode, 10);
        break;
    case Qt::Key_PageDown:
        m_cursor.movePosition(QTextCursor::Down, mode, 10);
        break;
    default:
        break;
    }
}

bool NoteDocumentCore::handleKeyPress(QKeyEvent *event)
{
    if (!event)
        return false;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    auto finish = [&](bool accepted) {
        notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
        if (accepted)
            event->accept();
        return accepted;
    };

    const int key = event->key();
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    const bool ctrl = modifiers.testFlag(Qt::ControlModifier);
    const bool shift = modifiers.testFlag(Qt::ShiftModifier);
    const bool alt = modifiers.testFlag(Qt::AltModifier);
    const bool meta = modifiers.testFlag(Qt::MetaModifier);
    const Qt::KeyboardModifiers findModifiers = modifiers & (Qt::AltModifier | Qt::MetaModifier);

    if (key == Qt::Key_F && ctrl && findModifiers == Qt::NoModifier) {
        emit findRequested();
        return finish(true);
    }
    if (key == Qt::Key_S && ctrl && findModifiers == Qt::NoModifier) {
        emit saveRequested();
        return finish(true);
    }
    if (key == Qt::Key_E && ctrl && findModifiers == Qt::NoModifier) {
        if (!m_readOnly)
            toggleInlineCode();
        return finish(true);
    }
    if (key == Qt::Key_Slash && ctrl && findModifiers == Qt::NoModifier) {
        if (!m_readOnly)
            emit insertMenuRequested();
        return finish(true);
    }

    if (m_readOnly) {
        if (key == Qt::Key_Escape) {
            event->ignore();
            return false;
        }
        moveCursorForReadOnlyKey(event);
        return finish(true);
    }

    clearInlineCodeSeparatorFormat();

    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        const QTextCursor cursor = m_cursor;
        bool protectedOnly = true;
        if (!cursor.hasSelection()) {
            const int position = cursor.position();
            protectedOnly = key == Qt::Key_Backspace
                ? isProtectedInlineCodeSpaceAt(position - 1)
                : isProtectedInlineCodeSpaceAt(position);
        } else {
            for (int position = cursor.selectionStart(); position < cursor.selectionEnd();
                 ++position) {
                if (!isProtectedInlineCodeSpaceAt(position)) {
                    protectedOnly = false;
                    break;
                }
            }
        }
        if (protectedOnly)
            return finish(true);
    }

    if (!m_cursor.hasSelection()
        && (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter)) {
        tryAutoLinkBeforeCursor();
    }

    if (!inCodeBlock())
        m_codeBlockMode = false;

    if (key == Qt::Key_Escape) {
        emit editFinished();
        event->ignore();
        return finish(false);
    }

    // Enter on an empty todo item steps back one level, then leaves the list.
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !m_cursor.hasSelection()) {
        const QTextBlock block = m_cursor.block();
        const QString text = block.text();
        if (text == QStringLiteral("☐ ") || text == QStringLiteral("☑ ")) {
            const int level = todoLevel(block);
            if (level > 0) {
                QTextCursor cursor(block);
                QTextBlockFormat blockFormat = cursor.blockFormat();
                blockFormat.setLeftMargin(TodoGutter + (level - 1) * TodoIndentStep);
                applyLineHeight(blockFormat);
                cursor.setBlockFormat(blockFormat);
                cursor.movePosition(QTextCursor::EndOfBlock);
                m_cursor = cursor;
                return finish(true);
            }
            QTextCursor cursor(block);
            cursor.movePosition(QTextCursor::StartOfBlock);
            cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.setLeftMargin(0);
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            m_cursor = cursor;
            normalizeEmptyDocument();
            return finish(true);
        }
        if (text.isEmpty() && isQuoteBlock(block)) {
            applyQuoteFormat(false);
            markEdited(true);
            return finish(true);
        }
    }

    if (key == Qt::Key_Return && ctrl && inCodeBlock()) {
        QTextCursor group(m_document);
        group.beginEditBlock();
        QTextCursor cursor = m_cursor;
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
        m_cursor = cursor;
        m_codeBlockMode = false;
        convertBlockToBody();
        group.endEditBlock();
        markEdited(true);
        return finish(true);
    }

    if (key == Qt::Key_Backspace && !m_cursor.hasSelection()
        && m_cursor.positionInBlock() == 0) {
        const QTextBlockFormat blockFormat = m_cursor.blockFormat();
        if (blockFormat.headingLevel() != 0 || isQuoteBlock(m_cursor.block())
            || hasVisibleBackground(blockFormat.background())) {
            convertBlockToBody();
            return finish(true);
        }
    }

    if (!m_cursor.hasSelection() && isTodoBlock(m_cursor.block())
        && (key == Qt::Key_Tab || key == Qt::Key_Backtab)) {
        const QTextBlock block = m_cursor.block();
        const int level = todoLevel(block);
        int target = key == Qt::Key_Tab ? level + 1 : level - 1;
        if (key == Qt::Key_Tab) {
            const QTextBlock previous = block.previous();
            const int limit = previous.isValid() ? todoLevel(previous) + 1 : MaxTodoLevel;
            target = std::min(target, limit);
        }
        target = std::clamp(target, 0, MaxTodoLevel);
        if (target != level)
            shiftTodoLevel(block, target - level);
        return finish(true);
    }

    if (!m_cursor.hasSelection() && m_cursor.block().textList()
        && (key == Qt::Key_Tab || key == Qt::Key_Backtab)) {
        const QTextBlock block = m_cursor.block();
        const int level = block.textList()->format().indent();
        if (key == Qt::Key_Tab) {
            const QTextBlock previous = block.previous();
            QTextList *previousList = previous.isValid()
                    && blocksShareContainer(block, previous)
                ? previous.textList() : nullptr;
            if (previousList) {
                const int target = std::min({level + 1,
                                             previousList->format().indent() + 1,
                                             MaxListIndent});
                if (target > level)
                    shiftListLevel(block, target - level);
            }
        } else if (level > 1) {
            shiftListLevel(block, -1);
        }
        return finish(true);
    }

    if (ctrl && key == Qt::Key_Period && !m_cursor.hasSelection()) {
        const QTextBlock block = m_cursor.block();
        if (isTodoBlock(block) && hasTodoChildren(block)) {
            QTextCursor group(m_document);
            group.beginEditBlock();
            setTodoCollapsed(block, !isTodoCollapsed(block));
            applyTodoVisibility();
            group.endEditBlock();
            emit collapsedTodosChanged();
            emit contentChanged();
            emit layoutChanged();
        }
        return finish(true);
    }

    if (ctrl) {
        switch (key) {
        case Qt::Key_B:
            toggleBold();
            return finish(true);
        case Qt::Key_U:
            toggleUnderline();
            return finish(true);
        case Qt::Key_K:
            insertLink();
            return finish(true);
        default:
            break;
        }
    }
    if (ctrl && shift) {
        if (key == Qt::Key_7) {
            toggleNumberList();
            return finish(true);
        }
        if (key == Qt::Key_8) {
            toggleBulletList();
            return finish(true);
        }
        if (key == Qt::Key_9) {
            toggleTodo();
            return finish(true);
        }
    }

    // Markdown block-prefix shortcuts on Space.
    if (key == Qt::Key_Space && !m_cursor.hasSelection()) {
        QTextCursor cursor = m_cursor;
        const QTextBlock block = cursor.block();
        const QString before = block.text().left(cursor.positionInBlock());
        const QString prefix = before.trimmed();
        const int prefixStart = before.size() - prefix.size();
        if (!prefix.isEmpty() && before.mid(prefixStart) == prefix) {
            enum class Kind { None, H1, H2, H3, Bullet, Number, Todo, Fence, Quote, Rule };
            Kind kind = Kind::None;
            if (prefix == QLatin1String("#"))
                kind = Kind::H1;
            else if (prefix == QLatin1String("##"))
                kind = Kind::H2;
            else if (prefix == QLatin1String("###"))
                kind = Kind::H3;
            else if (prefix == QLatin1String("-") || prefix == QLatin1String("*"))
                kind = Kind::Bullet;
            else if (prefix == QLatin1String("1.")
                     && block.blockFormat().headingLevel() == 0)
                kind = Kind::Number;
            else if (prefix == QLatin1String("[ ]") || prefix == QLatin1String("[]"))
                kind = Kind::Todo;
            else if (prefix == QLatin1String("```"))
                kind = Kind::Fence;
            else if (prefix == QLatin1String(">"))
                kind = Kind::Quote;
            else if (prefix == QLatin1String("---"))
                kind = Kind::Rule;

            if (kind != Kind::None) {
                QTextCursor remove = cursor;
                remove.setPosition(block.position() + prefixStart);
                remove.setPosition(block.position() + before.size(), QTextCursor::KeepAnchor);
                remove.removeSelectedText();
                m_cursor = remove;
                switch (kind) {
                case Kind::H1: setHeadingLevel(1); break;
                case Kind::H2: setHeadingLevel(2); break;
                case Kind::H3: setHeadingLevel(3); break;
                case Kind::Bullet: toggleBulletList(); break;
                case Kind::Number: toggleNumberList(); break;
                case Kind::Todo: toggleTodo(); break;
                case Kind::Fence:
                    m_codeBlockMode = !m_codeBlockMode;
                    applyCodeBlockFormat();
                    break;
                case Kind::Quote: applyQuoteFormat(true); markEdited(true); break;
                case Kind::Rule: insertHorizontalRule(); break;
                case Kind::None: break;
                }
                return finish(true);
            }
        }
    }

    // Enter in a parent todo inserts the new sibling after the whole subtree.
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !m_cursor.hasSelection()) {
        const QTextBlock block = m_cursor.block();
        if (isTodoBlock(block) && hasTodoChildren(block)) {
            const qreal margin = std::max<qreal>(block.blockFormat().leftMargin(), TodoGutter);
            QTextBlock last = block;
            while (last.next().isValid() && todoLevel(last.next()) > todoLevel(block))
                last = last.next();
            QTextCursor cursor(last);
            cursor.movePosition(QTextCursor::EndOfBlock);
            cursor.beginEditBlock();
            cursor.insertBlock();
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.setHeadingLevel(0);
            blockFormat.setBackground(Qt::transparent);
            blockFormat.setLeftMargin(margin);
            blockFormat.setProperty(TodoCollapsedProperty, false);
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            QTextCharFormat fresh;
            fresh.setFontStrikeOut(false);
            fresh.setForeground(m_palette.ink);
            QTextCharFormat glyph;
            glyph.setForeground(QColor(0, 0, 0, 0));
            cursor.insertText(QStringLiteral("☐"), glyph);
            cursor.insertText(QStringLiteral(" "), fresh);
            cursor.endEditBlock();
            m_cursor = cursor;
            applyTodoVisibility();
            emit contentChanged();
            emit layoutChanged();
            return finish(true);
        }
    }

    const Qt::KeyboardModifiers enterBlockers = modifiers
        & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    const bool plainEnter = (key == Qt::Key_Return || key == Qt::Key_Enter)
        && enterBlockers == Qt::NoModifier && !m_cursor.hasSelection();
    bool manualPlainBlockInsert = false;
    if (plainEnter) {
        const QTextCursor cursor = m_cursor;
        const QTextBlock block = cursor.block();
        manualPlainBlockInsert = cursor.currentTable() == nullptr
            && block.text().isEmpty() && !block.textList()
            && block.blockFormat().headingLevel() == 0
            && !isQuoteBlock(block) && !isCodeBlockFormat(block.blockFormat())
            && !isTodoBlock(block);
    }

    const QTextBlock beforeBlock = m_cursor.block();
    const bool wasTodo = isTodoBlock(beforeBlock);
    const bool wasQuote = isQuoteBlock(beforeBlock);
    const bool beforeRule = beforeBlock.text() == horizontalRuleText();
    const qreal todoMargin = beforeBlock.blockFormat().leftMargin();
    const bool wasCode = inCodeBlock();
    const bool enterKey = key == Qt::Key_Return || key == Qt::Key_Enter;
    const bool pasteShortcut = (ctrl && key == Qt::Key_V)
        || (shift && key == Qt::Key_Insert);
    const QTextCursor beforeEditCursor = m_cursor;
    const int editRangeStart = beforeEditCursor.selectionStart();
    const int editRangeEnd = beforeEditCursor.selectionEnd();
    const bool insertsText = !ctrl && !alt
        && (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter
            || isSinglePrintableCodePoint(event->text()));
    const bool insertAutoSpace = insertsText && !event->text().isEmpty()
        && shouldInsertCjkLatinSpace(leadingCodePoint(event->text()));
    const bool textEditKey = !pasteShortcut
        && (insertsText || key == Qt::Key_Backspace || key == Qt::Key_Delete
            || (ctrl && key == Qt::Key_X));
    const bool endActiveAnchorEdit = pasteShortcut
        || key == Qt::Key_Return || key == Qt::Key_Enter
        || key == Qt::Key_Escape || key == Qt::Key_Tab
        || key == Qt::Key_Backtab || key == Qt::Key_Left
        || key == Qt::Key_Right || key == Qt::Key_Up
        || key == Qt::Key_Down || key == Qt::Key_Home
        || key == Qt::Key_End
        || ctrl || alt || beforeEditCursor.hasSelection();
    if (endActiveAnchorEdit) {
        resetAnchorEditState();
    } else if (!m_anchorEditHref.isEmpty()) {
        const int position = beforeEditCursor.position();
        const QTextBlock block = beforeEditCursor.block();
        bool matches = false;
        if (position > block.position()) {
            QTextCursor previous(m_document);
            previous.setPosition(position);
            const QTextCharFormat format = previous.charFormat();
            matches = format.isAnchor()
                && (m_anchorEditAutoUrl || format.anchorHref() == m_anchorEditHref);
        }
        if (!matches)
            resetAnchorEditState();
    }
    int editStart = editRangeStart;
    int editEnd = editRangeEnd;
    bool collapsedInsertion = false;
    int insertPosition = editRangeStart;
    if (!beforeEditCursor.hasSelection()) {
        const int position = beforeEditCursor.position();
        if (key == Qt::Key_Backspace && position > 0) {
            editStart = position - 1;
            editEnd = position;
        } else if (key == Qt::Key_Delete) {
            editStart = position;
            editEnd = position + 1;
        } else if (!(ctrl && key == Qt::Key_X)) {
            editStart = position;
            editEnd = position;
            collapsedInsertion = insertsText;
            insertPosition = position;
        }
    }
    const QList<AnchorEditSnapshot> snapshots = textEditKey
        ? collectAnchorEditSnapshots(editStart, editEnd, collapsedInsertion, insertPosition)
        : QList<AnchorEditSnapshot>();
    if (textEditKey && beforeEditCursor.hasSelection() && !snapshots.isEmpty()) {
        for (const AnchorEditSnapshot &snapshot : snapshots) {
            const bool wholeAnchor = beforeEditCursor.selectionStart() <= snapshot.start
                && beforeEditCursor.selectionEnd() >= snapshot.end;
            if (!snapshot.autoUrl || wholeAnchor) {
                m_anchorEditHref = snapshot.href;
                m_anchorEditAutoUrl = snapshot.autoUrl;
                break;
            }
        }
    }
    const int oldCharCount = m_document->characterCount();
    const Qt::KeyboardModifiers navigationModifiers = modifiers
        & (Qt::AltModifier | Qt::MetaModifier);
    const bool navigationKey = !insertsText && !enterKey
        && navigationModifiers == Qt::NoModifier
        && (key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Up
            || key == Qt::Key_Down || key == Qt::Key_Home || key == Qt::Key_End
            || key == Qt::Key_PageUp || key == Qt::Key_PageDown);
    const bool groupsEdits = textEditKey || pasteShortcut
        || key == Qt::Key_Return || key == Qt::Key_Enter
        || key == Qt::Key_Tab || key == Qt::Key_Backtab;

    QTextCursor keyGroup(m_document);
    if (groupsEdits)
        keyGroup.beginEditBlock();
    if (insertsText)
        preparePlainInputAfterLink();
    if (insertAutoSpace)
        m_cursor.insertText(QStringLiteral(" "), m_cursor.charFormat());
    if (manualPlainBlockInsert) {
        QTextCursor cursor = m_cursor;
        const QTextBlockFormat blockFormat = cursor.blockFormat();
        cursor.insertBlock(blockFormat);
        m_cursor = cursor;
        event->accept();
    } else {
        applyDefaultKey(event);
    }

    if (key == Qt::Key_Right || key == Qt::Key_Down
        || key == Qt::Key_PageDown || key == Qt::Key_End) {
        moveAcrossHiddenBlocks(true);
    } else if (key == Qt::Key_Left || key == Qt::Key_Up
               || key == Qt::Key_PageUp || key == Qt::Key_Home) {
        moveAcrossHiddenBlocks(false);
    }
    if (textEditKey && !snapshots.isEmpty())
        synchronizeAnchorsAfterEdit(snapshots, editStart, editEnd, oldCharCount);

    if (navigationKey) {
        if (groupsEdits)
            keyGroup.endEditBlock();
        event->accept();
        return finish(true);
    }

    const QString eventText = event->text();
    if (eventText == QLatin1String("*")) {
        if (!tryInlineMarkdownAfterTyping(QStringLiteral("**"), [this] { toggleBold(); }))
            tryInlineMarkdownAfterTyping(QStringLiteral("*"), [this] { toggleItalic(); });
    } else if (eventText == QLatin1String("~")) {
        tryInlineMarkdownAfterTyping(QStringLiteral("~~"), [this] { toggleStrike(); });
    } else if (eventText == QLatin1String("`")) {
        tryInlineMarkdownAfterTyping(QStringLiteral("`"), [this] { toggleInlineCode(); });
    }

    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (wasTodo) {
            QTextCursor cursor = m_cursor;
            QTextCharFormat glyph;
            glyph.setForeground(QColor(0, 0, 0, 0));
            QTextCharFormat fresh;
            fresh.setFontStrikeOut(false);
            fresh.setForeground(m_palette.ink);
            cursor.insertText(QStringLiteral("☐"), glyph);
            cursor.insertText(QStringLiteral(" "), fresh);
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.setLeftMargin(std::max<qreal>(todoMargin, TodoGutter));
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            m_cursor = cursor;
            QTextCursor rest(m_cursor.block());
            rest.setPosition(m_cursor.block().position() + 1);
            rest.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            if (rest.hasSelection())
                rest.mergeCharFormat(fresh);
            m_cursor = cursor;
        }
        if (wasQuote) {
            applyQuoteFormat(true);
        }
        if (wasCode && m_codeBlockMode) {
            applyCodeBlockFormat();
        } else {
            QTextCursor cursor = m_cursor;
            QTextBlockFormat blockFormat = cursor.blockFormat();
            blockFormat.clearProperty(CodeBlockProperty);
            blockFormat.setBackground(Qt::transparent);
            applyLineHeight(blockFormat);
            cursor.setBlockFormat(blockFormat);
            QTextCharFormat charFormat;
            charFormat.setBackground(Qt::transparent);
            if (wasCode) {
                charFormat.setFontFamilies(bodyFontFamilies());
                charFormat.setFontPointSize(m_baseFontPointSize);
                charFormat.setFontFixedPitch(false);
                charFormat.setForeground(m_palette.ink);
            }
            cursor.mergeCharFormat(charFormat);
            m_cursor = cursor;
        }
    }

    if (wasTodo || wasQuote || wasCode) {
        QTextCursor cursor = m_cursor;
        QTextBlockFormat blockFormat = cursor.blockFormat();
        if (applyLineHeight(blockFormat)) {
            cursor.setBlockFormat(blockFormat);
            m_cursor = cursor;
        }
    }

    const int normalizedRangeStart = std::min(beforeEditCursor.position(), m_cursor.position());
    const int normalizedRangeEnd = std::max(beforeEditCursor.position(), m_cursor.position());
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        // First normalization pass: reconcile inline-code separators around the
        // block split so an orphaned trailing separator does not make the new
        // block look non-empty before the format cleanup below.
        normalizeInlineCodeSpaces();
        QTextCursor cursor = m_cursor;
        if (!cursor.hasSelection() && cursor.block().text().isEmpty()) {
            auto withoutLink = [this](QTextCharFormat format) {
                format.setAnchor(false);
                format.setAnchorHref(QString());
                format.setFontUnderline(false);
                format.setForeground(m_palette.ink);
                format.clearProperty(InlineCodeSeparatorProperty);
                if (isCodeCharFormat(format)) {
                    format.setFontFamilies(bodyFontFamilies());
                    format.setFontPointSize(m_baseFontPointSize);
                    format.setFontFixedPitch(false);
                    format.setBackground(Qt::transparent);
                }
                return format;
            };
            bool cleared = false;
            QTextCharFormat blockFormat = cursor.blockCharFormat();
            if (blockFormat.isAnchor() || isCodeCharFormat(blockFormat)
                || blockFormat.hasProperty(InlineCodeSeparatorProperty)) {
                cursor.setBlockCharFormat(withoutLink(blockFormat));
                cleared = true;
            }
            if (cursor.charFormat().isAnchor() || isCodeCharFormat(cursor.charFormat())
                || cursor.charFormat().hasProperty(InlineCodeSeparatorProperty)) {
                const QTextCharFormat plain = withoutLink(cursor.charFormat());
                cursor.setCharFormat(plain);
                cleared = true;
            }
            if (cleared)
                m_cursor = cursor;
        }
    }

    normalizeEmptyDocument();
    const QTextBlock afterBlock = m_cursor.block();
    const bool roleChanged = isTodoBlock(afterBlock) != wasTodo
        || (afterBlock.text() == horizontalRuleText()) != beforeRule;
    const bool structuralEdit = key == Qt::Key_Return || key == Qt::Key_Enter
        || key == Qt::Key_Backspace || key == Qt::Key_Delete
        || (ctrl && key == Qt::Key_X) || roleChanged;
    if (structuralEdit)
        normalizeBlockLayout();
    applyTodoVisibility();
    int spanStart = normalizedRangeStart;
    int spanEnd = normalizedRangeEnd;
    if (afterBlock.isValid()) {
        spanStart = std::min(spanStart, afterBlock.position());
        spanEnd = std::max(spanEnd, afterBlock.position() + afterBlock.length() - 1);
    }
    if (enterKey) {
        // Second normalization pass after block-layout/todo-visibility updates:
        // structural role changes on the new paragraph may alter code-block
        // classification, so separators are reconciled once more.
        normalizeInlineCodeSpaces();
    } else {
        normalizeInlineCodeSpaces(spanStart, spanEnd);
    }
    if (groupsEdits)
        keyGroup.endEditBlock();
    if (enterKey)
        event->accept();

    return finish(true);
}

void NoteDocumentCore::commitImeText(const QString &commitString)
{
    if (m_readOnly || commitString.isEmpty())
        return;
    const int oldPosition = m_cursor.position();
    const int oldAnchor = m_cursor.anchor();
    const bool oldHasSelection = m_cursor.hasSelection();
    clearInlineCodeSeparatorFormat();
    const QTextBlock beforeBlock = m_cursor.block();
    const bool wasTodo = isTodoBlock(beforeBlock);
    const bool hadSelection = m_cursor.hasSelection();
    const bool insertAutoSpace = !hadSelection
        && shouldInsertCjkLatinSpace(leadingCodePoint(commitString));
    const QTextCursor beforeEditCursor = m_cursor;
    const int editRangeStart = beforeEditCursor.selectionStart();
    const int editRangeEnd = beforeEditCursor.selectionEnd();
    if (hadSelection) {
        resetAnchorEditState();
    } else if (!m_anchorEditHref.isEmpty()) {
        bool matches = false;
        if (editRangeStart > beforeEditCursor.block().position()) {
            QTextCursor previous(m_document);
            previous.setPosition(editRangeStart);
            const QTextCharFormat format = previous.charFormat();
            matches = format.isAnchor()
                && (m_anchorEditAutoUrl || format.anchorHref() == m_anchorEditHref);
        }
        if (!matches)
            resetAnchorEditState();
    }
    const QList<AnchorEditSnapshot> snapshots = collectAnchorEditSnapshots(
        editRangeStart, editRangeEnd, !hadSelection, editRangeStart);
    if (hadSelection && !snapshots.isEmpty()) {
        for (const AnchorEditSnapshot &snapshot : snapshots) {
            const bool wholeAnchor = beforeEditCursor.selectionStart() <= snapshot.start
                && beforeEditCursor.selectionEnd() >= snapshot.end;
            if (!snapshot.autoUrl || wholeAnchor) {
                m_anchorEditHref = snapshot.href;
                m_anchorEditAutoUrl = snapshot.autoUrl;
                break;
            }
        }
    }
    const int oldCharCount = m_document->characterCount();
    const QString text = insertAutoSpace ? QStringLiteral(" ") + commitString : commitString;

    QTextCursor group(m_document);
    group.beginEditBlock();
    preparePlainInputAfterLink();
    m_cursor.insertText(text, m_cursor.charFormat());
    synchronizeAnchorsAfterEdit(snapshots, editRangeStart, editRangeEnd, oldCharCount);
    const QTextBlock afterBlock = m_cursor.block();
    const bool roleChanged = isTodoBlock(afterBlock) != wasTodo;
    if (hadSelection || roleChanged)
        normalizeBlockLayout();
    applyTodoVisibility();
    normalizeInlineCodeSpaces(editRangeStart, m_cursor.position());
    group.endEditBlock();
    markEdited(false);
    notifyCursorChanged(oldPosition, oldAnchor, oldHasSelection);
}
