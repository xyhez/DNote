#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDebug>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QSet>
#include <QTimer>

#include <functional>

#include "platform/WindowIntegration.h"

#if defined(Q_OS_LINUX)
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#endif

namespace {

const QUrl kProbeWindowUrl(QStringLiteral("qrc:/qt/qml/DNote/Probe/ProbeWindow.qml"));

void waitMs(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

bool waitUntil(const std::function<bool()> &predicate, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (predicate())
            return true;
        waitMs(20);
    }
    return predicate();
}

bool loadProbeWindow(QQmlApplicationEngine &engine, QQuickWindow *&window,
                     QStringList &warnings)
{
    QObject::connect(&engine, &QQmlEngine::warnings, &engine,
                     [&warnings](const QList<QQmlError> &items) {
                         for (const QQmlError &error : items)
                             warnings.append(error.toString());
                     });
    engine.load(kProbeWindowUrl);
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "failed to load QML probe:" << kProbeWindowUrl.toString();
        for (const QString &warning : warnings)
            qCritical().noquote() << "QML warning:" << warning;
        return false;
    }
    window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) {
        qCritical() << "QML probe root object is not a Window";
        return false;
    }
    return true;
}

int runSmoke()
{
    QQmlApplicationEngine engine;
    QStringList warnings;
    QQuickWindow *window = nullptr;
    if (!loadProbeWindow(engine, window, warnings))
        return 1;

    window->show();
    waitMs(400);
    QImage frame = window->grabWindow();
    waitMs(80);

    int visiblePixels = 0;
    QSet<QRgb> sampledColors;
    for (int y = 0; y < frame.height(); y += 4) {
        for (int x = 0; x < frame.width(); x += 4) {
            const QRgb pixel = frame.pixel(x, y);
            if (qAlpha(pixel) > 0) {
                ++visiblePixels;
                sampledColors.insert(pixel);
            }
        }
    }

    if (frame.isNull() || frame.width() <= 0 || frame.height() <= 0) {
        qCritical() << "QML probe did not render a frame";
        return 1;
    }
    if (visiblePixels < 500 || sampledColors.size() < 4) {
        qCritical().nospace() << "QML probe frame looks empty: visible=" << visiblePixels
                              << " colors=" << sampledColors.size() << " size="
                              << frame.width() << "x" << frame.height();
        return 1;
    }
    if (!warnings.isEmpty()) {
        for (const QString &warning : warnings)
            qCritical().noquote() << "QML warning:" << warning;
        return 1;
    }

    qInfo().nospace() << "QML PROBE OK " << frame.width() << "x" << frame.height()
                      << " visiblePixels=" << visiblePixels
                      << " colors=" << sampledColors.size();
    return 0;
}

#if defined(Q_OS_LINUX)

Display *x11Display()
{
    auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 ? x11->display() : nullptr;
}

bool atomListContains(Display *display, ::Window window, const char *propertyName,
                      const char *atomName)
{
    const Atom property = XInternAtom(display, propertyName, False);
    const Atom wanted = XInternAtom(display, atomName, False);
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long itemCount = 0;
    unsigned long bytesAfter = 0;
    unsigned char *data = nullptr;
    const int status = XGetWindowProperty(display, window, property, 0, 1024, False,
                                          AnyPropertyType, &actualType, &actualFormat,
                                          &itemCount, &bytesAfter, &data);
    bool found = false;
    if (status == Success && data && actualFormat == 32) {
        const auto *atoms = reinterpret_cast<unsigned long *>(data);
        for (unsigned long i = 0; i < itemCount; ++i) {
            if (atoms[i] == wanted) {
                found = true;
                break;
            }
        }
    }
    if (data)
        XFree(data);
    return found;
}

bool readCardinal(Display *display, ::Window window, const char *propertyName,
                  unsigned long &value)
{
    const Atom property = XInternAtom(display, propertyName, False);
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long itemCount = 0;
    unsigned long bytesAfter = 0;
    unsigned char *data = nullptr;
    const int status = XGetWindowProperty(display, window, property, 0, 1, False,
                                          XA_CARDINAL, &actualType, &actualFormat,
                                          &itemCount, &bytesAfter, &data);
    const bool ok = status == Success && data && actualFormat == 32 && itemCount >= 1;
    if (ok)
        value = *reinterpret_cast<unsigned long *>(data) & 0xFFFFFFFFUL;
    if (data)
        XFree(data);
    return ok;
}

int runWindowCheck(bool overlay, bool pinned)
{
    if (QGuiApplication::platformName() != QLatin1String("xcb") || !x11Display()) {
        qCritical() << "window-check requires an X11 xcb session";
        return 2;
    }

    QQmlApplicationEngine engine;
    QStringList warnings;
    QQuickWindow *window = nullptr;
    if (!loadProbeWindow(engine, window, warnings))
        return 1;

    const Platform::Window::Role role =
        overlay ? Platform::Window::Role::Overlay : Platform::Window::Role::Note;
    Platform::Window::prepare(window, role);
    window->show();
    Platform::Window::scheduleRefresh(window, role, pinned);
    waitMs(500);

    if (!warnings.isEmpty()) {
        for (const QString &warning : warnings)
            qCritical().noquote() << "QML warning:" << warning;
        return 1;
    }

    Display *display = x11Display();
    const ::Window xid = static_cast<::Window>(window->winId());
    const auto stateHas = [display, xid](const char *atomName) {
        return atomListContains(display, xid, "_NET_WM_STATE", atomName);
    };
    const auto typeNormal = [display, xid] {
        return atomListContains(display, xid, "_NET_WM_WINDOW_TYPE",
                                "_NET_WM_WINDOW_TYPE_NORMAL");
    };
    const auto allDesktops = [display, xid] {
        unsigned long desktop = 0;
        return readCardinal(display, xid, "_NET_WM_DESKTOP", desktop)
               && desktop == 0xFFFFFFFFUL;
    };
    const auto skipTaskbar = [&stateHas] {
        return stateHas("_NET_WM_STATE_SKIP_TASKBAR")
               && stateHas("_NET_WM_STATE_SKIP_PAGER");
    };

    const bool expectedAbove = overlay ? true : pinned;
    const bool initialState = waitUntil(
        [&] {
            return typeNormal() && allDesktops() && skipTaskbar()
                   && stateHas("_NET_WM_STATE_ABOVE") == expectedAbove;
        },
        2000);

    qInfo().noquote() << QStringLiteral("window role=%1 pinned=%2 wid=%3")
                             .arg(overlay ? QStringLiteral("overlay") : QStringLiteral("note"))
                             .arg(pinned)
                             .arg(xid);
    qInfo().noquote() << "  normal=" << typeNormal() << " allDesktops=" << allDesktops()
                      << " skipTaskbar=" << skipTaskbar()
                      << " above=" << stateHas("_NET_WM_STATE_ABOVE");

    bool ok = initialState;
    if (!overlay) {
        const WId beforeId = window->winId();
        Platform::Window::setPinned(window, !pinned);
        const bool flipped = waitUntil(
            [&] {
                return typeNormal() && allDesktops() && skipTaskbar()
                       && stateHas("_NET_WM_STATE_ABOVE") == !pinned;
            },
            1000);
        waitMs(100);
        const bool stable = typeNormal() && allDesktops() && skipTaskbar()
                            && stateHas("_NET_WM_STATE_ABOVE") == !pinned;
        const bool sameWindow = window->winId() == beforeId;
        qInfo().noquote() << "  setPinned(" << !pinned << "): flipped=" << flipped
                          << " stable=" << stable << " sameWid=" << sameWindow;
        ok = ok && flipped && stable && sameWindow;
    }

    if (ok)
        qInfo() << "WINDOW CHECK OK";
    else
        qCritical() << "WINDOW CHECK FAILED";
    return ok ? 0 : 1;
}

#else

int runWindowCheck(bool, bool)
{
    qInfo() << "WINDOW CHECK SKIPPED (not an X11 build)";
    return 77;
}

#endif

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("DNote-QML-Probe"));
    QGuiApplication::setApplicationVersion(QStringLiteral("0.1"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("DNote QML Phase 0 probe"));
    parser.addHelpOption();
    QCommandLineOption smokeOption(QStringLiteral("smoke"),
                                   QStringLiteral("Load the QML probe offscreen and grab a frame"));
    QCommandLineOption windowCheckOption(
        QStringLiteral("window-check"),
        QStringLiteral("Verify QQuickWindow platform window state on X11"));
    QCommandLineOption overlayOption(QStringLiteral("overlay"),
                                     QStringLiteral("Use the overlay window role for --window-check"));
    QCommandLineOption pinnedOption(QStringLiteral("pinned"),
                                    QStringLiteral("Start pinned for --window-check"));
    QCommandLineOption stayOption(QStringLiteral("stay-ms"),
                                  QStringLiteral("Stay visible for the given milliseconds (perf sampling)"),
                                  QStringLiteral("milliseconds"));
    QCommandLineOption noAnimOption(QStringLiteral("no-anim"),
                                    QStringLiteral("Disable probe animations (idle perf sampling)"));
    parser.addOptions({smokeOption, windowCheckOption, overlayOption, pinnedOption, stayOption,
                       noAnimOption});
    parser.process(app);

    if (parser.isSet(smokeOption))
        return runSmoke();
    if (parser.isSet(windowCheckOption))
        return runWindowCheck(parser.isSet(overlayOption), parser.isSet(pinnedOption));

    QQmlApplicationEngine engine;
    QStringList warnings;
    QQuickWindow *window = nullptr;
    if (!loadProbeWindow(engine, window, warnings))
        return 1;

    if (parser.isSet(noAnimOption))
        window->setProperty("animationsEnabled", false);

    Platform::Window::prepare(window, Platform::Window::Role::Note);
    window->show();
    Platform::Window::scheduleRefresh(window, Platform::Window::Role::Note, true);

    if (parser.isSet(stayOption)) {
        bool ok = false;
        const int ms = parser.value(stayOption).toInt(&ok);
        if (!ok || ms <= 0) {
            qCritical() << "invalid --stay-ms value";
            return 1;
        }
        qInfo().noquote() << "QML PROBE READY wid=" << window->winId();
        waitMs(ms);
        return 0;
    }

    return app.exec();
}
