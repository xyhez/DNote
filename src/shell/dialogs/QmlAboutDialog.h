#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QEvent;
class QQuickView;

/**
 * @brief QQuickView host mirroring AppController::showAbout().
 *
 * QML/desktop-neutral text updated in Phase 4C. Closing reports
 * closeRequested()/closed() and hides the view immediately.
 */
class QmlAboutDialog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString titleText READ titleText CONSTANT)
    Q_PROPERTY(QString version READ version NOTIFY versionChanged)
    Q_PROPERTY(QString headingText READ headingText NOTIFY versionChanged)
    Q_PROPERTY(QString descriptionText READ descriptionText CONSTANT)
    Q_PROPERTY(QString dataText READ dataText CONSTANT)

public:
    explicit QmlAboutDialog(QObject *parent = nullptr);
    ~QmlAboutDialog() override;

    void setVersion(const QString &version);

    QString titleText() const;
    QString version() const { return m_version; }
    QString headingText() const;
    QString descriptionText() const;
    QString dataText() const;
    QString aboutText() const;

    void open();
    void show();
    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;
    bool isOpen() const;

    Q_INVOKABLE void requestClose();
    Q_INVOKABLE void close();

signals:
    void versionChanged();
    void closeRequested();
    void closed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QString m_version;
    bool m_open = false;
    bool m_closing = false;
    QQuickView *m_view = nullptr;
    QStringList m_loadWarnings;
};
