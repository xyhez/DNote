#pragma once

#include <QFile>
#include <QKeySequence>
#include <QList>
#include <QMetaType>
#include <QString>

/**
 * @brief One boss-key privacy content binding.
 */
struct PrivacyEntry
{
    QString id;              ///< Stable identifier used for shortcut and progress lookup.
    QString filePath;        ///< Local .txt / .md / .markdown file.
    QKeySequence shortcut;   ///< Global hold-to-show shortcut.
    double progress = 0.0;   ///< Normalized scroll position in [0, 1].
};

Q_DECLARE_METATYPE(PrivacyEntry)

/**
 * @brief Markup format of a privacy content file.
 */
enum class PrivacyFormat {
    PlainText,
    Markdown,
};

/**
 * @brief Validates and loads local privacy content files.
 */
namespace PrivacyContent {

/**
 * @brief Files at or below this size are rendered in one pass; larger files
 *        are loaded in chunks by the privacy viewer.
 */
constexpr qint64 InlineLimitBytes = 512 * 1024;

/**
 * @brief Returns whether filePath has a supported privacy content extension.
 */
bool isSupportedPath(const QString &filePath);

/**
 * @brief Maps a supported file extension to its display format.
 * @param ok Optional output set to false for unsupported extensions.
 */
PrivacyFormat formatForPath(const QString &filePath, bool *ok = nullptr);

/**
 * @brief Validates one file and returns its format and byte size without reading it fully.
 */
bool inspect(const QString &filePath, PrivacyFormat *format, qint64 *byteSize,
             QString *error = nullptr);

/**
 * @brief Reads one small privacy content file as UTF-8 text.
 * @param filePath Source file.
 * @param format Receives the detected format on success.
 * @param text Receives the file text on success.
 * @param error Optional output with the failure reason.
 * @return true when the file is a readable, non-empty supported text/markdown file.
 */
bool load(const QString &filePath, PrivacyFormat *format, QString *text,
          QString *error = nullptr);

/**
 * @brief Fenced-code state used while scanning Markdown chunk boundaries.
 */
struct MarkdownFenceState
{
    bool open = false;
    char marker = 0;
    int length = 0;
};

/**
 * @brief Sequential chunk reader for large .txt / .markdown privacy files.
 *
 * Chunks are split on line/blank-line boundaries when possible and always on
 * valid UTF-8 boundaries, so the viewer can append them incrementally.
 */
class ChunkReader
{
public:
    explicit ChunkReader(const QString &filePath = QString());

    /**
     * @brief Opens a supported readable file and records its format and size.
     */
    bool open(PrivacyFormat *format, qint64 *byteSize, QString *error = nullptr);

    /**
     * @brief Opens filePath and records its format and size.
     */
    bool open(const QString &filePath, PrivacyFormat *format, qint64 *byteSize,
              QString *error = nullptr);

    /**
     * @brief Closes the underlying file.
     */
    void close();

    /**
     * @brief Moves the forward reader near offset, aligned back to a line boundary.
     */
    bool seekAligned(qint64 offset, QString *error = nullptr);

    /**
     * @brief Reads the next forward chunk and advances the current position.
     * @param text Receives decoded normalized text.
     * @param consumedBytes Receives bytes consumed from the file.
     * @param eof Receives whether the position reached the end of file.
     */
    bool readChunk(QString *text, qint64 *consumedBytes, bool *eof,
                   QString *error = nullptr);

    /**
     * @brief Reads one chunk ending exactly at endOffset, used to prepend text.
     * @param startOffset Receives the absolute file offset where the chunk starts.
     * @param consumedBytes Receives bytes between startOffset and endOffset.
     */
    bool readChunkBefore(qint64 endOffset, QString *text, qint64 *startOffset,
                         qint64 *consumedBytes, QString *error = nullptr);

    PrivacyFormat format() const { return m_format; }
    qint64 byteSize() const { return m_byteSize; }
    qint64 position() const { return m_offset; }

private:
    bool readRange(qint64 start, qint64 end, QByteArray *bytes, QString *error);
    int chunkLimit() const;
    int chooseForwardCut(const QByteArray &buffer) const;
    qint64 alignLineStart(qint64 offset, bool preferBlankLine);
    bool scanMarkdownBoundariesUpTo(qint64 target, QString *error);
    void addMarkdownBoundary(qint64 offset);

    QString m_filePath;
    QFile m_file;
    PrivacyFormat m_format = PrivacyFormat::PlainText;
    qint64 m_byteSize = 0;
    qint64 m_offset = 0;
    bool m_opened = false;
    QList<qint64> m_markdownBoundaries;
    qint64 m_markdownScannedTo = 0;
    MarkdownFenceState m_markdownFence;
};

} // namespace PrivacyContent
