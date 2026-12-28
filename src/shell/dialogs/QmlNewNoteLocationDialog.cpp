#include "QmlNewNoteLocationDialog.h"

#include "QmlDialogSupport.h"

#include <QEvent>
#include <QMetaObject>
#include <QPointer>
#include <QQmlContext>
#include <QQuickView>
#include <QSet>
#include <QUrl>

namespace {

const QUrl kDialogUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Dialogs/NewNoteLocationDialog.qml"));

} // namespace

QmlNewNoteLocationDialog::QmlNewNoteLocationDialog(const QList<Note> &notes, QObject *parent)
    : QObject(parent)
    , m_locations(existingLocations(notes))
{
    filterLocations();

    m_view = new QQuickView;
    m_view->setTitle(QStringLiteral("新建便签"));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->resize(460, 420);
    m_view->rootContext()->setContextProperty(QStringLiteral("newNoteLocationModel"), this);
    DialogSupport::captureQmlWarnings(m_view, &m_loadWarnings);
    m_view->setSource(kDialogUrl);
    m_view->installEventFilter(this);
}

QmlNewNoteLocationDialog::~QmlNewNoteLocationDialog()
{
    if (m_view)
        m_view->removeEventFilter(this);
    delete m_view;
    m_view = nullptr;
}

QStringList QmlNewNoteLocationDialog::existingLocations(const QList<Note> &notes)
{
    QSet<QString> paths;
    for (const Note &note : notes) {
        const QString location = normalizeNoteLocation(note.location);
        if (location.isEmpty())
            continue;
        const QStringList parts = location.split(QLatin1Char('/'));
        QString current;
        for (const QString &part : parts) {
            current = current.isEmpty() ? part : current + QLatin1Char('/') + part;
            paths.insert(current);
        }
    }
    QStringList result = paths.values();
    std::sort(result.begin(), result.end(), [](const QString &left, const QString &right) {
        const int compared = QString::localeAwareCompare(left, right);
        return compared != 0 ? compared < 0 : left < right;
    });
    return result;
}

QString QmlNewNoteLocationDialog::suggestionLabelAt(int index) const
{
    if (index < 0 || index >= m_suggestions.size())
        return QString();
    return m_suggestions.at(index).toMap().value(QStringLiteral("label")).toString();
}

QString QmlNewNoteLocationDialog::suggestionLocationAt(int index) const
{
    if (index < 0 || index >= m_suggestions.size())
        return QString();
    return m_suggestions.at(index).toMap().value(QStringLiteral("location")).toString();
}

QString QmlNewNoteLocationDialog::promptKind() const
{
    switch (m_promptKind) {
    case PromptKind::Warning:
        return QStringLiteral("warning");
    case PromptKind::Question:
        return QStringLiteral("question");
    case PromptKind::None:
    default:
        return QString();
    }
}

void QmlNewNoteLocationDialog::open()
{
    m_finished = false;
    DialogSupport::showCentered(m_view);
    focusInput();
}

void QmlNewNoteLocationDialog::show()
{
    open();
}

QStringList QmlNewNoteLocationDialog::loadErrors() const
{
    return DialogSupport::loadErrorsFor(m_view, m_loadWarnings);
}

void QmlNewNoteLocationDialog::setInputText(const QString &text)
{
    m_completionMatches.clear();
    m_completionActive = false;
    if (m_inputText == text)
        return;
    m_inputText = text;
    emit inputTextChanged();
    filterLocations();
}

void QmlNewNoteLocationDialog::setInputTextInternal(const QString &text, bool resetCompletion,
                                                    bool filter)
{
    if (resetCompletion) {
        m_completionMatches.clear();
        m_completionActive = false;
    }
    if (m_inputText != text) {
        m_inputText = text;
        emit inputTextChanged();
    }
    if (filter)
        filterLocations();
}

void QmlNewNoteLocationDialog::filterLocations()
{
    const QString prefix = DialogSupport::normalizedPrefix(m_inputText);
    QVariantList items;
    if (prefix.isEmpty()) {
        QVariantMap unclassified;
        unclassified.insert(QStringLiteral("label"), QStringLiteral("未分类"));
        unclassified.insert(QStringLiteral("location"), QString());
        items.append(unclassified);
    }
    for (const QString &location : m_locations) {
        if (!prefix.isEmpty() && !location.startsWith(prefix))
            continue;
        QVariantMap item;
        item.insert(QStringLiteral("label"), QStringLiteral("/") + location);
        item.insert(QStringLiteral("location"), location);
        items.append(item);
    }
    if (m_suggestions == items)
        return;
    m_suggestions = items;
    emit suggestionsChanged();
}

void QmlNewNoteLocationDialog::completeInput()
{
    if (m_completionActive && m_completionMatches.size() > 1) {
        const QString current = DialogSupport::normalizedPrefix(m_inputText);
        const int currentIndex = m_completionMatches.indexOf(current);
        const int nextIndex = currentIndex >= 0
            ? (currentIndex + 1) % m_completionMatches.size()
            : 0;
        setInputTextInternal(QStringLiteral("/") + m_completionMatches.at(nextIndex),
                             false, true);
        return;
    }

    const QString prefix = DialogSupport::normalizedPrefix(m_inputText);
    if (prefix.isEmpty())
        return;
    QStringList matches;
    for (const QString &location : m_locations) {
        if (location.startsWith(prefix))
            matches.append(location);
    }
    if (matches.isEmpty()) {
        m_completionMatches.clear();
        m_completionActive = false;
        return;
    }
    if (matches.size() == 1) {
        m_completionMatches.clear();
        m_completionActive = false;
        const QString text = QStringLiteral("/") + matches.first();
        if (m_inputText != text)
            setInputTextInternal(text, false, true);
        return;
    }
    const QString completion = DialogSupport::longestCommonPrefix(matches);
    if (completion.isEmpty()) {
        m_completionMatches.clear();
        m_completionActive = false;
        return;
    }
    m_completionMatches = matches;
    m_completionActive = true;
    const QString text = QStringLiteral("/") + completion;
    if (m_inputText != text)
        setInputTextInternal(text, false, true);
}

void QmlNewNoteLocationDialog::chooseSuggestion(int index)
{
    if (index < 0 || index >= m_suggestions.size())
        return;
    const QString location = m_suggestions.at(index).toMap()
                                 .value(QStringLiteral("location")).toString();
    m_completionMatches.clear();
    m_completionActive = false;
    const QString text = location.isEmpty() ? QString()
                                            : QStringLiteral("/") + location;
    if (m_inputText != text) {
        m_inputText = text;
        emit inputTextChanged();
    }
    // The old dialog deliberately blocked textChanged here, so the suggestion
    // list is not rebuilt after a click.
    focusInput();
}

void QmlNewNoteLocationDialog::submit()
{
    confirmSelection();
}

void QmlNewNoteLocationDialog::confirmSelection()
{
    if (m_finished)
        return;
    const QString raw = m_inputText.trimmed();
    if (DialogSupport::hasParentSegment(raw)) {
        showPrompt(PromptKind::Warning, QStringLiteral("路径无效"),
                   QStringLiteral("该路径无效，请重新输入。"));
        return;
    }
    const QString normalized = normalizeNoteLocation(raw);
    if (!normalized.isEmpty() && !m_locations.contains(normalized)) {
        m_pendingLocation = normalized;
        showPrompt(PromptKind::Question, QStringLiteral("创建位置"),
                   QStringLiteral("该路径不存在，是否创建？"));
        return;
    }
    acceptWithLocation(normalized);
}

void QmlNewNoteLocationDialog::confirmMissing(bool create)
{
    if (m_promptKind != PromptKind::Question)
        return;
    const QString location = m_pendingLocation;
    m_pendingLocation.clear();
    if (!create) {
        hidePrompt();
        return;
    }
    hidePrompt();
    acceptWithLocation(location);
}

void QmlNewNoteLocationDialog::dismissWarning()
{
    if (m_promptKind != PromptKind::Warning)
        return;
    hidePrompt();
}

void QmlNewNoteLocationDialog::dismissPrompt()
{
    if (m_promptKind == PromptKind::Warning)
        dismissWarning();
    else if (m_promptKind == PromptKind::Question)
        confirmMissing(false);
}

void QmlNewNoteLocationDialog::cancel()
{
    rejectDialog();
}

void QmlNewNoteLocationDialog::reject()
{
    rejectDialog();
}

void QmlNewNoteLocationDialog::showPrompt(PromptKind kind, const QString &title,
                                          const QString &message)
{
    m_promptKind = kind;
    m_promptTitle = title;
    m_promptMessage = message;
    emit promptChanged();
}

void QmlNewNoteLocationDialog::hidePrompt()
{
    if (m_promptKind == PromptKind::None)
        return;
    m_promptKind = PromptKind::None;
    m_promptTitle.clear();
    m_promptMessage.clear();
    emit promptChanged();
}

void QmlNewNoteLocationDialog::acceptWithLocation(const QString &location)
{
    if (m_finished)
        return;
    m_finished = true;
    hidePrompt();
    if (m_selectedLocation != location) {
        m_selectedLocation = location;
        emit selectedLocationChanged();
    }
    if (m_view)
        m_view->hide();
    QPointer<QmlNewNoteLocationDialog> guard(this);
    emit accepted();
    if (!guard)
        return;
    emit finished(true);
}

void QmlNewNoteLocationDialog::rejectDialog()
{
    if (m_finished)
        return;
    m_finished = true;
    m_pendingLocation.clear();
    hidePrompt();
    if (m_view)
        m_view->hide();
    QPointer<QmlNewNoteLocationDialog> guard(this);
    emit rejected();
    if (!guard)
        return;
    emit finished(false);
}

bool QmlNewNoteLocationDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && event->type() == QEvent::Close) {
        if (!m_finished)
            rejectDialog();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

void QmlNewNoteLocationDialog::focusInput()
{
    if (!m_view || !m_view->rootObject())
        return;
    QMetaObject::invokeMethod(m_view->rootObject(), "focusInput");
}
