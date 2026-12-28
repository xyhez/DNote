#pragma once

#include "NoteDocumentCore.h"
#include "theme/Theme.h"
#include "model/Note.h"

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QQuickItem>
#include <QStringList>
#include <QTextCursor>
#include <QTextFormat>

class QKeyEvent;
class QInputMethodEvent;
class QMouseEvent;
class QWheelEvent;
class QFocusEvent;
class QDragEnterEvent;
class QDropEvent;
class QSGNode;
class QSGTexture;
class UpdatePaintNodeData;

/**
 * @brief Native Qt Quick rich-text editor item for DNote.
 *
 * The item owns a NoteDocumentCore (QTextDocument based) and paints it with
 * QAbstractTextDocumentLayout into an off-screen QImage which updatePaintNode
 * uploads as a QSGSimpleTextureNode texture. Rendering happens on the GUI
 * thread so QTextDocument is never touched from the render thread.
 *
 * It intentionally does not depend on QtWidgets/QTextEdit and exposes the
 * NoteEditor public methods as Q_INVOKABLE/Q_PROPERTY for QML bindings and
 * direct tests.
 */
class NoteEditorItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(bool readOnly READ isReadOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(bool editing READ isEditing WRITE setEditing NOTIFY readOnlyChanged)
    Q_PROPERTY(bool dirty READ isDirty NOTIFY dirtyChanged)
    Q_PROPERTY(qreal contentY READ contentY WRITE setContentY NOTIFY contentYChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentHeightChanged)
    Q_PROPERTY(bool chromeVisible READ chromeVisible WRITE setChromeVisible NOTIFY chromeVisibleChanged)
    Q_PROPERTY(int noteColorIndex READ noteColorIndex WRITE setNoteColorIndex NOTIFY noteColorChanged)
    Q_PROPERTY(QString customColor READ customColor WRITE setCustomColor NOTIFY noteColorChanged)
    Q_PROPERTY(QColor paperColor READ paperColor NOTIFY noteColorChanged)
    Q_PROPERTY(QColor inkColor READ inkColor NOTIFY noteColorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor NOTIFY noteColorChanged)
    Q_PROPERTY(bool paintBackground READ paintBackground WRITE setPaintBackground NOTIFY paintBackgroundChanged)
    Q_PROPERTY(QString placeholderText READ placeholderText WRITE setPlaceholderText NOTIFY placeholderTextChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectionChanged)
    Q_PROPERTY(QRectF selectionRect READ selectionRect NOTIFY selectionChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(QString findQuery READ findQuery NOTIFY findStateChanged)
    Q_PROPERTY(QString findCountText READ findCountText NOTIFY findStateChanged)
    Q_PROPERTY(int findMatchCount READ findMatchCount NOTIFY findStateChanged)
    Q_PROPERTY(int findCurrentIndex READ findCurrentIndex NOTIFY findStateChanged)
    Q_PROPERTY(bool preeditActive READ isPreeditActive NOTIFY preeditChanged)
    Q_PROPERTY(QString preeditString READ preeditString NOTIFY preeditChanged)
    Q_PROPERTY(bool slashMenuVisible READ isSlashMenuVisible NOTIFY slashMenuChanged)
    Q_PROPERTY(QString slashMenuFilter READ slashMenuFilter NOTIFY slashMenuChanged)
    Q_PROPERTY(QStringList slashMenuTitles READ slashMenuTitles NOTIFY slashMenuChanged)
    Q_PROPERTY(QStringList slashMenuHints READ slashMenuHints NOTIFY slashMenuChanged)
    Q_PROPERTY(int slashMenuCurrentRow READ slashMenuCurrentRow NOTIFY slashMenuChanged)
    Q_PROPERTY(QPointF slashMenuAnchor READ slashMenuAnchor NOTIFY slashMenuChanged)
    Q_PROPERTY(bool bold READ bold NOTIFY formatStateChanged)
    Q_PROPERTY(bool italic READ italic NOTIFY formatStateChanged)
    Q_PROPERTY(bool underline READ underline NOTIFY formatStateChanged)
    Q_PROPERTY(bool strike READ strike NOTIFY formatStateChanged)
    Q_PROPERTY(bool inList READ inList NOTIFY formatStateChanged)
    Q_PROPERTY(bool inTodo READ inTodo NOTIFY formatStateChanged)
    Q_PROPERTY(bool inCodeBlock READ inCodeBlock NOTIFY formatStateChanged)
    Q_PROPERTY(bool inQuote READ inQuote NOTIFY formatStateChanged)
    Q_PROPERTY(int headingLevel READ headingLevel NOTIFY formatStateChanged)
    Q_PROPERTY(int listStyle READ listStyle NOTIFY formatStateChanged)
    Q_PROPERTY(bool hasSelectedImage READ hasSelectedImage NOTIFY imageSelectionChanged)

public:
    explicit NoteEditorItem(QQuickItem *parent = nullptr);
    ~NoteEditorItem() override;

    QTextDocument *document() const;

    // Palette, typography and document setup.
    void setNoteColor(NoteColor color, const QString &customColor = QString());
    NoteColor noteColor() const;
    Q_INVOKABLE void setNoteColorIndex(int colorIndex);
    Q_INVOKABLE void setNoteColorAndCustom(int colorIndex, const QString &customColor);
    int noteColorIndex() const;
    QString customColor() const;
    Q_INVOKABLE void setCustomColor(const QString &customColor);
    QColor paperColor() const;
    QColor inkColor() const;
    QColor selectionColor() const;
    Q_INVOKABLE void setNoteFontFamily(const QString &family);
    Q_INVOKABLE void setDefaultFontFamily(const QString &family);
    Q_INVOKABLE void setBaseFontPointSize(int pointSize);
    int baseFontPointSize() const;
    Q_INVOKABLE void setLegacyLayout(bool legacy);
    Q_INVOKABLE void setPaintBackground(bool enabled);
    bool paintBackground() const;
    Q_INVOKABLE void setPlaceholderText(const QString &text);
    QString placeholderText() const;

    // Document content and serialization.
    Q_INVOKABLE void loadHtml(const QString &html);
    Q_INVOKABLE void setPlainText(const QString &text);
    Q_INVOKABLE QString noteHtml() const;
    Q_INVOKABLE QString toPlainText() const;
    Q_INVOKABLE QString noteMarkdown() const;
    Q_INVOKABLE void loadMarkdown(const QString &markdown);
    Q_INVOKABLE void replaceSelectionWithMarkdown(const QString &markdown);
    Q_INVOKABLE void insertPlainText(const QString &text);
    Q_INVOKABLE void clear();

    // Cursor, selection and scrolling.
    QTextCursor textCursor() const;
    void setTextCursor(const QTextCursor &cursor);
    Q_INVOKABLE void setCursorPosition(int position);
    int cursorPosition() const;
    QTextCursor cursorForPosition(const QPointF &position) const;
    QRectF cursorRect(const QTextCursor &cursor = QTextCursor()) const;
    QRectF selectionRect() const;
    QRectF selectionBoundingRect() const;
    Q_INVOKABLE bool ensureCursorVisible();
    bool hasSelection() const;
    Q_INVOKABLE QString selectedText() const;
    int selectionStart() const;
    int selectionEnd() const;
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void replaceSelection(const QString &text);
    QTextCharFormat currentCharFormat() const;
    void mergeCurrentCharFormat(const QTextCharFormat &format);

    qreal contentY() const;
    Q_INVOKABLE void setContentY(qreal contentY);
    qreal contentHeight() const;
    qreal maxContentY() const;
    void setChromeVisible(bool visible);
    bool chromeVisible() const;
    void setEditing(bool editing);
    bool isEditing() const;
    Q_INVOKABLE void setReadOnly(bool readOnly);
    bool isReadOnly() const;

    // Clipboard, find, dirty/save.
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void copyMarkdown() const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void markClean();
    bool isDirty() const;
    Q_INVOKABLE void showFindBar();
    Q_INVOKABLE bool findText(const QString &query);
    Q_INVOKABLE bool findNext();
    Q_INVOKABLE bool findPrev();
    Q_INVOKABLE void clearFind();
    QString findQuery() const;
    QString findCountText() const;
    int findMatchCount() const;
    int findCurrentIndex() const;

    // Formatting commands mirroring the Widgets NoteEditor.
    Q_INVOKABLE void setTextAlignment(Qt::Alignment alignment);
    Qt::Alignment textAlignment() const;
    Q_INVOKABLE void insertTable(int rows, int columns);
    Q_INVOKABLE void addTableRowAfter();
    Q_INVOKABLE void addTableColumnAfter();
    Q_INVOKABLE void toggleTableHeaderRow();
    Q_INVOKABLE void deleteTableRow();
    Q_INVOKABLE void deleteTableColumn();
    Q_INVOKABLE void deleteTable();
    Q_INVOKABLE bool inTable() const;

    Q_INVOKABLE void setHeadingLevel(int level);
    int headingLevel() const;
    Q_INVOKABLE void toggleBold();
    Q_INVOKABLE void toggleItalic();
    Q_INVOKABLE void toggleUnderline();
    Q_INVOKABLE void toggleStrike();
    Q_INVOKABLE void toggleBulletList();
    Q_INVOKABLE void toggleNumberList();
    Q_INVOKABLE void toggleTodo();
    Q_INVOKABLE void toggleInlineCode();
    Q_INVOKABLE void toggleCodeBlock();
    Q_INVOKABLE void toggleQuote();
    Q_INVOKABLE void insertLink();
    Q_INVOKABLE void insertLinkWithUrl(const QString &url, const QString &label = QString());
    Q_INVOKABLE void applyLink(const QString &href, const QString &label = QString());
    Q_INVOKABLE void insertHorizontalRule();
    Q_INVOKABLE void clearFormatting();
    Q_INVOKABLE void setHighlight(const QColor &color);
    Q_INVOKABLE void setTextColor(const QColor &color);
    Q_INVOKABLE void setSelectionFontPointSize(int pointSize);
    qreal currentTextPointSize() const;
    bool bold() const;
    bool italic() const;
    bool underline() const;
    bool strike() const;
    bool inList() const;
    bool inTodo() const;
    bool inCodeBlock() const;
    bool inQuote() const;
    int listStyle() const;
    bool isSlashMenuVisible() const;
    Q_INVOKABLE void openInsertMenu();
    Q_INVOKABLE void closeSlashMenu();
    bool showsPlaceholder() const;
    int slashMenuRowCount() const;
    QString slashMenuFilter() const;
    QStringList slashMenuTitles() const;
    QStringList slashMenuHints() const;
    int slashMenuCurrentRow() const;
    QPointF slashMenuAnchor() const;
    Q_INVOKABLE void moveSlashSelection(int delta);
    Q_INVOKABLE void activateSlashRow(int row);
    Q_INVOKABLE void setSlashSearchFilter(const QString &filter);

    // Todo folding.
    int todoLevel(const QTextBlock &block) const;
    bool hasTodoChildren(const QTextBlock &block) const;
    bool isTodoCollapsed(const QTextBlock &block) const;
    QStringList collapsedTodoIndexes() const;
    void applyCollapsedTodos(const QStringList &indexes);

    // Images.
    Q_INVOKABLE bool insertImagePath(const QString &path);
    Q_INVOKABLE bool replaceImagePath(const QString &path);
    Q_INVOKABLE void setSelectedImageWidth(int percent);
    Q_INVOKABLE void removeSelectedImage();
    Q_INVOKABLE void requestImageReplace();
    Q_INVOKABLE bool selectImageAt(const QPointF &position);
    bool hasSelectedImage() const;
    QRectF selectedImageRect() const;
    QRectF imageRectAt(const QTextCursor &imageCursor) const;
    QTextCursor imageCursorAt(const QPointF &position) const;

    /**
     * @brief Returns the valid image cursor currently targeted for replacement.
     *
     * Used by the window shell to preserve the target across native modal
     * file dialogs, whose focus loss clears the transient image selection.
     */
    QTextCursor imageSelectionTarget() const;

    /**
     * @brief Restores a previously saved image selection target after focus loss.
     *
     * The cursor must belong to this editor's document and still point at an
     * image. Returns false when the target is no longer valid.
     */
    bool restoreImageSelection(const QTextCursor &imageCursor);

    // Code block layout helpers (also used by geometry regression tests).
    int codeBlockLineNumber(const QTextBlock &block) const;
    QRectF codeBlockCardRect(const QTextBlock &block) const;

    // Links.
    Q_INVOKABLE QString anchorAt(const QPointF &position) const;

    // Input method state for QML tests and hosts.
    bool isPreeditActive() const;
    QString preeditString() const;

    // Offscreen rendering helper (used by tests and grab previews).
    QImage renderToImage(const QSize &pixelSize, qreal dpr = 1.0, bool drawCursor = false) const;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

    // Render/texture cache counters exposed for performance regression tests.
    quint64 basePaintCount() const { return m_basePaintCount; }
    quint64 overlayPaintCount() const { return m_overlayPaintCount; }
    quint64 baseTextureUploadCount() const { return m_baseTextureUploadCount; }
    quint64 overlayTextureUploadCount() const { return m_overlayTextureUploadCount; }
    quint64 baseImageVersion() const { return m_baseImageVersion; }
    quint64 overlayImageVersion() const { return m_overlayImageVersion; }

signals:
    void contentChanged();
    void formatStateChanged();
    void selectionChanged();
    void cursorPositionChanged();
    void dirtyChanged(bool dirty);
    void saveRequested();
    void readOnlyChanged();
    void chromeVisibleChanged();
    void noteColorChanged();
    void paintBackgroundChanged();
    void placeholderTextChanged();
    void contentYChanged();
    void contentHeightChanged();
    void imageFileRequested(const QString &path);
    void imagePasted(const QImage &image);
    void imageReplaceRequested();
    void imageInsertRequested();
    void imageInserted(const QString &path);
    void imageReplaced(const QString &path);
    void imageSelectionChanged();
    void editRequested();
    void editFinished();
    void linkActivated(const QString &href);
    void linkInsertRequested();
    void insertMenuRequested();
    void highlightMenuRequested();
    void findRequested();
    void findStateChanged();
    void slashMenuChanged();
    void slashMenuRequested();
    void slashMenuDismissed();
    void preeditChanged();
    void contextMenuRequested(const QPointF &position);

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void updatePolish() override;

    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    virtual QSGTexture *createTextureForImage(const QImage &image);
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void connectCore();
    void updateContentMetrics();
    void updateContentYBounds();
    void markDirty();
    void markOverlayDirty();
    QPointF documentPoint(const QPointF &viewPoint) const;
    QPointF viewPoint(const QPointF &documentPoint) const;
    QRectF viewRect(const QRectF &documentRect) const;

    void paintDocument(QPainter *painter, const QSizeF &logicalSize, bool drawCursor) const;
    void paintBase(QPainter *painter, const QSizeF &logicalSize) const;
    void paintOverlay(QPainter *painter, const QSizeF &logicalSize, bool drawCursor) const;
    QList<QTextBlock> visibleBlocks(const QSizeF &logicalSize) const;
    QRectF overlayViewRect(const QSizeF &logicalSize) const;
    bool shouldDrawCursor() const;
    QFont preeditFont() const;
    void scheduleTextureUploadRetry();
    QTextBlock codeBlockRunStart(const QTextBlock &block) const;
    QTextBlock codeBlockRunEnd(const QTextBlock &block) const;
    QRectF codeBlockCardDocumentRect(const QTextBlock &block) const;
    void paintInlineCodePills(QPainter &painter, const QSizeF &logicalSize,
                              const QList<QTextBlock> &blocks) const;
    void paintCodeBlockCards(QPainter &painter, const QSizeF &logicalSize,
                             const QList<QTextBlock> &blocks) const;
    void paintQuoteBarsAndRules(QPainter &painter, const QSizeF &logicalSize,
                                const QList<QTextBlock> &blocks) const;
    void paintTodoCheckboxes(QPainter &painter, const QSizeF &logicalSize,
                             const QList<QTextBlock> &blocks) const;
    void paintMissingImages(QPainter &painter, const QSizeF &logicalSize,
                            const QList<QTextBlock> &blocks) const;
    void paintPreedit(QPainter &painter) const;
    void paintImageSelection(QPainter &painter) const;

    void rebuildSlashMatches(const QString &filter);
    void openSlashMenu(bool manual);
    void updateSlashFilter();
    void applySlashCommand(int row);
    bool handleSlashKey(QKeyEvent *event);
    void clearSlashState();

    QTextCursor hitCursor(const QPointF &viewPoint) const;
    void selectWordAt(const QPointF &viewPoint);
    void beginTextSelection(const QPointF &viewPoint, bool extend);
    void updateTextSelection(const QPointF &viewPoint);
    bool beginImageResize(const QPointF &viewPoint);
    void updateImageResize(const QPointF &viewPoint);
    void applyImageSize(qreal width, qreal height);
    QRectF bottomRightHandleRect(const QRectF &frameViewRect) const;
    bool imageResizeHandleAt(const QPointF &viewPoint) const;
    void clearImageSelection();
    void clearPreeditState();
    void updateIMEQueries();

    NoteDocumentCore *m_core = nullptr;
    QImage m_baseImage;
    QImage m_overlayImage;
    QRectF m_overlayViewRect;
    bool m_baseDirty = true;
    bool m_overlayDirty = true;
    quint64 m_baseImageVersion = 0;
    quint64 m_overlayImageVersion = 0;
    quint64 m_baseUploadedVersion = 0;
    quint64 m_overlayUploadedVersion = 0;
    quint64 m_basePaintCount = 0;
    quint64 m_overlayPaintCount = 0;
    quint64 m_baseTextureUploadCount = 0;
    quint64 m_overlayTextureUploadCount = 0;
    bool m_textureRetryPending = false;
    int m_textureRetryCount = 0;
    bool m_chromeVisible = true;
    bool m_paintBackground = false;
    qreal m_contentY = 0.0;
    qreal m_contentHeight = 0.0;

    // Pending content format on the fallback item when no QQuickWindow exists.
    bool m_mouseSelecting = false;
    int m_mouseAnchor = 0;
    bool m_mouseMoved = false;

    // Image selection and resize state.
    QTextCursor m_imageCursor;
    QTextCursor m_selectedImage;
    bool m_imageResizing = false;
    bool m_resizeEditStarted = false;
    QPointF m_resizeOrigin;
    qreal m_resizeStartWidth = 0.0;
    qreal m_resizeStartLeft = 0.0;
    qreal m_resizeStartTop = 0.0;
    qreal m_resizeAspect = 1.0;

    // Input method preedit state (rendered without touching the document).
    QString m_preeditString;
    int m_preeditCursor = 0;
    int m_preeditSelectionStart = 0;
    int m_preeditSelectionLength = 0;

    // Slash command palette state (UI is drawn by QML from properties).
    bool m_slashOpen = false;
    bool m_slashManual = false;
    int m_slashStart = -1;
    QString m_slashFilter;
    QList<int> m_slashMatches;
    int m_slashCurrent = 0;
};
