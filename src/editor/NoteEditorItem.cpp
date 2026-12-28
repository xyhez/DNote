#include "NoteEditorItem.h"

#include "NoteEditorMetrics.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFocusEvent>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <QWheelEvent>

#include <algorithm>

using namespace NoteEditorMetrics;

namespace {

enum class SlashAction {
    Heading1, Heading2, Heading3, Body, BulletList, NumberList, Todo,
    CodeBlock, InlineCode, Quote, HorizontalRule, Link, Image, Highlight, ClearFormat, Table,
};

struct SlashCommand
{
    SlashAction action;
    QString title;
    QString hint;
    QString keywords;
};

const QList<SlashCommand> &slashCommands()
{
    static const QList<SlashCommand> commands = {
        {SlashAction::Heading1, QStringLiteral("标题 1"), QStringLiteral("1"), QStringLiteral("h1 biaoti bt")},
        {SlashAction::Heading2, QStringLiteral("标题 2"), QStringLiteral("2"), QStringLiteral("h2 biaoti bt")},
        {SlashAction::Heading3, QStringLiteral("标题 3"), QStringLiteral("3"), QStringLiteral("h3 biaoti bt")},
        {SlashAction::Body, QStringLiteral("正文"), QStringLiteral("0"), QStringLiteral("zhengwen zw body p")},
        {SlashAction::BulletList, QStringLiteral("无序列表"), QString(), QStringLiteral("wuxu lb ul list")},
        {SlashAction::NumberList, QStringLiteral("有序列表"), QString(), QStringLiteral("youxu lb ol number")},
        {SlashAction::Todo, QStringLiteral("待办"), QString(), QStringLiteral("daiban db todo")},
        {SlashAction::CodeBlock, QStringLiteral("代码块"), QString(), QStringLiteral("daimakuai dmk code")},
        {SlashAction::InlineCode, QStringLiteral("行内代码"), QString(), QStringLiteral("hangneidaima hn code inline")},
        {SlashAction::Quote, QStringLiteral("引用"), QString(), QStringLiteral("yinyong yy quote")},
        {SlashAction::HorizontalRule, QStringLiteral("分割线"), QString(), QStringLiteral("fengexian fgx hr")},
        {SlashAction::Link, QStringLiteral("链接"), QString(), QStringLiteral("lianjie lj link")},
        {SlashAction::Image, QStringLiteral("图片"), QString(), QStringLiteral("tupian tp image")},
        {SlashAction::Table, QStringLiteral("表格"), QString(), QStringLiteral("biaoge bg table")},
        {SlashAction::Highlight, QStringLiteral("高亮"), QString(), QStringLiteral("gaoliang gl highlight")},
        {SlashAction::ClearFormat, QStringLiteral("清除格式"), QString(), QStringLiteral("qingchu qc clear")},
    };
    return commands;
}

bool isWordCharacter(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_') || c.unicode() >= 0x80;
}

struct PreeditLine
{
    QString text;
    int offset = 0;
};

struct PreeditGeometry
{
    QList<PreeditLine> lines;
    QFontMetricsF metrics;
    qreal lineHeight = 0.0;
    qreal width = 0.0;
    qreal height = 0.0;
    int cursorLine = 0;
    qreal cursorX = 0.0;

    explicit PreeditGeometry(const QFont &font)
        : metrics(font)
    {
    }
};

PreeditGeometry measurePreedit(const QString &text, int cursor, const QFont &font)
{
    PreeditGeometry geometry(font);
    geometry.lineHeight = std::max<qreal>(1.0, geometry.metrics.lineSpacing() > 0.0
                                                  ? geometry.metrics.lineSpacing()
                                                  : geometry.metrics.height());
    QString current;
    int lineStart = 0;
    const int length = int(text.size());
    auto appendLine = [&](int offset) {
        geometry.lines.append({current, offset});
        current.clear();
    };
    for (int i = 0; i < length; ++i) {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char('\n') || ch == QChar::LineSeparator) {
            appendLine(lineStart);
            lineStart = i + 1;
        } else {
            current += ch;
        }
    }
    appendLine(lineStart);
    cursor = std::clamp(cursor, 0, length);
    bool cursorFound = false;
    for (int i = 0; i < geometry.lines.size(); ++i) {
        const PreeditLine &line = geometry.lines.at(i);
        geometry.width = std::max(geometry.width, geometry.metrics.horizontalAdvance(line.text));
        const int nextOffset = i + 1 < geometry.lines.size()
            ? geometry.lines.at(i + 1).offset : length + 1;
        if (!cursorFound && cursor >= line.offset && cursor < nextOffset) {
            const int column = std::clamp(cursor - line.offset, 0, int(line.text.size()));
            geometry.cursorLine = i;
            geometry.cursorX = geometry.metrics.horizontalAdvance(line.text.left(column));
            cursorFound = true;
        }
    }
    if (!cursorFound && !geometry.lines.isEmpty()) {
        geometry.cursorLine = geometry.lines.size() - 1;
        const PreeditLine &line = geometry.lines.last();
        const int column = std::clamp(cursor - line.offset, 0, int(line.text.size()));
        geometry.cursorX = geometry.metrics.horizontalAdvance(line.text.left(column));
    }
    geometry.height = geometry.lineHeight * std::max(1, int(geometry.lines.size()));
    return geometry;
}

} // namespace

NoteEditorItem::NoteEditorItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setFlag(ItemAcceptsInputMethod, true);
    setFlag(ItemAcceptsDrops, true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setCursor(Qt::IBeamCursor);
    setImplicitWidth(Theme::NoteDefaultWidth);
    setImplicitHeight(Theme::NoteDefaultHeight);

    m_core = new NoteDocumentCore(this);
    connectCore();
    m_core->setPageWidth(width() > 0 ? width() : Theme::NoteDefaultWidth);
    m_core->setViewportHeight(height() > 0 ? height() : Theme::NoteDefaultHeight);
    updateContentMetrics();
}

NoteEditorItem::~NoteEditorItem() = default;

void NoteEditorItem::connectCore()
{
    connect(m_core, &NoteDocumentCore::contentChanged, this, [this] {
        emit contentChanged();
        updateContentMetrics();
        markDirty();
    });
    connect(m_core, &NoteDocumentCore::formatStateChanged, this, [this] {
        emit formatStateChanged();
    });
    connect(m_core, &NoteDocumentCore::cursorPositionChanged, this, [this] {
        emit cursorPositionChanged();
        emit formatStateChanged();
        updateIMEQueries();
        markOverlayDirty();
    });
    connect(m_core, &NoteDocumentCore::selectionChanged, this, [this] {
        emit selectionChanged();
        emit formatStateChanged();
        updateIMEQueries();
        markDirty();
    });
    connect(m_core, &NoteDocumentCore::dirtyChanged, this, &NoteEditorItem::dirtyChanged);
    connect(m_core, &NoteDocumentCore::layoutChanged, this, [this] {
        updateContentMetrics();
        markDirty();
    });
    connect(m_core, &NoteDocumentCore::collapsedTodosChanged, this, [this] { markDirty(); });
    connect(m_core, &NoteDocumentCore::findStateChanged, this, [this] {
        emit findStateChanged();
        markDirty();
    });
    connect(m_core, &NoteDocumentCore::findRequested, this, &NoteEditorItem::findRequested);
    connect(m_core, &NoteDocumentCore::insertMenuRequested, this, &NoteEditorItem::openInsertMenu);
    connect(m_core, &NoteDocumentCore::linkInsertRequested, this, &NoteEditorItem::linkInsertRequested);
    connect(m_core, &NoteDocumentCore::imageInsertRequested, this, &NoteEditorItem::imageInsertRequested);
    connect(m_core, &NoteDocumentCore::imagePasted, this, &NoteEditorItem::imagePasted);
    connect(m_core, &NoteDocumentCore::imageFileRequested, this, &NoteEditorItem::imageFileRequested);
    connect(m_core, &NoteDocumentCore::imageInserted, this, [this](const QString &path) {
        emit imageInserted(path);
    });
    connect(m_core, &NoteDocumentCore::imageReplaced, this, [this](const QString &path) {
        emit imageReplaced(path);
    });
    connect(m_core, &NoteDocumentCore::editFinished, this, &NoteEditorItem::editFinished);
    connect(m_core, &NoteDocumentCore::saveRequested, this, &NoteEditorItem::saveRequested);
}

QTextDocument *NoteEditorItem::document() const
{
    return m_core ? m_core->document() : nullptr;
}

void NoteEditorItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (!m_core)
        return;
    if (!qFuzzyCompare(newGeometry.width() + 1.0, oldGeometry.width() + 1.0)) {
        const qreal pageWidth = newGeometry.width() > 0 ? newGeometry.width()
                                                        : implicitWidth();
        m_core->setPageWidth(pageWidth > 0 ? pageWidth : Theme::NoteDefaultWidth);
    }
    if (!qFuzzyCompare(newGeometry.height() + 1.0, oldGeometry.height() + 1.0)) {
        m_core->setViewportHeight(newGeometry.height() > 0 ? newGeometry.height()
                                                            : implicitHeight());
    }
    updateContentMetrics();
    updateContentYBounds();
    markDirty();
}

void NoteEditorItem::updateContentMetrics()
{
    if (!m_core)
        return;
    const qreal newHeight = m_core->document()->size().height();
    if (!qFuzzyCompare(newHeight + 1.0, m_contentHeight + 1.0)) {
        m_contentHeight = newHeight;
        emit contentHeightChanged();
    }
    updateContentYBounds();
}

void NoteEditorItem::updateContentYBounds()
{
    const qreal maxY = maxContentY();
    if (m_contentY > maxY) {
        m_contentY = maxY;
        emit contentYChanged();
    } else if (m_contentY < 0.0) {
        m_contentY = 0.0;
        emit contentYChanged();
    }
}

void NoteEditorItem::markDirty()
{
    m_textureRetryCount = 0;
    m_baseDirty = true;
    m_overlayDirty = true;
    if (window())
        polish();
    update();
}

void NoteEditorItem::markOverlayDirty()
{
    m_textureRetryCount = 0;
    m_overlayDirty = true;
    if (window())
        polish();
    update();
}

void NoteEditorItem::updatePolish()
{
    if ((!m_baseDirty && !m_overlayDirty) || !window())
        return;
    const qreal dpr = std::max<qreal>(1.0, window()->effectiveDevicePixelRatio());
    QSizeF logical = size();
    if (logical.width() <= 0)
        logical.setWidth(implicitWidth() > 0 ? implicitWidth() : Theme::NoteDefaultWidth);
    if (logical.height() <= 0)
        logical.setHeight(implicitHeight() > 0 ? implicitHeight() : Theme::NoteDefaultHeight);
    const QSize pixelSize(std::max(1, qRound(logical.width() * dpr)),
                          std::max(1, qRound(logical.height() * dpr)));
    const bool wasBaseDirty = m_baseDirty;
    if (m_baseDirty) {
        QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                                   | QPainter::SmoothPixmapTransform,
                               true);
        if (m_paintBackground)
            painter.fillRect(QRectF(QPointF(0, 0), logical), m_core->palette().paper);
        painter.save();
        painter.translate(0.0, -m_contentY);
        painter.setClipRect(QRectF(0.0, m_contentY, logical.width(), logical.height()));
        paintBase(&painter, logical);
        painter.restore();
        painter.end();
        m_baseImage = image;
        ++m_baseImageVersion;
        ++m_basePaintCount;
        m_baseDirty = false;
    }
    if (wasBaseDirty || m_overlayDirty) {
        const bool drawCursor = shouldDrawCursor();
        const QRectF overlayRect = (drawCursor || !m_preeditString.isEmpty())
            ? overlayViewRect(logical) : QRectF();
        if (!overlayRect.isEmpty()) {
            const QSize overlayPixel(std::max(1, qRound(overlayRect.width() * dpr)),
                                     std::max(1, qRound(overlayRect.height() * dpr)));
            QImage image(overlayPixel, QImage::Format_ARGB32_Premultiplied);
            image.setDevicePixelRatio(dpr);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                                       | QPainter::SmoothPixmapTransform,
                                   true);
            painter.translate(-overlayRect.left(), -overlayRect.top() - m_contentY);
            paintOverlay(&painter, logical, drawCursor);
            painter.end();
            m_overlayImage = image;
            m_overlayViewRect = overlayRect;
            ++m_overlayPaintCount;
        } else {
            m_overlayImage = QImage();
            m_overlayViewRect = QRectF();
        }
        ++m_overlayImageVersion;
        m_overlayDirty = false;
    }
}

QSGNode *NoteEditorItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    if (!window() || m_baseImage.isNull())
        return oldNode;
    QSGNode *root = oldNode;
    if (!root) {
        root = new QSGNode;
        // A new scene-graph root (for example after reparenting to another
        // QQuickWindow) has no textures yet; force the first upload.
        m_baseUploadedVersion = 0;
        m_overlayUploadedVersion = 0;
    }
    auto *baseNode = static_cast<QSGSimpleTextureNode *>(root->firstChild());
    auto *overlayNode = baseNode
        ? static_cast<QSGSimpleTextureNode *>(baseNode->nextSibling()) : nullptr;

    if (!baseNode) {
        QSGTexture *texture = createTextureForImage(m_baseImage);
        if (!texture) {
            scheduleTextureUploadRetry();
            return root;
        }
        baseNode = new QSGSimpleTextureNode;
        baseNode->setTexture(texture);
        baseNode->setOwnsTexture(true);
        baseNode->setFiltering(QSGTexture::Linear);
        baseNode->setRect(QRectF(0.0, 0.0, width(), height()));
        root->appendChildNode(baseNode);
        m_baseUploadedVersion = m_baseImageVersion;
        ++m_baseTextureUploadCount;
        m_textureRetryCount = 0;
    } else if (m_baseUploadedVersion != m_baseImageVersion) {
        QSGTexture *texture = createTextureForImage(m_baseImage);
        if (!texture) {
            scheduleTextureUploadRetry();
            return root;
        }
        baseNode->setTexture(texture);
        baseNode->setOwnsTexture(true);
        baseNode->setFiltering(QSGTexture::Linear);
        baseNode->setRect(QRectF(0.0, 0.0, width(), height()));
        m_baseUploadedVersion = m_baseImageVersion;
        ++m_baseTextureUploadCount;
        m_textureRetryCount = 0;
    }

    const bool hasOverlay = !m_overlayImage.isNull() && !m_overlayViewRect.isEmpty();
    if (!hasOverlay) {
        if (overlayNode) {
            root->removeChildNode(overlayNode);
            delete overlayNode;
            m_overlayUploadedVersion = 0;
        }
    } else if (!overlayNode) {
        QSGTexture *texture = createTextureForImage(m_overlayImage);
        if (!texture) {
            scheduleTextureUploadRetry();
            return root;
        }
        overlayNode = new QSGSimpleTextureNode;
        overlayNode->setTexture(texture);
        overlayNode->setOwnsTexture(true);
        overlayNode->setFiltering(QSGTexture::Linear);
        overlayNode->setRect(m_overlayViewRect);
        root->appendChildNode(overlayNode);
        m_overlayUploadedVersion = m_overlayImageVersion;
        ++m_overlayTextureUploadCount;
        m_textureRetryCount = 0;
    } else if (m_overlayUploadedVersion != m_overlayImageVersion) {
        QSGTexture *texture = createTextureForImage(m_overlayImage);
        if (!texture) {
            scheduleTextureUploadRetry();
            return root;
        }
        overlayNode->setTexture(texture);
        overlayNode->setOwnsTexture(true);
        overlayNode->setFiltering(QSGTexture::Linear);
        overlayNode->setRect(m_overlayViewRect);
        m_overlayUploadedVersion = m_overlayImageVersion;
        ++m_overlayTextureUploadCount;
        m_textureRetryCount = 0;
    }
    return root;
}

QSGTexture *NoteEditorItem::createTextureForImage(const QImage &image)
{
    if (!window() || image.isNull())
        return nullptr;
    return window()->createTextureFromImage(image);
}

void NoteEditorItem::scheduleTextureUploadRetry()
{
    if (m_textureRetryPending)
        return;
    // Avoid an infinite repaint loop when texture creation keeps failing; a
    // later content/overlay invalidation resets the retry budget.
    if (!window() || !window()->isVisible() || m_textureRetryCount >= 5)
        return;
    m_textureRetryPending = true;
    ++m_textureRetryCount;
    QMetaObject::invokeMethod(this, [this] {
        m_textureRetryPending = false;
        if (window() && window()->isVisible())
            update();
    }, Qt::QueuedConnection);
}

QImage NoteEditorItem::renderToImage(const QSize &pixelSize, qreal dpr, bool drawCursor) const
{
    QImage image(pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    if (!m_core || pixelSize.isEmpty())
        return image;
    const QSizeF logical(pixelSize.width() / dpr, pixelSize.height() / dpr);
    QPainter painter(&image);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                               | QPainter::SmoothPixmapTransform,
                           true);
    paintDocument(&painter, logical, drawCursor);
    painter.end();
    return image;
}

QPointF NoteEditorItem::documentPoint(const QPointF &viewPoint) const
{
    return QPointF(viewPoint.x(), viewPoint.y() + m_contentY);
}

QPointF NoteEditorItem::viewPoint(const QPointF &documentPoint) const
{
    return QPointF(documentPoint.x(), documentPoint.y() - m_contentY);
}

QRectF NoteEditorItem::viewRect(const QRectF &documentRect) const
{
    return documentRect.translated(0.0, -m_contentY);
}

// Painting ----------------------------------------------------------------

void NoteEditorItem::paintDocument(QPainter *painter, const QSizeF &logicalSize, bool drawCursor) const
{
    const Theme::NotePalette palette = m_core->palette();
    if (m_paintBackground) {
        painter->fillRect(QRectF(QPointF(0, 0), logicalSize), palette.paper);
    }

    painter->save();
    painter->translate(0.0, -m_contentY);
    painter->setClipRect(QRectF(0.0, m_contentY, logicalSize.width(), logicalSize.height()));
    paintBase(painter, logicalSize);
    paintOverlay(painter, logicalSize, drawCursor && !m_core->isReadOnly());
    painter->restore();
}

void NoteEditorItem::paintBase(QPainter *painter, const QSizeF &logicalSize) const
{
    const Theme::NotePalette palette = m_core->palette();
    const QList<QTextBlock> blocks = visibleBlocks(logicalSize);
    paintCodeBlockCards(*painter, logicalSize, blocks);
    paintInlineCodePills(*painter, logicalSize, blocks);

    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(QPalette::Text, palette.ink);
    context.palette.setColor(QPalette::Highlight, palette.selection);
    context.palette.setColor(QPalette::HighlightedText, palette.selectionText);
    context.clip = QRectF(0.0, m_contentY, logicalSize.width(), logicalSize.height());
    context.cursorPosition = -1;

    const QList<QPair<int, int>> findMatches = m_core->findMatches();
    for (int i = 0; i < findMatches.size(); ++i) {
        QAbstractTextDocumentLayout::Selection selection;
        QTextCursor cursor(m_core->document());
        cursor.setPosition(findMatches.at(i).first);
        cursor.setPosition(findMatches.at(i).second, QTextCursor::KeepAnchor);
        selection.cursor = cursor;
        selection.format.setBackground(i == m_core->findCurrentIndex()
                                           ? QColor(QStringLiteral("#FFD43B"))
                                           : QColor(QStringLiteral("#FFE58A")));
        selection.format.setForeground(QColor(QStringLiteral("#2B2B2B")));
        context.selections.append(selection);
    }
    if (m_core->hasSelection()) {
        QAbstractTextDocumentLayout::Selection selection;
        selection.cursor = m_core->cursor();
        selection.format.setBackground(palette.selection);
        selection.format.setForeground(palette.selectionText);
        context.selections.append(selection);
    }
    m_core->document()->documentLayout()->draw(painter, context);

    paintMissingImages(*painter, logicalSize, blocks);

    if (m_core->showsPlaceholder()) {
        painter->save();
        painter->setPen(palette.muted);
        QFont font = Theme::editorFont(m_core->baseFontPointSize());
        painter->setFont(font);
        const QTextBlock first = m_core->document()->firstBlock();
        if (first.isValid()) {
            const QRectF rect = m_core->documentCursorRect(QTextCursor(first));
            painter->drawText(QRectF(rect.left(), rect.top(),
                                     std::max<qreal>(10.0, logicalSize.width() - rect.left()),
                                     std::max<qreal>(rect.height(), 24.0)),
                              Qt::AlignLeft | Qt::AlignTop, m_core->placeholder());
        }
        painter->restore();
    }

    paintQuoteBarsAndRules(*painter, logicalSize, blocks);
    paintTodoCheckboxes(*painter, logicalSize, blocks);
    paintImageSelection(*painter);
}

void NoteEditorItem::paintOverlay(QPainter *painter, const QSizeF &logicalSize, bool drawCursor) const
{
    Q_UNUSED(logicalSize);
    if (!m_preeditString.isEmpty()) {
        paintPreedit(*painter);
        return;
    }
    if (drawCursor && !m_core->isReadOnly()) {
        const QRectF cursor = m_core->documentCursorRect();
        const QColor caret = m_core->palette().ink;
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setBrush(caret);
        painter->drawRect(QRectF(cursor.left() - 0.5, cursor.top(), 1.5, cursor.height()));
        painter->restore();
    }
}

QList<QTextBlock> NoteEditorItem::visibleBlocks(const QSizeF &logicalSize) const
{
    QList<QTextBlock> blocks;
    if (!m_core || logicalSize.height() <= 0)
        return blocks;
    QTextDocument *doc = m_core->document();
    const qreal top = m_contentY;
    const qreal bottom = m_contentY + logicalSize.height();
    QTextBlock start = doc->firstBlock();
    const int maxPosition = std::max(0, doc->characterCount() - 1);
    const int hit = doc->documentLayout()->hitTest(QPointF(1.0, top), Qt::FuzzyHit);
    if (hit >= 0) {
        const QTextBlock found = doc->findBlock(std::clamp(hit, 0, maxPosition));
        if (found.isValid())
            start = found;
    }
    if (start.isValid()) {
        const QTextBlock previous = start.previous();
        if (previous.isValid())
            start = previous;
    }
    for (QTextBlock block = start; block.isValid(); block = block.next()) {
        if (!block.isVisible())
            continue;
        const QRectF rect = doc->documentLayout()->blockBoundingRect(block);
        if (rect.top() > bottom && !blocks.isEmpty())
            break;
        if (rect.bottom() >= top && rect.top() <= bottom)
            blocks.append(block);
    }
    return blocks;
}

QRectF NoteEditorItem::overlayViewRect(const QSizeF &logicalSize) const
{
    if (!m_core)
        return QRectF();
    const QRectF cursor = cursorRect();
    QRectF result;
    if (!m_preeditString.isEmpty()) {
        const QFont font = preeditFont();
        const PreeditGeometry geometry = measurePreedit(m_preeditString, m_preeditCursor, font);
        const QRectF preeditRect(cursor.left(), cursor.top(),
                                 std::max<qreal>(1.0, geometry.width),
                                 std::max<qreal>(cursor.height(), geometry.height));
        result = cursor.united(preeditRect);
    } else if (shouldDrawCursor()) {
        result = cursor;
    }
    if (result.isNull() || result.width() <= 0.0 || result.height() <= 0.0)
        return QRectF();
    result = result.adjusted(-3.0, -2.0, 3.0, 2.0);
    return result.intersected(QRectF(0.0, 0.0, logicalSize.width(), logicalSize.height()));
}

bool NoteEditorItem::shouldDrawCursor() const
{
    return m_core && !m_core->isReadOnly() && hasActiveFocus();
}

QFont NoteEditorItem::preeditFont() const
{
    QFont font = m_core->document()->defaultFont();
    const QTextCharFormat format = m_core->currentCharFormat();
    if (!format.fontFamilies().toStringList().isEmpty())
        font.setFamilies(format.fontFamilies().toStringList());
    if (format.fontPointSize() > 0)
        font.setPointSizeF(format.fontPointSize());
    if (format.fontWeight() > 0)
        font.setWeight(static_cast<QFont::Weight>(format.fontWeight()));
    font.setItalic(format.fontItalic());
    return font;
}

void NoteEditorItem::paintInlineCodePills(QPainter &painter, const QSizeF &logicalSize,
                                           const QList<QTextBlock> &blocks) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const Theme::NotePalette palette = m_core->palette();
    const qreal pillHeight = fontPixelSizeFor(m_core->baseFontPointSize()) + 4.0;
    QColor fill = palette.ink;
    fill.setAlpha(18);
    const QColor border = palette.separator;
    const qreal top = m_contentY;
    const qreal bottom = m_contentY + logicalSize.height();
    for (const QTextBlock &block : blocks) {
        if (m_core->isCodeBlock(block) || !block.layout())
            continue;
        QTextLayout *layout = block.layout();
        if (layout->lineCount() == 0)
            continue;
        const QRectF firstLine = m_core->documentCursorRect(QTextCursor(block));
        const qreal lineHeight = targetLineHeightPixels(block.blockFormat(), m_core->baseFontPointSize());
        if (firstLine.bottom() + lineHeight < top || firstLine.top() > bottom)
            continue;
        const QString blockText = block.text();
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !isCodeCharFormat(fragment.charFormat()))
                continue;
            QFont codeFont = fragment.charFormat().font();
            if (codeFont.families().isEmpty())
                codeFont.setFamilies(Theme::codeFontFamilies());
            if (codeFont.pointSizeF() <= 0.0)
                codeFont.setPointSizeF(m_core->baseFontPointSize());
            const QFontMetricsF codeMetrics(codeFont);
            const int start = fragment.position() - block.position();
            const int end = start + fragment.length();
            for (int lineIndex = 0; lineIndex < layout->lineCount(); ++lineIndex) {
                const QTextLine line = layout->lineAt(lineIndex);
                const int lineStart = line.textStart();
                const int lineEnd = lineStart + line.textLength();
                const int segStart = std::max(start, lineStart);
                const int segEnd = std::min(end, lineEnd);
                if (segStart >= segEnd)
                    continue;
                QTextCursor lineCursor(block);
                lineCursor.setPosition(block.position() + lineStart);
                const QRectF lineRect = m_core->documentCursorRect(lineCursor);
                const qreal baseX = lineRect.x() - line.cursorToX(lineStart);
                const qreal x1 = baseX + line.cursorToX(segStart);
                const qreal x2 = baseX + line.cursorToX(segEnd);
                const qreal baseline = lineRect.top() + line.ascent();
                const qreal codeCenter = baseline
                    + (codeMetrics.descent() - codeMetrics.ascent()) / 2.0;
                const qreal pillTop = codeCenter - pillHeight / 2.0;
                const bool padLeft = segStart == lineStart
                    || (segStart > 0 && segStart <= blockText.size()
                        && blockText.at(segStart - 1).isSpace());
                const bool padRight = segEnd == lineEnd
                    || (segEnd >= 0 && segEnd < blockText.size()
                        && blockText.at(segEnd).isSpace());
                const qreal left = x1 - (padLeft ? InlineCodePillOverhang : 0.0);
                const qreal right = x2 + (padRight ? InlineCodePillOverhang : 0.0);
                const QRectF pill(left, pillTop, right - left, pillHeight);
                painter.setPen(QPen(border, 1));
                painter.setBrush(fill);
                painter.drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
            }
        }
    }
    painter.restore();
}

QTextBlock NoteEditorItem::codeBlockRunStart(const QTextBlock &block) const
{
    if (!block.isValid() || !m_core->isCodeBlock(block))
        return QTextBlock();
    QTextBlock first = block;
    while (true) {
        const QTextBlock previous = first.previous();
        if (!previous.isValid() || !previous.isVisible() || !m_core->isCodeBlock(previous))
            break;
        first = previous;
    }
    return first;
}

QTextBlock NoteEditorItem::codeBlockRunEnd(const QTextBlock &block) const
{
    if (!block.isValid() || !m_core->isCodeBlock(block))
        return QTextBlock();
    QTextBlock last = block;
    while (true) {
        const QTextBlock next = last.next();
        if (!next.isValid() || !next.isVisible() || !m_core->isCodeBlock(next))
            break;
        last = next;
    }
    return last;
}

int NoteEditorItem::codeBlockLineNumber(const QTextBlock &block) const
{
    if (!block.isValid() || !m_core->isCodeBlock(block))
        return 0;
    const QTextBlock first = codeBlockRunStart(block);
    int number = 1;
    for (QTextBlock current = first; current.isValid(); current = current.next()) {
        if (current == block)
            return number;
        if (!current.isVisible() || !m_core->isCodeBlock(current))
            break;
        ++number;
    }
    return 0;
}

QRectF NoteEditorItem::codeBlockCardDocumentRect(const QTextBlock &block) const
{
    if (!block.isValid() || !m_core->isCodeBlock(block))
        return QRectF();
    const QTextBlock first = codeBlockRunStart(block);
    const QTextBlock last = codeBlockRunEnd(block);
    if (!first.isValid() || !last.isValid())
        return QRectF();
    const qreal lineHeight = fontPixelSizeFor(CodeBlockPointSize) * CodeBlockLineHeightRatio;
    const QRectF firstRect = m_core->documentCursorRect(QTextCursor(first));
    const QRectF lastRect = m_core->documentCursorRect(QTextCursor(last));
    const qreal topLine = firstRect.top();
    const int lastLineCount = last.layout() ? std::max(1, last.layout()->lineCount()) : 1;
    const qreal bottomLine = lastRect.top() + lastLineCount * lineHeight;
    const qreal width = m_core->pageWidth() > 0 ? m_core->pageWidth() : Theme::NoteDefaultWidth;
    return QRectF(0.0, topLine - CodeBlockPadding, width,
                  (bottomLine - topLine) + 2.0 * CodeBlockPadding);
}

QRectF NoteEditorItem::codeBlockCardRect(const QTextBlock &block) const
{
    return viewRect(codeBlockCardDocumentRect(block));
}

void NoteEditorItem::paintCodeBlockCards(QPainter &painter, const QSizeF &logicalSize,
                                          const QList<QTextBlock> &blocks) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const Theme::NotePalette palette = m_core->palette();
    const qreal lineHeight = fontPixelSizeFor(CodeBlockPointSize) * CodeBlockLineHeightRatio;
    QColor fill = palette.ink;
    fill.setAlpha(16);
    const QColor border = palette.separator;
    const QColor numberColor = palette.secondary;
    QFont numberFont = Theme::editorFont(CodeBlockPointSize);
    numberFont.setFamilies(Theme::codeFontFamilies());
    const qreal top = m_contentY;
    const qreal bottom = m_contentY + logicalSize.height();
    int handledUntilPosition = -1;

    for (const QTextBlock &block : blocks) {
        if (!m_core->isCodeBlock(block))
            continue;
        if (block.position() <= handledUntilPosition)
            continue;
        const QTextBlock runStart = codeBlockRunStart(block);
        const QTextBlock runEnd = codeBlockRunEnd(block);
        if (!runStart.isValid() || !runEnd.isValid())
            continue;
        QRectF card = codeBlockCardDocumentRect(block);
        card.setWidth(logicalSize.width());
        if (card.bottom() >= top && card.top() <= bottom) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(card, CodeBlockRadius, CodeBlockRadius);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(border, 1));
            painter.drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5),
                                    CodeBlockRadius, CodeBlockRadius);

            painter.setFont(numberFont);
            painter.setPen(numberColor);
            int lineNumber = 0;
            for (const QTextBlock &visible : blocks) {
                if (!m_core->isCodeBlock(visible))
                    continue;
                if (visible.position() < runStart.position())
                    continue;
                if (visible.position() > runEnd.position())
                    break;
                if (lineNumber == 0)
                    lineNumber = codeBlockLineNumber(visible);
                if (lineNumber <= 0)
                    continue;
                const QRectF lineRect = m_core->documentCursorRect(QTextCursor(visible));
                const QRectF numberRect(0.0, lineRect.top(), 39.0, lineHeight);
                painter.drawText(numberRect, Qt::AlignRight | Qt::AlignVCenter,
                                 QString::number(lineNumber));
                ++lineNumber;
            }
        }
        handledUntilPosition = runEnd.position();
    }
    painter.restore();
}

void NoteEditorItem::paintQuoteBarsAndRules(QPainter &painter, const QSizeF &logicalSize,
                                             const QList<QTextBlock> &blocks) const
{
    const Theme::NotePalette palette = m_core->palette();
    const qreal top = m_contentY;
    const qreal bottom = m_contentY + logicalSize.height();
    QColor quoteColor = palette.ink;
    quoteColor.setAlpha(46);
    for (const QTextBlock &block : blocks) {
        if (!m_core->isQuoteBlock(block))
            continue;
        const QRectF topRect = m_core->documentCursorRect(QTextCursor(block));
        if (topRect.isNull())
            continue;
        const qreal heightValue = block.layout() ? block.layout()->boundingRect().height()
                                                 : topRect.height();
        if (topRect.top() > bottom || topRect.top() + heightValue < top)
            continue;
        painter.setPen(Qt::NoPen);
        painter.setBrush(quoteColor);
        painter.drawRoundedRect(QRectF(topRect.left() - QuoteLeftMargin, topRect.top(),
                                       QuoteBarWidth, heightValue),
                                1.0, 1.0);
    }

    QColor ruleColor = palette.ink;
    ruleColor.setAlpha(55);
    const qreal ruleHeight = RuleLineHeight * fontPixelSizeFor(m_core->baseFontPointSize()) / 15.0;
    for (const QTextBlock &block : blocks) {
        if (!m_core->isRuleBlock(block))
            continue;
        const QRectF topRect = m_core->documentCursorRect(QTextCursor(block));
        if (topRect.isNull() || topRect.top() > bottom || topRect.bottom() < top)
            continue;
        const qreal y = topRect.top() + ruleHeight / 2.0;
        painter.setPen(QPen(ruleColor, 1));
        painter.drawLine(QPointF(1.5, y), QPointF(logicalSize.width() - 1.5, y));
        painter.setPen(Qt::NoPen);
    }
}

void NoteEditorItem::paintTodoCheckboxes(QPainter &painter, const QSizeF &logicalSize,
                                          const QList<QTextBlock> &blocks) const
{
    const Theme::NotePalette palette = m_core->palette();
    const qreal top = m_contentY;
    const qreal bottom = m_contentY + logicalSize.height();
    for (const QTextBlock &block : blocks) {
        if (!m_core->isTodoBlock(block))
            continue;
        const QRectF lineRect = m_core->documentCursorRect(QTextCursor(block));
        if (lineRect.isNull() || lineRect.top() > bottom || lineRect.bottom() < top)
            continue;

        const QRectF box = m_core->todoCheckboxRect(block);
        const bool checked = block.text().startsWith(QStringLiteral("☑ "));
        painter.setPen(QPen(checked ? palette.link : palette.separator, 1));
        painter.setBrush(checked ? QBrush(palette.link) : QBrush(Qt::NoBrush));
        painter.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), TodoBoxRadius, TodoBoxRadius);
        if (checked) {
            QPainterPath check;
            check.moveTo(box.left() + 4.2, box.top() + 8.2);
            check.lineTo(box.left() + 6.9, box.top() + 10.8);
            check.lineTo(box.left() + 11.8, box.top() + 5.3);
            painter.setPen(QPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(check);
        }

        if (!m_core->hasTodoChildren(block))
            continue;
        const QPointF center(lineRect.left() - TodoGutter / 2.0,
                             lineRect.top() + lineRect.height() / 2.0);
        QPolygonF triangle;
        if (m_core->isTodoCollapsed(block)) {
            triangle << QPointF(center.x() - TodoTriangleHalf, center.y() - TodoTriangleHalf)
                     << QPointF(center.x() + TodoTriangleHalf, center.y())
                     << QPointF(center.x() - TodoTriangleHalf, center.y() + TodoTriangleHalf);
        } else {
            triangle << QPointF(center.x() - TodoTriangleHalf, center.y() - TodoTriangleHalf)
                     << QPointF(center.x() + TodoTriangleHalf, center.y() - TodoTriangleHalf)
                     << QPointF(center.x(), center.y() + TodoTriangleHalf);
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette.muted);
        painter.drawPolygon(triangle);
    }
}

void NoteEditorItem::paintMissingImages(QPainter &painter, const QSizeF &logicalSize,
                                         const QList<QTextBlock> &blocks) const
{
    const Theme::NotePalette palette = m_core->palette();
    const qreal top = m_contentY;
    const qreal bottom = m_contentY + logicalSize.height();
    for (const QTextBlock &block : blocks) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !fragment.charFormat().isImageFormat())
                continue;
            const QTextImageFormat format = fragment.charFormat().toImageFormat();
            const QImage resource = qvariant_cast<QImage>(
                m_core->document()->resource(QTextDocument::ImageResource, QUrl(format.name())));
            if (!resource.isNull())
                continue;
            QTextCursor cursor(m_core->document());
            cursor.setPosition(fragment.position());
            QRectF rect = m_core->imageRectAt(cursor);
            if (rect.isNull()) {
                const QRectF line = m_core->documentCursorRect(cursor);
                const qreal widthValue = format.width() > 0 ? format.width() : 160.0;
                const qreal heightValue = format.height() > 0 ? format.height() : 90.0;
                rect = QRectF(line.left(), line.top(), widthValue, heightValue);
            }
            if (rect.top() > bottom || rect.bottom() < top)
                continue;
            QColor fill = palette.ink;
            fill.setAlpha(12);
            painter.save();
            painter.setPen(QPen(palette.separator, 1, Qt::DashLine));
            painter.setBrush(fill);
            painter.drawRoundedRect(rect, 6.0, 6.0);
            painter.setPen(palette.muted);
            QFont font = Theme::editorFont(10);
            painter.setFont(font);
            painter.drawText(rect, Qt::AlignCenter, QStringLiteral("图片无法显示"));
            painter.restore();
        }
    }
}

void NoteEditorItem::paintPreedit(QPainter &painter) const
{
    if (m_preeditString.isEmpty())
        return;
    const Theme::NotePalette palette = m_core->palette();
    const QRectF cursor = m_core->documentCursorRect();
    const QFont font = preeditFont();
    const PreeditGeometry geometry = measurePreedit(m_preeditString, m_preeditCursor, font);
    const int selectionStart = std::clamp(m_preeditSelectionStart, 0, int(m_preeditString.size()));
    const int selectionEnd = std::clamp(selectionStart + m_preeditSelectionLength, 0,
                                        int(m_preeditString.size()));
    painter.save();
    painter.setFont(font);
    for (int lineIndex = 0; lineIndex < geometry.lines.size(); ++lineIndex) {
        const PreeditLine &line = geometry.lines.at(lineIndex);
        const qreal lineTop = cursor.top() + lineIndex * geometry.lineHeight;
        const qreal baseline = lineTop + geometry.metrics.ascent();
        const qreal lineLeft = cursor.left();
        const int lineStart = line.offset;
        const int lineEnd = lineStart + int(line.text.size());
        const int segStart = std::max(selectionStart, lineStart);
        const int segEnd = std::min(selectionEnd, lineEnd);
        auto drawSegment = [&](int startOffset, int endOffset, const QColor &color) {
            if (endOffset <= startOffset)
                return;
            const int localStart = startOffset - lineStart;
            const qreal x = lineLeft
                + geometry.metrics.horizontalAdvance(line.text.left(localStart));
            painter.setPen(color);
            painter.drawText(QPointF(x, baseline),
                             line.text.mid(localStart, endOffset - startOffset));
        };
        if (segEnd > segStart) {
            const qreal selXStart = lineLeft
                + geometry.metrics.horizontalAdvance(line.text.left(segStart - lineStart));
            const qreal selXEnd = lineLeft
                + geometry.metrics.horizontalAdvance(line.text.left(segEnd - lineStart));
            painter.fillRect(QRectF(selXStart, lineTop, selXEnd - selXStart,
                                    geometry.lineHeight),
                             palette.selection);
            drawSegment(lineStart, segStart, palette.ink);
            drawSegment(segStart, segEnd, palette.selectionText);
            drawSegment(segEnd, lineEnd, palette.ink);
        } else {
            drawSegment(lineStart, lineEnd, palette.ink);
        }
        painter.setPen(QPen(palette.ink, 1));
        const qreal lineWidth = geometry.metrics.horizontalAdvance(line.text);
        painter.drawLine(QPointF(lineLeft, baseline + 1.0),
                         QPointF(lineLeft + lineWidth, baseline + 1.0));
    }
    const qreal preeditCursorX = cursor.left() + geometry.cursorX;
    const qreal preeditCursorY = cursor.top() + geometry.cursorLine * geometry.lineHeight;
    painter.setPen(QPen(palette.ink, 1.5));
    painter.drawLine(QPointF(preeditCursorX, preeditCursorY),
                     QPointF(preeditCursorX, preeditCursorY + geometry.lineHeight));
    painter.restore();
}

void NoteEditorItem::paintImageSelection(QPainter &painter) const
{
    if (m_core->isReadOnly() || m_selectedImage.isNull())
        return;
    const QRectF frame = m_core->imageRectAt(m_selectedImage);
    if (frame.isNull())
        return;
    const Theme::NotePalette palette = m_core->palette();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(palette.link, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(frame.adjusted(0, 0, -1, -1));
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette.link);
    painter.drawRect(bottomRightHandleRect(frame));
    painter.restore();
}

// Slash menu --------------------------------------------------------------

void NoteEditorItem::rebuildSlashMatches(const QString &filter)
{
    const QList<SlashCommand> &commands = slashCommands();
    QList<int> exact;
    QList<int> prefix;
    QList<int> partial;
    for (int i = 0; i < commands.size(); ++i) {
        const SlashCommand &command = commands.at(i);
        if (filter.isEmpty())
            partial.append(i);
        else if (!command.hint.isEmpty() && command.hint == filter)
            exact.append(i);
        else if (command.title.startsWith(filter, Qt::CaseInsensitive))
            prefix.append(i);
        else if (command.title.contains(filter, Qt::CaseInsensitive)
                 || command.keywords.contains(filter, Qt::CaseInsensitive))
            partial.append(i);
    }
    if (!exact.isEmpty())
        m_slashMatches = exact;
    else if (!prefix.isEmpty())
        m_slashMatches = prefix;
    else
        m_slashMatches = partial;
    m_slashCurrent = 0;
    if (m_slashOpen && m_slashMatches.isEmpty() && !m_slashManual) {
        closeSlashMenu();
        return;
    }
    emit slashMenuChanged();
}

void NoteEditorItem::openSlashMenu(bool manual)
{
    m_slashOpen = true;
    m_slashManual = manual;
    m_slashFilter.clear();
    m_slashCurrent = 0;
    rebuildSlashMatches(QString());
    emit slashMenuRequested();
    emit slashMenuChanged();
}

void NoteEditorItem::openInsertMenu()
{
    if (m_core->isReadOnly())
        return;
    if (m_slashStart >= 0) {
        QTextCursor cursor = m_core->cursor();
        const int currentPosition = cursor.position();
        if (m_core->document()->findBlock(m_slashStart) == cursor.block()
            && currentPosition >= m_slashStart) {
            QTextCursor remove(m_core->document());
            remove.setPosition(m_slashStart);
            remove.setPosition(currentPosition, QTextCursor::KeepAnchor);
            remove.removeSelectedText();
            m_core->setCursor(remove);
        }
    }
    openSlashMenu(true);
}

void NoteEditorItem::closeSlashMenu()
{
    if (!m_slashOpen && m_slashStart < 0 && !m_slashManual)
        return;
    const bool wasOpen = m_slashOpen;
    m_slashOpen = false;
    m_slashManual = false;
    m_slashStart = -1;
    m_slashFilter.clear();
    m_slashMatches.clear();
    m_slashCurrent = 0;
    if (wasOpen)
        emit slashMenuDismissed();
    emit slashMenuChanged();
}

void NoteEditorItem::clearSlashState()
{
    m_slashOpen = false;
    m_slashManual = false;
    m_slashStart = -1;
    m_slashFilter.clear();
    m_slashMatches.clear();
    m_slashCurrent = 0;
}

void NoteEditorItem::updateSlashFilter()
{
    if (!m_slashOpen || m_slashManual || m_slashStart < 0)
        return;
    const QTextCursor cursor = m_core->cursor();
    if (cursor.position() <= m_slashStart || cursor.hasSelection()
        || cursor.block() != m_core->document()->findBlock(m_slashStart)) {
        closeSlashMenu();
        return;
    }
    QTextCursor range = cursor;
    range.setPosition(m_slashStart);
    range.setPosition(cursor.position(), QTextCursor::KeepAnchor);
    const QString typed = range.selectedText();
    if (!typed.startsWith(QLatin1Char('/'))) {
        closeSlashMenu();
        return;
    }
    const QString filter = typed.mid(1);
    if (filter.length() > MaxSlashFilterLength || filter.contains(QLatin1Char(' '))
        || filter.contains(QLatin1Char('\n'))) {
        closeSlashMenu();
        return;
    }
    m_slashFilter = filter;
    rebuildSlashMatches(filter);
}

bool NoteEditorItem::handleSlashKey(QKeyEvent *event)
{
    if (!m_slashOpen)
        return false;
    switch (event->key()) {
    case Qt::Key_Up:
        moveSlashSelection(-1);
        return true;
    case Qt::Key_Down:
        moveSlashSelection(1);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        activateSlashRow(m_slashCurrent);
        return true;
    case Qt::Key_Escape:
        closeSlashMenu();
        return true;
    default:
        return false;
    }
}

void NoteEditorItem::applySlashCommand(int row)
{
    if (m_core->isReadOnly() || !m_slashOpen) {
        closeSlashMenu();
        return;
    }
    if (row < 0 || row >= m_slashMatches.size())
        return;
    const SlashAction action = slashCommands().at(m_slashMatches.at(row)).action;
    const bool manual = m_slashManual;
    const int start = m_slashStart;
    closeSlashMenu();

    const bool opensDialog = action == SlashAction::Link || action == SlashAction::Image
        || action == SlashAction::Highlight;

    QTextCursor group(m_core->document());
    group.beginEditBlock();
    if (!manual && start >= 0) {
        QTextCursor cursor = m_core->cursor();
        const int currentPosition = cursor.position();
        cursor.setPosition(start);
        cursor.setPosition(currentPosition, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        m_core->setCursor(cursor);
    }
    if (!opensDialog) {
        switch (action) {
        case SlashAction::Heading1: setHeadingLevel(1); break;
        case SlashAction::Heading2: setHeadingLevel(2); break;
        case SlashAction::Heading3: setHeadingLevel(3); break;
        case SlashAction::Body: setHeadingLevel(0); break;
        case SlashAction::BulletList: toggleBulletList(); break;
        case SlashAction::NumberList: toggleNumberList(); break;
        case SlashAction::Todo: toggleTodo(); break;
        case SlashAction::CodeBlock: toggleCodeBlock(); break;
        case SlashAction::InlineCode: toggleInlineCode(); break;
        case SlashAction::Quote: toggleQuote(); break;
        case SlashAction::HorizontalRule: insertHorizontalRule(); break;
        case SlashAction::ClearFormat: clearFormatting(); break;
        case SlashAction::Table: insertTable(3, 3); break;
        default: break;
        }
    }
    group.endEditBlock();

    switch (action) {
    case SlashAction::Link: emit linkInsertRequested(); break;
    case SlashAction::Image: emit imageInsertRequested(); break;
    case SlashAction::Highlight: emit highlightMenuRequested(); break;
    default: break;
    }
    if (manual && window())
        forceActiveFocus();
    markDirty();
}

void NoteEditorItem::moveSlashSelection(int delta)
{
    if (!m_slashOpen || m_slashMatches.isEmpty())
        return;
    const int count = m_slashMatches.size();
    m_slashCurrent = (m_slashCurrent + delta + count) % count;
    emit slashMenuChanged();
}

void NoteEditorItem::activateSlashRow(int row)
{
    if (!m_slashOpen)
        return;
    applySlashCommand(row);
}

void NoteEditorItem::setSlashSearchFilter(const QString &filter)
{
    if (!m_slashOpen || !m_slashManual)
        return;
    m_slashFilter = filter;
    rebuildSlashMatches(filter);
}

bool NoteEditorItem::isSlashMenuVisible() const
{
    return m_slashOpen;
}

int NoteEditorItem::slashMenuRowCount() const
{
    return m_slashMatches.size();
}

QString NoteEditorItem::slashMenuFilter() const
{
    return m_slashFilter;
}

QStringList NoteEditorItem::slashMenuTitles() const
{
    QStringList titles;
    const QList<SlashCommand> &commands = slashCommands();
    for (int index : m_slashMatches)
        titles.append(commands.at(index).title);
    return titles;
}

QStringList NoteEditorItem::slashMenuHints() const
{
    QStringList hints;
    const QList<SlashCommand> &commands = slashCommands();
    for (int index : m_slashMatches) {
        const SlashCommand &command = commands.at(index);
        hints.append(command.hint.isEmpty() ? QString() : QStringLiteral("/") + command.hint);
    }
    return hints;
}

int NoteEditorItem::slashMenuCurrentRow() const
{
    return m_slashOpen && m_slashCurrent >= 0 && m_slashCurrent < m_slashMatches.size()
        ? m_slashCurrent : -1;
}

QPointF NoteEditorItem::slashMenuAnchor() const
{
    const QRectF rect = cursorRect();
    return QPointF(rect.left(), rect.bottom() + 4.0);
}

// Core forwarding ---------------------------------------------------------

void NoteEditorItem::setNoteColor(NoteColor color, const QString &customColor)
{
    m_core->setNoteColor(color, customColor);
    emit noteColorChanged();
    markDirty();
}

NoteColor NoteEditorItem::noteColor() const
{
    return m_core->noteColor();
}

void NoteEditorItem::setNoteColorIndex(int colorIndex)
{
    setNoteColor(static_cast<NoteColor>(std::clamp(colorIndex, 0, 3)), QString());
}

void NoteEditorItem::setNoteColorAndCustom(int colorIndex, const QString &customColor)
{
    setNoteColor(static_cast<NoteColor>(std::clamp(colorIndex, 0, 3)), customColor);
}

int NoteEditorItem::noteColorIndex() const
{
    return static_cast<int>(m_core->noteColor());
}

QString NoteEditorItem::customColor() const
{
    return m_core->customColor();
}

void NoteEditorItem::setCustomColor(const QString &customColor)
{
    m_core->setNoteColor(m_core->noteColor(), customColor);
    emit noteColorChanged();
    markDirty();
}

QColor NoteEditorItem::paperColor() const
{
    return m_core->palette().paper;
}

QColor NoteEditorItem::inkColor() const
{
    return m_core->palette().ink;
}

QColor NoteEditorItem::selectionColor() const
{
    return m_core->palette().selection;
}

void NoteEditorItem::setNoteFontFamily(const QString &family)
{
    m_core->setNoteFontFamily(family);
    emit formatStateChanged();
    markDirty();
}

void NoteEditorItem::setDefaultFontFamily(const QString &family)
{
    m_core->setDefaultFontFamily(family);
    emit formatStateChanged();
    markDirty();
}

void NoteEditorItem::setBaseFontPointSize(int pointSize)
{
    m_core->setBaseFontPointSize(pointSize);
    emit formatStateChanged();
    markDirty();
}

int NoteEditorItem::baseFontPointSize() const
{
    return m_core->baseFontPointSize();
}

void NoteEditorItem::setLegacyLayout(bool legacy)
{
    m_core->setLegacyLayout(legacy);
}

void NoteEditorItem::setPaintBackground(bool enabled)
{
    if (m_paintBackground == enabled)
        return;
    m_paintBackground = enabled;
    emit paintBackgroundChanged();
    markDirty();
}

bool NoteEditorItem::paintBackground() const
{
    return m_paintBackground;
}

void NoteEditorItem::setPlaceholderText(const QString &text)
{
    if (m_core->placeholder() == text)
        return;
    m_core->setPlaceholder(text);
    emit placeholderTextChanged();
    markDirty();
}

QString NoteEditorItem::placeholderText() const
{
    return m_core->placeholder();
}

void NoteEditorItem::loadHtml(const QString &html)
{
    clearPreeditState();
    clearImageSelection();
    clearSlashState();
    m_core->loadHtml(html);
    setContentY(0.0);
    updateContentMetrics();
    emit formatStateChanged();
    markDirty();
}

void NoteEditorItem::setPlainText(const QString &text)
{
    clearPreeditState();
    clearImageSelection();
    clearSlashState();
    m_core->setPlainText(text);
    setContentY(0.0);
    updateContentMetrics();
    emit formatStateChanged();
    markDirty();
}

QString NoteEditorItem::noteHtml() const
{
    return m_core->noteHtml();
}

QString NoteEditorItem::toPlainText() const
{
    return m_core->toPlainText();
}

QString NoteEditorItem::noteMarkdown() const
{
    return m_core->noteMarkdown();
}

void NoteEditorItem::loadMarkdown(const QString &markdown)
{
    clearPreeditState();
    clearImageSelection();
    clearSlashState();
    m_core->loadMarkdown(markdown);
    setContentY(0.0);
    updateContentMetrics();
    emit formatStateChanged();
    markDirty();
}

void NoteEditorItem::replaceSelectionWithMarkdown(const QString &markdown)
{
    m_core->replaceSelectionWithMarkdown(markdown);
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::insertPlainText(const QString &text)
{
    m_core->insertPlainText(text);
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::clear()
{
    loadHtml(QString());
}

QTextCursor NoteEditorItem::textCursor() const
{
    return m_core->cursor();
}

void NoteEditorItem::setTextCursor(const QTextCursor &cursor)
{
    m_core->setCursor(cursor);
    updateIMEQueries();
}

void NoteEditorItem::setCursorPosition(int position)
{
    m_core->setCursorPosition(position);
    updateIMEQueries();
}

int NoteEditorItem::cursorPosition() const
{
    return m_core->cursor().position();
}

QTextCursor NoteEditorItem::hitCursor(const QPointF &viewPoint) const
{
    return m_core->cursorForDocumentPoint(documentPoint(viewPoint));
}

QTextCursor NoteEditorItem::cursorForPosition(const QPointF &position) const
{
    return hitCursor(position);
}

QRectF NoteEditorItem::cursorRect(const QTextCursor &cursor) const
{
    return viewRect(m_core->documentCursorRect(cursor));
}

QRectF NoteEditorItem::selectionRect() const
{
    if (!m_core->hasSelection())
        return QRectF();
    const QTextCursor cursor = m_core->cursor();
    const int start = cursor.selectionStart();
    const int end = cursor.selectionEnd();
    const QTextBlock startBlock = m_core->document()->findBlock(start);
    const QTextBlock endBlock = m_core->document()->findBlock(std::max(start, end - 1));
    if (!startBlock.isValid() || !endBlock.isValid())
        return QRectF();
    QRectF result;
    for (QTextBlock block = startBlock; block.isValid(); block = block.next()) {
        const QRectF blockRect = m_core->document()->documentLayout()->blockBoundingRect(block);
        const QTextLayout *layout = block.layout();
        if (layout) {
            for (int lineIndex = 0; lineIndex < layout->lineCount(); ++lineIndex) {
                const QTextLine line = layout->lineAt(lineIndex);
                const int lineStart = block.position() + line.textStart();
                const int lineEnd = lineStart + line.textLength();
                const int segStart = std::max(start, lineStart);
                const int segEnd = std::min(end, lineEnd);
                if (segEnd <= segStart)
                    continue;
                const qreal x1 = blockRect.left() + line.cursorToX(segStart - block.position());
                const qreal x2 = blockRect.left() + line.cursorToX(segEnd - block.position());
                const QRectF segment(x1, blockRect.top() + line.y(),
                                     std::max<qreal>(1.0, x2 - x1), line.height());
                result = result.isNull() ? segment : result.united(segment);
            }
        }
        if (block == endBlock)
            break;
    }
    return result.isNull() ? QRectF() : viewRect(result);
}

QRectF NoteEditorItem::selectionBoundingRect() const
{
    return selectionRect();
}

bool NoteEditorItem::ensureCursorVisible()
{
    if (!m_core)
        return false;
    const qreal viewHeight = height() > 0 ? height() : implicitHeight();
    if (viewHeight <= 0)
        return false;
    QRectF rect = cursorRect();
    const qreal margin = 4.0;
    qreal target = m_contentY;
    if (rect.top() < margin)
        target = m_contentY + rect.top() - margin;
    else if (rect.bottom() > viewHeight - margin)
        target = m_contentY + (rect.bottom() - (viewHeight - margin));
    const qreal maxY = maxContentY();
    target = std::clamp(target, 0.0, maxY);
    if (!qFuzzyCompare(target + 1.0, m_contentY + 1.0)) {
        setContentY(target);
        return true;
    }
    return false;
}

bool NoteEditorItem::hasSelection() const
{
    return m_core->hasSelection();
}

QString NoteEditorItem::selectedText() const
{
    return m_core->selectedText();
}

int NoteEditorItem::selectionStart() const
{
    return m_core->cursor().selectionStart();
}

int NoteEditorItem::selectionEnd() const
{
    return m_core->cursor().selectionEnd();
}

void NoteEditorItem::selectAll()
{
    m_core->selectAll();
    markDirty();
}

void NoteEditorItem::replaceSelection(const QString &text)
{
    if (m_core->isReadOnly())
        return;
    m_core->insertPlainText(text);
    updateContentMetrics();
    markDirty();
}

QTextCharFormat NoteEditorItem::currentCharFormat() const
{
    return m_core->currentCharFormat();
}

void NoteEditorItem::mergeCurrentCharFormat(const QTextCharFormat &format)
{
    m_core->mergeCurrentCharFormat(format);
    emit formatStateChanged();
    markDirty();
}

qreal NoteEditorItem::contentY() const
{
    return m_contentY;
}

void NoteEditorItem::setContentY(qreal contentY)
{
    const qreal clamped = std::clamp(contentY, 0.0, maxContentY());
    if (qFuzzyCompare(clamped + 1.0, m_contentY + 1.0))
        return;
    m_contentY = clamped;
    emit contentYChanged();
    updateIMEQueries();
    markDirty();
}

qreal NoteEditorItem::contentHeight() const
{
    return m_contentHeight;
}

qreal NoteEditorItem::maxContentY() const
{
    const qreal viewHeight = height() > 0 ? height() : implicitHeight();
    return std::max<qreal>(0.0, m_contentHeight - viewHeight);
}

void NoteEditorItem::setChromeVisible(bool visible)
{
    if (m_chromeVisible == visible)
        return;
    m_chromeVisible = visible;
    emit chromeVisibleChanged();
    markDirty();
}

bool NoteEditorItem::chromeVisible() const
{
    return m_chromeVisible;
}

void NoteEditorItem::setEditing(bool editing)
{
    if (isEditing() == editing) {
        if (editing && window())
            forceActiveFocus(Qt::OtherFocusReason);
        return;
    }
    m_core->setReadOnly(!editing);
    if (!editing) {
        closeSlashMenu();
        clearPreeditState();
        m_core->clearFind();
        clearImageSelection();
        m_core->resetAnchorEditState();
        setFocus(false);
        setCursor(Qt::ArrowCursor);
    } else {
        setCursor(Qt::IBeamCursor);
        if (window())
            forceActiveFocus(Qt::OtherFocusReason);
    }
    emit readOnlyChanged();
    emit formatStateChanged();
    updateIMEQueries();
    markDirty();
}

bool NoteEditorItem::isEditing() const
{
    return !m_core->isReadOnly();
}

void NoteEditorItem::setReadOnly(bool readOnly)
{
    setEditing(!readOnly);
}

bool NoteEditorItem::isReadOnly() const
{
    return m_core->isReadOnly();
}

void NoteEditorItem::copy()
{
    m_core->copy();
}

void NoteEditorItem::cut()
{
    m_core->cut();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::paste()
{
    m_core->paste();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::copyMarkdown() const
{
    m_core->copyMarkdown();
}

void NoteEditorItem::undo()
{
    m_core->undo();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::redo()
{
    m_core->redo();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::markClean()
{
    m_core->markClean();
}

bool NoteEditorItem::isDirty() const
{
    return m_core->document()->isModified();
}

void NoteEditorItem::showFindBar()
{
    emit findRequested();
}

bool NoteEditorItem::findText(const QString &query)
{
    const bool found = m_core->findText(query);
    if (found)
        ensureCursorVisible();
    markDirty();
    return found;
}

bool NoteEditorItem::findNext()
{
    const bool found = m_core->findNext();
    if (found)
        ensureCursorVisible();
    markDirty();
    return found;
}

bool NoteEditorItem::findPrev()
{
    const bool found = m_core->findPrev();
    if (found)
        ensureCursorVisible();
    markDirty();
    return found;
}

void NoteEditorItem::clearFind()
{
    m_core->clearFind();
    markDirty();
}

QString NoteEditorItem::findQuery() const
{
    return m_core->findQuery();
}

QString NoteEditorItem::findCountText() const
{
    return m_core->findCountText();
}

int NoteEditorItem::findMatchCount() const
{
    return m_core->findMatchCount();
}

int NoteEditorItem::findCurrentIndex() const
{
    return m_core->findCurrentIndex();
}

void NoteEditorItem::setTextAlignment(Qt::Alignment alignment)
{
    m_core->setTextAlignment(alignment);
    markDirty();
}

Qt::Alignment NoteEditorItem::textAlignment() const
{
    return m_core->textAlignment();
}

void NoteEditorItem::insertTable(int rows, int columns)
{
    m_core->insertTable(rows, columns);
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::addTableRowAfter()
{
    m_core->addTableRowAfter();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::addTableColumnAfter()
{
    m_core->addTableColumnAfter();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::toggleTableHeaderRow()
{
    m_core->toggleTableHeaderRow();
    markDirty();
}

void NoteEditorItem::deleteTableRow()
{
    m_core->deleteTableRow();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::deleteTableColumn()
{
    m_core->deleteTableColumn();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::deleteTable()
{
    m_core->deleteTable();
    updateContentMetrics();
    markDirty();
}

bool NoteEditorItem::inTable() const
{
    return m_core->inTable();
}

void NoteEditorItem::setHeadingLevel(int level)
{
    m_core->setHeadingLevel(level);
    markDirty();
}

int NoteEditorItem::headingLevel() const
{
    return m_core->headingLevel();
}

void NoteEditorItem::toggleBold()
{
    m_core->toggleBold();
    markDirty();
}

void NoteEditorItem::toggleItalic()
{
    m_core->toggleItalic();
    markDirty();
}

void NoteEditorItem::toggleUnderline()
{
    m_core->toggleUnderline();
    markDirty();
}

void NoteEditorItem::toggleStrike()
{
    m_core->toggleStrike();
    markDirty();
}

void NoteEditorItem::toggleBulletList()
{
    m_core->toggleBulletList();
    markDirty();
}

void NoteEditorItem::toggleNumberList()
{
    m_core->toggleNumberList();
    markDirty();
}

void NoteEditorItem::toggleTodo()
{
    m_core->toggleTodo();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::toggleInlineCode()
{
    m_core->toggleInlineCode();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::toggleCodeBlock()
{
    m_core->toggleCodeBlock();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::toggleQuote()
{
    m_core->toggleQuote();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::insertLink()
{
    m_core->insertLink();
}

void NoteEditorItem::insertLinkWithUrl(const QString &url, const QString &label)
{
    m_core->insertLink(url, label);
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::applyLink(const QString &href, const QString &label)
{
    insertLinkWithUrl(href, label);
}

void NoteEditorItem::insertHorizontalRule()
{
    m_core->insertHorizontalRule();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::clearFormatting()
{
    m_core->clearFormatting();
    markDirty();
}

void NoteEditorItem::setHighlight(const QColor &color)
{
    m_core->setHighlight(color);
    markDirty();
}

void NoteEditorItem::setTextColor(const QColor &color)
{
    m_core->setTextColor(color);
    markDirty();
}

void NoteEditorItem::setSelectionFontPointSize(int pointSize)
{
    m_core->setSelectionFontPointSize(pointSize);
    markDirty();
}

qreal NoteEditorItem::currentTextPointSize() const
{
    return m_core->currentTextPointSize();
}

bool NoteEditorItem::bold() const { return m_core->bold(); }
bool NoteEditorItem::italic() const { return m_core->italic(); }
bool NoteEditorItem::underline() const { return m_core->underline(); }
bool NoteEditorItem::strike() const { return m_core->strike(); }
bool NoteEditorItem::inList() const { return m_core->inList(); }
bool NoteEditorItem::inTodo() const { return m_core->inTodo(); }
bool NoteEditorItem::inCodeBlock() const { return m_core->inCodeBlock(); }
bool NoteEditorItem::inQuote() const { return m_core->inQuote(); }
int NoteEditorItem::listStyle() const { return m_core->listStyle(); }
bool NoteEditorItem::showsPlaceholder() const { return m_core->showsPlaceholder(); }

int NoteEditorItem::todoLevel(const QTextBlock &block) const { return m_core->todoLevel(block); }
bool NoteEditorItem::hasTodoChildren(const QTextBlock &block) const { return m_core->hasTodoChildren(block); }
bool NoteEditorItem::isTodoCollapsed(const QTextBlock &block) const { return m_core->isTodoCollapsed(block); }
QStringList NoteEditorItem::collapsedTodoIndexes() const { return m_core->collapsedTodoIndexes(); }
void NoteEditorItem::applyCollapsedTodos(const QStringList &indexes)
{
    m_core->applyCollapsedTodos(indexes);
    updateContentMetrics();
    markDirty();
}

// Images ------------------------------------------------------------------

bool NoteEditorItem::insertImagePath(const QString &path)
{
    const bool inserted = m_core->insertImagePath(path);
    if (inserted) {
        updateContentMetrics();
        markDirty();
    }
    return inserted;
}

bool NoteEditorItem::replaceImagePath(const QString &path)
{
    QTextCursor imageCursor = m_imageCursor;
    if (imageCursor.isNull() && !m_selectedImage.isNull())
        imageCursor = m_selectedImage;
    if (imageCursor.isNull() || m_core->imageFormatAt(imageCursor).name().isEmpty()) {
        clearImageSelection();
        return false;
    }
    const bool replaced = m_core->replaceImagePath(path, imageCursor);
    if (!replaced) {
        clearImageSelection();
        return false;
    }
    m_imageCursor = imageCursor;
    return true;
}

void NoteEditorItem::setSelectedImageWidth(int percent)
{
    if (m_selectedImage.isNull()
        || m_core->imageFormatAt(m_selectedImage).name().isEmpty()) {
        clearImageSelection();
        return;
    }
    const qreal viewWidth = width() > 0 ? width() : m_core->pageWidth();
    m_core->setImageWidthPercent(m_selectedImage, percent, viewWidth);
}

void NoteEditorItem::removeSelectedImage()
{
    if (m_selectedImage.isNull())
        return;
    m_core->removeImageAt(m_selectedImage);
    clearImageSelection();
    updateContentMetrics();
    markDirty();
}

void NoteEditorItem::requestImageReplace()
{
    QTextCursor imageCursor = m_imageCursor;
    if (imageCursor.isNull()
        || m_core->imageFormatAt(imageCursor).name().isEmpty()) {
        imageCursor = m_selectedImage;
    }
    if (imageCursor.isNull()
        || m_core->imageFormatAt(imageCursor).name().isEmpty()) {
        clearImageSelection();
        return;
    }
    m_imageCursor = imageCursor;
    emit imageReplaceRequested();
}

QRectF NoteEditorItem::imageRectAt(const QTextCursor &imageCursor) const
{
    return viewRect(m_core->imageRectAt(imageCursor));
}

QTextCursor NoteEditorItem::imageCursorAt(const QPointF &position) const
{
    const QTextCursor hit = hitCursor(position);
    return m_core->imageCursorAt(hit);
}

bool NoteEditorItem::selectImageAt(const QPointF &position)
{
    const QTextCursor image = imageCursorAt(position);
    if (image.isNull())
        return false;
    m_selectedImage = image;
    m_imageCursor = image;
    emit imageSelectionChanged();
    markDirty();
    return true;
}

QTextCursor NoteEditorItem::imageSelectionTarget() const
{
    QTextCursor cursor = m_imageCursor;
    if (cursor.isNull() || m_core->imageFormatAt(cursor).name().isEmpty())
        cursor = m_selectedImage;
    if (cursor.isNull() || m_core->imageFormatAt(cursor).name().isEmpty())
        return QTextCursor();
    return cursor;
}

bool NoteEditorItem::restoreImageSelection(const QTextCursor &imageCursor)
{
    if (imageCursor.isNull() || imageCursor.document() != m_core->document()
        || m_core->imageFormatAt(imageCursor).name().isEmpty()) {
        return false;
    }
    m_selectedImage = imageCursor;
    m_imageCursor = imageCursor;
    emit imageSelectionChanged();
    markDirty();
    return true;
}

bool NoteEditorItem::hasSelectedImage() const
{
    return !m_selectedImage.isNull()
        && !m_core->imageFormatAt(m_selectedImage).name().isEmpty();
}

QRectF NoteEditorItem::selectedImageRect() const
{
    if (m_selectedImage.isNull())
        return QRectF();
    return imageRectAt(m_selectedImage);
}

void NoteEditorItem::clearImageSelection()
{
    m_imageResizing = false;
    m_resizeEditStarted = false;
    const bool hadSelection = !m_selectedImage.isNull() || !m_imageCursor.isNull();
    m_selectedImage = QTextCursor();
    m_imageCursor = QTextCursor();
    if (!hadSelection)
        return;
    emit imageSelectionChanged();
    markDirty();
}

QRectF NoteEditorItem::bottomRightHandleRect(const QRectF &frame) const
{
    const QPointF corner = frame.bottomRight();
    return QRectF(corner.x() - ImageHandleSize / 2.0, corner.y() - ImageHandleSize / 2.0,
                  ImageHandleSize, ImageHandleSize);
}

bool NoteEditorItem::imageResizeHandleAt(const QPointF &viewPos) const
{
    if (m_selectedImage.isNull())
        return false;
    const QRectF rect = selectedImageRect();
    return !rect.isNull() && bottomRightHandleRect(rect).contains(viewPos);
}

bool NoteEditorItem::beginImageResize(const QPointF &viewPos)
{
    if (m_selectedImage.isNull())
        return false;
    const QRectF rect = selectedImageRect();
    if (rect.isNull() || !bottomRightHandleRect(rect).contains(viewPos))
        return false;
    m_resizeStartWidth = rect.width();
    m_resizeStartLeft = rect.left();
    m_resizeStartTop = rect.top();
    m_resizeAspect = rect.height() > 0 ? rect.width() / rect.height() : 1.0;
    m_resizeOrigin = viewPos;
    m_resizeEditStarted = false;
    m_imageResizing = true;
    return true;
}

void NoteEditorItem::applyImageSize(qreal width, qreal height)
{
    if (m_selectedImage.isNull())
        return;
    QTextCursor group(m_core->document());
    if (m_resizeEditStarted)
        group.joinPreviousEditBlock();
    else
        group.beginEditBlock();
    m_core->applyImageSize(m_selectedImage, width, height);
    group.endEditBlock();
    m_resizeEditStarted = true;
}

void NoteEditorItem::updateImageResize(const QPointF &viewPos)
{
    if (!m_imageResizing || m_selectedImage.isNull())
        return;
    const qreal delta = viewPos.x() - m_resizeOrigin.x();
    const qreal minWidth = std::max<qreal>(MinImageWidth, MinImageHeight * m_resizeAspect);
    const qreal viewHeight = height() > 0 ? height() : m_core->viewportHeight();
    const qreal viewWidth = width() > 0 ? width() : m_core->pageWidth();
    const qreal maxHeight = std::max<qreal>(0.0, viewHeight - ImageEdgePadding - m_resizeStartTop);
    const int maxWidthByHeight = qRound(maxHeight * m_resizeAspect);
    const int maxWidthByViewport = std::max(0, qRound(viewWidth - ImageEdgePadding - m_resizeStartLeft));
    const qreal maxWidth = std::max(minWidth, std::min<qreal>(maxWidthByViewport, maxWidthByHeight));
    const qreal width = std::clamp<qreal>(m_resizeStartWidth + delta, minWidth, maxWidth);
    applyImageSize(width, std::max<qreal>(MinImageHeight, width / std::max<qreal>(m_resizeAspect, 0.01)));
}

QString NoteEditorItem::anchorAt(const QPointF &position) const
{
    return m_core->anchorAtDocumentPoint(documentPoint(position));
}

// Input method ------------------------------------------------------------

bool NoteEditorItem::isPreeditActive() const
{
    return !m_preeditString.isEmpty();
}

QString NoteEditorItem::preeditString() const
{
    return m_preeditString;
}

void NoteEditorItem::clearPreeditState()
{
    if (m_preeditString.isEmpty() && m_preeditCursor == 0
        && m_preeditSelectionLength == 0) {
        return;
    }
    m_preeditString.clear();
    m_preeditCursor = 0;
    m_preeditSelectionStart = 0;
    m_preeditSelectionLength = 0;
    emit preeditChanged();
    updateIMEQueries();
    markOverlayDirty();
}

void NoteEditorItem::updateIMEQueries()
{
    if (!m_core)
        return;
    updateInputMethod(Qt::ImQueryAll);
}

void NoteEditorItem::inputMethodEvent(QInputMethodEvent *event)
{
    if (!event || !m_core)
        return;
    if (m_core->isReadOnly()) {
        event->ignore();
        return;
    }
    const bool hadPreedit = !m_preeditString.isEmpty();
    const QString preedit = event->preeditString();
    const QString commit = event->commitString();
    bool changed = false;
    if (!commit.isEmpty()) {
        if (hadPreedit) {
            m_preeditString.clear();
            m_preeditCursor = 0;
            m_preeditSelectionStart = 0;
            m_preeditSelectionLength = 0;
            changed = true;
        }
        m_core->commitImeText(commit);
        updateContentMetrics();
        ensureCursorVisible();
        changed = true;
    }
    if (!preedit.isEmpty()) {
        m_preeditString = preedit;
        m_preeditCursor = preedit.size();
        m_preeditSelectionStart = 0;
        m_preeditSelectionLength = 0;
        for (const QInputMethodEvent::Attribute &attribute : event->attributes()) {
            if (attribute.type == QInputMethodEvent::Cursor)
                m_preeditCursor = std::clamp(attribute.start, 0, int(preedit.size()));
            else if (attribute.type == QInputMethodEvent::Selection) {
                m_preeditSelectionStart = std::clamp(attribute.start, 0, int(preedit.size()));
                m_preeditSelectionLength = std::clamp(attribute.length, 0,
                                                      int(preedit.size()) - m_preeditSelectionStart);
            }
        }
        changed = true;
    } else if (hadPreedit && commit.isEmpty()) {
        m_preeditString.clear();
        m_preeditCursor = 0;
        m_preeditSelectionStart = 0;
        m_preeditSelectionLength = 0;
        changed = true;
    } else if (hadPreedit && !commit.isEmpty()) {
        // Commit cleared the composition above.
        m_preeditString.clear();
        m_preeditCursor = 0;
        m_preeditSelectionStart = 0;
        m_preeditSelectionLength = 0;
        changed = true;
    }
    if (changed) {
        emit preeditChanged();
        updateIMEQueries();
        markOverlayDirty();
    }
    event->accept();
}

QVariant NoteEditorItem::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (!m_core)
        return QQuickItem::inputMethodQuery(query);
    const QTextCursor cursor = m_core->cursor();
    switch (query) {
    case Qt::ImEnabled:
        return !m_core->isReadOnly();
    case Qt::ImCursorRectangle: {
        const QRectF rect = cursorRect();
        if (m_preeditString.isEmpty())
            return QRectF(rect.left(), rect.top(), 1.0, std::max<qreal>(1.0, rect.height()));
        const PreeditGeometry geometry = measurePreedit(m_preeditString, m_preeditCursor,
                                                        preeditFont());
        return QRectF(rect.left() + geometry.cursorX,
                      rect.top() + geometry.cursorLine * geometry.lineHeight,
                      1.0, std::max<qreal>(1.0, geometry.lineHeight));
    }
    case Qt::ImFont:
        return preeditFont();
    case Qt::ImCursorPosition:
        return cursor.position();
    case Qt::ImAnchorPosition:
        return cursor.anchor();
    case Qt::ImSurroundingText:
        return m_core->toPlainText();
    case Qt::ImCurrentSelection:
        if (m_preeditSelectionLength > 0) {
            return m_preeditString.mid(m_preeditSelectionStart, m_preeditSelectionLength);
        }
        return m_core->selectedText();
    case Qt::ImHints:
        return int(Qt::ImhNone);
    case Qt::ImTextBeforeCursor: {
        const QString text = m_core->toPlainText();
        return text.left(std::clamp(cursor.position(), 0, int(text.size())));
    }
    case Qt::ImTextAfterCursor: {
        const QString text = m_core->toPlainText();
        return text.mid(std::clamp(cursor.position(), 0, int(text.size())));
    }
    case Qt::ImAbsolutePosition:
        return cursor.position();
    default:
        return QQuickItem::inputMethodQuery(query);
    }
}

// Key & focus events ------------------------------------------------------

void NoteEditorItem::keyPressEvent(QKeyEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::keyPressEvent(event);
        return;
    }
    if (m_slashOpen) {
        if (handleSlashKey(event)) {
            event->accept();
            return;
        }
        if (m_slashManual && !event->modifiers().testFlag(Qt::ControlModifier)) {
            // The manual insert palette owns its own search field in QML; do
            // not let stray typing leak into the document behind it.
            event->accept();
            return;
        }
    }

    const bool readOnly = m_core->isReadOnly();
    if (!readOnly && event->text() == QLatin1String("/") && !m_core->hasSelection()
        && !m_slashOpen) {
        const QTextCursor cursor = m_core->cursor();
        const QString before = cursor.block().text().left(cursor.positionInBlock());
        if (before.isEmpty() || before.endsWith(QLatin1Char(' '))) {
            m_slashStart = cursor.position();
            openSlashMenu(false);
        }
    }

    const int key = event->key();
    const bool enterKey = key == Qt::Key_Return || key == Qt::Key_Enter;
    const qreal scrollBefore = m_contentY;
    m_core->handleKeyPress(event);
    if (event->isAccepted()) {
        if (enterKey) {
            setContentY(scrollBefore);
            ensureCursorVisible();
        } else if (!m_core->isReadOnly()) {
            ensureCursorVisible();
        }
        updateContentMetrics();
        if (m_slashOpen && !m_slashManual)
            updateSlashFilter();
        emit formatStateChanged();
        updateIMEQueries();
    }
}

void NoteEditorItem::focusInEvent(QFocusEvent *event)
{
    QQuickItem::focusInEvent(event);
    if (!m_core)
        return;
    updateIMEQueries();
    markOverlayDirty();
}

void NoteEditorItem::focusOutEvent(QFocusEvent *event)
{
    if (m_slashOpen && !m_slashManual)
        closeSlashMenu();
    clearPreeditState();
    clearImageSelection();
    m_core->resetAnchorEditState();
    QQuickItem::focusOutEvent(event);
    updateIMEQueries();
    markOverlayDirty();
}

// Mouse & wheel -----------------------------------------------------------

void NoteEditorItem::beginTextSelection(const QPointF &viewPos, bool extend)
{
    const QTextCursor hit = hitCursor(viewPos);
    if (extend && m_core->hasSelection()) {
        m_mouseAnchor = m_core->cursor().anchor();
    } else {
        m_mouseAnchor = hit.position();
    }
    QTextCursor selection(m_core->document());
    selection.setPosition(m_mouseAnchor);
    if (extend)
        selection.setPosition(hit.position(), QTextCursor::KeepAnchor);
    else
        selection.setPosition(hit.position());
    m_core->setCursor(selection);
    m_mouseSelecting = true;
    m_mouseMoved = false;
    updateIMEQueries();
    markDirty();
}

void NoteEditorItem::updateTextSelection(const QPointF &viewPos)
{
    if (!m_mouseSelecting)
        return;
    const QTextCursor hit = hitCursor(viewPos);
    QTextCursor selection(m_core->document());
    const int maxPosition = std::max(0, m_core->document()->characterCount() - 1);
    selection.setPosition(std::clamp(m_mouseAnchor, 0, maxPosition));
    selection.setPosition(std::clamp(hit.position(), 0, maxPosition), QTextCursor::KeepAnchor);
    m_core->setCursor(selection);
    updateIMEQueries();
    markDirty();
}

void NoteEditorItem::selectWordAt(const QPointF &viewPos)
{
    const QTextCursor hit = hitCursor(viewPos);
    const QTextBlock block = hit.block();
    if (!block.isValid())
        return;
    const QString text = block.text();
    int position = hit.positionInBlock();
    if (position > 0 && (position >= text.size() || !isWordCharacter(text.at(position)))) {
        if (position == text.size() || !isWordCharacter(text.at(std::min(position, int(text.size()) - 1))))
            --position;
    }
    position = std::clamp(position, 0, int(text.size()));
    int start = position;
    int end = position;
    while (start > 0 && isWordCharacter(text.at(start - 1)))
        --start;
    while (end < text.size() && isWordCharacter(text.at(end)))
        ++end;
    if (end == start) {
        start = std::clamp(position, 0, std::max(0, int(text.size()) - 1));
        end = std::min(int(text.size()), start + 1);
    }
    QTextCursor selection(m_core->document());
    selection.setPosition(block.position() + start);
    selection.setPosition(block.position() + end, QTextCursor::KeepAnchor);
    m_core->setCursor(selection);
    updateIMEQueries();
    markDirty();
}

void NoteEditorItem::mousePressEvent(QMouseEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::mousePressEvent(event);
        return;
    }
    m_core->resetAnchorEditState();
    if (window())
        forceActiveFocus(Qt::MouseFocusReason);
    const QPointF pos = event->position();
    const QTextCursor cursor = hitCursor(pos);
    const QTextBlock block = cursor.block();

    if (event->button() == Qt::RightButton) {
        const QTextCursor image = imageCursorAt(pos);
        if (!image.isNull()) {
            m_imageCursor = image;
            m_selectedImage = image;
            emit imageSelectionChanged();
            markDirty();
        } else {
            clearImageSelection();
        }
        emit contextMenuRequested(pos);
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        QQuickItem::mousePressEvent(event);
        return;
    }

    if (m_slashOpen)
        closeSlashMenu();

    if (block.isValid() && m_core->isTodoBlock(block) && m_core->hasTodoChildren(block)) {
        const QRectF toggleView = viewRect(m_core->todoToggleRect(block));
        if (toggleView.contains(pos)) {
            QTextCursor group(m_core->document());
            group.beginEditBlock();
            m_core->setTodoCollapsed(block, !m_core->isTodoCollapsed(block));
            m_core->applyTodoVisibility();
            group.endEditBlock();
            emit contentChanged();
            updateContentMetrics();
            markDirty();
            event->accept();
            return;
        }
    }

    if (m_core->isReadOnly()) {
        if (m_core->isTodoBlock(block)) {
            const QRectF boxView = viewRect(m_core->todoCheckboxRect(block));
            const QRectF blockRect = viewRect(m_core->documentCursorRect(QTextCursor(block)));
            if (boxView.adjusted(-4, -4, 4, 4).contains(pos)
                || (pos.x() <= blockRect.left() + 24.0 && pos.x() >= blockRect.left() - 24.0
                    && pos.y() >= blockRect.top() && pos.y() <= blockRect.bottom())) {
                m_core->toggleTodoAtBlock(block);
                updateContentMetrics();
                markDirty();
                event->accept();
                return;
            }
        }
        if (event->modifiers().testFlag(Qt::ControlModifier)) {
            const QString href = anchorAt(pos);
            if (!href.isEmpty()) {
                emit linkActivated(href);
                event->accept();
                return;
            }
        }
        emit editRequested();
        if (!m_core->isReadOnly()) {
            QTextCursor clicked(m_core->document());
            clicked.setPosition(cursor.position());
            m_core->setCursor(clicked);
            ensureCursorVisible();
            beginTextSelection(pos, false);
        }
        event->accept();
        return;
    }

    const QTextBlockFormat blockFormat = block.blockFormat();
    if (m_core->isTodoBlock(block)) {
        const QRectF blockRect = viewRect(m_core->documentCursorRect(QTextCursor(block)));
        if (pos.x() <= blockRect.left() + 24.0 && pos.x() >= blockRect.left() - 24.0
            && pos.y() >= blockRect.top() && pos.y() <= blockRect.bottom()) {
            m_core->toggleTodoAtBlock(block);
            updateContentMetrics();
            markDirty();
            event->accept();
            return;
        }
    }
    Q_UNUSED(blockFormat);

    if (!m_selectedImage.isNull() && beginImageResize(pos)) {
        markDirty();
        event->accept();
        return;
    }
    const QTextCursor imageHit = imageCursorAt(pos);
    if (!imageHit.isNull()) {
        m_selectedImage = imageHit;
        m_imageCursor = imageHit;
        beginImageResize(pos);
        emit imageSelectionChanged();
        markDirty();
        event->accept();
        return;
    }
    clearImageSelection();

    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        const QString href = anchorAt(pos);
        if (!href.isEmpty()) {
            emit linkActivated(href);
            event->accept();
            return;
        }
    }

    beginTextSelection(pos, event->modifiers().testFlag(Qt::ShiftModifier));
    event->accept();
}

void NoteEditorItem::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::mouseDoubleClickEvent(event);
        return;
    }
    if (event->button() == Qt::LeftButton) {
        if (window())
            forceActiveFocus(Qt::MouseFocusReason);
        if (m_core->isReadOnly()) {
            emit editRequested();
            if (m_core->isReadOnly()) {
                event->accept();
                return;
            }
        }
        selectWordAt(event->position());
        event->accept();
        return;
    }
    QQuickItem::mouseDoubleClickEvent(event);
}

void NoteEditorItem::mouseMoveEvent(QMouseEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::mouseMoveEvent(event);
        return;
    }
    const QPointF pos = event->position();
    if (m_imageResizing && !m_selectedImage.isNull()) {
        updateImageResize(pos);
        event->accept();
        return;
    }
    if (!m_core->isReadOnly() && !m_selectedImage.isNull()) {
        if (imageResizeHandleAt(pos)) {
            setCursor(Qt::SizeFDiagCursor);
            event->accept();
            return;
        }
        if (cursor().shape() == Qt::SizeFDiagCursor)
            setCursor(Qt::IBeamCursor);
    }
    if (m_mouseSelecting) {
        updateTextSelection(pos);
        m_mouseMoved = true;
        event->accept();
        return;
    }
    QQuickItem::mouseMoveEvent(event);
}

void NoteEditorItem::mouseReleaseEvent(QMouseEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::mouseReleaseEvent(event);
        return;
    }
    if (m_imageResizing) {
        m_imageResizing = false;
        m_resizeEditStarted = false;
        updateContentMetrics();
        markDirty();
        event->accept();
        return;
    }
    if (m_mouseSelecting) {
        m_mouseSelecting = false;
        m_mouseMoved = false;
        markDirty();
        event->accept();
        return;
    }
    QQuickItem::mouseReleaseEvent(event);
}

void NoteEditorItem::wheelEvent(QWheelEvent *event)
{
    if (!event) {
        QQuickItem::wheelEvent(event);
        return;
    }
    qreal delta = 0.0;
    if (!event->pixelDelta().isNull())
        delta = event->pixelDelta().y();
    else
        delta = event->angleDelta().y() / 120.0 * 48.0;
    if (!qFuzzyIsNull(delta))
        setContentY(m_contentY - delta);
    event->accept();
}

void NoteEditorItem::dragEnterEvent(QDragEnterEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::dragEnterEvent(event);
        return;
    }
    if (m_core->canInsertMimeData(event->mimeData()) && !m_core->isReadOnly()) {
        event->acceptProposedAction();
        return;
    }
    QQuickItem::dragEnterEvent(event);
}

void NoteEditorItem::dragMoveEvent(QDragMoveEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::dragMoveEvent(event);
        return;
    }
    if (m_core->canInsertMimeData(event->mimeData()) && !m_core->isReadOnly()) {
        event->acceptProposedAction();
        return;
    }
    QQuickItem::dragMoveEvent(event);
}

void NoteEditorItem::dropEvent(QDropEvent *event)
{
    if (!event || !m_core) {
        QQuickItem::dropEvent(event);
        return;
    }
    if (!m_core->isReadOnly() && m_core->canInsertMimeData(event->mimeData())) {
        const QPointF pos = event->position();
        const QTextCursor hit = hitCursor(pos);
        QTextCursor cursor(m_core->document());
        cursor.setPosition(hit.position());
        m_core->setCursor(cursor);
        m_core->insertMimeData(event->mimeData());
        updateContentMetrics();
        markDirty();
        event->acceptProposedAction();
        return;
    }
    QQuickItem::dropEvent(event);
}
