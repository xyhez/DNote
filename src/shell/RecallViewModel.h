#pragma once

#include "memory/MemoryRecall.h"

#include <QList>
#include <QObject>
#include <QVariantList>

/**
 * @brief Presentation model backing the QML recall window.
 */
class RecallViewModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString question READ question WRITE setQuestion NOTIFY questionChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString answerMarkdown READ answerMarkdown NOTIFY answerChanged)
    Q_PROPERTY(bool answerVisible READ answerVisible NOTIFY answerVisibleChanged)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
    Q_PROPERTY(bool hasSources READ hasSources NOTIFY sourcesChanged)

public:
    explicit RecallViewModel(QObject *parent = nullptr);

    QString question() const { return m_question; }
    void setQuestion(const QString &question);

    bool loading() const { return m_loading; }
    QString status() const { return m_status; }
    QString answerMarkdown() const { return m_answerMarkdown; }
    bool answerVisible() const { return m_answerVisible; }
    QVariantList sources() const { return m_sources; }
    bool hasSources() const { return !m_sources.isEmpty(); }

    QString questionText() const { return m_question; }
    void setQuestionText(const QString &text);

    void showLoading();
    void showAnswer(const QString &markdown, const QList<RecallSource> &sources);
    void showError(const QString &message);

    Q_INVOKABLE void submit();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void openNote(const QString &noteId);
    Q_INVOKABLE void startWindowMove();
    Q_INVOKABLE void requestClose();

signals:
    void questionChanged();
    void loadingChanged();
    void statusChanged();
    void answerChanged();
    void answerVisibleChanged();
    void sourcesChanged();

    void questionSubmitted(const QString &question);
    void cancelRequested();
    void openNoteRequested(const QString &noteId);
    void focusInputRequested();
    void windowMoveRequested();
    void closeRequested();

private:
    void setLoading(bool loading);
    void setStatus(const QString &status);
    void clearSources();

    QString m_question;
    bool m_loading = false;
    QString m_status;
    QString m_answerMarkdown;
    bool m_answerVisible = false;
    QVariantList m_sources;
};
