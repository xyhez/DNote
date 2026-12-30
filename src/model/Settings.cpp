#include "Settings.h"

#include "util/Paths.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>

Settings::Settings(const QString &filePath)
    : m_filePath(filePath.isEmpty() ? Paths::configFile() : filePath)
    , m_settings(m_filePath, QSettings::IniFormat)
{
    Paths::ensureDir(QFileInfo(m_filePath).absolutePath());
}

QKeySequence Settings::readShortcut(const QString &key, const QKeySequence &fallback) const
{
    // A cleared shortcut is stored as an empty string and must stay cleared;
    // only a missing key falls back to the default.
    if (!m_settings.contains(key))
        return fallback;
    return QKeySequence::fromString(m_settings.value(key).toString());
}

void Settings::writeShortcut(const QString &key, const QKeySequence &sequence)
{
    m_settings.setValue(key, sequence.toString(QKeySequence::PortableText));
    m_settings.sync();
}

QKeySequence Settings::newShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/new"), QKeySequence(QStringLiteral("Alt+1")));
}

QKeySequence Settings::showAllShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/showAll"), QKeySequence(QStringLiteral("Alt+2")));
}

QKeySequence Settings::hideAllShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/hideAll"), QKeySequence(QStringLiteral("Alt+3")));
}

void Settings::setNewShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/new"), sequence);
}

void Settings::setShowAllShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/showAll"), sequence);
}

void Settings::setHideAllShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/hideAll"), sequence);
}

QKeySequence Settings::aiTranslateShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/aiTranslate"),
                        QKeySequence(QStringLiteral("Alt+4")));
}

QKeySequence Settings::aiExplainShortcut() const
{
    const QKeySequence fallback(QStringLiteral("Alt+5"));
    if (!m_settings.contains(QStringLiteral("shortcuts/aiExplain"))
        && m_settings.contains(QStringLiteral("shortcuts/aiSummarize"))) {
        return readShortcut(QStringLiteral("shortcuts/aiSummarize"), fallback);
    }
    return readShortcut(QStringLiteral("shortcuts/aiExplain"), fallback);
}

void Settings::setAiTranslateShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/aiTranslate"), sequence);
}

void Settings::setAiExplainShortcut(const QKeySequence &sequence)
{
    m_settings.remove(QStringLiteral("shortcuts/aiSummarize"));
    writeShortcut(QStringLiteral("shortcuts/aiExplain"), sequence);
}

QKeySequence Settings::recallShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/recall"),
                        QKeySequence(QStringLiteral("Ctrl+I")));
}

void Settings::setRecallShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/recall"), sequence);
}

QKeySequence Settings::featureCenterShortcut() const
{
    return readShortcut(QStringLiteral("shortcuts/featureCenter"),
                        QKeySequence(QStringLiteral("Alt+6")));
}

void Settings::setFeatureCenterShortcut(const QKeySequence &sequence)
{
    writeShortcut(QStringLiteral("shortcuts/featureCenter"), sequence);
}

void Settings::restoreShortcutDefaults()
{
    m_settings.remove(QStringLiteral("shortcuts"));
    m_settings.sync();
}

QList<PrivacyEntry> Settings::privacyEntries() const
{
    QList<PrivacyEntry> entries;
    QSet<QString> seenIds;
    const QString json =
        m_settings.value(QStringLiteral("privacy/entries")).toString().trimmed();
    if (json.isEmpty())
        return entries;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray())
        return entries;
    const QJsonArray array = document.array();
    for (const QJsonValue &value : array) {
        if (!value.isObject())
            continue;
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("id")).toString().trimmed();
        const QString filePath =
            object.value(QStringLiteral("filePath")).toString().trimmed();
        if (id.isEmpty() || filePath.isEmpty() || seenIds.contains(id))
            continue;
        seenIds.insert(id);
        PrivacyEntry entry;
        entry.id = id;
        entry.filePath = filePath;
        entry.shortcut = QKeySequence::fromString(
            object.value(QStringLiteral("shortcut")).toString(),
            QKeySequence::PortableText);
        const double progress = object.value(QStringLiteral("progress")).toDouble(0.0);
        entry.progress = qBound(0.0, progress, 1.0);
        entries.append(entry);
    }
    return entries;
}

void Settings::setPrivacyEntries(const QList<PrivacyEntry> &entries)
{
    if (entries.isEmpty()) {
        m_settings.remove(QStringLiteral("privacy/entries"));
        m_settings.sync();
        return;
    }
    QJsonArray array;
    QSet<QString> seenIds;
    for (const PrivacyEntry &entry : entries) {
        const QString id = entry.id.trimmed();
        if (id.isEmpty() || entry.filePath.trimmed().isEmpty() || seenIds.contains(id))
            continue;
        seenIds.insert(id);
        QJsonObject object;
        object.insert(QStringLiteral("id"), id);
        object.insert(QStringLiteral("filePath"), entry.filePath.trimmed());
        object.insert(QStringLiteral("shortcut"),
                      entry.shortcut.toString(QKeySequence::PortableText));
        object.insert(QStringLiteral("progress"), qBound(0.0, entry.progress, 1.0));
        array.append(object);
    }
    if (array.isEmpty())
        m_settings.remove(QStringLiteral("privacy/entries"));
    else
        m_settings.setValue(QStringLiteral("privacy/entries"),
                            QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
    m_settings.sync();
}

void Settings::setPrivacyProgress(const QString &id, double progress)
{
    QList<PrivacyEntry> entries = privacyEntries();
    bool changed = false;
    const double clamped = qBound(0.0, progress, 1.0);
    for (PrivacyEntry &entry : entries) {
        if (entry.id != id)
            continue;
        if (qFuzzyCompare(entry.progress + 1.0, clamped + 1.0))
            return;
        entry.progress = clamped;
        changed = true;
        break;
    }
    if (changed)
        setPrivacyEntries(entries);
}

bool Settings::dockAtEdges() const
{
    return m_settings.value(QStringLiteral("behavior/dockAtEdges"), true).toBool();
}

void Settings::setDockAtEdges(bool enabled)
{
    m_settings.setValue(QStringLiteral("behavior/dockAtEdges"), enabled);
    m_settings.sync();
}

QString Settings::defaultFontFamily() const
{
    return m_settings.value(QStringLiteral("appearance/defaultFontFamily")).toString();
}

void Settings::setDefaultFontFamily(const QString &family)
{
    if (family.isEmpty())
        m_settings.remove(QStringLiteral("appearance/defaultFontFamily"));
    else
        m_settings.setValue(QStringLiteral("appearance/defaultFontFamily"), family);
    m_settings.sync();
}

bool Settings::firstRun() const
{
    return m_settings.value(QStringLiteral("app/firstRun"), true).toBool();
}

void Settings::setFirstRun(bool firstRun)
{
    m_settings.setValue(QStringLiteral("app/firstRun"), firstRun);
    m_settings.sync();
}

bool Settings::memoryEnabled() const
{
    return m_settings.value(QStringLiteral("memory/enabled"), true).toBool();
}

void Settings::setMemoryEnabled(bool enabled)
{
    m_settings.setValue(QStringLiteral("memory/enabled"), enabled);
    m_settings.sync();
}

bool Settings::autoCheckUpdates() const
{
    return m_settings.value(QStringLiteral("update/autoCheck"), true).toBool();
}

void Settings::setAutoCheckUpdates(bool enabled)
{
    m_settings.setValue(QStringLiteral("update/autoCheck"), enabled);
    m_settings.sync();
}

QString Settings::updateChannel() const
{
    const QString channel =
        m_settings.value(QStringLiteral("update/channel"), QStringLiteral("stable"))
            .toString()
            .trimmed();
    return channel.isEmpty() ? QStringLiteral("stable") : channel;
}

void Settings::setUpdateChannel(const QString &channel)
{
    const QString normalized = channel.trimmed();
    if (normalized.isEmpty())
        m_settings.remove(QStringLiteral("update/channel"));
    else
        m_settings.setValue(QStringLiteral("update/channel"), normalized);
    m_settings.sync();
}

QString Settings::updateServerUrl() const
{
    const QString url =
        m_settings.value(QStringLiteral("update/serverUrl"),
                         QStringLiteral("https://8.141.113.19"))
            .toString()
            .trimmed();
    return url.isEmpty() ? QStringLiteral("https://8.141.113.19") : url;
}

void Settings::setUpdateServerUrl(const QString &url)
{
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty())
        m_settings.remove(QStringLiteral("update/serverUrl"));
    else
        m_settings.setValue(QStringLiteral("update/serverUrl"), trimmed);
    m_settings.sync();
}

QString Settings::skippedUpdateVersion() const
{
    return m_settings.value(QStringLiteral("update/skippedVersion")).toString().trimmed();
}

void Settings::setSkippedUpdateVersion(const QString &version)
{
    const QString trimmed = version.trimmed();
    if (trimmed.isEmpty())
        m_settings.remove(QStringLiteral("update/skippedVersion"));
    else
        m_settings.setValue(QStringLiteral("update/skippedVersion"), trimmed);
    m_settings.sync();
}

QDateTime Settings::lastUpdateCheck() const
{
    const QString raw = m_settings.value(QStringLiteral("update/lastCheckAt")).toString();
    if (raw.isEmpty())
        return QDateTime();
    QDateTime parsed = QDateTime::fromString(raw, Qt::ISODate);
    if (parsed.isValid())
        parsed = parsed.toUTC();
    return parsed;
}

void Settings::setLastUpdateCheck(const QDateTime &time)
{
    if (!time.isValid())
        m_settings.remove(QStringLiteral("update/lastCheckAt"));
    else
        m_settings.setValue(QStringLiteral("update/lastCheckAt"),
                            time.toUTC().toString(Qt::ISODate));
    m_settings.sync();
}

void Settings::sync()
{
    m_settings.sync();
}
