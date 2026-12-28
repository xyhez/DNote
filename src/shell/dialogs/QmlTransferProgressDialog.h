#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QEvent;
class QQuickView;

/**
 * @brief QQuickView host mirroring the old TransferProgressDialog behaviour.
 *
 * The old modal Widgets window is replaced by open() plus viewRequested() /
 * closeRequested() signals. isViewButtonVisible() reports the logical visibility
 * prepared by finish(), independent of whether the window has been shown yet.
 */
class QmlTransferProgressDialog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows CONSTANT)
    Q_PROPERTY(QVariantList statusCodes READ statusCodes NOTIFY stateChanged)
    Q_PROPERTY(QStringList statusTexts READ statusTexts NOTIFY stateChanged)
    Q_PROPERTY(QStringList details READ details NOTIFY stateChanged)
    Q_PROPERTY(QString titleText READ titleText NOTIFY stateChanged)
    Q_PROPERTY(QString footerText READ footerText NOTIFY stateChanged)
    Q_PROPERTY(int footerState READ footerState NOTIFY stateChanged)
    Q_PROPERTY(bool viewButtonVisible READ isViewButtonVisible NOTIFY stateChanged)
    Q_PROPERTY(bool finished READ isFinished NOTIFY stateChanged)
    Q_PROPERTY(int rowCount READ count CONSTANT)

public:
    enum class Kind {
        Import,
        Export,
    };
    enum class Status {
        Pending,
        Processing,
        Success,
        Failed,
    };

    explicit QmlTransferProgressDialog(Kind kind, const QStringList &fileNames,
                                       QObject *parent = nullptr);
    ~QmlTransferProgressDialog() override;

    Kind kind() const { return m_kind; }
    int count() const { return m_fileNames.size(); }
    Status statusAt(int index) const;
    QString statusTextAt(int index) const;
    QString detailAt(int index) const;

    QString titleText() const;
    QString footerText() const;
    int footerState() const;

    void setStatus(int index, Status status, const QString &detail = QString());
    void finish();

    bool isFinished() const { return m_finished; }
    bool isViewButtonVisible() const;
    int successCount() const;
    int failureCount() const;

    QVariantList rows() const { return m_rows; }
    QVariantList statusCodes() const;
    QStringList statusTexts() const;
    QStringList details() const;

    void open();
    void show();
    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

    Q_INVOKABLE void requestView();
    Q_INVOKABLE void requestClose();

signals:
    void stateChanged();
    void viewRequested();
    void closeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Row {
        Status status = Status::Pending;
        QString detail;
    };

    QString operationName() const;
    void buildRows();

    Kind m_kind;
    QStringList m_fileNames;
    QList<Row> m_rowsData;
    QVariantList m_rows;
    bool m_finished = false;

    QQuickView *m_view = nullptr;
    QStringList m_loadWarnings;
};
