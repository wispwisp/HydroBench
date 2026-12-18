// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QElapsedTimer>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QStatusBar>
#include <QSvgRenderer>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <array>
#include <cmath>
#include <memory>
#include <numbers>

using namespace Qt::StringLiterals;

// Within 1e-3 L/min or L of the hand value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-3, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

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

QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

QString addOnLine(Project &project, const QString &type, Line line, int index)
{
    return addPart(project, type, { .line = line, .index = index });
}

QString addPipe(Project &project, const QString &section, int outlet, const QString &fixture,
                const QString &port, double length = 8)
{
    return project.addPipe({ {},
                             { section, u"outlet-%1"_s.arg(outlet) },
                             { fixture, port },
                             u"ppr-20"_s,
                             length });
}

struct ReducerLine
{
    QString valve, teeGauge, reducer, reducerGauge, section, mixer, pipe;
};

// A cold line: a ball valve, a tee with a gauge-10, the reducer with a gauge-10, and a manifold-3
// with a cap; with a kitchen mixer piped from outlet-1 if asked.
ReducerLine reducerLine(Project &project, bool withMixer = false)
{
    ReducerLine line;
    line.valve = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString tee = addOnLine(project, u"tee"_s, Line::Cold, 1);
    line.teeGauge = addPart(project, u"gauge-10"_s, { .host = tee });
    line.reducer = addOnLine(project, u"reducer"_s, Line::Cold, 2);
    line.reducerGauge = addPart(project, u"gauge-10"_s, { .host = line.reducer });
    line.section = addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    addPart(project, u"manifold-cap"_s, { .line = Line::Cold });
    if (withMixer) {
        line.mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
        line.pipe = addPipe(project, line.section, 1, line.mixer, u"cold"_s);
    }
    return line;
}

// The tutorial's line, as ADR 0014 lists it, ending in the given number of manifold-3 sections.
void tutorialLine(Project &project, Line line, int sections)
{
    QString reducer, tee;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s }) {
        const QString id = addOnLine(project, type, line, index++);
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

// What the item shows beside or under it; "" when nothing is shown.
QString readingOf(const PartItem *item)
{
    const TextItem *reading = item->readingItem();
    return reading && reading->isVisible() ? reading->text() : QString();
}

QRectF mappedBounds(QSvgRenderer &renderer, const QString &id)
{
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}

constexpr int kPixelsPerMm = 10;

// The item alone, drawn at kPixelsPerMm on transparency.
QImage draw(PartItem &item)
{
    QGraphicsScene scene;
    scene.addItem(&item);
    const QRectF box = item.boundingRect();
    QImage image((box.size() * kPixelsPerMm).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, QRectF(image.rect()), box);
    painter.end();
    scene.removeItem(&item);
    return image;
}

QColor pixelAt(const QImage &image, QPointF mm)
{
    return image.pixelColor((mm * kPixelsPerMm).toPoint());
}

// The pipe alone, drawn at kPixelsPerMm on transparency; the second is where the pixel grid starts.
QImage draw(PipeItem &item, QPointF *origin)
{
    QGraphicsScene scene;
    scene.addItem(&item);
    const QRectF box = item.boundingRect();
    *origin = box.topLeft();
    QImage image((box.size() * kPixelsPerMm).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, QRectF(image.rect()), box);
    painter.end();
    scene.removeItem(&item);
    return image;
}

bool isText(const QColor &color)
{
    return color == QApplication::palette().color(QPalette::Text);
}

bool isRed(const QColor &color)
{
    return color.alpha() > 200 && color.red() > 150 && color.green() < 100;
}

// The laws of ADR 0023, written out for the scenario's hand value: bar per (L/min)².
double lossR(double zeta, double boreMm) // ζ·ρ/(2A²)
{
    const double area = std::numbers::pi * (boreMm / 2000) * (boreMm / 2000);
    return zeta * 500 / (3.6e14 * area * area);
}

double pipeR(double lengthM, double innerMm)
{
    return 0.03 * (lengthM / (innerMm / 1000)) * lossR(1, innerMm);
}

double orificeR(double designFlow) // a fixture gives its design flow at 1.96 bar
{
    return 1.96 / (designFlow * designFlow);
}

constexpr double MixerFlow = 7.2; // L/min, the kitchen mixer's design flow

// Answers every action with the same text and remembers what it was asked.
class RecordingGate : public ActionGate
{
public:
    QString answer;
    QList<UserAction> asked;
    QString refusal(const UserAction &action) override
    {
        asked << action;
        return answer;
    }
};
} // namespace

class TestSimulating : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void closedHandleTurnsAQuarter();
    void everyValvePictureDrawsClosed();
    void handleTargetsAreLargeEnough();
    void flippedHandleTargetsAreMirrored();
    void needleTurnsToTheReading();
    void buttonSitsClearOfTheInlets();
    void buttonTakesClicksWithinItsCircle();
    void readingsFollowLanguage();
    void readingPlacement();
    void screenshots();
    void handlesShowTheValves();
    void gaugeShowsItsReading();
    void meterAndFixtureShowTheirFlow();
    void poursShowInRed();
    void poursOnNeighbouringOutletsKeepApart();
    void arrowsShowTheFlow();
    void arrowsTurnRoundInBackflow();
    void pipeArrowsCountAndPointWithTheFlow();
    void poursAndArrowsHideWhileAPartIsMoved();
    void waterFollowsUndo();
    void wholeUnitInBothThemes();
    void clickOnHandleOpensAndCloses();
    void clickOnBodySelectsWithoutSwitching();
    void dragFromHandleMovesWithoutSwitching();
    void doubleClickOnHandleSwitchesTwice();
    void clickOnButtonSwitchesTheFixture();
    void clickFlushesTheCistern();
    void buttonClickAreaIsACircle();
    void pointerShowsWhatAClickSwitches();
    void pipeToolClicksDoNotSwitch();
    void clicksAreNotEdits();
    void refusedClickChangesNothing();
    void undoBringsBackAnOpenValve();
    void wholeUnitSwitchesWithoutLag();
    void toolbarHasTheTimeControls();
    void pauseStopsTime();
    void flowArrowsToggleAndPersist();
    void toolbarFollowsLanguage();
    void tickDuringAMoveKeepsThePreview();
    void scenario();

private:
    // Left-clicks the point of the item's picture, in item coordinates.
    void clickOn(const PartItem *item, QPointF itemPos);
    QPoint viewportOf(const PartItem *item, QPointF itemPos) const;
    // The tutorial's unit, running: its fixtures' ids in *ids, the mixers' among them in *mixers.
    void buildWholeUnit(QStringList *ids, QStringList *mixers);
    [[nodiscard]] PartItem *partItem(const QString &id) const;
    [[nodiscard]] PipeItem *pipeItem(const QString &id) const;
    [[nodiscard]] QGraphicsScene *scene() const;

    std::unique_ptr<MainWindow> window;
};

void TestSimulating::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestSimulating::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    Settings::saveFlowArrows(true);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
}

void TestSimulating::cleanup()
{
    window.reset();
}

void TestSimulating::closedHandleTurnsAQuarter()
{
    const QString path = partPicturePath(u"ball-valve.svg"_s);
    const QRectF open = mappedBounds(svgRenderer(path), u"handle"_s);
    QSvgRenderer turned(svgWithTransforms(path, { { u"handle"_s, u"rotate(90 22 25.5)"_s } }));
    QVERIFY(turned.isValid());
    const QRectF closed = mappedBounds(turned, u"handle"_s);
    QCOMPARE(closed.width(), open.height());
    QCOMPARE(closed.height(), open.width());
    QCOMPARE(closed.center(), open.center());

    PartItem item(path, u"v"_s);
    QVERIFY(!item.isValveClosed(0));
    QVERIFY(!isRed(pixelAt(draw(item), { 7, 25.5 })));
    item.setValveClosed(0, true);
    QVERIFY(item.isValveClosed(0));
    QVERIFY(isRed(pixelAt(draw(item), { 7, 25.5 })));
    item.setValveClosed(0, false);
    QVERIFY(!isRed(pixelAt(draw(item), { 7, 25.5 })));
}

// A picture whose handle can't be turned would draw a closed valve open.
void TestSimulating::everyValvePictureDrawsClosed()
{
    int checked = 0;
    for (const PartType &type : window->project().catalog().parts) {
        if (type.valve == Valve::None)
            continue;
        QList<int> handles = { 0 };
        if (type.mount == Mount::Manifold) { // a section's valves are on its outlets
            handles.clear();
            for (int outlet = 1; type.port(u"outlet-%1"_s.arg(outlet)); ++outlet)
                handles << outlet;
        }
        QVERIFY2(!handles.isEmpty(), qPrintable(type.id));
        const QString path = partPicturePath(type.picture);
        for (const int handle : handles) {
            const QString id = handle == 0 ? u"handle"_s : u"handle-%1"_s.arg(handle);
            const QString where = type.id + u"/"_s + id;
            const QRectF open = mappedBounds(svgRenderer(path), id);
            QVERIFY2(!open.isEmpty(), qPrintable(where));
            const QString turn
                    = u"rotate(90 %1 %2)"_s.arg(open.center().x()).arg(open.center().y());
            const QByteArray svg = svgWithTransforms(path, { { id, turn } });
            QVERIFY2(svg.contains(u"id=\"%1\" transform=\"%2\""_s.arg(id, turn).toUtf8()),
                     qPrintable(where));
            QSvgRenderer turned(svg);
            const QRectF closed = mappedBounds(turned, id);
            QVERIFY2(qAbs(closed.width() - open.height()) < 1e-3
                             && qAbs(closed.height() - open.width()) < 1e-3,
                     qPrintable(where));

            PartItem item(path, u"v"_s);
            const QImage drawnOpen = draw(item);
            item.setValveClosed(handle, true);
            QVERIFY2(draw(item) != drawnOpen, qPrintable(where));
            ++checked;
        }
    }
    QVERIFY(checked >= 12); // three line valves and nine manifold outlets
}

void TestSimulating::handleTargetsAreLargeEnough()
{
    PartItem manifold(partPicturePath(u"manifold-3.svg"_s), u"m"_s);
    const QRectF picture = manifold.boundingRect();
    QList<QRectF> targets;
    for (int handle = 1; handle <= 3; ++handle) {
        const QRectF target = manifold.handleTarget(handle);
        QVERIFY(target.width() >= PartItem::HandleTarget);
        QVERIFY(target.height() >= PartItem::HandleTarget);
        QVERIFY(picture.contains(target));
        for (const QRectF &other : targets)
            QVERIFY(!target.intersects(other));
        targets << target;
        QCOMPARE(manifold.handleAt(target.center()), handle);
    }
    QCOMPARE(manifold.handleAt(picture.center()), -1);
    QVERIFY(manifold.handleTarget(0).isEmpty());

    PartItem valve(partPicturePath(u"ball-valve.svg"_s), u"v"_s);
    QCOMPARE(valve.handleAt({ 22, 25.5 }), 0);
    QCOMPARE(valve.handleAt({ 22, 6 }), -1);

    PartItem meter(partPicturePath(u"meter.svg"_s), u"w"_s);
    for (qreal x = 0; x < meter.boundingRect().width(); x += 5)
        for (qreal y = 0; y < meter.boundingRect().height(); y += 5)
            QCOMPARE(meter.handleAt({ x, y }), -1);
}

void TestSimulating::flippedHandleTargetsAreMirrored()
{
    PartItem manifold(partPicturePath(u"manifold-3.svg"_s), u"m"_s);
    const qreal height = manifold.boundingRect().height();
    QList<QRectF> upright;
    for (int handle = 1; handle <= 3; ++handle)
        upright << manifold.handleTarget(handle);
    manifold.setFlipped(true);
    for (int handle = 1; handle <= 3; ++handle) {
        const QRectF target = manifold.handleTarget(handle);
        const QRectF &was = upright[handle - 1];
        QCOMPARE(target.size(), was.size());
        QCOMPARE(target.center(), QPointF(was.center().x(), height - was.center().y()));
        QCOMPARE(manifold.handleAt(target.center()), handle);
    }

    PartItem valve(partPicturePath(u"ball-valve.svg"_s), u"v"_s);
    valve.setFlipped(true);
    valve.setValveClosed(0, true);
    // The handle centre (22, 25.5) mirrors to (22, 54 - 25.5); closed, it lies across the pipe.
    const qreal mirroredY = valve.boundingRect().height() - 25.5;
    QCOMPARE(valve.handleTarget(0).center(), QPointF(22, mirroredY));
    QCOMPARE(valve.handleAt({ 22, mirroredY }), 0);
    QCOMPARE(valve.handleAt({ 22, 18 }), -1);
    const QImage image = draw(valve);
    QVERIFY(isRed(pixelAt(image, { 7, mirroredY })));
    QVERIFY(valve.handleTarget(0).contains(QPointF(7, mirroredY)));
}

void TestSimulating::needleTurnsToTheReading()
{
    PartItem gauge(partPicturePath(u"gauge.svg"_s), u"g"_s);
    gauge.setNeedle(0.5);
    QCOMPARE(gauge.needle(), 0.5);
    gauge.setNeedle(1.7);
    QCOMPARE(gauge.needle(), 1.0);
    gauge.setNeedle(-1);
    QCOMPARE(gauge.needle(), 0.0);

    // Half way the needle points straight up from the pivot (51, 30), full scale to the lower
    // right.
    gauge.setNeedle(0.5);
    const QImage half = draw(gauge);
    QVERIFY(isRed(pixelAt(half, { 51, 18 })));
    QVERIFY(!isRed(pixelAt(half, { 51 + 4.5, 30 + 8 })));
    gauge.setNeedle(1);
    const QImage full = draw(gauge);
    QVERIFY(!isRed(pixelAt(full, { 51, 18 })));
    QVERIFY(isRed(pixelAt(full, { 51 + 7, 30 + 7 })));
}

void TestSimulating::buttonSitsClearOfTheInlets()
{
    const Catalog &catalog = window->project().catalog();
    QVERIFY(!catalog.fixtures.isEmpty());
    for (const FixtureType &type : catalog.fixtures) {
        PartItem item(fixturePicturePath(type.picture), u"f"_s);
        QVERIFY(item.buttonTarget().isEmpty());
        QVERIFY(!item.button());
        item.setButton(false);
        QCOMPARE(item.button(), std::optional<bool>(false));
        const QRectF target = item.buttonTarget();
        const QSizeF size = item.boundingRect().size();
        QCOMPARE(target, QRectF(size.width() - 31, size.height() - 31, 32, 32));
        QVERIFY2(!target.contains(item.boundingRect().center()), qPrintable(type.id));
        for (const PortSpec &port : type.ports)
            QVERIFY2(!target.contains(port.position), qPrintable(type.id + u"/"_s + port.name));
    }
}

void TestSimulating::buttonTakesClicksWithinItsCircle()
{
    PartItem item(fixturePicturePath(u"dishwasher.svg"_s), u"f"_s);
    QVERIFY(!item.buttonAt({ 95, 115 }));
    item.setButton(true);
    const QPointF centre = item.buttonTarget().center();
    QCOMPARE(centre, QPointF(110 - 15, 130 - 15));
    QVERIFY(item.buttonAt(centre));
    QVERIFY(item.buttonAt(centre + QPointF(-15.9, 0)));
    QVERIFY(item.buttonAt(centre + QPointF(0, -15.9)));
    QVERIFY(item.buttonAt(centre + QPointF(-11, -11)));
    QVERIFY(!item.buttonAt(centre + QPointF(-12, -12))); // in the square around it, not the circle
    QVERIFY(!item.buttonAt(centre + QPointF(-16.1, 0)));
}

void TestSimulating::readingsFollowLanguage()
{
    QCOMPARE(pressureText(3), u"3.0 bar"_s);
    QCOMPARE(flowText(8.85), u"8.9 L/min"_s);
    QCOMPARE(litresText(-8.84), u"-8.8 L"_s);
    QCOMPARE(litresText(1234.5), u"1234.5 L"_s);
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(pressureText(3), u"3,0 бар"_s);
    QCOMPARE(flowText(8.85), u"8,9 л/мин"_s);
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(pressureText(3), u"3,0 бар"_s);
    chooseLanguage(*window, u"en"_s);
    QCOMPARE(pressureText(3), u"3.0 bar"_s);
}

void TestSimulating::readingPlacement()
{
    PartItem item(partPicturePath(u"meter.svg"_s), u"w"_s);
    const QRectF picture = item.boundingRect();
    item.setReading(u"3.0 bar"_s, false);
    const TextItem *reading = item.readingItem();
    QVERIFY(reading->isVisible());
    QCOMPARE(reading->text(), u"3.0 bar"_s);
    const QRectF beside = reading->boundingRect();
    QCOMPARE(reading->pos().x(), picture.right() + PartItem::ReadingGap);
    QCOMPARE(reading->pos().y() + beside.height() / 2, picture.center().y());
    item.setReading(u"3.0 bar"_s, true);
    QCOMPARE(reading->pos().y(), picture.bottom() + PartItem::ReadingGap);
    QCOMPARE(reading->pos().x() + beside.width() / 2, picture.center().x());
    item.setReading(QString(), false);
    QVERIFY(!reading->isVisible());
}

void TestSimulating::screenshots()
{
    QGraphicsScene scene; // owns the items
    scene.setBackgroundBrush(QColor(u"#2b2f33"_s));
    auto *valve = new PartItem(partPicturePath(u"ball-valve.svg"_s), u"v"_s);
    auto *gauge = new PartItem(partPicturePath(u"gauge.svg"_s), u"g"_s);
    auto *fixture = new PartItem(fixturePicturePath(u"washbasin-mixer.svg"_s), u"f"_s);
    for (PartItem *item : { valve, gauge, fixture })
        scene.addItem(item);
    valve->setValveClosed(0, true);
    valve->setReading(u"0.0 bar"_s, true);
    gauge->setPos(80, 0);
    gauge->setNeedle(0.5);
    gauge->setReading(pressureText(2), false);
    fixture->setPos(0, 120);
    fixture->setButton(true);
    fixture->setReading(flowText(8.9), false);
    QGraphicsView view(&scene);
    view.resize(900, 650);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.fitInView(scene.itemsBoundingRect().adjusted(-5, -5, 5, 5), Qt::KeepAspectRatio);
    QVERIFY(saveScreenshot(view, u"f08"_s, u"pictures"_s));
}

PartItem *TestSimulating::partItem(const QString &id) const
{
    return static_cast<PartItem *>(sceneItem(scene(), id));
}

PipeItem *TestSimulating::pipeItem(const QString &id) const
{
    return static_cast<PipeItem *>(sceneItem(scene(), id));
}

QGraphicsScene *TestSimulating::scene() const
{
    return window->findChild<CanvasView *>(u"canvasView"_s)->scene();
}

void TestSimulating::handlesShowTheValves()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString motor = addOnLine(project, u"motorized-valve"_s, Line::Cold, 1);
    const QString section = addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    QVERIFY(partItem(ball)->isValveClosed(0));
    QVERIFY(!partItem(motor)->isValveClosed(0));
    for (int handle = 1; handle <= 3; ++handle)
        QVERIFY(partItem(section)->isValveClosed(handle));

    QVERIFY(simulation.setOpen(ball, 0, true));
    QVERIFY(simulation.setOpen(section, 2, true));
    QVERIFY(!partItem(ball)->isValveClosed(0));
    QVERIFY(partItem(section)->isValveClosed(1));
    QVERIFY(!partItem(section)->isValveClosed(2));
    QVERIFY(partItem(section)->isValveClosed(3));
    QVERIFY(simulation.setOpen(ball, 0, false));
    QVERIFY(partItem(ball)->isValveClosed(0));
}

void TestSimulating::gaugeShowsItsReading()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const ReducerLine line = reducerLine(project);
    PartItem *reducerGauge = partItem(line.reducerGauge);
    PartItem *teeGauge = partItem(line.teeGauge);
    // Readings are always shown, zero included.
    QCOMPARE(reducerGauge->needle(), 0.0);
    QCOMPARE(readingOf(reducerGauge), u"0.0 bar"_s);
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(qAbs(reducerGauge->needle() - 0.3) < 1e-3);
    QCOMPARE(readingOf(reducerGauge), u"3.0 bar"_s);
    QVERIFY(qAbs(teeGauge->needle() - 0.4) < 1e-3);
    QCOMPARE(readingOf(teeGauge), u"4.0 bar"_s);
    const auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QVERIFY(PartItem::ReadingPixelSize * canvas->transform().m11() >= 11);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"gauges"_s));

    // A gauge stops at the end of its scale.
    const QString tee = addOnLine(project, u"tee"_s, Line::Cold, 0);
    const QString gauge6 = addPart(project, u"gauge-6"_s, { .host = tee });
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 7.5);
    QCOMPARE(partItem(gauge6)->needle(), 1.0);
    QCOMPARE(readingOf(partItem(gauge6)), u"6.0 bar"_s);

    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(readingOf(reducerGauge), u"3,0 бар"_s);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"gauges-ru"_s));
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(readingOf(reducerGauge), u"3,0 бар"_s);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"gauges-kk"_s));
}

void TestSimulating::meterAndFixtureShowTheirFlow()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const ReducerLine line = reducerLine(project, true);
    const QString meter = addOnLine(project, u"meter"_s, Line::Cold, 2);
    QCOMPARE(readingOf(partItem(meter)), u"0.0 L"_s); // dry and uncounted
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(simulation.setOpen(line.section, 1, true));
    QCOMPARE(partItem(line.mixer)->button(), std::optional<bool>(false));
    QVERIFY(simulation.setOn(line.mixer, true));
    QCOMPARE(partItem(line.mixer)->button(), std::optional<bool>(true));

    PartItem *meterItem = partItem(meter);
    QCOMPARE(readingOf(meterItem), litresText(simulation.meterLitres(meter)));
    QVERIFY(meterItem->readingItem()->pos().x() >= meterItem->boundingRect().right());

    PartItem *mixer = partItem(line.mixer);
    QVERIFY(simulation.fixtureFlow(line.mixer) > MinShownFlow);
    QCOMPARE(readingOf(mixer), flowText(simulation.fixtureFlow(line.mixer)));
    QVERIFY(mixer->readingItem()->pos().y() >= mixer->boundingRect().bottom());
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QVERIFY(fullyVisible(canvas, mixer->readingItem()->sceneBoundingRect()));

    QVERIFY(simulation.setOn(line.mixer, false));
    QVERIFY(readingOf(mixer).isEmpty());
    QCOMPARE(partItem(line.mixer)->button(), std::optional<bool>(false));
}

void TestSimulating::poursShowInRed()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const ReducerLine line = reducerLine(project);
    const QString id = u"pour:%1/outlet-1"_s.arg(line.section);
    QVERIFY(!sceneItem(scene(), id));
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(simulation.setOpen(line.section, 1, true));
    QCOMPARE(simulation.pours().size(), 1);
    const auto *pour = static_cast<TextItem *>(sceneItem(scene(), id));
    QVERIFY(pour);
    QCOMPARE(pour->text(), flowText(simulation.pours().first().flow));
    QCOMPARE(pour->pos(), project.portPosition(line.section, u"outlet-1"_s) + QPointF(4, 4));
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"pour"_s));

    QVERIFY(simulation.setOpen(line.section, 1, false));
    QVERIFY(!sceneItem(scene(), id));
}

void TestSimulating::arrowsShowTheFlow()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editorScene = static_cast<EditorScene *>(scene());
    const ReducerLine line = reducerLine(project, true);
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(simulation.setOpen(line.section, 1, true));
    PipeItem *pipe = pipeItem(line.pipe);
    QCOMPARE(pipe->arrowCount(), 0);
    QVERIFY(simulation.setOn(line.mixer, true));
    QVERIFY(pipe->flow() > 0);
    QVERIFY(pipe->arrowCount() >= 1);
    QVERIFY(editorScene->flowArrowsShown());
    QVERIFY(simulation.setOn(line.mixer, false));
    QCOMPARE(pipe->arrowCount(), 0);
    QVERIFY(simulation.setOn(line.mixer, true));

    editorScene->setFlowArrowsShown(false);
    QVERIFY(!editorScene->flowArrowsShown());
    QVERIFY(!pipe->arrowsShown());
    QCOMPARE(pipe->arrowCount(), 0);
    QVERIFY(pipe->flow() > 0);
    editorScene->setFlowArrowsShown(true);
    QVERIFY(pipe->arrowCount() >= 1);
}

void TestSimulating::arrowsTurnRoundInBackflow()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    std::array<QString, 2> sections, valves;
    for (const Line line : { Line::Cold, Line::Hot }) {
        valves[std::size_t(line)] = addOnLine(project, u"ball-valve"_s, line, 0);
        addOnLine(project, u"meter"_s, line, 1);
        sections[std::size_t(line)]
                = addPart(project, u"manifold-2"_s, { .line = line, .index = 0 });
        addPart(project, u"manifold-cap"_s, { .line = line });
    }
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    const QString coldPipe = addPipe(project, sections[0], 1, mixer, u"cold"_s);
    const QString hotPipe = addPipe(project, sections[1], 1, mixer, u"hot"_s);
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 1.5);
    for (std::size_t i = 0; i < 2; ++i) {
        QVERIFY(simulation.setOpen(valves[i], 0, true));
        QVERIFY(simulation.setOpen(sections[i], 1, true));
    }
    QVERIFY(simulation.setOn(mixer, true));
    QVERIFY(pipeItem(coldPipe)->flow() < 0);
    QVERIFY(pipeItem(coldPipe)->arrowCount() >= 1);
    QVERIFY(pipeItem(hotPipe)->flow() > 0);
}

void TestSimulating::pipeArrowsCountAndPointWithTheFlow()
{
    // Arrows are centred at 40 mm and then every 80 mm, as long as the chevron fits.
    PipeItem straight(u"p"_s);
    straight.setRoute({ { 0, 0 }, { 300, 0 } }, Line::Cold);
    QCOMPARE(straight.arrowCount(), 0); // no flow yet
    straight.setFlow(5);
    QCOMPARE(straight.arrowCount(), 4); // 40, 120, 200, 280
    straight.setRoute({ { 0, 0 }, { 100, 0 } }, Line::Cold);
    QCOMPARE(straight.arrowCount(), 1);
    straight.setRoute({ { 0, 0 }, { 43, 0 } }, Line::Cold);
    QCOMPARE(straight.arrowCount(), 0); // 40 + 4 does not fit
    straight.setRoute({ { 0, 0 }, { 300, 0 } }, Line::Cold);
    straight.setFlow(MinShownFlow / 2);
    QCOMPARE(straight.arrowCount(), 0);

    PipeItem corner(u"c"_s);
    corner.setRoute({ { 0, 0 }, { 0, 100 }, { 100, 100 } }, Line::Hot);
    corner.setFlow(5);
    QCOMPARE(corner.arrowCount(), 2); // 40 on the first leg, 120 is 20 along the second

    // The tip is 4 mm ahead of the arrow's centre, its wings 4 mm behind it, to each side.
    QPointF origin;
    const auto at = [&](const QImage &image, QPointF mm) {
        return image.pixelColor(((mm - origin) * kPixelsPerMm).toPoint());
    };
    straight.setFlow(5);
    QImage image = draw(straight, &origin);
    QVERIFY(isText(at(image, { 44, 0 })));
    QVERIFY(!isText(at(image, { 36, 0 })));
    QVERIFY(isText(at(image, { 36, 4 })));
    QVERIFY(isText(at(image, { 36, -4 })));
    QVERIFY(isText(at(image, { 124, 0 })));
    QVERIFY(!isText(at(image, { 84, 0 }))); // none between the arrows
    straight.setFlow(-5);
    image = draw(straight, &origin);
    QVERIFY(isText(at(image, { 36, 0 })));
    QVERIFY(!isText(at(image, { 44, 0 })));
    QVERIFY(isText(at(image, { 44, 4 })));
    QVERIFY(isText(at(image, { 44, -4 })));

    corner.setFlow(5);
    image = draw(corner, &origin);
    QVERIFY(isText(at(image, { 0, 44 })));   // pointing down the first leg
    QVERIFY(isText(at(image, { 24, 100 }))); // pointing right along the second
}

void TestSimulating::poursOnNeighbouringOutletsKeepApart()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    tutorialLine(project, Line::Cold, 2);
    for (const PlacedPart &part : project.lineParts(Line::Cold))
        simulation.setOpen(part.id, 0, true);
    const QList<PlacedPart> &sections = project.manifold(Line::Cold);
    QCOMPARE(sections.size(), 2);
    for (const int outlet : { 1, 2, 3 })
        QVERIFY(simulation.setOpen(sections[0].id, outlet, true));
    QVERIFY(simulation.setOpen(sections[1].id, 1, true)); // beside the first section's outlet-3

    const QList<Pour> pours = simulation.pours();
    QCOMPARE(pours.size(), 4);
    QList<QRectF> rects;
    for (const Pour &pour : pours) {
        const auto *label = static_cast<TextItem *>(
                sceneItem(scene(), u"pour:%1/%2"_s.arg(pour.id, pour.port)));
        QVERIFY(label);
        QCOMPARE(label->text(), flowText(pour.flow));
        // Each row starts right of its own port.
        QCOMPARE(label->pos().x(), project.portPosition(pour.id, pour.port).x() + 4);
        for (const QRectF &other : std::as_const(rects))
            QVERIFY2(!other.intersects(label->sceneBoundingRect()), qPrintable(pour.port));
        rects << label->sceneBoundingRect();
    }
    // The first pour of a part keeps its place; the next ones stack below it, in port order.
    QCOMPARE(rects[0].topLeft(),
             project.portPosition(sections[0].id, u"outlet-1"_s) + QPointF(4, 4));
    QVERIFY(rects[0].top() < rects[1].top() && rects[1].top() < rects[2].top());
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"pours-adjacent"_s));

    // A pour beside another section's keeps clear of it too.
    QVERIFY(simulation.setOpen(sections[0].id, 1, false));
    QVERIFY(simulation.setOpen(sections[0].id, 2, false));
    const auto labelRect = [&](const QString &id, const QString &port) {
        return sceneItem(scene(), u"pour:%1/%2"_s.arg(id, port))->sceneBoundingRect();
    };
    QVERIFY(!labelRect(sections[0].id, u"outlet-3"_s)
                     .intersects(labelRect(sections[1].id, u"outlet-1"_s)));
}

void TestSimulating::poursAndArrowsHideWhileAPartIsMoved()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    const ReducerLine line = reducerLine(project, true);
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(simulation.setOpen(line.section, 1, true));
    QVERIFY(simulation.setOpen(line.section, 2, true)); // pours: no pipe on outlet 2
    QVERIFY(simulation.setOn(line.mixer, true));
    const QString pourId = u"pour:%1/outlet-2"_s.arg(line.section);
    const QString lateId = u"pour:%1/outlet-3"_s.arg(line.section);
    const auto pour = [&](const QString &id) { return sceneItem(scene(), id); };
    PipeItem *pipe = pipeItem(line.pipe);
    QVERIFY(pour(pourId)->isVisible());
    QVERIFY(pipe->isVisible());
    QVERIFY(pipe->arrowCount() >= 1);

    QWidget *viewport = canvas->viewport();
    const QPoint from = viewportPoint(canvas, project.partRect(line.reducer).center());
    const QPoint away = from + QPoint(60, 0);
    const auto moveHeld = [&](QPoint pos) {
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    };
    const auto lift = [&] {
        QTest::mousePress(viewport, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 5; ++i)
            moveHeld(from + (away - from) * i / 5);
        QCOMPARE(partItem(line.reducer)->zValue(), PartItem::LiftedZ);
    };
    const auto shownAgain = [&] {
        QVERIFY(pour(pourId)->isVisible());
        QVERIFY(pipe->isVisible());
        QVERIFY(pipe->arrowCount() >= 1);
    };

    // Dropped where it started: the model doesn't change.
    lift();
    QVERIFY(!pour(pourId)->isVisible());
    QVERIFY(!pipe->isVisible());
    QVERIFY(simulation.setOpen(line.section, 3, true)); // a solve mid-drag
    QVERIFY(pour(lateId));
    QVERIFY(!pour(lateId)->isVisible());
    QVERIFY(!pour(pourId)->isVisible());
    QVERIFY(simulation.setOpen(line.section, 3, false));
    moveHeld(from);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, from);
    shownAgain();

    // Cancelled with Esc.
    lift();
    QVERIFY(!pour(pourId)->isVisible());
    QVERIFY(!pipe->isVisible());
    QVERIFY(simulation.setOn(line.mixer, false));
    QVERIFY(simulation.setOn(line.mixer, true));
    QVERIFY(!pour(pourId)->isVisible());
    QTest::keyClick(canvas, Qt::Key_Escape);
    shownAgain();
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, away);
    shownAgain();
}

void TestSimulating::waterFollowsUndo()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const ReducerLine line = reducerLine(project, true);
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(simulation.setOpen(line.section, 1, true));
    QVERIFY(simulation.setOn(line.mixer, true));
    QVERIFY(!readingOf(partItem(line.mixer)).isEmpty());

    QVERIFY(window->findChild<Editor *>()->removePipe(line.pipe));
    QVERIFY(readingOf(partItem(line.mixer)).isEmpty());
    window->findChild<QAction *>(u"undoAction"_s)->trigger();
    QVERIFY(project.pipe(line.pipe));
    QCOMPARE(readingOf(partItem(line.mixer)), flowText(simulation.fixtureFlow(line.mixer)));
    QVERIFY(!readingOf(partItem(line.mixer)).isEmpty());
}

void TestSimulating::buildWholeUnit(QStringList *ids, QStringList *mixers)
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    tutorialLine(project, Line::Cold, 2);
    tutorialLine(project, Line::Hot, 1);
    const QList<std::pair<QString, double>> fixtures
            = { { u"kitchen-mixer"_s, 20 },    { u"washbasin-mixer"_s, 160 },
                { u"bath-mixer"_s, 300 },      { u"toilet-cistern"_s, 480 },
                { u"washing-machine"_s, 610 }, { u"dishwasher"_s, 750 } };
    for (const auto &[type, x] : fixtures) {
        *ids << project.addFixture({ {}, type, x });
        if (type.endsWith(u"-mixer"_s))
            *mixers << ids->last();
    }
    QList<PortRef> cold, hot;
    for (const PortRef &outlet : project.outlets())
        (project.spot(outlet.id)->line == Line::Cold ? cold : hot).append(outlet);
    for (qsizetype i = 0; i < ids->size(); ++i) {
        QVERIFY(!project.addPipe({ {}, cold[i], { (*ids)[i], u"cold"_s }, u"ppr-20"_s, 8 })
                         .isEmpty());
        if (i < 3)
            QVERIFY(!project.addPipe({ {}, hot[i], { (*ids)[i], u"hot"_s }, u"ppr-20"_s, 8 })
                             .isEmpty());
    }
    for (const Line line : { Line::Cold, Line::Hot })
        for (const PlacedPart &part : project.lineParts(line))
            simulation.setOpen(part.id, 0, true);
    for (const Pipe &pipe : project.pipes()) {
        const int outlet = pipe.outlet.port.mid(7).toInt(); // "outlet-<n>"
        simulation.setOpen(pipe.outlet.id, outlet, true);
    }
    for (const QString &mixer : *mixers)
        QVERIFY(simulation.setOn(mixer, true));
}

void TestSimulating::wholeUnitInBothThemes()
{
    QStringList ids, mixers;
    buildWholeUnit(&ids, &mixers);
    Simulation &simulation = window->simulation();
    QVERIFY(simulation.fixtureFlow(mixers.first()) > MinShownFlow);
    QVERIFY(!readingOf(partItem(mixers.first())).isEmpty());

    chooseTheme(*window, u"dark"_s);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"running-dark"_s));
    chooseTheme(*window, u"light"_s);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"running-light"_s));
}

QPoint TestSimulating::viewportOf(const PartItem *item, QPointF itemPos) const
{
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    return viewportPoint(canvas, item->mapToScene(itemPos));
}

void TestSimulating::clickOn(const PartItem *item, QPointF itemPos)
{
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, viewportOf(item, itemPos));
}

void TestSimulating::clickOnHandleOpensAndCloses()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *scene = window->findChild<EditorScene *>();
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString motor = addOnLine(project, u"motorized-valve"_s, Line::Cold, 1);
    const QString section = addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    const PartItem *ballItem = partItem(ball);

    clickOn(ballItem, ballItem->handleTarget(0).center());
    QVERIFY(simulation.isOpen(ball, 0));
    QCOMPARE(scene->selectedPartId(), ball);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"click-open"_s));
    clickOn(ballItem, ballItem->handleTarget(0).center());
    QVERIFY(!simulation.isOpen(ball, 0));

    const PartItem *sectionItem = partItem(section);
    clickOn(sectionItem, sectionItem->handleTarget(2).center());
    QVERIFY(!simulation.isOpen(section, 1));
    QVERIFY(simulation.isOpen(section, 2));
    QVERIFY(!simulation.isOpen(section, 3));
    QCOMPARE(scene->selectedPartId(), section);
    QVERIFY(!partItem(section)->isValveClosed(2));

    const PartItem *motorItem = partItem(motor);
    QVERIFY(simulation.isOpen(motor, 0));
    clickOn(motorItem, motorItem->handleTarget(0).center());
    QVERIFY(!simulation.isOpen(motor, 0));
    QVERIFY(partItem(motor)->isValveClosed(0));
}

void TestSimulating::clickOnBodySelectsWithoutSwitching()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    clickOn(partItem(ball), { 22, 6 });
    QCOMPARE(window->findChild<EditorScene *>()->selectedPartId(), ball);
    QVERIFY(!simulation.isOpen(ball, 0));
}

void TestSimulating::dragFromHandleMovesWithoutSwitching()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString meter = addOnLine(project, u"meter"_s, Line::Cold, 1);
    const QPoint from = viewportOf(partItem(ball), partItem(ball)->handleTarget(0).center());
    const QPoint to = viewportPoint(canvas, project.partRect(meter).center() + QPointF(0, 60));
    mouseDrag(canvas->viewport(), from, to);
    QCOMPARE(project.spot(ball).value_or(Spot{}).index, 1);
    QVERIFY(!simulation.isOpen(ball, 0));
}

void TestSimulating::doubleClickOnHandleSwitchesTwice()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QPoint at = viewportOf(partItem(ball), partItem(ball)->handleTarget(0).center());
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, {}, at);
    QVERIFY(!simulation.isOpen(ball, 0)); // opened by the first release, closed by the second
}

void TestSimulating::clickOnButtonSwitchesTheFixture()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    const PartItem *item = partItem(mixer);
    QVERIFY(!simulation.isOn(mixer));
    clickOn(item, item->buttonTarget().center());
    QVERIFY(simulation.isOn(mixer));
    QCOMPARE(window->findChild<EditorScene *>()->selectedPartId(), mixer);
    clickOn(item, item->buttonTarget().center());
    QVERIFY(!simulation.isOn(mixer));
    clickOn(item, item->boundingRect().center());
    QVERIFY(!simulation.isOn(mixer));
    QCOMPARE(window->findChild<EditorScene *>()->selectedPartId(), mixer);
}

void TestSimulating::clickFlushesTheCistern()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    RecordingGate gate;
    window->setActionGate(&gate);
    const QString cistern = project.addFixture({ {}, u"toilet-cistern"_s, 480 });
    const PartItem *item = partItem(cistern);
    const double tank = project.catalog().fixture(u"toilet-cistern"_s)->tank;
    QCOMPARE(simulation.tankLevel(cistern), tank);

    clickOn(item, item->buttonTarget().center());
    QVERIFY(simulation.isOn(cistern));
    QVERIFY(simulation.tankLevel(cistern) < tank);
    QCOMPARE(gate.asked.size(), 1);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"cistern-filling"_s));

    const double level = simulation.tankLevel(cistern);
    clickOn(item, item->buttonTarget().center());
    QVERIFY(simulation.isOn(cistern));
    QCOMPARE(simulation.tankLevel(cistern), level);
    QCOMPARE(gate.asked.size(), 1);
}

void TestSimulating::buttonClickAreaIsACircle()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *scene = window->findChild<EditorScene *>();
    const QString kitchen = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    const QString basin = project.addFixture({ {}, u"washbasin-mixer"_s, 160 });
    const QString washer = project.addFixture({ {}, u"washing-machine"_s, 610 });
    const QString dishwasher = project.addFixture({ {}, u"dishwasher"_s, 750 });
    // A pixel is about 2 mm at the default view, so the clicks keep that far from the circle's
    // edge.
    for (const QString &id : { kitchen, dishwasher }) {
        const PartItem *item = partItem(id);
        const QPointF centre = item->buttonTarget().center();
        clickOn(item, centre + QPointF(-13, -13));
        QVERIFY(!simulation.isOn(id));
        QCOMPARE(scene->selectedPartId(), id);
        clickOn(item, centre + QPointF(-14, 0));
        QVERIFY(simulation.isOn(id));
    }
    QCOMPARE(partItem(kitchen)->button(), std::optional<bool>(true));
    QCOMPARE(partItem(basin)->button(), std::optional<bool>(false));
    QCOMPARE(partItem(washer)->button(), std::optional<bool>(false));
    QCOMPARE(partItem(dishwasher)->button(), std::optional<bool>(true));
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, scene->boardRect().center()));
    QVERIFY(scene->selectedPartId().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"buttons"_s));
}

void TestSimulating::pointerShowsWhatAClickSwitches()
{
    Project &project = window->project();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QWidget *viewport = canvas->viewport();
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString meter = addOnLine(project, u"meter"_s, Line::Cold, 1);
    const QString section = addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    const auto moveTo = [&](QPoint at, Qt::MouseButtons buttons) {
        QMouseEvent move(QEvent::MouseMove, at, viewport->mapToGlobal(at), Qt::NoButton, buttons,
                         Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
        return viewport->cursor().shape();
    };
    const auto pointerOver = [&](const QString &id, QPointF itemPos) {
        return moveTo(viewportOf(partItem(id), itemPos), Qt::NoButton);
    };
    const QPointF handle = partItem(ball)->handleTarget(0).center();
    const QPointF outlet = partItem(section)->handleTarget(2).center();
    const QPointF button = partItem(mixer)->buttonTarget().center();
    QCOMPARE(pointerOver(ball, handle), Qt::PointingHandCursor);
    QCOMPARE(pointerOver(ball, { 22, 6 }), Qt::ArrowCursor);
    QCOMPARE(pointerOver(section, outlet), Qt::PointingHandCursor);
    QCOMPARE(pointerOver(meter, partItem(meter)->boundingRect().center()), Qt::ArrowCursor);
    QCOMPARE(pointerOver(mixer, button), Qt::PointingHandCursor);
    QCOMPARE(pointerOver(mixer, partItem(mixer)->boundingRect().center()), Qt::ArrowCursor);

    QTest::keyPress(canvas, Qt::Key_Space); // a press would pan
    QCOMPARE(pointerOver(ball, handle), Qt::OpenHandCursor);
    QTest::keyRelease(canvas, Qt::Key_Space);
    QCOMPARE(pointerOver(ball, handle), Qt::PointingHandCursor);

    // Zoomed in, a drag just past the start distance leaves the handle under the pointer.
    canvas->scale(6, 6);
    canvas->centerOn(partItem(ball));
    const QPoint from = viewportOf(partItem(ball), handle);
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    const QPoint to = from + QPoint(QApplication::startDragDistance() + 2, 0);
    QVERIFY(partItem(ball)->handleAt(partItem(ball)->mapFromScene(canvas->mapToScene(to))) == 0);
    QCOMPARE(moveTo(to, Qt::LeftButton), Qt::ArrowCursor);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);

    window->findChild<QAction *>(u"pipeAction"_s)->trigger();
    QVERIFY(window->findChild<EditorScene *>()->pipeTool());
    QCOMPARE(pointerOver(ball, handle), Qt::ArrowCursor);
    QCOMPARE(pointerOver(mixer, button), Qt::ArrowCursor);
}

void TestSimulating::pipeToolClicksDoNotSwitch()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    window->findChild<EditorScene *>()->setPipeTool(true);
    clickOn(partItem(ball), partItem(ball)->handleTarget(0).center());
    clickOn(partItem(mixer), partItem(mixer)->buttonTarget().center());
    QVERIFY(!simulation.isOpen(ball, 0));
    QVERIFY(!simulation.isOn(mixer));
}

void TestSimulating::clicksAreNotEdits()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    QUndoStack &stack = window->undoStack();
    QVERIFY(window->findChild<Editor *>()->place(u"meter"_s, { .line = Line::Cold, .index = 1 }));
    QCOMPARE(stack.count(), 1);
    clickOn(partItem(ball), partItem(ball)->handleTarget(0).center());
    clickOn(partItem(mixer), partItem(mixer)->buttonTarget().center());
    QVERIFY(simulation.isOpen(ball, 0));
    QVERIFY(simulation.isOn(mixer));
    QCOMPARE(stack.count(), 1);

    stack.undo();
    QCOMPARE(project.partIds().size(), 1);
    QVERIFY(simulation.isOpen(ball, 0));
    QVERIFY(simulation.isOn(mixer));
}

void TestSimulating::refusedClickChangesNothing()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    RecordingGate gate;
    gate.answer = u"Not now."_s;
    window->setActionGate(&gate);
    auto *scene = window->findChild<EditorScene *>();
    const QString ball = addOnLine(project, u"ball-valve"_s, Line::Cold, 0);
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });

    clickOn(partItem(ball), partItem(ball)->handleTarget(0).center());
    QVERIFY(!simulation.isOpen(ball, 0));
    QCOMPARE(window->statusBar()->currentMessage(), u"Not now."_s);
    QCOMPARE(scene->selectedPartId(), ball);
    window->statusBar()->clearMessage();
    clickOn(partItem(mixer), partItem(mixer)->buttonTarget().center());
    QVERIFY(!simulation.isOn(mixer));
    QCOMPARE(window->statusBar()->currentMessage(), u"Not now."_s);
    QCOMPARE(scene->selectedPartId(), mixer);

    QCOMPARE(gate.asked.size(), 2);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::SetValve);
    QCOMPARE(gate.asked[0].id, ball);
    QCOMPARE(gate.asked[0].valveOutlet, 0);
    QVERIFY(gate.asked[0].on);
    QCOMPARE(gate.asked[1].kind, UserAction::Kind::SwitchFixture);
    QCOMPARE(gate.asked[1].id, mixer);
    QVERIFY(gate.asked[1].on);
}

void TestSimulating::undoBringsBackAnOpenValve()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    const ReducerLine line = reducerLine(project);
    clickOn(partItem(line.valve), partItem(line.valve)->handleTarget(0).center());
    QVERIFY(simulation.isOpen(line.valve, 0));
    QVERIFY(simulation.gaugeReading(line.teeGauge) > 0);

    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.part(line.valve));
    QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(project.part(line.valve));
    QVERIFY(!partItem(line.valve)->isValveClosed(0));
    QVERIFY(simulation.gaugeReading(line.teeGauge) > 0);
}

void TestSimulating::wholeUnitSwitchesWithoutLag()
{
    QStringList ids, mixers;
    buildWholeUnit(&ids, &mixers);
    Project &project = window->project();
    QList<std::pair<const PartItem *, QPointF>> targets;
    for (const QString &id : project.partIds()) {
        const PartItem *item = partItem(id);
        for (int handle = 0; handle <= 3; ++handle)
            if (!item->handleTarget(handle).isEmpty() && window->simulation().hasValve(id, handle))
                targets.append({ item, item->handleTarget(handle).center() });
    }
    for (const QString &id : ids)
        targets.append({ partItem(id), partItem(id)->buttonTarget().center() });
    QVERIFY(targets.size() > 10);
    for (const auto &[item, pos] : targets) {
        QElapsedTimer timer;
        timer.start();
        clickOn(item, pos);
        QCoreApplication::processEvents();
        QVERIFY2(timer.elapsed() < 150, qPrintable(QString::number(timer.elapsed())));
    }
}

void TestSimulating::toolbarHasTheTimeControls()
{
    auto *bar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *main = window->findChild<QToolBar *>(u"mainToolBar"_s);
    QVERIFY(bar);
    QVERIFY(main);
    QVERIFY(!bar->isMovable());
    QCOMPARE(window->toolBarArea(bar), Qt::TopToolBarArea);
    QVERIFY(!window->toolBarBreak(bar));
    QCOMPARE(bar->y(), main->y());
    QVERIFY(bar->x() > main->x());

    const QStringList names{ u"pauseAction"_s, u"speed1Action"_s, u"speed10Action"_s,
                             u"speed60Action"_s };
    const QList<QAction *> actions = bar->actions();
    auto *label = window->findChild<QLabel *>(u"timeLabel"_s);
    QVERIFY(label);
    QCOMPARE(bar->widgetForAction(actions.first()), label);
    QCOMPARE(actions.size(), 5);
    for (int i = 0; i < 4; ++i) {
        QCOMPARE(actions.at(i + 1)->objectName(), names.at(i));
        QVERIFY(actions.at(i + 1)->isCheckable());
        QVERIFY(actions.at(i + 1)->actionGroup());
        QCOMPARE(actions.at(i + 1)->isChecked(), i == 1);
    }
    QCOMPARE(actions.at(2)->text(), u"×1"_s);
    QCOMPARE(actions.at(3)->text(), u"×10"_s);
    QCOMPARE(actions.at(4)->text(), u"×60"_s);
    QVERIFY(actions.at(1)->actionGroup()->isExclusive());
    auto *timer = window->findChild<QTimer *>(u"simulationTimer"_s);
    QVERIFY(timer);
    QVERIFY(timer->isActive());
    QCOMPARE(timer->interval(), 50);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"toolbars"_s));
}

void TestSimulating::pauseStopsTime()
{
    Simulation &simulation = window->simulation();
    auto *bar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    QVERIFY(bar);
    const auto press = [&](const QString &name) {
        auto *action = window->findChild<QAction *>(name);
        QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
    };
    auto *timer = window->findChild<QTimer *>(u"simulationTimer"_s);
    QTRY_VERIFY(simulation.elapsed() > 0);
    press(u"pauseAction"_s);
    QVERIFY(!timer->isActive());
    const double stopped = simulation.elapsed();
    QTest::qWait(300);
    QCOMPARE(simulation.elapsed(), stopped);

    const ReducerLine line = reducerLine(window->project(), true);
    QVERIFY(simulation.setOn(line.mixer, true));
    const PartItem *valve = partItem(line.valve);
    QVERIFY(simulation.setOpen(line.section, 1, true));
    clickOn(valve, valve->handleTarget(0).center());
    QVERIFY(simulation.isOpen(line.valve, 0));
    QCOMPARE(readingOf(partItem(line.reducerGauge)),
             pressureText(std::clamp(simulation.gaugeReading(line.reducerGauge), 0.0, 10.0)));
    QVERIFY(!readingOf(partItem(line.reducerGauge)).isEmpty());
    QCOMPARE(simulation.elapsed(), stopped);

    press(u"speed60Action"_s);
    QVERIFY(timer->isActive());
    QTRY_VERIFY_WITH_TIMEOUT(simulation.elapsed() > 60, 5000);
}

void TestSimulating::flowArrowsToggleAndPersist()
{
    const ReducerLine line = reducerLine(window->project(), true);
    Simulation &simulation = window->simulation();
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(simulation.setOpen(line.section, 1, true));
    QVERIFY(simulation.setOn(line.mixer, true));
    auto *action = window->findChild<QAction *>(u"flowArrowsAction"_s);
    auto *menu = window->findChild<QMenu *>(u"viewMenu"_s);
    QVERIFY(action);
    QVERIFY(menu->actions().contains(action));
    QVERIFY(action->isCheckable());
    QVERIFY(action->isChecked());
    QVERIFY(pipeItem(line.pipe)->arrowCount() >= 1);

    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
    QVERIFY(!action->isChecked());
    QCOMPARE(pipeItem(line.pipe)->arrowCount(), 0);
    QVERIFY(!Settings::savedFlowArrows());

    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    const ReducerLine again = reducerLine(window->project(), true);
    QVERIFY(window->simulation().setOpen(again.valve, 0, true));
    QVERIFY(window->simulation().setOpen(again.section, 1, true));
    QVERIFY(window->simulation().setOn(again.mixer, true));
    QVERIFY(!window->findChild<QAction *>(u"flowArrowsAction"_s)->isChecked());
    QVERIFY(!window->findChild<EditorScene *>()->flowArrowsShown());
    QCOMPARE(pipeItem(again.pipe)->arrowCount(), 0);
}

void TestSimulating::toolbarFollowsLanguage()
{
    auto *bar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *label = window->findChild<QLabel *>(u"timeLabel"_s);
    auto *pause = window->findChild<QAction *>(u"pauseAction"_s);
    QVERIFY(bar && label && pause);
    QCOMPARE(label->text(), u"Time"_s);
    QCOMPARE(pause->text(), u"Pause"_s);
    QCOMPARE(bar->windowTitle(), u"Simulation"_s);
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(label->text(), u"Время"_s);
    QCOMPARE(pause->text(), u"Пауза"_s);
    QCOMPARE(bar->windowTitle(), u"Моделирование"_s);
    QCOMPARE(window->findChild<QAction *>(u"flowArrowsAction"_s)->text(),
             u"Показывать стрелки потока"_s);
    QTest::qWait(100);
    QVERIFY(label->width() >= label->sizeHint().width());
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"toolbars-ru"_s));
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(label->text(), u"Уақыт"_s);
    QCOMPARE(pause->text(), u"Үзіліс"_s);
    QCOMPARE(bar->windowTitle(), u"Модельдеу"_s);
}

void TestSimulating::tickDuringAMoveKeepsThePreview()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    const ReducerLine line = reducerLine(project, true);
    QVERIFY(simulation.setOpen(line.valve, 0, true));
    QVERIFY(simulation.setOpen(line.section, 1, true));
    QVERIFY(simulation.setOpen(line.section, 2, true)); // pours: no pipe on outlet 2
    QVERIFY(simulation.setOn(line.mixer, true));
    auto *bar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    QVERIFY(bar);
    QTest::mouseClick(bar->widgetForAction(window->findChild<QAction *>(u"speed60Action"_s)),
                      Qt::LeftButton);
    const QString pourId = u"pour:%1/outlet-2"_s.arg(line.section);
    PipeItem *pipe = pipeItem(line.pipe);
    QVERIFY(sceneItem(scene(), pourId)->isVisible());
    QVERIFY(window->findChild<QTimer *>(u"simulationTimer"_s)); // the running time is the point
    const QString mixerReading = readingOf(partItem(line.mixer));
    const QString gaugeReading = readingOf(partItem(line.reducerGauge));
    QVERIFY(!mixerReading.isEmpty());
    QVERIFY(!gaugeReading.isEmpty());

    QWidget *viewport = canvas->viewport();
    const PartItem *valve = partItem(line.valve);
    const QPoint from = viewportOf(valve, { 22, 6 });
    const QPoint to
            = viewportPoint(canvas, project.partRect(line.reducer).center() + QPointF(0, 60));
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    QPoint last = from;
    for (int i = 1; i <= 5; ++i) {
        last = from + (to - from) * i / 5;
        QMouseEvent move(QEvent::MouseMove, last, viewport->mapToGlobal(last), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    }
    QCOMPARE(valve->zValue(), PartItem::LiftedZ);
    const QPointF lifted = valve->pos();
    const double before = simulation.elapsed();
    QTest::qWait(250);
    QVERIFY(simulation.elapsed() > before + 3); // several ticks at x60
    QCOMPARE(valve->zValue(), PartItem::LiftedZ);
    QCOMPARE(valve->pos(), lifted);
    QVERIFY(!sceneItem(scene(), pourId)->isVisible());
    QVERIFY(!pipe->isVisible());
    QCOMPARE(readingOf(partItem(line.mixer)), mixerReading);
    QCOMPARE(readingOf(partItem(line.reducerGauge)), gaugeReading);

    QTest::mouseRelease(viewport, Qt::LeftButton, {}, last);
    QVERIFY(project.spot(line.valve).value_or(Spot{}).index != 0);
    QVERIFY(pipe->isVisible());
}

// The design's scenario: a cold line built through the editor and a kitchen mixer piped with the
// Pipe tool; the ball valve, an outlet and the mixer switched by clicks; a simulated minute run
// from the toolbar, again with the meter flipped; and an unused outlet opened.
void TestSimulating::scenario()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    auto *editorScene = window->findChild<EditorScene *>();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    auto *palette = window->findChild<PaletteWidget *>(u"paletteTree"_s);
    auto *mainBar = window->findChild<QToolBar *>(u"mainToolBar"_s);
    auto *simulationBar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *timer = window->findChild<QTimer *>(u"simulationTimer"_s);
    QVERIFY(editor && editorScene && canvas && palette && mainBar && simulationBar && timer);
    const auto press = [this](QToolBar *bar, const QString &action) {
        QTest::mouseClick(bar->widgetForAction(window->findChild<QAction *>(action)),
                          Qt::LeftButton);
    };
    const auto clickPort = [&](const QString &id, const QString &port) {
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                          viewportPoint(canvas, project.portPosition(id, port)));
    };
    // Nothing counts until the scenario runs time.
    press(simulationBar, u"pauseAction"_s);
    QVERIFY(!timer->isActive());

    // 1. The line top to bottom, a kitchen mixer dropped on the floor, and a pipe from outlet 1 to
    // its cold inlet: every gauge reads 0 and the mixer's button is hollow.
    QVERIFY(editor->place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"meter"_s, { .line = Line::Cold, .index = 1 }));
    QVERIFY(editor->place(u"check-valve"_s, { .line = Line::Cold, .index = 2 }));
    QVERIFY(editor->place(u"tee"_s, { .line = Line::Cold, .index = 3 }));
    const QString tee = project.lineParts(Line::Cold).last().id;
    QVERIFY(editor->place(u"gauge-10"_s, { .host = tee }));
    QVERIFY(editor->place(u"reducer"_s, { .line = Line::Cold, .index = 4 }));
    const QString reducer = project.lineParts(Line::Cold).last().id;
    QVERIFY(editor->place(u"gauge-10"_s, { .host = reducer }));
    QVERIFY(editor->place(u"manifold-3"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-cap"_s, { .line = Line::Cold }));
    const QString valve = project.lineParts(Line::Cold).at(0).id;
    const QString meter = project.lineParts(Line::Cold).at(1).id;
    QCOMPARE(project.part(meter)->type, u"meter"_s);
    const QString teeGauge = project.sidePart(tee)->id;
    const QString reducerGauge = project.sidePart(reducer)->id;
    const QString section = project.manifold(Line::Cold).first().id;

    dropPart(canvas, palette, u"kitchen-mixer"_s,
             viewportPoint(canvas, { 300, Board::FloorY - 60 }));
    QCOMPARE(project.fixtures().size(), 1);
    const QString mixer = project.fixtures().first().id;
    QCOMPARE(project.fixture(mixer)->type, u"kitchen-mixer"_s);

    press(mainBar, u"pipeAction"_s);
    QVERIFY(editorScene->pipeTool());
    clickPort(section, u"outlet-1"_s);
    clickPort(mixer, u"cold"_s);
    press(mainBar, u"pipeAction"_s);
    QVERIFY(!editorScene->pipeTool());
    QCOMPARE(project.pipes().size(), 1);
    const Pipe pipe = project.pipes().first();
    QCOMPARE(pipe.outlet, PortRef({ section, u"outlet-1"_s }));
    QCOMPARE(pipe.inlet, PortRef({ mixer, u"cold"_s }));
    QCOMPARE(pipe.system, u"ppr-20"_s);
    QCOMPARE(pipe.length, 8.0);

    for (const QString &gauge : { teeGauge, reducerGauge }) {
        QCOMPARE(simulation.gaugeReading(gauge), 0.0);
        QCOMPARE(readingOf(partItem(gauge)), u"0.0 bar"_s);
    }
    QVERIFY(!simulation.isOn(mixer));
    QCOMPARE(partItem(mixer)->button(), std::optional<bool>(false));
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"scenario-1-built"_s));

    // 2. A click on the ball valve's handle opens it: the riser's 4 bar before the reducer, its
    // set point after it.
    const PartItem *valveItem = partItem(valve);
    clickOn(valveItem, valveItem->handleTarget(0).center());
    QVERIFY(simulation.isOpen(valve, 0));
    QVERIFY(!partItem(valve)->isValveClosed(0));
    QCOMPARE(readingOf(partItem(teeGauge)), u"4.0 bar"_s);
    QCOMPARE(readingOf(partItem(reducerGauge)), u"3.0 bar"_s);
    QVERIFY(simulation.pours().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"scenario-2-open"_s));

    // 3. Outlet 1's handle, then the mixer's button: the mixer gives the flow of its pipe and
    // orifice behind the holding reducer, so the meter and check valve above it don't change it.
    const PartItem *sectionItem = partItem(section);
    clickOn(sectionItem, sectionItem->handleTarget(1).center());
    QVERIFY(simulation.isOpen(section, 1));
    clickOn(partItem(mixer), partItem(mixer)->buttonTarget().center());
    QVERIFY(simulation.isOn(mixer));
    QCOMPARE(partItem(mixer)->button(), std::optional<bool>(true));
    const double flow
            = std::sqrt(3 / (lossR(45, 15) + lossR(11, 15) + pipeR(8, 14.4) + orificeR(MixerFlow)));
    VERIFY_NEAR(simulation.fixtureFlow(mixer), flow);
    QCOMPARE(readingOf(partItem(mixer)), flowText(simulation.fixtureFlow(mixer)));
    QVERIFY(pipeItem(pipe.id)->flow() > 0); // from the outlet down to the inlet
    QVERIFY(pipeItem(pipe.id)->arrowCount() >= 1);
    QVERIFY(simulation.pours().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"scenario-3-running"_s));

    // 4. ×60 until a simulated minute has passed, then Pause: the meter counts the mixer's flow
    // over the time that ran.
    const double litres0 = simulation.meterLitres(meter);
    const double elapsed0 = simulation.elapsed();
    press(simulationBar, u"speed60Action"_s);
    QTRY_VERIFY_WITH_TIMEOUT(simulation.elapsed() >= elapsed0 + 60, 5000);
    press(simulationBar, u"pauseAction"_s);
    const double elapsed1 = simulation.elapsed();
    const double litres1 = simulation.meterLitres(meter);
    VERIFY_NEAR(litres1 - litres0, flow * (elapsed1 - elapsed0) / 60);
    QCOMPARE(readingOf(partItem(meter)), litresText(litres1));
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"scenario-4-counted"_s));

    // 5. The meter selected and flipped with Edit → Flip, and another minute: it counts down.
    clickOn(partItem(meter), partItem(meter)->boundingRect().center());
    QCOMPARE(editorScene->selectedPartId(), meter);
    auto *editMenu = window->findChild<QMenu *>(u"editMenu"_s);
    auto *flip = window->findChild<QAction *>(u"flipAction"_s);
    QVERIFY(editMenu && flip && flip->isEnabled());
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, flip);
    QVERIFY(project.part(meter)->flipped);
    QVERIFY(simulation.pours().isEmpty());
    QCOMPARE(simulation.meterLitres(meter), litres1);
    press(simulationBar, u"speed60Action"_s);
    QTRY_VERIFY_WITH_TIMEOUT(simulation.elapsed() >= elapsed1 + 60, 5000);
    press(simulationBar, u"pauseAction"_s);
    const double elapsed2 = simulation.elapsed();
    VERIFY_NEAR(simulation.meterLitres(meter) - litres1, -flow * (elapsed2 - elapsed1) / 60);
    QCOMPARE(readingOf(partItem(meter)), litresText(simulation.meterLitres(meter)));
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"scenario-5-flipped"_s));

    // 6. Outlet 2's handle, with no pipe on it: it pours, shown in red, and the meter counts
    // faster.
    const double meterFlow = simulation.partFlow(meter);
    QVERIFY(meterFlow < 0); // flipped: the water runs against its arrow
    clickOn(sectionItem, sectionItem->handleTarget(2).center());
    QVERIFY(simulation.isOpen(section, 2));
    const QList<Pour> pours = simulation.pours();
    QCOMPARE(pours.size(), 1);
    QCOMPARE(pours.first().id, section);
    QCOMPARE(pours.first().port, u"outlet-2"_s);
    const auto *pour
            = static_cast<TextItem *>(sceneItem(scene(), u"pour:%1/outlet-2"_s.arg(section)));
    QVERIFY(pour);
    QVERIFY(pour->isVisible());
    QCOMPARE(pour->text(), flowText(pours.first().flow));
    QVERIFY(simulation.partFlow(meter) < meterFlow);
    QVERIFY(saveScreenshot(*window, u"f08"_s, u"scenario-6-pour"_s));
}

QTEST_MAIN(TestSimulating)
#include "tst_simulating.moc"
