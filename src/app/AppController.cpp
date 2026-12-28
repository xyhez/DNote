#include "AppController.h"

#include "NoteManager.h"
#include "NoteStore.h"
#include "QmlAppRuntime.h"
#include "QmlDialogService.h"
#include "Settings.h"
#include "TrayController.h"
#include "platform/GlobalHotkey.h"

#include <QApplication>
#include <QDebug>
#include <QFileDialog>
#include <QTimer>

AppController::AppController(QObject *parent)
    : QObject(parent)
{
    m_qmlRuntime = new QmlAppRuntime(this);
}

AppController::~AppController()
{
    delete m_manager;
    m_manager = nullptr;
    delete m_qmlRuntime;
    m_qmlRuntime = nullptr;
    if (m_hotkey) {
        m_hotkey->stop();
        delete m_hotkey;
        m_hotkey = nullptr;
    }
}

void AppController::start()
{
    QApplication::setQuitOnLastWindowClosed(false);
    if (m_qmlRuntime && m_qmlRuntime->dialogService()) {
        // Native file pickers belong to the Widgets-linked app layer; the
        // controller receives them through the injected dialog host only.
        QmlDialogService *service = m_qmlRuntime->dialogService();
        if (!service->hasOpenFileProvider()) {
            service->setOpenFileProvider(
                [](const QString &title, const QString &directory, const QString &filter) {
                    return QFileDialog::getOpenFileName(nullptr, title, directory, filter);
                });
        }
        if (!service->hasOpenFilesProvider()) {
            service->setOpenFilesProvider(
                [](const QString &title, const QString &directory, const QString &filter) {
                    return QFileDialog::getOpenFileNames(nullptr, title, directory, filter);
                });
        }
        if (!service->hasDirectoryProvider()) {
            service->setDirectoryProvider(
                [](const QString &title, const QString &directory) {
                    return QFileDialog::getExistingDirectory(nullptr, title, directory);
                });
        }
    }
    m_store = new NoteStore;
    m_settings = new Settings;
    m_manager = new NoteManager(m_store, m_settings, this, QString(), m_qmlRuntime);
    connect(m_manager, &NoteManager::shortcutsChanged, this,
            [this](const QKeySequence &, const QKeySequence &, const QKeySequence &) {
                if (!m_preferencesVisible)
                    restartHotkeys();
            });
    connect(m_manager, &NoteManager::recallShortcutChanged, this,
            [this](const QKeySequence &) {
                if (!m_preferencesVisible)
                    restartHotkeys();
            });
    connect(m_manager, &NoteManager::featureCenterShortcutChanged, this,
            [this](const QKeySequence &) {
                if (!m_preferencesVisible)
                    restartHotkeys();
            });
    connect(m_manager, &NoteManager::preferencesVisibilityChanged, this, [this](bool visible) {
        m_preferencesVisible = visible;
        if (!m_hotkey)
            return;
        if (visible) {
            m_hotkey->stop();
        } else {
            restartHotkeys();
        }
    });
    m_manager->load();

    m_tray = new TrayController(this);
    connect(m_tray, &TrayController::featureCenterRequested, m_manager,
            &NoteManager::showPreferences);
    connect(m_tray, &TrayController::newNoteRequested, m_manager,
            [this] { m_manager->showNewNoteDialog(); });
    connect(m_tray, &TrayController::aboutRequested, this, &AppController::showAbout);
    connect(m_tray, &TrayController::quitRequested, m_manager, &NoteManager::quit);
    if (!m_tray->start())
        qWarning() << "DNote: tray unavailable; app still running";

    m_hotkey = createGlobalHotkey(this);
    connect(m_hotkey, &GlobalHotkey::triggered, this, &AppController::handleCommand);
    restartHotkeys();
    m_manager->startMemoryExtractionOnStartup();
    QTimer::singleShot(5000, m_manager,
                       [this] { m_manager->checkForUpdatesOnStartup(); });
}

void AppController::restartHotkeys()
{
    if (!m_hotkey || !m_settings)
        return;
    m_hotkey->stop();
    QMap<QString, QKeySequence> bindings;
    bindings.insert(QStringLiteral("new"), m_settings->newShortcut());
    bindings.insert(QStringLiteral("show-all"), m_settings->showAllShortcut());
    bindings.insert(QStringLiteral("hide-all"), m_settings->hideAllShortcut());
    bindings.insert(QStringLiteral("recall"), m_settings->recallShortcut());
    bindings.insert(QStringLiteral("preferences"), m_settings->featureCenterShortcut());
    if (!m_hotkey->start(bindings))
        qWarning() << "DNote: global shortcuts unavailable" << m_hotkey->lastError();
}

void AppController::handleCommand(const QString &command)
{
    if (!m_manager)
        return;
    if (command == QLatin1String("about"))
        showAbout();
    else
        m_manager->handleCommand(command);
}

void AppController::showAbout()
{
    if (m_qmlRuntime) {
        m_qmlRuntime->showAbout();
        return;
    }
}
