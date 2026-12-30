#include "PrivacyContent.h"

#include <QFileInfo>

#include <algorithm>

namespace PrivacyContent {

namespace {

constexpr int kPlainChunkBytes = 256 * 1024;
constexpr int kMarkdownChunkBytes = 128 * 1024;
constexpr qint64 kMarkdownMaxExtendedChunkBytes = 8 * 1024 * 1024;
constexpr qint64 kAlignWindowBytes = 4096;
constexpr qint64 kMarkdownScanBlockBytes = 64 * 1024;

int utf8SafeEnd(const QByteArray &buffer, int end)
{
    if (end <= 0)
        return 0;
    int index = end - 1;
    while (index > 0
           && (static_cast<unsigned char>(buffer.at(index)) & 0xC0) == 0x80) {
        --index;
    }
    const unsigned char lead = static_cast<unsigned char>(buffer.at(index));
    int expected = 1;
    if ((lead & 0xE0) == 0xC0)
        expected = 2;
    else if ((lead & 0xF0) == 0xE0)
        expected = 3;
    else if ((lead & 0xF8) == 0xF0)
        expected = 4;
    if (index + expected <= end)
        return end;
    return index;
}

bool hasUtf8Bom(const QByteArray &buffer, int start, int end)
{
    return end - start >= 3
        && static_cast<unsigned char>(buffer.at(start)) == 0xEF
        && static_cast<unsigned char>(buffer.at(start + 1)) == 0xBB
        && static_cast<unsigned char>(buffer.at(start + 2)) == 0xBF;
}

QString normalizeText(QByteArray bytes, bool stripBom)
{
    QString text = QString::fromUtf8(bytes);
    if (stripBom && text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text;
}

int firstNonSpace(const QByteArray &buffer, int start, int end)
{
    while (start < end && (buffer.at(start) == ' ' || buffer.at(start) == '\t'))
        ++start;
    return start;
}

int contentEnd(const QByteArray &buffer, int start, int end)
{
    while (end > start
           && (buffer.at(end - 1) == '\n' || buffer.at(end - 1) == '\r'
               || buffer.at(end - 1) == ' ' || buffer.at(end - 1) == '\t')) {
        --end;
    }
    return end;
}

bool lineIsBlank(const QByteArray &buffer, int start, int end)
{
    for (int i = start; i < end; ++i) {
        const char character = buffer.at(i);
        if (character != ' ' && character != '\t' && character != '\r'
            && character != '\n') {
            return false;
        }
    }
    return true;
}

bool parseFenceOpen(const QByteArray &buffer, int start, int end,
                    char *marker, int *runLength)
{
    const int begin = firstNonSpace(buffer, start, end);
    if (begin >= end)
        return false;
    const char ch = buffer.at(begin);
    if (ch != '`' && ch != '~')
        return false;
    int run = 0;
    while (begin + run < end && buffer.at(begin + run) == ch)
        ++run;
    if (run < 3)
        return false;
    if (marker)
        *marker = ch;
    if (runLength)
        *runLength = run;
    return true;
}

bool isClosingFence(const QByteArray &buffer, int start, int end,
                    const MarkdownFenceState &state)
{
    if (!state.open)
        return false;
    const int begin = firstNonSpace(buffer, start, end);
    if (begin >= end || buffer.at(begin) != state.marker)
        return false;
    int run = 0;
    while (begin + run < end && buffer.at(begin + run) == state.marker)
        ++run;
    if (run < state.length)
        return false;
    for (int i = begin + run; i < end; ++i) {
        const char ch = buffer.at(i);
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n')
            return false;
    }
    return true;
}

void updateFenceState(const QByteArray &buffer, int start, int end,
                      MarkdownFenceState &state)
{
    if (!state.open) {
        char marker = 0;
        int run = 0;
        if (parseFenceOpen(buffer, start, end, &marker, &run)) {
            state.open = true;
            state.marker = marker;
            state.length = run;
        }
        return;
    }
    if (isClosingFence(buffer, start, end, state)) {
        state.open = false;
        state.marker = 0;
        state.length = 0;
    }
}

bool isMarkdownBlockStart(const QByteArray &buffer, int start, int end)
{
    const int begin = firstNonSpace(buffer, start, end);
    const int finish = contentEnd(buffer, start, end);
    if (begin >= finish)
        return false;
    const char first = buffer.at(begin);
    if (first == '#' || first == '>')
        return true;
    if (first == '`' || first == '~') {
        char marker = 0;
        int run = 0;
        return parseFenceOpen(buffer, start, end, &marker, &run);
    }
    if (first == '-' || first == '*') {
        if (begin + 1 < finish && buffer.at(begin + 1) == ' ')
            return true;
        if (finish - begin >= 3) {
            int run = 0;
            while (begin + run < finish && buffer.at(begin + run) == first)
                ++run;
            if (run >= 3) {
                int rest = begin + run;
                while (rest < finish
                       && (buffer.at(rest) == ' ' || buffer.at(rest) == '\t')) {
                    ++rest;
                }
                if (rest == finish)
                    return true;
            }
        }
        return false;
    }
    if (first == '+')
        return begin + 1 < finish && buffer.at(begin + 1) == ' ';
    if (first == '_') {
        int run = 0;
        while (begin + run < finish && buffer.at(begin + run) == '_')
            ++run;
        if (run >= 3) {
            int rest = begin + run;
            while (rest < finish && (buffer.at(rest) == ' ' || buffer.at(rest) == '\t'))
                ++rest;
            if (rest == finish)
                return true;
        }
        return false;
    }
    int digits = 0;
    while (begin + digits < finish && buffer.at(begin + digits) >= '0'
           && buffer.at(begin + digits) <= '9') {
        ++digits;
    }
    return digits > 0 && begin + digits + 1 < finish
        && (buffer.at(begin + digits) == '.' || buffer.at(begin + digits) == ')')
        && buffer.at(begin + digits + 1) == ' ';
}

// Returns a Markdown chunk cut at a top-level block boundary outside a fenced
// code block. needMore is set when the buffer should be extended before
// cutting (for example when it ends inside a long fence or paragraph).
int chooseMarkdownCut(const QByteArray &buffer, bool stripBom, bool atEof, bool *needMore)
{
    *needMore = false;
    const int size = buffer.size();
    if (size <= 0)
        return 0;
    if (atEof && size <= 16)
        return utf8SafeEnd(buffer, size);

    const int minimum = std::max(256, size / 4);
    MarkdownFenceState state;
    int lineStart = 0;
    int lastBlankBoundary = -1;
    int lastBlockBoundary = -1;
    int lastSafeLineBoundary = -1;
    int lastCompleteEnd = 0;

    for (int i = 0; i < size; ++i) {
        if (buffer.at(i) != '\n')
            continue;
        const int lineEnd = i + 1;
        int contentStart = lineStart;
        if (stripBom && lineStart == 0 && hasUtf8Bom(buffer, lineStart, lineEnd))
            contentStart += 3;
        const bool inFenceAtStart = state.open;
        updateFenceState(buffer, contentStart, lineEnd, state);
        const bool inFenceAtEnd = state.open;
        const bool blank = lineIsBlank(buffer, contentStart, lineEnd);
        if (!inFenceAtStart) {
            if (lineStart > 0 && isMarkdownBlockStart(buffer, contentStart, lineEnd))
                lastBlockBoundary = lineStart;
            if (!inFenceAtEnd && blank)
                lastBlankBoundary = lineEnd;
            if (!inFenceAtEnd)
                lastSafeLineBoundary = lineEnd;
        }
        if (inFenceAtStart && !inFenceAtEnd)
            lastBlankBoundary = lineEnd;
        lastCompleteEnd = lineEnd;
        lineStart = lineEnd;
    }

    if (lastBlankBoundary >= minimum)
        return lastBlankBoundary;
    if (lastBlockBoundary >= minimum)
        return lastBlockBoundary;
    if (atEof) {
        if (state.open) {
            const int safe = utf8SafeEnd(buffer, size);
            return safe > 0 ? safe : size;
        }
        if (lastCompleteEnd > 0)
            return lastCompleteEnd;
        const int safe = utf8SafeEnd(buffer, size);
        return safe > 0 ? safe : size;
    }
    if (size >= kMarkdownMaxExtendedChunkBytes) {
        if (lastBlankBoundary > 0)
            return lastBlankBoundary;
        if (lastBlockBoundary > 0)
            return lastBlockBoundary;
        if (lastSafeLineBoundary > 0)
            return lastSafeLineBoundary;
        const int safe = utf8SafeEnd(buffer, size);
        return safe > 0 ? safe : size;
    }
    *needMore = true;
    return 0;
}

} // namespace

bool isSupportedPath(const QString &filePath)
{
    bool ok = false;
    formatForPath(filePath, &ok);
    return ok;
}

PrivacyFormat formatForPath(const QString &filePath, bool *ok)
{
    if (ok)
        *ok = false;
    const QString suffix = QFileInfo(filePath).suffix().toLower();
    if (suffix == QLatin1String("txt")) {
        if (ok)
            *ok = true;
        return PrivacyFormat::PlainText;
    }
    if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown")) {
        if (ok)
            *ok = true;
        return PrivacyFormat::Markdown;
    }
    return PrivacyFormat::PlainText;
}

bool inspect(const QString &filePath, PrivacyFormat *format, qint64 *byteSize, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (error)
        error->clear();
    if (filePath.trimmed().isEmpty())
        return fail(QStringLiteral("未选择隐私内容文件"));
    bool supported = false;
    const PrivacyFormat detected = formatForPath(filePath, &supported);
    if (!supported)
        return fail(QStringLiteral("仅支持 .txt、.md 或 .markdown 文件"));
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile())
        return fail(QStringLiteral("隐私内容文件不存在"));
    if (!info.isReadable())
        return fail(QStringLiteral("隐私内容文件不可读"));
    if (info.size() <= 0)
        return fail(QStringLiteral("隐私内容文件为空"));
    if (format)
        *format = detected;
    if (byteSize)
        *byteSize = info.size();
    return true;
}

bool load(const QString &filePath, PrivacyFormat *format, QString *text, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (error)
        error->clear();
    PrivacyFormat detected = PrivacyFormat::PlainText;
    qint64 size = 0;
    if (!inspect(filePath, &detected, &size, error))
        return false;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("无法打开隐私内容文件"));
    const QByteArray bytes = file.readAll();
    const QString content = normalizeText(bytes, true);
    if (content.trimmed().isEmpty())
        return fail(QStringLiteral("隐私内容文件为空"));
    if (format)
        *format = detected;
    if (text)
        *text = content;
    return true;
}

ChunkReader::ChunkReader(const QString &filePath)
    : m_filePath(filePath)
    , m_markdownBoundaries{QList<qint64>{0}}
{
}

bool ChunkReader::open(PrivacyFormat *format, qint64 *byteSize, QString *error)
{
    return open(m_filePath, format, byteSize, error);
}

bool ChunkReader::open(const QString &filePath, PrivacyFormat *format, qint64 *byteSize,
                       QString *error)
{
    close();
    m_filePath = filePath;
    PrivacyFormat detected = PrivacyFormat::PlainText;
    qint64 size = 0;
    if (!inspect(m_filePath, &detected, &size, error))
        return false;
    m_file.setFileName(m_filePath);
    if (!m_file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开隐私内容文件");
        return false;
    }
    m_format = detected;
    m_byteSize = size;
    m_offset = 0;
    m_opened = true;
    m_markdownBoundaries = QList<qint64>{0};
    m_markdownScannedTo = 0;
    m_markdownFence = MarkdownFenceState();
    if (format)
        *format = m_format;
    if (byteSize)
        *byteSize = m_byteSize;
    return true;
}

void ChunkReader::close()
{
    if (m_file.isOpen())
        m_file.close();
    m_opened = false;
    m_offset = 0;
    m_markdownBoundaries.clear();
    m_markdownBoundaries.append(0);
    m_markdownScannedTo = 0;
    m_markdownFence = MarkdownFenceState();
}

int ChunkReader::chunkLimit() const
{
    return m_format == PrivacyFormat::Markdown ? kMarkdownChunkBytes : kPlainChunkBytes;
}

int ChunkReader::chooseForwardCut(const QByteArray &buffer) const
{
    const int size = buffer.size();
    if (size <= 0)
        return 0;
    if (size <= 16)
        return utf8SafeEnd(buffer, size);
    const int minimum = size / 4;
    for (int i = size - 1; i >= minimum; --i) {
        if (buffer.at(i) == '\n')
            return i + 1;
    }
    const int safe = utf8SafeEnd(buffer, size);
    return safe > 0 ? safe : size;
}

qint64 ChunkReader::alignLineStart(qint64 offset, bool preferBlankLine)
{
    if (offset <= 0)
        return 0;
    qint64 clamped = std::clamp<qint64>(offset, 0, m_byteSize);
    if (clamped == 0 || clamped >= m_byteSize)
        return clamped;
    const qint64 windowStart = std::max<qint64>(0, clamped - kAlignWindowBytes);
    QByteArray window;
    if (!readRange(windowStart, clamped, &window, nullptr) || window.isEmpty())
        return clamped;
    if (preferBlankLine) {
        for (int i = window.size() - 1; i >= 1; --i) {
            if (window.at(i) != '\n')
                continue;
            if (window.at(i - 1) == '\n')
                return windowStart + i + 1;
            if (i >= 2 && window.at(i - 1) == '\r' && window.at(i - 2) == '\n')
                return windowStart + i + 1;
        }
    }
    for (int i = window.size() - 1; i >= 0; --i) {
        if (window.at(i) == '\n')
            return windowStart + i + 1;
    }
    qint64 safe = windowStart + utf8SafeEnd(window, window.size());
    if (safe <= 0)
        safe = clamped;
    if (safe > 0 && safe < m_byteSize) {
        QByteArray around;
        if (readRange(safe - 1, std::min<qint64>(m_byteSize, safe + 1), &around, nullptr)
            && around.size() >= 2 && around.at(0) == '\r' && around.at(1) == '\n') {
            safe -= 1;
        }
    }
    return std::clamp<qint64>(safe, 0, clamped);
}

void ChunkReader::addMarkdownBoundary(qint64 offset)
{
    if (offset < 0 || offset > m_byteSize)
        return;
    if (m_markdownBoundaries.isEmpty()) {
        m_markdownBoundaries.append(offset);
        return;
    }
    if (offset > m_markdownBoundaries.last()) {
        m_markdownBoundaries.append(offset);
        return;
    }
    const auto it = std::lower_bound(m_markdownBoundaries.begin(),
                                     m_markdownBoundaries.end(), offset);
    if (it == m_markdownBoundaries.end() || *it != offset)
        m_markdownBoundaries.insert(it, offset);
}

bool ChunkReader::scanMarkdownBoundariesUpTo(qint64 target, QString *error)
{
    target = std::clamp<qint64>(target, 0, m_byteSize);
    if (target <= m_markdownScannedTo)
        return true;
    qint64 readPos = m_markdownScannedTo;
    QByteArray pending;
    qint64 pendingAbs = readPos;
    while (readPos < target) {
        const qint64 step = std::min<qint64>(kMarkdownScanBlockBytes, target - readPos);
        QByteArray part;
        if (!readRange(readPos, readPos + step, &part, error))
            return false;
        readPos += step;
        pending += part;
        int lineStart = 0;
        for (int i = 0; i < pending.size(); ++i) {
            if (pending.at(i) != '\n')
                continue;
            const int lineEnd = i + 1;
            const qint64 lineStartAbs = pendingAbs + lineStart;
            const qint64 lineEndAbs = pendingAbs + lineEnd;
            int contentStart = lineStart;
            if (lineStartAbs == 0 && hasUtf8Bom(pending, lineStart, lineEnd))
                contentStart += 3;
            const bool inFenceAtStart = m_markdownFence.open;
            updateFenceState(pending, contentStart, lineEnd, m_markdownFence);
            const bool inFenceAtEnd = m_markdownFence.open;
            const bool blank = lineIsBlank(pending, contentStart, lineEnd);
            if (!inFenceAtStart) {
                if (lineStartAbs > 0
                    && isMarkdownBlockStart(pending, contentStart, lineEnd)) {
                    addMarkdownBoundary(lineStartAbs);
                }
                if (!inFenceAtEnd && blank)
                    addMarkdownBoundary(lineEndAbs);
            }
            if (inFenceAtStart && !inFenceAtEnd)
                addMarkdownBoundary(lineEndAbs);
            lineStart = lineEnd;
        }
        if (lineStart > 0) {
            pending.remove(0, lineStart);
            pendingAbs += lineStart;
        }
    }
    // Leave a trailing partial line for the next call; it will be re-read.
    m_markdownScannedTo = pendingAbs;
    return true;
}

bool ChunkReader::readRange(qint64 start, qint64 end, QByteArray *bytes, QString *error)
{
    if (!m_opened) {
        if (error)
            *error = QStringLiteral("隐私内容文件未打开");
        return false;
    }
    if (start < 0 || end < start || end > m_byteSize) {
        if (error)
            *error = QStringLiteral("隐私内容读取范围无效");
        return false;
    }
    if (bytes)
        bytes->clear();
    if (end == start)
        return true;
    if (!m_file.seek(start)) {
        if (error)
            *error = QStringLiteral("无法定位隐私内容文件");
        return false;
    }
    const qint64 length = end - start;
    QByteArray data = m_file.read(length);
    if (data.size() != length) {
        if (error)
            *error = QStringLiteral("读取隐私内容文件失败");
        return false;
    }
    if (bytes)
        *bytes = data;
    return true;
}

bool ChunkReader::seekAligned(qint64 offset, QString *error)
{
    if (error)
        error->clear();
    const qint64 clamped = std::clamp<qint64>(offset, 0, m_byteSize);
    if (m_format == PrivacyFormat::Markdown) {
        if (!scanMarkdownBoundariesUpTo(clamped, error))
            return false;
        const auto it = std::upper_bound(m_markdownBoundaries.cbegin(),
                                         m_markdownBoundaries.cend(), clamped);
        if (it == m_markdownBoundaries.cbegin())
            m_offset = 0;
        else
            m_offset = *(it - 1);
    } else {
        m_offset = alignLineStart(clamped, false);
    }
    if (m_offset > m_byteSize)
        m_offset = m_byteSize;
    return true;
}

bool ChunkReader::readChunk(QString *text, qint64 *consumedBytes, bool *eof, QString *error)
{
    if (error)
        error->clear();
    if (text)
        text->clear();
    if (consumedBytes)
        *consumedBytes = 0;
    if (eof)
        *eof = false;
    if (!m_opened) {
        if (error)
            *error = QStringLiteral("隐私内容文件未打开");
        return false;
    }
    if (m_offset >= m_byteSize) {
        if (eof)
            *eof = true;
        return true;
    }
    const qint64 startOffset = m_offset;
    QByteArray buffer;
    int cut = 0;
    if (m_format == PrivacyFormat::Markdown) {
        qint64 readEnd = m_offset;
        while (true) {
            const qint64 remaining = m_byteSize - readEnd;
            if (remaining <= 0) {
                cut = chooseMarkdownCut(buffer, startOffset == 0, true, nullptr);
                break;
            }
            const qint64 step = std::min<qint64>(remaining, kMarkdownChunkBytes);
            QByteArray part;
            if (!readRange(readEnd, readEnd + step, &part, error))
                return false;
            buffer += part;
            readEnd += step;
            const bool atEof = readEnd >= m_byteSize;
            bool needMore = false;
            cut = chooseMarkdownCut(buffer, startOffset == 0, atEof, &needMore);
            if (!needMore && cut > 0)
                break;
            if (buffer.size() >= kMarkdownMaxExtendedChunkBytes) {
                cut = chooseMarkdownCut(buffer, startOffset == 0, true, nullptr);
                break;
            }
        }
        if (cut <= 0) {
            if (error)
                *error = QStringLiteral("无法切分隐私内容");
            return false;
        }
        addMarkdownBoundary(startOffset);
    } else {
        const qint64 remaining = m_byteSize - m_offset;
        const int toRead = static_cast<int>(std::min<qint64>(remaining, chunkLimit()));
        if (!readRange(m_offset, m_offset + toRead, &buffer, error))
            return false;
        cut = chooseForwardCut(buffer);
        if (cut <= 0) {
            if (error)
                *error = QStringLiteral("无法切分隐私内容");
            return false;
        }
    }
    const QString decoded = normalizeText(buffer.left(cut), startOffset == 0);
    m_offset = startOffset + cut;
    if (m_format == PrivacyFormat::Markdown && m_offset < m_byteSize)
        addMarkdownBoundary(m_offset);
    if (text)
        *text = decoded;
    if (consumedBytes)
        *consumedBytes = cut;
    if (eof)
        *eof = (m_offset >= m_byteSize);
    return true;
}

bool ChunkReader::readChunkBefore(qint64 endOffset, QString *text, qint64 *startOffset,
                                  qint64 *consumedBytes, QString *error)
{
    if (error)
        error->clear();
    if (text)
        text->clear();
    if (startOffset)
        *startOffset = 0;
    if (consumedBytes)
        *consumedBytes = 0;
    if (!m_opened) {
        if (error)
            *error = QStringLiteral("隐私内容文件未打开");
        return false;
    }
    const qint64 end = std::clamp<qint64>(endOffset, 0, m_byteSize);
    if (end <= 0)
        return true;
    const qint64 desiredStart = std::max<qint64>(0, end - chunkLimit());
    qint64 start = 0;
    if (m_format == PrivacyFormat::Markdown) {
        if (!scanMarkdownBoundariesUpTo(end, error))
            return false;
        const auto it = std::upper_bound(m_markdownBoundaries.cbegin(),
                                         m_markdownBoundaries.cend(), desiredStart);
        if (it != m_markdownBoundaries.cbegin())
            start = *(it - 1);
        else
            start = 0;
        if (start >= end) {
            const auto beforeEnd = std::lower_bound(m_markdownBoundaries.cbegin(),
                                                    m_markdownBoundaries.cend(), end);
            if (beforeEnd != m_markdownBoundaries.cbegin())
                start = *(beforeEnd - 1);
            else
                start = desiredStart;
        }
    } else {
        start = alignLineStart(desiredStart, false);
        if (start >= end)
            start = desiredStart;
    }
    if (start >= end)
        start = std::max<qint64>(0, end - chunkLimit());
    QByteArray buffer;
    if (!readRange(start, end, &buffer, error))
        return false;
    if (m_format == PrivacyFormat::Markdown)
        addMarkdownBoundary(start);
    const QString decoded = normalizeText(buffer, start == 0);
    if (startOffset)
        *startOffset = start;
    if (consumedBytes)
        *consumedBytes = end - start;
    if (text)
        *text = decoded;
    return true;
}

} // namespace PrivacyContent
