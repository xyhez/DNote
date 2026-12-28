#pragma once

#include "model/Note.h"
#include "theme/Theme.h"

#include <QColor>
#include <QDateTime>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVariantList>

#include <functional>

/**
 * @brief Observable state and action facade for the QML note window shell.
 *
 * The model mirrors the public data and signals of the legacy Widgets
 * NoteWindow while staying free of database, file system, network and platform
 * window access. The shell host wires the action signals to platform/window
 * integration and Phase 3 wires editor actions to NoteEditorItem.
 */
class NoteWindowViewModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString noteId READ noteId NOTIFY noteIdChanged)
    Q_PROPERTY(int layoutVersion READ layoutVersion NOTIFY layoutVersionChanged)
    Q_PROPERTY(QString displayTitle READ displayTitle NOTIFY contentChanged)
    Q_PROPERTY(QString plainText READ plainText NOTIFY contentChanged)
    Q_PROPERTY(QString contentHtml READ contentHtml NOTIFY contentChanged)
    Q_PROPERTY(QString effectiveFontFamily READ effectiveFontFamily
                   NOTIFY effectiveFontFamilyChanged)
    Q_PROPERTY(int color READ colorIndex NOTIFY colorChanged)
    Q_PROPERTY(QString customColor READ customColor NOTIFY colorChanged)
    Q_PROPERTY(bool hasCustomColor READ hasCustomColor NOTIFY colorChanged)
    Q_PROPERTY(QColor paperColor READ paperColor NOTIFY colorChanged)
    Q_PROPERTY(QColor topBarColor READ topBarColor NOTIFY colorChanged)
    Q_PROPERTY(QColor inkColor READ inkColor NOTIFY colorChanged)
    Q_PROPERTY(QColor secondaryColor READ secondaryColor NOTIFY colorChanged)
    Q_PROPERTY(QColor mutedColor READ mutedColor NOTIFY colorChanged)
    Q_PROPERTY(QColor separatorColor READ separatorColor NOTIFY colorChanged)
    Q_PROPERTY(QColor linkColor READ linkColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectionTextColor READ selectionTextColor NOTIFY colorChanged)
    Q_PROPERTY(QColor cardColor READ cardColor NOTIFY fillColorChanged)
    Q_PROPERTY(QColor topBarFillColor READ topBarFillColor NOTIFY fillColorChanged)
    Q_PROPERTY(QColor borderColor READ borderColor NOTIFY borderColorChanged)
    Q_PROPERTY(QVariantList colorPresets READ colorPresets CONSTANT)
    Q_PROPERTY(QVariantList fontSizePresets READ fontSizePresets CONSTANT)
    Q_PROPERTY(QVariantList highlightColors READ highlightColors CONSTANT)
    Q_PROPERTY(QVariantList textColorPresets READ textColorPresets CONSTANT)
    Q_PROPERTY(bool pinned READ pinned NOTIFY pinnedChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(QRect geometry READ geometry WRITE setGeometry NOTIFY geometryChanged)
    Q_PROPERTY(int fontPointSize READ fontPointSize WRITE setFontPointSize
                   NOTIFY fontPointSizeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily
                   NOTIFY fontFamilyChanged)
    Q_PROPERTY(QString defaultFontFamily READ defaultFontFamily
                   WRITE setDefaultFontFamily NOTIFY defaultFontFamilyChanged)
    Q_PROPERTY(QDateTime reminderAt READ reminderAt NOTIFY reminderStateChanged)
    Q_PROPERTY(bool reminderFired READ reminderFired NOTIFY reminderStateChanged)
    Q_PROPERTY(bool reminderActive READ reminderActive NOTIFY reminderStateChanged)
    Q_PROPERTY(QString reminderText READ reminderText NOTIFY reminderStateChanged)
    Q_PROPERTY(bool reminderLabelVisible READ reminderLabelVisible
                   NOTIFY reminderLabelVisibleChanged)
    Q_PROPERTY(bool inLibrary READ inLibrary NOTIFY inLibraryChanged)
    Q_PROPERTY(QString location READ location NOTIFY locationChanged)
    Q_PROPERTY(bool collapsed READ collapsed WRITE setCollapsed NOTIFY collapsedChanged)
    Q_PROPERTY(bool hidden READ hidden NOTIFY hiddenChanged)
    Q_PROPERTY(bool editing READ editing WRITE setEditing NOTIFY editingChanged)
    Q_PROPERTY(bool chromeVisible READ chromeVisible WRITE setChromeVisible
                   NOTIFY chromeVisibleChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool toolBarVisible READ toolBarVisible NOTIFY toolBarVisibleChanged)
    Q_PROPERTY(bool editorScrollBarVisible READ editorScrollBarVisible
                   NOTIFY editorScrollBarVisibleChanged)
    Q_PROPERTY(QString saveState READ saveState WRITE setSaveState
                   NOTIFY saveStateChanged)
    Q_PROPERTY(bool appearanceOpen READ appearanceOpen NOTIFY appearanceOpenChanged)
    Q_PROPERTY(bool moreMenuOpen READ moreMenuOpen NOTIFY moreMenuOpenChanged)
    Q_PROPERTY(bool formatBold READ formatBold NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatItalic READ formatItalic NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatUnderline READ formatUnderline NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatStrike READ formatStrike NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatBullet READ formatBullet NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatNumber READ formatNumber NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatTodo READ formatTodo NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatCode READ formatCode NOTIFY formatStateChanged)
    Q_PROPERTY(bool formatInlineCode READ formatInlineCode NOTIFY formatStateChanged)
    Q_PROPERTY(bool inTable READ inTable NOTIFY tableStateChanged)
    Q_PROPERTY(int textAlignment READ textAlignment NOTIFY alignmentChanged)

    // Layout constants shared with QML and the host.
    Q_PROPERTY(int defaultWindowWidth READ defaultWindowWidth CONSTANT)
    Q_PROPERTY(int defaultWindowHeight READ defaultWindowHeight CONSTANT)
    Q_PROPERTY(int minWindowWidth READ minWindowWidth CONSTANT)
    Q_PROPERTY(int minWindowHeight READ minWindowHeight CONSTANT)
    Q_PROPERTY(int cornerRadius READ cornerRadius CONSTANT)
    Q_PROPERTY(int shadowMargin READ shadowMargin CONSTANT)
    Q_PROPERTY(int topBarHeight READ topBarHeight CONSTANT)
    Q_PROPERTY(int toolBarHeight READ toolBarHeight CONSTANT)
    Q_PROPERTY(int resizeGrabMargin READ resizeGrabMargin CONSTANT)

public:
    /**
     * @brief Formatting action ids, matching the legacy EditorToolBar::Action order.
     */
    enum class Action {
        InsertMenu = 0,
        Bold,
        Italic,
        Underline,
        Strike,
        BulletList,
        NumberList,
        Todo,
        InlineCode,
        CodeBlock,
        Link,
        Image,
        Undo,
        Redo,
        HorizontalRule,
        ClearFormat,
    };
    Q_ENUM(Action)

    explicit NoteWindowViewModel(const Note &note = Note(),
                                 QObject *parent = nullptr);
    ~NoteWindowViewModel() override;

    const Note &note() const { return m_note; }
    Note snapshot() const;

    /**
     * @brief Replaces the snapshot data without saving or moving the window.
     */
    void setNote(const Note &note);

    // Snapshot / data properties.
    QString noteId() const { return m_note.id; }
    int layoutVersion() const { return m_note.layoutVersion; }
    QString displayTitle() const;
    QString plainText() const { return m_note.plainText; }
    QString contentHtml() const { return m_note.contentHtml; }
    QStringList collapsedTodos() const { return m_note.collapsedTodos; }
    QString effectiveFontFamily() const;
    int colorIndex() const { return static_cast<int>(m_note.color); }
    NoteColor noteColor() const { return m_note.color; }
    QString customColor() const { return m_note.customColor; }
    bool hasCustomColor() const;
    QColor paperColor() const { return m_palette.paper; }
    QColor topBarColor() const { return m_palette.topBar; }
    QColor inkColor() const { return m_palette.ink; }
    QColor secondaryColor() const { return m_palette.secondary; }
    QColor mutedColor() const { return m_palette.muted; }
    QColor separatorColor() const { return m_palette.separator; }
    QColor linkColor() const { return m_palette.link; }
    QColor selectionColor() const { return m_palette.selection; }
    QColor selectionTextColor() const { return m_palette.selectionText; }
    QColor cardColor() const;
    QColor topBarFillColor() const;
    QColor borderColor() const;
    QVariantList colorPresets() const { return m_colorPresets; }
    QVariantList fontSizePresets() const { return m_fontSizePresets; }
    QVariantList highlightColors() const { return m_highlightColors; }
    QVariantList textColorPresets() const { return m_textColorPresets; }

    bool pinned() const { return m_note.pinned; }
    qreal opacity() const { return m_note.opacity; }
    QRect geometry() const { return m_note.geometry; }
    int fontPointSize() const { return m_note.fontPointSize; }
    QString fontFamily() const { return m_note.fontFamily; }
    QString defaultFontFamily() const { return m_defaultFontFamily; }

    QDateTime reminderAt() const { return m_note.reminderAt; }
    bool reminderFired() const { return m_note.reminderFired; }
    bool reminderActive() const;
    QString reminderText() const;
    bool reminderLabelVisible() const;

    bool inLibrary() const { return m_note.inLibrary; }
    QString location() const { return m_note.location; }
    bool collapsed() const { return m_collapsed; }
    bool hidden() const { return m_note.hidden; }

    bool editing() const { return m_editing; }
    bool isEditing() const { return m_editing; }
    bool chromeVisible() const { return m_chromeVisible; }
    bool active() const { return m_active; }
    bool toolBarVisible() const { return m_editing && m_chromeVisible; }
    bool editorScrollBarVisible() const { return m_editing && m_chromeVisible; }
    QString saveState() const { return m_saveState; }

    bool appearanceOpen() const { return m_appearanceOpen; }
    bool moreMenuOpen() const { return m_moreMenuOpen; }

    bool formatBold() const { return m_formatBold; }
    bool formatItalic() const { return m_formatItalic; }
    bool formatUnderline() const { return m_formatUnderline; }
    bool formatStrike() const { return m_formatStrike; }
    bool formatBullet() const { return m_formatBullet; }
    bool formatNumber() const { return m_formatNumber; }
    bool formatTodo() const { return m_formatTodo; }
    bool formatCode() const { return m_formatCode; }
    bool formatInlineCode() const { return m_formatInlineCode; }
    bool inTable() const { return m_inTable; }
    int textAlignment() const { return m_textAlignment; }

    int defaultWindowWidth() const { return Theme::NoteDefaultWidth; }
    int defaultWindowHeight() const { return Theme::NoteDefaultHeight; }
    int minWindowWidth() const { return Theme::NoteMinWidth + Theme::ShadowMargin * 2; }
    int minWindowHeight() const { return Theme::NoteMinHeight + Theme::ShadowMargin * 2; }
    int cornerRadius() const { return Theme::CornerRadius; }
    int shadowMargin() const { return Theme::ShadowMargin; }
    int topBarHeight() const { return Theme::TopBarHeight; }
    int toolBarHeight() const { return Theme::ToolBarHeight; }
    int resizeGrabMargin() const { return shadowMargin() + 6; }

    // Saving lifecycle.
    void suspendSaving();
    bool isSaveSuspended() const { return m_saveSuspended; }
    Q_INVOKABLE void flushSave();
    Q_INVOKABLE void saveNow();

    /**
     * @brief Installs a callback invoked before snapshots/saves are produced.
     *
     * The shell uses this to flush the live editor HTML into the model before
     * any model-initiated save, including palette/typography changes.
     */
    void setPreSaveSync(std::function<void()> preSaveSync);

    // Host/editor-driven state notifications.
    void handleHidden();
    void holdActiveForPopup();
    void refreshReminderState();
    void notifyDragFinished(const QPoint &globalPosition);
    void notifyCloseRequested();

public slots:
    Q_INVOKABLE void selectColor(int color);
    Q_INVOKABLE void setCustomColor(const QString &customColor);
    Q_INVOKABLE void clearCustomColor();
    Q_INVOKABLE void setPinned(bool pinned);
    Q_INVOKABLE void togglePinned();
    Q_INVOKABLE void setOpacity(qreal opacity);
    Q_INVOKABLE void setGeometry(const QRect &geometry);
    Q_INVOKABLE void setFontPointSize(int size);
    Q_INVOKABLE void setFontFamily(const QString &family);
    Q_INVOKABLE void setDefaultFontFamily(const QString &family);
    Q_INVOKABLE void setSaveState(const QString &state);
    Q_INVOKABLE void setPlainText(const QString &text);
    Q_INVOKABLE void setEditorContent(const QString &html, const QString &plainText,
                                      const QStringList &collapsedTodos);

    Q_INVOKABLE void setReminder(const QDateTime &dateTime, bool fired = false);
    Q_INVOKABLE void applyReminder(const QDateTime &dateTime);
    Q_INVOKABLE void clearReminder();

    Q_INVOKABLE void setEditing(bool editing);
    Q_INVOKABLE void finishEditing();
    Q_INVOKABLE void setChromeVisible(bool visible);
    Q_INVOKABLE void setActive(bool active);
    Q_INVOKABLE void setCollapsed(bool collapsed);

    Q_INVOKABLE void requestNewNote();
    Q_INVOKABLE void requestStore();
    Q_INVOKABLE void requestCollapse();
    Q_INVOKABLE void requestHide();
    Q_INVOKABLE void requestReminder();
    Q_INVOKABLE void requestAppearance();
    Q_INVOKABLE void closeAppearance();
    Q_INVOKABLE void requestCopyMarkdown();
    Q_INVOKABLE void requestManualSave();
    Q_INVOKABLE void startWindowMove();
    Q_INVOKABLE void endWindowMove();
    Q_INVOKABLE void handleEscape();

    Q_INVOKABLE void toggleMoreMenu();
    Q_INVOKABLE void closeMoreMenu();
    Q_INVOKABLE void triggerAction(int action);
    Q_INVOKABLE void requestInsertMenu();
    Q_INVOKABLE void requestTableAction(int action);
    Q_INVOKABLE void requestAlignment(int alignment);
    Q_INVOKABLE void requestHighlight(const QColor &color);
    Q_INVOKABLE void requestTextColor(const QColor &color);
    Q_INVOKABLE void setFormatState(bool bold, bool italic, bool underline, bool strike,
                                    bool bullet, bool number, bool todo, bool code);
    Q_INVOKABLE void setInlineCodeState(bool inlineCode);
    Q_INVOKABLE void setTableState(bool inTable);
    Q_INVOKABLE void setTextAlignment(int alignment);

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

    // Additional shell action signals for popup/editor integration.
    void reminderRequested();
    void appearanceRequested();
    void copyMarkdownRequested();
    void windowMoveRequested();
    void windowMoveFinishedRequested();
    void actionTriggered(int action);
    void insertMenuRequested();
    void tableActionRequested(int action);
    void alignmentRequested(int alignment);
    void highlightRequested(const QColor &color);
    void textColorRequested(const QColor &color);

    // Property notifications.
    void noteIdChanged();
    void layoutVersionChanged();
    void contentChanged();
    void colorChanged();
    void fillColorChanged();
    void borderColorChanged();
    void pinnedChanged(bool pinned);
    void opacityChanged();
    void geometryChanged();
    void fontPointSizeChanged();
    void fontFamilyChanged();
    void defaultFontFamilyChanged();
    void effectiveFontFamilyChanged();
    void reminderStateChanged();
    void reminderLabelVisibleChanged();
    void inLibraryChanged();
    void locationChanged();
    void collapsedChanged();
    void hiddenChanged();
    void editingChanged();
    void chromeVisibleChanged();
    void activeChanged();
    void toolBarVisibleChanged();
    void editorScrollBarVisibleChanged();
    void saveStateChanged();
    void appearanceOpenChanged();
    void moreMenuOpenChanged();
    void formatStateChanged();
    void tableStateChanged();
    void alignmentChanged();

private:
    void refreshPalette();
    void buildPresets();
    void setEditingState(bool editing, bool persist);
    void emitReminderState(bool labelVisibilityWas);
    void runPreSaveSync() const;
    Note makeSnapshot() const;

    Note m_note;
    Theme::NotePalette m_palette;
    QString m_defaultFontFamily;
    QVariantList m_colorPresets;
    QVariantList m_fontSizePresets;
    QVariantList m_highlightColors;
    QVariantList m_textColorPresets;

    bool m_editing = false;
    bool m_chromeVisible = true;
    bool m_active = false;
    bool m_collapsed = false;
    bool m_saveSuspended = false;
    bool m_appearanceOpen = false;
    bool m_moreMenuOpen = false;
    QString m_saveState = QStringLiteral("已保存");

    bool m_formatBold = false;
    bool m_formatItalic = false;
    bool m_formatUnderline = false;
    bool m_formatStrike = false;
    bool m_formatBullet = false;
    bool m_formatNumber = false;
    bool m_formatTodo = false;
    bool m_formatCode = false;
    bool m_formatInlineCode = false;
    bool m_inTable = false;
    int m_textAlignment = 1; // Qt::AlignLeft
    std::function<void()> m_preSaveSync;
    mutable bool m_preSaveSyncing = false;
};
