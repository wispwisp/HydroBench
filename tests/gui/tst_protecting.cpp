// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/conditiontext.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QImage>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <QSvgRenderer>
#include <QTest>
#include <QToolBar>

#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
void chooseLanguage(MainWindow &window, const QString &code)
{
    auto *menu = window.findChild<QMenu *>(u"languageMenu"_s);
    clickMenuBarItem(window, menu);
    clickMenuItem(menu, window.findChild<QAction *>("languageAction_" + code));
}

void chooseTheme(MainWindow &window, const QString &mode)
{
    auto *settingsMenu = window.findChild<QMenu *>(u"settingsMenu"_s);
    auto *themeMenu = window.findChild<QMenu *>(u"themeMenu"_s);
    clickMenuBarItem(window, settingsMenu);
    openSubmenu(settingsMenu, themeMenu);
    clickMenuItem(themeMenu, window.findChild<QAction *>("themeAction_" + mode));
}

// Clicks Pause on the simulation toolbar, so that only the test's own steps move time; false if
// time still runs.
bool pause(MainWindow &window)
{
    auto *bar = window.findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *action = window.findChild<QAction *>(u"pauseAction"_s);
    if (!bar || !action)
        return false;
    QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
    return action->isChecked();
}

constexpr int kPixelsPerMm = 10;

// The box of the item's scene, drawn at kPixelsPerMm on transparency.
QImage draw(QGraphicsItem &item, const QRectF &box)
{
    QGraphicsScene scene;
    scene.addItem(&item);
    QImage image((box.size() * kPixelsPerMm).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, QRectF(image.rect()), box);
    painter.end();
    scene.removeItem(&item);
    return image;
}

// The part alone, at the origin.
QImage draw(PartItem &item)
{
    return draw(item, item.boundingRect());
}

// The pixel at the scene point, in an image of the box.
QColor pixelAt(const QImage &image, const QRectF &box, QPointF mm)
{
    return image.pixelColor(((mm - box.topLeft()) * kPixelsPerMm).toPoint());
}

QRectF mappedBounds(QSvgRenderer &renderer, const QString &id)
{
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}

// Within a few levels of the colour, opaque.
bool near(const QColor &color, const QColor &expected)
{
    constexpr int levels = 3;
    return color.alpha() == 255 && std::abs(color.red() - expected.red()) <= levels
            && std::abs(color.green() - expected.green()) <= levels
            && std::abs(color.blue() - expected.blue()) <= levels;
}

const QColor kAlarmRed(0xE0, 0x40, 0x40);

// The item paints some pixel in kAlarmRed, the leaks' red; painted on its own, so it stays in its
// scene.
bool paintsRed(QGraphicsItem &item)
{
    const QRectF box = item.boundingRect();
    QImage image((box.size() * kPixelsPerMm).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.scale(kPixelsPerMm, kPixelsPerMm);
    painter.translate(-box.topLeft());
    const QStyleOptionGraphicsItem option;
    item.paint(&painter, &option, nullptr);
    painter.end();
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (near(image.pixelColor(x, y), kAlarmRed))
                return true;
        }
    }
    return false;
}

QString add(Project &project, const QString &type, Line line, int index)
{
    return project.addPart(partFromType(*project.catalog().part(type)),
                           { .line = line, .index = index });
}

QString addAt(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

constexpr double ColdX = 130; // mm, the cold axis: where the cold riser joint's water lands

// Two closed ball valves on the line, the riser joint sealed with a gasket on its thread, so it
// seeps with every valve closed.
void riserSeep(Project &project, Line line = Line::Cold)
{
    const QString first = add(project, u"ball-valve"_s, line, 0);
    add(project, u"ball-valve"_s, line, 1);
    project.setJointChoice(riserId(line) + u'|' + first, { FittingWay::Plain, { u"gasket"_s } });
}

// The joint leak at the cold riser that riserSeep() makes; a default Leak if none.
Leak riserLeak(const Simulation &simulation)
{
    for (const Leak &leak : simulation.leaks()) {
        if (leak.kind == LeakKind::Joint && leak.id.startsWith(riserId(Line::Cold)))
            return leak;
    }
    return {};
}

// A floor sensor whose picture is centred on x; it is 70 mm wide.
QString addSensorAround(Project &project, double x)
{
    return addAt(project, u"floor-sensor"_s, { .x = x - 35 });
}

QString addController(Project &project)
{
    return addAt(project, u"leak-controller"_s, {});
}

// On each line a ball valve, a motorized valve and a manifold-2 with a cap; the cold riser joint
// sealed with a gasket on its thread; a controller and a sensor in the riser's water. Returns the
// cold ball valve.
QString guardedUnit(Project &project)
{
    QString coldValve;
    for (const Line line : { Line::Cold, Line::Hot }) {
        const QString valve = add(project, u"ball-valve"_s, line, 0);
        add(project, u"motorized-valve"_s, line, 1);
        addAt(project, u"manifold-2"_s, { .line = line, .index = 0 });
        addAt(project, u"manifold-cap"_s, { .line = line });
        if (line == Line::Cold)
            coldValve = valve;
    }
    project.setJointChoice(riserId(Line::Cold) + u'|' + coldValve,
                           { FittingWay::Plain, { u"gasket"_s } });
    addController(project);
    addSensorAround(project, ColdX);
    return coldValve;
}

// A cold ball valve and a manifold-2 with a cap, a washing machine piped from outlet 1, the valve
// and the outlet open. Returns the machine.
QString machineUnit(Project &project, Simulation &simulation)
{
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { section, u"outlet-1"_s }, { machine, u"cold"_s }, u"ppr-20"_s, 8 });
    simulation.setOpen(valve, 0, true);
    simulation.setOpen(section, 1, true);
    return machine;
}

enum Setup : std::uint8_t {
    GasketOnThread,
    WindingOnNut,
    BurstHose,
    Drip,
    Damage,
    WetSensor,
    Alarm,
    ValvesShut,
    RiserJoint,
    ShutWithoutMotorized
};

// Builds the setup on the project and returns the kind of the condition it names.
Condition::Kind build(Setup setup, Project &project, Simulation &simulation)
{
    switch (setup) {
    case GasketOnThread:
    case WindingOnNut: {
        // A ball valve with the next part on its outlet: straight in with one seal, or through a
        // union with a seal at its nut and one at its thread.
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString second = setup == GasketOnThread
                ? add(project, u"ball-valve"_s, Line::Cold, 1)
                : add(project, u"motorized-valve"_s, Line::Cold, 1);
        project.setJointChoice(
                first + u'|' + second,
                setup == GasketOnThread
                        ? JointChoice{ FittingWay::Plain, { u"gasket"_s } }
                        : JointChoice{ FittingWay::Union, { u"flax-paste"_s, u"flax-paste"_s } });
        simulation.setOpen(first, 0, true);
        return Condition::Kind::Leak;
    }
    case BurstHose:
    case Drip:
        simulation.setFault(machineUnit(project, simulation),
                            setup == BurstHose ? FixtureFault::BurstHose : FixtureFault::Drip);
        return Condition::Kind::Leak;
    case Damage: {
        // A check valve, rated 10 bar, between two ball valves; the second stays closed.
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        add(project, u"check-valve"_s, Line::Cold, 1);
        add(project, u"ball-valve"_s, Line::Cold, 2);
        simulation.setRiserPressure(Line::Cold, 12);
        simulation.setOpen(first, 0, true);
        return Condition::Kind::Leak;
    }
    case WetSensor:
        riserSeep(project);
        addSensorAround(project, ColdX);
        simulation.step(1);
        return Condition::Kind::WetSensor;
    case Alarm:
        riserSeep(project);
        addController(project);
        addSensorAround(project, ColdX);
        simulation.step(1);
        return Condition::Kind::Alarm;
    case ValvesShut:
        simulation.setOpen(guardedUnit(project), 0, true);
        simulation.step(11); // past the drive time
        return Condition::Kind::ValvesShut;
    case RiserJoint:
        riserSeep(project);
        return Condition::Kind::Leak;
    case ShutWithoutMotorized:
        riserSeep(project);
        addController(project);
        addSensorAround(project, ColdX);
        simulation.step(11);
        return Condition::Kind::ValvesShut;
    }
    return Condition::Kind::Leak;
}

std::optional<Condition> firstOf(const QList<Condition> &conditions, Condition::Kind kind)
{
    for (const Condition &condition : conditions) {
        if (condition.kind == kind)
            return condition;
    }
    return std::nullopt;
}
} // namespace

class TestProtecting : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void wetSensorDrawsWater();
    void alarmLightsTheLight();
    void dropsHangBelowThePoint();
    void puddleSpansItsStretch();
    void conditionTexts_data();
    void conditionTexts();
    void hintTexts();
    void nothingReopenedWithoutAMotorizedValve();
    void conditionTextsFollowLanguage();
    void pictures();
    void leaksShowTheirFlowAndDrops();
    void poursKeepTheirLabels();
    void floorShowsStretchesAndLitres_data();
    void floorShowsStretchesAndLitres();
    void litresKeepClearOfFixtureReadings();
    void wetSensorAndAlarmFollowTheSimulation();
    void dropsHideWhileAPartIsMoved();
    void dropsStayAboveARestoredPart();
    void boardWithLeaks();

private:
    [[nodiscard]] QGraphicsScene *scene() const;
    [[nodiscard]] PartItem *partItem(const QString &id) const;

    std::unique_ptr<MainWindow> window;
};

void TestProtecting::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestProtecting::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
}

void TestProtecting::cleanup()
{
    window.reset();
}

QGraphicsScene *TestProtecting::scene() const
{
    return window->findChild<CanvasView *>(u"canvasView"_s)->scene();
}

PartItem *TestProtecting::partItem(const QString &id) const
{
    return static_cast<PartItem *>(sceneItem(scene(), id));
}

void TestProtecting::wetSensorDrawsWater()
{
    PartItem item(partPicturePath(u"floor-sensor.svg"_s), u"s"_s);
    QVERIFY(!item.isWet());
    const QImage dry = draw(item);
    item.setWet(true);
    QVERIFY(item.isWet());
    const QImage wet = draw(item);
    const int half = dry.height() / 2;
    const QRect upper(0, 0, dry.width(), half);
    const QRect lower(0, half, dry.width(), dry.height() - half);
    QCOMPARE(wet.copy(upper), dry.copy(upper));
    QVERIFY(wet.copy(lower) != dry.copy(lower));

    item.setWet(false);
    QVERIFY(!item.isWet());
    QCOMPARE(draw(item), dry);
}

void TestProtecting::alarmLightsTheLight()
{
    const QString path = partPicturePath(u"leak-controller.svg"_s);
    QSvgRenderer &renderer = svgRenderer(path);
    QVERIFY(renderer.elementExists(u"light"_s));
    const QPointF centre = mappedBounds(renderer, u"light"_s).center();
    PartItem item(path, u"c"_s);
    const QRectF box = item.boundingRect();
    QVERIFY(!item.alarm());
    QVERIFY(!near(pixelAt(draw(item), box, centre), kAlarmRed));

    item.setAlarm(true);
    QVERIFY(item.alarm());
    const QColor lit = pixelAt(draw(item), box, centre);
    QVERIFY2(near(lit, kAlarmRed), qPrintable(lit.name(QColor::HexArgb)));

    item.setAlarm(false);
    QVERIFY(!item.alarm());
    QVERIFY(!near(pixelAt(draw(item), box, centre), kAlarmRed));
}

void TestProtecting::dropsHangBelowThePoint()
{
    constexpr qreal first = 6; // mm, from the point to the first drop's top
    constexpr qreal height = 6;
    const QPointF point(130, 400);
    DropsItem drops(point);
    QCOMPARE(drops.point(), point);
    const QRectF box = drops.boundingRect();
    QCOMPARE(box.top(), point.y() + first);
    QCOMPARE(box.bottom(),
             point.y() + first + (DropsItem::Count - 1) * DropsItem::Spacing + height);
    QCOMPARE(box.center().x(), point.x());

    // Each drop is water, with nothing between them.
    const QImage image = draw(drops, box);
    const QColor water = Theme::coldWaterColor();
    for (int n = 0; n < DropsItem::Count; ++n) {
        const qreal top = box.top() + n * DropsItem::Spacing;
        QVERIFY(near(pixelAt(image, box, { point.x(), top + 4 }), water));
        if (n + 1 < DropsItem::Count)
            QCOMPARE(pixelAt(image, box, { point.x(), top + 9 }).alpha(), 0);
    }

    drops.setPoint({ 300, 500 });
    QCOMPARE(drops.point(), QPointF(300, 500));
    QCOMPARE(drops.boundingRect().top(), 500 + first);
    QCOMPARE(drops.boundingRect().center().x(), 300.0);
}

void TestProtecting::puddleSpansItsStretch()
{
    PuddleItem puddle;
    puddle.setSpan(100, 400);
    QCOMPARE(puddle.left(), 100.0);
    QCOMPARE(puddle.right(), 400.0);
    const QRectF box = puddle.boundingRect();
    QCOMPARE(box.left(), 100.0);
    QCOMPARE(box.right(), 400.0);
    QCOMPARE(box.top(), Board::FloorY - 12);
    QCOMPARE(box.bottom(), Board::FloorY + 4);

    // The strip is water at alpha 160 from FloorY − Height to FloorY, and nothing above it.
    const QImage image = draw(puddle, box);
    const QColor strip = pixelAt(image, box, { 250, Board::FloorY - PuddleItem::Height / 2 });
    QVERIFY2(std::abs(strip.alpha() - 160) <= 1, qPrintable(strip.name(QColor::HexArgb)));
    QCOMPARE(pixelAt(image, box, { 250, Board::FloorY - PuddleItem::Height - 2 }).alpha(), 0);
}

void TestProtecting::conditionTexts_data()
{
    QTest::addColumn<int>("setup");
    QTest::addColumn<QString>("expected");
    QTest::newRow("gasket on a thread")
            << int(GasketOnThread) << u"Joint BV1 – BV2 leaks: a gasket on a thread"_s;
    QTest::newRow("winding on a union nut")
            << int(WindingOnNut) << u"Joint BV1 – MV1 leaks: winding on a union nut"_s;
    QTest::newRow("burst hose") << int(BurstHose) << u"Washing machine: burst hose"_s;
    QTest::newRow("drip") << int(Drip) << u"Washing machine drips"_s;
    QTest::newRow("damage") << int(Damage) << u"CV1 leaks: damaged at 12.0 bar, rated 10.0 bar"_s;
    QTest::newRow("wet sensor") << int(WetSensor) << u"LS1 is wet"_s;
    QTest::newRow("alarm") << int(Alarm) << u"LC1: leak alarm"_s;
    QTest::newRow("valves shut") << int(ValvesShut) << u"LC1 has shut MV1, MV2"_s;
    QTest::newRow("riser joint") << int(RiserJoint)
                                 << u"Joint cold riser – BV1 leaks: a gasket on a thread"_s;
    // Nothing was shut, so the alarm is all there is to say.
    QTest::newRow("shut without a motorized valve")
            << int(ShutWithoutMotorized) << u"LC1: leak alarm"_s;
}

void TestProtecting::conditionTexts()
{
    QFETCH(int, setup);
    QFETCH(QString, expected);
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const Condition::Kind kind = build(Setup(setup), project, simulation);
    const std::optional<Condition> condition = firstOf(simulation.conditions(), kind);
    if (!condition)
        QFAIL("the setup has no such condition");
    QCOMPARE(conditionText(project, simulation, *condition), expected);
}

void TestProtecting::hintTexts()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString motorized = project.lineParts(Line::Cold)[1].id;
    QCOMPARE(holdText(project, controller, motorized),
             u"LC1 holds MV1 shut: dry the wet sensors, then click LC1."_s);
    QCOMPARE(stillWetText(project, sensor), u"LS1 is still wet: click it to mop up."_s);
    QCOMPARE(reopenedText(project, simulation, controller), u"LC1 opened MV1, MV2"_s);
}

void TestProtecting::nothingReopenedWithoutAMotorizedValve()
{
    Project &project = window->project();
    riserSeep(project);
    const QString controller = addController(project);
    QCOMPARE(reopenedText(project, window->simulation(), controller), QString());
}

void TestProtecting::conditionTextsFollowLanguage()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    build(GasketOnThread, project, simulation);
    const QString first = project.lineParts(Line::Cold)[0].id;
    project.setJointChoice(riserId(Line::Cold) + u'|' + first,
                           { FittingWay::Plain, { u"gasket"_s } });
    const QList<Condition> conditions = simulation.conditions();
    QCOMPARE(conditions.size(), 2);
    const auto texts = [&] {
        return QStringList{ conditionText(project, simulation, conditions[0]),
                            conditionText(project, simulation, conditions[1]) };
    };
    QCOMPARE(texts(),
             (QStringList{ u"Joint BV1 – BV2 leaks: a gasket on a thread"_s,
                           u"Joint cold riser – BV1 leaks: a gasket on a thread"_s }));

    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(texts(),
             (QStringList{ u"Соединение BV1 – BV2 течёт: прокладка на резьбе"_s,
                           u"Соединение холодный стояк – BV1 течёт: прокладка на резьбе"_s }));
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(
            texts(),
            (QStringList{ u"Қосылыс BV1 – BV2 ағып тұр: бұрандадағы тығыздама"_s,
                          u"Қосылыс суық су тік құбыры – BV1 ағып тұр: бұрандадағы тығыздама"_s }));
    chooseLanguage(*window, u"en"_s);
    QCOMPARE(texts()[0], u"Joint BV1 – BV2 leaks: a gasket on a thread"_s);
}

// A wet sensor in a puddle under drops beside a dry one, and a controller in alarm beside a calm
// one, on the board, in both themes.
void TestProtecting::pictures()
{
    for (const auto &[mode, name] : { std::pair{ Theme::Mode::Dark, u"dark"_s },
                                      std::pair{ Theme::Mode::Light, u"light"_s } }) {
        Theme::apply(mode);
        QGraphicsScene scene; // owns the items
        auto *board = new BoardItem;
        board->setZValue(-1);
        scene.addItem(board);
        const QString sensorPath = partPicturePath(u"floor-sensor.svg"_s);
        const QSizeF sensorSize = svgRenderer(sensorPath).viewBoxF().size();
        auto *wet = new PartItem(sensorPath, u"wet"_s);
        wet->setPos(ColdX - sensorSize.width() / 2, Board::FloorY - sensorSize.height());
        wet->setWet(true);
        auto *dry = new PartItem(sensorPath, u"dry"_s);
        dry->setPos(ColdX + 130, Board::FloorY - sensorSize.height());
        auto *puddle = new PuddleItem;
        puddle->setZValue(PuddleItem::PuddleZ);
        puddle->setSpan(ColdX - 90, ColdX + 90);
        auto *drops = new DropsItem({ ColdX, Board::FloorY - 120 });
        for (QGraphicsItem *item :
             std::initializer_list<QGraphicsItem *>{ wet, dry, puddle, drops })
            scene.addItem(item);

        const QString controllerPath = partPicturePath(u"leak-controller.svg"_s);
        auto *alarm = new PartItem(controllerPath, u"alarm"_s);
        alarm->setPos(Board::ControllerX, Board::ControllerY);
        alarm->setAlarm(true);
        auto *calm = new PartItem(controllerPath, u"calm"_s);
        calm->setPos(Board::ControllerX, Board::ControllerY + 110);
        scene.addItem(alarm);
        scene.addItem(calm);

        QGraphicsView view(&scene);
        view.resize(700, 420);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        view.fitInView(QRectF(ColdX - 120, Board::FloorY - 150, 380, 180), Qt::KeepAspectRatio);
        QVERIFY(saveScreenshot(view, u"f09"_s, u"wet-sensor-"_s + name));
        view.fitInView(QRectF(Board::ControllerX - 30, Board::ControllerY - 20, 160, 230),
                       Qt::KeepAspectRatio);
        QVERIFY(saveScreenshot(view, u"f09"_s, u"alarm-"_s + name));
    }
}

void TestProtecting::leaksShowTheirFlowAndDrops()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    const Leak leak = riserLeak(simulation);
    QVERIFY(leak.flow >= MinShownFlow);
    QCOMPARE(leak.key, u"joint:"_s + leak.id);

    auto *label = static_cast<TextItem *>(sceneItem(scene(), leak.key));
    QVERIFY(label);
    QVERIFY(label->isVisible());
    QCOMPARE(label->text(), flowText(leak.flow));
    QCOMPARE(label->pos(), leak.point + QPointF(4, 4));
    QVERIFY(label->data(PartItem::ReadingKey).toBool());
    QVERIFY(paintsRed(*label));
    const auto *drops = static_cast<DropsItem *>(sceneItem(scene(), u"drops:"_s + leak.key));
    QVERIFY(drops);
    QVERIFY(drops->isVisible());
    QCOMPARE(drops->point(), leak.point);

    // Sealed right, the joint stops leaking: its label and drops go.
    project.setJointChoice(leak.id, { FittingWay::Plain, { u"flax-paste"_s } });
    QCOMPARE(riserLeak(simulation).key, QString());
    QVERIFY(!sceneItem(scene(), leak.key));
    QVERIFY(!sceneItem(scene(), u"drops:"_s + leak.key));
}

void TestProtecting::poursKeepTheirLabels()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    QVERIFY(simulation.setOpen(valve, 0, true));
    QVERIFY(simulation.setOpen(section, 1, true));
    QCOMPARE(simulation.pours().size(), 1);
    const QPointF port = project.portPosition(section, u"outlet-1"_s);

    const QString key = u"pour:%1/outlet-1"_s.arg(section);
    const auto *label = static_cast<TextItem *>(sceneItem(scene(), key));
    QVERIFY(label);
    QCOMPARE(label->text(), flowText(simulation.pours().first().flow));
    QCOMPARE(label->pos(), port + QPointF(4, 4));
    const auto *drops = static_cast<DropsItem *>(sceneItem(scene(), u"drops:"_s + key));
    QVERIFY(drops);
    QVERIFY(drops->isVisible());
    QCOMPARE(drops->point(), port);
}

void TestProtecting::floorShowsStretchesAndLitres_data()
{
    QTest::addColumn<bool>("farApart");
    QTest::newRow("far apart") << true;
    QTest::newRow("close together") << false;
}

void TestProtecting::floorShowsStretchesAndLitres()
{
    QFETCH(bool, farApart);
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    if (farApart) {
        // The two risers' joints, 580 mm apart.
        riserSeep(project, Line::Cold);
        riserSeep(project, Line::Hot);
    } else {
        // The cold riser's joint and the one under it, both on the cold axis.
        build(GasketOnThread, project, simulation);
        project.setJointChoice(riserId(Line::Cold) + u'|' + project.lineParts(Line::Cold)[0].id,
                               { FittingWay::Plain, { u"gasket"_s } });
    }
    QCOMPARE(simulation.leaks().size(), 2);
    simulation.step(60);
    QCOMPARE(simulation.puddles().size(), 2);
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), farApart ? 2 : 1);

    for (qsizetype n = 0; n < floor.size(); ++n) {
        const QString number = QString::number(n + 1);
        const auto *puddle = static_cast<PuddleItem *>(sceneItem(scene(), u"puddle:"_s + number));
        QVERIFY(puddle);
        QCOMPARE(puddle->left(), floor[n].left);
        QCOMPARE(puddle->right(), floor[n].right);
        QCOMPARE(puddle->zValue(), PuddleItem::PuddleZ);
        const auto *litres = static_cast<TextItem *>(sceneItem(scene(), u"litres:"_s + number));
        QVERIFY(litres);
        QCOMPARE(litres->text(), litresText(floor[n].litres));
        QVERIFY(litres->data(PartItem::ReadingKey).toBool());
        // Centred under its stretch, just below the floor line.
        const QRectF rect = litres->sceneBoundingRect();
        QCOMPARE(rect.center().x(), (floor[n].left + floor[n].right) / 2);
        QCOMPARE(rect.top(), Board::FloorY + PartItem::ReadingGap);
    }
    const QString next = QString::number(floor.size() + 1);
    QVERIFY(!sceneItem(scene(), u"puddle:"_s + next));
    QVERIFY(!sceneItem(scene(), u"litres:"_s + next));
    QVERIFY(saveScreenshot(*window, u"f09"_s,
                           farApart ? u"leaks-floor-apart"_s : u"leaks-floor-together"_s));

    if (farApart) {
        // The second stretch mopped up: its puddle and litres go, the first stays.
        const QGraphicsItem *first = sceneItem(scene(), u"puddle:1"_s);
        QVERIFY(simulation.mop(floor[1].left, floor[1].right));
        QCOMPARE(sceneItem(scene(), u"puddle:1"_s), first);
        QVERIFY(!sceneItem(scene(), u"puddle:2"_s));
        QVERIFY(!sceneItem(scene(), u"litres:2"_s));
    }
}

void TestProtecting::litresKeepClearOfFixtureReadings()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString machine = machineUnit(project, simulation);
    QVERIFY(simulation.setOn(machine, true));
    QVERIFY(simulation.setFault(machine, FixtureFault::Drip));
    simulation.step(60);
    QCOMPARE(simulation.floor().size(), 1);

    const TextItem *reading = partItem(machine)->readingItem();
    QVERIFY(reading);
    QVERIFY(reading->isVisible());
    const QRectF readingRect = reading->sceneBoundingRect();
    const QGraphicsItem *litres = sceneItem(scene(), u"litres:1"_s);
    QVERIFY(litres);
    const QRectF rect = litres->sceneBoundingRect();
    // Under the stretch it would cover the reading, so it goes just below it.
    QVERIFY(rect.left() < readingRect.right() && readingRect.left() < rect.right());
    QVERIFY(!rect.intersects(readingRect));
    QCOMPARE(rect.top(), readingRect.bottom());
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-litres"_s));
}

void TestProtecting::wetSensorAndAlarmFollowTheSimulation()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    const QString controller = addController(project);
    const QString sensor = addSensorAround(project, ColdX);
    const PartItem *sensorItem = partItem(sensor);
    const PartItem *controllerItem = partItem(controller);
    QVERIFY(!sensorItem->isWet());
    QVERIFY(!controllerItem->alarm());

    simulation.step(1);
    QVERIFY(simulation.isWet(sensor));
    QVERIFY(sensorItem->isWet());
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(controllerItem->alarm());
    simulation.step(10); // past the drive time
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(controllerItem->alarm());

    const Stretch stretch = simulation.floor().first();
    QVERIFY(simulation.mop(stretch.left, stretch.right));
    QVERIFY(!sensorItem->isWet());
    QVERIFY(controllerItem->alarm()); // until the reset
    QVERIFY(simulation.resetController());
    QVERIFY(!controllerItem->alarm());
}

void TestProtecting::dropsHideWhileAPartIsMoved()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    riserSeep(project);
    simulation.step(60);
    const QString key = riserLeak(simulation).key;
    const auto item = [&](const QString &id) { return sceneItem(scene(), id); };
    const QStringList leakItems{ key, u"drops:"_s + key };
    const QStringList floorItems{ u"puddle:1"_s, u"litres:1"_s };
    for (const QString &id : leakItems + floorItems) {
        QVERIFY2(item(id), qPrintable(id));
        QVERIFY2(item(id)->isVisible(), qPrintable(id));
    }

    const QString moved = project.lineParts(Line::Cold)[1].id;
    QWidget *viewport = canvas->viewport();
    const QPoint from = viewportPoint(canvas, project.partRect(moved).center());
    const QPoint away = from + QPoint(60, 0);
    const auto moveHeld = [&](QPoint pos) {
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    };
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    for (int i = 1; i <= 5; ++i)
        moveHeld(from + (away - from) * i / 5);
    QCOMPARE(partItem(moved)->zValue(), PartItem::LiftedZ);
    const auto hiddenWhileLifted = [&] {
        for (const QString &id : leakItems)
            QVERIFY2(!item(id)->isVisible(), qPrintable(id));
        for (const QString &id : floorItems)
            QVERIFY2(item(id)->isVisible(), qPrintable(id));
    };
    hiddenWhileLifted();
    simulation.step(1); // time goes on during the move
    hiddenWhileLifted();
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-lifted"_s));

    // Dropped where it started: the model doesn't change.
    moveHeld(from);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, from);
    for (const QString &id : leakItems + floorItems)
        QVERIFY2(item(id)->isVisible(), qPrintable(id));
}

// An undo brings back a part and its leak in one change: the leak's drops and label, made when
// the simulation solves before the scene has the part's item again, still show over the part.
void TestProtecting::dropsStayAboveARestoredPart()
{
    Project &project = window->project();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    riserSeep(project);
    const QString valve = project.lineParts(Line::Cold)[0].id;
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, partItem(valve)->mapToScene({ 22, 6 })));
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.part(valve));
    auto *editMenu = window->findChild<QMenu *>(u"editMenu"_s);
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, window->findChild<QAction *>(u"undoAction"_s));
    QVERIFY(project.part(valve));

    const QString key = riserLeak(window->simulation()).key;
    QGraphicsItem *label = sceneItem(scene(), key);
    QGraphicsItem *drops = sceneItem(scene(), u"drops:"_s + key);
    QGraphicsItem *part = partItem(valve);
    QVERIFY(label && drops && part);
    const auto drawnOver = [&](QGraphicsItem *item, QPointF at) {
        const QList<QGraphicsItem *> stack = scene()->items(at); // topmost first
        return stack.contains(part) && stack.indexOf(item) >= 0
                && stack.indexOf(item) < stack.indexOf(part);
    };
    const QPointF dropsCentre = drops->sceneBoundingRect().center();
    QVERIFY(part->sceneBoundingRect().contains(dropsCentre));
    QVERIFY(drawnOver(drops, dropsCentre));
    const QRectF shared = label->sceneBoundingRect() & part->sceneBoundingRect();
    QVERIFY(!shared.isEmpty());
    QVERIFY(drawnOver(label, shared.center()));
}

// A guarded unit whose cold riser joint seeps onto the sensor, with a washing machine whose hose
// has burst: the sensor wet and the alarm raised, the drive time still running.
void TestProtecting::boardWithLeaks()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString valve = guardedUnit(project);
    const QString section = project.manifold(Line::Cold).first().id;
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { section, u"outlet-1"_s }, { machine, u"cold"_s }, u"ppr-20"_s, 8 });
    QVERIFY(simulation.setOpen(valve, 0, true));
    QVERIFY(simulation.setOpen(section, 1, true));
    QVERIFY(simulation.setFault(machine, FixtureFault::BurstHose));
    simulation.step(5);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);

    const QString sensor = project.sensors().first().id;
    QVERIFY(partItem(sensor)->isWet());
    QVERIFY(partItem(project.controller()->id)->alarm());
    for (const QString &key : { riserLeak(simulation).key, u"fault:"_s + machine }) {
        QVERIFY2(sceneItem(scene(), key), qPrintable(key));
        QVERIFY2(sceneItem(scene(), u"drops:"_s + key), qPrintable(key));
    }
    QCOMPARE(simulation.floor().size(), 2);
    QVERIFY(sceneItem(scene(), u"puddle:2"_s));

    chooseTheme(*window, u"dark"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-dark"_s));
    chooseTheme(*window, u"light"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-light"_s));

    // Close-ups, each fitted to a small box: the machine's drops and label, the machine on its
    // puddle, the riser joint's drops and label, the wet sensor and the controller's light.
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    const auto closeUp = [&](const QRectF &box, const QString &step) {
        canvas->fitInView(box, Qt::KeepAspectRatio);
        return saveScreenshot(*window, u"f09"_s, step);
    };
    const auto pointOf = [&](const QString &key) {
        for (const Leak &leak : simulation.leaks()) {
            if (leak.key == key)
                return leak.point;
        }
        return QPointF();
    };
    const QPointF inlet = pointOf(u"fault:"_s + machine);
    QVERIFY(closeUp({ inlet.x() - 60, inlet.y() - 20, 200, 110 }, u"leaks-close-machine"_s));
    QVERIFY(closeUp({ inlet.x() - 150, inlet.y() - 30, 300, 200 }, u"leaks-close-floor"_s));
    const QPointF joint = riserLeak(simulation).point;
    QVERIFY(closeUp({ joint.x() - 60, joint.y() - 20, 200, 110 }, u"leaks-close-riser"_s));
    QVERIFY(closeUp({ ColdX - 100, Board::FloorY - 90, 200, 130 }, u"leaks-close-sensor"_s));
    QVERIFY(closeUp(project.partRect(project.controller()->id).adjusted(-30, -30, 30, 30),
                    u"leaks-close-controller"_s));
}

QTEST_MAIN(TestProtecting)
#include "tst_protecting.moc"
