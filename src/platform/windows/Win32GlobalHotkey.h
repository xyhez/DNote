#pragma once

#include "platform/GlobalHotkey.h"

#include <QAbstractNativeEventFilter>
#include <QHash>
#include <QSet>

class QTimer;

/**
 * @brief Windows global shortcut backend using RegisterHotKey.
 */
class Win32GlobalHotkey : public GlobalHotkey, public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    explicit Win32GlobalHotkey(QObject *parent = nullptr);
    ~Win32GlobalHotkey() override;

    bool start(const QMap<QString, QKeySequence> &bindings) override;
    void stop() override;
    QString lastError() const override;

    bool nativeEventFilter(const QByteArray &eventType, void *message,
                           qintptr *result) override;

private:
    void pollReleased();

    QHash<int, QString> m_active;
    QHash<int, int> m_activeVirtualKeys;
    QSet<int> m_pressedIds;
    QTimer *m_releaseTimer = nullptr;
    QString m_lastError;
    bool m_filterInstalled = false;
};
