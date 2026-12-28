#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QStringList>

#include <functional>

class QEvent;
class QQuickView;

/**
 * @brief Async QML dialog service replacing direct QMessageBox/QFileDialog/QInputDialog use.
 *
 * Visible message/confirm/input dialogs are rendered by MessageDialog.qml.
 * Results are delivered asynchronously through typed signals carrying a request
 * id and, when supplied, a per-call callback. Requests made while another is
 * active (including from inside a resolution callback) are queued FIFO.
 *
 * File/folder pickers are deliberately not implemented with a QWidget here:
 * callers inject an OpenFileProvider / OpenFilesProvider / DirectoryProvider
 * (for example a native platform dialog facade). With no provider set, the
 * picker immediately resolves with an empty result, which means cancelled.
 */
class QmlDialogService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY currentChanged)
    Q_PROPERTY(int activeRequestId READ activeRequestId NOTIFY currentChanged)
    Q_PROPERTY(QString kind READ kind NOTIFY currentChanged)
    Q_PROPERTY(QString title READ title NOTIFY currentChanged)
    Q_PROPERTY(QString message READ message NOTIFY currentChanged)
    Q_PROPERTY(QString acceptText READ acceptText NOTIFY currentChanged)
    Q_PROPERTY(QString rejectText READ rejectText NOTIFY currentChanged)
    Q_PROPERTY(bool showReject READ showReject NOTIFY currentChanged)
    Q_PROPERTY(bool inputVisible READ inputVisible NOTIFY currentChanged)
    Q_PROPERTY(QString inputText READ inputText WRITE setInputText NOTIFY currentChanged)

public:
    using OpenFileProvider =
        std::function<QString(const QString &title, const QString &directory,
                              const QString &filter)>;
    using OpenFilesProvider =
        std::function<QStringList(const QString &title, const QString &directory,
                                  const QString &filter)>;
    using DirectoryProvider =
        std::function<QString(const QString &title, const QString &directory)>;

    explicit QmlDialogService(QObject *parent = nullptr);
    ~QmlDialogService() override;

    /**
     * @brief Asks a yes/no confirmation question. Defaults match QMessageBox::question.
     */
    int confirm(const QString &title, const QString &message,
                std::function<void(bool)> callback = {});
    int confirm(const QString &title, const QString &message,
                const QString &acceptText, const QString &rejectText,
                std::function<void(bool)> callback = {});

    /**
     * @brief Shows a single-button warning box.
     */
    int warning(const QString &title, const QString &message,
                std::function<void()> callback = {});

    /**
     * @brief Shows a single-button information box.
     */
    int information(const QString &title, const QString &message,
                    std::function<void()> callback = {});

    /**
     * @brief Shows a text input dialog with the given label and initial text.
     */
    int inputText(const QString &title, const QString &label,
                  const QString &initialText = QString(),
                  std::function<void(bool, const QString &)> callback = {});

    /**
     * @brief Requests one file through the injected single-file provider.
     */
    int selectOpenFile(const QString &title, const QString &directory,
                       const QString &filter = QString(),
                       std::function<void(const QString &)> callback = {});

    /**
     * @brief Requests Markdown files through the injected provider.
     */
    int selectOpenFiles(const QString &title, const QString &directory,
                        const QString &filter = QString(),
                        std::function<void(const QStringList &)> callback = {});

    /**
     * @brief Requests a directory through the injected provider.
     */
    int selectDirectory(const QString &title, const QString &directory,
                        std::function<void(const QString &)> callback = {});

    void setOpenFileProvider(OpenFileProvider provider);
    void setOpenFilesProvider(OpenFilesProvider provider);
    void setDirectoryProvider(DirectoryProvider provider);
    bool hasOpenFileProvider() const;
    bool hasOpenFilesProvider() const;
    bool hasDirectoryProvider() const;

    bool active() const { return m_hasCurrent; }
    int activeRequestId() const;
    QString kind() const;
    QString title() const;
    QString message() const;
    QString acceptText() const;
    QString rejectText() const;
    bool showReject() const;
    bool inputVisible() const;
    QString inputText() const;
    void setInputText(const QString &text);

    QQuickView *view() const { return m_view; }
    QStringList loadErrors() const;

    Q_INVOKABLE void accept();
    Q_INVOKABLE void cancel();

signals:
    void currentChanged();
    void confirmResolved(int requestId, bool accepted);
    void warningResolved(int requestId);
    void informationResolved(int requestId);
    void inputResolved(int requestId, bool accepted, const QString &text);
    void openFileResolved(int requestId, const QString &file);
    void openFilesResolved(int requestId, const QStringList &files);
    void directoryResolved(int requestId, const QString &directory);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class RequestKind {
        Confirm,
        Warning,
        Information,
        Input,
    };

    struct Request {
        int id = 0;
        RequestKind kind = RequestKind::Confirm;
        QString title;
        QString message;
        QString acceptText;
        QString rejectText;
        QString inputText;
        bool showReject = false;
        std::function<void(bool)> confirmCallback;
        std::function<void()> voidCallback;
        std::function<void(bool, const QString &)> inputCallback;
    };

    int enqueue(Request request);
    void startRequest(Request request);
    void resolveCurrent(bool accepted);
    void startQueuedIfIdle();

    OpenFileProvider m_openFileProvider;
    OpenFilesProvider m_openFilesProvider;
    DirectoryProvider m_directoryProvider;

    QQueue<Request> m_pending;
    Request m_current;
    bool m_hasCurrent = false;
    bool m_resolving = false;
    int m_nextRequestId = 1;

    QQuickView *m_view = nullptr;
    QStringList m_loadWarnings;
};
