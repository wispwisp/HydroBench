// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTest>
#include <QUndoStack>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

QStringList types(const QList<PlacedPart> &parts)
{
    QStringList result;
    for (const PlacedPart &part : parts)
        result << part.type;
    return result;
}

// A mouse move with the left button held, as during a drag.
void moveHeld(QWidget *viewport, QPoint pos)
{
    QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                     Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
}

// A left press at from and five held moves ending at to, without the release.
void pressAndMove(QWidget *viewport, QPoint from, QPoint to)
{
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    constexpr int moves = 5;
    for (int i = 1; i <= moves; ++i)
        moveHeld(viewport, from + (to - from) * i / moves);
}
} // namespace

class TestEditing : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void clickSelectsAndEmptyBoardClears();
    void movesPartByDrag();
    void movesSidePartToAnotherPort();
    void controllerDoesNotMove();
    void deleteTakesTheSidePartAlong();
    void contextMenuFlipsAndDeletes();
    void deleteShortcutOnlyOnCanvas();
    void undoTextsArePlain();
    void russianFlipReadsAsTurnOver();
    void undoOfPlacementClearsSelection();
    void undoDuringAMoveCancelsIt();
    void escapeCancelsAMove();
    void refusedMovesSayWhy();
    void lostReleaseCancelsTheMove();
    void clickGivesTheCanvasFocusForDelete();
    void movedPartLeavesItsGapClosed();
    void hostCarriesItsSidePartWhileMakingRoom();
    void undoDuringAShiftingMovePutsEverythingBack();
    void dragOverItsOwnSlotMovesNothing();
    void movedLastSectionTakesItsCapAlong();
    void f05aScenario();

private:
    [[nodiscard]] QPoint at(QPointF scenePos) const; // the viewport point over the scene point
    [[nodiscard]] QPoint centreOf(const QString &id) const; // over the part's picture centre
    void click(const QString &id, Qt::MouseButton button = Qt::LeftButton);
    [[nodiscard]] PartItem *item(const QString &id) const;
    [[nodiscard]] QList<PartItem *> partItems() const;
    [[nodiscard]] QStringList coldTypes() const;
    [[nodiscard]] bool nothingLifted() const; // every part item placed, untinted, on its rect
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return window->findChild<T *>(name);
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QPoint TestEditing::at(QPointF scenePos) const
{
    return viewportPoint(canvas, scenePos);
}

QPoint TestEditing::centreOf(const QString &id) const
{
    return at(window->project().partRect(id).center());
}

void TestEditing::click(const QString &id, Qt::MouseButton button)
{
    QTest::mouseClick(canvas->viewport(), button, {}, centreOf(id));
}

PartItem *TestEditing::item(const QString &id) const
{
    return dynamic_cast<PartItem *>(sceneItem(scene, id));
}

QList<PartItem *> TestEditing::partItems() const
{
    QList<PartItem *> result;
    for (QGraphicsItem *item : scene->items()) {
        if (auto *part = dynamic_cast<PartItem *>(item))
            result << part;
    }
    return result;
}

QStringList TestEditing::coldTypes() const
{
    return types(window->project().lineParts(Line::Cold));
}

bool TestEditing::nothingLifted() const
{
    const QList<PartItem *> items = partItems();
    return std::ranges::all_of(items,
                               [&](const PartItem *part) {
                                   return part->isVisible() && part->zValue() == PartItem::PlacedZ
                                           && !part->isRefused()
                                           && part->sceneBoundingRect()
                                           == window->project().partRect(
                                                   part->data(PartItem::IdKey).toString());
                               })
            && items.size() == window->project().partIds().size();
}

void TestEditing::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestEditing::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>(u"canvasView"_s);
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = named<PaletteWidget>(u"paletteTree"_s);
    QVERIFY(palette);
}

// Most tests end with commands on the undo stack, so they also check that the window then goes away
// cleanly.
void TestEditing::cleanup()
{
    window.reset();
}

void TestEditing::clickSelectsAndEmptyBoardClears()
{
    Project &project = window->project();
    const QString valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
    QVERIFY(!valve.isEmpty() && !meter.isEmpty());
    auto *del = named<QAction>(u"deleteAction"_s);
    QVERIFY(del);
    QVERIFY(!del->isEnabled());

    click(meter);
    QCOMPARE(scene->selectedPartId(), meter);
    QVERIFY(del->isEnabled());
    click(valve);
    QCOMPARE(scene->selectedPartId(), valve);

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at({ 400, 600 }));
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(!del->isEnabled());
    QCOMPARE(window->undoStack().count(), 0); // selecting is not an edit
}

void TestEditing::movesPartByDrag()
{
    Project &project = window->project();
    QStringList ids;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s })
        ids << add(project, type, { .line = Line::Cold, .index = index++ });
    QVERIFY(!ids.contains(QString()));
    const QString &strainer = ids[1];
    const QString &meter = ids[2];
    const QString &check = ids[3];
    const QStringList before = coldTypes();

    const double belowMeter
            = (project.partRect(meter).bottom() + project.partRect(check).top()) / 2;
    mouseDrag(canvas->viewport(), centreOf(strainer), at({ Board::ColdAxis, belowMeter }));
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"meter"_s, u"y-strainer"_s, u"check-valve"_s }));
    QCOMPARE(window->undoStack().count(), 1);
    QCOMPARE(item(strainer)->sceneBoundingRect(), project.partRect(strainer));
    QCOMPARE(item(strainer)->zValue(), PartItem::PlacedZ);

    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(coldTypes(), before);
    QCOMPARE(item(strainer)->sceneBoundingRect(), project.partRect(strainer));
}

void TestEditing::movesSidePartToAnotherPort()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 1 });
    const QString tee = add(project, u"tee"_s, { .line = Line::Cold, .index = 2 });
    const QString gauge = add(project, u"gauge-10"_s, { .host = reducer });
    QVERIFY(!reducer.isEmpty() && !tee.isEmpty() && !gauge.isEmpty());

    // A gauge's centre sits 69 from its port.
    mouseDrag(canvas->viewport(), centreOf(gauge),
              at(project.portPosition(tee, u"side") + QPointF(69, 0)));
    QVERIFY(project.sidePart(tee));
    QCOMPARE(project.sidePart(tee)->id, gauge);
    QVERIFY(!project.sidePart(reducer));
    QCOMPARE(item(gauge)->sceneBoundingRect(), project.partRect(gauge));
    QCOMPARE(window->undoStack().count(), 1);
}

void TestEditing::controllerDoesNotMove()
{
    Project &project = window->project();
    const QString controller = add(project, u"leak-controller"_s, {});
    QVERIFY(!controller.isEmpty());
    const QRectF rect = project.partRect(controller);
    QWidget *viewport = canvas->viewport();
    // Off the board, where a part being moved would follow the cursor.
    const QPoint outside = at({ -200, 600 });

    pressAndMove(viewport, centreOf(controller), outside);
    QCOMPARE(scene->selectedPartId(), controller);
    QCOMPARE(item(controller)->sceneBoundingRect(), rect);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, outside);
    QCOMPARE(project.partRect(controller), rect);
    QCOMPARE(item(controller)->sceneBoundingRect(), rect);
    QCOMPARE(window->undoStack().count(), 0);
}

void TestEditing::deleteTakesTheSidePartAlong()
{
    Project &project = window->project();
    const QString valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 1 });
    const QString gauge = add(project, u"gauge-10"_s, { .host = reducer });
    QVERIFY(!valve.isEmpty() && !reducer.isEmpty() && !gauge.isEmpty());
    const QStringList before = project.partIds();

    click(reducer);
    QCOMPARE(scene->selectedPartId(), reducer);
    QTest::keyClick(canvas, Qt::Key_Delete);
    QCOMPARE(project.partIds(), QStringList{ valve });
    QVERIFY(!item(reducer) && !item(gauge));

    auto *editMenu = named<QMenu>(u"editMenu"_s);
    auto *undo = named<QAction>(u"undoAction"_s);
    QVERIFY(editMenu && undo);
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, undo);
    QCOMPARE(project.partIds(), before);
    QVERIFY(project.sidePart(reducer));
    QCOMPARE(project.sidePart(reducer)->id, gauge);
    QVERIFY(item(reducer) && item(gauge));
}

void TestEditing::contextMenuFlipsAndDeletes()
{
    Project &project = window->project();
    const QString valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
    QVERIFY(!valve.isEmpty() && !meter.isEmpty());
    auto *flip = named<QAction>(u"flipAction"_s);
    auto *del = named<QAction>(u"deleteAction"_s);
    QVERIFY(flip && del);

    click(meter, Qt::RightButton);
    auto *menu = named<QMenu>(u"partContextMenu"_s);
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    QCOMPARE(scene->selectedPartId(), meter);
    QCOMPARE(menu->actions(), (QList<QAction *>{ flip, del }));
    QVERIFY(flip->isEnabled());
    QVERIFY(del->isEnabled());
    QVERIFY(saveScreenshot(*menu, u"f05"_s, u"context-menu"_s));
    clickMenuItem(menu, flip);
    QVERIFY(project.part(meter)->flipped);
    QVERIFY(item(meter)->isFlipped());
    QTRY_VERIFY(!menu->isVisible());

    click(valve, Qt::RightButton);
    QTRY_VERIFY(menu->isVisible());
    QCOMPARE(scene->selectedPartId(), valve);
    QVERIFY(!flip->isEnabled());
    QVERIFY(del->isEnabled());
    clickMenuItem(menu, del);
    QCOMPARE(project.partIds(), QStringList{ meter });
    QCOMPARE(window->undoStack().count(), 2);
}

void TestEditing::deleteShortcutOnlyOnCanvas()
{
    Project &project = window->project();
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 0 });
    QVERIFY(!meter.isEmpty());
    auto *del = named<QAction>(u"deleteAction"_s);
    QVERIFY(del);
    QCOMPARE(del->shortcut(), QKeySequence(QKeySequence::Delete));
    QCOMPARE(del->shortcutContext(), Qt::WidgetShortcut);

    click(meter);
    QCOMPARE(scene->selectedPartId(), meter);
    palette->setFocus();
    QVERIFY(palette->hasFocus());
    QTest::keyClick(palette, Qt::Key_Delete);
    QCOMPARE(project.partIds(), QStringList{ meter });

    canvas->setFocus();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(project.partIds().isEmpty());
}

void TestEditing::undoTextsArePlain()
{
    auto *undo = named<QAction>(u"undoAction"_s);
    auto *redo = named<QAction>(u"redoAction"_s);
    QVERIFY(undo && redo);
    QCOMPARE(undo->text(), u"Undo"_s);
    QCOMPARE(redo->text(), u"Redo"_s);

    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(window->project().partIds().size(), 1);
    QVERIFY(undo->isEnabled());
    QCOMPARE(undo->text(), u"Undo"_s);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(window->project().partIds().isEmpty());
    QVERIFY(redo->isEnabled());
    QCOMPARE(redo->text(), u"Redo"_s);

    installLanguage(Language::Russian);
    QCoreApplication::processEvents(); // LanguageChange is posted
    QCOMPARE(undo->text(), u"Отменить"_s);
    QCOMPARE(redo->text(), u"Повторить"_s);
}

void TestEditing::russianFlipReadsAsTurnOver()
{
    installLanguage(Language::Russian);
    QCoreApplication::processEvents(); // LanguageChange is posted
    QCOMPARE(named<QAction>(u"flipAction"_s)->text(), u"Перевернуть"_s);
}

void TestEditing::undoOfPlacementClearsSelection()
{
    Project &project = window->project();
    auto *del = named<QAction>(u"deleteAction"_s);
    auto *flip = named<QAction>(u"flipAction"_s);
    QVERIFY(del && flip);
    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(project.partIds().size(), 1);
    const QString meter = project.partIds().first();

    click(meter);
    QCOMPARE(scene->selectedPartId(), meter);
    QVERIFY(del->isEnabled());
    QVERIFY(flip->isEnabled());
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(project.partIds().isEmpty());
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(!del->isEnabled());
    QVERIFY(!flip->isEnabled());
}

void TestEditing::undoDuringAMoveCancelsIt()
{
    Project &project = window->project();
    dropPart(canvas, palette, u"ball-valve"_s, at({ Board::ColdAxis, 100 }));
    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(coldTypes(), (QStringList{ u"ball-valve"_s, u"meter"_s }));
    const QString valve = project.lineParts(Line::Cold)[0].id;
    const QString meter = project.lineParts(Line::Cold)[1].id;
    QSignalSpy changes(&project, &Project::changed);
    QWidget *viewport = canvas->viewport();
    const QPoint to = at({ Board::HotAxis, 300 });

    pressAndMove(viewport, centreOf(meter), to);
    QCOMPARE(item(meter)->zValue(), PartItem::LiftedZ);
    QVERIFY(item(meter)->sceneBoundingRect() != project.partRect(meter));
    // The undo takes away the meter being moved, so dragging on moves nothing and Delete has
    // nothing selected.
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    moveHeld(viewport, to + QPoint(0, 20));
    QTest::keyClick(canvas, Qt::Key_Delete);
    QTest::keyClick(canvas, Qt::Key_Escape);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);

    QVERIFY(changes.size() <= 1);
    QCOMPARE(project.partIds(), QStringList{ valve });
    QCOMPARE(partItems().size(), 1);
    for (const PartItem *part : partItems()) {
        QCOMPARE(part->zValue(), PartItem::PlacedZ);
        QVERIFY(!part->isRefused());
    }
    QCOMPARE(item(valve)->sceneBoundingRect(), project.partRect(valve));
}

void TestEditing::escapeCancelsAMove()
{
    Project &project = window->project();
    QStringList ids;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s })
        ids << add(project, type, { .line = Line::Cold, .index = index++ });
    QVERIFY(!ids.contains(QString()));
    const QString &strainer = ids[1];
    const QString &meter = ids[2];
    const QStringList before = project.partIds();
    QSignalSpy changes(&project, &Project::changed);
    QWidget *viewport = canvas->viewport();
    const QPoint to = at({ Board::ColdAxis, project.partRect(meter).bottom() + 15 });

    pressAndMove(viewport, centreOf(strainer), to);
    QCOMPARE(item(strainer)->zValue(), PartItem::LiftedZ);
    QVERIFY(item(strainer)->sceneBoundingRect() != project.partRect(strainer));
    QTest::keyClick(canvas, Qt::Key_Escape);
    QCOMPARE(item(strainer)->sceneBoundingRect(), project.partRect(strainer));
    QCOMPARE(item(strainer)->zValue(), PartItem::PlacedZ);
    QVERIFY(!item(strainer)->isRefused());

    // The rest of the drag does nothing.
    moveHeld(viewport, to + QPoint(0, 5));
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to + QPoint(0, 5));
    QCOMPARE(item(strainer)->sceneBoundingRect(), project.partRect(strainer));
    QCOMPARE(project.partIds(), before);
    QCOMPARE(changes.size(), 0);
    QCOMPARE(window->undoStack().count(), 0);
}

void TestEditing::refusedMovesSayWhy()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 1 });
    const QString gauge = add(project, u"gauge-10"_s, { .host = reducer });
    const QString sensor = add(project, u"floor-sensor"_s, { .x = 200 });
    QVERIFY(!reducer.isEmpty() && !gauge.isEmpty() && !sensor.isEmpty());
    const std::optional<Spot> sensorSpot = project.spot(sensor);

    // On the board, away from any side port.
    mouseDrag(canvas->viewport(), centreOf(gauge), at({ 900, 600 }));
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(project.sidePart(reducer));
    QCOMPARE(project.sidePart(reducer)->id, gauge);
    QCOMPARE(window->statusBar()->currentMessage(),
             u"Gauges, arrestors and plugs go on a tee or on the reducer's gauge port."_s);
    QVERIFY(nothingLifted());

    mouseDrag(canvas->viewport(), centreOf(sensor), at({ 400, 600 }));
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(project.spot(sensor), sensorSpot);
    QCOMPARE(window->statusBar()->currentMessage(), u"Floor sensors go on the floor."_s);
    QVERIFY(nothingLifted());
}

// A release that went elsewhere, to a popup say, leaves no part lifted once the mouse moves
// without the button or the context menu opens.
void TestEditing::lostReleaseCancelsTheMove()
{
    Project &project = window->project();
    QStringList ids;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s })
        ids << add(project, type, { .line = Line::Cold, .index = index++ });
    QVERIFY(!ids.contains(QString()));
    const QString &strainer = ids[1];
    const QString &meter = ids[2];
    QSignalSpy changes(&project, &Project::changed);
    QWidget *viewport = canvas->viewport();
    const QPoint to = at({ Board::ColdAxis, project.partRect(meter).bottom() + 15 });

    pressAndMove(viewport, centreOf(strainer), to);
    QCOMPARE(item(strainer)->zValue(), PartItem::LiftedZ);
    QMouseEvent hover(QEvent::MouseMove, to, viewport->mapToGlobal(to), Qt::NoButton, Qt::NoButton,
                      Qt::NoModifier);
    QApplication::sendEvent(viewport, &hover);
    QVERIFY(nothingLifted());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to); // QTest's own button state
    QVERIFY(nothingLifted());

    pressAndMove(viewport, centreOf(strainer), to);
    QCOMPARE(item(strainer)->zValue(), PartItem::LiftedZ);
    const QPoint onMeter = centreOf(meter);
    QMouseEvent rightPress(QEvent::MouseButtonPress, onMeter, viewport->mapToGlobal(onMeter),
                           Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &rightPress);
    auto *menu = named<QMenu>(u"partContextMenu"_s);
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    QVERIFY(nothingLifted());
    menu->close();
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
    QVERIFY(nothingLifted());
    QCOMPARE(changes.size(), 0);
    QCOMPARE(window->undoStack().count(), 0);
}

// The user's path: a click on a part gives the canvas focus, so Delete reaches its shortcut.
void TestEditing::clickGivesTheCanvasFocusForDelete()
{
    Project &project = window->project();
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 0 });
    QVERIFY(!meter.isEmpty());
    palette->setFocus();
    QVERIFY(palette->hasFocus());

    click(meter);
    QCOMPARE(scene->selectedPartId(), meter);
    QCOMPARE(QApplication::focusWidget(), canvas);
    QTest::keyClick(QApplication::focusWidget(), Qt::Key_Delete);
    QVERIFY(project.partIds().isEmpty());
}

// While a part is moved, the gap it leaves closes and the parts make room where it would land.
void TestEditing::movedPartLeavesItsGapClosed()
{
    Project &project = window->project();
    QStringList ids;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s })
        ids << add(project, type, { .line = Line::Cold, .index = index++ });
    QVERIFY(!ids.contains(QString()));
    const QString &strainer = ids[1];
    const QString &meter = ids[2];
    const QString &check = ids[3];
    QWidget *viewport = canvas->viewport();
    const QPoint to = at({ Board::ColdAxis, project.partRect(check).bottom() + 15 });

    pressAndMove(viewport, centreOf(strainer), to);
    const QHash<QString, QRectF> expected
            = project.layoutIfMoved(strainer, { .line = Line::Cold, .index = 3 });
    QVERIFY(!expected.isEmpty());
    for (const QString &id : project.partIds())
        QCOMPARE(item(id)->sceneBoundingRect(), expected[id]);
    QVERIFY(item(meter)->sceneBoundingRect().top() < project.partRect(meter).top());
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"move-closes-gap"_s));
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(nothingLifted());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);

    pressAndMove(viewport, centreOf(strainer), to);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"meter"_s, u"check-valve"_s, u"y-strainer"_s }));
    for (auto it = expected.cbegin(); it != expected.cend(); ++it)
        QCOMPARE(item(it.key())->sceneBoundingRect(), it.value());
}

void TestEditing::hostCarriesItsSidePartWhileMakingRoom()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 1 });
    const QString gauge = add(project, u"gauge-6"_s, { .host = reducer });
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 2 });
    QVERIFY(!reducer.isEmpty() && !gauge.isEmpty() && !meter.isEmpty());
    QWidget *viewport = canvas->viewport();
    const QPoint to = at({ Board::ColdAxis, project.partRect(meter).bottom() + 15 });

    pressAndMove(viewport, centreOf(reducer), to);
    const QHash<QString, QRectF> expected
            = project.layoutIfMoved(reducer, { .line = Line::Cold, .index = 2 });
    QVERIFY(!expected.isEmpty());
    QCOMPARE(item(gauge)->sceneBoundingRect(), expected[gauge]);
    QCOMPARE(item(gauge)->zValue(), PartItem::LiftedZ);
    QVERIFY(item(meter)->sceneBoundingRect().top() < project.partRect(meter).top());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
}

void TestEditing::undoDuringAShiftingMovePutsEverythingBack()
{
    Project &project = window->project();
    const auto lineBottom = [&] {
        const QList<PlacedPart> &parts = project.lineParts(Line::Cold);
        return parts.isEmpty() ? Board::RiserBottom : project.partRect(parts.last().id).bottom();
    };
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s })
        dropPart(canvas, palette, type, at({ Board::ColdAxis, lineBottom() + 60 }));
    QCOMPARE(coldTypes(), (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s }));
    const QString strainer = project.lineParts(Line::Cold)[1].id;
    const QString meter = project.lineParts(Line::Cold)[2].id;
    QWidget *viewport = canvas->viewport();
    const QPoint to = at({ Board::ColdAxis, project.partRect(meter).bottom() + 15 });

    pressAndMove(viewport, centreOf(strainer), to);
    QVERIFY(item(meter)->sceneBoundingRect().top() < project.partRect(meter).top());
    // The undo takes away the meter's placement, which cancels the move.
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(nothingLifted());
    QCOMPARE(coldTypes(), (QStringList{ u"ball-valve"_s, u"y-strainer"_s }));
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
}

void TestEditing::dragOverItsOwnSlotMovesNothing()
{
    Project &project = window->project();
    QStringList ids;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s })
        ids << add(project, type, { .line = Line::Cold, .index = index++ });
    QVERIFY(!ids.contains(QString()));
    const QString &strainer = ids[1];
    QSignalSpy changes(&project, &Project::changed);
    QWidget *viewport = canvas->viewport();
    // Past the start distance, so that the part lifts, and still over its own slot.
    const QPoint to = centreOf(strainer) + QPoint(0, QApplication::startDragDistance() + 5);

    pressAndMove(viewport, centreOf(strainer), to);
    QCOMPARE(item(strainer)->zValue(), PartItem::LiftedZ);
    for (const QString &id : project.partIds())
        QCOMPARE(item(id)->sceneBoundingRect(), project.partRect(id));
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(changes.size(), 0);
}

// The drop would remove the cap of a manifold left without sections, so it hides while the move
// shows where the parts would go.
void TestEditing::movedLastSectionTakesItsCapAlong()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString section = add(project, u"manifold-4"_s, { .line = Line::Cold, .index = 0 });
    const QString cap = add(project, u"manifold-cap"_s, { .line = Line::Cold });
    QVERIFY(!section.isEmpty() && !cap.isEmpty());
    QWidget *viewport = canvas->viewport();
    const QPoint to = at({ Board::HotAxis + 120, 300 });

    pressAndMove(viewport, centreOf(section), to);
    const QHash<QString, QRectF> layout
            = project.layoutIfMoved(section, { .line = Line::Hot, .index = 0 });
    QVERIFY(!layout.isEmpty());
    QVERIFY(!layout.contains(cap));
    QVERIFY(!item(cap)->isVisible());
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"move-takes-cap"_s));

    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(nothingLifted());
    QVERIFY(item(cap)->isVisible());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
}

// The F05a scenario: parts make room while a part is dragged or moved, land where the preview
// showed them, go back when nothing lands, and the hot manifold keeps clear of the controller.
void TestEditing::f05aScenario()
{
    Project &project = window->project();
    QWidget *viewport = canvas->viewport();
    const auto lineBottom = [&] {
        const QList<PlacedPart> &parts = project.lineParts(Line::Cold);
        return parts.isEmpty() ? Board::RiserBottom : project.partRect(parts.last().id).bottom();
    };
    const auto coldId = [&](int index) { return project.lineParts(Line::Cold)[index].id; };

    // 1. The cold line, built by drops.
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"reducer"_s })
        dropPart(canvas, palette, type, at({ Board::ColdAxis, lineBottom() + 60 }));
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"reducer"_s }));
    const QString valve = coldId(0);
    const QString strainer = coldId(1);
    const QString meter = coldId(2);
    const QString reducer = coldId(3);
    dropPart(canvas, palette, u"gauge-6"_s,
             at(project.portPosition(reducer, u"side"_s) + QPointF(40, 0)));
    QVERIFY(project.sidePart(reducer));
    const QString gauge = project.sidePart(reducer)->id;
    dropPart(canvas, palette, u"tee"_s, at({ Board::ColdAxis, lineBottom() + 60 }));
    dropPart(canvas, palette, u"manifold-4"_s, at({ Board::ColdAxis + 120, lineBottom() + 60 }));
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"reducer"_s, u"tee"_s }));
    QCOMPARE(types(project.manifold(Line::Cold)), QStringList{ u"manifold-4"_s });
    const QString tee = coldId(4);
    const QString section = project.manifold(Line::Cold).first().id;
    QCOMPARE(window->undoStack().count(), 7);
    QVERIFY(nothingLifted());
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"scenario-1-built"_s));

    // 2. A check valve held between the meter and the reducer: the parts below make room.
    const QStringList built = project.partIds();
    QSignalSpy changes(&project, &Project::changed);
    const QPoint gap
            = at({ Board::ColdAxis,
                   (project.partRect(meter).bottom() + project.partRect(reducer).top()) / 2 });
    dragPartOver(canvas, palette, u"check-valve"_s, gap);
    const QHash<QString, QRectF> roomMade
            = project.layoutIfAdded(u"check-valve"_s, { .line = Line::Cold, .index = 3 });
    QVERIFY(!roomMade.isEmpty());
    for (const QString &id : { reducer, gauge, tee, section })
        QCOMPARE(item(id)->sceneBoundingRect(), roomMade[id]);
    QVERIFY(item(reducer)->sceneBoundingRect().top() > project.partRect(reducer).top());
    QCOMPARE(project.partIds(), built);
    QCOMPARE(changes.size(), 0);
    QCOMPARE(window->undoStack().count(), 7);
    QHash<QString, QRectF> shown; // every item's rect, the faded copy's under ""
    for (const PartItem *part : partItems())
        shown.insert(part->data(PartItem::IdKey).toString(), part->sceneBoundingRect());
    QCOMPARE(shown.size(), built.size() + 1);
    QCOMPARE(shown[QString()], roomMade[QString()]);
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"scenario-2-making-room"_s));

    // 3. The drop puts every part where the preview showed it.
    dropPart(canvas, palette, u"check-valve"_s, gap);
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s,
                           u"reducer"_s, u"tee"_s }));
    const QString check = coldId(3);
    QCOMPARE(item(check)->sceneBoundingRect(), shown[QString()]);
    for (const QString &id : built)
        QCOMPARE(item(id)->sceneBoundingRect(), shown[id]);
    QVERIFY(nothingLifted());
    QCOMPARE(window->undoStack().count(), 8);
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"scenario-3-dropped"_s));

    // 4. A meter dragged over a gap, then off the board and away: everything goes back.
    const QStringList dropped = project.partIds();
    changes.clear();
    dragPartOver(canvas, palette, u"meter"_s,
                 at({ Board::ColdAxis,
                      (project.partRect(valve).bottom() + project.partRect(strainer).top()) / 2 }));
    QVERIFY(item(strainer)->sceneBoundingRect().top() > project.partRect(strainer).top());
    moveDrag(canvas, at({ Board::ColdAxis, Board::FloorY }));
    for (const QString &id : dropped)
        QCOMPARE(item(id)->sceneBoundingRect(), project.partRect(id));
    leaveDrag(canvas);
    QVERIFY(nothingLifted());
    QCOMPARE(project.partIds(), dropped);
    QCOMPARE(changes.size(), 0);
    QCOMPARE(window->undoStack().count(), 8);

    // 5. The meter lifted and held over the empty hot line: the cold line closes up; Esc puts it
    // back.
    const QPoint overHot = at({ Board::HotAxis, 300 });
    pressAndMove(viewport, centreOf(meter), overHot);
    const QHash<QString, QRectF> closedUp
            = project.layoutIfMoved(meter, { .line = Line::Hot, .index = 0 });
    QVERIFY(!closedUp.isEmpty());
    for (const QString &id : { check, reducer, gauge, tee, section })
        QCOMPARE(item(id)->sceneBoundingRect(), closedUp[id]);
    QVERIFY(item(reducer)->sceneBoundingRect().top() < project.partRect(reducer).top());
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"scenario-4-cold-closes-up"_s));
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(nothingLifted());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, overHot);
    QCOMPARE(project.partIds(), dropped);
    QCOMPARE(changes.size(), 0);
    QCOMPARE(window->undoStack().count(), 8);

    // 6. Two sections and a cap on the empty hot line, and the controller: nothing overlaps, and
    // the hot manifold hangs a joint gap below the controller.
    dropPart(canvas, palette, u"manifold-4"_s, at({ Board::HotAxis + 120, 300 }));
    QCOMPARE(project.manifold(Line::Hot).size(), 1);
    dropPart(canvas, palette, u"manifold-3"_s,
             at(project.rectIfPlaced(u"manifold-3"_s, { .line = Line::Hot, .index = 1 }).center()));
    dropPart(canvas, palette, u"manifold-cap"_s,
             at(project.rectIfPlaced(u"manifold-cap"_s, { .line = Line::Hot }).center()));
    dropPart(canvas, palette, u"leak-controller"_s, at({ 400, 600 }));
    QCOMPARE(types(project.manifold(Line::Hot)), (QStringList{ u"manifold-4"_s, u"manifold-3"_s }));
    QVERIFY(project.manifoldEnd(Line::Hot));
    QVERIFY(project.controller());
    QCOMPARE(window->undoStack().count(), 12);
    const QStringList ids = project.partIds();
    for (int i = 0; i < ids.size(); ++i) {
        for (int j = i + 1; j < ids.size(); ++j)
            QVERIFY2(!project.partRect(ids[i]).intersects(project.partRect(ids[j])),
                     qPrintable(project.designation(ids[i]) + u" overlaps "_s
                                + project.designation(ids[j])));
    }
    QStringList hotManifold{ project.manifoldEnd(Line::Hot)->id };
    for (const PlacedPart &part : project.manifold(Line::Hot))
        hotManifold << part.id;
    const double controllerBottom = project.partRect(project.controller()->id).bottom();
    for (const QString &id : hotManifold)
        QVERIFY(project.partRect(id).top() >= controllerBottom + Board::JointGap);
    QVERIFY(nothingLifted());
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"scenario-5-hot-manifold-clear"_s));
}

QTEST_MAIN(TestEditing)
#include "tst_editing.moc"
