#include "QmlPreferencesWindow.h"

#include "LibraryViewModel.h"
#include "NoteIconImageProvider.h"
#include "PreferencesViewModel.h"

#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

namespace {

const QUrl kPreferencesWindowUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Preferences/PreferencesWindow.qml"));
const QString kWindowTitle = QStringLiteral("功能中心");

} // namespace

QmlPreferencesWindow::QmlPreferencesWindow(QObject *parent)
    : QObject(parent)
{
    m_model = new PreferencesViewModel;
    m_libraryModel = new LibraryViewModel;
    m_view = new QQuickView;
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_view->setColor(Qt::transparent);
    m_view->setTitle(kWindowTitle);
    m_view->resize(920, 640);
    m_view->installEventFilter(this);
    m_view->rootContext()->setContextProperty(QStringLiteral("preferencesModel"), m_model);
    m_view->rootContext()->setContextProperty(QStringLiteral("libraryModel"), m_libraryModel);
    m_view->engine()->addImageProvider(QStringLiteral("noteicon"), new NoteIconImageProvider);
    m_view->setSource(kPreferencesWindowUrl);
    centerWindow();

    connect(m_view, &QWindow::visibleChanged, this, [this](bool visible) {
        setNotifiedVisible(visible);
    });
    connect(m_view, &QQuickWindow::closing, this, [this]() {
        QTimer::singleShot(0, this, [this] {
            if (m_view)
                setNotifiedVisible(m_view->isVisible());
        });
    });

    connect(m_model, &PreferencesViewModel::shortcutsChanged, this,
            &QmlPreferencesWindow::shortcutsChanged);
    connect(m_model, &PreferencesViewModel::restoreDefaultsRequested, this,
            &QmlPreferencesWindow::restoreDefaultsRequested);
    connect(m_model, &PreferencesViewModel::recallShortcutChanged, this,
            &QmlPreferencesWindow::recallShortcutChanged);
    connect(m_model, &PreferencesViewModel::featureCenterShortcutChanged, this,
            &QmlPreferencesWindow::featureCenterShortcutChanged);
    connect(m_model, &PreferencesViewModel::openDataDirRequested, this,
            &QmlPreferencesWindow::openDataDirRequested);
    connect(m_model, &PreferencesViewModel::dockAtEdgesChanged, this,
            &QmlPreferencesWindow::dockAtEdgesChanged);
    connect(m_model, &PreferencesViewModel::defaultFontFamilyChanged, this,
            &QmlPreferencesWindow::defaultFontFamilyChanged);
    connect(m_model, &PreferencesViewModel::aiShortcutsChanged, this,
            &QmlPreferencesWindow::aiShortcutsChanged);
    connect(m_model, &PreferencesViewModel::aiSelectionChanged, this,
            &QmlPreferencesWindow::aiSelectionChanged);
    connect(m_model, &PreferencesViewModel::memoryEnabledChanged, this,
            &QmlPreferencesWindow::memoryEnabledChanged);
    connect(m_model, &PreferencesViewModel::organizeMemoryRequested, this,
            &QmlPreferencesWindow::organizeMemoryRequested);
    connect(m_model, &PreferencesViewModel::cloudLoginRequested, this,
            &QmlPreferencesWindow::cloudLoginRequested);
    connect(m_model, &PreferencesViewModel::cloudRegisterRequested, this,
            &QmlPreferencesWindow::cloudRegisterRequested);
    connect(m_model, &PreferencesViewModel::cloudLogoutRequested, this,
            &QmlPreferencesWindow::cloudLogoutRequested);
    connect(m_model, &PreferencesViewModel::cloudUploadRequested, this,
            &QmlPreferencesWindow::cloudUploadRequested);
    connect(m_model, &PreferencesViewModel::cloudRestoreRequested, this,
            &QmlPreferencesWindow::cloudRestoreRequested);
    connect(m_model, &PreferencesViewModel::cloudCancelRequested, this,
            &QmlPreferencesWindow::cloudCancelRequested);
    connect(m_model, &PreferencesViewModel::cloudAutoSyncChanged, this,
            &QmlPreferencesWindow::cloudAutoSyncChanged);
    connect(m_model, &PreferencesViewModel::checkUpdateRequested, this,
            &QmlPreferencesWindow::checkUpdateRequested);
    connect(m_model, &PreferencesViewModel::downloadUpdateRequested, this,
            &QmlPreferencesWindow::downloadUpdateRequested);
    connect(m_model, &PreferencesViewModel::cancelUpdateDownloadRequested, this,
            &QmlPreferencesWindow::cancelUpdateDownloadRequested);
    connect(m_model, &PreferencesViewModel::installUpdateRequested, this,
            &QmlPreferencesWindow::installUpdateRequested);
    connect(m_model, &PreferencesViewModel::skipUpdateVersionRequested, this,
            &QmlPreferencesWindow::skipUpdateVersionRequested);
    connect(m_model, &PreferencesViewModel::updateAutoCheckChanged, this,
            &QmlPreferencesWindow::updateAutoCheckChanged);
    connect(m_model, &PreferencesViewModel::newNoteRequested, this,
            &QmlPreferencesWindow::newNoteRequested);
    connect(m_model, &PreferencesViewModel::showAllRequested, this,
            &QmlPreferencesWindow::showAllRequested);
    connect(m_model, &PreferencesViewModel::hideAllRequested, this,
            &QmlPreferencesWindow::hideAllRequested);
    connect(m_model, &PreferencesViewModel::libraryRequested, this,
            &QmlPreferencesWindow::libraryRequested);
    connect(m_libraryModel, &LibraryViewModel::viewRequested, this,
            &QmlPreferencesWindow::libraryViewRequested);
    connect(m_libraryModel, &LibraryViewModel::deleteRequested, this,
            &QmlPreferencesWindow::libraryDeleteRequested);
    connect(m_model, &PreferencesViewModel::recallRequested, this,
            &QmlPreferencesWindow::recallRequested);
    connect(m_model, &PreferencesViewModel::importMarkdownRequested, this,
            &QmlPreferencesWindow::importMarkdownRequested);
    connect(m_model, &PreferencesViewModel::importLibraryFolderRequested, this,
            &QmlPreferencesWindow::importLibraryFolderRequested);
    connect(m_model, &PreferencesViewModel::exportMarkdownRequested, this,
            &QmlPreferencesWindow::exportMarkdownRequested);
    connect(m_model, &PreferencesViewModel::quitRequested, this,
            &QmlPreferencesWindow::quitRequested);
    connect(m_model, &PreferencesViewModel::windowMoveRequested, this, [this] {
        if (m_view)
            m_view->startSystemMove();
    });
    connect(m_model, &PreferencesViewModel::closeRequested, this, [this] {
        hide();
    });

    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            qWarning().noquote() << "DNote QML preferences load error:" << error.toString();
    }
}

QmlPreferencesWindow::~QmlPreferencesWindow()
{
    delete m_view;
    m_view = nullptr;
    delete m_model;
    m_model = nullptr;
    delete m_libraryModel;
    m_libraryModel = nullptr;
}

void QmlPreferencesWindow::centerWindow()
{
    if (!m_view)
        return;
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        m_view->setPosition(available.center()
                            - QPoint(m_view->width() / 2, m_view->height() / 2));
    }
}

void QmlPreferencesWindow::setShortcuts(const QKeySequence &newShortcut,
                                        const QKeySequence &showAllShortcut,
                                        const QKeySequence &hideAllShortcut)
{
    if (m_model)
        m_model->setShortcuts(newShortcut, showAllShortcut, hideAllShortcut);
}

void QmlPreferencesWindow::setRecallShortcut(const QKeySequence &shortcut)
{
    if (m_model)
        m_model->setRecallShortcut(shortcut);
}

void QmlPreferencesWindow::setFeatureCenterShortcut(const QKeySequence &shortcut)
{
    if (m_model)
        m_model->setFeatureCenterShortcut(shortcut);
}

void QmlPreferencesWindow::setDataCounts(int active, int library)
{
    if (m_model)
        m_model->setDataCounts(active, library);
}

void QmlPreferencesWindow::setLibraryNotes(const QList<Note> &notes)
{
    if (m_libraryModel)
        m_libraryModel->setNotes(notes);
}

void QmlPreferencesWindow::updateLibraryNote(const Note &note)
{
    if (m_libraryModel)
        m_libraryModel->updateNote(note);
}

void QmlPreferencesWindow::showLibraryPage()
{
    if (m_model)
        m_model->showLibraryPage();
}

void QmlPreferencesWindow::setDockAtEdges(bool enabled)
{
    if (m_model)
        m_model->setDockAtEdges(enabled);
}

void QmlPreferencesWindow::setDefaultFontFamily(const QString &family)
{
    if (m_model)
        m_model->setDefaultFontFamily(family);
}

void QmlPreferencesWindow::setAiShortcuts(const QKeySequence &translateShortcut,
                                          const QKeySequence &explainShortcut)
{
    if (m_model)
        m_model->setAiShortcuts(translateShortcut, explainShortcut);
}

void QmlPreferencesWindow::setAiProviders(const QList<OpenCodeProvider> &providers,
                                          const QString &providerId,
                                          const QString &modelId,
                                          const QString &errorMessage)
{
    if (m_model)
        m_model->setAiProviders(providers, providerId, modelId, errorMessage);
}

void QmlPreferencesWindow::setAiStatusMessage(const QString &message)
{
    if (m_model)
        m_model->setAiStatusMessage(message);
}

void QmlPreferencesWindow::setMemoryEnabled(bool enabled)
{
    if (m_model)
        m_model->setMemoryEnabled(enabled);
}

void QmlPreferencesWindow::setMemoryStatus(int extractedNotes, int pendingNotes,
                                           const QString &lastError, bool organizing)
{
    if (m_model)
        m_model->setMemoryStatus(extractedNotes, pendingNotes, lastError, organizing);
}

void QmlPreferencesWindow::setCloudSessionState(const QString &serverUrl,
                                                const QString &username,
                                                bool loggedIn,
                                                const QString &statusMessage)
{
    if (m_model)
        m_model->setCloudSessionState(serverUrl, username, loggedIn, statusMessage);
}

void QmlPreferencesWindow::setCloudStatusMessage(const QString &message)
{
    if (m_model)
        m_model->setCloudStatusMessage(message);
}

void QmlPreferencesWindow::setCloudBusy(bool busy)
{
    if (m_model)
        m_model->setCloudBusy(busy);
}

void QmlPreferencesWindow::setCloudCancelEnabled(bool enabled)
{
    if (m_model)
        m_model->setCloudCancelEnabled(enabled);
}

void QmlPreferencesWindow::setCloudAutoSync(bool enabled)
{
    if (m_model)
        m_model->setCloudAutoSync(enabled);
}

void QmlPreferencesWindow::clearCloudPassword()
{
    if (m_model)
        m_model->clearCloudPassword();
}

void QmlPreferencesWindow::setUpdateAutoCheck(bool enabled)
{
    if (m_model)
        m_model->setUpdateAutoCheck(enabled);
}

void QmlPreferencesWindow::setUpdateCurrentVersion(const QString &version)
{
    if (m_model)
        m_model->setUpdateCurrentVersion(version);
}

void QmlPreferencesWindow::setUpdateStatusMessage(const QString &message)
{
    if (m_model)
        m_model->setUpdateStatusMessage(message);
}

void QmlPreferencesWindow::setUpdateReleaseNotes(const QString &notes)
{
    if (m_model)
        m_model->setUpdateReleaseNotes(notes);
}

void QmlPreferencesWindow::setUpdateAvailable(bool available, bool canInstall,
                                             const QString &installBlockReason)
{
    if (m_model)
        m_model->setUpdateAvailable(available, canInstall, installBlockReason);
}

void QmlPreferencesWindow::setUpdateInstallReady(bool ready)
{
    if (m_model)
        m_model->setUpdateInstallReady(ready);
}

void QmlPreferencesWindow::setUpdateBusy(bool checking, bool downloading, bool installing)
{
    if (m_model)
        m_model->setUpdateBusy(checking, downloading, installing);
}

void QmlPreferencesWindow::setUpdateDownloadProgress(qint64 received, qint64 total)
{
    if (m_model)
        m_model->setUpdateDownloadProgress(received, total);
}

bool QmlPreferencesWindow::isVisible() const
{
    return m_view && m_view->isVisible();
}

void QmlPreferencesWindow::show()
{
    if (!m_view)
        return;
    m_view->show();
    setNotifiedVisible(m_view->isVisible());
}

void QmlPreferencesWindow::raise()
{
    if (m_view)
        m_view->raise();
}

void QmlPreferencesWindow::activateWindow()
{
    if (m_view)
        m_view->requestActivate();
}

void QmlPreferencesWindow::hide()
{
    if (m_view)
        m_view->hide();
    setNotifiedVisible(false);
}

void QmlPreferencesWindow::setNotifiedVisible(bool visible)
{
    if (m_notifiedVisible == visible)
        return;
    m_notifiedVisible = visible;
    emit visibilityChanged(visible);
}

QString QmlPreferencesWindow::windowTitle() const
{
    return kWindowTitle;
}

QStringList QmlPreferencesWindow::loadErrors() const
{
    QStringList messages;
    if (!m_view)
        return messages;
    for (const QQmlError &error : m_view->errors())
        messages.append(error.toString());
    return messages;
}

bool QmlPreferencesWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view) {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                if (m_model && !m_model->openComboId().isEmpty()) {
                    m_model->closeComboPopup();
                } else if (m_model && m_model->fontPickerVisible()) {
                    m_model->closeFontPicker();
                } else {
                    hide();
                }
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            if (QQuickItem *focusItem = m_view->activeFocusItem()) {
                if (focusItem->objectName().endsWith(QStringLiteral("ShortcutEdit"))) {
                    const auto *mouseEvent = static_cast<QMouseEvent *>(event);
                    const QRectF bounds = focusItem->mapRectToScene(
                        QRectF(0, 0, focusItem->width(), focusItem->height()));
                    if (!bounds.contains(mouseEvent->position()))
                        focusItem->setFocus(false);
                }
            }
        } else if (event->type() == QEvent::Show) {
            setNotifiedVisible(true);
        } else if (event->type() == QEvent::Hide) {
            setNotifiedVisible(false);
        } else if (event->type() == QEvent::Close) {
            QTimer::singleShot(0, this, [this] {
                if (m_view)
                    setNotifiedVisible(m_view->isVisible());
            });
        }
    }
    return QObject::eventFilter(watched, event);
}
