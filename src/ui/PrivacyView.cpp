#include "PrivacyView.h"

#include <QAbstractTextDocumentLayout>
#include <QFont>
#include <QPalette>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>

#include <algorithm>

PrivacyView::PrivacyView(QWidget *parent)
    : QTextBrowser(parent)
{
    setObjectName(QStringLiteral("privacyView"));
    setFrameShape(QFrame::NoFrame);
    setReadOnly(true);
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setContextMenuPolicy(Qt::NoContextMenu);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    setContentsMargins(0, 0, 0, 0);
    setViewportMargins(0, 0, 0, 0);
    document()->setDocumentMargin(0);
    viewport()->setAutoFillBackground(false);

    m_progressTimer.setSingleShot(true);
    m_progressTimer.setInterval(200);
    connect(&m_progressTimer, &QTimer::timeout, this, [this] {
        emit progressChanged(progress());
    });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
        handleScroll();
    });
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int) {
        if (m_mode == ContentMode::Chunked && !m_restoring)
            handleScroll();
    });
}

void PrivacyView::setContent(const QString &text, PrivacyFormat format)
{
    m_mode = ContentMode::Full;
    m_chunkReader.close();
    m_chunks.clear();
    m_totalBytes = 0;
    m_chunkEof = false;
    m_chunkLoading = false;
    m_progressTimer.stop();
    m_restoring = true;
    // Callers restore a target via setProgress() right after replacing content.
    m_pendingProgress = 0.0;
    if (format == PrivacyFormat::Markdown) {
        document()->setMarkdown(text, QTextDocument::MarkdownDialectGitHub);
    } else {
        setPlainText(text);
    }
    verticalScrollBar()->setValue(0);
    m_restoring = false;
    QTimer::singleShot(0, this, &PrivacyView::applyPendingProgress);
}

bool PrivacyView::setChunkedFile(const QString &filePath, double progress, QString *error)
{
    PrivacyFormat format = PrivacyFormat::PlainText;
    qint64 byteSize = 0;
    if (!m_chunkReader.open(filePath, &format, &byteSize, error))
        return false;
    m_mode = ContentMode::Chunked;
    m_progressTimer.stop();
    m_restoring = true;
    m_pendingProgress = qBound(0.0, progress, 1.0);
    m_chunkFormat = format;
    m_totalBytes = byteSize;
    m_chunkEof = false;
    m_chunkLoading = false;
    m_chunks.clear();
    clear();
    document()->setDocumentMargin(0);

    const qint64 targetByte = qBound<qint64>(
        0, qRound64(m_pendingProgress * static_cast<double>(m_totalBytes)),
        std::max<qint64>(0, m_totalBytes - 1));
    m_chunkReader.seekAligned(m_pendingProgress > 0.0 ? targetByte : 0);
    QString chunkError;
    if (!loadNextChunk(&chunkError)) {
        m_restoring = false;
        m_mode = ContentMode::Full;
        m_chunkReader.close();
        m_chunks.clear();
        if (error)
            *error = chunkError;
        return false;
    }
    // When resuming inside a long Markdown block the aligned start can be more
    // than one chunk before the target; keep loading until the target is loaded.
    while (m_pendingProgress > 0.0 && !m_chunkEof && !m_chunks.isEmpty()
           && m_chunks.last().fileEnd < targetByte + 1) {
        QString moreError;
        if (!loadNextChunk(&moreError)) {
            m_restoring = false;
            m_mode = ContentMode::Full;
            m_chunkReader.close();
            m_chunks.clear();
            if (error)
                *error = moreError;
            return false;
        }
    }
    // Keep a previous chunk available above a resumed position so scrolling
    // back does not immediately hit the start of the loaded range.
    if (!m_chunks.isEmpty() && m_chunks.first().fileStart > 0)
        prependPreviousChunk();

    m_restoring = false;
    restoreChunkedProgress();
    QTimer::singleShot(0, this, &PrivacyView::restoreChunkedProgress);
    return true;
}

void PrivacyView::setProgress(double progress)
{
    m_pendingProgress = qBound(0.0, progress, 1.0);
    if (m_mode == ContentMode::Chunked) {
        restoreChunkedProgress();
        QTimer::singleShot(0, this, &PrivacyView::restoreChunkedProgress);
        return;
    }
    applyPendingProgress();
    QTimer::singleShot(0, this, &PrivacyView::applyPendingProgress);
}

void PrivacyView::applyPendingProgress()
{
    if (m_mode != ContentMode::Full)
        return;
    QScrollBar *bar = verticalScrollBar();
    const int maximum = bar->maximum();
    if (maximum <= 0) {
        m_restoring = true;
        bar->setValue(0);
        m_restoring = false;
        return;
    }
    m_restoring = true;
    bar->setValue(qRound(m_pendingProgress * maximum));
    m_restoring = false;
}

void PrivacyView::scrollToDocumentPosition(int position)
{
    QTextDocument *doc = document();
    if (!doc)
        return;
    const int bounded = std::clamp(position, 0, std::max(0, doc->characterCount() - 1));
    const QTextBlock block = doc->findBlock(bounded);
    if (!block.isValid())
        return;
    const QRectF rect = doc->documentLayout()->blockBoundingRect(block);
    QScrollBar *bar = verticalScrollBar();
    const int value = qRound(rect.top());
    bar->setValue(std::clamp(value, bar->minimum(), bar->maximum()));
}

void PrivacyView::restoreChunkedProgress()
{
    if (m_mode != ContentMode::Chunked || m_chunks.isEmpty() || m_totalBytes <= 0)
        return;
    m_restoring = true;
    const qint64 targetByte = qBound<qint64>(
        0, qRound64(m_pendingProgress * static_cast<double>(m_totalBytes)),
        std::max<qint64>(0, m_totalBytes - 1));
    int targetPos = m_chunks.first().docStart;
    for (const ChunkInfo &info : m_chunks) {
        if (targetByte < info.fileStart || targetByte > info.fileEnd)
            continue;
        const double fraction = info.fileEnd > info.fileStart
            ? static_cast<double>(targetByte - info.fileStart)
                / static_cast<double>(info.fileEnd - info.fileStart)
            : 0.0;
        targetPos = info.docStart
            + qRound(fraction * static_cast<double>(std::max(0, info.docEnd - info.docStart)));
        break;
    }
    scrollToDocumentPosition(targetPos);
    m_restoring = false;
}

bool PrivacyView::loadNextChunk(QString *error)
{
    if (m_mode != ContentMode::Chunked || m_chunkEof)
        return true;
    const qint64 startOffset = m_chunkReader.position();
    QString text;
    qint64 consumed = 0;
    bool eof = false;
    QString readError;
    if (!m_chunkReader.readChunk(&text, &consumed, &eof, &readError)) {
        if (error)
            *error = readError;
        return false;
    }
    if (consumed <= 0) {
        m_chunkEof = true;
        return true;
    }
    const bool wasRestoring = m_restoring;
    m_restoring = true;
    QTextCursor cursor(document());
    cursor.movePosition(QTextCursor::End);
    const int docStart = cursor.position();
    if (m_chunkFormat == PrivacyFormat::Markdown) {
        cursor.insertMarkdown(text, QTextDocument::MarkdownDialectGitHub);
    } else {
        cursor.insertText(text);
    }
    const int docEnd = cursor.position();
    m_chunks.append({startOffset, startOffset + consumed, docStart, docEnd});
    m_chunkEof = eof;
    m_restoring = wasRestoring;
    return true;
}

bool PrivacyView::prependPreviousChunk()
{
    if (m_mode != ContentMode::Chunked || m_chunks.isEmpty()
        || m_chunks.first().fileStart <= 0) {
        return false;
    }
    const qint64 endOffset = m_chunks.first().fileStart;
    QString text;
    qint64 startOffset = 0;
    qint64 consumed = 0;
    if (!m_chunkReader.readChunkBefore(endOffset, &text, &startOffset, &consumed, nullptr)
        || consumed <= 0) {
        return false;
    }
    const bool wasRestoring = m_restoring;
    m_restoring = true;
    QTextCursor cursor(document());
    cursor.setPosition(0);
    const int oldTopPos = cursorForPosition(QPoint(0, 0)).position();
    if (m_chunkFormat == PrivacyFormat::Markdown) {
        cursor.insertMarkdown(text, QTextDocument::MarkdownDialectGitHub);
    } else {
        cursor.insertText(text);
    }
    const int inserted = std::max(0, cursor.position());
    for (ChunkInfo &info : m_chunks) {
        info.docStart += inserted;
        info.docEnd += inserted;
    }
    m_chunks.prepend({startOffset, startOffset + consumed, 0, inserted});
    m_restoring = wasRestoring;
    if (!wasRestoring) {
        m_restoring = true;
        scrollToDocumentPosition(oldTopPos + inserted);
        m_restoring = false;
    }
    return true;
}

double PrivacyView::computeChunkedProgress() const
{
    if (m_mode != ContentMode::Chunked || m_chunks.isEmpty() || m_totalBytes <= 0)
        return qBound(0.0, m_pendingProgress, 1.0);
    const QScrollBar *bar = verticalScrollBar();
    if (bar->maximum() <= 0)
        return qBound(0.0, m_pendingProgress, 1.0);
    const int topPos = cursorForPosition(QPoint(0, 0)).position();
    for (const ChunkInfo &info : m_chunks) {
        if (topPos < info.docStart || topPos > info.docEnd)
            continue;
        const double fraction = info.docEnd > info.docStart
            ? static_cast<double>(topPos - info.docStart)
                / static_cast<double>(info.docEnd - info.docStart)
            : 0.0;
        const double fileOffset = static_cast<double>(info.fileStart)
            + fraction * static_cast<double>(info.fileEnd - info.fileStart);
        return qBound(0.0, fileOffset / static_cast<double>(m_totalBytes), 1.0);
    }
    if (topPos < m_chunks.first().docStart)
        return qBound(0.0, static_cast<double>(m_chunks.first().fileStart)
                               / static_cast<double>(m_totalBytes), 1.0);
    return qBound(0.0, static_cast<double>(m_chunks.last().fileEnd)
                           / static_cast<double>(m_totalBytes), 1.0);
}

void PrivacyView::handleScroll()
{
    if (m_restoring)
        return;
    m_pendingProgress = progress();
    m_progressTimer.start();
    if (m_mode != ContentMode::Chunked || m_chunkLoading)
        return;
    QScrollBar *bar = verticalScrollBar();
    const int viewportHeight = viewport() ? viewport()->height() : height();
    if (!m_chunkEof && bar->maximum() > 0
        && bar->maximum() - bar->value() <= std::max(1, viewportHeight * 2)) {
        m_chunkLoading = true;
        loadNextChunk(nullptr);
        m_chunkLoading = false;
    }
    if (!m_chunks.isEmpty() && bar->value() <= bar->minimum()
        && m_chunks.first().fileStart > 0) {
        m_chunkLoading = true;
        prependPreviousChunk();
        m_chunkLoading = false;
    }
}

double PrivacyView::progress() const
{
    if (m_mode == ContentMode::Chunked)
        return computeChunkedProgress();
    const QScrollBar *bar = verticalScrollBar();
    const int maximum = bar->maximum();
    if (maximum <= 0) {
        // Content fits on screen (for example after a resize). Keep the saved
        // target instead of resetting reading progress to the top.
        return qBound(0.0, m_pendingProgress, 1.0);
    }
    return qBound(0.0, static_cast<double>(bar->value()) / maximum, 1.0);
}

void PrivacyView::flushProgress()
{
    const bool hadPending = m_progressTimer.isActive();
    if (m_progressTimer.isActive())
        m_progressTimer.stop();
    if (hadPending)
        emit progressChanged(progress());
}

void PrivacyView::applyNoteStyle(const Theme::NotePalette &notePalette, const QFont &font)
{
    setFont(font);
    document()->setDefaultFont(font);
    setStyleSheet(QStringLiteral(
        "QTextBrowser { background: transparent; border: none; padding: 0; color: %1; }"
        "QScrollBar:vertical { width: 8px; background: transparent; margin: 2px 0; }"
        "QScrollBar::handle:vertical { background: rgba(0,0,0,0.16); border-radius: 3px; "
        "min-height: 24px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }")
                      .arg(notePalette.ink.name(QColor::HexRgb)));
    QPalette pal = palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Text, notePalette.ink);
    pal.setColor(QPalette::Link, notePalette.link);
    pal.setColor(QPalette::Highlight, notePalette.selection);
    pal.setColor(QPalette::HighlightedText, notePalette.selectionText);
    setPalette(pal);
    viewport()->setAutoFillBackground(false);
    document()->setDefaultStyleSheet(QStringLiteral(
        "body { color: %1; } a { color: %2; }")
                                         .arg(notePalette.ink.name(QColor::HexRgb),
                                              notePalette.link.name(QColor::HexRgb)));
}
