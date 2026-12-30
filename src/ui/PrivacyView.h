#pragma once

#include "Theme.h"
#include "model/PrivacyContent.h"

#include <QList>
#include <QTextBrowser>
#include <QTimer>

/**
 * @brief Read-only viewer used to display boss-key privacy content in a note.
 */
class PrivacyView : public QTextBrowser
{
    Q_OBJECT
public:
    /**
     * @brief Creates an empty read-only privacy viewer.
     */
    explicit PrivacyView(QWidget *parent = nullptr);

    /**
     * @brief Replaces the displayed text or Markdown and schedules progress restore.
     */
    void setContent(const QString &text, PrivacyFormat format);

    /**
     * @brief Opens a large file and incrementally renders chunks around progress.
     * @param filePath Source .txt / .md / .markdown file.
     * @param progress Normalized reading progress to restore.
     * @param error Optional output with the failure reason.
     * @return true when the chunked source opened and the first chunk loaded.
     */
    bool setChunkedFile(const QString &filePath, double progress, QString *error = nullptr);

    /**
     * @brief Sets the normalized scroll target in [0, 1].
     */
    void setProgress(double progress);

    /**
     * @brief Returns the current normalized scroll/reading position in [0, 1].
     */
    double progress() const;

    /**
     * @brief Emits any pending debounced progress update immediately.
     */
    void flushProgress();

    /**
     * @brief Applies the owning note's palette and body font.
     */
    void applyNoteStyle(const Theme::NotePalette &notePalette, const QFont &font);

signals:
    /**
     * @brief Emitted after scrolling settles with the normalized progress.
     */
    void progressChanged(double progress);

private:
    enum class ContentMode {
        Full,
        Chunked,
    };

    struct ChunkInfo
    {
        qint64 fileStart = 0;
        qint64 fileEnd = 0;
        int docStart = 0;
        int docEnd = 0;
    };

    void applyPendingProgress();
    void restoreChunkedProgress();
    bool loadNextChunk(QString *error = nullptr);
    bool prependPreviousChunk();
    void scrollToDocumentPosition(int position);
    double computeChunkedProgress() const;
    void handleScroll();

    ContentMode m_mode = ContentMode::Full;
    QTimer m_progressTimer;
    double m_pendingProgress = 0.0;
    bool m_restoring = false;

    PrivacyContent::ChunkReader m_chunkReader;
    PrivacyFormat m_chunkFormat = PrivacyFormat::PlainText;
    qint64 m_totalBytes = 0;
    bool m_chunkEof = false;
    bool m_chunkLoading = false;
    QList<ChunkInfo> m_chunks;
};
