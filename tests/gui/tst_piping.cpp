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
#include <QSignalSpy>
#include <QTest>
#include <QUndoStack>

#include <memory>

using namespace Qt::StringLiterals;

namespace {
QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// The tutorial's cold line; the hot one has a single section.
void addLine(Project &project, Line line, int sections)
{
    QString reducer, tee;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s }) {
        const QString id = addPart(project, type, { .line = line, .index = index++ });
        if (type == u"reducer"_s)
            reducer = id;
        if (type == u"tee"_s)
            tee = id;
    }
    addPart(project, u"gauge-10"_s, { .host = reducer });
    addPart(project, u"arrestor"_s, { .host = tee });
    for (int i = 0; i < sections; ++i)
        addPart(project, u"manifold-3"_s, { .line = line, .index = i });
    addPart(project, u"manifold-cap"_s, { .line = line });
}

// The tutorial's unit with its six fixtures and nine pipes.
void ordinaryUnit(Project &project)
{
    addLine(project, Line::Cold, 2);
    addLine(project, Line::Hot, 1);
    addPart(project, u"leak-controller"_s, {});
    addPart(project, u"floor-sensor"_s, { .x = 900 });
    const QList<std::pair<QString, double>> fixtures
            = { { u"kitchen-mixer"_s, 20 },    { u"washbasin-mixer"_s, 160 },
                { u"bath-mixer"_s, 300 },      { u"toilet-cistern"_s, 480 },
                { u"washing-machine"_s, 610 }, { u"dishwasher"_s, 750 } };
    QStringList ids;
    for (const auto &[type, x] : fixtures)
        ids << project.addFixture({ {}, type, x });
    QList<PortRef> cold, hot;
    for (const PortRef &outlet : project.outlets())
        (project.spot(outlet.id)->line == Line::Cold ? cold : hot).append(outlet);
    qsizetype nextCold = 0, nextHot = 0;
    for (qsizetype i = 0; i < ids.size(); ++i) {
        project.addPipe({ {}, cold[nextCold++], { ids[i], u"cold"_s }, u"ppr-20"_s, 8 });
        if (i < 3)
            project.addPipe({ {}, hot[nextHot++], { ids[i], u"hot"_s }, u"ppr-20"_s, 8 });
    }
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

// The middle of the route's longest segment.
QPointF middleOfLongest(const QList<QPointF> &route)
{
    QLineF best;
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QLineF segment(route[i - 1], route[i]);
        if (segment.length() > best.length())
            best = segment;
    }
    return best.center();
}
} // namespace

class TestPiping : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void pipesAreDrawnOnTheirRoutes();
    void clickingAPipeSelectsIt();
    void deletingAPipe();
    void pipesHideWhileDragging();
    void pipesFollowAMovedFixture();
    void selectedPipeThatEndsIsCleared();
    void screenshots();

private:
    [[nodiscard]] QPoint at(QPointF scenePos) const { return viewportPoint(canvas, scenePos); }
    [[nodiscard]] PipeItem *pipeItem(const QString &id) const
    {
        return dynamic_cast<PipeItem *>(sceneItem(scene, id));
    }
    [[nodiscard]] QList<PipeItem *> pipeItems() const;
    void clickPipe(const QString &id, Qt::MouseButton button = Qt::LeftButton);

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QList<PipeItem *> TestPiping::pipeItems() const
{
    QList<PipeItem *> result;
    for (QGraphicsItem *each : scene->items()) {
        if (auto *pipe = dynamic_cast<PipeItem *>(each))
            result << pipe;
    }
    return result;
}

void TestPiping::clickPipe(const QString &id, Qt::MouseButton button)
{
    const QPointF point = middleOfLongest(window->project().pipeRoutes().value(id));
    QTest::mouseClick(canvas->viewport(), button, {}, at(point));
}

void TestPiping::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPiping::init()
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
    ordinaryUnit(window->project());
}

void TestPiping::cleanup()
{
    window.reset();
}

void TestPiping::pipesAreDrawnOnTheirRoutes()
{
    const Project &project = window->project();
    QCOMPARE(project.pipes().size(), 9);
    QCOMPARE(pipeItems().size(), 9);
    const auto routes = project.pipeRoutes();
    for (const Pipe &pipe : project.pipes()) {
        PipeItem *item = pipeItem(pipe.id);
        QVERIFY(item);
        QCOMPARE(item->route(), routes.value(pipe.id));
        QCOMPARE(item->line(), project.pipeLine(pipe.id));
        QCOMPARE(item->zValue(), PipeItem::PipeZ);
    }
    // The cold line's pipes are blue, the hot one's red.
    QCOMPARE(pipeItem(project.pipes().first().id)->line(), Line::Cold);
    QCOMPARE(pipeItem(project.pipes()[1].id)->line(), Line::Hot);
}

void TestPiping::clickingAPipeSelectsIt()
{
    const Project &project = window->project();
    const QString pipe = project.pipes()[1].id;
    const QString part = project.partIds().first();
    QStringList log;
    connect(scene, &EditorScene::selectionChangedTo, this,
            [&log](const QString &id) { log << u"part:"_s + id; });
    connect(scene, &EditorScene::pipeSelectionChangedTo, this,
            [&log](const QString &id) { log << u"pipe:"_s + id; });

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(project.partRect(part).center()));
    QCOMPARE(scene->selectedPartId(), part);
    log.clear();

    clickPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(pipeItem(pipe)->isSelectedLook());
    QCOMPARE(log, QStringList({ u"part:"_s, u"pipe:"_s + pipe }));

    log.clear();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(project.partRect(part).center()));
    QCOMPARE(scene->selectedPartId(), part);
    QCOMPARE(scene->selectedPipeId(), QString());
    QVERIFY(!pipeItem(pipe)->isSelectedLook());
    QCOMPARE(log, QStringList({ u"pipe:"_s, u"part:"_s + part }));

    // A click on the empty board clears a pipe; an unknown id is ignored.
    clickPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    scene->selectPipe(u"nope"_s);
    QCOMPARE(scene->selectedPipeId(), pipe);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at({ 1100, 150 }));
    QCOMPARE(scene->selectedPipeId(), QString());
}

void TestPiping::deletingAPipe()
{
    Project &project = window->project();
    auto *flip = window->findChild<QAction *>(u"flipAction"_s);
    auto *del = window->findChild<QAction *>(u"deleteAction"_s);
    QVERIFY(flip && del);
    const QString pipe = project.pipes()[2].id;

    clickPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    QVERIFY(del->isEnabled());
    QVERIFY(!flip->isEnabled());
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.pipe(pipe));
    QCOMPARE(project.pipes().size(), 8);
    QCOMPARE(scene->selectedPipeId(), QString());
    QVERIFY(!pipeItem(pipe));
    QVERIFY(!del->isEnabled());

    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(project.pipe(pipe));
    QVERIFY(pipeItem(pipe));

    clickPipe(pipe, Qt::RightButton);
    auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    QCOMPARE(scene->selectedPipeId(), pipe);
    QVERIFY(del->isEnabled());
    QVERIFY(!flip->isEnabled());
    clickMenuItem(menu, del);
    QVERIFY(!project.pipe(pipe));
    QTRY_VERIFY(!menu->isVisible());
}

void TestPiping::pipesHideWhileDragging()
{
    Project &project = window->project();
    const auto allHidden = [this](bool hidden) {
        for (const PipeItem *item : pipeItems()) {
            if (item->isVisible() == hidden)
                return false;
        }
        return true;
    };
    QCOMPARE(pipeItems().size(), 9);
    QVERIFY(allHidden(false));

    dragPartOver(canvas, palette, u"ball-valve"_s, at({ Board::ColdAxis, 300 }));
    QVERIFY(allHidden(true));
    leaveDrag(canvas);
    QVERIFY(allHidden(false));

    const QString fixture = project.fixtures().last().id;
    const QPoint from = at(project.fixtureRect(fixture).center());
    pressAndMove(canvas->viewport(), from, from + QPoint(-30, -40));
    QVERIFY(allHidden(true));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, {}, from + QPoint(-30, -40));
    QVERIFY(allHidden(false));
}

void TestPiping::pipesFollowAMovedFixture()
{
    Project &project = window->project();
    const QString dishwasher = project.fixtures().last().id; // the dishwasher
    const QString pipe = project.pipeOn({ dishwasher, u"cold"_s })->id;
    QVERIFY(pipeItem(pipe));
    const QPointF before = pipeItem(pipe)->route().last();

    const QPoint press = at(project.fixtureRect(dishwasher).center());
    mouseDrag(canvas->viewport(), press, press + QPoint(190, 0));
    QVERIFY(project.fixture(dishwasher)->x != 750);
    const QPointF inlet = project.portPosition(dishwasher, u"cold"_s);
    QVERIFY(inlet != before);
    QCOMPARE(pipeItem(pipe)->route().last(), inlet);
    QCOMPARE(pipeItem(pipe)->route(), project.pipeRoutes().value(pipe));
}

void TestPiping::selectedPipeThatEndsIsCleared()
{
    Project &project = window->project();
    const QString fixture = project.fixtures()[3].id;
    const QString pipe = project.pipeOn({ fixture, u"cold"_s })->id;
    QStringList log;
    connect(scene, &EditorScene::pipeSelectionChangedTo, this,
            [&log](const QString &id) { log << id; });
    scene->selectPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    log.clear();

    QVERIFY(project.removeFixture(fixture));
    QCOMPARE(scene->selectedPipeId(), QString());
    QCOMPARE(log, QStringList({ QString() }));
}

void TestPiping::screenshots()
{
    QTest::keyClick(window.get(), Qt::Key_0, Qt::ControlModifier);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"pipes-dark"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"pipes-light"_s));
    Theme::apply(Theme::Mode::Dark);
    QCoreApplication::processEvents();
}

QTEST_MAIN(TestPiping)
#include "tst_piping.moc"
