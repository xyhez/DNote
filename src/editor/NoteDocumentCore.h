#pragma once

#include "theme/Theme.h"
#include "model/Note.h"

#include <QColor>
#include <QImage>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextFormat>

#include <functional>

class QKeyEvent;
class QMimeData;
class QTextDocument;
class QTextTable;

/**
 * @brief Widget-free editing core for the native QML note editor.
 *
 * Owns a QTextDocument and all document-level behaviour ported from the
 * Widgets NoteEditor: HTML/Markdown round trips, block/character formatting,
 * todo folding, tables, images, links, find and clean undo transactions.
 * It has no QtWidgets dependency so NoteEditorItem can drive it from Qt Quick.
 */
class NoteDocumentCore : public QObject
{
    Q_OBJECT
public:
    explicit NoteDocumentCore(QObject *parent = nullptr);
    ~NoteDocumentCore() override;

    QTextDocument *document() const;

    void setPageWidth(qreal width);
    qreal pageWidth() const { return m_pageWidth; }
    void setViewportHeight(qreal height);
    qreal viewportHeight() const { return m_viewportHeight; }

    void setReadOnly(bool readOnly);
    bool isReadOnly() const { return m_readOnly; }

    QTextCursor cursor() const { return m_cursor; }
    void setCursor(const QTextCursor &cursor);
    void setCursorPosition(int position);
    QRectF documentCursorRect(const QTextCursor &cursor = QTextCursor()) const;
    QTextCursor cursorForDocumentPoint(const QPointF &point) const;
    QString anchorAtDocumentPoint(const QPointF &point) const;

    QTextCharFormat currentCharFormat() const { return m_cursor.charFormat(); }
    void mergeCurrentCharFormat(const QTextCharFormat &format);
    void setCurrentCharFormat(const QTextCharFormat &format);

    void setNoteColor(NoteColor color, const QString &customColor = QString());
    NoteColor noteColor() const { return m_color; }
    QString customColor() const { return m_customColor; }
    const Theme::NotePalette &palette() const { return m_palette; }

    void setNoteFontFamily(const QString &family);
    void setDefaultFontFamily(const QString &family);
    void setBaseFontPointSize(int pointSize);
    int baseFontPointSize() const { return m_baseFontPointSize; }
    void setLegacyLayout(bool legacy);

    void loadHtml(const QString &html);
    void setPlainText(const QString &text);
    void clear();
    QString noteHtml() const;
    QString toPlainText() const;
    QString noteMarkdown() const;
    void loadMarkdown(const QString &markdown);
    void replaceSelectionWithMarkdown(const QString &markdown);
    void insertMarkdownText(const QString &text);

    void selectAll();
    bool hasSelection() const { return m_cursor.hasSelection(); }
    QString selectedText() const;
    void copy();
    void cut();
    void paste();
    void copyMarkdown() const;
    void insertPlainText(const QString &text);
    bool insertMimeData(const QMimeData *source);
    bool canInsertMimeData(const QMimeData *source) const;

    void undo();
    void redo();
    void markClean();

    void setTextAlignment(Qt::Alignment alignment);
    Qt::Alignment textAlignment() const;
    void toggleBold();
    void toggleItalic();
    void toggleUnderline();
    void toggleStrike();
    void toggleBulletList();
    void toggleNumberList();
    void toggleTodo();
    void toggleInlineCode();
    void toggleCodeBlock();
    void toggleQuote();
    void insertHorizontalRule();
    void clearFormatting();
    void setHighlight(const QColor &color);
    void setTextColor(const QColor &color);
    void setSelectionFontPointSize(int pointSize);
    qreal currentTextPointSize() const;
    void setHeadingLevel(int level);
    int headingLevel() const;
    int listStyle() const;
    void insertLink();
    void insertLink(const QString &url, const QString &label = QString());
    void applyLink(const QString &href, const QString &label = QString());

    bool bold() const;
    bool italic() const;
    bool underline() const;
    bool strike() const;
    bool inList() const;
    bool inTodo() const;
    bool inCodeBlock() const;
    bool inQuote() const;

    bool isTodoBlock(const QTextBlock &block) const;
    int todoLevel(const QTextBlock &block) const;
    bool hasTodoChildren(const QTextBlock &block) const;
    bool isTodoCollapsed(const QTextBlock &block) const;
    QStringList collapsedTodoIndexes() const;
    void applyCollapsedTodos(const QStringList &indexes);
    void setTodoCollapsed(const QTextBlock &block, bool collapsed);
    void toggleTodoAtBlock(const QTextBlock &block);
    void applyTodoVisibility();
    QRectF todoToggleRect(const QTextBlock &block) const;
    QRectF todoCheckboxRect(const QTextBlock &block) const;
    bool isQuoteBlock(const QTextBlock &block) const;
    bool isCodeBlock(const QTextBlock &block) const;
    bool isRuleBlock(const QTextBlock &block) const;

    void insertTable(int rows, int columns);
    void addTableRowAfter();
    void addTableColumnAfter();
    void toggleTableHeaderRow();
    void deleteTableRow();
    void deleteTableColumn();
    void deleteTable();
    bool inTable() const;

    bool insertImagePath(const QString &path);
    bool replaceImagePath(const QString &path, const QTextCursor &imageCursor);
    QTextCursor imageCursorAt(const QTextCursor &hitCursor) const;
    bool imageIsBlockLevel(const QTextCursor &imageCursor) const;
    QTextImageFormat imageFormatAt(const QTextCursor &imageCursor) const;
    QRectF imageRectAt(const QTextCursor &imageCursor) const;
    void applyImageSize(const QTextCursor &imageCursor, qreal width, qreal height);
    void setImageWidthPercent(const QTextCursor &imageCursor, int percent, qreal viewportWidth);
    void removeImageAt(const QTextCursor &imageCursor);
    void clearImageResourceCache();

    bool findText(const QString &query);
    bool findNext();
    bool findPrev();
    void clearFind();
    QString findQuery() const { return m_findQuery; }
    int findCurrentIndex() const { return m_findCurrent; }
    int findMatchCount() const { return m_findMatches.size(); }
    QString findCountText() const;
    QList<QPair<int, int>> findMatches() const { return m_findMatches; }

    bool handleKeyPress(QKeyEvent *event);
    void commitImeText(const QString &commitString);
    void resetAnchorEditState();

    bool showsPlaceholder() const;
    void setPlaceholder(const QString &text);
    QString placeholder() const { return m_placeholder; }

signals:
    void contentChanged();
    void formatStateChanged();
    void cursorPositionChanged();
    void selectionChanged();
    void dirtyChanged(bool dirty);
    void layoutChanged();
    void collapsedTodosChanged();
    void findStateChanged();
    void findRequested();
    void insertMenuRequested();
    void linkInsertRequested();
    void imageInsertRequested();
    void imagePasted(const QImage &image);
    void imageFileRequested(const QString &path);
    void imageInserted(const QString &path);
    void imageReplaced(const QString &path);
    void editFinished();
    void saveRequested();

private:
    void applyFontFamily();
    QString effectiveFontFamily() const;
    QString bodyFontFamily() const;
    QStringList bodyFontFamilies() const;
    bool applyLineHeight(QTextBlockFormat &format) const;
    void migrateLegacyLayout();
    void normalizeBlockLayout();
    void normalizeEmptyDocument();
    void normalizeInlineCodeSpaces(int rangeStart = -1, int rangeEnd = -1);
    void clearInlineCodeSeparatorFormat();
    bool isAutoInlineCodeSeparatorAt(int position) const;
    bool isProtectedInlineCodeSpaceAt(int position) const;
    void applyCodeBlockFormat();
    void applyQuoteFormat(bool on);
    void convertBlockToBody();
    void toggleList(int style);
    void shiftListLevel(const QTextBlock &block, int delta);
    void shiftTodoLevel(const QTextBlock &block, int delta);
    void moveAcrossHiddenBlocks(bool forward);
    void rememberTableBlocks(QTextTable *table);
    void refreshTablePalette();
    void applyInkColor(const Theme::NotePalette &oldPalette, const Theme::NotePalette &newPalette);
    void updateFindMatches();
    void focusFindMatch();
    void applyFindHighlights();
    void updateFindHighlightFormat();

    QTextCharFormat linkCharFormat(const QString &href) const;
    void resetLinkCharFormat();
    bool atLinkEndBoundary() const;
    void preparePlainInputAfterLink();
    bool tryAutoLinkBeforeCursor();
    bool tryInlineMarkdownAfterTyping(const QString &marker, const std::function<void()> &apply);
    bool shouldInsertCjkLatinSpace(char32_t next) const;
    void insertPastedLink(const QString &label, const QString &href);
    void insertTextWithLinks(QTextCursor &cursor, const QString &text,
                             const QTextCharFormat &base);
    bool insertMarkdownTable(const QStringList &lines, int &index, QTextCursor &cursor);
    void insertMarkdownInline(QTextCursor &cursor, const QString &text,
                              const QTextCharFormat &base);
    QString markdownInline(const QTextBlock &block, int skipChars = 0,
                           bool suppressBold = false) const;
    QString markdownTable(const QTextTable *table) const;
    void applyParagraphFont(int level, const QTextBlock &block);
    void runCleanDocumentTransaction(const std::function<void()> &edit);
    void sanitizeDocumentAnchors();
    void notifyCursorChanged(int oldPosition, int oldAnchor, bool oldHasSelection);
    void markEdited(bool formatChanged);
    void applyDefaultKey(QKeyEvent *event);
    void moveCursorForReadOnlyKey(QKeyEvent *event);
    void moveVisualLine(int delta, bool keepAnchor);

    struct AnchorEditSnapshot
    {
        int start = 0;
        int end = 0;
        QString href;
        bool autoUrl = false;
    };
    QList<AnchorEditSnapshot> collectAnchorEditSnapshots(int editStart, int editEnd,
                                                         bool collapsedInsertion,
                                                         int insertPosition) const;
    void synchronizeAnchorsAfterEdit(const QList<AnchorEditSnapshot> &snapshots,
                                     int editStart, int editEnd, int oldCharCount);
    void synchronizeAutoUrlAnchor(int mappedStart, int mappedEnd,
                                  const QList<QPair<int, int>> &protectedRanges);

    QTextDocument *m_document = nullptr;
    QTextCursor m_cursor;
    Theme::NotePalette m_palette;
    NoteColor m_color = NoteColor::Yellow;
    QString m_customColor;
    QString m_fontFamily;
    QString m_defaultFontFamily;
    QString m_appliedFontFamily;
    QString m_placeholder = QStringLiteral("写下就好...");
    bool m_codeBlockMode = false;
    bool m_legacyLayout = false;
    bool m_normalizingLayout = false;
    bool m_applyingTodoVisibility = false;
    bool m_readOnly = false;
    bool m_inCleanTransaction = false;
    int m_baseFontPointSize = 11;
    qreal m_pageWidth = 520.0;
    qreal m_viewportHeight = 400.0;
    QList<QTextTable *> m_pendingTables;
    enum class TodoPresence { Unknown, None, Present };
    TodoPresence m_todoPresence = TodoPresence::Unknown;
    QString m_anchorEditHref;
    bool m_anchorEditAutoUrl = false;
    bool m_syncingAnchors = false;
    QString m_findQuery;
    QList<QPair<int, int>> m_findMatches;
    int m_findCurrent = -1;
};
