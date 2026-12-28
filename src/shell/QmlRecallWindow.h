#pragma once

#include "memory/MemoryRecall.h"

#include <QObject>
#include <QStringList>

class QEvent;
class QQuickView;
class RecallViewModel;

/**
 * @brief QQuickView host for the QML recall window.
 */
class QmlRecallWindow : public QObject
{
    Q_OBJECT

public:
    explicit QmlRecallWindow(QObject *parent = nullptr);
    ~QmlRecallWindow() override;

    void showWithFocus();
    void showLoading();
    void showAnswer(const QString &markdown, const QList<RecallSource> &sources);
    void showError(const QString &message);

    bool isLoading() const;
    QString questionText() const;
    void setQuestionText(const QString &text);

    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

signals:
    void questionSubmitted(const QString &question);
    void cancelRequested();
    void openNoteRequested(const QString &noteId);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void focusQuestionInput();
    void closeWindow();

    RecallViewModel *m_model = nullptr;
    QQuickView *m_view = nullptr;
    QStringList m_loadWarnings;
};
