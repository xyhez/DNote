#include <QtTest>

#include "EditorToolBar.h"
#include "NoteEditor.h"
#include "NoteManager.h"
#include "NoteStore.h"
#include "NoteTopBar.h"
#include "NoteWindow.h"
#include "PreferencesWindow.h"
#include "PrivacyView.h"
#include "Settings.h"
#include "Theme.h"
#include "model/PrivacyContent.h"

#include <QApplication>
#include <QFile>
#include <QKeySequenceEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>

namespace {

QString writeFile(const QString &directory, const QString &name, const QByteArray &data)
{
    const QString path = directory + QLatin1Char('/') + name;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QString();
    file.write(data);
    file.close();
    return path;
}

NoteWindow *visibleWindowFor(const QString &id)
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto *window = qobject_cast<NoteWindow *>(widget)) {
            if (window->isVisible() && window->note().id == id)
                return window;
        }
    }
    return nullptr;
}

PreferencesWindow *visiblePreferences()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto *preferences = qobject_cast<PreferencesWindow *>(widget)) {
            if (preferences->isVisible())
                return preferences;
        }
    }
    return nullptr;
}

QString longText(int lines)
{
    QString text;
    for (int i = 0; i < lines; ++i)
        text += QStringLiteral("行 %1：这是一段用于验证隐私内容滚动的较长文本。\n").arg(i);
    return text;
}

} // namespace

class TestPrivacy : public QObject
{
    Q_OBJECT
private slots:
    void privacyContentLoadsTxtAndMarkdown()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        const QString txtPath = writeFile(directory.path(), QStringLiteral("secret.txt"),
                                          QByteArray("\xEF\xBB\xBFhello privacy\nsecond line"));
        QVERIFY(!txtPath.isEmpty());
        PrivacyFormat format = PrivacyFormat::Markdown;
        QString text;
        QString error;
        QVERIFY2(PrivacyContent::load(txtPath, &format, &text, &error), qPrintable(error));
        QCOMPARE(format, PrivacyFormat::PlainText);
        QCOMPARE(text, QStringLiteral("hello privacy\nsecond line"));

        const QString mdPath = writeFile(directory.path(), QStringLiteral("secret.md"),
                                         QByteArray("# 标题\n\n- 条目一\n- 条目二\n"));
        QVERIFY(PrivacyContent::load(mdPath, &format, &text, &error));
        QCOMPARE(format, PrivacyFormat::Markdown);
        QVERIFY(text.contains(QStringLiteral("# 标题")));

        const QString markdownPath = writeFile(directory.path(), QStringLiteral("note.MARKDOWN"),
                                               QByteArray("**bold**"));
        QVERIFY(PrivacyContent::load(markdownPath, &format, &text, &error));
        QCOMPARE(format, PrivacyFormat::Markdown);

        const QString jsonPath = writeFile(directory.path(), QStringLiteral("secret.json"),
                                           QByteArray("{}"));
        QVERIFY(!PrivacyContent::isSupportedPath(jsonPath));
        QVERIFY(!PrivacyContent::load(jsonPath, &format, &text, &error));
        QVERIFY(!error.isEmpty());

        error.clear();
        QVERIFY(!PrivacyContent::load(directory.path() + QStringLiteral("/missing.txt"),
                                      &format, &text, &error));
        QVERIFY(!error.isEmpty());

        const QString emptyPath = writeFile(directory.path(), QStringLiteral("empty.md"),
                                            QByteArray("  \n\t"));
        QVERIFY(!PrivacyContent::load(emptyPath, &format, &text, &error));
        QVERIFY(!error.isEmpty());
    }

    void settingsPrivacyEntriesRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/DNote.conf");
        Settings settings(path);
        QVERIFY(settings.privacyEntries().isEmpty());

        PrivacyEntry first;
        first.id = QStringLiteral("entry-1");
        first.filePath = QStringLiteral("/tmp/first.md");
        first.shortcut = QKeySequence(QStringLiteral("Ctrl+Alt+7"));
        first.progress = 0.35;
        PrivacyEntry second;
        second.id = QStringLiteral("entry-2");
        second.filePath = QStringLiteral("/tmp/second.txt");
        second.shortcut = QKeySequence(QStringLiteral("Ctrl+Alt+8"));
        second.progress = 0.0;
        settings.setPrivacyEntries({first, second});

        Settings reloaded(path);
        QList<PrivacyEntry> entries = reloaded.privacyEntries();
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries.at(0).id, first.id);
        QCOMPARE(entries.at(0).filePath, first.filePath);
        QCOMPARE(entries.at(0).shortcut, first.shortcut);
        QVERIFY(qAbs(entries.at(0).progress - 0.35) < 1e-6);

        reloaded.setPrivacyProgress(QStringLiteral("entry-2"), 1.5);
        entries = Settings(path).privacyEntries();
        QCOMPARE(entries.size(), 2);
        QVERIFY(qAbs(entries.at(0).progress - 0.35) < 1e-6);
        QVERIFY(qAbs(entries.at(1).progress - 1.0) < 1e-6);

        reloaded.setPrivacyProgress(QStringLiteral("missing"), 0.5);
        QCOMPARE(Settings(path).privacyEntries().size(), 2);

        reloaded.restoreShortcutDefaults();
        QCOMPARE(Settings(path).privacyEntries().size(), 2);

        // Corrupt JSON must fail closed instead of crashing or dropping shortcuts.
        QSettings raw(path, QSettings::IniFormat);
        raw.setValue(QStringLiteral("privacy/entries"), QStringLiteral("{not-json"));
        raw.sync();
        QVERIFY(Settings(path).privacyEntries().isEmpty());
    }

    void privacyViewRendersAndRestoresProgress()
    {
        PrivacyView view;
        view.resize(420, 240);
        view.applyNoteStyle(Theme::notePalette(NoteColor::Yellow), Theme::editorFont(11));
        view.show();
        view.setContent(longText(220), PrivacyFormat::PlainText);
        QCoreApplication::processEvents();
        QVERIFY(view.isReadOnly());
        QVERIFY(!view.openLinks());
        QVERIFY(view.verticalScrollBar()->maximum() > 100);

        QSignalSpy progressSpy(&view, &PrivacyView::progressChanged);
        view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum() / 2);
        view.flushProgress();
        QVERIFY(progressSpy.count() >= 1);
        QVERIFY(qAbs(view.progress() - 0.5) < 0.05);

        const double saved = view.progress();
        view.setContent(longText(220), PrivacyFormat::PlainText);
        QCoreApplication::processEvents();
        view.setProgress(saved);
        QCoreApplication::processEvents();
        QVERIFY(qAbs(view.progress() - saved) < 0.08);

        view.setProgress(5.0);
        QCoreApplication::processEvents();
        QVERIFY(view.progress() <= 1.0);

        view.setContent(QStringLiteral("# 标题\n\n**加粗** 与 *斜体*\n\n- 条目"),
                        PrivacyFormat::Markdown);
        QCoreApplication::processEvents();
        const QString rendered = view.toPlainText();
        QVERIFY(rendered.contains(QStringLiteral("标题")));
        QVERIFY(rendered.contains(QStringLiteral("加粗")));
        QVERIFY(rendered.contains(QStringLiteral("条目")));
    }

    void noteWindowPrivacyOverlayPreservesNote()
    {
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>正常便签正文</p>");
        note.plainText = QStringLiteral("正常便签正文");
        NoteWindow window(note);
        window.show();
        QCoreApplication::processEvents();
        NoteEditor *editor = window.findChild<NoteEditor *>();
        PrivacyView *privacy = window.findChild<PrivacyView *>(QStringLiteral("privacyView"));
        QVERIFY(editor);
        QVERIFY(privacy);
        QVERIFY(!window.isPrivacyActive());

        window.setEditing(true);
        QCoreApplication::processEvents();
        QVERIFY(!editor->isReadOnly());
        const QString originalHtml = editor->noteHtml();
        const QString originalText = editor->toPlainText();
        QSignalSpy saveSpy(&window, &NoteWindow::saveRequested);
        QSignalSpy progressSpy(&window, &NoteWindow::privacyProgressChanged);

        QVERIFY(window.showPrivacyContent(longText(220), PrivacyFormat::PlainText, 0.0));
        QVERIFY(window.isPrivacyActive());
        QCoreApplication::processEvents();
        QVERIFY(privacy->isVisible());
        QVERIFY(!editor->isVisible());
        QVERIFY(privacy->toPlainText().contains(QStringLiteral("行 0")));
        QCOMPARE(window.snapshot().plainText, originalText);
        QCOMPARE(saveSpy.count(), 0);
        auto *toolbar = window.findChild<EditorToolBar *>();
        auto *topBar = window.findChild<NoteTopBar *>();
        QVERIFY(toolbar && topBar);
        QVERIFY(!toolbar->isEnabled());
        QVERIFY(!topBar->isEnabled());
        // Toolbar/topbar actions cannot mutate or copy the hidden note.
        toolbar->actionTriggered(EditorToolBar::Action::Bold);
        toolbar->actionTriggered(EditorToolBar::Action::ClearFormat);
        QCOMPARE(editor->noteHtml(), originalHtml);
        QCOMPARE(saveSpy.count(), 0);

        QVERIFY(privacy->verticalScrollBar()->maximum() > 100);
        privacy->verticalScrollBar()->setValue(privacy->verticalScrollBar()->maximum() / 2);
        QTest::qWait(260);
        QVERIFY(progressSpy.count() >= 1);
        const double middle = window.privacyProgress();
        QVERIFY(middle > 0.25 && middle < 0.75);

        const double ended = window.hidePrivacyContent();
        QVERIFY(!window.isPrivacyActive());
        QVERIFY(qAbs(ended - middle) < 0.05);
        QVERIFY(editor->isVisible());
        QVERIFY(!editor->isReadOnly());
        QVERIFY(toolbar->isEnabled());
        QVERIFY(topBar->isEnabled());
        QCOMPARE(editor->noteHtml(), originalHtml);
        QCOMPARE(window.snapshot().plainText, originalText);
        QCOMPARE(saveSpy.count(), 0);

        // Re-opening resumes from the saved progress and Markdown renders.
        QVERIFY(window.showPrivacyContent(QStringLiteral("# 隐私标题\n\n- 条目\n\n") + longText(220),
                                          PrivacyFormat::Markdown, ended));
        QCoreApplication::processEvents();
        QVERIFY(privacy->toPlainText().contains(QStringLiteral("隐私标题")));
        QVERIFY(privacy->toPlainText().contains(QStringLiteral("条目")));
        QVERIFY(privacy->verticalScrollBar()->maximum() > 100);
        QVERIFY(qAbs(window.privacyProgress() - ended) < 0.08);
        window.hidePrivacyContent();

        window.setEditing(false);
        QVERIFY(window.showPrivacyContent(QStringLiteral("再次显示"), PrivacyFormat::PlainText, 0.0));
        window.hidePrivacyContent();
        QVERIFY(editor->isReadOnly());
        QCOMPARE(editor->toPlainText(), originalText);

        QSignalSpy interruptedSpy(&window, &NoteWindow::privacyInterrupted);
        QVERIFY(window.showPrivacyContent(longText(40), PrivacyFormat::PlainText, 0.0));
        window.hide();
        QCoreApplication::processEvents();
        QCOMPARE(interruptedSpy.count(), 1);
        QVERIFY(!window.isPrivacyActive());
        window.show();
        QCoreApplication::processEvents();
    }

    void privacyChunkReaderRoundTripsLargeFile()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString expected = longText(24000);
        QVERIFY(expected.toUtf8().size() > PrivacyContent::InlineLimitBytes);
        const QString path = writeFile(directory.path(), QStringLiteral("large.txt"),
                                       expected.toUtf8());
        QVERIFY(!path.isEmpty());

        PrivacyFormat format = PrivacyFormat::Markdown;
        qint64 size = 0;
        QString error;
        QVERIFY(PrivacyContent::inspect(path, &format, &size, &error));
        QCOMPARE(format, PrivacyFormat::PlainText);
        QCOMPARE(size, static_cast<qint64>(expected.toUtf8().size()));
        QVERIFY(size > PrivacyContent::InlineLimitBytes);

        PrivacyContent::ChunkReader reader(path);
        QVERIFY2(reader.open(path, &format, &size, &error), qPrintable(error));
        QString all;
        int chunks = 0;
        bool eof = false;
        while (!eof) {
            QString text;
            qint64 consumed = 0;
            QVERIFY2(reader.readChunk(&text, &consumed, &eof, &error), qPrintable(error));
            QVERIFY(consumed > 0);
            QVERIFY(consumed <= 256 * 1024);
            all += text;
            ++chunks;
            if (chunks > 1000)
                QFAIL("chunk reader did not reach EOF");
        }
        QVERIFY(chunks > 1);
        QCOMPARE(all, expected);
    }

    void privacyChunkReaderPreservesLongLineUtf8AndCrlf()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        const QString chinese = QStringLiteral("中");
        const QString longLine = chinese.repeated(6000); // > 4 KiB align window, no newline
        const QString longPath = writeFile(directory.path(), QStringLiteral("long-utf8.txt"),
                                           longLine.toUtf8());
        QVERIFY(!longPath.isEmpty());
        {
            PrivacyContent::ChunkReader reader;
            PrivacyFormat format = PrivacyFormat::PlainText;
            qint64 size = 0;
            QString error;
            QVERIFY(reader.open(longPath, &format, &size, &error));
            // Land inside the third byte of a multi-byte character.
            QVERIFY(reader.seekAligned(10001, &error));
            const qint64 start = reader.position();
            QVERIFY(start > 0 && start % 3 == 0);
            QString text;
            qint64 consumed = 0;
            bool eof = false;
            QVERIFY2(reader.readChunk(&text, &consumed, &eof, &error), qPrintable(error));
            QVERIFY(!text.contains(QChar(0xFFFD)));
            QVERIFY(longLine.endsWith(text));
        }

        const QString crlfSource = chinese.repeated(3000) + QStringLiteral("\r\n")
            + QStringLiteral("尾").repeated(100);
        const QString crlfPath = writeFile(directory.path(), QStringLiteral("crlf.txt"),
                                           crlfSource.toUtf8());
        QVERIFY(!crlfPath.isEmpty());
        {
            PrivacyContent::ChunkReader reader;
            PrivacyFormat format = PrivacyFormat::PlainText;
            qint64 size = 0;
            QString error;
            QVERIFY(reader.open(crlfPath, &format, &size, &error));
            // Position between '\r' and '\n' must move before the CRLF pair.
            const qint64 between = static_cast<qint64>(chinese.repeated(3000).toUtf8().size()) + 1;
            QVERIFY(reader.seekAligned(between, &error));
            QString text;
            qint64 consumed = 0;
            bool eof = false;
            QVERIFY2(reader.readChunk(&text, &consumed, &eof, &error), qPrintable(error));
            QCOMPARE(text, QStringLiteral("\n") + QStringLiteral("尾").repeated(100));
            QVERIFY(eof);
        }
    }

    void privacyChunkReaderKeepsMarkdownBlocksTogether()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        QString fenced = QStringLiteral("# start\n\n```cpp\n");
        for (int i = 0; i < 20000; ++i) {
            fenced += QStringLiteral("int value = %1;\n\n").arg(i);
        }
        fenced += QStringLiteral("```\n\ntail after fence\n");
        QVERIFY(fenced.toUtf8().size() > 2 * 128 * 1024);
        const QString fencedPath = writeFile(directory.path(), QStringLiteral("fenced.md"),
                                             fenced.toUtf8());
        QVERIFY(!fencedPath.isEmpty());
        {
            PrivacyContent::ChunkReader reader;
            PrivacyFormat format = PrivacyFormat::Markdown;
            qint64 size = 0;
            QString error;
            QVERIFY(reader.open(fencedPath, &format, &size, &error));
            QString all;
            int chunks = 0;
            bool eof = false;
            while (!eof) {
                QString text;
                qint64 consumed = 0;
                QVERIFY2(reader.readChunk(&text, &consumed, &eof, &error), qPrintable(error));
                int fenceLines = 0;
                for (const QString &line : text.split(QLatin1Char('\n'))) {
                    if (line.trimmed().startsWith(QStringLiteral("```")))
                        ++fenceLines;
                }
                QCOMPARE(fenceLines % 2, 0);
                all += text;
                ++chunks;
            }
            QVERIFY(chunks > 1);
            QCOMPARE(all, fenced);
        }

        QString paragraph = QStringLiteral("long paragraph line\n").repeated(20000);
        paragraph += QStringLiteral("\nnext block\n");
        QVERIFY(paragraph.toUtf8().size() > 2 * 128 * 1024);
        const QString paragraphPath = writeFile(directory.path(), QStringLiteral("paragraph.md"),
                                                paragraph.toUtf8());
        QVERIFY(!paragraphPath.isEmpty());
        {
            PrivacyContent::ChunkReader reader;
            PrivacyFormat format = PrivacyFormat::Markdown;
            qint64 size = 0;
            QString error;
            QVERIFY(reader.open(paragraphPath, &format, &size, &error));
            QString first;
            qint64 consumed = 0;
            bool eof = false;
            QVERIFY2(reader.readChunk(&first, &consumed, &eof, &error), qPrintable(error));
            QVERIFY(!eof);
            QVERIFY(first.endsWith(QStringLiteral("long paragraph line\n\n")));
            QString all = first;
            while (!eof) {
                QString text;
                qint64 part = 0;
                QVERIFY2(reader.readChunk(&text, &part, &eof, &error), qPrintable(error));
                all += text;
            }
            QCOMPARE(all, paragraph);
        }
    }

    void privacyChunkReaderHandlesBomFenceAndBackwardBoundaries()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        QString fenced = QStringLiteral("````\n```\n");
        for (int i = 0; i < 12000; ++i) {
            fenced += QStringLiteral("code line %1\n\n").arg(i);
        }
        fenced += QStringLiteral("````\n\ntail after bom fence\n");
        QByteArray withBom("\xEF\xBB\xBF");
        withBom += fenced.toUtf8();
        QVERIFY(fenced.toUtf8().size() > 128 * 1024);
        const QString bomPath = writeFile(directory.path(), QStringLiteral("bom.md"), withBom);
        QVERIFY(!bomPath.isEmpty());
        {
            PrivacyContent::ChunkReader reader;
            PrivacyFormat format = PrivacyFormat::PlainText;
            qint64 size = 0;
            QString error;
            QVERIFY(reader.open(bomPath, &format, &size, &error));
            QCOMPARE(format, PrivacyFormat::Markdown);
            QString all;
            bool eof = false;
            int chunks = 0;
            while (!eof) {
                QString text;
                qint64 consumed = 0;
                QVERIFY2(reader.readChunk(&text, &consumed, &eof, &error), qPrintable(error));
                QVERIFY(!text.contains(QChar(0xFEFF)));
                if (chunks == 0)
                    QVERIFY(text.contains(QStringLiteral("```")));
                all += text;
                ++chunks;
                if (chunks > 100)
                    QFAIL("BOM fenced markdown did not reach EOF");
            }
            QVERIFY(chunks > 1);
            QCOMPARE(all, fenced);
        }

        QString sections;
        for (int i = 0; i < 10000; ++i) {
            sections += QStringLiteral("## section %1\n\nline %2\n\n").arg(i).arg(i);
        }
        QVERIFY(sections.toUtf8().size() > 256 * 1024);
        const QString sectionsPath = writeFile(directory.path(), QStringLiteral("sections.md"),
                                               sections.toUtf8());
        QVERIFY(!sectionsPath.isEmpty());
        {
            PrivacyContent::ChunkReader reader;
            PrivacyFormat format = PrivacyFormat::Markdown;
            qint64 size = 0;
            QString error;
            QVERIFY(reader.open(sectionsPath, &format, &size, &error));
            const qint64 middle = size / 2;
            QVERIFY2(reader.seekAligned(middle, &error), qPrintable(error));
            const qint64 firstStart = reader.position();
            QString current;
            qint64 consumed = 0;
            bool eof = false;
            QVERIFY2(reader.readChunk(&current, &consumed, &eof, &error), qPrintable(error));
            QVERIFY(firstStart > 0);
            QVERIFY(!eof);

            QString previous;
            qint64 previousStart = 0;
            qint64 previousConsumed = 0;
            QVERIFY2(reader.readChunkBefore(firstStart, &previous, &previousStart,
                                            &previousConsumed, &error),
                     qPrintable(error));
            QVERIFY(previousStart < firstStart);
            QVERIFY(previousConsumed > 0);
            QVERIFY(previousConsumed <= 2 * 128 * 1024);
            QCOMPARE(previous + current,
                     sections.mid(previousStart, previousConsumed + consumed));
            // A second backward read uses cached boundaries without rescanning.
            if (previousStart > 0) {
                QString older;
                qint64 olderStart = 0;
                qint64 olderConsumed = 0;
                QVERIFY2(reader.readChunkBefore(previousStart, &older, &olderStart,
                                                &olderConsumed, &error),
                         qPrintable(error));
                QVERIFY(olderStart < previousStart);
                QCOMPARE(older + previous,
                         sections.mid(olderStart, olderConsumed + previousConsumed));
            }
        }
    }

    void privacyViewLoadsLargeFileInChunks()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString full = longText(24000);
        const QString path = writeFile(directory.path(), QStringLiteral("large.txt"),
                                       full.toUtf8());
        QVERIFY(!path.isEmpty());

        PrivacyView view;
        view.resize(420, 240);
        view.applyNoteStyle(Theme::notePalette(NoteColor::Yellow), Theme::editorFont(11));
        view.show();
        QString error;
        QVERIFY2(view.setChunkedFile(path, 0.0, &error), qPrintable(error));
        QCoreApplication::processEvents();
        QVERIFY(view.isReadOnly());
        QVERIFY(view.verticalScrollBar()->maximum() > 0);
        const int initialSize = view.toPlainText().size();
        QVERIFY(initialSize > 0);
        QVERIFY2(initialSize < full.size(),
                 "large content must not be rendered all at once");
        QVERIFY(view.toPlainText().startsWith(QStringLiteral("行 0")));

        view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
        QTest::qWait(30);
        QCoreApplication::processEvents();
        const int grownSize = view.toPlainText().size();
        QVERIFY2(grownSize > initialSize, "scrolling near the end must load the next chunk");
        view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
        QTest::qWait(30);
        QCoreApplication::processEvents();
        QVERIFY(view.toPlainText().size() > grownSize);

        PrivacyView resumed;
        resumed.resize(420, 240);
        resumed.applyNoteStyle(Theme::notePalette(NoteColor::Yellow), Theme::editorFont(11));
        resumed.show();
        QVERIFY2(resumed.setChunkedFile(path, 0.5, &error), qPrintable(error));
        QCoreApplication::processEvents();
        QVERIFY(qAbs(resumed.progress() - 0.5) < 0.1);
        QVERIFY(resumed.verticalScrollBar()->value() > 0);
        QVERIFY(resumed.toPlainText().size() < full.size());
    }

    void preferencesPrivacyEntriesAndConflicts()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString filePath = writeFile(directory.path(), QStringLiteral("privacy.md"),
                                           QByteArray("# private\n\ncontent"));
        QVERIFY(!filePath.isEmpty());

        PreferencesWindow preferences;
        preferences.setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                                 QKeySequence(QStringLiteral("Alt+2")),
                                 QKeySequence(QStringLiteral("Alt+3")));
        QSignalSpy entriesSpy(&preferences, &PreferencesWindow::privacyEntriesChanged);
        QSignalSpy shortcutsSpy(&preferences, &PreferencesWindow::shortcutsChanged);
        QVERIFY(entriesSpy.isValid());
        QVERIFY(shortcutsSpy.isValid());

        preferences.addPrivacyEntry(filePath, QKeySequence(QStringLiteral("Ctrl+Alt+7")));
        QCOMPARE(entriesSpy.count(), 1);
        QCOMPARE(entriesSpy.last().at(0).value<QList<PrivacyEntry>>().size(), 1);
        QVERIFY(preferences.findChild<QPushButton *>(QStringLiteral("privacyRemoveButton_0")));

        preferences.addPrivacyEntry(filePath);
        QCOMPARE(entriesSpy.count(), 2);
        auto *secondEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("privacyShortcutEdit_1"));
        QVERIFY(secondEdit);

        // Conflicts with the existing global shortcut and the other privacy entry are rejected.
        secondEdit->setKeySequence(QKeySequence(QStringLiteral("Alt+1")));
        QVERIFY(secondEdit->keySequence().isEmpty());
        QCOMPARE(entriesSpy.count(), 2);
        secondEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+7")));
        QVERIFY(secondEdit->keySequence().isEmpty());
        QCOMPARE(entriesSpy.count(), 2);

        secondEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+9")));
        QCOMPARE(secondEdit->keySequence(), QKeySequence(QStringLiteral("Ctrl+Alt+9")));
        QCOMPARE(entriesSpy.count(), 3);
        QList<PrivacyEntry> entries =
            entriesSpy.last().at(0).value<QList<PrivacyEntry>>();
        QCOMPARE(entries.at(1).shortcut, QKeySequence(QStringLiteral("Ctrl+Alt+9")));

        // A global shortcut that collides with a privacy shortcut is rejected too.
        auto *newEdit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("newShortcutEdit"));
        QVERIFY(newEdit);
        newEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+7")));
        QCOMPARE(newEdit->keySequence(), QKeySequence(QStringLiteral("Alt+1")));
        QCOMPARE(shortcutsSpy.count(), 0);
        newEdit->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+0")));
        QCOMPARE(shortcutsSpy.count(), 1);

        auto *remove = preferences.findChild<QPushButton *>(
            QStringLiteral("privacyRemoveButton_0"));
        QVERIFY(remove);
        remove->click();
        QCoreApplication::processEvents();
        QCOMPARE(entriesSpy.count(), 4);
        QCOMPARE(entriesSpy.last().at(0).value<QList<PrivacyEntry>>().size(), 1);

        // Restoring defaults clears privacy shortcuts that would collide.
        {
            PreferencesWindow restorePrefs;
            restorePrefs.addPrivacyEntry(filePath, QKeySequence(QStringLiteral("Ctrl+I")));
            QSignalSpy restoreSpy(&restorePrefs, &PreferencesWindow::privacyEntriesChanged);
            QPushButton *restore = nullptr;
            for (QPushButton *button : restorePrefs.findChildren<QPushButton *>()) {
                if (button->text() == QStringLiteral("恢复默认")) {
                    restore = button;
                    break;
                }
            }
            QVERIFY(restore);
            restore->click();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QCoreApplication::processEvents();
            QVERIFY(restoreSpy.count() >= 1);
            const QList<PrivacyEntry> restored =
                restoreSpy.last().at(0).value<QList<PrivacyEntry>>();
            QCOMPARE(restored.size(), 1);
            QVERIFY(restored.first().shortcut.isEmpty());
            auto *clearedEdit = restorePrefs.findChild<QKeySequenceEdit *>(
                QStringLiteral("privacyShortcutEdit_0"));
            QVERIFY(clearedEdit);
            QVERIFY(clearedEdit->keySequence().isEmpty());
        }

        const int before = entriesSpy.count();
        preferences.setPrivacyEntries({});
        QCOMPARE(entriesSpy.count(), before);
    }

    void privacyAllowsShiftOnlyShortcut()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString filePath = writeFile(directory.path(), QStringLiteral("shift.txt"),
                                           QByteArray("private shift content"));
        QVERIFY(!filePath.isEmpty());

        PreferencesWindow preferences;
        QSignalSpy entriesSpy(&preferences, &PreferencesWindow::privacyEntriesChanged);
        preferences.addPrivacyEntry(filePath, QKeySequence(QStringLiteral("Shift+I")));
        QVERIFY(entriesSpy.count() >= 1);
        const QList<PrivacyEntry> entries =
            entriesSpy.last().at(0).value<QList<PrivacyEntry>>();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().shortcut, QKeySequence(QStringLiteral("Shift+I")));
        auto *edit = preferences.findChild<QKeySequenceEdit *>(
            QStringLiteral("privacyShortcutEdit_0"));
        QVERIFY(edit);
        QCOMPARE(edit->keySequence(), QKeySequence(QStringLiteral("Shift+I")));

        // Reserved local combinations still collide even with Shift.
        edit->setKeySequence(QKeySequence(QStringLiteral("Shift+Insert")));
        QCOMPARE(edit->keySequence(), QKeySequence(QStringLiteral("Shift+I")));
        QCOMPARE(entriesSpy.count(), 1);
    }

    void noteManagerLargePrivacyFileUsesChunks()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>大文件场景便签</p>");
        note.plainText = QStringLiteral("大文件场景便签");
        QVERIFY(store.save(note));

        const QString full = longText(24000);
        const QString bigFile = writeFile(directory.path(), QStringLiteral("big.txt"),
                                          full.toUtf8());
        QVERIFY(!bigFile.isEmpty());
        PrivacyEntry entry;
        entry.id = QStringLiteral("big-entry");
        entry.filePath = bigFile;
        entry.shortcut = QKeySequence(QStringLiteral("Shift+I"));
        entry.progress = 0.0;
        settings.setPrivacyEntries({entry});

        NoteManager manager(&store, &settings);
        manager.load();
        QCoreApplication::processEvents();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        QVERIFY(manager.beginPrivacyReveal(entry.id));
        QVERIFY(window->isPrivacyActive());
        PrivacyView *privacy = window->findChild<PrivacyView *>(QStringLiteral("privacyView"));
        QVERIFY(privacy);
        QCoreApplication::processEvents();
        const QString initial = privacy->toPlainText();
        QVERIFY(!initial.contains(QStringLiteral("隐私内容不可用")));
        QVERIFY(initial.startsWith(QStringLiteral("行 0")));
        QVERIFY(initial.size() < full.size());
        privacy->verticalScrollBar()->setValue(privacy->verticalScrollBar()->maximum());
        QTest::qWait(30);
        QCoreApplication::processEvents();
        QVERIFY(privacy->toPlainText().size() > initial.size());
        privacy->flushProgress();
        manager.endPrivacyReveal(entry.id);
        QVERIFY(!window->isPrivacyActive());
        const double savedProgress = settings.privacyEntries().first().progress;
        QVERIFY(savedProgress > 0.0);
        QVERIFY(savedProgress < 1.0);
    }

    void noteManagerPrivacyRevealAndProgress()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NoteStore store(directory.path());
        Settings settings(directory.path() + QStringLiteral("/DNote.conf"));
        settings.setFirstRun(false);
        Note note;
        note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        note.contentHtml = QStringLiteral("<p>真实便签</p>");
        note.plainText = QStringLiteral("真实便签");
        QVERIFY(store.save(note));

        const QString privacyFile = writeFile(directory.path(), QStringLiteral("boss.txt"),
                                              longText(220).toUtf8());
        PrivacyEntry entry;
        entry.id = QStringLiteral("boss-entry");
        entry.filePath = privacyFile;
        entry.shortcut = QKeySequence(QStringLiteral("Ctrl+Alt+7"));
        entry.progress = 0.0;
        PrivacyEntry broken;
        broken.id = QStringLiteral("broken-entry");
        broken.filePath = directory.path() + QStringLiteral("/missing.md");
        broken.shortcut = QKeySequence(QStringLiteral("Ctrl+Alt+8"));
        settings.setPrivacyEntries({entry, broken});

        NoteManager manager(&store, &settings);
        manager.load();
        QCoreApplication::processEvents();
        NoteWindow *window = visibleWindowFor(note.id);
        QVERIFY(window);
        QSignalSpy saveSpy(window, &NoteWindow::saveRequested);

        // Missing files fail closed by covering the note with an error placeholder
        // and never overwrite the saved reading progress.
        const double brokenInitial = settings.privacyEntries().at(1).progress;
        QVERIFY(manager.beginPrivacyReveal(broken.id));
        QVERIFY(window->isPrivacyActive());
        PrivacyView *brokenView = window->findChild<PrivacyView *>(QStringLiteral("privacyView"));
        QVERIFY(brokenView);
        QVERIFY(brokenView->toPlainText().contains(QStringLiteral("隐私内容不可用")));
        QVERIFY(!brokenView->toPlainText().contains(QStringLiteral("真实便签")));
        manager.endPrivacyReveal(broken.id);
        QVERIFY(!window->isPrivacyActive());
        QCOMPARE(settings.privacyEntries().at(1).progress, brokenInitial);
        QVERIFY(!manager.beginPrivacyReveal(QStringLiteral("unknown")));
        QVERIFY(!manager.beginPrivacyReveal(QString()));

        const double beforeProgress = settings.privacyEntries().first().progress;
        QVERIFY(manager.beginPrivacyReveal(entry.id));
        QVERIFY(window->isPrivacyActive());
        QVERIFY(!manager.beginPrivacyReveal(entry.id));
        PrivacyView *privacy = window->findChild<PrivacyView *>(QStringLiteral("privacyView"));
        QVERIFY(privacy);
        QCoreApplication::processEvents();
        privacy->verticalScrollBar()->setValue(privacy->verticalScrollBar()->maximum() / 2);
        privacy->flushProgress();
        QTest::qWait(30);
        QVERIFY(settings.privacyEntries().first().progress > 0.25);

        manager.endPrivacyReveal(QStringLiteral("other-id"));
        QVERIFY(window->isPrivacyActive());
        manager.endPrivacyReveal(entry.id);
        QVERIFY(!window->isPrivacyActive());
        const double saved = settings.privacyEntries().first().progress;
        QVERIFY(saved > 0.25);
        QCOMPARE(saveSpy.count(), 0);

        // A second reveal resumes from the saved progress.
        QVERIFY(manager.beginPrivacyReveal(entry.id));
        QCoreApplication::processEvents();
        QVERIFY(qAbs(window->privacyProgress() - saved) < 0.1);
        manager.hideAll();
        QVERIFY(!window->isPrivacyActive());
        QVERIFY(settings.privacyEntries().first().progress > 0.25);

        manager.showAll();
        QCoreApplication::processEvents();
        window = visibleWindowFor(note.id);
        QVERIFY(window);

        // Preferences edits are persisted and emitted as shortcut changes.
        manager.showPreferences();
        QCoreApplication::processEvents();
        PreferencesWindow *preferences = visiblePreferences();
        QVERIFY(preferences);
        QSignalSpy shortcutSpy(&manager, &NoteManager::privacyShortcutsChanged);
        const QString secondFile = writeFile(directory.path(), QStringLiteral("second.md"),
                                             QByteArray("# two"));
        preferences->addPrivacyEntry(secondFile, QKeySequence(QStringLiteral("Ctrl+Alt+9")));
        QCoreApplication::processEvents();
        QVERIFY(shortcutSpy.count() >= 1);
        const QList<PrivacyEntry> stored = settings.privacyEntries();
        QCOMPARE(stored.size(), 3);
        bool found = false;
        for (const PrivacyEntry &candidate : stored) {
            if (candidate.filePath == secondFile) {
                found = true;
                QCOMPARE(candidate.shortcut, QKeySequence(QStringLiteral("Ctrl+Alt+9")));
            }
            if (candidate.id == entry.id) {
                QVERIFY2(candidate.progress > 0.25,
                         "editing preferences must preserve the latest reading progress");
                QVERIFY(candidate.progress >= saved - 1e-6);
            }
        }
        QVERIFY(found);

        manager.endActivePrivacy();
        QVERIFY(!window->isPrivacyActive());
    }
};

QTEST_MAIN(TestPrivacy)
#include "tst_privacy.moc"
