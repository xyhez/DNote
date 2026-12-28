#include "NoteWindowViewModel.h"

#include "theme/Theme.h"

#include <QRegularExpression>
#include <QVariantMap>

#include <algorithm>

namespace {

QString colorString(const QColor &color)
{
    if (!color.isValid() || color.alpha() == 0)
        return QStringLiteral("#00000000");
    if (color.alpha() == 255)
        return color.name(QColor::HexRgb);
    return color.name(QColor::HexArgb);
}

qreal clampedOpacity(qreal opacity)
{
    return std::clamp(opacity, 0.35, 1.0);
}

} // namespace

NoteWindowViewModel::NoteWindowViewModel(const Note &note, QObject *parent)
    : QObject(parent)
    , m_note(note)
{
    m_note.opacity = clampedOpacity(note.opacity);
    if (!m_note.geometry.isValid() || m_note.geometry.width() < minWindowWidth()
        || m_note.geometry.height() < minWindowHeight()) {
        m_note.geometry = QRect(0, 0, defaultWindowWidth(), defaultWindowHeight());
    }
    m_collapsed = note.dockEdge != DockEdge::None;
    refreshPalette();
    buildPresets();
}

NoteWindowViewModel::~NoteWindowViewModel() = default;

void NoteWindowViewModel::refreshPalette()
{
    m_palette = Theme::notePalette(m_note.color, m_note.customColor);
}

void NoteWindowViewModel::buildPresets()
{
    if (!m_colorPresets.isEmpty())
        return;
    for (int i = 0; i < 4; ++i) {
        const NoteColor color = static_cast<NoteColor>(i);
        QVariantMap entry;
        entry.insert(QStringLiteral("index"), i);
        entry.insert(QStringLiteral("hex"),
                     Theme::noteBackground(color).name(QColor::HexRgb).toUpper());
        entry.insert(QStringLiteral("name"), Theme::colorName(color));
        m_colorPresets.append(entry);
    }

    for (int size : {11, 12, 13, 14, 15, 16, 18})
        m_fontSizePresets.append(size);

    const QList<QPair<QString, QColor>> highlights = Theme::highlightColors();
    for (const auto &item : highlights) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), item.first);
        entry.insert(QStringLiteral("color"), colorString(item.second));
        m_highlightColors.append(entry);
    }

    const QList<QPair<QString, QColor>> inks = {
        {QStringLiteral("深灰"), QColor(QStringLiteral("#242429"))},
        {QStringLiteral("红色"), QColor(QStringLiteral("#A3273A"))},
        {QStringLiteral("橙色"), QColor(QStringLiteral("#855100"))},
        {QStringLiteral("绿色"), QColor(QStringLiteral("#146648"))},
        {QStringLiteral("蓝色"), QColor(QStringLiteral("#1657AD"))},
        {QStringLiteral("紫色"), QColor(QStringLiteral("#753797"))},
    };
    for (const auto &item : inks) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), item.first);
        entry.insert(QStringLiteral("color"), colorString(item.second));
        m_textColorPresets.append(entry);
    }
}

Note NoteWindowViewModel::makeSnapshot() const
{
    Note note = m_note;
    note.updatedAt = QDateTime::currentDateTime();
    // The editor migrates legacy content on load; persisted snapshots are
    // always written with the current layout version.
    note.layoutVersion = 2;
    return note;
}

void NoteWindowViewModel::runPreSaveSync() const
{
    if (!m_preSaveSync || m_preSaveSyncing)
        return;
    m_preSaveSyncing = true;
    m_preSaveSync();
    m_preSaveSyncing = false;
}

Note NoteWindowViewModel::snapshot() const
{
    runPreSaveSync();
    return makeSnapshot();
}

void NoteWindowViewModel::setPreSaveSync(std::function<void()> preSaveSync)
{
    m_preSaveSync = std::move(preSaveSync);
}

void NoteWindowViewModel::setNote(const Note &note)
{
    const Note old = m_note;
    const QRect currentGeometry = m_note.geometry;
    const bool labelVisibleBefore = reminderLabelVisible();

    m_note = note;
    m_note.geometry = currentGeometry;
    m_note.opacity = clampedOpacity(note.opacity);

    const bool oldCollapsed = m_collapsed;
    m_collapsed = note.dockEdge != DockEdge::None;

    const bool colorDiff = old.color != m_note.color || old.customColor != m_note.customColor;
    const bool opacityDiff = !qFuzzyCompare(old.opacity, m_note.opacity);
    const bool pinnedDiff = old.pinned != m_note.pinned;
    const bool fontSizeDiff = old.fontPointSize != m_note.fontPointSize;
    const bool fontFamilyDiff = old.fontFamily != m_note.fontFamily;
    const bool layoutVersionDiff = old.layoutVersion != m_note.layoutVersion;
    const bool reminderDiff = old.reminderAt != m_note.reminderAt
        || old.reminderFired != m_note.reminderFired;

    if (colorDiff) {
        refreshPalette();
        emit colorChanged();
    }
    if (opacityDiff)
        emit opacityChanged();
    if (colorDiff || opacityDiff)
        emit fillColorChanged();
    if (pinnedDiff)
        emit pinnedChanged(m_note.pinned);
    if (fontSizeDiff)
        emit fontPointSizeChanged();
    if (fontFamilyDiff) {
        emit fontFamilyChanged();
        emit effectiveFontFamilyChanged();
    }
    if (layoutVersionDiff)
        emit layoutVersionChanged();
    if (old.id != m_note.id)
        emit noteIdChanged();
    if (old.plainText != m_note.plainText || old.contentHtml != m_note.contentHtml
        || old.collapsedTodos != m_note.collapsedTodos) {
        emit contentChanged();
    }
    if (old.inLibrary != m_note.inLibrary)
        emit inLibraryChanged();
    if (old.location != m_note.location)
        emit locationChanged();
    if (old.hidden != m_note.hidden)
        emit hiddenChanged();
    if (oldCollapsed != m_collapsed)
        emit collapsedChanged();
    if (reminderDiff) {
        emit reminderStateChanged();
        if (labelVisibleBefore != reminderLabelVisible())
            emit reminderLabelVisibleChanged();
    }
}

QString NoteWindowViewModel::effectiveFontFamily() const
{
    if (!m_note.fontFamily.isEmpty())
        return m_note.fontFamily;
    if (!m_defaultFontFamily.isEmpty())
        return m_defaultFontFamily;
    return Theme::defaultFontFamily();
}

QString NoteWindowViewModel::displayTitle() const
{
    return m_note.displayTitle();
}

bool NoteWindowViewModel::hasCustomColor() const
{
    return !m_note.customColor.isEmpty();
}

QColor NoteWindowViewModel::cardColor() const
{
    QColor color = m_palette.paper;
    color.setAlphaF(clampedOpacity(m_note.opacity));
    return color;
}

QColor NoteWindowViewModel::topBarFillColor() const
{
    QColor color = m_palette.topBar;
    color.setAlphaF(clampedOpacity(m_note.opacity));
    return color;
}

QColor NoteWindowViewModel::borderColor() const
{
    return QColor(0, 0, 0, m_active ? 72 : 26);
}

bool NoteWindowViewModel::reminderActive() const
{
    return m_note.reminderAt.isValid();
}

QString NoteWindowViewModel::reminderText() const
{
    if (!m_note.reminderAt.isValid())
        return QString();
    const QDateTime now = QDateTime::currentDateTime();
    if (m_note.reminderFired)
        return QStringLiteral("提醒 已到");
    if (m_note.reminderAt.date() == now.date()) {
        return QStringLiteral("提醒 今天 %1")
            .arg(m_note.reminderAt.toString(QStringLiteral("HH:mm")));
    }
    if (m_note.reminderAt.date() == now.date().addDays(1)) {
        return QStringLiteral("提醒 明天 %1")
            .arg(m_note.reminderAt.toString(QStringLiteral("HH:mm")));
    }
    return QStringLiteral("提醒 %1")
        .arg(m_note.reminderAt.toString(QStringLiteral("yyyy/MM/dd HH:mm")));
}

bool NoteWindowViewModel::reminderLabelVisible() const
{
    return m_chromeVisible && reminderActive();
}

void NoteWindowViewModel::suspendSaving()
{
    m_saveSuspended = true;
}

void NoteWindowViewModel::flushSave()
{
    saveNow();
}

void NoteWindowViewModel::saveNow()
{
    if (m_saveSuspended || m_note.id.isEmpty())
        return;
    // Palette/typography setters call saveNow() immediately after emitting
    // their property notifications; force the editor's live HTML into the
    // model first so the emitted snapshot never pairs new colors/fonts with
    // stale editor HTML.
    runPreSaveSync();
    if (m_saveSuspended || m_note.id.isEmpty())
        return;
    setSaveState(QStringLiteral("保存中"));
    emit saveRequested(makeSnapshot());
}

void NoteWindowViewModel::handleHidden()
{
    if (m_active) {
        m_active = false;
        emit activeChanged();
        emit borderColorChanged();
    }
    if (m_editing)
        setEditingState(false, false);
    setChromeVisible(false);
    closeMoreMenu();
    closeAppearance();
}

void NoteWindowViewModel::holdActiveForPopup()
{
    if (m_active)
        return;
    m_active = true;
    emit activeChanged();
    emit borderColorChanged();
}

void NoteWindowViewModel::refreshReminderState()
{
    emit reminderStateChanged();
    emit reminderLabelVisibleChanged();
}

void NoteWindowViewModel::notifyDragFinished(const QPoint &globalPosition)
{
    emit dragFinished(m_note.id, globalPosition);
}

void NoteWindowViewModel::notifyCloseRequested()
{
    emit closeRequested();
}

void NoteWindowViewModel::emitReminderState(bool labelVisibilityWas)
{
    emit reminderStateChanged();
    if (labelVisibilityWas != reminderLabelVisible())
        emit reminderLabelVisibleChanged();
}

void NoteWindowViewModel::selectColor(int color)
{
    if (color < 0 || color > 3)
        return;
    const NoteColor next = static_cast<NoteColor>(color);
    if (m_note.color == next && m_note.customColor.isEmpty())
        return;
    m_note.color = next;
    m_note.customColor.clear();
    refreshPalette();
    emit colorChanged();
    emit fillColorChanged();
    saveNow();
}

void NoteWindowViewModel::setCustomColor(const QString &customColor)
{
    static const QRegularExpression pattern(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    if (!pattern.match(customColor).hasMatch())
        return;
    const QString normalized = customColor.toUpper();
    if (m_note.customColor == normalized)
        return;
    m_note.customColor = normalized;
    refreshPalette();
    emit colorChanged();
    emit fillColorChanged();
    saveNow();
}

void NoteWindowViewModel::clearCustomColor()
{
    if (m_note.customColor.isEmpty())
        return;
    m_note.customColor.clear();
    refreshPalette();
    emit colorChanged();
    emit fillColorChanged();
    saveNow();
}

void NoteWindowViewModel::setPinned(bool pinned)
{
    if (m_note.pinned == pinned)
        return;
    m_note.pinned = pinned;
    emit pinnedChanged(pinned);
    saveNow();
}

void NoteWindowViewModel::togglePinned()
{
    setPinned(!m_note.pinned);
}

void NoteWindowViewModel::setOpacity(qreal opacity)
{
    const qreal next = clampedOpacity(opacity);
    if (qFuzzyCompare(m_note.opacity, next))
        return;
    m_note.opacity = next;
    emit opacityChanged();
    emit fillColorChanged();
}

void NoteWindowViewModel::setGeometry(const QRect &geometry)
{
    if (!geometry.isValid())
        return;
    QRect target = geometry;
    if (target.width() < minWindowWidth())
        target.setWidth(minWindowWidth());
    if (target.height() < minWindowHeight())
        target.setHeight(minWindowHeight());
    if (target == m_note.geometry)
        return;
    m_note.geometry = target;
    emit geometryChanged();
}

void NoteWindowViewModel::setFontPointSize(int size)
{
    if (size <= 0)
        return;
    const int next = std::clamp(size, 6, 72);
    if (m_note.fontPointSize == next)
        return;
    m_note.fontPointSize = next;
    emit fontPointSizeChanged();
    saveNow();
}

void NoteWindowViewModel::setFontFamily(const QString &family)
{
    if (m_note.fontFamily == family)
        return;
    m_note.fontFamily = family;
    emit fontFamilyChanged();
    emit effectiveFontFamilyChanged();
    saveNow();
}

void NoteWindowViewModel::setDefaultFontFamily(const QString &family)
{
    if (m_defaultFontFamily == family)
        return;
    m_defaultFontFamily = family;
    emit defaultFontFamilyChanged();
    emit effectiveFontFamilyChanged();
}

void NoteWindowViewModel::setSaveState(const QString &state)
{
    if (m_saveState == state)
        return;
    m_saveState = state;
    emit saveStateChanged();
}

void NoteWindowViewModel::setPlainText(const QString &text)
{
    if (m_note.plainText == text)
        return;
    m_note.plainText = text;
    emit contentChanged();
}

void NoteWindowViewModel::setEditorContent(const QString &html, const QString &plainText,
                                           const QStringList &collapsedTodos)
{
    if (m_note.contentHtml == html && m_note.plainText == plainText
        && m_note.collapsedTodos == collapsedTodos) {
        return;
    }
    m_note.contentHtml = html;
    m_note.plainText = plainText;
    m_note.collapsedTodos = collapsedTodos;
    emit contentChanged();
}

void NoteWindowViewModel::setReminder(const QDateTime &dateTime, bool fired)
{
    const bool labelWas = reminderLabelVisible();
    const bool changed = m_note.reminderAt != dateTime
        || m_note.reminderFired != (dateTime.isValid() && fired);
    m_note.reminderAt = dateTime;
    m_note.reminderFired = dateTime.isValid() && fired;
    if (changed)
        emitReminderState(labelWas);
}

void NoteWindowViewModel::applyReminder(const QDateTime &dateTime)
{
    setReminder(dateTime, false);
    emit reminderChanged(m_note.id, m_note.reminderAt);
    saveNow();
}

void NoteWindowViewModel::clearReminder()
{
    setReminder(QDateTime(), false);
    emit reminderChanged(m_note.id, QDateTime());
    saveNow();
}

void NoteWindowViewModel::setEditing(bool editing)
{
    setEditingState(editing, true);
}

void NoteWindowViewModel::finishEditing()
{
    setEditingState(false, false);
}

void NoteWindowViewModel::setEditingState(bool editing, bool persist)
{
    if (m_editing == editing) {
        // Leaving edit mode already in view mode still persists, matching the
        // legacy NoteWindow::setEditing(false) save semantics.
        if (!editing && persist)
            saveNow();
        return;
    }
    const bool oldTool = toolBarVisible();
    const bool oldScroll = editorScrollBarVisible();
    const bool oldReminder = reminderLabelVisible();

    m_editing = editing;
    bool chromeChanged = false;
    if (editing && !m_chromeVisible) {
        m_chromeVisible = true;
        chromeChanged = true;
    }
    if (!editing) {
        closeMoreMenu();
        closeAppearance();
    }

    emit editingChanged();
    if (chromeChanged) {
        emit chromeVisibleChanged();
        emit reminderLabelVisibleChanged();
    }
    if (oldTool != toolBarVisible())
        emit toolBarVisibleChanged();
    if (oldScroll != editorScrollBarVisible())
        emit editorScrollBarVisibleChanged();
    if (!chromeChanged && oldReminder != reminderLabelVisible())
        emit reminderLabelVisibleChanged();
    if (!editing && persist)
        saveNow();
}

void NoteWindowViewModel::setChromeVisible(bool visible)
{
    if (m_chromeVisible == visible) {
        if (!visible) {
            closeMoreMenu();
            closeAppearance();
        }
        return;
    }
    const bool oldTool = toolBarVisible();
    const bool oldScroll = editorScrollBarVisible();
    const bool oldReminder = reminderLabelVisible();

    m_chromeVisible = visible;
    if (!visible) {
        closeMoreMenu();
        closeAppearance();
    }
    emit chromeVisibleChanged();
    if (oldTool != toolBarVisible())
        emit toolBarVisibleChanged();
    if (oldScroll != editorScrollBarVisible())
        emit editorScrollBarVisibleChanged();
    if (oldReminder != reminderLabelVisible())
        emit reminderLabelVisibleChanged();
}

void NoteWindowViewModel::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    emit borderColorChanged();
    if (active) {
        setChromeVisible(true);
        emit windowActivated(m_note.id);
    } else {
        if (m_editing)
            setEditingState(false, true);
        setChromeVisible(false);
    }
}

void NoteWindowViewModel::setCollapsed(bool collapsed)
{
    if (m_collapsed == collapsed)
        return;
    m_collapsed = collapsed;
    emit collapsedChanged();
}

void NoteWindowViewModel::requestNewNote()
{
    emit newNoteRequested();
}

void NoteWindowViewModel::requestStore()
{
    emit storeRequested(m_note.id);
}

void NoteWindowViewModel::requestCollapse()
{
    if (!m_collapsed) {
        m_collapsed = true;
        emit collapsedChanged();
    }
    emit collapseRequested(m_note.id);
}

void NoteWindowViewModel::requestHide()
{
    if (!m_note.hidden) {
        m_note.hidden = true;
        emit hiddenChanged();
    }
    saveNow();
    emit hideRequested(m_note.id);
}

void NoteWindowViewModel::requestReminder()
{
    closeAppearance();
    emit reminderRequested();
}

void NoteWindowViewModel::requestAppearance()
{
    if (m_appearanceOpen) {
        closeAppearance();
        return;
    }
    closeMoreMenu();
    m_appearanceOpen = true;
    emit appearanceOpenChanged();
    emit appearanceRequested();
}

void NoteWindowViewModel::closeAppearance()
{
    if (!m_appearanceOpen)
        return;
    m_appearanceOpen = false;
    emit appearanceOpenChanged();
}

void NoteWindowViewModel::requestCopyMarkdown()
{
    emit copyMarkdownRequested();
}

void NoteWindowViewModel::requestManualSave()
{
    emit manualSaveRequested(m_note.id);
}

void NoteWindowViewModel::startWindowMove()
{
    emit windowMoveRequested();
}

void NoteWindowViewModel::endWindowMove()
{
    emit windowMoveFinishedRequested();
}

void NoteWindowViewModel::handleEscape()
{
    if (m_appearanceOpen) {
        closeAppearance();
        return;
    }
    if (m_moreMenuOpen) {
        closeMoreMenu();
        return;
    }
    if (m_editing)
        setEditingState(false, false);
    requestCollapse();
}

void NoteWindowViewModel::toggleMoreMenu()
{
    if (m_moreMenuOpen) {
        closeMoreMenu();
    } else {
        closeAppearance();
        m_moreMenuOpen = true;
        emit moreMenuOpenChanged();
    }
}

void NoteWindowViewModel::closeMoreMenu()
{
    if (!m_moreMenuOpen)
        return;
    m_moreMenuOpen = false;
    emit moreMenuOpenChanged();
}

void NoteWindowViewModel::triggerAction(int action)
{
    if (action < static_cast<int>(Action::InsertMenu)
        || action > static_cast<int>(Action::ClearFormat)) {
        return;
    }
    bool changed = false;
    switch (static_cast<Action>(action)) {
    case Action::Bold:
        m_formatBold = !m_formatBold;
        changed = true;
        break;
    case Action::Italic:
        m_formatItalic = !m_formatItalic;
        changed = true;
        break;
    case Action::Underline:
        m_formatUnderline = !m_formatUnderline;
        changed = true;
        break;
    case Action::Strike:
        m_formatStrike = !m_formatStrike;
        changed = true;
        break;
    case Action::BulletList:
        m_formatBullet = !m_formatBullet;
        if (m_formatBullet)
            m_formatNumber = false;
        changed = true;
        break;
    case Action::NumberList:
        m_formatNumber = !m_formatNumber;
        if (m_formatNumber)
            m_formatBullet = false;
        changed = true;
        break;
    case Action::Todo:
        m_formatTodo = !m_formatTodo;
        changed = true;
        break;
    case Action::CodeBlock:
        m_formatCode = !m_formatCode;
        changed = true;
        break;
    case Action::InsertMenu:
    case Action::InlineCode:
    case Action::Link:
    case Action::Image:
    case Action::Undo:
    case Action::Redo:
    case Action::HorizontalRule:
    case Action::ClearFormat:
        break;
    }
    if (changed)
        emit formatStateChanged();
    emit actionTriggered(action);
}

void NoteWindowViewModel::requestInsertMenu()
{
    closeMoreMenu();
    emit insertMenuRequested();
}

void NoteWindowViewModel::requestTableAction(int action)
{
    closeMoreMenu();
    emit tableActionRequested(action);
}

void NoteWindowViewModel::requestAlignment(int alignment)
{
    closeMoreMenu();
    setTextAlignment(alignment);
    emit alignmentRequested(alignment);
}

void NoteWindowViewModel::requestHighlight(const QColor &color)
{
    closeMoreMenu();
    emit highlightRequested(color);
}

void NoteWindowViewModel::requestTextColor(const QColor &color)
{
    closeMoreMenu();
    QColor effective = color;
    if (!effective.isValid() || effective.alpha() == 0)
        effective = QColor();
    emit textColorRequested(effective);
}

void NoteWindowViewModel::setFormatState(bool bold, bool italic, bool underline, bool strike,
                                         bool bullet, bool number, bool todo, bool code)
{
    const bool normalizedBullet = bullet && !number;
    const bool changed = m_formatBold != bold || m_formatItalic != italic
        || m_formatUnderline != underline || m_formatStrike != strike
        || m_formatBullet != normalizedBullet || m_formatNumber != number
        || m_formatTodo != todo || m_formatCode != code;
    if (!changed)
        return;
    m_formatBold = bold;
    m_formatItalic = italic;
    m_formatUnderline = underline;
    m_formatStrike = strike;
    m_formatBullet = normalizedBullet;
    m_formatNumber = number;
    m_formatTodo = todo;
    m_formatCode = code;
    emit formatStateChanged();
}

void NoteWindowViewModel::setInlineCodeState(bool inlineCode)
{
    if (m_formatInlineCode == inlineCode)
        return;
    m_formatInlineCode = inlineCode;
    emit formatStateChanged();
}

void NoteWindowViewModel::setTableState(bool inTable)
{
    if (m_inTable == inTable)
        return;
    m_inTable = inTable;
    emit tableStateChanged();
}

void NoteWindowViewModel::setTextAlignment(int alignment)
{
    if (m_textAlignment == alignment)
        return;
    m_textAlignment = alignment;
    emit alignmentChanged();
}
