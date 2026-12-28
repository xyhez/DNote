#include "QmlNoteWindowShell.h"

#include "NoteEditorItem.h"
#include "NoteEditorMetrics.h"
#include "NoteIconImageProvider.h"
#include "NoteWindowViewModel.h"
#include "QmlAiResultPopup.h"
#include "QmlReminderPopup.h"
#include "controller/AiController.h"
#include "platform/WindowIntegration.h"

#include <QClipboard>
#include <QCloseEvent>
#include <QCursor>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QTextDocument>
#include <QTextListFormat>
#include <QTimer>
#include <QUrl>
#include <QWindow>

#include <algorithm>

namespace {

const QUrl kNoteWindowUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Note/NoteWindow.qml"));

void appendUnique(QStringList &list, const QString &text)
{
    if (!text.isEmpty() && !list.contains(text))
        list.append(text);
}

Qt::CursorShape cursorForEdges(Qt::Edges edges)
{
    const Qt::Edges tl = Qt::LeftEdge | Qt::TopEdge;
    const Qt::Edges br = Qt::RightEdge | Qt::BottomEdge;
    const Qt::Edges tr = Qt::RightEdge | Qt::TopEdge;
    const Qt::Edges bl = Qt::LeftEdge | Qt::BottomEdge;
    if (edges == tl || edges == br)
        return Qt::SizeFDiagCursor;
    if (edges == tr || edges == bl)
        return Qt::SizeBDiagCursor;
    if (edges.testFlag(Qt::LeftEdge) || edges.testFlag(Qt::RightEdge))
        return Qt::SizeHorCursor;
    if (edges.testFlag(Qt::TopEdge) || edges.testFlag(Qt::BottomEdge))
        return Qt::SizeVerCursor;
    return Qt::ArrowCursor;
}

QString normalizedSelectionText(const QTextCursor &cursor)
{
    QString text = cursor.selectedText();
    text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    text.replace(QChar::LineSeparator, QLatin1Char('\n'));
    return text;
}

} // namespace

QmlNoteWindowShell::QmlNoteWindowShell(const Note &note, QObject *parent)
    : QObject(parent)
{
    m_model = new NoteWindowViewModel(note);
    m_model->setPreSaveSync([this] {
        if (m_editor)
            syncEditorContentToModel(true);
    });
    m_view = new QQuickView;
    m_view->setObjectName(QStringLiteral("noteWindow"));
    m_view->setTitle(QStringLiteral("DNote"));
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setColor(Qt::transparent);
    m_view->setMinimumSize(QSize(m_model->minWindowWidth(), m_model->minWindowHeight()));

    Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint;
    if (note.pinned)
        flags |= Qt::WindowStaysOnTopHint;
    m_view->setFlags(flags);

    m_geometryTimer = new QTimer(this);
    m_geometryTimer->setSingleShot(true);
    m_geometryTimer->setInterval(400);

    m_contentSaveTimer = new QTimer(this);
    m_contentSaveTimer->setSingleShot(true);
    m_contentSaveTimer->setInterval(500);

    m_focusRestoreTimer = new QTimer(this);
    m_focusRestoreTimer->setSingleShot(true);
    m_focusRestoreTimer->setInterval(200);
    connect(m_focusRestoreTimer, &QTimer::timeout, this, [this] {
        if (!m_pendingFocusRestore)
            return;
        m_pendingFocusRestore = false;
        if (!m_model || !m_view)
            return;
        if (m_externalDialogCount > 0) {
            if (m_model->active())
                m_model->holdActiveForPopup();
            return;
        }
        if (m_view->isActive()) {
            if (!m_model->active())
                m_model->setActive(true);
            return;
        }
        const QWindow *focus = QGuiApplication::focusWindow();
        if (isOwnPopupWindow(focus)) {
            if (m_model->active())
                m_model->holdActiveForPopup();
            return;
        }
        if (m_model->active())
            m_model->setActive(false);
        closeTransientWindows(false);
    });

    if (QQmlEngine *engine = m_view->engine()) {
        connect(engine, &QQmlEngine::warnings, this,
                [this](const QList<QQmlError> &items) {
                    for (const QQmlError &error : items)
                        appendUnique(m_warnings, error.toString());
                });
    }

    m_view->rootContext()->setContextProperty(QStringLiteral("noteWindowModel"), m_model);
    m_view->rootContext()->setContextProperty(QStringLiteral("noteWindowShell"), this);
    if (QQmlEngine *engine = m_view->engine())
        engine->addImageProvider(QStringLiteral("noteicon"), new NoteIconImageProvider);
    m_view->setSource(kNoteWindowUrl);
    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            qWarning().noquote() << "DNote QML note window load error:" << error.toString();
    }

    applyInitialGeometry(note);

    connect(m_geometryTimer, &QTimer::timeout, this, [this] { flushSave(); });
    connect(m_contentSaveTimer, &QTimer::timeout, this, [this] { flushSave(); });

    connect(m_model, &NoteWindowViewModel::saveRequested, this,
            &QmlNoteWindowShell::saveRequested);
    connect(m_model, &NoteWindowViewModel::manualSaveRequested, this,
            &QmlNoteWindowShell::manualSaveRequested);
    connect(m_model, &NoteWindowViewModel::newNoteRequested, this,
            &QmlNoteWindowShell::newNoteRequested);
    connect(m_model, &NoteWindowViewModel::storeRequested, this,
            &QmlNoteWindowShell::storeRequested);
    connect(m_model, &NoteWindowViewModel::collapseRequested, this,
            &QmlNoteWindowShell::collapseRequested);
    connect(m_model, &NoteWindowViewModel::reminderChanged, this,
            &QmlNoteWindowShell::reminderChanged);
    connect(m_model, &NoteWindowViewModel::windowActivated, this,
            &QmlNoteWindowShell::windowActivated);
    connect(m_model, &NoteWindowViewModel::dragFinished, this,
            &QmlNoteWindowShell::dragFinished);
    connect(m_model, &NoteWindowViewModel::markdownCopied, this,
            &QmlNoteWindowShell::markdownCopied);
    connect(m_model, &NoteWindowViewModel::closeRequested, this,
            &QmlNoteWindowShell::closeRequested);
    connect(m_model, &NoteWindowViewModel::reminderRequested, this,
            &QmlNoteWindowShell::reminderRequested);
    connect(m_model, &NoteWindowViewModel::reminderRequested, this, [this] {
        showReminderPopup();
    });
    connect(m_model, &NoteWindowViewModel::appearanceRequested, this,
            &QmlNoteWindowShell::appearanceRequested);
    connect(m_model, &NoteWindowViewModel::hideRequested, this,
            [this](const QString &id) {
                hide();
                emit hideRequested(id);
            });
    connect(m_model, &NoteWindowViewModel::pinnedChanged, this,
            &QmlNoteWindowShell::applyPlatformPinned);
    connect(m_model, &NoteWindowViewModel::windowMoveRequested, this,
            &QmlNoteWindowShell::handleStartWindowMove);
    connect(m_model, &NoteWindowViewModel::windowMoveFinishedRequested, this,
            &QmlNoteWindowShell::handleEndWindowMove);
    connect(m_model, &NoteWindowViewModel::copyMarkdownRequested, this,
            &QmlNoteWindowShell::copyMarkdownToClipboard);

    connect(m_model, &NoteWindowViewModel::actionTriggered, this,
            [this](int action) {
                emit actionTriggered(action);
                if (m_editor && !m_syncingEditor)
                    applyEditorAction(action);
            });
    connect(m_model, &NoteWindowViewModel::insertMenuRequested, this,
            [this] {
                emit insertMenuRequested();
                if (m_editor && !m_syncingEditor) {
                    m_editor->openInsertMenu();
                    if (m_view && m_view->rootObject())
                        QMetaObject::invokeMethod(m_view->rootObject(),
                                                  "focusSlashSearch");
                }
            });
    connect(m_model, &NoteWindowViewModel::tableActionRequested, this,
            [this](int action) {
                emit tableActionRequested(action);
                if (m_editor && !m_syncingEditor)
                    applyEditorTableAction(action);
            });
    connect(m_model, &NoteWindowViewModel::alignmentRequested, this,
            [this](int alignment) {
                emit alignmentRequested(alignment);
                if (m_editor && !m_syncingEditor)
                    m_editor->setTextAlignment(static_cast<Qt::Alignment>(alignment));
            });
    connect(m_model, &NoteWindowViewModel::highlightRequested, this,
            [this](const QColor &color) {
                emit highlightRequested(color);
                if (m_editor && !m_syncingEditor)
                    m_editor->setHighlight(color);
            });
    connect(m_model, &NoteWindowViewModel::textColorRequested, this,
            [this](const QColor &color) {
                emit textColorRequested(color);
                if (m_editor && !m_syncingEditor)
                    m_editor->setTextColor(color);
            });
    connect(m_model, &NoteWindowViewModel::colorChanged, this,
            &QmlNoteWindowShell::applyModelColorToEditor);
    connect(m_model, &NoteWindowViewModel::fontPointSizeChanged, this,
            &QmlNoteWindowShell::applyModelFontsToEditor);
    connect(m_model, &NoteWindowViewModel::fontFamilyChanged, this,
            &QmlNoteWindowShell::applyModelFontsToEditor);
    connect(m_model, &NoteWindowViewModel::defaultFontFamilyChanged, this,
            &QmlNoteWindowShell::applyModelFontsToEditor);
    connect(m_model, &NoteWindowViewModel::editingChanged, this,
            &QmlNoteWindowShell::applyModelEditingToEditor);
    connect(m_model, &NoteWindowViewModel::chromeVisibleChanged, this,
            &QmlNoteWindowShell::applyModelEditingToEditor);

    connect(m_view, &QWindow::activeChanged, this, [this] {
        handleWindowFocusChanged();
    });
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this,
            [this](QWindow *) { handleWindowFocusChanged(); });
    connect(qGuiApp, &QGuiApplication::screenAdded, this,
            [this](QScreen *) { ensureOnScreen(); });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this,
            [this](QScreen *) { ensureOnScreen(); });

    m_view->installEventFilter(this);

    Platform::Window::prepare(m_view, Platform::Window::Role::Note);
    m_platformPrepared = true;
    m_platformPinned = m_model->pinned();
}

QmlNoteWindowShell::~QmlNoteWindowShell()
{
    m_externalDialogCount = 0;
    m_externalDialogImageTarget = QTextCursor();
    if (m_geometryTimer)
        m_geometryTimer->stop();
    if (m_contentSaveTimer)
        m_contentSaveTimer->stop();
    if (m_focusRestoreTimer)
        m_focusRestoreTimer->stop();
    if (m_aiController)
        QObject::disconnect(m_aiController, nullptr, this, nullptr);
    if (m_reminderPopup) {
        if (m_reminderPopup->view())
            m_reminderPopup->view()->removeEventFilter(this);
        delete m_reminderPopup;
        m_reminderPopup = nullptr;
    }
    if (m_aiPopup) {
        if (m_aiPopup->view())
            m_aiPopup->view()->removeEventFilter(this);
        delete m_aiPopup;
        m_aiPopup = nullptr;
    }
    // Installed editors are owned by the shell; destroy before the scene that
    // hosts editorSlot so no QML child keeps a dangling item.
    teardownEditor();
    if (m_model)
        m_model->setPreSaveSync({});
    if (m_view)
        m_view->removeEventFilter(this);
    delete m_view;
    m_view = nullptr;
    delete m_model;
    m_model = nullptr;
}

void QmlNoteWindowShell::applyInitialGeometry(const Note &note)
{
    if (!m_view || !m_model)
        return;
    const int minW = m_model->minWindowWidth();
    const int minH = m_model->minWindowHeight();
    const QRect stored = note.geometry;
    if (stored.isValid() && stored.width() >= minW && stored.height() >= minH) {
        m_view->setGeometry(stored);
    } else {
        m_view->resize(m_model->defaultWindowWidth(), m_model->defaultWindowHeight());
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QRect available = screen->availableGeometry();
            m_view->setPosition(available.center()
                                - QPoint(m_view->width() / 2, m_view->height() / 2));
        }
    }
    if (m_view->width() < minW || m_view->height() < minH)
        m_view->resize(std::max(m_view->width(), minW), std::max(m_view->height(), minH));
    ensureOnScreen();
    m_model->setGeometry(m_view->geometry());
}

const Note &QmlNoteWindowShell::note() const
{
    return m_model->note();
}

void QmlNoteWindowShell::setNote(const Note &note)
{
    if (!m_model)
        return;
    m_syncingEditor = true;
    m_model->setNote(note);
    if (m_editor)
        reloadEditorFromModel();
    m_syncingEditor = false;
    if (m_editor)
        syncEditorFormatStateToModel();
    if (m_aiPopup)
        m_aiPopup->setNoteColor(m_model->noteColor(), m_model->customColor());
}

void QmlNoteWindowShell::setDefaultFontFamily(const QString &family)
{
    if (m_model)
        m_model->setDefaultFontFamily(family);
}

void QmlNoteWindowShell::setSaveState(const QString &state)
{
    if (m_model)
        m_model->setSaveState(state);
}

void QmlNoteWindowShell::setAllowClose(bool allow)
{
    m_allowClose = allow;
}

Note QmlNoteWindowShell::snapshot() const
{
    // Always pull the latest editor content (including legacy migration output)
    // before taking a snapshot.
    const_cast<QmlNoteWindowShell *>(this)->syncEditorContentToModel(true);
    return m_model ? m_model->snapshot() : Note();
}

void QmlNoteWindowShell::suspendSaving()
{
    m_saveSuspended = true;
    if (m_geometryTimer)
        m_geometryTimer->stop();
    if (m_contentSaveTimer)
        m_contentSaveTimer->stop();
    if (m_model)
        m_model->suspendSaving();
}

void QmlNoteWindowShell::flushSave()
{
    if (m_geometryTimer)
        m_geometryTimer->stop();
    if (m_contentSaveTimer)
        m_contentSaveTimer->stop();
    syncEditorContentToModel();
    if (m_model)
        m_model->flushSave();
}

void QmlNoteWindowShell::beginExternalDialog()
{
    if (m_externalDialogCount == 0) {
        m_externalDialogImageTarget = QTextCursor();
        if (m_editor)
            m_externalDialogImageTarget = m_editor->imageSelectionTarget();
        // Native dialogs own focus while open; drop any transient focus grace
        // so its timeout cannot deactivate the note during the dialog.
        clearFocusRestoreGuard();
    }
    ++m_externalDialogCount;
}

void QmlNoteWindowShell::endExternalDialog()
{
    if (m_externalDialogCount <= 0)
        return;
    --m_externalDialogCount;
    if (m_externalDialogCount > 0)
        return;
    const QTextCursor imageTarget = m_externalDialogImageTarget;
    m_externalDialogImageTarget = QTextCursor();
    if (m_editor && !imageTarget.isNull())
        m_editor->restoreImageSelection(imageTarget);
    if (m_model && m_model->active() && m_view && m_view->isVisible()) {
        if (!m_view->isActive()) {
            beginFocusRestoreGuard();
            m_view->requestActivate();
        } else {
            clearFocusRestoreGuard();
        }
        if (m_model->editing() && m_editor)
            m_editor->forceActiveFocus(Qt::OtherFocusReason);
    }
}

QString QmlNoteWindowShell::normalizeLinkUrl(const QString &url) const
{
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty())
        return QString();
    for (const QChar character : trimmed) {
        if (character.isSpace() || character.unicode() < 0x20)
            return QString();
    }
    QUrl parsed(trimmed);
    if (parsed.scheme().isEmpty())
        parsed = QUrl(QStringLiteral("https://") + trimmed);
    if (!parsed.isValid())
        return QString();
    const QString scheme = parsed.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")
        && scheme != QLatin1String("mailto")) {
        return QString();
    }
    if ((scheme == QLatin1String("http") || scheme == QLatin1String("https"))
        && parsed.host().isEmpty()) {
        return QString();
    }
    if (scheme == QLatin1String("mailto") && parsed.path().isEmpty())
        return QString();
    return parsed.toString();
}

bool QmlNoteWindowShell::copyMarkdownToClipboard()
{
    if (!m_model)
        return false;
    QString markdown;
    if (m_editor) {
        markdown = m_editor->noteMarkdown();
    } else {
        QTextDocument document;
        if (!m_model->contentHtml().trimmed().isEmpty())
            document.setHtml(m_model->contentHtml());
        else
            document.setPlainText(m_model->plainText());
        markdown = document.toMarkdown();
    }
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return false;
    clipboard->setText(markdown);
    if (clipboard->text() != markdown)
        return false;
    emit markdownCopied();
    return true;
}

void QmlNoteWindowShell::showReminderPopup()
{
    if (!m_model || !m_view)
        return;
    QmlReminderPopup *popup = ensureReminderPopup();
    if (!popup || !popup->view())
        return;
    popup->setReminder(m_model->reminderAt());
    QQuickView *popupView = popup->view();
    popupView->setTransientParent(m_view);
    // Position with the shared Theme top-bar height before showing; the popup
    // view already owns its design size (360x204), so no height/offset
    // duplication or post-show geometry correction is needed.
    const QSize popupSize = popupView->size();
    const QRect anchor = geometry();
    constexpr int kReminderEdgeInset = 16;
    constexpr int kReminderTopGap = 4;
    const int x = anchor.x() + anchor.width() - kReminderEdgeInset - popupSize.width();
    const int y = anchor.y() + m_model->topBarHeight() + kReminderTopGap;
    popupView->setGeometry(x, y, popupSize.width(), popupSize.height());
    popupView->show();
    if (QGuiApplication::platformName() != QLatin1String("offscreen"))
        popupView->raise();
    if (popupView->rootObject())
        QMetaObject::invokeMethod(popupView->rootObject(), "focusDateInput");
}

void QmlNoteWindowShell::setReminder(const QDateTime &dateTime, bool fired)
{
    if (m_model)
        m_model->setReminder(dateTime, fired);
}

void QmlNoteWindowShell::setEditing(bool editing)
{
    if (m_model)
        m_model->setEditing(editing);
    if (editing)
        focusEditor();
}

NoteEditorItem *QmlNoteWindowShell::editor() const
{
    return m_editor.data();
}

bool QmlNoteWindowShell::isEditing() const
{
    return m_model && m_model->isEditing();
}

bool QmlNoteWindowShell::installEditor(QObject *editor)
{
    if (!m_view || !m_view->rootObject())
        return false;
    if (!editor) {
        teardownEditor();
        return true;
    }
    auto *noteEditor = qobject_cast<NoteEditorItem *>(editor);
    if (!noteEditor)
        return false;
    if (m_editor.data() == noteEditor) {
        syncEditorStateFromModel();
        return true;
    }
    if (m_editor)
        teardownEditor();
    m_editor = noteEditor;
    QMetaObject::invokeMethod(m_view->rootObject(), "installEditorItem",
                              Q_ARG(QVariant, QVariant::fromValue(
                                  static_cast<QQuickItem *>(noteEditor))));
    // Defensive guard for external deletion despite the ownership contract:
    // clear the QML slot and the shell pointer without touching the dying item.
    connect(noteEditor, &QObject::destroyed, this, [this] {
        m_editor = nullptr;
        if (m_view && m_view->rootObject())
            QMetaObject::invokeMethod(m_view->rootObject(), "forgetEditorItem");
    });
    setupEditor(noteEditor);
    return true;
}

void QmlNoteWindowShell::setAttachmentFileSaver(std::function<QString(const QString &)> saver)
{
    m_fileSaver = std::move(saver);
}

void QmlNoteWindowShell::setImageSaver(std::function<QString(const QImage &)> saver)
{
    m_imageSaver = std::move(saver);
}

void QmlNoteWindowShell::setAiController(AiController *controller)
{
    if (m_aiController)
        QObject::disconnect(m_aiController, nullptr, this, nullptr);
    m_aiController = controller;
    if (!m_aiController)
        return;
    connect(m_aiController, &QObject::destroyed, this, [this] { m_aiController = nullptr; });
    connect(m_aiController, &AiController::finished, this, &QmlNoteWindowShell::onAiFinished);
    connect(m_aiController, &AiController::failed, this, &QmlNoteWindowShell::onAiFailed);
}

void QmlNoteWindowShell::setAiShortcuts(const QKeySequence &translateShortcut,
                                        const QKeySequence &explainShortcut)
{
    m_aiTranslateShortcut = translateShortcut;
    m_aiExplainShortcut = explainShortcut;
}

void QmlNoteWindowShell::show()
{
    if (!m_view)
        return;
    clearFocusRestoreGuard();
    if (m_model)
        m_model->setChromeVisible(true);
    m_view->show();
    const bool offscreen = QGuiApplication::platformName() == QLatin1String("offscreen");
    if (!offscreen)
        m_view->raise();
    if (m_model) {
        Platform::Window::scheduleRefresh(m_view, Platform::Window::Role::Note,
                                          m_model->pinned());
        m_platformPinned = m_model->pinned();
        updateGeometryFromView(false);
        if (m_model->editing())
            focusEditor();
    }
}

void QmlNoteWindowShell::hide()
{
    bool hadPendingSave = false;
    if (m_geometryTimer && m_geometryTimer->isActive())
        hadPendingSave = true;
    if (m_contentSaveTimer && m_contentSaveTimer->isActive())
        hadPendingSave = true;
    if (m_geometryTimer)
        m_geometryTimer->stop();
    if (m_contentSaveTimer)
        m_contentSaveTimer->stop();
    if (hadPendingSave && !m_saveSuspended) {
        syncEditorContentToModel();
        if (m_model)
            m_model->flushSave();
    }
    resetPointerState();
    clearFocusRestoreGuard();
    dismissInteractionOverlays();
    if (m_model)
        m_model->handleHidden();
    closeTransientWindows(false);
    if (m_view)
        m_view->hide();
}

void QmlNoteWindowShell::close()
{
    if (m_view)
        m_view->close();
}

void QmlNoteWindowShell::raise()
{
    if (m_view && QGuiApplication::platformName() != QLatin1String("offscreen"))
        m_view->raise();
}

void QmlNoteWindowShell::activateWindow()
{
    if (m_view)
        m_view->requestActivate();
}

void QmlNoteWindowShell::setGeometry(const QRect &geometry)
{
    if (!m_view || !m_model || !geometry.isValid())
        return;
    QRect target = geometry;
    target.setWidth(std::max(target.width(), m_model->minWindowWidth()));
    target.setHeight(std::max(target.height(), m_model->minWindowHeight()));
    if (m_view->geometry() != target)
        m_view->setGeometry(target);
    updateGeometryFromView(false);
}

QRect QmlNoteWindowShell::geometry() const
{
    return m_view ? m_view->geometry() : QRect();
}

void QmlNoteWindowShell::move(const QPoint &position)
{
    if (!m_view)
        return;
    m_view->setPosition(position);
    updateGeometryFromView(false);
}

void QmlNoteWindowShell::resize(int width, int height)
{
    if (!m_view || !m_model)
        return;
    width = std::max(width, m_model->minWindowWidth());
    height = std::max(height, m_model->minWindowHeight());
    if (m_view->width() != width || m_view->height() != height)
        m_view->resize(width, height);
    updateGeometryFromView(false);
}

void QmlNoteWindowShell::ensureOnScreen()
{
    if (!m_view)
        return;
    const QRect current = m_view->geometry();
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->availableGeometry().intersects(current))
            return;
    }
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        const QPoint target = available.center()
            - QPoint(m_view->width() / 2, m_view->height() / 2);
        if (m_view->position() != target)
            m_view->setPosition(target);
        if (m_model)
            m_model->setGeometry(m_view->geometry());
    }
}

bool QmlNoteWindowShell::isVisible() const
{
    return m_view && m_view->isVisible();
}

QStringList QmlNoteWindowShell::loadErrors() const
{
    QStringList messages;
    if (m_view) {
        for (const QQmlError &error : m_view->errors())
            appendUnique(messages, error.toString());
    }
    if (m_reminderPopup) {
        for (const QString &error : m_reminderPopup->loadErrors())
            appendUnique(messages, error);
    }
    if (m_aiPopup) {
        for (const QString &error : m_aiPopup->loadErrors())
            appendUnique(messages, error);
    }
    return messages;
}

Qt::Edges QmlNoteWindowShell::edgesAt(const QPoint &position) const
{
    Qt::Edges edges;
    if (!m_view || !m_model)
        return edges;
    const int margin = m_model->resizeGrabMargin();
    if (position.x() <= margin)
        edges |= Qt::LeftEdge;
    if (position.x() >= m_view->width() - margin)
        edges |= Qt::RightEdge;
    if (position.y() <= margin)
        edges |= Qt::TopEdge;
    if (position.y() >= m_view->height() - margin)
        edges |= Qt::BottomEdge;
    return edges;
}

void QmlNoteWindowShell::handleStartWindowMove()
{
    if (!m_view || !m_model)
        return;
    if (!m_pressTracked) {
        m_pressGlobal = QCursor::pos();
        m_lastGlobal = m_pressGlobal;
        m_moveStartGeometry = m_view->geometry();
        m_pressTracked = true;
    }
    if (m_view->startSystemMove()) {
        m_dragging = true;
        m_systemMove = true;
        m_manualMoving = false;
        m_dragMoved = false;
        return;
    }
    // Offscreen or a window manager rejecting system moves: fall back to
    // moving the view from the tracked press global position.
    m_dragging = true;
    m_systemMove = false;
    m_manualMoving = true;
    m_dragMoved = false;
    m_moveStartGeometry = m_view->geometry();
}

void QmlNoteWindowShell::handleEndWindowMove()
{
    if (!m_view || !m_model)
        return;
    if (!m_dragging && !m_manualMoving && !m_systemMove)
        return;
    finishDrag(m_lastGlobal.isNull() ? QCursor::pos() : m_lastGlobal);
}

void QmlNoteWindowShell::snapToEdges(const QPoint &cursorPosition)
{
    if (!m_view || !m_model)
        return;
    const QPoint cursor = cursorPosition.isNull() ? QCursor::pos() : cursorPosition;
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen)
        screen = QGuiApplication::screenAt(m_view->geometry().center());
    if (!screen)
        return;
    const QRect available = screen->availableGeometry();
    const int margin = m_model->shadowMargin();
    const QRect frame = m_view->geometry();
    const QRect visual = frame.adjusted(margin, margin, -margin, -margin);
    const int threshold = 20;
    int dx = 0;
    int dy = 0;
    if (std::abs(visual.left() - available.left()) < threshold)
        dx = available.left() - visual.left();
    else if (std::abs(visual.right() - available.right()) < threshold)
        dx = available.right() - visual.right();
    if (std::abs(visual.top() - available.top()) < threshold)
        dy = available.top() - visual.top();
    else if (std::abs(visual.bottom() - available.bottom()) < threshold)
        dy = available.bottom() - visual.bottom();
    if (dx != 0 || dy != 0) {
        m_view->setPosition(frame.topLeft() + QPoint(dx, dy));
        updateGeometryFromView(false);
    }
}

void QmlNoteWindowShell::finishDrag(const QPoint &globalPosition)
{
    if (!m_view) {
        resetPointerState();
        return;
    }
    const bool wasDragging = m_dragging || m_manualMoving || m_systemMove;
    const bool moved = m_dragMoved
        || m_view->geometry().topLeft() != m_moveStartGeometry.topLeft();
    const QPoint position = globalPosition.isNull() ? QCursor::pos() : globalPosition;
    resetPointerState();
    if (!wasDragging)
        return;
    if (moved) {
        snapToEdges(position);
        updateGeometryFromView(true);
        if (m_model)
            m_model->notifyDragFinished(position);
    } else {
        updateGeometryFromView(true);
    }
}

void QmlNoteWindowShell::applyManualResize(const QPoint &globalPosition)
{
    if (!m_view)
        return;
    const QPoint delta = globalPosition - m_resizeStartGlobal;
    int left = m_resizeStartGeometry.left();
    int top = m_resizeStartGeometry.top();
    int right = m_resizeStartGeometry.right();
    int bottom = m_resizeStartGeometry.bottom();
    const int minW = m_model->minWindowWidth();
    const int minH = m_model->minWindowHeight();
    if (m_resizeEdges.testFlag(Qt::LeftEdge))
        left = std::min(left + delta.x(), right - minW + 1);
    if (m_resizeEdges.testFlag(Qt::RightEdge))
        right = std::max(left + minW - 1, right + delta.x());
    if (m_resizeEdges.testFlag(Qt::TopEdge))
        top = std::min(top + delta.y(), bottom - minH + 1);
    if (m_resizeEdges.testFlag(Qt::BottomEdge))
        bottom = std::max(top + minH - 1, bottom + delta.y());
    const QRect target(QPoint(left, top), QPoint(right, bottom));
    if (!target.isValid())
        return;
    if (m_view->geometry() != target)
        m_view->setGeometry(target);
    updateGeometryFromView(false);
}

void QmlNoteWindowShell::finishResize()
{
    if (m_view)
        updateGeometryFromView(true);
    resetPointerState();
}

void QmlNoteWindowShell::updateGeometryFromView(bool startSaveTimer)
{
    if (!m_view || !m_model)
        return;
    m_model->setGeometry(m_view->geometry());
    if (startSaveTimer && m_view->isVisible() && m_geometryTimer)
        m_geometryTimer->start();
}

void QmlNoteWindowShell::resetPointerState()
{
    m_dragging = false;
    m_manualMoving = false;
    m_systemMove = false;
    m_dragMoved = false;
    m_pressTracked = false;
    m_pressGlobal = QPoint();
    m_lastGlobal = QPoint();
    m_moveStartGeometry = QRect();
    m_manualResizing = false;
    m_resizeEdges = Qt::Edges();
    m_resizeStartGlobal = QPoint();
    m_resizeStartGeometry = QRect();
}

void QmlNoteWindowShell::applyPlatformPinned(bool pinned)
{
    m_platformPinned = pinned;
    if (!m_view)
        return;
    Platform::Window::setPinned(m_view, pinned);
    if (pinned && QGuiApplication::platformName() != QLatin1String("offscreen"))
        m_view->raise();
}

void QmlNoteWindowShell::handleCloseEvent(QCloseEvent *event)
{
    if (!m_model) {
        event->accept();
        return;
    }
    clearFocusRestoreGuard();
    cancelAiRequest();
    dismissReminderPopup(false);
    dismissInteractionOverlays();
    m_model->notifyCloseRequested();
    if (!m_allowClose) {
        m_model->requestHide();
        event->ignore();
        return;
    }
    flushSave();
    event->accept();
}

bool QmlNoteWindowShell::isEditorFocused() const
{
    if (!m_view || !m_editor)
        return false;
    QQuickItem *focus = m_view->activeFocusItem();
    if (!focus)
        return false;
    return focus == m_editor || m_editor->isAncestorOf(focus);
}

bool QmlNoteWindowShell::matchesShortcut(const QKeySequence &sequence,
                                         const QKeyEvent *event) const
{
    if (!event || sequence.isEmpty())
        return false;
    const Qt::KeyboardModifiers modifiers = event->modifiers()
        & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
    const QKeySequence pressed(QKeyCombination(modifiers, Qt::Key(event->key())));
    return pressed == sequence;
}

bool QmlNoteWindowShell::isAiPopupActive() const
{
    return m_aiPopup
        && (m_aiPopup->isVisible() || m_aiPopup->isLoading() || m_aiRequestId != 0);
}

bool QmlNoteWindowShell::handleQmlOverlayEscape()
{
    if (!m_view || !m_view->rootObject())
        return false;
    QObject *root = m_view->rootObject();
    if (root->property("contextMenuOpen").toBool()) {
        QMetaObject::invokeMethod(root, "closeContextInteraction");
        return true;
    }
    if (root->property("slashMenuOpen").toBool()
        || (m_editor && m_editor->isSlashMenuVisible())) {
        QMetaObject::invokeMethod(root, "closeSlashInteraction");
        return true;
    }
    if (root->property("linkPopupOpen").toBool()) {
        QMetaObject::invokeMethod(root, "closeLinkInteraction");
        return true;
    }
    if (root->property("findBarOpen").toBool()) {
        QMetaObject::invokeMethod(root, "closeFindInteraction");
        return true;
    }
    return false;
}

void QmlNoteWindowShell::dismissInteractionOverlays()
{
    if (!m_view || !m_view->rootObject())
        return;
    QMetaObject::invokeMethod(m_view->rootObject(), "dismissInteractionOverlays");
}

bool QmlNoteWindowShell::handleKeyPress(QKeyEvent *keyEvent)
{
    if (!m_model)
        return false;
    if (matchesShortcut(m_aiTranslateShortcut, keyEvent)) {
        triggerAiAction(AiAction::Translate);
        keyEvent->accept();
        return true;
    }
    if (matchesShortcut(m_aiExplainShortcut, keyEvent)) {
        triggerAiAction(AiAction::TranslateExplain);
        keyEvent->accept();
        return true;
    }
    if (keyEvent->key() == Qt::Key_Escape) {
        // Priority: cancel an active AI popup first (legacy NoteWindow
        // behavior), then close appearance/more panels, then close QML editor
        // interaction overlays (context menu, slash palette, link popup, find
        // bar), then let a focused injected editor consume Escape (IME/find),
        // and only then collapse the note.
        if (isAiPopupActive()) {
            cancelAiRequest();
            restoreNoteFocus();
            keyEvent->accept();
            return true;
        }
        if (m_model->appearanceOpen()) {
            m_model->closeAppearance();
            keyEvent->accept();
            return true;
        }
        if (m_model->moreMenuOpen()) {
            m_model->closeMoreMenu();
            keyEvent->accept();
            return true;
        }
        if (handleQmlOverlayEscape()) {
            keyEvent->accept();
            return true;
        }
        if (isEditorFocused())
            return false;
        m_model->handleEscape();
        keyEvent->accept();
        return true;
    }
    const Qt::KeyboardModifiers modifiers = keyEvent->modifiers();
    if (keyEvent->key() == Qt::Key_F
        && modifiers.testFlag(Qt::ControlModifier)
        && !modifiers.testFlag(Qt::AltModifier)
        && !modifiers.testFlag(Qt::MetaModifier)) {
        if (!m_editor)
            return false;
        m_editor->showFindBar();
        keyEvent->accept();
        return true;
    }
    if (keyEvent->key() == Qt::Key_K
        && modifiers.testFlag(Qt::ControlModifier)
        && !modifiers.testFlag(Qt::AltModifier)
        && !modifiers.testFlag(Qt::MetaModifier)) {
        if (!m_editor || m_editor->isReadOnly())
            return false;
        m_editor->insertLink();
        keyEvent->accept();
        return true;
    }
    if (keyEvent->key() == Qt::Key_Slash
        && modifiers.testFlag(Qt::ControlModifier)
        && !modifiers.testFlag(Qt::AltModifier)
        && !modifiers.testFlag(Qt::MetaModifier)) {
        if (!m_editor || m_editor->isReadOnly())
            return false;
        m_editor->openInsertMenu();
        if (m_view && m_view->rootObject())
            QMetaObject::invokeMethod(m_view->rootObject(), "focusSlashSearch");
        keyEvent->accept();
        return true;
    }
    if (keyEvent->key() == Qt::Key_S
        && modifiers.testFlag(Qt::ControlModifier)
        && !modifiers.testFlag(Qt::AltModifier)
        && !modifiers.testFlag(Qt::MetaModifier)) {
        if (isEditorFocused())
            return false;
        m_model->requestManualSave();
        keyEvent->accept();
        return true;
    }
    return false;
}

void QmlNoteWindowShell::setupEditor(NoteEditorItem *editor)
{
    if (!editor || !m_model)
        return;
    m_syncingEditor = true;
    editor->setPaintBackground(false);
    editor->setDefaultFontFamily(m_model->defaultFontFamily());
    editor->setNoteFontFamily(m_model->fontFamily());
    editor->setBaseFontPointSize(m_model->fontPointSize());
    editor->setNoteColor(m_model->noteColor(), m_model->customColor());
    editor->setLegacyLayout(m_model->layoutVersion() < 2);
    editor->loadHtml(m_model->contentHtml());
    editor->applyCollapsedTodos(m_model->collapsedTodos());
    editor->setChromeVisible(m_model->chromeVisible() && m_model->editing());
    editor->setEditing(m_model->editing());
    m_syncingEditor = false;

    connect(editor, &NoteEditorItem::contentChanged, this,
            &QmlNoteWindowShell::onEditorContentChanged);
    connect(editor, &NoteEditorItem::formatStateChanged, this, [this] {
        if (!m_syncingEditor)
            syncEditorFormatStateToModel();
    });
    connect(editor, &NoteEditorItem::editRequested, this, [this] {
        if (m_model)
            m_model->setEditing(true);
    });
    connect(editor, &NoteEditorItem::editFinished, this, [this] {
        if (m_model)
            m_model->finishEditing();
    });
    connect(editor, &NoteEditorItem::saveRequested, this, [this] {
        if (m_model)
            m_model->requestManualSave();
    });
    connect(editor, &NoteEditorItem::imageFileRequested, this, [this](const QString &path) {
        if (!m_fileSaver || !m_editor)
            return;
        const QString saved = m_fileSaver(path);
        if (!saved.isEmpty() && m_editor->insertImagePath(saved))
            scheduleContentSave();
    });
    connect(editor, &NoteEditorItem::imagePasted, this, [this](const QImage &image) {
        if (!m_imageSaver || !m_editor)
            return;
        const QString saved = m_imageSaver(image);
        if (!saved.isEmpty() && m_editor->insertImagePath(saved))
            scheduleContentSave();
    });
    connect(editor, &NoteEditorItem::imageInsertRequested, this,
            &QmlNoteWindowShell::imageInsertRequested);
    connect(editor, &NoteEditorItem::imageReplaceRequested, this,
            &QmlNoteWindowShell::imageReplaceRequested);
    connect(editor, &NoteEditorItem::linkInsertRequested, this,
            &QmlNoteWindowShell::linkInsertRequested);
    connect(editor, &NoteEditorItem::linkActivated, this,
            &QmlNoteWindowShell::linkActivated);
    connect(editor, &NoteEditorItem::findRequested, this,
            &QmlNoteWindowShell::findRequested);
    connect(editor, &NoteEditorItem::contextMenuRequested, this,
            &QmlNoteWindowShell::contextMenuRequested);
    connect(editor, &NoteEditorItem::slashMenuRequested, this,
            &QmlNoteWindowShell::slashMenuRequested);
    connect(editor, &NoteEditorItem::slashMenuDismissed, this,
            &QmlNoteWindowShell::slashMenuDismissed);

    // Flush migrated legacy HTML/plainText/collapsedTodos into the model even
    // though contentChanged was suppressed while m_syncingEditor was true.
    syncEditorContentToModel(true);
    syncEditorFormatStateToModel();
    if (m_model->editing())
        focusEditor();
}

void QmlNoteWindowShell::teardownEditor()
{
    m_externalDialogImageTarget = QTextCursor();
    if (!m_editor)
        return;
    NoteEditorItem *old = m_editor.data();
    m_editor = nullptr;
    QObject::disconnect(old, nullptr, this, nullptr);
    if (m_view && m_view->rootObject())
        QMetaObject::invokeMethod(m_view->rootObject(), "installEditorItem",
                                  Q_ARG(QVariant, QVariant::fromValue<QObject *>(nullptr)));
    old->setVisible(false);
    old->setParentItem(nullptr);
    delete old;
}

void QmlNoteWindowShell::reloadEditorFromModel()
{
    if (!m_editor || !m_model)
        return;
    const bool wasSyncing = m_syncingEditor;
    m_syncingEditor = true;
    m_editor->setDefaultFontFamily(m_model->defaultFontFamily());
    m_editor->setNoteFontFamily(m_model->fontFamily());
    m_editor->setBaseFontPointSize(m_model->fontPointSize());
    m_editor->setNoteColor(m_model->noteColor(), m_model->customColor());
    m_editor->setLegacyLayout(m_model->layoutVersion() < 2);
    m_editor->loadHtml(m_model->contentHtml());
    m_editor->applyCollapsedTodos(m_model->collapsedTodos());
    m_editor->setChromeVisible(m_model->chromeVisible() && m_model->editing());
    m_editor->setEditing(m_model->editing());
    m_syncingEditor = wasSyncing;
    // Legacy HTML conversion happens during loadHtml; persist the migrated
    // content back into the model so snapshots never pair old HTML with v2.
    syncEditorContentToModel(true);
}

void QmlNoteWindowShell::syncEditorStateFromModel()
{
    if (!m_editor || !m_model)
        return;
    const bool wasSyncing = m_syncingEditor;
    m_syncingEditor = true;
    m_editor->setDefaultFontFamily(m_model->defaultFontFamily());
    m_editor->setNoteFontFamily(m_model->fontFamily());
    m_editor->setBaseFontPointSize(m_model->fontPointSize());
    m_editor->setNoteColor(m_model->noteColor(), m_model->customColor());
    m_editor->setChromeVisible(m_model->chromeVisible() && m_model->editing());
    m_editor->setEditing(m_model->editing());
    m_syncingEditor = wasSyncing;
    syncEditorFormatStateToModel();
    if (m_model->editing())
        focusEditor();
}

void QmlNoteWindowShell::syncEditorFormatStateToModel()
{
    if (!m_editor || !m_model)
        return;
    const int style = m_editor->listStyle();
    const bool bullet = style == QTextListFormat::ListDisc
        || style == QTextListFormat::ListCircle
        || style == QTextListFormat::ListSquare;
    const bool number = style == QTextListFormat::ListDecimal
        || style == QTextListFormat::ListLowerAlpha
        || style == QTextListFormat::ListUpperAlpha;
    const QTextBlock block = m_editor->textCursor().block();
    const bool codeFormat = NoteEditorMetrics::isCodeCharFormat(
        m_editor->currentCharFormat());
    const bool codeBlock = NoteEditorMetrics::isCodeBlockFormat(block.blockFormat())
        || (m_editor->inCodeBlock() && !codeFormat);
    const bool inlineCode = codeFormat && !codeBlock;
    m_model->setFormatState(m_editor->bold(), m_editor->italic(),
                            m_editor->underline(), m_editor->strike(),
                            bullet, number, m_editor->inTodo(), codeBlock);
    m_model->setInlineCodeState(inlineCode);
    m_model->setTableState(m_editor->inTable());
    m_model->setTextAlignment(static_cast<int>(m_editor->textAlignment()));
}

void QmlNoteWindowShell::syncEditorContentToModel(bool force)
{
    if (!m_editor || !m_model || (m_syncingEditor && !force))
        return;
    m_model->setEditorContent(m_editor->noteHtml(), m_editor->toPlainText(),
                              m_editor->collapsedTodoIndexes());
}

void QmlNoteWindowShell::onEditorContentChanged()
{
    if (m_syncingEditor || !m_editor || !m_model)
        return;
    scheduleContentSave();
}

void QmlNoteWindowShell::scheduleContentSave()
{
    if (!m_model)
        return;
    syncEditorContentToModel();
    if (m_saveSuspended)
        return;
    m_model->setSaveState(QStringLiteral("保存中"));
    if (m_contentSaveTimer)
        m_contentSaveTimer->start();
}

void QmlNoteWindowShell::applyModelColorToEditor()
{
    if (!m_model)
        return;
    if (m_aiPopup)
        m_aiPopup->setNoteColor(m_model->noteColor(), m_model->customColor());
    if (!m_editor || m_syncingEditor)
        return;
    const bool wasSyncing = m_syncingEditor;
    m_syncingEditor = true;
    m_editor->setNoteColor(m_model->noteColor(), m_model->customColor());
    m_syncingEditor = wasSyncing;
    // Palette changes rewrite text ink/anchor colors in the live document;
    // persist that updated HTML back into the model before the immediate
    // saveNow() triggered by the palette setter snapshots it.
    syncEditorContentToModel(true);
}

void QmlNoteWindowShell::applyModelFontsToEditor()
{
    if (!m_editor || !m_model || m_syncingEditor)
        return;
    const bool wasSyncing = m_syncingEditor;
    m_syncingEditor = true;
    m_editor->setDefaultFontFamily(m_model->defaultFontFamily());
    m_editor->setNoteFontFamily(m_model->fontFamily());
    m_editor->setBaseFontPointSize(m_model->fontPointSize());
    m_syncingEditor = wasSyncing;
    // Font family/size changes rewrite live document runs; write the new
    // HTML back so immediate saves (and later debounced edits) stay in sync.
    syncEditorContentToModel(true);
    syncEditorFormatStateToModel();
}

void QmlNoteWindowShell::applyModelEditingToEditor()
{
    if (!m_editor || !m_model || m_syncingEditor)
        return;
    const bool wasSyncing = m_syncingEditor;
    m_syncingEditor = true;
    m_editor->setChromeVisible(m_model->chromeVisible() && m_model->editing());
    m_editor->setEditing(m_model->editing());
    m_syncingEditor = wasSyncing;
    if (m_model->editing())
        focusEditor();
}

void QmlNoteWindowShell::applyEditorAction(int action)
{
    if (!m_editor)
        return;
    switch (static_cast<NoteWindowViewModel::Action>(action)) {
    case NoteWindowViewModel::Action::InsertMenu:
        m_editor->openInsertMenu();
        if (m_view && m_view->rootObject())
            QMetaObject::invokeMethod(m_view->rootObject(), "focusSlashSearch");
        break;
    case NoteWindowViewModel::Action::Bold:
        m_editor->toggleBold();
        break;
    case NoteWindowViewModel::Action::Italic:
        m_editor->toggleItalic();
        break;
    case NoteWindowViewModel::Action::Underline:
        m_editor->toggleUnderline();
        break;
    case NoteWindowViewModel::Action::Strike:
        m_editor->toggleStrike();
        break;
    case NoteWindowViewModel::Action::BulletList:
        m_editor->toggleBulletList();
        break;
    case NoteWindowViewModel::Action::NumberList:
        m_editor->toggleNumberList();
        break;
    case NoteWindowViewModel::Action::Todo:
        m_editor->toggleTodo();
        break;
    case NoteWindowViewModel::Action::InlineCode:
        m_editor->toggleInlineCode();
        break;
    case NoteWindowViewModel::Action::CodeBlock:
        m_editor->toggleCodeBlock();
        break;
    case NoteWindowViewModel::Action::Link:
        m_editor->insertLink();
        break;
    case NoteWindowViewModel::Action::Image:
        emit imageInsertRequested();
        break;
    case NoteWindowViewModel::Action::Undo:
        m_editor->undo();
        break;
    case NoteWindowViewModel::Action::Redo:
        m_editor->redo();
        break;
    case NoteWindowViewModel::Action::HorizontalRule:
        m_editor->insertHorizontalRule();
        break;
    case NoteWindowViewModel::Action::ClearFormat:
        m_editor->clearFormatting();
        break;
    }
    syncEditorFormatStateToModel();
}

void QmlNoteWindowShell::applyEditorTableAction(int action)
{
    if (!m_editor)
        return;
    switch (action) {
    case 0:
        m_editor->insertTable(3, 3);
        break;
    case 1:
        m_editor->addTableRowAfter();
        break;
    case 2:
        m_editor->addTableColumnAfter();
        break;
    case 3:
        m_editor->toggleTableHeaderRow();
        break;
    case 4:
        m_editor->deleteTableRow();
        break;
    case 5:
        m_editor->deleteTableColumn();
        break;
    case 6:
        m_editor->deleteTable();
        break;
    default:
        break;
    }
    syncEditorFormatStateToModel();
}

void QmlNoteWindowShell::focusEditor()
{
    if (m_editor && m_editor->window()) {
        m_editor->forceActiveFocus(Qt::OtherFocusReason);
        return;
    }
    if (m_view && m_view->rootObject())
        QMetaObject::invokeMethod(m_view->rootObject(), "focusEditor");
}

void QmlNoteWindowShell::restoreNoteFocus()
{
    if (!m_view || !m_view->isVisible())
        return;
    if (!m_model || !m_model->active())
        return;
    const QWindow *focus = QGuiApplication::focusWindow();
    // An owned popup pointer is accepted even when it is currently hiding;
    // focusWindow may stay pointed at the popup during the close transition.
    const bool ownedFocus = !focus || focus == m_view || isOwnPopupWindow(focus);
    if (!ownedFocus)
        return;
    if (!m_view->isActive()) {
        // Activation is asynchronous on real platforms. Keep the note's
        // logical active/editing state guarded for a short grace period until
        // the focus transition ends.
        beginFocusRestoreGuard();
        m_view->requestActivate();
    } else {
        clearFocusRestoreGuard();
    }
    if (QGuiApplication::platformName() != QLatin1String("offscreen"))
        m_view->raise();
    if (m_editor && m_model && m_model->editing())
        m_editor->forceActiveFocus(Qt::OtherFocusReason);
    else
        focusEditor();
}

bool QmlNoteWindowShell::isOwnPopupWindow(const QWindow *window) const
{
    if (!window)
        return false;
    if (m_aiPopup && m_aiPopup->view() == window)
        return true;
    if (m_reminderPopup && m_reminderPopup->view() == window)
        return true;
    return false;
}

bool QmlNoteWindowShell::isPopupFocusWindow() const
{
    // Deliberately match the popup pointer without checking isVisible():
    // during hide/close transitions focusWindow can still point at our
    // already hidden popup and the note must stay logically active.
    return isOwnPopupWindow(QGuiApplication::focusWindow());
}

void QmlNoteWindowShell::beginFocusRestoreGuard()
{
    m_pendingFocusRestore = true;
    if (m_focusRestoreTimer)
        m_focusRestoreTimer->start();
}

void QmlNoteWindowShell::clearFocusRestoreGuard()
{
    m_pendingFocusRestore = false;
    if (m_focusRestoreTimer)
        m_focusRestoreTimer->stop();
}

void QmlNoteWindowShell::handleWindowFocusChanged()
{
    applyWindowFocusState(QGuiApplication::focusWindow());
}

void QmlNoteWindowShell::applyWindowFocusState(const QWindow *focus, bool forceInactive)
{
    if (!m_model || !m_view)
        return;
    if (!forceInactive && m_view->isActive()) {
        clearFocusRestoreGuard();
        if (!m_model->active())
            m_model->setActive(true);
        return;
    }

    const bool ownFocus = focus && (focus == m_view || isOwnPopupWindow(focus));
    if (ownFocus) {
        // Our popup (even while hiding) or the note window itself holds focus:
        // keep the note logically active/editing. Do not resurrect a note that
        // was already intentionally deactivated (hide/close).
        if (m_model->active())
            m_model->holdActiveForPopup();
        return;
    }

    if (m_externalDialogCount > 0) {
        // A native modal dialog (for example the image file picker) owns OS
        // focus. Keep the note logically active/editing and its document
        // editable until the provider callback ends the dialog guard.
        if (m_model->active())
            m_model->holdActiveForPopup();
        return;
    }

    if (m_pendingFocusRestore) {
        // During the short restore grace only a null focus stays guarded
        // (popup close transition). Any non-own focus window cancels the grace.
        if (!focus)
            return;
        clearFocusRestoreGuard();
    }

    // Non-pending null focus (e.g. switching to another app/desktop on
    // X11/Windows), hidden external focus or a visible external window all
    // represent real deactivation.
    clearFocusRestoreGuard();
    if (m_model->active())
        m_model->setActive(false);
    closeTransientWindows(false);
    dismissInteractionOverlays();
}

void QmlNoteWindowShell::closeTransientWindows(bool restoreReminderFocus)
{
    cancelAiRequest();
    dismissReminderPopup(restoreReminderFocus);
}

void QmlNoteWindowShell::dismissReminderPopup(bool restoreFocus)
{
    if (!m_reminderPopup || !m_reminderPopup->view()
        || !m_reminderPopup->view()->isVisible()) {
        return;
    }
    const bool previous = m_reminderRestoreFocusOnDismiss;
    m_reminderRestoreFocusOnDismiss = restoreFocus;
    m_reminderPopup->dismiss();
    m_reminderRestoreFocusOnDismiss = previous;
    if (m_model)
        m_model->refreshReminderState();
}

QmlReminderPopup *QmlNoteWindowShell::ensureReminderPopup()
{
    if (m_reminderPopup)
        return m_reminderPopup;
    m_reminderPopup = new QmlReminderPopup(this);
    if (m_reminderPopup->view()) {
        m_reminderPopup->view()->installEventFilter(this);
        connect(m_reminderPopup->view(), &QWindow::activeChanged, this, [this] {
            handleWindowFocusChanged();
        });
    }
    connect(m_reminderPopup, &QmlReminderPopup::reminderSet, this,
            [this](const QDateTime &dateTime) {
                if (m_model)
                    m_model->applyReminder(dateTime);
                if (m_model && m_model->active())
                    restoreNoteFocus();
            });
    connect(m_reminderPopup, &QmlReminderPopup::reminderCleared, this, [this] {
        if (m_model)
            m_model->clearReminder();
        if (m_model && m_model->active())
            restoreNoteFocus();
    });
    connect(m_reminderPopup, &QmlReminderPopup::dismissed, this, [this] {
        if (m_model)
            m_model->refreshReminderState();
        if (m_reminderRestoreFocusOnDismiss)
            restoreNoteFocus();
    });
    return m_reminderPopup;
}

QmlAiResultPopup *QmlNoteWindowShell::ensureAiPopup() const
{
    if (m_aiPopup)
        return m_aiPopup;
    auto *self = const_cast<QmlNoteWindowShell *>(this);
    m_aiPopup = new QmlAiResultPopup(self);
    if (m_aiPopup->view()) {
        m_aiPopup->view()->installEventFilter(self);
        connect(m_aiPopup->view(), &QWindow::activeChanged, self, [self] {
            self->handleWindowFocusChanged();
        });
    }
    if (m_model)
        m_aiPopup->setNoteColor(m_model->noteColor(), m_model->customColor());
    connect(m_aiPopup, &QmlAiResultPopup::copyRequested, self, [self] {
        if (self->m_aiResultMarkdown.trimmed().isEmpty())
            return;
        if (QClipboard *clipboard = QGuiApplication::clipboard())
            clipboard->setText(self->m_aiResultMarkdown);
        self->closeAiPopup();
        self->restoreNoteFocus();
    });
    connect(m_aiPopup, &QmlAiResultPopup::replaceRequested, self,
            &QmlNoteWindowShell::applyAiResult);
    connect(m_aiPopup, &QmlAiResultPopup::cancelRequested, self, [self] {
        if (self->m_aiRequestId != 0
            || (self->m_aiPopup && self->m_aiPopup->isLoading())) {
            self->cancelAiRequest();
        } else {
            self->closeAiPopup();
        }
        self->restoreNoteFocus();
    });
    return m_aiPopup;
}

QmlAiResultPopup *QmlNoteWindowShell::aiPopup() const
{
    return ensureAiPopup();
}

void QmlNoteWindowShell::triggerAiAction(AiAction action)
{
    QmlAiResultPopup *popup = ensureAiPopup();
    if (!m_editor || !popup)
        return;
    if (m_aiRequestId != 0 || (popup->isVisible() && popup->isLoading()))
        cancelAiRequest();
    else if (popup->isVisible())
        closeAiPopup();

    auto showHint = [this, action, popup](const QString &message) {
        m_aiAction = action;
        m_aiSelection = QTextCursor();
        m_aiSelectedText.clear();
        m_aiResultMarkdown.clear();
        popup->showHint(message);
        showAiPopupAtSelection();
    };

    const QTextCursor selection = m_editor->textCursor();
    if (!selection.hasSelection()) {
        showHint(action == AiAction::Translate
                     ? QStringLiteral("请先选中要翻译的文本")
                     : QStringLiteral("请先选中要翻译或讲解的文本"));
        return;
    }
    const QString selectedText = normalizedSelectionText(selection);
    if (selectedText.trimmed().isEmpty()) {
        showHint(QStringLiteral("请先选中非空文本"));
        return;
    }
    if (!m_aiController) {
        showHint(QStringLiteral("AI 助手未初始化"));
        return;
    }

    m_aiAction = action;
    m_aiSelection = selection;
    m_aiSelectedText = selectedText;
    m_aiResultMarkdown.clear();
    popup->showLoading(action);
    showAiPopupAtSelection();
    m_aiRequestId = m_aiController->request(action, selectedText);
}

void QmlNoteWindowShell::showAiPopupAtSelection()
{
    if (!m_aiPopup || !m_editor || !m_view)
        return;
    const QTextCursor anchorCursor =
        m_aiSelection.isNull() ? m_editor->textCursor() : m_aiSelection;
    const QRectF cursorRect = m_editor->cursorRect(anchorCursor);
    const QPointF scenePoint = m_editor->mapToScene(cursorRect.bottomLeft());
    const QPoint globalAnchor = m_view->position() + scenePoint.toPoint();
    QScreen *screen = QGuiApplication::screenAt(globalAnchor);
    if (!screen && m_view)
        screen = m_view->screen();
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect bounds = screen ? screen->availableGeometry() : QRect();
    if (QQuickView *popupView = m_aiPopup->view())
        popupView->setTransientParent(m_view);
    m_aiPopup->placeNear(globalAnchor, bounds);
    m_aiPopup->show();
    if (QGuiApplication::platformName() != QLatin1String("offscreen"))
        m_aiPopup->raise();
}

void QmlNoteWindowShell::closeAiPopup()
{
    if (m_aiPopup)
        m_aiPopup->hide();
    m_aiResultMarkdown.clear();
    m_aiSelectedText.clear();
    m_aiSelection = QTextCursor();
}

void QmlNoteWindowShell::cancelAiRequest()
{
    if (m_aiRequestId != 0 && m_aiController) {
        const quint64 requestId = m_aiRequestId;
        m_aiRequestId = 0;
        m_aiController->cancel(requestId);
    }
    closeAiPopup();
}

void QmlNoteWindowShell::applyAiResult()
{
    if (!m_editor || !m_aiPopup)
        return;
    if (m_aiAction == AiAction::TranslateExplain)
        return;
    if (m_aiResultMarkdown.trimmed().isEmpty())
        return;
    if (m_aiSelection.isNull() || m_aiSelectedText.isEmpty()) {
        m_aiPopup->showError(m_aiAction, QStringLiteral("选区已不可用，请重新选择"));
        return;
    }
    if (normalizedSelectionText(m_aiSelection) != m_aiSelectedText) {
        m_aiPopup->showError(m_aiAction, QStringLiteral("选区内容已变化，请重新选择后再试"));
        return;
    }
    if (m_model && !m_model->editing())
        m_model->setEditing(true);
    m_editor->setTextCursor(m_aiSelection);
    m_editor->replaceSelectionWithMarkdown(m_aiResultMarkdown);
    scheduleContentSave();
    closeAiPopup();
    restoreNoteFocus();
}

void QmlNoteWindowShell::onAiFinished(quint64 requestId, AiAction action,
                                      const QString &markdown)
{
    if (requestId == 0 || requestId != m_aiRequestId)
        return;
    m_aiRequestId = 0;
    m_aiResultMarkdown = markdown;
    if (!m_aiPopup)
        return;
    m_aiPopup->showResult(action, markdown);
}

void QmlNoteWindowShell::onAiFailed(quint64 requestId, AiAction action, AiError error,
                                    const QString &message)
{
    if (requestId == 0 || requestId != m_aiRequestId)
        return;
    m_aiRequestId = 0;
    if (error == AiError::Cancelled)
        return;
    m_aiResultMarkdown.clear();
    if (!m_aiPopup)
        return;
    m_aiPopup->showError(action, message);
}

bool QmlNoteWindowShell::eventFilter(QObject *watched, QEvent *event)
{
    if (m_reminderPopup && watched == m_reminderPopup->view()) {
        if (event->type() == QEvent::Close) {
            const bool restore = m_model && m_model->active()
                && m_view && m_view->isVisible();
            if (m_reminderPopup->view()->isVisible())
                dismissReminderPopup(restore);
            else
                m_reminderPopup->view()->hide();
            if (m_model)
                m_model->refreshReminderState();
            event->accept();
            return true;
        }
        if (event->type() == QEvent::Hide) {
            if (m_model)
                m_model->refreshReminderState();
            if (m_reminderRestoreFocusOnDismiss && m_view && m_view->isVisible()
                && m_model && m_model->active()) {
                const QWindow *focus = QGuiApplication::focusWindow();
                if (!focus || !focus->isVisible())
                    restoreNoteFocus();
            }
            return false;
        }
        return false;
    }
    if (m_aiPopup && watched == m_aiPopup->view()) {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                cancelAiRequest();
                restoreNoteFocus();
                keyEvent->accept();
                return true;
            }
        }
        if (event->type() == QEvent::Close) {
            cancelAiRequest();
            if (m_model && m_model->active())
                restoreNoteFocus();
            event->accept();
            return true;
        }
        return false;
    }
    if (watched != m_view)
        return QObject::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            break;
        resetPointerState();
        m_pressGlobal = mouse->globalPosition().toPoint();
        m_lastGlobal = m_pressGlobal;
        m_moveStartGeometry = m_view->geometry();
        m_pressTracked = true;
        const Qt::Edges edges = edgesAt(mouse->position().toPoint());
        if (edges != Qt::Edges()) {
            if (!m_view->startSystemResize(edges)) {
                m_manualResizing = true;
                m_resizeEdges = edges;
                m_resizeStartGlobal = m_pressGlobal;
                m_resizeStartGeometry = m_view->geometry();
            } else {
                m_manualResizing = false;
            }
            return true;
        }
        return false;
    }
    case QEvent::MouseMove: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        const QPoint global = mouse->globalPosition().toPoint();
        if (m_manualResizing) {
            m_lastGlobal = global;
            applyManualResize(global);
            return true;
        }
        if (m_manualMoving) {
            if (!(mouse->buttons() & Qt::LeftButton)) {
                finishDrag(global);
                return false;
            }
            m_lastGlobal = global;
            const QPoint delta = global - m_pressGlobal;
            const QPoint target = m_moveStartGeometry.topLeft() + delta;
            if (m_view->position() != target) {
                m_view->setPosition(target);
                m_dragMoved = true;
            }
            return true;
        }
        if (m_dragging && m_systemMove)
            m_lastGlobal = global;
        const Qt::Edges edges = edgesAt(mouse->position().toPoint());
        if (edges != Qt::Edges()) {
            m_view->setCursor(QCursor(cursorForEdges(edges)));
            m_edgeCursorActive = true;
            return true;
        }
        if (m_edgeCursorActive) {
            m_view->unsetCursor();
            m_edgeCursorActive = false;
        }
        return false;
    }
    case QEvent::MouseButtonRelease: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            break;
        if (m_manualResizing) {
            finishResize();
            return true;
        }
        if (m_dragging || m_manualMoving) {
            m_lastGlobal = mouse->globalPosition().toPoint();
            finishDrag(m_lastGlobal);
            return false;
        }
        m_pressTracked = false;
        m_moveStartGeometry = QRect();
        return false;
    }
    case QEvent::Move:
    case QEvent::Resize:
        updateGeometryFromView(true);
        return false;
    case QEvent::Show:
        if (m_model)
            updateGeometryFromView(false);
        return false;
    case QEvent::Hide:
        resetPointerState();
        if (m_model)
            m_model->handleHidden();
        closeTransientWindows(false);
        return false;
    case QEvent::Close:
        handleCloseEvent(static_cast<QCloseEvent *>(event));
        return !m_allowClose;
    case QEvent::KeyPress:
        return handleKeyPress(static_cast<QKeyEvent *>(event));
    case QEvent::Enter:
        if (m_model && m_view && m_view->isVisible())
            m_model->setChromeVisible(true);
        return false;
    case QEvent::Leave:
        if (m_edgeCursorActive) {
            m_view->unsetCursor();
            m_edgeCursorActive = false;
        }
        if (m_externalDialogCount == 0 && m_model && m_view && !m_view->isActive()
            && m_view->isVisible()) {
            m_model->setChromeVisible(false);
        }
        return false;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}
