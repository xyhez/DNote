#include "PreferencesViewModel.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QVariantMap>

namespace {

QString sequenceText(const QKeySequence &sequence)
{
    return sequence.toString(QKeySequence::PortableText);
}

QKeySequence sequenceFromText(const QString &text)
{
    if (text.trimmed().isEmpty())
        return QKeySequence();
    return QKeySequence::fromString(text.trimmed(), QKeySequence::PortableText);
}

const QList<QKeySequence> &reservedLocalShortcuts()
{
    static const QList<QKeySequence> shortcuts = {
        QKeySequence(QStringLiteral("Ctrl+C")),
        QKeySequence(QStringLiteral("Ctrl+V")),
        QKeySequence(QStringLiteral("Ctrl+X")),
        QKeySequence(QStringLiteral("Ctrl+Z")),
        QKeySequence(QStringLiteral("Ctrl+Y")),
        QKeySequence(QStringLiteral("Ctrl+A")),
        QKeySequence(QStringLiteral("Ctrl+B")),
        QKeySequence(QStringLiteral("Ctrl+U")),
        QKeySequence(QStringLiteral("Ctrl+K")),
        QKeySequence(QStringLiteral("Ctrl+F")),
        QKeySequence(QStringLiteral("Ctrl+E")),
        QKeySequence(QStringLiteral("Ctrl+S")),
        QKeySequence(QStringLiteral("Ctrl+/")),
        QKeySequence(QStringLiteral("Ctrl+Return")),
        QKeySequence(QStringLiteral("Ctrl+Enter")),
        QKeySequence(QStringLiteral("Ctrl+Period")),
        QKeySequence(QStringLiteral("Ctrl+Shift+7")),
        QKeySequence(QStringLiteral("Ctrl+Shift+8")),
        QKeySequence(QStringLiteral("Ctrl+Shift+9")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Z")),
        QKeySequence(QStringLiteral("Ctrl+Backspace")),
        QKeySequence(QStringLiteral("Ctrl+Delete")),
        QKeySequence(QStringLiteral("Ctrl+Left")),
        QKeySequence(QStringLiteral("Ctrl+Right")),
        QKeySequence(QStringLiteral("Ctrl+Up")),
        QKeySequence(QStringLiteral("Ctrl+Down")),
        QKeySequence(QStringLiteral("Ctrl+Home")),
        QKeySequence(QStringLiteral("Ctrl+End")),
        QKeySequence(QStringLiteral("Ctrl+Insert")),
        QKeySequence(QStringLiteral("Shift+Insert")),
        QKeySequence(QStringLiteral("Shift+Delete")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Left")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Right")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Up")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Down")),
        QKeySequence(QStringLiteral("Ctrl+Shift+Home")),
        QKeySequence(QStringLiteral("Ctrl+Shift+End")),
        QKeySequence(Qt::Key_Escape),
    };
    return shortcuts;
}

bool hasRequiredShortcutModifier(const QKeySequence &sequence)
{
    if (sequence.isEmpty())
        return true;
    if (sequence.count() != 1)
        return false;
    const QKeyCombination combination = sequence[0];
    const Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    if (modifiers.testFlag(Qt::ControlModifier) || modifiers.testFlag(Qt::AltModifier)
        || modifiers.testFlag(Qt::MetaModifier)) {
        return true;
    }
    const int key = combination.key();
    return key >= Qt::Key_F1 && key <= Qt::Key_F12;
}

QString shortcutRejectMessage(const QKeySequence &sequence)
{
    if (!sequence.isEmpty() && !hasRequiredShortcutModifier(sequence)) {
        return QStringLiteral("快捷键至少需要 Ctrl/Alt/Meta 修饰键，或使用 F1–F12");
    }
    return QStringLiteral("该快捷键已被其他功能占用");
}

} // namespace

PreferencesViewModel::PreferencesViewModel(QObject *parent)
    : QObject(parent)
    , m_appVersion(QCoreApplication::applicationVersion())
    , m_dataCountsText(QStringLiteral("0 张使用中 · 0 张已入库"))
    , m_aiStatusMessage(QStringLiteral("只读读取 OpenCode 配置，API Key 不由 DNote 保存。"))
    , m_memoryStatusText(QStringLiteral("已整理 0 篇 · 待整理 0 篇"))
    , m_cloudServerUrl(QStringLiteral("https://8.141.113.19"))
    , m_cloudStatusMessage(
          QStringLiteral("登录后可将便签、记忆和图片保存到云端；密码不会保存。"))
{
    if (m_appVersion.isEmpty())
        m_appVersion = QStringLiteral("未知");
    m_shortcutHintTimer.setSingleShot(true);
    m_shortcutHintTimer.setInterval(4000);
    connect(&m_shortcutHintTimer, &QTimer::timeout, this, [this] {
        setShortcutHint(QString());
    });
    // Mirror PreferencesWindow constructor defaults.
    setDefaultFontFamily(QString());
    setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    setFeatureCenterShortcut(QKeySequence(QStringLiteral("Alt+6")));
    setAiShortcuts(QKeySequence(QStringLiteral("Alt+4")),
                   QKeySequence(QStringLiteral("Alt+5")));
    setMemoryEnabled(true);
    setCloudSessionState(QString(), QString(), false,
                         QStringLiteral("登录后可将便签、记忆和图片保存到云端；密码不会保存。"));
    setUpdateCurrentVersion(m_appVersion);
    setUpdateAutoCheck(true);
    setUpdateStatusMessage(QStringLiteral("尚未检查更新。"));
    setUpdateReleaseNotes(QString());
    setUpdateAvailable(false, true);
    setUpdateInstallReady(false);
    setUpdateBusy(false, false, false);
}

void PreferencesViewModel::setCurrentPage(int page)
{
    if (page < 0 || page > 8 || page == m_currentPage)
        return;
    closeComboPopup();
    m_currentPage = page;
    emit currentPageChanged();
}

void PreferencesViewModel::requestClose()
{
    emit closeRequested();
}

void PreferencesViewModel::startWindowMove()
{
    emit windowMoveRequested();
}

void PreferencesViewModel::setNewShortcutText(const QKeySequence &sequence)
{
    const QString text = sequenceText(sequence);
    if (m_newShortcutText == text)
        return;
    m_newShortcutText = text;
    emit newShortcutTextChanged();
}

void PreferencesViewModel::setShowAllShortcutText(const QKeySequence &sequence)
{
    const QString text = sequenceText(sequence);
    if (m_showAllShortcutText == text)
        return;
    m_showAllShortcutText = text;
    emit showAllShortcutTextChanged();
}

void PreferencesViewModel::setHideAllShortcutText(const QKeySequence &sequence)
{
    const QString text = sequenceText(sequence);
    if (m_hideAllShortcutText == text)
        return;
    m_hideAllShortcutText = text;
    emit hideAllShortcutTextChanged();
}

void PreferencesViewModel::setRecallShortcutText(const QKeySequence &sequence)
{
    const QString text = sequenceText(sequence);
    if (m_recallShortcutText == text)
        return;
    m_recallShortcutText = text;
    emit recallShortcutTextChanged();
}

void PreferencesViewModel::setFeatureCenterShortcutText(const QKeySequence &sequence)
{
    const QString text = sequenceText(sequence);
    if (m_featureCenterShortcutText == text)
        return;
    m_featureCenterShortcutText = text;
    emit featureCenterShortcutTextChanged();
}

void PreferencesViewModel::setAiTranslateShortcutText(const QKeySequence &sequence)
{
    const QString text = sequenceText(sequence);
    if (m_aiTranslateShortcutText == text)
        return;
    m_aiTranslateShortcutText = text;
    emit aiTranslateShortcutTextChanged();
}

void PreferencesViewModel::setAiExplainShortcutText(const QKeySequence &sequence)
{
    const QString text = sequenceText(sequence);
    if (m_aiExplainShortcutText == text)
        return;
    m_aiExplainShortcutText = text;
    emit aiExplainShortcutTextChanged();
}

void PreferencesViewModel::setShortcutHint(const QString &hint)
{
    if (m_shortcutHint == hint)
        return;
    m_shortcutHint = hint;
    if (hint.isEmpty())
        m_shortcutHintTimer.stop();
    else
        m_shortcutHintTimer.start();
    emit shortcutHintChanged();
}

void PreferencesViewModel::setShortcuts(const QKeySequence &newShortcut,
                                        const QKeySequence &showAllShortcut,
                                        const QKeySequence &hideAllShortcut)
{
    m_acceptedNew = newShortcut;
    m_acceptedShowAll = showAllShortcut;
    m_acceptedHideAll = hideAllShortcut;
    setNewShortcutText(newShortcut);
    setShowAllShortcutText(showAllShortcut);
    setHideAllShortcutText(hideAllShortcut);
}

void PreferencesViewModel::setRecallShortcut(const QKeySequence &shortcut)
{
    m_acceptedRecall = shortcut;
    setRecallShortcutText(shortcut);
}

void PreferencesViewModel::setFeatureCenterShortcut(const QKeySequence &shortcut)
{
    m_acceptedFeatureCenter = shortcut;
    setFeatureCenterShortcutText(shortcut);
}

void PreferencesViewModel::setAiShortcuts(const QKeySequence &translateShortcut,
                                          const QKeySequence &explainShortcut)
{
    m_acceptedAiTranslate = translateShortcut;
    m_acceptedAiExplain = explainShortcut;
    setAiTranslateShortcutText(translateShortcut);
    setAiExplainShortcutText(explainShortcut);
}

void PreferencesViewModel::commitShortcut(const QString &which, const QString &sequenceTextValue)
{
    const QKeySequence sequence = sequenceFromText(sequenceTextValue);
    const QList<QKeySequence> localShortcuts = reservedLocalShortcuts();

    if (which == QLatin1String("new") || which == QLatin1String("showAll")
        || which == QLatin1String("hideAll")) {
        const QKeySequence current = which == QLatin1String("new") ? m_acceptedNew
            : (which == QLatin1String("showAll") ? m_acceptedShowAll : m_acceptedHideAll);
        if (sequence == current) {
            setShortcutHint(QString());
            return;
        }
        QKeySequence trialNew = m_acceptedNew;
        QKeySequence trialShow = m_acceptedShowAll;
        QKeySequence trialHide = m_acceptedHideAll;
        if (which == QLatin1String("new"))
            trialNew = sequence;
        else if (which == QLatin1String("showAll"))
            trialShow = sequence;
        else
            trialHide = sequence;

        const QList<QKeySequence> aiShortcuts{m_acceptedAiTranslate, m_acceptedAiExplain};
        QKeySequence conflictSequence;
        bool conflict = false;
        if (!trialNew.isEmpty()
            && (!hasRequiredShortcutModifier(trialNew) || trialNew == trialShow
                || trialNew == trialHide || trialNew == m_acceptedRecall
                || trialNew == m_acceptedFeatureCenter
                || aiShortcuts.contains(trialNew) || localShortcuts.contains(trialNew))) {
            conflict = true;
            conflictSequence = trialNew;
        } else if (!trialShow.isEmpty()
                   && (!hasRequiredShortcutModifier(trialShow) || trialShow == trialHide
                       || trialShow == m_acceptedRecall
                       || trialShow == m_acceptedFeatureCenter
                       || aiShortcuts.contains(trialShow)
                       || localShortcuts.contains(trialShow))) {
            conflict = true;
            conflictSequence = trialShow;
        } else if (!trialHide.isEmpty()
                   && (!hasRequiredShortcutModifier(trialHide)
                       || trialHide == m_acceptedRecall
                       || trialHide == m_acceptedFeatureCenter
                       || aiShortcuts.contains(trialHide)
                       || localShortcuts.contains(trialHide))) {
            conflict = true;
            conflictSequence = trialHide;
        }
        if (conflict) {
            setShortcutHint(shortcutRejectMessage(conflictSequence));
            return;
        }
        m_acceptedNew = trialNew;
        m_acceptedShowAll = trialShow;
        m_acceptedHideAll = trialHide;
        setNewShortcutText(trialNew);
        setShowAllShortcutText(trialShow);
        setHideAllShortcutText(trialHide);
        setShortcutHint(QString());
        emit shortcutsChanged(trialNew, trialShow, trialHide);
        return;
    }

    if (which == QLatin1String("recall")) {
        if (sequence == m_acceptedRecall) {
            setShortcutHint(QString());
            return;
        }
        const QList<QKeySequence> reserved{m_acceptedNew, m_acceptedShowAll,
                                           m_acceptedHideAll, m_acceptedFeatureCenter,
                                           m_acceptedAiTranslate, m_acceptedAiExplain};
        if (!sequence.isEmpty()
            && (!hasRequiredShortcutModifier(sequence) || reserved.contains(sequence)
                || localShortcuts.contains(sequence))) {
            setShortcutHint(shortcutRejectMessage(sequence));
            return;
        }
        m_acceptedRecall = sequence;
        setRecallShortcutText(sequence);
        setShortcutHint(QString());
        emit recallShortcutChanged(sequence);
        return;
    }

    if (which == QLatin1String("featureCenter")) {
        if (sequence == m_acceptedFeatureCenter) {
            setShortcutHint(QString());
            return;
        }
        const QList<QKeySequence> reserved{m_acceptedNew, m_acceptedShowAll,
                                           m_acceptedHideAll, m_acceptedRecall,
                                           m_acceptedAiTranslate, m_acceptedAiExplain};
        if (!sequence.isEmpty()
            && (!hasRequiredShortcutModifier(sequence) || reserved.contains(sequence)
                || localShortcuts.contains(sequence))) {
            setShortcutHint(shortcutRejectMessage(sequence));
            return;
        }
        m_acceptedFeatureCenter = sequence;
        setFeatureCenterShortcutText(sequence);
        setShortcutHint(QString());
        emit featureCenterShortcutChanged(sequence);
        return;
    }

    if (which == QLatin1String("aiTranslate") || which == QLatin1String("aiExplain")) {
        QKeySequence trialTranslate = m_acceptedAiTranslate;
        QKeySequence trialExplain = m_acceptedAiExplain;
        if (which == QLatin1String("aiTranslate")) {
            if (sequence == trialTranslate) {
                setShortcutHint(QString());
                return;
            }
            trialTranslate = sequence;
        } else {
            if (sequence == trialExplain) {
                setShortcutHint(QString());
                return;
            }
            trialExplain = sequence;
        }
        const QList<QKeySequence> globalShortcuts{m_acceptedNew, m_acceptedShowAll,
                                                  m_acceptedHideAll, m_acceptedRecall,
                                                  m_acceptedFeatureCenter};
        const bool translateConflict = !trialTranslate.isEmpty()
            && (!hasRequiredShortcutModifier(trialTranslate) || trialTranslate == trialExplain
                || globalShortcuts.contains(trialTranslate)
                || localShortcuts.contains(trialTranslate));
        const bool explainConflict = !trialExplain.isEmpty()
            && (!hasRequiredShortcutModifier(trialExplain) || trialExplain == trialTranslate
                || globalShortcuts.contains(trialExplain)
                || localShortcuts.contains(trialExplain));
        if (translateConflict || explainConflict) {
            const QKeySequence rejected = translateConflict ? trialTranslate : trialExplain;
            setShortcutHint(shortcutRejectMessage(rejected));
            return;
        }
        m_acceptedAiTranslate = trialTranslate;
        m_acceptedAiExplain = trialExplain;
        setAiTranslateShortcutText(trialTranslate);
        setAiExplainShortcutText(trialExplain);
        setShortcutHint(QString());
        emit aiShortcutsChanged(trialTranslate, trialExplain);
    }
}

void PreferencesViewModel::restoreShortcutDefaults()
{
    setShortcuts(QKeySequence(QStringLiteral("Alt+1")),
                 QKeySequence(QStringLiteral("Alt+2")),
                 QKeySequence(QStringLiteral("Alt+3")));
    setRecallShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    setFeatureCenterShortcut(QKeySequence(QStringLiteral("Alt+6")));
    setShortcutHint(QString());
    emit restoreDefaultsRequested();
}

void PreferencesViewModel::setDataCounts(int active, int library)
{
    const QString text =
        QStringLiteral("%1 张使用中 · %2 张已入库").arg(active).arg(library);
    if (m_dataCountsText == text)
        return;
    m_dataCountsText = text;
    emit dataCountsChanged();
}

void PreferencesViewModel::requestOpenDataDir()
{
    emit openDataDirRequested();
}

void PreferencesViewModel::setDockAtEdges(bool enabled)
{
    if (m_dockAtEdges == enabled)
        return;
    m_dockAtEdges = enabled;
    emit dockAtEdgesValueChanged();
}

void PreferencesViewModel::toggleDockAtEdges()
{
    const bool next = !m_dockAtEdges;
    setDockAtEdges(next);
    emit dockAtEdgesChanged(next);
}

void PreferencesViewModel::setDefaultFontFamily(const QString &family)
{
    const QString label = family.isEmpty() ? QStringLiteral("JetBrains Mono（内置）") : family;
    const bool resetVisible = !family.isEmpty();
    bool changed = false;
    if (m_defaultFontFamily != family) {
        m_defaultFontFamily = family;
        changed = true;
    }
    if (m_defaultFontLabel != label) {
        m_defaultFontLabel = label;
        changed = true;
    }
    if (m_resetFontVisible != resetVisible) {
        m_resetFontVisible = resetVisible;
        changed = true;
    }
    if (changed)
        emit defaultFontChanged();
}

void PreferencesViewModel::openFontPicker()
{
    const QStringList families = QFontDatabase::families();
    if (m_fontFamilies != families) {
        m_fontFamilies = families;
        emit fontFamiliesChanged();
    }
    if (!m_fontPickerVisible) {
        m_fontPickerVisible = true;
        emit fontPickerVisibleChanged();
    }
}

void PreferencesViewModel::closeFontPicker()
{
    if (!m_fontPickerVisible)
        return;
    m_fontPickerVisible = false;
    emit fontPickerVisibleChanged();
}

void PreferencesViewModel::chooseDefaultFont(const QString &family)
{
    setDefaultFontFamily(family);
    closeFontPicker();
    emit defaultFontFamilyChanged(family);
}

void PreferencesViewModel::resetDefaultFont()
{
    setDefaultFontFamily(QString());
    emit defaultFontFamilyChanged(QString());
}

void PreferencesViewModel::showLibraryPage()
{
    setCurrentPage(1);
}

QString PreferencesViewModel::aiProviderValue() const
{
    if (m_aiProviderIndex < 0 || m_aiProviderIndex >= m_aiProviderItems.size())
        return QString();
    return m_aiProviderItems.at(m_aiProviderIndex).toMap().value(QStringLiteral("id")).toString();
}

QString PreferencesViewModel::aiModelValue() const
{
    if (m_aiModelIndex < 0 || m_aiModelIndex >= m_aiModelItems.size())
        return QString();
    return m_aiModelItems.at(m_aiModelIndex).toMap().value(QStringLiteral("id")).toString();
}

void PreferencesViewModel::setAiProviders(const QList<OpenCodeProvider> &providers,
                                          const QString &providerId,
                                          const QString &modelId,
                                          const QString &errorMessage)
{
    closeComboPopup();
    m_aiProviders = providers;
    // The UI only needs non-sensitive identifiers; never retain API keys there.
    for (OpenCodeProvider &provider : m_aiProviders)
        provider.apiKey.clear();

    m_aiProviderItems.clear();
    for (const OpenCodeProvider &provider : providers) {
        const QString label = provider.displayName == provider.id
            ? provider.id
            : QStringLiteral("%1 (%2)").arg(provider.displayName, provider.id);
        QVariantMap item;
        item.insert(QStringLiteral("id"), provider.id);
        item.insert(QStringLiteral("label"), label);
        m_aiProviderItems.append(item);
    }
    int providerIndex = -1;
    for (int index = 0; index < m_aiProviderItems.size(); ++index) {
        if (m_aiProviderItems.at(index).toMap().value(QStringLiteral("id")).toString()
            == providerId) {
            providerIndex = index;
            break;
        }
    }
    if (providerIndex < 0 && !m_aiProviderItems.isEmpty())
        providerIndex = 0;
    m_aiProviderIndex = providerIndex;
    const QString effectiveProvider = aiProviderValue();
    populateAiModels(effectiveProvider, modelId);
    m_aiProviderEnabled = !providers.isEmpty();
    m_aiModelEnabled = !providers.isEmpty() && !m_aiModelItems.isEmpty();

    if (!errorMessage.isEmpty()) {
        m_aiStatusMessage = errorMessage;
    } else if (providers.isEmpty()) {
        m_aiStatusMessage =
            QStringLiteral("未在 OpenCode 配置中找到可用的 OpenAI 兼容 provider。");
    } else {
        m_aiStatusMessage =
            QStringLiteral("只读读取 OpenCode 配置；切换后立即保存所选 provider/model，"
                           "Key 不由 DNote 保存。");
    }
    emit aiChoicesChanged();
    emit aiStatusChanged();
}

void PreferencesViewModel::populateAiModels(const QString &providerId,
                                            const QString &preferredModel)
{
    m_aiModelItems.clear();
    for (const OpenCodeProvider &provider : m_aiProviders) {
        if (provider.id != providerId)
            continue;
        for (const QString &model : provider.models) {
            QVariantMap item;
            item.insert(QStringLiteral("id"), model);
            item.insert(QStringLiteral("label"), model);
            m_aiModelItems.append(item);
        }
        break;
    }
    int modelIndex = -1;
    for (int index = 0; index < m_aiModelItems.size(); ++index) {
        if (m_aiModelItems.at(index).toMap().value(QStringLiteral("id")).toString()
            == preferredModel) {
            modelIndex = index;
            break;
        }
    }
    if (modelIndex < 0 && !m_aiModelItems.isEmpty())
        modelIndex = 0;
    m_aiModelIndex = modelIndex;
}

void PreferencesViewModel::setAiStatusMessage(const QString &message)
{
    if (m_aiStatusMessage == message)
        return;
    m_aiStatusMessage = message;
    emit aiStatusChanged();
}

void PreferencesViewModel::selectAiProvider(int index)
{
    closeComboPopup();
    if (index < 0 || index >= m_aiProviderItems.size() || index == m_aiProviderIndex)
        return;
    m_aiProviderIndex = index;
    const QString providerId = aiProviderValue();
    populateAiModels(providerId, QString());
    emit aiChoicesChanged();
    emitAiSelection();
}

void PreferencesViewModel::selectAiModel(int index)
{
    closeComboPopup();
    if (index < 0 || index >= m_aiModelItems.size() || index == m_aiModelIndex)
        return;
    m_aiModelIndex = index;
    emit aiChoicesChanged();
    emitAiSelection();
}

void PreferencesViewModel::openComboPopup(const QString &id, qreal x, qreal y, qreal width)
{
    QVariantList items;
    int currentIndex = -1;
    if (id == QLatin1String("aiProviderCombo")) {
        if (!m_aiProviderEnabled || m_aiProviderItems.isEmpty())
            return;
        items = m_aiProviderItems;
        currentIndex = m_aiProviderIndex;
    } else if (id == QLatin1String("aiModelCombo")) {
        if (!m_aiModelEnabled || m_aiModelItems.isEmpty())
            return;
        items = m_aiModelItems;
        currentIndex = m_aiModelIndex;
    } else {
        return;
    }
    if (m_openComboId == id && m_comboPopupItems == items && m_comboPopupIndex == currentIndex
        && qFuzzyCompare(m_comboPopupX + 1.0, x + 1.0)
        && qFuzzyCompare(m_comboPopupY + 1.0, y + 1.0)
        && qFuzzyCompare(m_comboPopupWidth + 1.0, width + 1.0)) {
        return;
    }
    m_openComboId = id;
    m_comboPopupItems = items;
    m_comboPopupIndex = currentIndex;
    m_comboPopupX = x;
    m_comboPopupY = y;
    m_comboPopupWidth = width;
    emit comboPopupChanged();
}

void PreferencesViewModel::closeComboPopup()
{
    if (m_openComboId.isEmpty())
        return;
    m_openComboId.clear();
    m_comboPopupItems.clear();
    m_comboPopupIndex = -1;
    m_comboPopupX = 0;
    m_comboPopupY = 0;
    m_comboPopupWidth = 260;
    emit comboPopupChanged();
}

void PreferencesViewModel::closeComboPopupFor(const QString &id)
{
    if (!id.isEmpty() && m_openComboId == id)
        closeComboPopup();
}

void PreferencesViewModel::chooseComboPopupItem(int index)
{
    const QString id = m_openComboId;
    if (id.isEmpty())
        return;
    closeComboPopup();
    if (id == QLatin1String("aiProviderCombo"))
        selectAiProvider(index);
    else if (id == QLatin1String("aiModelCombo"))
        selectAiModel(index);
}

void PreferencesViewModel::emitAiSelection()
{
    const QString provider = aiProviderValue();
    const QString model = aiModelValue();
    if (!provider.isEmpty() && !model.isEmpty())
        emit aiSelectionChanged(provider, model);
}

void PreferencesViewModel::setMemoryEnabled(bool enabled)
{
    if (m_memoryEnabled == enabled)
        return;
    m_memoryEnabled = enabled;
    emit memoryEnabledValueChanged();
}

void PreferencesViewModel::toggleMemory()
{
    const bool next = !m_memoryEnabled;
    setMemoryEnabled(next);
    emit memoryEnabledChanged(next);
}

void PreferencesViewModel::organizeMemory()
{
    if (!m_memoryEnabled)
        return;
    emit organizeMemoryRequested();
}

void PreferencesViewModel::setMemoryStatus(int extractedNotes, int pendingNotes,
                                           const QString &lastError, bool organizing)
{
    QString text;
    if (organizing) {
        text = QStringLiteral("正在整理...");
    } else {
        text = QStringLiteral("已整理 %1 篇 · 待整理 %2 篇")
                   .arg(extractedNotes)
                   .arg(pendingNotes);
        if (!lastError.trimmed().isEmpty()) {
            QString error = lastError.simplified();
            if (error.size() > 120)
                error = error.left(120) + QStringLiteral("…");
            text += QStringLiteral("\n上次错误：%1").arg(error);
        }
    }
    if (m_memoryStatusText == text)
        return;
    m_memoryStatusText = text;
    emit memoryStatusChanged();
}

void PreferencesViewModel::setCloudServerUrl(const QString &url)
{
    if (m_cloudServerUrl == url)
        return;
    m_cloudServerUrl = url;
    emit cloudServerUrlChanged();
}

void PreferencesViewModel::setCloudUsername(const QString &username)
{
    if (m_cloudUsername == username)
        return;
    m_cloudUsername = username;
    emit cloudUsernameChanged();
}

void PreferencesViewModel::setCloudPassword(const QString &password)
{
    if (m_cloudPassword == password)
        return;
    m_cloudPassword = password;
    emit cloudPasswordChanged();
}

void PreferencesViewModel::setCloudSessionState(const QString &serverUrl,
                                                const QString &username,
                                                bool loggedIn,
                                                const QString &statusMessage)
{
    if (!serverUrl.isEmpty())
        setCloudServerUrl(serverUrl);
    if (!username.isEmpty())
        setCloudUsername(username);
    if (m_cloudLoggedIn != loggedIn) {
        m_cloudLoggedIn = loggedIn;
        emit cloudSessionChanged();
    }
    if (!statusMessage.isEmpty())
        setCloudStatusMessage(statusMessage);
}

void PreferencesViewModel::setCloudStatusMessage(const QString &message)
{
    if (m_cloudStatusMessage == message)
        return;
    m_cloudStatusMessage = message;
    emit cloudStatusMessageChanged();
}

void PreferencesViewModel::setCloudBusy(bool busy)
{
    const bool oldBusy = m_cloudBusy;
    const bool oldCancel = m_cloudCancelEnabled;
    m_cloudBusy = busy;
    if (busy)
        m_cloudCancelEnabled = true;
    if (oldCancel != m_cloudCancelEnabled)
        emit cloudCancelEnabledChanged();
    if (oldBusy != m_cloudBusy)
        emit cloudBusyChanged();
}

void PreferencesViewModel::setCloudCancelEnabled(bool enabled)
{
    if (m_cloudCancelEnabled == enabled)
        return;
    m_cloudCancelEnabled = enabled;
    emit cloudCancelEnabledChanged();
}

void PreferencesViewModel::setCloudAutoSync(bool enabled)
{
    if (m_cloudAutoSync == enabled)
        return;
    m_cloudAutoSync = enabled;
    emit cloudAutoSyncValueChanged();
}

void PreferencesViewModel::toggleCloudAutoSync()
{
    if (m_cloudBusy)
        return;
    const bool next = !m_cloudAutoSync;
    setCloudAutoSync(next);
    emit cloudAutoSyncChanged(next);
}

void PreferencesViewModel::clearCloudPassword()
{
    if (m_cloudPassword.isEmpty())
        return;
    m_cloudPassword.clear();
    emit cloudPasswordChanged();
}

void PreferencesViewModel::loginCloud()
{
    if (m_cloudBusy)
        return;
    emit cloudLoginRequested(m_cloudServerUrl.trimmed(), m_cloudUsername.trimmed(),
                             m_cloudPassword);
}

void PreferencesViewModel::registerCloud()
{
    if (m_cloudBusy)
        return;
    emit cloudRegisterRequested(m_cloudServerUrl.trimmed(), m_cloudUsername.trimmed(),
                                m_cloudPassword);
}

void PreferencesViewModel::logoutCloud()
{
    if (m_cloudBusy || !m_cloudLoggedIn)
        return;
    emit cloudLogoutRequested();
}

void PreferencesViewModel::uploadCloud()
{
    if (m_cloudBusy || !m_cloudLoggedIn)
        return;
    emit cloudUploadRequested();
}

void PreferencesViewModel::restoreCloud()
{
    if (m_cloudBusy || !m_cloudLoggedIn)
        return;
    emit cloudRestoreRequested();
}

void PreferencesViewModel::cancelCloud()
{
    if (!m_cloudBusy || !m_cloudCancelEnabled)
        return;
    emit cloudCancelRequested();
}

bool PreferencesViewModel::updateCheckEnabled() const
{
    return !m_updateChecking && !m_updateDownloading && !m_updateInstalling;
}

bool PreferencesViewModel::updateDownloadVisible() const
{
    const bool showAvailable = m_updateAvailable && !m_updateInstalling;
    return showAvailable && !m_updateDownloading && !m_updateInstallReady;
}

bool PreferencesViewModel::updateInstallVisible() const
{
    const bool showAvailable = m_updateAvailable && !m_updateInstalling;
    return showAvailable && m_updateInstallReady && !m_updateDownloading;
}

bool PreferencesViewModel::updateInstallEnabled() const
{
    return updateInstallVisible() && m_updateCanInstall;
}

bool PreferencesViewModel::updateSkipVisible() const
{
    const bool showAvailable = m_updateAvailable && !m_updateInstalling;
    return showAvailable && !m_updateDownloading && !m_updateInstallReady;
}

bool PreferencesViewModel::updateInstallHintVisible() const
{
    const bool showAvailable = m_updateAvailable && !m_updateInstalling;
    return showAvailable && !m_updateCanInstall && !m_updateInstallReason.isEmpty();
}

void PreferencesViewModel::setUpdateAutoCheck(bool enabled)
{
    if (m_updateAutoCheck == enabled)
        return;
    m_updateAutoCheck = enabled;
    emit updateAutoCheckValueChanged();
}

void PreferencesViewModel::toggleUpdateAutoCheck()
{
    if (!updateAutoCheckEnabled())
        return;
    const bool next = !m_updateAutoCheck;
    setUpdateAutoCheck(next);
    emit updateAutoCheckChanged(next);
}

void PreferencesViewModel::setUpdateCurrentVersion(const QString &version)
{
    m_updateCurrentVersion = version;
    const QString label = QStringLiteral("当前版本 %1").arg(version);
    if (m_updateCurrentVersionLabel == label)
        return;
    m_updateCurrentVersionLabel = label;
    emit updateCurrentVersionChanged();
}

void PreferencesViewModel::setUpdateStatusMessage(const QString &message)
{
    if (m_updateStatusMessage == message)
        return;
    m_updateStatusMessage = message;
    emit updateStatusChanged();
}

void PreferencesViewModel::setUpdateReleaseNotes(const QString &notes)
{
    const QString trimmed = notes.trimmed();
    if (m_updateReleaseNotes == trimmed)
        return;
    m_updateReleaseNotes = trimmed;
    emit updateReleaseNotesChanged();
}

void PreferencesViewModel::setUpdateAvailable(bool available, bool canInstall,
                                             const QString &installBlockReason)
{
    m_updateAvailable = available;
    m_updateCanInstall = canInstall;
    m_updateInstallReason = installBlockReason;
    if (!available)
        m_updateInstallReady = false;
    emit updateStateChanged();
}

void PreferencesViewModel::setUpdateInstallReady(bool ready)
{
    if (m_updateInstallReady == ready)
        return;
    m_updateInstallReady = ready;
    emit updateStateChanged();
}

void PreferencesViewModel::setUpdateBusy(bool checking, bool downloading, bool installing)
{
    if (m_updateChecking == checking && m_updateDownloading == downloading
        && m_updateInstalling == installing) {
        return;
    }
    m_updateChecking = checking;
    m_updateDownloading = downloading;
    m_updateInstalling = installing;
    emit updateStateChanged();
}

void PreferencesViewModel::setUpdateDownloadProgress(qint64 received, qint64 total)
{
    if (total > 0) {
        const qint64 clamped = qBound<qint64>(0, received, total);
        m_updateProgressValue = static_cast<int>(clamped * 100 / total);
        m_updateProgressIndeterminate = false;
        m_updateProgressText = QStringLiteral("%1%").arg(m_updateProgressValue);
    } else {
        m_updateProgressValue = 0;
        m_updateProgressIndeterminate = true;
        m_updateProgressText.clear();
    }
    emit updateProgressChanged();
}

void PreferencesViewModel::checkUpdate()
{
    if (!updateCheckEnabled())
        return;
    emit checkUpdateRequested();
}

void PreferencesViewModel::downloadUpdate()
{
    if (!updateDownloadEnabled())
        return;
    emit downloadUpdateRequested();
}

void PreferencesViewModel::cancelUpdateDownload()
{
    if (!updateCancelEnabled())
        return;
    emit cancelUpdateDownloadRequested();
}

void PreferencesViewModel::installUpdate()
{
    if (!updateInstallEnabled())
        return;
    emit installUpdateRequested();
}

void PreferencesViewModel::skipUpdateVersion()
{
    if (!updateSkipEnabled())
        return;
    emit skipUpdateVersionRequested();
}

void PreferencesViewModel::requestNewNote()
{
    emit newNoteRequested();
}

void PreferencesViewModel::requestShowAll()
{
    emit showAllRequested();
}

void PreferencesViewModel::requestHideAll()
{
    emit hideAllRequested();
}

void PreferencesViewModel::requestLibrary()
{
    emit libraryRequested();
}

void PreferencesViewModel::requestRecall()
{
    emit recallRequested();
}

void PreferencesViewModel::requestImportMarkdown()
{
    emit importMarkdownRequested();
}

void PreferencesViewModel::requestImportLibraryFolder()
{
    emit importLibraryFolderRequested();
}

void PreferencesViewModel::requestExportMarkdown()
{
    emit exportMarkdownRequested();
}

void PreferencesViewModel::requestQuit()
{
    emit quitRequested();
}
