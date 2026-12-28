#include "LibraryViewModel.h"
#include "QmlLibraryWindow.h"
#include "model/Note.h"

#include <QAbstractListModel>
#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QSignalSpy>
#include <QTest>
#include <QVariantList>
#include <QVariantMap>

namespace {

void collectVisualItems(QQuickItem *item, const QString &name, QList<QObject *> &out)
{
    if (!item)
        return;
    if (item->objectName() == name)
        out.append(item);
    for (QQuickItem *child : item->childItems())
        collectVisualItems(child, name, out);
}

QObject *findByObjectName(QObject *rootObject, const QString &name)
{
    QList<QObject *> found;
    collectVisualItems(qobject_cast<QQuickItem *>(rootObject), name, found);
    return found.isEmpty() ? nullptr : found.first();
}

QList<QObject *> findAllByObjectName(QObject *rootObject, const QString &name)
{
    QList<QObject *> found;
    collectVisualItems(qobject_cast<QQuickItem *>(rootObject), name, found);
    return found;
}

QObject *findByObjectName(QmlLibraryWindow &window, const QString &name)
{
    if (!window.view() || !window.view()->rootObject())
        return nullptr;
    return findByObjectName(window.view()->rootObject(), name);
}

QList<QObject *> findAllByObjectName(QmlLibraryWindow &window, const QString &name)
{
    if (!window.view() || !window.view()->rootObject())
        return {};
    return findAllByObjectName(window.view()->rootObject(), name);
}

Note makeNote(const QString &id, const QString &title, NoteColor color,
              const QString &location)
{
    Note note;
    note.id = id;
    note.color = color;
    note.location = location;
    note.inLibrary = true;
    note.plainText = title;
    note.contentHtml = QStringLiteral("<p>%1</p>").arg(title);
    return note;
}

QList<Note> sampleNotes()
{
    QList<Note> notes;
    Note alpha = makeNote(QStringLiteral("1"), QStringLiteral("Alpha"),
                          NoteColor::Yellow, QStringLiteral("英语/语法"));
    alpha.createdAt = QDateTime(QDate(2026, 12, 28), QTime(10, 0));
    alpha.updatedAt = QDateTime(QDate(2026, 12, 28), QTime(10, 30));
    notes.append(alpha);

    Note beta = makeNote(QStringLiteral("2"), QStringLiteral("Beta"),
                         NoteColor::Mint, QStringLiteral("英语/语法/时态"));
    beta.createdAt = QDateTime(QDate(2026, 12, 27), QTime(9, 5));
    notes.append(beta);

    Note gamma = makeNote(QStringLiteral("3"), QStringLiteral("Gamma"),
                          NoteColor::Blue, QStringLiteral("英语/听力"));
    gamma.customColor = QStringLiteral("#123456");
    gamma.updatedAt = QDateTime(QDate(2026, 12, 26), QTime(8, 0));
    notes.append(gamma);

    Note delta = makeNote(QStringLiteral("4"), QStringLiteral("Delta"),
                          NoteColor::Pink, QStringLiteral("工作"));
    delta.updatedAt = QDateTime(QDate(2026, 12, 25), QTime(7, 45));
    notes.append(delta);

    Note epsilon = makeNote(QStringLiteral("5"),
                           QStringLiteral("\n  Epsilon  \nsecond line"),
                           NoteColor::Yellow, QString());
    epsilon.plainText = QStringLiteral("\n  Epsilon  \nsecond line");
    notes.append(epsilon);
    return notes;
}

LibraryViewModel *viewModel(QmlLibraryWindow &window)
{
    if (!window.view())
        return nullptr;
    QObject *object = window.view()->rootContext()
                          ->contextProperty(QStringLiteral("libraryModel"))
                          .value<QObject *>();
    return qobject_cast<LibraryViewModel *>(object);
}

QVariantMap findFolderNode(const QVariantList &nodes, const QString &path)
{
    for (const QVariant &entry : nodes) {
        const QVariantMap node = entry.toMap();
        if (node.value(QStringLiteral("path")).toString() == path
            && node.value(QStringLiteral("kind")).toInt() == 1) {
            return node;
        }
    }
    return {};
}

QVariantMap findTopLevelNode(const QVariantList &nodes, int kind)
{
    for (const QVariant &entry : nodes) {
        const QVariantMap node = entry.toMap();
        if (node.value(QStringLiteral("kind")).toInt() == kind
            && node.value(QStringLiteral("depth")).toInt() == 0) {
            return node;
        }
    }
    return {};
}

QList<QString> rowIds(const LibraryViewModel *model)
{
    QList<QString> ids;
    for (const QVariant &entry : model->notes()) {
        ids.append(entry.toMap().value(QStringLiteral("id")).toString());
    }
    return ids;
}

QList<QString> rowTitles(const LibraryViewModel *model)
{
    QList<QString> titles;
    for (const QVariant &entry : model->notes()) {
        titles.append(entry.toMap().value(QStringLiteral("title")).toString());
    }
    return titles;
}

void settle()
{
    QCoreApplication::sendPostedEvents();
    QCoreApplication::processEvents();
    QTest::qWait(10);
    QCoreApplication::processEvents();
}

void sendMouse(QQuickView *view, QEvent::Type type, const QPoint &local,
               const QPoint &global, Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, QPointF(local), QPointF(global), button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(view, &event);
    QCoreApplication::processEvents();
}

} // namespace

class TestQmlLibrary : public QObject
{
    Q_OBJECT

private slots:
    void loadsCleanlyAndHostGeometry();
    void setNotesBuildsTreeRowsAndStats();
    void folderFilteringExpansionAndSelection();
    void updateNoteInPlaceAndLocationChange();
    void viewDeleteSignalsAndButtonClicks();
    void headerDragFallbackMovesWindow();
    void embeddedModeAndReusablePanel();
    void emptyStates();
};

void TestQmlLibrary::loadsCleanlyAndHostGeometry()
{
    QmlLibraryWindow window;
    QVERIFY2(window.loadErrors().isEmpty(),
             qPrintable(window.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
    QVERIFY(window.view());
    QVERIFY(window.view()->rootObject());
    QVERIFY(!window.isEmbedded());

    QCOMPARE(window.view()->rootObject()->objectName(),
             QStringLiteral("libraryWindowRoot"));
    QCOMPARE(window.view()->width(), 880);
    QCOMPARE(window.view()->height(), 620);
    QCOMPARE(window.view()->title(), QStringLiteral("便签库"));
    QCOMPARE(window.view()->color(), QColor(Qt::transparent));
    QVERIFY(window.view()->flags().testFlag(Qt::FramelessWindowHint));
    QVERIFY(window.view()->flags().testFlag(Qt::WindowStaysOnTopHint));

    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen);
    const QPoint expectedCenter =
        screen->availableGeometry().center() - QRect(QPoint(0, 0), QSize(880, 620)).center();
    QCOMPARE(window.view()->position(), expectedCenter);
    QCOMPARE(window.geometry().size(), QSize(880, 620));

    LibraryViewModel *model = viewModel(window);
    QVERIFY(model);
    QVERIFY(model->allEmpty());
    QCOMPARE(model->totalCount(), 0);
    QCOMPARE(model->visibleCount(), 0);
    QCOMPARE(model->countLabel(), QStringLiteral("0 张"));

    QObject *folderTree = findByObjectName(window, QStringLiteral("libraryFolderTree"));
    QObject *noteScroll = findByObjectName(window, QStringLiteral("libraryNoteScroll"));
    QObject *rowsContainer = findByObjectName(window, QStringLiteral("libraryRowsContainer"));
    QObject *countLabel = findByObjectName(window, QStringLiteral("libraryCountLabel"));
    QObject *emptyLabel = findByObjectName(window, QStringLiteral("libraryEmptyLabel"));
    QObject *title = findByObjectName(window, QStringLiteral("libraryTitle"));
    QObject *subtitle = findByObjectName(window, QStringLiteral("librarySubtitle"));
    QObject *header = findByObjectName(window, QStringLiteral("libraryHeader"));
    QObject *closeButton = findByObjectName(window, QStringLiteral("libraryCloseButton"));
    QVERIFY(folderTree && noteScroll && rowsContainer);
    QVERIFY(countLabel && emptyLabel && title && subtitle && header && closeButton);

    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("0 张"));
    QCOMPARE(title->property("text").toString(), QStringLiteral("便签库"));
    QCOMPARE(subtitle->property("text").toString(),
             QStringLiteral("所有便签按文件夹整理，收起仅临时挂入胶囊方便取用。"));
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("暂无便签"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QVERIFY(findAllByObjectName(window, QStringLiteral("libraryNoteRow")).isEmpty());

    window.show();
    QTest::qWait(30);
    QVERIFY(window.isVisible());
    window.hide();
    QVERIFY(!window.isVisible());

    window.setGeometry(QRect(20, 30, 640, 480));
    QCOMPARE(window.geometry(), QRect(20, 30, 640, 480));
    window.resize(880, 620);
    window.centerOnScreen();
    QCOMPARE(window.geometry().size(), QSize(880, 620));
    QCOMPARE(window.view()->position(), expectedCenter);

    QObject *vmObject = model;
    QMetaObject::invokeMethod(vmObject, "requestClose");
    window.show();
    QVERIFY(window.isVisible());
    QMetaObject::invokeMethod(vmObject, "requestClose");
    QVERIFY(!window.isVisible());
    window.close();

    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
}

void TestQmlLibrary::setNotesBuildsTreeRowsAndStats()
{
    QmlLibraryWindow window;
    window.setNotes(sampleNotes());
    settle();
    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
    QVERIFY(window.view()->rootObject()->property("model").value<QObject *>() != nullptr);
    QObject *panelObject = window.view()->rootObject()->findChild<QObject *>(
        QStringLiteral("libraryPanel"));
    QVERIFY(panelObject);
    QVERIFY(panelObject->property("model").value<QObject *>() != nullptr);

    LibraryViewModel *model = viewModel(window);
    QVERIFY(model);
    QCOMPARE(model->totalCount(), 5);
    QCOMPARE(model->visibleCount(), 5);
    QCOMPARE(model->unclassifiedCount(), 1);
    QCOMPARE(model->countLabel(), QStringLiteral("5 张"));
    QVERIFY(!model->allEmpty());
    QVERIFY(!model->emptyVisible());
    QCOMPARE(model->emptyText(), QStringLiteral("该文件夹暂无便签"));
    QCOMPARE(model->selectedKind(), int(LibraryViewModel::FilterAll));
    QCOMPARE(model->selectedPath(), QString());

    const QVariantList folderNodes = model->folderNodes();
    QCOMPARE(folderNodes.size(), 6);

    const QVariantMap allNode = folderNodes.at(0).toMap();
    QCOMPARE(allNode.value(QStringLiteral("kind")).toInt(), int(LibraryViewModel::FilterAll));
    QCOMPARE(allNode.value(QStringLiteral("label")).toString(), QStringLiteral("全部便签 (5)"));
    QCOMPARE(allNode.value(QStringLiteral("count")).toInt(), 5);
    QCOMPARE(allNode.value(QStringLiteral("depth")).toInt(), 0);
    QVERIFY(allNode.value(QStringLiteral("selected")).toBool());

    const QVariantMap english = findFolderNode(folderNodes, QStringLiteral("英语"));
    QVERIFY(!english.isEmpty());
    QCOMPARE(english.value(QStringLiteral("label")).toString(), QStringLiteral("英语 (3)"));
    QCOMPARE(english.value(QStringLiteral("count")).toInt(), 3);
    QCOMPARE(english.value(QStringLiteral("depth")).toInt(), 0);
    QVERIFY(english.value(QStringLiteral("hasChildren")).toBool());
    QVERIFY(english.value(QStringLiteral("expanded")).toBool());
    QVERIFY(!english.value(QStringLiteral("selected")).toBool());

    const QVariantMap grammar = findFolderNode(folderNodes, QStringLiteral("英语/语法"));
    QVERIFY(!grammar.isEmpty());
    QCOMPARE(grammar.value(QStringLiteral("label")).toString(), QStringLiteral("语法 (2)"));
    QCOMPARE(grammar.value(QStringLiteral("count")).toInt(), 2);
    QCOMPARE(grammar.value(QStringLiteral("depth")).toInt(), 1);
    QVERIFY(grammar.value(QStringLiteral("hasChildren")).toBool());
    QVERIFY(!grammar.value(QStringLiteral("expanded")).toBool());

    const QVariantMap listening = findFolderNode(folderNodes, QStringLiteral("英语/听力"));
    QVERIFY(!listening.isEmpty());
    QCOMPARE(listening.value(QStringLiteral("label")).toString(), QStringLiteral("听力 (1)"));
    QCOMPARE(listening.value(QStringLiteral("depth")).toInt(), 1);
    QVERIFY(!listening.value(QStringLiteral("hasChildren")).toBool());

    const QVariantMap work = findFolderNode(folderNodes, QStringLiteral("工作"));
    QVERIFY(!work.isEmpty());
    QCOMPARE(work.value(QStringLiteral("label")).toString(), QStringLiteral("工作 (1)"));
    QCOMPARE(work.value(QStringLiteral("depth")).toInt(), 0);

    const QVariantMap unclassified =
        findTopLevelNode(folderNodes, int(LibraryViewModel::FilterUnclassified));
    QVERIFY(!unclassified.isEmpty());
    QCOMPARE(unclassified.value(QStringLiteral("label")).toString(),
             QStringLiteral("未分类 (1)"));
    QCOMPARE(unclassified.value(QStringLiteral("count")).toInt(), 1);
    QVERIFY(!unclassified.value(QStringLiteral("selected")).toBool());

    // A nested branch starts collapsed on the first rebuild.
    QVERIFY(findFolderNode(folderNodes, QStringLiteral("英语/语法/时态")).isEmpty());

    const QVariantList rows = model->notes();
    QCOMPARE(rows.size(), 5);
    QCOMPARE(rowIds(model),
             (QList<QString>{QStringLiteral("1"), QStringLiteral("2"),
                             QStringLiteral("4"), QStringLiteral("5"), QStringLiteral("3")}));
    QCOMPARE(rowTitles(model),
             (QList<QString>{QStringLiteral("Alpha"), QStringLiteral("Beta"),
                             QStringLiteral("Delta"), QStringLiteral("Epsilon"),
                             QStringLiteral("Gamma")}));

    const QVariantMap alphaRow = rows.at(0).toMap();
    QCOMPARE(alphaRow.value(QStringLiteral("title")).toString(), QStringLiteral("Alpha"));
    QCOMPARE(QColor(alphaRow.value(QStringLiteral("color")).toString()),
             QColor(QStringLiteral("#FFF3C4")));
    QCOMPARE(alphaRow.value(QStringLiteral("location")).toString(),
             QStringLiteral("英语/语法"));
    QCOMPARE(alphaRow.value(QStringLiteral("time")).toString(),
             QStringLiteral("2026/12/28 10:30"));
    QCOMPARE(alphaRow.value(QStringLiteral("meta")).toString(),
             QStringLiteral("英语/语法 · 2026/12/28 10:30"));

    const QVariantMap betaRow = rows.at(1).toMap();
    QCOMPARE(betaRow.value(QStringLiteral("location")).toString(),
             QStringLiteral("英语/语法/时态"));
    QCOMPARE(betaRow.value(QStringLiteral("time")).toString(),
             QStringLiteral("2026/12/27 09:05"));
    QCOMPARE(betaRow.value(QStringLiteral("meta")).toString(),
             QStringLiteral("英语/语法/时态 · 2026/12/27 09:05"));

    const QVariantMap gammaRow = rows.at(4).toMap();
    QCOMPARE(gammaRow.value(QStringLiteral("color")).toString(), QStringLiteral("#123456"));
    QCOMPARE(QColor(gammaRow.value(QStringLiteral("color")).toString()),
             QColor(QStringLiteral("#123456")));
    QCOMPARE(gammaRow.value(QStringLiteral("location")).toString(),
             QStringLiteral("英语/听力"));

    const QVariantMap epsilonRow = rows.at(3).toMap();
    QCOMPARE(epsilonRow.value(QStringLiteral("title")).toString(), QStringLiteral("Epsilon"));
    QCOMPARE(epsilonRow.value(QStringLiteral("location")).toString(),
             QStringLiteral("未分类"));
    QCOMPARE(epsilonRow.value(QStringLiteral("time")).toString(), QString());
    QCOMPARE(epsilonRow.value(QStringLiteral("meta")).toString(), QStringLiteral("未分类"));

    // The companion list model exposes the same rows to QML delegates.
    QObject *rowModelObject = model->property("noteRows").value<QObject *>();
    auto *rowModel = qobject_cast<QAbstractListModel *>(rowModelObject);
    QVERIFY(rowModel);
    QCOMPARE(rowModel->rowCount(), 5);
    QCOMPARE(rowModel->data(rowModel->index(0, 0), LibraryNoteRowsModel::NoteIdRole).toString(),
             QStringLiteral("1"));
    QCOMPARE(rowModel->data(rowModel->index(0, 0), LibraryNoteRowsModel::TitleRole).toString(),
             QStringLiteral("Alpha"));
    QCOMPARE(rowModel->data(rowModel->index(0, 0), LibraryNoteRowsModel::MetaRole).toString(),
             QStringLiteral("英语/语法 · 2026/12/28 10:30"));

    const QList<QObject *> folderAllItems =
        findAllByObjectName(window, QStringLiteral("libraryFolderAllItem"));
    QCOMPARE(folderAllItems.size(), 1);
    QCOMPARE(folderAllItems.first()->property("filterKind").toInt(),
             int(LibraryViewModel::FilterAll));
    QVERIFY(folderAllItems.first()->property("nodeSelected").toBool());

    const QList<QObject *> folderItems =
        findAllByObjectName(window, QStringLiteral("libraryFolderItem"));
    QCOMPARE(folderItems.size(), 4);
    bool foundEnglishItem = false;
    for (QObject *item : folderItems) {
        if (item->property("folderPath").toString() == QStringLiteral("英语")) {
            foundEnglishItem = true;
            QVERIFY(item->property("nodeExpanded").toBool());
            QVERIFY(!item->property("nodeSelected").toBool());
        }
        if (item->property("folderPath").toString() == QStringLiteral("英语/语法"))
            QVERIFY(!item->property("nodeExpanded").toBool());
    }
    QVERIFY(foundEnglishItem);

    const QList<QObject *> unclassifiedItems =
        findAllByObjectName(window, QStringLiteral("libraryFolderUnclassifiedItem"));
    QCOMPARE(unclassifiedItems.size(), 1);
    QCOMPARE(unclassifiedItems.first()->property("filterKind").toInt(),
             int(LibraryViewModel::FilterUnclassified));
    QVERIFY(!unclassifiedItems.first()->property("nodeSelected").toBool());

    const QList<QObject *> rowsUi = findAllByObjectName(window, QStringLiteral("libraryNoteRow"));
    QCOMPARE(rowsUi.size(), 5);
    QObject *alphaDelegate = nullptr;
    for (QObject *row : rowsUi) {
        QCOMPARE(row->findChild<QObject *>(QStringLiteral("libraryViewButton")) != nullptr, true);
        QVERIFY(row->findChild<QObject *>(QStringLiteral("libraryDeleteButton")));
        QVERIFY(row->findChild<QObject *>(QStringLiteral("libraryNoteTitle")));
        QVERIFY(row->findChild<QObject *>(QStringLiteral("libraryNoteMeta")));
        QVERIFY(row->findChild<QObject *>(QStringLiteral("libraryNoteColorDot")));
        if (row->property("noteId").toString() == QStringLiteral("1"))
            alphaDelegate = row;
    }
    QVERIFY(alphaDelegate);
    QCOMPARE(alphaDelegate->property("rowTitle").toString(), QStringLiteral("Alpha"));
    QObject *titleLabel =
        alphaDelegate->findChild<QObject *>(QStringLiteral("libraryNoteTitle"));
    QCOMPARE(titleLabel->property("text").toString(), QStringLiteral("Alpha"));
    QObject *metaLabel =
        alphaDelegate->findChild<QObject *>(QStringLiteral("libraryNoteMeta"));
    QCOMPARE(metaLabel->property("text").toString(),
             QStringLiteral("英语/语法 · 2026/12/28 10:30"));
    QObject *dot = alphaDelegate->findChild<QObject *>(QStringLiteral("libraryNoteColorDot"));
    QCOMPARE(QColor(dot->property("color").value<QColor>()), QColor(QStringLiteral("#FFF3C4")));

    QObject *countLabel = findByObjectName(window, QStringLiteral("libraryCountLabel"));
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("5 张"));
    QObject *emptyLabel = findByObjectName(window, QStringLiteral("libraryEmptyLabel"));
    QVERIFY(!emptyLabel->property("visible").toBool());

    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
}

void TestQmlLibrary::folderFilteringExpansionAndSelection()
{
    QmlLibraryWindow window;
    window.setNotes(sampleNotes());
    settle();

    LibraryViewModel *vm = viewModel(window);
    QVERIFY(vm);
    QVERIFY(QMetaObject::invokeMethod(vm, "selectFilter",
                                      Q_ARG(int, int(LibraryViewModel::FilterFolder)),
                                      Q_ARG(QString, QStringLiteral("英语"))));
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterFolder));
    QCOMPARE(vm->selectedPath(), QStringLiteral("英语"));
    QCOMPARE(vm->visibleCount(), 3);
    QCOMPARE(vm->countLabel(), QStringLiteral("3 张"));
    QCOMPARE(rowIds(vm),
             (QList<QString>{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")}));
    QVariantList nodes = vm->folderNodes();
    QVERIFY(findFolderNode(nodes, QStringLiteral("英语"))
                .value(QStringLiteral("selected")).toBool());
    QVERIFY(!findTopLevelNode(nodes, int(LibraryViewModel::FilterAll))
                 .value(QStringLiteral("selected")).toBool());

    QVERIFY(QMetaObject::invokeMethod(vm, "selectFolder",
                                      Q_ARG(QString, QStringLiteral("英语/语法"))));
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterFolder));
    QCOMPARE(vm->selectedPath(), QStringLiteral("英语/语法"));
    QCOMPARE(vm->visibleCount(), 2);
    QCOMPARE(vm->countLabel(), QStringLiteral("2 张"));
    QCOMPARE(rowIds(vm), (QList<QString>{QStringLiteral("1"), QStringLiteral("2")}));
    nodes = vm->folderNodes();
    QVERIFY(findFolderNode(nodes, QStringLiteral("英语/语法"))
                .value(QStringLiteral("selected")).toBool());
    QVERIFY(findFolderNode(nodes, QStringLiteral("英语"))
                .value(QStringLiteral("expanded")).toBool());
    QVERIFY(findFolderNode(nodes, QStringLiteral("英语/语法/时态")).isEmpty());

    QVERIFY(QMetaObject::invokeMethod(vm, "toggleFolder",
                                      Q_ARG(QString, QStringLiteral("英语//语法"))));
    settle();
    nodes = vm->folderNodes();
    const QVariantMap tense = findFolderNode(nodes, QStringLiteral("英语/语法/时态"));
    QVERIFY(!tense.isEmpty());
    QCOMPARE(tense.value(QStringLiteral("label")).toString(), QStringLiteral("时态 (1)"));
    QCOMPARE(tense.value(QStringLiteral("depth")).toInt(), 2);
    QCOMPARE(tense.value(QStringLiteral("count")).toInt(), 1);
    QVERIFY(findFolderNode(nodes, QStringLiteral("英语/语法"))
                .value(QStringLiteral("expanded")).toBool());
    QCOMPARE(vm->visibleCount(), 2);

    QVERIFY(QMetaObject::invokeMethod(vm, "toggleFolder",
                                      Q_ARG(QString, QStringLiteral("英语\\语法"))));
    settle();
    nodes = vm->folderNodes();
    QVERIFY(findFolderNode(nodes, QStringLiteral("英语/语法/时态")).isEmpty());
    QVERIFY(!findFolderNode(nodes, QStringLiteral("英语/语法"))
                 .value(QStringLiteral("expanded")).toBool());
    QCOMPARE(vm->visibleCount(), 2);

    QVERIFY(QMetaObject::invokeMethod(vm, "selectUnclassified"));
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterUnclassified));
    QCOMPARE(vm->selectedPath(), QString());
    QCOMPARE(vm->visibleCount(), 1);
    QCOMPARE(vm->countLabel(), QStringLiteral("1 张"));
    QCOMPARE(rowIds(vm), QList<QString>{QStringLiteral("5")});
    nodes = vm->folderNodes();
    QVERIFY(findTopLevelNode(nodes, int(LibraryViewModel::FilterUnclassified))
                .value(QStringLiteral("selected")).toBool());
    QVERIFY(!findTopLevelNode(nodes, int(LibraryViewModel::FilterAll))
                 .value(QStringLiteral("selected")).toBool());

    QVERIFY(QMetaObject::invokeMethod(vm, "selectAll"));
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterAll));
    QCOMPARE(vm->visibleCount(), 5);
    QCOMPARE(vm->countLabel(), QStringLiteral("5 张"));
    QVERIFY(findTopLevelNode(vm->folderNodes(), int(LibraryViewModel::FilterAll))
                .value(QStringLiteral("selected")).toBool());

    // Rebuild keeps the selected folder, expansion state and ancestor chain.
    QVERIFY(QMetaObject::invokeMethod(vm, "selectFolder",
                                      Q_ARG(QString, QStringLiteral("英语/语法"))));
    settle();
    QList<Note> updatedNotes = sampleNotes();
    updatedNotes.append(makeNote(QStringLiteral("6"), QStringLiteral("Zeta"),
                                 NoteColor::Mint, QStringLiteral("英语/语法/新")));
    window.setNotes(updatedNotes);
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterFolder));
    QCOMPARE(vm->selectedPath(), QStringLiteral("英语/语法"));
    QCOMPARE(vm->visibleCount(), 3);
    QCOMPARE(vm->countLabel(), QStringLiteral("3 张"));
    QCOMPARE(rowIds(vm),
             (QList<QString>{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("6")}));
    nodes = vm->folderNodes();
    const QVariantMap grammar = findFolderNode(nodes, QStringLiteral("英语/语法"));
    QVERIFY(!grammar.isEmpty());
    QCOMPARE(grammar.value(QStringLiteral("label")).toString(), QStringLiteral("语法 (3)"));
    QCOMPARE(grammar.value(QStringLiteral("count")).toInt(), 3);
    QVERIFY(grammar.value(QStringLiteral("selected")).toBool());
    QVERIFY(!grammar.value(QStringLiteral("expanded")).toBool());
    QVERIFY(findFolderNode(nodes, QStringLiteral("英语/语法/时态")).isEmpty());

    QVERIFY(QMetaObject::invokeMethod(vm, "toggleFolder",
                                      Q_ARG(QString, QStringLiteral("英语/语法"))));
    settle();
    nodes = vm->folderNodes();
    QVERIFY(!findFolderNode(nodes, QStringLiteral("英语/语法/时态")).isEmpty());
    const QVariantMap fresh = findFolderNode(nodes, QStringLiteral("英语/语法/新"));
    QVERIFY(!fresh.isEmpty());
    QCOMPARE(fresh.value(QStringLiteral("depth")).toInt(), 2);
    QCOMPARE(fresh.value(QStringLiteral("count")).toInt(), 1);

    // A removed selected folder falls back to "all".
    QList<Note> withoutList = sampleNotes();
    withoutList.removeLast();
    for (Note &note : withoutList) {
        if (note.id == QStringLiteral("1") || note.id == QStringLiteral("2"))
            note.location = QStringLiteral("工作/旧");
        else if (note.id == QStringLiteral("3"))
            note.location = QStringLiteral("工作");
    }
    QVERIFY(QMetaObject::invokeMethod(vm, "selectFolder",
                                      Q_ARG(QString, QStringLiteral("英语/语法"))));
    settle();
    window.setNotes(withoutList);
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterAll));
    QCOMPARE(vm->selectedPath(), QString());
    QVERIFY(findTopLevelNode(vm->folderNodes(), int(LibraryViewModel::FilterAll))
                .value(QStringLiteral("selected")).toBool());
    QCOMPARE(vm->visibleCount(), 4);
    QCOMPARE(vm->unclassifiedCount(), 0);
    QVERIFY(findFolderNode(vm->folderNodes(), QStringLiteral("英语")).isEmpty());
    QVERIFY(findTopLevelNode(vm->folderNodes(), int(LibraryViewModel::FilterUnclassified))
                .isEmpty());

    // A filter with no matching notes shows the folder-specific empty text.
    QVERIFY(QMetaObject::invokeMethod(vm, "selectFilter",
                                      Q_ARG(int, int(LibraryViewModel::FilterFolder)),
                                      Q_ARG(QString, QStringLiteral("不存在"))));
    settle();
    QCOMPARE(vm->visibleCount(), 0);
    QCOMPARE(vm->countLabel(), QStringLiteral("0 张"));
    QVERIFY(vm->emptyVisible());
    QCOMPARE(vm->emptyText(), QStringLiteral("该文件夹暂无便签"));
    QObject *emptyLabel = findByObjectName(window, QStringLiteral("libraryEmptyLabel"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("该文件夹暂无便签"));
    QVERIFY(QMetaObject::invokeMethod(vm, "selectAll"));
    settle();
    QVERIFY(!emptyLabel->property("visible").toBool());

    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
}

void TestQmlLibrary::updateNoteInPlaceAndLocationChange()
{
    QmlLibraryWindow window;
    window.setNotes(sampleNotes());
    settle();
    LibraryViewModel *vm = viewModel(window);
    QVERIFY(vm);

    const int initialRevision = vm->treeRevision();
    const QVariantList initialFolders = vm->folderNodes();
    QSignalSpy notesSpy(vm, &LibraryViewModel::notesChanged);
    QSignalSpy foldersSpy(vm, &LibraryViewModel::foldersChanged);

    // Same location: only row properties change, tree revision and nodes stay untouched.
    Note alpha = sampleNotes().at(0);
    alpha.plainText = QStringLiteral("Alpha renamed");
    alpha.color = NoteColor::Mint;
    alpha.updatedAt = QDateTime(QDate(2026, 12, 28), QTime(11, 45));
    window.updateNote(alpha);
    settle();

    QCOMPARE(vm->treeRevision(), initialRevision);
    QCOMPARE(foldersSpy.count(), 0);
    QCOMPARE(notesSpy.count(), 1);
    QCOMPARE(vm->folderNodes(), initialFolders);
    QCOMPARE(vm->visibleCount(), 5);
    QCOMPARE(vm->countLabel(), QStringLiteral("5 张"));
    QCOMPARE(rowIds(vm),
             (QList<QString>{QStringLiteral("1"), QStringLiteral("2"),
                             QStringLiteral("4"), QStringLiteral("5"), QStringLiteral("3")}));
    const QVariantMap alphaRow = vm->notes().at(0).toMap();
    QCOMPARE(alphaRow.value(QStringLiteral("title")).toString(),
             QStringLiteral("Alpha renamed"));
    QCOMPARE(QColor(alphaRow.value(QStringLiteral("color")).toString()),
             QColor(QStringLiteral("#D8F6E5")));
    QCOMPARE(alphaRow.value(QStringLiteral("meta")).toString(),
             QStringLiteral("英语/语法 · 2026/12/28 11:45"));

    QObject *alphaRowUi = nullptr;
    for (QObject *row : findAllByObjectName(window, QStringLiteral("libraryNoteRow"))) {
        if (row->property("noteId").toString() == QStringLiteral("1"))
            alphaRowUi = row;
    }
    QVERIFY(alphaRowUi);
    QObject *updatedTitle =
        alphaRowUi->findChild<QObject *>(QStringLiteral("libraryNoteTitle"));
    QCOMPARE(updatedTitle->property("text").toString(), QStringLiteral("Alpha renamed"));
    QObject *updatedMeta =
        alphaRowUi->findChild<QObject *>(QStringLiteral("libraryNoteMeta"));
    QCOMPARE(updatedMeta->property("text").toString(),
             QStringLiteral("英语/语法 · 2026/12/28 11:45"));
    QObject *updatedDot =
        alphaRowUi->findChild<QObject *>(QStringLiteral("libraryNoteColorDot"));
    QCOMPARE(QColor(updatedDot->property("color").value<QColor>()),
             QColor(QStringLiteral("#D8F6E5")));

    // Unknown ids are ignored, and only the matching list row is invalidated.
    notesSpy.clear();
    foldersSpy.clear();
    Note unknown = makeNote(QStringLiteral("missing"), QStringLiteral("Missing"),
                            NoteColor::Pink, QStringLiteral("新文件夹"));
    window.updateNote(unknown);
    QCOMPARE(vm->treeRevision(), initialRevision);
    QCOMPARE(notesSpy.count(), 0);
    QCOMPARE(foldersSpy.count(), 0);
    QCOMPARE(vm->visibleCount(), 5);

    auto *rowModel = vm->rowModel();
    QVERIFY(rowModel);
    QSignalSpy dataSpy(rowModel, &QAbstractItemModel::dataChanged);
    Note alphaAgain = alpha;
    alphaAgain.plainText = QStringLiteral("Alpha renamed again");
    window.updateNote(alphaAgain);
    QCOMPARE(dataSpy.count(), 1);
    QCOMPARE(dataSpy.first().at(0).toModelIndex().row(), 0);
    QCOMPARE(dataSpy.first().at(1).toModelIndex().row(), 0);
    QCOMPARE(vm->treeRevision(), initialRevision);

    // Raw spelling that normalizes to the same location is treated in place too.
    notesSpy.clear();
    foldersSpy.clear();
    Note alphaSpelling = alphaAgain;
    alphaSpelling.location = QStringLiteral("英语//语法");
    window.updateNote(alphaSpelling);
    QCOMPARE(vm->treeRevision(), initialRevision);
    QCOMPARE(foldersSpy.count(), 0);
    QCOMPARE(notesSpy.count(), 1);
    QCOMPARE(vm->folderNodes(), initialFolders);
    QCOMPARE(vm->notes().at(0).toMap().value(QStringLiteral("meta")).toString(),
             QStringLiteral("英语//语法 · 2026/12/28 11:45"));

    // Location change rebuilds the folder tree.
    notesSpy.clear();
    foldersSpy.clear();
    const int revisionBeforeMove = vm->treeRevision();
    Note gamma = sampleNotes().at(2);
    gamma.location = QStringLiteral("新目录/子");
    gamma.updatedAt = QDateTime(QDate(2026, 12, 28), QTime(12, 0));
    window.updateNote(gamma);
    settle();
    QCOMPARE(vm->treeRevision(), revisionBeforeMove + 1);
    QCOMPARE(foldersSpy.count(), 1);
    QCOMPARE(notesSpy.count(), 1);
    QCOMPARE(vm->visibleCount(), 5);
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterAll));
    const QVariantList movedFolders = vm->folderNodes();
    QVERIFY(findFolderNode(movedFolders, QStringLiteral("英语/听力")).isEmpty());
    const QVariantMap english = findFolderNode(movedFolders, QStringLiteral("英语"));
    QVERIFY(!english.isEmpty());
    QCOMPARE(english.value(QStringLiteral("label")).toString(), QStringLiteral("英语 (2)"));
    const QVariantMap newFolder = findFolderNode(movedFolders, QStringLiteral("新目录"));
    QVERIFY(!newFolder.isEmpty());
    QCOMPARE(newFolder.value(QStringLiteral("label")).toString(),
             QStringLiteral("新目录 (1)"));
    QCOMPARE(newFolder.value(QStringLiteral("count")).toInt(), 1);
    QVERIFY(newFolder.value(QStringLiteral("hasChildren")).toBool());
    QVERIFY(!newFolder.value(QStringLiteral("expanded")).toBool());
    QVERIFY(findFolderNode(movedFolders, QStringLiteral("新目录/子")).isEmpty());

    QVariantMap gammaRow;
    for (const QVariant &entry : vm->notes()) {
        if (entry.toMap().value(QStringLiteral("id")).toString() == QStringLiteral("3"))
            gammaRow = entry.toMap();
    }
    QCOMPARE(gammaRow.value(QStringLiteral("location")).toString(),
             QStringLiteral("新目录/子"));
    QCOMPARE(gammaRow.value(QStringLiteral("meta")).toString(),
             QStringLiteral("新目录/子 · 2026/12/28 12:00"));

    QVERIFY(QMetaObject::invokeMethod(vm, "toggleFolder",
                                      Q_ARG(QString, QStringLiteral("新目录"))));
    settle();
    const QVariantMap childNode =
        findFolderNode(vm->folderNodes(), QStringLiteral("新目录/子"));
    QVERIFY(!childNode.isEmpty());
    QCOMPARE(childNode.value(QStringLiteral("depth")).toInt(), 1);
    QCOMPARE(childNode.value(QStringLiteral("count")).toInt(), 1);

    // Moving the selected folder's last note away falls back to "all".
    QVERIFY(QMetaObject::invokeMethod(vm, "selectFolder",
                                      Q_ARG(QString, QStringLiteral("新目录/子"))));
    settle();
    QCOMPARE(vm->selectedPath(), QStringLiteral("新目录/子"));
    QCOMPARE(vm->visibleCount(), 1);
    gamma.location = QStringLiteral("工作/重点");
    window.updateNote(gamma);
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterAll));
    QCOMPARE(vm->selectedPath(), QString());
    QCOMPARE(vm->visibleCount(), 5);
    QVERIFY(findFolderNode(vm->folderNodes(), QStringLiteral("新目录")).isEmpty());
    const QVariantMap work = findFolderNode(vm->folderNodes(), QStringLiteral("工作"));
    QVERIFY(!work.isEmpty());
    QCOMPARE(work.value(QStringLiteral("label")).toString(), QStringLiteral("工作 (2)"));
    QCOMPARE(work.value(QStringLiteral("count")).toInt(), 2);
    QVERIFY(work.value(QStringLiteral("hasChildren")).toBool());

    // Moving a note to a sibling child keeps the still-existing selected folder.
    QVERIFY(QMetaObject::invokeMethod(vm, "selectFolder",
                                      Q_ARG(QString, QStringLiteral("工作"))));
    settle();
    QCOMPARE(vm->selectedPath(), QStringLiteral("工作"));
    gamma.location = QStringLiteral("工作/其他");
    window.updateNote(gamma);
    settle();
    QCOMPARE(vm->selectedKind(), int(LibraryViewModel::FilterFolder));
    QCOMPARE(vm->selectedPath(), QStringLiteral("工作"));
    QCOMPARE(vm->visibleCount(), 2);
    QCOMPARE(vm->countLabel(), QStringLiteral("2 张"));
    QVERIFY(findFolderNode(vm->folderNodes(), QStringLiteral("工作"))
                .value(QStringLiteral("selected")).toBool());
    QVERIFY(findFolderNode(vm->folderNodes(), QStringLiteral("工作/重点")).isEmpty());

    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
}

void TestQmlLibrary::viewDeleteSignalsAndButtonClicks()
{
    QmlLibraryWindow window;
    Note note = makeNote(QStringLiteral("click-id"), QStringLiteral("Click note"),
                         NoteColor::Blue, QStringLiteral("英语"));
    window.setNotes(QList<Note>{note});
    settle();
    window.show();
    QTest::qWait(60);

    LibraryViewModel *vm = viewModel(window);
    QVERIFY(vm);
    QSignalSpy viewSpy(&window, &QmlLibraryWindow::viewRequested);
    QSignalSpy deleteSpy(&window, &QmlLibraryWindow::deleteRequested);

    QVERIFY(QMetaObject::invokeMethod(vm, "viewNote",
                                      Q_ARG(QString, QStringLiteral("click-id"))));
    QCOMPARE(viewSpy.count(), 1);
    QCOMPARE(viewSpy.first().first().toString(), QStringLiteral("click-id"));

    QVERIFY(QMetaObject::invokeMethod(vm, "deleteNote",
                                      Q_ARG(QString, QStringLiteral("click-id"))));
    QCOMPARE(deleteSpy.count(), 1);
    QCOMPARE(deleteSpy.first().first().toString(), QStringLiteral("click-id"));

    viewSpy.clear();
    deleteSpy.clear();
    QObject *viewButton = findByObjectName(window, QStringLiteral("libraryViewButton"));
    QObject *deleteButton = findByObjectName(window, QStringLiteral("libraryDeleteButton"));
    QVERIFY(viewButton && deleteButton);
    QCOMPARE(viewButton->property("noteId").toString(), QStringLiteral("click-id"));
    QCOMPARE(deleteButton->property("noteId").toString(), QStringLiteral("click-id"));

    auto *viewItem = qobject_cast<QQuickItem *>(viewButton);
    auto *deleteItem = qobject_cast<QQuickItem *>(deleteButton);
    QVERIFY(viewItem && deleteItem);
    QVERIFY(viewItem->width() > 0 && viewItem->height() > 0);
    QVERIFY(deleteItem->width() > 0 && deleteItem->height() > 0);

    const QPoint viewPos =
        viewItem->mapToScene(QPointF(viewItem->width() / 2, viewItem->height() / 2)).toPoint();
    QTest::mouseClick(window.view(), Qt::LeftButton, Qt::NoModifier, viewPos);
    settle();
    QCOMPARE(viewSpy.count(), 1);
    QCOMPARE(viewSpy.first().first().toString(), QStringLiteral("click-id"));
    QCOMPARE(deleteSpy.count(), 0);

    const QPoint deletePos = deleteItem->mapToScene(QPointF(deleteItem->width() / 2,
                                                            deleteItem->height() / 2))
                                 .toPoint();
    QTest::mouseClick(window.view(), Qt::LeftButton, Qt::NoModifier, deletePos);
    settle();
    QCOMPARE(deleteSpy.count(), 1);
    QCOMPARE(deleteSpy.first().first().toString(), QStringLiteral("click-id"));
    QCOMPARE(viewSpy.count(), 1);
    // The host only emits the request; it keeps the row until the controller acts.
    QCOMPARE(vm->visibleCount(), 1);

    window.close();
    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
}

void TestQmlLibrary::headerDragFallbackMovesWindow()
{
    QmlLibraryWindow window;
    window.setNotes(sampleNotes());
    settle();
    window.show();
    QTest::qWait(30);
    window.setGeometry(QRect(120, 100, 880, 620));
    QTest::qWait(20);
    QVERIFY(window.isVisible());

    QObject *headerObject = findByObjectName(window, QStringLiteral("libraryHeader"));
    auto *header = qobject_cast<QQuickItem *>(headerObject);
    QVERIFY(header);
    QVERIFY(header->width() > 0);
    QVERIFY(header->height() > 0);

    const QPoint startPos = window.view()->position();
    const QPoint headerLocal(header->width() - 30, header->height() / 2);
    const QPoint local = header->mapToScene(QPointF(headerLocal)).toPoint();
    const QPoint global = startPos + local;
    const QPoint delta(70, 45);

    sendMouse(window.view(), QEvent::MouseButtonPress, local, global,
              Qt::LeftButton, Qt::LeftButton);
    sendMouse(window.view(), QEvent::MouseMove, local + delta, global + delta,
              Qt::NoButton, Qt::LeftButton);
    sendMouse(window.view(), QEvent::MouseButtonRelease, local + delta, global + delta,
              Qt::LeftButton, Qt::NoButton);
    settle();

    // Offscreen rejects system moves; the host falls back to manual movement.
    QCOMPARE(window.view()->position(), startPos + delta);
    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
    window.close();
}

void TestQmlLibrary::embeddedModeAndReusablePanel()
{
    QmlLibraryWindow window(nullptr, true);
    QVERIFY(window.isEmbedded());
    QVERIFY2(window.loadErrors().isEmpty(),
             qPrintable(window.loadErrors().join(QStringLiteral("\n"))));
    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
    QVERIFY(window.view());
    QVERIFY(window.view()->rootObject());

    QObject *root = window.view()->rootObject();
    QCOMPARE(root->objectName(), QStringLiteral("libraryPanel"));
    QVERIFY(root->property("embedded").toBool());
    QVERIFY(window.view()->flags().testFlag(Qt::FramelessWindowHint));
    QVERIFY(!window.view()->flags().testFlag(Qt::WindowStaysOnTopHint));
    QCOMPARE(window.view()->color(), QColor(Qt::transparent));
    QVERIFY(!findByObjectName(window, QStringLiteral("libraryWindowRoot")));
    QVERIFY(!findByObjectName(window, QStringLiteral("libraryHeader")));
    QVERIFY(!findByObjectName(window, QStringLiteral("libraryCloseButton")));
    QVERIFY(findByObjectName(window, QStringLiteral("libraryFolderTree")));
    QVERIFY(findByObjectName(window, QStringLiteral("libraryNoteScroll")));
    QVERIFY(findByObjectName(window, QStringLiteral("libraryRowsContainer")));
    QVERIFY(findByObjectName(window, QStringLiteral("libraryCountLabel")));

    QObject *embeddedSubtitle =
        findByObjectName(window, QStringLiteral("libraryEmbeddedSubtitle"));
    QObject *standaloneSubtitle = findByObjectName(window, QStringLiteral("librarySubtitle"));
    QObject *standaloneTitle = findByObjectName(window, QStringLiteral("libraryTitle"));
    QVERIFY(embeddedSubtitle && standaloneSubtitle && standaloneTitle);
    QVERIFY(embeddedSubtitle->property("visible").toBool());
    QCOMPARE(embeddedSubtitle->property("text").toString(),
             QStringLiteral("所有便签按文件夹整理，支持查看与删除。"));
    QVERIFY(!standaloneSubtitle->property("visible").toBool());
    QVERIFY(!standaloneTitle->property("visible").toBool());

    LibraryViewModel *vm = viewModel(window);
    QVERIFY(vm);
    window.setNotes(sampleNotes());
    settle();
    QCOMPARE(vm->visibleCount(), 5);
    QCOMPARE(findAllByObjectName(window, QStringLiteral("libraryNoteRow")).size(), 5);
    QObject *countLabel = findByObjectName(window, QStringLiteral("libraryCountLabel"));
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("5 张"));

    QSignalSpy viewSpy(&window, &QmlLibraryWindow::viewRequested);
    QSignalSpy deleteSpy(&window, &QmlLibraryWindow::deleteRequested);
    QVERIFY(QMetaObject::invokeMethod(vm, "viewNote", Q_ARG(QString, QStringLiteral("1"))));
    QCOMPARE(viewSpy.count(), 1);
    QCOMPARE(viewSpy.first().first().toString(), QStringLiteral("1"));
    QVERIFY(QMetaObject::invokeMethod(vm, "deleteNote", Q_ARG(QString, QStringLiteral("2"))));
    QCOMPARE(deleteSpy.count(), 1);
    QCOMPARE(deleteSpy.first().first().toString(), QStringLiteral("2"));

    window.setGeometry(QRect(15, 25, 640, 480));
    QCOMPARE(window.geometry(), QRect(15, 25, 640, 480));
    window.show();
    QTest::qWait(30);
    QVERIFY(window.isVisible());
    window.hide();
    QVERIFY(!window.isVisible());
    window.close();

    // LibraryPanel can be instantiated on its own and receive an explicit model.
    QmlLibraryWindow probeHost(nullptr, true);
    QVERIFY(probeHost.warnings().isEmpty());

    LibraryViewModel panelVm;
    QQuickView panelView;
    panelView.setResizeMode(QQuickView::SizeRootObjectToView);
    panelView.resize(640, 480);
    panelView.setColor(Qt::transparent);
    QStringList panelWarnings;
    QObject::connect(panelView.engine(), &QQmlEngine::warnings, &panelView,
                     [&panelWarnings](const QList<QQmlError> &items) {
                         for (const QQmlError &error : items)
                             panelWarnings.append(error.toString());
                     });
    panelView.setSource(QUrl(QStringLiteral(
        "qrc:/qt/qml/DNote/Ui/Library/LibraryPanel.qml")));
    QVERIFY2(panelView.status() == QQuickView::Ready,
             qPrintable(panelWarnings.join(QStringLiteral("\n"))));
    QVERIFY(panelView.rootObject());
    QObject *panelRoot = panelView.rootObject();
    QCOMPARE(panelRoot->objectName(), QStringLiteral("libraryPanel"));
    QVERIFY(panelRoot->property("embedded").toBool());
    QObject *panelCount = findByObjectName(panelRoot, QStringLiteral("libraryCountLabel"));
    QObject *panelEmpty = findByObjectName(panelRoot, QStringLiteral("libraryEmptyLabel"));
    QVERIFY(panelCount && panelEmpty);
    QCOMPARE(panelCount->property("text").toString(), QStringLiteral("0 张"));
    QVERIFY(panelEmpty->property("visible").toBool());

    QObject *modelObject = &panelVm;
    panelRoot->setProperty("model", QVariant::fromValue(modelObject));
    panelVm.setNotes(sampleNotes());
    settle();
    QCOMPARE(panelCount->property("text").toString(), QStringLiteral("5 张"));
    QVERIFY(!panelEmpty->property("visible").toBool());
    QCOMPARE(findAllByObjectName(panelRoot, QStringLiteral("libraryNoteRow")).size(), 5);
    QSignalSpy panelViewSpy(&panelVm, &LibraryViewModel::viewRequested);
    QMetaObject::invokeMethod(&panelVm, "viewNote", Q_ARG(QString, QStringLiteral("3")));
    QCOMPARE(panelViewSpy.count(), 1);
    QCOMPARE(panelViewSpy.first().first().toString(), QStringLiteral("3"));
    QVERIFY2(panelWarnings.isEmpty(),
             qPrintable(panelWarnings.join(QStringLiteral("\n"))));
    panelView.close();
}

void TestQmlLibrary::emptyStates()
{
    QmlLibraryWindow window;
    LibraryViewModel *vm = viewModel(window);
    QVERIFY(vm);
    QObject *countLabel = findByObjectName(window, QStringLiteral("libraryCountLabel"));
    QObject *emptyLabel = findByObjectName(window, QStringLiteral("libraryEmptyLabel"));
    QVERIFY(countLabel && emptyLabel);

    QVERIFY(vm->allEmpty());
    QVERIFY(vm->emptyVisible());
    QCOMPARE(vm->emptyText(), QStringLiteral("暂无便签"));
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("0 张"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("暂无便签"));
    QVERIFY(findAllByObjectName(window, QStringLiteral("libraryNoteRow")).isEmpty());

    window.setNotes({});
    settle();
    QVERIFY(vm->allEmpty());
    QVERIFY(vm->emptyVisible());
    QCOMPARE(vm->emptyText(), QStringLiteral("暂无便签"));
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("0 张"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("暂无便签"));

    Note note = makeNote(QStringLiteral("solo"), QStringLiteral("Solo note"),
                         NoteColor::Yellow, QStringLiteral("英语"));
    window.setNotes(QList<Note>{note});
    settle();
    QVERIFY(!vm->allEmpty());
    QVERIFY(!vm->emptyVisible());
    QCOMPARE(vm->emptyText(), QStringLiteral("该文件夹暂无便签"));
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("1 张"));
    QVERIFY(!emptyLabel->property("visible").toBool());
    QCOMPARE(findAllByObjectName(window, QStringLiteral("libraryNoteRow")).size(), 1);

    QVERIFY(QMetaObject::invokeMethod(vm, "selectFilter",
                                      Q_ARG(int, int(LibraryViewModel::FilterFolder)),
                                      Q_ARG(QString, QStringLiteral("无匹配"))));
    settle();
    QVERIFY(vm->emptyVisible());
    QCOMPARE(vm->emptyText(), QStringLiteral("该文件夹暂无便签"));
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("0 张"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("该文件夹暂无便签"));
    QVERIFY(findAllByObjectName(window, QStringLiteral("libraryNoteRow")).isEmpty());

    QVERIFY(QMetaObject::invokeMethod(vm, "selectAll"));
    settle();
    QVERIFY(!vm->emptyVisible());
    QCOMPARE(countLabel->property("text").toString(), QStringLiteral("1 张"));
    QVERIFY(!emptyLabel->property("visible").toBool());
    QCOMPARE(findAllByObjectName(window, QStringLiteral("libraryNoteRow")).size(), 1);

    window.setNotes({});
    settle();
    QVERIFY(vm->emptyVisible());
    QCOMPARE(vm->emptyText(), QStringLiteral("暂无便签"));
    QVERIFY(emptyLabel->property("visible").toBool());
    QCOMPARE(emptyLabel->property("text").toString(), QStringLiteral("暂无便签"));

    QVERIFY2(window.warnings().isEmpty(),
             qPrintable(window.warnings().join(QStringLiteral("\n"))));
}

QTEST_MAIN(TestQmlLibrary)
#include "tst_qml_library.moc"
