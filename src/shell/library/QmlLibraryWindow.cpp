#include "QmlLibraryWindow.h"

#include "LibraryViewModel.h"

#include <QCursor>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickView>
#include <QScreen>

namespace {

const QUrl kLibraryWindowUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Library/LibraryWindow.qml"));
const QUrl kLibraryPanelUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Library/LibraryPanel.qml"));

} // namespace

QmlLibraryWindow::QmlLibraryWindow(QObject *parent, bool embedded)
    : QObject(parent)
    , m_embedded(embedded)
{
    m_model = new LibraryViewModel;
    m_view = new QQuickView;
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->installEventFilter(this);

    if (m_embedded) {
        m_view->setFlags(Qt::Window | Qt::FramelessWindowHint);
        m_view->resize(720, 520);
    } else {
        m_view->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        m_view->setTitle(QStringLiteral("便签库"));
        m_view->resize(880, 620);
        centerOnScreen();
    }
    m_view->setColor(Qt::transparent);

    connect(m_view->engine(), &QQmlEngine::warnings, this,
            [this](const QList<QQmlError> &items) {
                for (const QQmlError &error : items)
                    m_warnings.append(error.toString());
            });

    m_view->rootContext()->setContextProperty(QStringLiteral("libraryModel"), m_model);
    m_view->setSource(m_embedded ? kLibraryPanelUrl : kLibraryWindowUrl);

    connect(m_model, &LibraryViewModel::viewRequested, this,
            &QmlLibraryWindow::viewRequested);
    connect(m_model, &LibraryViewModel::deleteRequested, this,
            &QmlLibraryWindow::deleteRequested);
    connect(m_model, &LibraryViewModel::windowMoveRequested, this, [this] {
        if (!m_view)
            return;
        if (m_view->startSystemMove())
            return;
        // Some platforms reject system moves (or run without a WM); fall back
        // to moving the view from the recorded press global position.
        if (!m_pressTracked) {
            m_pressGlobal = QCursor::pos();
            m_moveStartGeometry = m_view->geometry();
        }
        m_manualMoving = true;
    });
    connect(m_model, &LibraryViewModel::closeRequested, this, &QmlLibraryWindow::hide);

    if (m_view->status() == QQuickView::Error) {
        for (const QQmlError &error : m_view->errors())
            qWarning().noquote() << "DNote QML library load error:" << error.toString();
    }
}

QmlLibraryWindow::~QmlLibraryWindow()
{
    delete m_view;
    m_view = nullptr;
    delete m_model;
    m_model = nullptr;
}

void QmlLibraryWindow::setNotes(const QList<Note> &notes)
{
    if (m_model)
        m_model->setNotes(notes);
}

void QmlLibraryWindow::updateNote(const Note &note)
{
    if (m_model)
        m_model->updateNote(note);
}

void QmlLibraryWindow::show()
{
    if (!m_view)
        return;
    m_view->show();
    if (!m_embedded)
        m_view->requestActivate();
}

void QmlLibraryWindow::hide()
{
    resetManualMove();
    if (m_view)
        m_view->hide();
}

void QmlLibraryWindow::close()
{
    resetManualMove();
    if (m_view)
        m_view->close();
}

void QmlLibraryWindow::setGeometry(const QRect &geometry)
{
    if (m_view)
        m_view->setGeometry(geometry);
}

QRect QmlLibraryWindow::geometry() const
{
    return m_view ? m_view->geometry() : QRect();
}

void QmlLibraryWindow::move(const QPoint &position)
{
    if (m_view)
        m_view->setPosition(position);
}

void QmlLibraryWindow::resize(int width, int height)
{
    if (m_view)
        m_view->resize(width, height);
}

void QmlLibraryWindow::centerOnScreen()
{
    if (!m_view)
        return;
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        const QRect local(QPoint(0, 0), m_view->size());
        m_view->setPosition(available.center() - local.center());
    }
}

bool QmlLibraryWindow::isVisible() const
{
    return m_view && m_view->isVisible();
}

QStringList QmlLibraryWindow::loadErrors() const
{
    QStringList messages;
    if (!m_view)
        return messages;
    for (const QQmlError &error : m_view->errors())
        messages.append(error.toString());
    return messages;
}

void QmlLibraryWindow::resetManualMove()
{
    m_manualMoving = false;
    m_pressTracked = false;
    m_pressGlobal = QPoint();
    m_moveStartGeometry = QRect();
}

bool QmlLibraryWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                m_pressGlobal = mouse->globalPosition().toPoint();
                m_moveStartGeometry = m_view->geometry();
                m_pressTracked = true;
            }
        } else if (event->type() == QEvent::MouseMove && m_manualMoving) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (!(mouse->buttons() & Qt::LeftButton)) {
                resetManualMove();
            } else {
                const QPoint delta = mouse->globalPosition().toPoint() - m_pressGlobal;
                const QPoint target = m_moveStartGeometry.topLeft() + delta;
                if (m_view->position() != target)
                    m_view->setPosition(target);
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton)
                resetManualMove();
        } else if (event->type() == QEvent::Hide || event->type() == QEvent::Close) {
            resetManualMove();
        }
    }
    return QObject::eventFilter(watched, event);
}
