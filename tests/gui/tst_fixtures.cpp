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
#include <QGraphicsView>
#include <QMenu>
#include <QMouseEvent>
#include <QStatusBar>
#include <QTest>
#include <QUndoStack>

#include <memory>

using namespace Qt::StringLiterals;

namespace {
QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

QString addFixture(Project &project, const QString &type, double x)
{
    return project.addFixture({ {}, type, x });
}

// A left press at from and five held moves ending at to, without the release.
void pressAndMove(QWidget *viewport, QPoint from, QPoint to)
{
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    constexpr int moves = 5;
    for (int i = 1; i <= moves; ++i) {
        const QPoint pos = from + (to - from) * i / moves;
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    }
}
} // namespace

class TestFixtures : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void droppingAFixtureStandsItOnTheFloor();
    void thePreviewShowsWhereItStands();
    void aRefusedDropSaysWhy();
    void movingAFixtureAlongTheFloor();
    void selectingAndDeletingAFixture();
    void fitIncludesTheFixtures();
    void aPartDragKeepsTheFixturesShown();

private:
    [[nodiscard]] QPoint at(QPointF scenePos) const; // the viewport point over the scene point
    [[nodiscard]] QString message() const;
    [[nodiscard]] QList<PartItem *> previews() const; // the part items with an empty id
    [[nodiscard]] PartItem *item(const QString &id) const;

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QPoint TestFixtures::at(QPointF scenePos) const
{
    return viewportPoint(canvas, scenePos);
}

QString TestFixtures::message() const
{
    return window->statusBar()->currentMessage();
}

QList<PartItem *> TestFixtures::previews() const
{
    QList<PartItem *> result;
    for (QGraphicsItem *each : scene->items()) {
        auto *part = dynamic_cast<PartItem *>(each);
        if (part && part->data(PartItem::IdKey).toString().isEmpty())
            result << part;
    }
    return result;
}

PartItem *TestFixtures::item(const QString &id) const
{
    return dynamic_cast<PartItem *>(sceneItem(scene, id));
}

void TestFixtures::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestFixtures::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = window->findChild<PaletteWidget *>(u"paletteTree"_s);
    QVERIFY(palette);
}

void TestFixtures::cleanup()
{
    window.reset();
}

// Dropped over the board, a fixture lands on the floor under the cursor.
void TestFixtures::droppingAFixtureStandsItOnTheFloor()
{
    Project &project = window->project();
    dropPart(canvas, palette, u"washing-machine"_s, at({ 400, 600 }));
    QCOMPARE(project.fixtures().size(), 1);
    const PlacedFixture machine = project.fixtures().first();
    QCOMPARE(machine.type, u"washing-machine"_s);
    QVERIFY2(qAbs(machine.x - 345) <= 1, qPrintable(QString::number(machine.x)));
    QCOMPARE(project.fixtureRect(machine.id).bottom(), Board::FloorY);
    QCOMPARE(window->undoStack().count(), 1);
    QVERIFY(previews().isEmpty());
    QVERIFY(item(machine.id));
    QCOMPARE(item(machine.id)->sceneBoundingRect(), project.fixtureRect(machine.id));

    // Past the floor's ends it is kept on the floor.
    QCOMPARE(scene->fixtureXAt(u"washing-machine"_s, { 1600, 1150 }), Board::FloorRight - 110);
    QCOMPARE(scene->fixtureXAt(u"washing-machine"_s, { -600, 0 }), Board::FloorLeft);
}

void TestFixtures::thePreviewShowsWhereItStands()
{
    Project &project = window->project();
    const QString machine = addFixture(project, u"washing-machine"_s, 600);
    QVERIFY(!machine.isEmpty());

    const QPoint pos = at({ 300, 600 });
    dragPartOver(canvas, palette, u"dishwasher"_s, pos);
    QCOMPARE(previews().size(), 1);
    PartItem *preview = previews().first();
    QVERIFY(preview->isVisible());
    const double x = scene->fixtureXAt(u"dishwasher"_s, canvas->mapToScene(pos));
    QCOMPARE(preview->sceneBoundingRect(), project.fixtureRectIfPlaced(u"dishwasher"_s, x));
    QVERIFY(!preview->isRefused());
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"fixtures-dragged"_s));

    moveDrag(canvas, at(project.fixtureRect(machine).center()));
    QCOMPARE(previews().size(), 1);
    QVERIFY(previews().first()->isVisible());
    QVERIFY(previews().first()->isRefused());

    leaveDrag(canvas);
    QVERIFY(previews().isEmpty());
    QCOMPARE(project.fixtures().size(), 1);
    QCOMPARE(window->undoStack().count(), 0);
}

void TestFixtures::aRefusedDropSaysWhy()
{
    Project &project = window->project();
    const QString machine = addFixture(project, u"washing-machine"_s, 600);
    QVERIFY(!machine.isEmpty());

    dropPart(canvas, palette, u"dishwasher"_s, at(project.fixtureRect(machine).center()));
    QCOMPARE(project.fixtures().size(), 1);
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(previews().isEmpty());
    QCOMPARE(message(), u"Something already stands there on the floor."_s);
}

void TestFixtures::movingAFixtureAlongTheFloor()
{
    Project &project = window->project();
    const QString machine = addFixture(project, u"washing-machine"_s, 200);
    const QString dishwasher = addFixture(project, u"dishwasher"_s, 700);
    QVERIFY(!machine.isEmpty() && !dishwasher.isEmpty());
    QWidget *viewport = canvas->viewport();

    // The press lands on the pixel nearest the centre, and the release 200 units right of that,
    // so that only the release's rounding counts.
    const QPoint press = at(project.fixtureRect(machine).center());
    mouseDrag(viewport, press, at(canvas->mapToScene(press) + QPointF(200, 0)));
    QVERIFY2(qAbs(project.fixture(machine)->x - 400) <= 1,
             qPrintable(QString::number(project.fixture(machine)->x)));
    QCOMPARE(window->undoStack().count(), 1);
    QCOMPARE(item(machine)->sceneBoundingRect(), project.fixtureRect(machine));

    // Onto the other fixture: refused with the hint.
    const double before = project.fixture(machine)->x;
    const QPointF from = project.fixtureRect(machine).center();
    mouseDrag(viewport, at(from), at(project.fixtureRect(dishwasher).center()));
    QCOMPARE(project.fixture(machine)->x, before);
    QCOMPARE(window->undoStack().count(), 1);
    QCOMPARE(message(), u"Something already stands there on the floor."_s);
    QCOMPARE(item(machine)->sceneBoundingRect(), project.fixtureRect(machine));

    // Lifted, it shows on the floor even with the cursor above it; Esc puts it back.
    const QPoint to = at(from + QPointF(150, -300));
    pressAndMove(viewport, at(from), to);
    QCOMPARE(item(machine)->zValue(), PartItem::LiftedZ);
    QVERIFY(item(machine)->sceneBoundingRect() != project.fixtureRect(machine));
    QCOMPARE(item(machine)->sceneBoundingRect().bottom(), Board::FloorY);
    QTest::keyClick(canvas, Qt::Key_Escape);
    QCOMPARE(item(machine)->sceneBoundingRect(), project.fixtureRect(machine));
    QCOMPARE(item(machine)->zValue(), PartItem::PlacedZ);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
    QCOMPARE(project.fixture(machine)->x, before);
    QCOMPARE(window->undoStack().count(), 1);
}

void TestFixtures::selectingAndDeletingAFixture()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString section = add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    QVERIFY(!section.isEmpty());
    const QString mixer = addFixture(project, u"kitchen-mixer"_s, 100);
    QVERIFY(!mixer.isEmpty());
    const QString pipe = project.addPipe(
            { {}, { section, u"outlet-1"_s }, { mixer, u"cold"_s }, u"ppr-20"_s, 8 });
    QVERIFY(!pipe.isEmpty());
    auto *flip = window->findChild<QAction *>(u"flipAction"_s);
    auto *del = window->findChild<QAction *>(u"deleteAction"_s);
    QVERIFY(flip && del);

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.fixtureRect(mixer).center()));
    QCOMPARE(scene->selectedPartId(), mixer);
    QVERIFY(!flip->isEnabled());
    QVERIFY(del->isEnabled());
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.fixture(mixer));
    QVERIFY(!project.pipe(pipe));
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(!item(mixer));

    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(project.fixture(mixer));
    QVERIFY(project.pipe(pipe));
    QVERIFY(item(mixer));
    QCOMPARE(item(mixer)->sceneBoundingRect(), project.fixtureRect(mixer));

    // The right-click menu's Delete, with Flip disabled there.
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {},
                      at(project.fixtureRect(mixer).center()));
    auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    QCOMPARE(scene->selectedPartId(), mixer);
    QVERIFY(!flip->isEnabled());
    QVERIFY(del->isEnabled());
    clickMenuItem(menu, del);
    QVERIFY(!project.fixture(mixer));
    QVERIFY(!project.pipe(pipe));
    QTRY_VERIFY(!menu->isVisible());
}

void TestFixtures::fitIncludesTheFixtures()
{
    Project &project = window->project();
    QVERIFY(!addFixture(project, u"kitchen-mixer"_s, 100).isEmpty());
    QVERIFY(!addFixture(project, u"washing-machine"_s, 800).isEmpty());
    const QRectF board(0, 0, Board::Width, Board::FloorBandBottom);
    QCOMPARE(scene->boardRect(), board);

    // On the overhang beside the board, they widen the frame.
    const QString right = addFixture(project, u"dishwasher"_s, 1300);
    const QString left = addFixture(project, u"bath-mixer"_s, -280);
    QVERIFY(!right.isEmpty() && !left.isEmpty());
    QVERIFY(scene->boardRect().contains(project.fixtureRect(right)));
    QVERIFY(scene->boardRect().contains(project.fixtureRect(left)));
    QVERIFY(scene->boardRect().contains(board));
    QTest::keyClick(window.get(), Qt::Key_0, Qt::ControlModifier);
    QVERIFY(fullyVisible(canvas, project.fixtureRect(right)));
    QVERIFY(fullyVisible(canvas, project.fixtureRect(left)));
    QVERIFY(fullyVisible(canvas, board));
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"fixtures-placed"_s));
}

// The fixtures don't make room for parts: they stay where they stand.
void TestFixtures::aPartDragKeepsTheFixturesShown()
{
    Project &project = window->project();
    const QStringList ids{ addFixture(project, u"kitchen-mixer"_s, 100),
                           addFixture(project, u"toilet-cistern"_s, 400) };
    QVERIFY(!ids.contains(QString()));

    dragPartOver(canvas, palette, u"ball-valve"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(previews().size(), 1);
    for (const QString &id : ids) {
        PartItem *fixture = item(id);
        QVERIFY(fixture);
        QVERIFY(fixture->isVisible());
        QCOMPARE(fixture->sceneBoundingRect(), project.fixtureRect(id));
    }
    leaveDrag(canvas);
}

QTEST_MAIN(TestFixtures)
#include "tst_fixtures.moc"
