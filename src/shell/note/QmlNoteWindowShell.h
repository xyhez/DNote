#pragma once

#include "ai/AiTypes.h"
#include "model/Note.h"

#include <QDateTime>
#include <QImage>
#include <QKeySequence>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTextCursor>

#include <functional>

class AiController;
class NoteEditorItem;
class NoteWindowViewModel;
class QCloseEvent;
class QEvent;
class QKeyEvent;
class QQuickView;
class QmlAiResultPopup;
class QmlReminderPopup;
class QTimer;
class QWindow;

/**
 * @brief QQuickView host for the QML note window shell.
 *
 * Owns the transparent frameless window, geometry save/restore, drag and
 * eight-direction resize fallbacks, pinned platform state, optional
 * NoteEditorItem integration, reminder popup, AI popup and the bridging of
 * NoteWindowViewModel signals to the legacy NoteWindow API used by NoteManager.
 * It never performs database, file or network access.
 */
class QmlNoteWindowShell : public QObject
{
    Q_OBJECT

public:
    explicit QmlNoteWindowShell(const Note &note, QObject *parent = nullptr);
    ~QmlNoteWindowShell() override;

    const Note &note() const;
    void setNote(const Note &note);
    void setDefaultFontFamily(const QString &family);
    void setSaveState(const QString &state);
    void setAllowClose(bool allow);
    bool allowClose() const { return m_allowClose; }
    Note snapshot() const;
    void suspendSaving();
    void flushSave();
    void showReminderPopup();
    void setReminder(const QDateTime &dateTime, bool fired = false);
    void setEditing(bool editing);
    bool isEditing() const;

    /**
     * @brief Installs a NoteEditorItem into the QML editorSlot.
     *
     * Ownership of a non-null editor transfers to this shell: the item is
     * reparented into editorSlot and is deleted by installEditor(nullptr), by a
     * later installEditor() replacement, or by shell destruction. Passing
     * nullptr destroys the current editor and restores the read-only
     * placeholder. Returns false when editor is neither null nor a
     * NoteEditorItem; in that case the placeholder/current editor is unchanged.
     * If an installed editor is deleted externally anyway, its destroyed
     * signal clears the shell pointer and restores the placeholder.
     */
    Q_INVOKABLE bool installEditor(QObject *editor);
    NoteEditorItem *editor() const;

    /**
     * @brief Guards logical editing state while a native modal dialog owns focus.
     *
     * Reference counted. The first begin captures a selected image target so
     * the image replacement callback can still address the original picture
     * after focus loss clears the transient editor selection. end() restores
     * the target and returns focus to the note before the dialog callback
     * mutates the document.
     */
    void beginExternalDialog();
    void endExternalDialog();
    bool externalDialogActive() const { return m_externalDialogCount > 0; }

    /**
     * @brief Sets the saver callback for image file paths requested by the editor.
     */
    void setAttachmentFileSaver(std::function<QString(const QString &)> saver);

    /**
     * @brief Sets the saver callback for pasted QImages.
     */
    void setImageSaver(std::function<QString(const QImage &)> saver);

    /**
     * @brief Connects AI requests to the shared controller.
     */
    void setAiController(AiController *controller);

    /**
     * @brief Updates the two window-scoped AI action shortcuts.
     */
    void setAiShortcuts(const QKeySequence &translateShortcut,
                        const QKeySequence &explainShortcut);

    /**
     * @brief Returns the floating AI result card, creating it on demand.
     */
    QmlAiResultPopup *aiPopup() const;

    /**
     * @brief Returns the reminder popup, or null before it is first shown.
     */
    QmlReminderPopup *reminderPopup() const { return m_reminderPopup; }

    /**
     * @brief Normalizes and validates a link URL against the editor whitelist.
     *
     * Accepts only http, https and mailto links (adding https:// when the
     * scheme is omitted), matching the editor/core safe-link policy.
     */
    Q_INVOKABLE QString normalizeLinkUrl(const QString &url) const;

    /**
     * @brief Copies the current note Markdown to the system clipboard.
     */
    Q_INVOKABLE bool copyMarkdownToClipboard();

    void show();
    void hide();
    void close();
    void raise();
    void activateWindow();
    void setGeometry(const QRect &geometry);
    QRect geometry() const;
    QRect frameGeometry() const { return geometry(); }
    void move(const QPoint &position);
    void resize(int width, int height);
    void ensureOnScreen();

    bool isVisible() const;
    bool platformPrepared() const { return m_platformPrepared; }
    bool platformPinned() const { return m_platformPinned; }
    QQuickView *view() const { return m_view; }
    NoteWindowViewModel *model() const { return m_model; }
    QStringList loadErrors() const;
    QStringList warnings() const { return m_warnings; }

signals:
    // Legacy NoteWindow public signals.
    void saveRequested(const Note &note);
    void manualSaveRequested(const QString &noteId);
    void newNoteRequested();
    void hideRequested(const QString &id);
    void storeRequested(const QString &id);
    void collapseRequested(const QString &id);
    void reminderChanged(const QString &id, const QDateTime &dateTime);
    void windowActivated(const QString &id);
    void dragFinished(const QString &id, const QPoint &globalPosition);
    void markdownCopied();
    void closeRequested();

    // Toolbar / editor integration signals.
    void actionTriggered(int action);
    void insertMenuRequested();
    void tableActionRequested(int action);
    void alignmentRequested(int alignment);
    void highlightRequested(const QColor &color);
    void textColorRequested(const QColor &color);
    void reminderRequested();
    void appearanceRequested();
    void imageInsertRequested();
    void imageReplaceRequested();
    void linkInsertRequested();
    void linkActivated(const QString &href);
    void findRequested();
    void contextMenuRequested(const QPointF &position);
    void slashMenuRequested();
    void slashMenuDismissed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Qt::Edges edgesAt(const QPoint &position) const;
    void handleStartWindowMove();
    void handleEndWindowMove();
    void finishDrag(const QPoint &globalPosition);
    void snapToEdges(const QPoint &cursorPosition);
    void applyManualResize(const QPoint &globalPosition);
    void finishResize();
    void updateGeometryFromView(bool startSaveTimer);
    void resetPointerState();
    bool isOwnPopupWindow(const QWindow *window) const;
    bool isPopupFocusWindow() const;
    void handleWindowFocusChanged();
    void applyWindowFocusState(const QWindow *focus, bool forceInactive = false);
    void beginFocusRestoreGuard();
    void clearFocusRestoreGuard();
    void closeTransientWindows(bool restoreReminderFocus = false);
    void dismissReminderPopup(bool restoreFocus);
    void applyInitialGeometry(const Note &note);
    void applyPlatformPinned(bool pinned);
    void handleCloseEvent(QCloseEvent *event);
    bool handleKeyPress(QKeyEvent *event);
    bool isEditorFocused() const;
    bool matchesShortcut(const QKeySequence &sequence, const QKeyEvent *event) const;
    bool isAiPopupActive() const;
    bool handleQmlOverlayEscape();
    void dismissInteractionOverlays();

    void setupEditor(NoteEditorItem *editor);
    void teardownEditor();
    void reloadEditorFromModel();
    void syncEditorStateFromModel();
    void syncEditorFormatStateToModel();
    void syncEditorContentToModel(bool force = false);
    void onEditorContentChanged();
    void scheduleContentSave();
    void applyModelColorToEditor();
    void applyModelFontsToEditor();
    void applyModelEditingToEditor();
    void applyEditorAction(int action);
    void applyEditorTableAction(int action);
    void focusEditor();
    void restoreNoteFocus();

    QmlReminderPopup *ensureReminderPopup();
    QmlAiResultPopup *ensureAiPopup() const;
    void triggerAiAction(AiAction action);
    void showAiPopupAtSelection();
    void closeAiPopup();
    void cancelAiRequest();
    void applyAiResult();
    void onAiFinished(quint64 requestId, AiAction action, const QString &markdown);
    void onAiFailed(quint64 requestId, AiAction action, AiError error, const QString &message);

    NoteWindowViewModel *m_model = nullptr;
    QQuickView *m_view = nullptr;
    QPointer<NoteEditorItem> m_editor;
    QTimer *m_geometryTimer = nullptr;
    QTimer *m_contentSaveTimer = nullptr;
    QTimer *m_focusRestoreTimer = nullptr;
    QStringList m_warnings;
    bool m_syncingEditor = false;
    bool m_saveSuspended = false;

    mutable QmlAiResultPopup *m_aiPopup = nullptr;
    QmlReminderPopup *m_reminderPopup = nullptr;
    AiController *m_aiController = nullptr;
    QKeySequence m_aiTranslateShortcut = QKeySequence(QStringLiteral("Alt+4"));
    QKeySequence m_aiExplainShortcut = QKeySequence(QStringLiteral("Alt+5"));
    quint64 m_aiRequestId = 0;
    AiAction m_aiAction = AiAction::Translate;
    QTextCursor m_aiSelection;
    QString m_aiSelectedText;
    QString m_aiResultMarkdown;
    std::function<QString(const QString &)> m_fileSaver;
    std::function<QString(const QImage &)> m_imageSaver;

    bool m_allowClose = false;
    bool m_platformPrepared = false;
    bool m_platformPinned = false;
    bool m_reminderRestoreFocusOnDismiss = true;
    bool m_pendingFocusRestore = false;
    int m_externalDialogCount = 0;
    QTextCursor m_externalDialogImageTarget;

    friend class TestQmlNoteShell;

    bool m_dragging = false;
    bool m_manualMoving = false;
    bool m_systemMove = false;
    bool m_dragMoved = false;
    bool m_pressTracked = false;
    QPoint m_pressGlobal;
    QPoint m_lastGlobal;
    QRect m_moveStartGeometry;

    bool m_manualResizing = false;
    Qt::Edges m_resizeEdges;
    QPoint m_resizeStartGlobal;
    QRect m_resizeStartGeometry;
    bool m_edgeCursorActive = false;
};
