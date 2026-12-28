#include "RecallViewModel.h"

#include <QVariantMap>

namespace {

const QString kDefaultHint = QStringLiteral(
    "输入问题，按 Enter 回忆；问题与命中的便签片段会发送到 OpenCode 所选模型。");

} // namespace

RecallViewModel::RecallViewModel(QObject *parent)
    : QObject(parent)
    , m_status(kDefaultHint)
{
}

void RecallViewModel::setQuestion(const QString &question)
{
    if (m_question == question)
        return;
    m_question = question;
    emit questionChanged();
}

void RecallViewModel::setQuestionText(const QString &text)
{
    setQuestion(text);
}

void RecallViewModel::setLoading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void RecallViewModel::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void RecallViewModel::clearSources()
{
    if (m_sources.isEmpty())
        return;
    m_sources.clear();
    emit sourcesChanged();
}

void RecallViewModel::submit()
{
    if (m_loading)
        return;
    const QString question = m_question.trimmed();
    if (question.isEmpty()) {
        setStatus(QStringLiteral("请输入要回忆的问题。"));
        emit focusInputRequested();
        return;
    }
    setLoading(true);
    setStatus(QStringLiteral("正在回忆…"));
    emit questionSubmitted(question);
}

void RecallViewModel::cancel()
{
    if (!m_loading)
        return;
    setLoading(false);
    setStatus(QStringLiteral("已取消。"));
    emit cancelRequested();
}

void RecallViewModel::openNote(const QString &noteId)
{
    emit openNoteRequested(noteId);
}

void RecallViewModel::startWindowMove()
{
    emit windowMoveRequested();
}

void RecallViewModel::requestClose()
{
    emit closeRequested();
}

void RecallViewModel::showLoading()
{
    clearSources();
    if (!m_answerMarkdown.isEmpty()) {
        m_answerMarkdown.clear();
        emit answerChanged();
    }
    if (m_answerVisible) {
        m_answerVisible = false;
        emit answerVisibleChanged();
    }
    setLoading(true);
    setStatus(QStringLiteral("正在回忆…"));
}

void RecallViewModel::showAnswer(const QString &markdown, const QList<RecallSource> &sources)
{
    setLoading(false);
    m_answerMarkdown = markdown;
    emit answerChanged();
    if (!m_answerVisible) {
        m_answerVisible = true;
        emit answerVisibleChanged();
    }
    setStatus(kDefaultHint);

    QVariantList list;
    list.reserve(sources.size());
    for (int index = 0; index < sources.size(); ++index) {
        const RecallSource &source = sources.at(index);
        QString meta;
        if (!source.location.isEmpty() && !source.date.isEmpty())
            meta = source.location + QStringLiteral(" · ") + source.date;
        else if (!source.location.isEmpty())
            meta = source.location;
        else
            meta = source.date;

        QVariantMap entry;
        entry.insert(QStringLiteral("number"),
                     source.index > 0 ? source.index : index + 1);
        entry.insert(QStringLiteral("noteId"), source.noteId);
        entry.insert(QStringLiteral("title"), source.title);
        entry.insert(QStringLiteral("meta"), meta);
        entry.insert(QStringLiteral("snippet"), source.snippet);
        list.append(entry);
    }
    if (m_sources != list) {
        m_sources = list;
        emit sourcesChanged();
    }
}

void RecallViewModel::showError(const QString &message)
{
    setLoading(false);
    clearSources();
    if (!m_answerMarkdown.isEmpty()) {
        m_answerMarkdown.clear();
        emit answerChanged();
    }
    if (m_answerVisible) {
        m_answerVisible = false;
        emit answerVisibleChanged();
    }
    setStatus(QStringLiteral("回忆失败：%1").arg(message));
}
