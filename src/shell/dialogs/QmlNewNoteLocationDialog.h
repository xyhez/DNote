#pragma once

#include "model/Note.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QEvent;
class QQuickView;

/**
 * @brief QQuickView host mirroring the old NewNoteLocationDialog behaviour.
 *
 * The old Widgets dialog blocked in QDialog::exec(). This async host opens the
 * QML window with open() and reports the result through accepted(), rejected()
 * and finished(bool); callers must keep their own re-entry guard instead of
 * relying on nested event-loop blocking.
 */
class QmlNewNoteLocationDialog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString inputText READ inputText WRITE setInputText NOTIFY inputTextChanged)
    Q_PROPERTY(QVariantList suggestionItems READ suggestionItems NOTIFY suggestionsChanged)
    Q_PROPERTY(QString selectedLocation READ selectedLocation NOTIFY selectedLocationChanged)
    Q_PROPERTY(bool promptVisible READ promptVisible NOTIFY promptChanged)
    Q_PROPERTY(QString promptKind READ promptKind NOTIFY promptChanged)
    Q_PROPERTY(QString promptTitle READ promptTitle NOTIFY promptChanged)
    Q_PROPERTY(QString promptMessage READ promptMessage NOTIFY promptChanged)

public:
    explicit QmlNewNoteLocationDialog(const QList<Note> &notes, QObject *parent = nullptr);
    ~QmlNewNoteLocationDialog() override;

    /**
     * @brief Returns the normalized selected path; empty means unclassified.
     */
    QString selectedLocation() const { return m_selectedLocation; }

    /**
      * @brief Collects all non-empty note locations and their ancestor folders.
     */
    static QStringList existingLocations(const QList<Note> &notes);

    QString inputText() const { return m_inputText; }
    void setInputText(const QString &text);

    QVariantList suggestionItems() const { return m_suggestions; }
    int suggestionCount() const { return m_suggestions.size(); }
    QString suggestionLabelAt(int index) const;
    QString suggestionLocationAt(int index) const;

    bool promptVisible() const { return m_promptKind != PromptKind::None; }
    QString promptKind() const;
    QString promptTitle() const { return m_promptTitle; }
    QString promptMessage() const { return m_promptMessage; }

    void open();
    void show();
    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

    Q_INVOKABLE void completeInput();
    Q_INVOKABLE void chooseSuggestion(int index);
    Q_INVOKABLE void submit();
    Q_INVOKABLE void confirmSelection();
    Q_INVOKABLE void confirmMissing(bool create);
    Q_INVOKABLE void dismissWarning();
    Q_INVOKABLE void dismissPrompt();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void reject();

signals:
    void inputTextChanged();
    void suggestionsChanged();
    void selectedLocationChanged();
    void promptChanged();
    void accepted();
    void rejected();
    void finished(bool accepted);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class PromptKind {
        None,
        Warning,
        Question,
    };

    void filterLocations();
    void setInputTextInternal(const QString &text, bool resetCompletion, bool filter);
    void showPrompt(PromptKind kind, const QString &title, const QString &message);
    void hidePrompt();
    void acceptWithLocation(const QString &location);
    void rejectDialog();
    void focusInput();

    QStringList m_locations;
    QString m_inputText;
    QVariantList m_suggestions;
    QString m_selectedLocation;

    PromptKind m_promptKind = PromptKind::None;
    QString m_promptTitle;
    QString m_promptMessage;
    QString m_pendingLocation;

    QStringList m_completionMatches;
    bool m_completionActive = false;
    bool m_finished = false;

    QQuickView *m_view = nullptr;
    QStringList m_loadWarnings;
};
