#pragma once

#include <QCursor>
#include <QGuiApplication>
#include <QList>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickView>
#include <QRect>
#include <QScreen>
#include <QString>
#include <QStringList>

#include <algorithm>

/**
 * @brief Shared helpers for the QML dialog hosts.
 *
 * Model/theme data now comes from the official dnote_model and dnote_theme
 * helpers (linked into dnote_qml_dialogs_shell). Only the small location-input
 * prefix and QQuickView lifecycle helpers remain local.
 */
namespace DialogSupport {

inline bool hasParentSegment(const QString &raw)
{
    QString text = raw;
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList segments = text.split(QLatin1Char('/'));
    for (const QString &segment : segments) {
        if (segment.trimmed() == QLatin1String(".."))
            return true;
    }
    return false;
}

inline QString normalizedPrefix(const QString &raw)
{
    QString text = raw;
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    text = text.trimmed();
    while (text.startsWith(QLatin1Char('/')))
        text.remove(0, 1);
    return text;
}

inline QString longestCommonPrefix(const QStringList &values)
{
    if (values.isEmpty())
        return QString();
    QString prefix = values.first();
    for (int i = 1; i < values.size(); ++i) {
        const QString &value = values.at(i);
        int length = 0;
        const int limit = std::min(prefix.size(), value.size());
        while (length < limit && prefix.at(length) == value.at(length))
            ++length;
        prefix.truncate(length);
        if (prefix.isEmpty())
            break;
    }
    return prefix;
}

inline void appendUnique(QStringList &list, const QString &text)
{
    if (!text.isEmpty() && !list.contains(text))
        list.append(text);
}

inline void captureQmlWarnings(QQuickView *view, QStringList *warnings)
{
    if (!view || !warnings)
        return;
    QQmlEngine *engine = view->engine();
    if (!engine)
        return;
    QObject::connect(engine, &QQmlEngine::warnings, view,
                     [warnings](const QList<QQmlError> &items) {
                         for (const QQmlError &error : items)
                             appendUnique(*warnings, error.toString());
                     });
}

inline QStringList loadErrorsFor(QQuickView *view, const QStringList &captured)
{
    QStringList messages = captured;
    if (view) {
        for (const QQmlError &error : view->errors())
            appendUnique(messages, error.toString());
    }
    return messages;
}

inline void showCentered(QQuickView *view)
{
    if (!view)
        return;
    if (!view->isVisible()) {
        QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect available = screen->availableGeometry();
            view->setPosition(available.center()
                              - QPoint(view->width() / 2, view->height() / 2));
        }
    }
    view->show();
    if (QGuiApplication::platformName() != QLatin1String("offscreen"))
        view->raise();
    view->requestActivate();
}

inline void focusRoot(QQuickView *view)
{
    if (!view || !view->rootObject())
        return;
    if (auto *rootItem = qobject_cast<QQuickItem *>(view->rootObject()))
        rootItem->forceActiveFocus();
}

} // namespace DialogSupport
