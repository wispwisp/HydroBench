// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/eventlog.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "app/schematicwindow.h"
#include "app/settings.h"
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
#include <QComboBox>
#include <QDockWidget>
#include <QLabel>
#include <QLineF>
#include <QMenu>
#include <QStatusBar>
#include <QTableWidget>
#include <QTest>
#include <QToolBar>
#include <QTreeWidget>

#include <cmath>
#include <functional>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
// Within 1e-6 of the expected value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-6, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

constexpr int ItemColumn = 0, ArticleColumn = 6; // of the parts list

// What the item shows beside or under it; "" when nothing is shown.
QString readingOf(const PartItem *item)
{
    const TextItem *reading = item ? item->readingItem() : nullptr;
    return reading && reading->isVisible() ? reading->text() : QString();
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

// The results table refreshes on the event loop after a solve; the shot is taken after it has.
bool screenshot(QWidget &widget, const QString &step)
{
    QCoreApplication::processEvents();
    return saveScreenshot(widget, u"f19"_s, step);
}
} // namespace

// The design's scenario (docs/superpowers/specs/2026-12-24-f19-catalog-extension-design.md),
// driven as a user would: palette drags, menus, valve handles, buttons and the pipe tool.
class TestCatalogExtension : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void scenarioMoreGroup();
    void scenarioPistonAgainstDiaphragm();
    void scenarioSixteenAgainstTwenty();
    void scenarioStrainers();
    void scenarioFixturesAndPartsList();

private:
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return m_window->findChild<T *>(name);
    }
    [[nodiscard]] CanvasView *canvas() const { return named<CanvasView>(u"canvasView"_s); }
    [[nodiscard]] PaletteWidget *palette() const { return named<PaletteWidget>(u"paletteTree"_s); }
    [[nodiscard]] QPoint at(QPointF scenePos) const { return viewportPoint(canvas(), scenePos); }
    [[nodiscard]] QString message() const { return m_window->statusBar()->currentMessage(); }
    [[nodiscard]] QStringList groupNames() const;
    [[nodiscard]] PartItem *partItem(const QString &id) const
    {
        return static_cast<PartItem *>(sceneItem(canvas()->scene(), id));
    }
    // The main window itself, not its transient schematic window.
    void activateMainWindow();
    void chooseFromMenu(const QString &menu, const QString &action);
    void chooseLanguage(const QString &code);
    void toggleEngineeringDetails();
    // Clicks Pause on the simulation toolbar, so that only the test's own steps move time.
    void pause();
    void clickNightPressure();
    // Steps a minute at a time until done() holds; false if that takes more than eight simulated
    // hours.
    bool stepUntil(const std::function<bool()> &done);

    // Each drops from the palette and returns the new object's id; "" if nothing was placed.
    QString dropBelowLine(const QString &type, Line line);
    QString dropBetween(const QString &type, const QString &upper, const QString &lower);
    QString dropOnSidePort(const QString &type, const QString &host);
    QString dropManifold(const QString &type, Line line);
    QString dropFixture(const QString &type, double x);
    // The Pipe tool draws each pipe from a click on the outlet and one on the inlet, in the system
    // chosen beside it.
    void drawPipes(const QString &systemName, const QList<std::pair<PortRef, PortRef>> &pipes);

    void click(QPointF scenePos);
    // The scene point over a valve's handle: outlet 0 is a part's own valve, n the one on a
    // manifold section's outlet-<n>.
    [[nodiscard]] QPointF handleOf(const QString &valve, int outlet = 0) const;
    void clickButton(const QString &fixture);
    void clickPipe(const QString &id);
    // Right-clicks the part, pointer first as a user's, and returns its menu; null if none shows.
    QMenu *openPartMenu(const QString &id);
    bool deleteFromMenu(const QString &id);
    // Shuts the machine's outlet valve, then switches it off, so its stop knocks nothing.
    void stopMachine(const QString &section, const QString &machine);

    void openSchematic();
    void closeSchematic();
    [[nodiscard]] QString schematicWarnings() const;
    // The cells of the first parts-list row with that item; empty if there is none.
    [[nodiscard]] QStringList partsRow(const QString &item) const;

    std::unique_ptr<MainWindow> m_window;
};

void TestCatalogExtension::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestCatalogExtension::init()
{
    clearSettings();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
    m_window = std::make_unique<MainWindow>();
    m_window->show();
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
}

void TestCatalogExtension::cleanup()
{
    m_window.reset();
}

QStringList TestCatalogExtension::groupNames() const
{
    QStringList names;
    const QTreeWidget *tree = palette();
    for (int g = 0; tree && g < tree->topLevelItemCount(); ++g)
        names << tree->topLevelItem(g)->text(0);
    return names;
}

void TestCatalogExtension::activateMainWindow()
{
    m_window->activateWindow();
    QVERIFY(QTest::qWaitFor([this] { return QApplication::activeWindow() == m_window.get(); }));
}

void TestCatalogExtension::chooseFromMenu(const QString &menuName, const QString &actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY(menu);
    QVERIFY(action && action->isVisible());
    activateMainWindow();
    // A menu ignores a click where the pointer already was, as after the last click there.
    QTest::mouseMove(m_window.get(), { 1, 1 });
    clickMenuBarItem(*m_window, menu);
    clickMenuItem(menu, action);
    QCoreApplication::processEvents(); // the docks and the palette are laid out on the event loop
}

void TestCatalogExtension::chooseLanguage(const QString &code)
{
    chooseFromMenu(u"languageMenu"_s, u"languageAction_"_s + code);
}

void TestCatalogExtension::toggleEngineeringDetails()
{
    chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
}

void TestCatalogExtension::pause()
{
    auto *bar = named<QToolBar>(u"simulationToolBar"_s);
    auto *action = named<QAction>(u"pauseAction"_s);
    QVERIFY(bar && action);
    QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
    QVERIFY(action->isChecked());
}

void TestCatalogExtension::clickNightPressure()
{
    auto *bar = named<QToolBar>(u"riserToolBar"_s);
    auto *action = named<QAction>(u"nightPressureAction"_s);
    QVERIFY(bar && action);
    QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
}

bool TestCatalogExtension::stepUntil(const std::function<bool()> &done)
{
    Simulation &simulation = m_window->simulation();
    const double start = simulation.elapsed();
    while (!done()) {
        if (simulation.elapsed() - start > 8 * 3600)
            return false;
        simulation.step(60);
    }
    return true;
}

QString TestCatalogExtension::dropBelowLine(const QString &type, Line line)
{
    const Project &project = m_window->project();
    const QList<PlacedPart> &parts = project.lineParts(line);
    const double bottom
            = parts.isEmpty() ? Board::RiserBottom : project.partRect(parts.last().id).bottom();
    const double axis = line == Line::Cold ? Board::ColdAxis : Board::HotAxis;
    const int before = int(parts.size());
    dropPart(canvas(), palette(), type, at({ axis, bottom + 60 }));
    const QList<PlacedPart> &after = project.lineParts(line);
    return after.size() == before + 1 && after.last().type == type ? after.last().id : QString();
}

QString TestCatalogExtension::dropBetween(const QString &type, const QString &upper,
                                          const QString &lower)
{
    const Project &project = m_window->project();
    const double y = (project.partRect(upper).bottom() + project.partRect(lower).top()) / 2;
    const double axis = project.portPosition(upper, u"out"_s).x();
    const QStringList before = project.partIds();
    dropPart(canvas(), palette(), type, at({ axis, y }));
    for (const QString &id : project.partIds()) {
        if (!before.contains(id))
            return id;
    }
    return {};
}

QString TestCatalogExtension::dropOnSidePort(const QString &type, const QString &host)
{
    const Project &project = m_window->project();
    dropPart(canvas(), palette(), type, at(project.portPosition(host, u"side"_s) + QPointF(40, 0)));
    const PlacedPart *side = project.sidePart(host);
    return side && side->type == type ? side->id : QString();
}

QString TestCatalogExtension::dropManifold(const QString &type, Line line)
{
    const Project &project = m_window->project();
    const bool cap = type == u"manifold-cap"_s;
    const int index = int(project.manifold(line).size());
    const QRectF rect = cap ? project.rectIfPlaced(type, { .line = line })
                            : project.rectIfPlaced(type, { .line = line, .index = index });
    dropPart(canvas(), palette(), type, at(rect.center()));
    if (cap) {
        const PlacedPart *end = project.manifoldEnd(line);
        return end ? end->id : QString();
    }
    const QList<PlacedPart> &sections = project.manifold(line);
    return sections.size() == index + 1 ? sections.last().id : QString();
}

QString TestCatalogExtension::dropFixture(const QString &type, double x)
{
    const Project &project = m_window->project();
    const int before = int(project.fixtures().size());
    dropPart(canvas(), palette(), type, at({ x, Board::FloorY - 60 }));
    const QList<PlacedFixture> &fixtures = project.fixtures();
    return fixtures.size() == before + 1 && fixtures.last().type == type ? fixtures.last().id
                                                                         : QString();
}

void TestCatalogExtension::drawPipes(const QString &systemName,
                                     const QList<std::pair<PortRef, PortRef>> &pipes)
{
    const Project &project = m_window->project();
    auto *mainBar = named<QToolBar>(u"mainToolBar"_s);
    auto *systems = named<QComboBox>(u"newPipeSystemCombo"_s);
    auto *pipeAction = named<QAction>(u"pipeAction"_s);
    auto *scene = m_window->findChild<EditorScene *>();
    QVERIFY(mainBar && systems && pipeAction && scene);
    if (systems->currentText() != systemName)
        chooseComboItem(systems, systemName);
    QCOMPARE(systems->currentText(), systemName);
    QTest::mouseClick(mainBar->widgetForAction(pipeAction), Qt::LeftButton);
    QVERIFY(scene->pipeTool());
    for (const auto &[outlet, inlet] : pipes) {
        click(project.portPosition(outlet.id, outlet.port));
        click(project.portPosition(inlet.id, inlet.port));
        QVERIFY(project.pipeOn(inlet));
    }
    QTest::mouseClick(mainBar->widgetForAction(pipeAction), Qt::LeftButton);
    QVERIFY(!scene->pipeTool());
}

void TestCatalogExtension::click(QPointF scenePos)
{
    QTest::mouseClick(canvas()->viewport(), Qt::LeftButton, {}, at(scenePos));
}

QPointF TestCatalogExtension::handleOf(const QString &valve, int outlet) const
{
    const PartItem *item = partItem(valve);
    return item->mapToScene(item->handleTarget(outlet).center());
}

void TestCatalogExtension::clickButton(const QString &fixture)
{
    const PartItem *item = partItem(fixture);
    QVERIFY(item);
    click(item->mapToScene(item->buttonTarget().center()));
}

void TestCatalogExtension::clickPipe(const QString &id)
{
    click(middleOfLongest(m_window->project().pipeRoutes().value(id)));
    QCOMPARE(m_window->findChild<EditorScene *>()->selectedPipeId(), id);
}

QMenu *TestCatalogExtension::openPartMenu(const QString &id)
{
    const QPoint point = at(m_window->project().partRect(id).center());
    QTest::mouseMove(canvas()->viewport(), point);
    QTest::mouseClick(canvas()->viewport(), Qt::RightButton, {}, point);
    auto *menu = named<QMenu>(u"partContextMenu"_s);
    return menu && QTest::qWaitFor([&] { return menu->isVisible(); }) ? menu : nullptr;
}

bool TestCatalogExtension::deleteFromMenu(const QString &id)
{
    QMenu *menu = openPartMenu(id);
    if (!menu)
        return false;
    clickMenuItem(menu, named<QAction>(u"deleteAction"_s));
    return !m_window->project().part(id);
}

void TestCatalogExtension::stopMachine(const QString &section, const QString &machine)
{
    Simulation &simulation = m_window->simulation();
    click(handleOf(section, 1));
    QVERIFY(!simulation.isOpen(section, 1));
    QVERIFY(simulation.fixtureFlow(machine) < MinShownFlow);
    clickButton(machine);
    QVERIFY(!simulation.isOn(machine));
    QVERIFY(simulation.leaks().isEmpty());
}

void TestCatalogExtension::openSchematic()
{
    chooseFromMenu(u"viewMenu"_s, u"schematicAction"_s);
    auto *window = named<SchematicWindow>(u"schematicWindow"_s);
    QVERIFY(window && window->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(window));
}

void TestCatalogExtension::closeSchematic()
{
    chooseFromMenu(u"viewMenu"_s, u"schematicAction"_s);
    QVERIFY(!named<SchematicWindow>(u"schematicWindow"_s)->isVisible());
    activateMainWindow();
}

QString TestCatalogExtension::schematicWarnings() const
{
    const auto *label = named<QLabel>(u"schematicWarnings"_s);
    return label ? label->text() : QString();
}

QStringList TestCatalogExtension::partsRow(const QString &item) const
{
    QStringList cells;
    const auto *table = named<QTableWidget>(u"partsTable"_s);
    for (int r = 0; table && r < table->rowCount(); ++r) {
        if (table->item(r, ItemColumn)->text() != item)
            continue;
        for (int column = 0; column < table->columnCount(); ++column)
            cells << table->item(r, column)->text();
        break;
    }
    return cells;
}

// 1. Details off, the palette is today's; on, More follows Leak protection with its three parts.
// A piston reducer dragged from it stays on the board when the details go off again.
void TestCatalogExtension::scenarioMoreGroup()
{
    const QStringList todaysGroups{ u"Valves"_s,          u"Filter and meter"_s,
                                    u"Pressure"_s,        u"Tees and manifolds"_s,
                                    u"Leak protection"_s, u"Fixtures"_s };
    const QStringList moreIds{ u"piston-reducer"_s, u"self-cleaning-strainer"_s, u"pulse-meter"_s };
    pause();
    PaletteWidget *tree = palette();
    QVERIFY(tree);
    QCOMPARE(groupNames(), todaysGroups);
    for (const QString &id : moreIds)
        QVERIFY(!paletteItem(tree, id));
    // A shut ball valve at the top, so the reducer below it pours nothing.
    const Project &project = m_window->project();
    const QString valve = dropBelowLine(u"ball-valve"_s, Line::Cold);
    QVERIFY(!valve.isEmpty());

    toggleEngineeringDetails();
    QVERIFY(named<QAction>(u"engineeringDetailsAction"_s)->isChecked());
    QStringList withMore = todaysGroups;
    withMore.insert(withMore.indexOf(u"Leak protection"_s) + 1, u"More"_s);
    QCOMPARE(groupNames(), withMore);
    const int moreIndex = int(withMore.indexOf(u"More"_s));
    QTreeWidgetItem *more = tree->topLevelItem(moreIndex);
    QVERIFY(more->isExpanded());
    QCOMPARE(more->childCount(), int(moreIds.size()));
    for (int i = 0; i < moreIds.size(); ++i) {
        const QTreeWidgetItem *item = more->child(i);
        QCOMPARE(item->data(0, PaletteWidget::ItemIdRole).toString(), moreIds[i]);
        QVERIFY(!item->icon(0).isNull());
        const PartType *type = embeddedCatalog().part(moreIds[i]);
        QVERIFY(type);
        QVERIFY2(item->toolTip(0).contains(type->name), qPrintable(item->toolTip(0)));
        QVERIFY2(item->toolTip(0).contains(type->description), qPrintable(item->toolTip(0)));
    }

    const QString piston = dropBelowLine(u"piston-reducer"_s, Line::Cold);
    QVERIFY(!piston.isEmpty());
    QCOMPARE(project.designation(piston), u"PRV1"_s);
    QVERIFY(m_window->simulation().leaks().isEmpty());

    struct Texts
    {
        QString code, title, piston;
    };
    const QList<Texts> languages{
        { u"en"_s, u"More"_s, u"Piston pressure reducer\ncheaper, minds dirt"_s },
        { u"ru"_s, u"Ещё"_s, u"Поршневой редуктор давления\nдешевле, боится грязи"_s },
        { u"kk"_s, u"Тағы"_s, u"Поршеньді қысым редукторы\nарзанырақ, ластан қорқады"_s },
    };
    for (const Texts &texts : languages) {
        chooseLanguage(texts.code);
        more = tree->topLevelItem(moreIndex);
        QCOMPARE(more->text(0), texts.title);
        QCOMPARE(paletteItem(tree, u"piston-reducer"_s)->text(0), texts.piston);
        tree->scrollToItem(more, QAbstractItemView::PositionAtTop);
        QVERIFY(screenshot(*m_window, u"more-"_s + texts.code));
    }
    chooseLanguage(u"en"_s);

    toggleEngineeringDetails();
    QVERIFY(!named<QAction>(u"engineeringDetailsAction"_s)->isChecked());
    QCOMPARE(groupNames(), todaysGroups);
    for (const QString &id : moreIds)
        QVERIFY(!paletteItem(tree, id));
    QVERIFY(project.part(piston));
    QCOMPARE(project.part(piston)->type, u"piston-reducer"_s);
    QVERIFY(partItem(piston));
}

// 2. Dirt from the riser fouls a piston reducer above the strainer: at night its gauge shows the
// riser's 7.5 bar. A diaphragm reducer in its place, and a piston reducer below the strainer, keep
// 3.0 after as much water. The schematic warns about the first and not the last.
void TestCatalogExtension::scenarioPistonAgainstDiaphragm()
{
    pause();
    toggleEngineeringDetails();
    Project &project = m_window->project();
    Simulation &simulation = m_window->simulation();

    // The cold line: ball valve, piston reducer with a 0–10 gauge, Y-strainer, meter, check valve,
    // a manifold with its cap, and the washing machine on outlet 1.
    QStringList cold;
    for (const QString &type :
         { u"ball-valve"_s, u"piston-reducer"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s })
        cold << dropBelowLine(type, Line::Cold);
    QVERIFY(!cold.contains(QString()));
    const QString &valve = cold[0];
    const QString &piston = cold[1];
    const QString &strainer = cold[2];
    const QString &meter = cold[3];
    const QString gauge = dropOnSidePort(u"gauge-10"_s, piston);
    QVERIFY(!gauge.isEmpty());
    const QString section = dropManifold(u"manifold-2"_s, Line::Cold);
    QVERIFY(!section.isEmpty());
    QVERIFY(!dropManifold(u"manifold-cap"_s, Line::Cold).isEmpty());
    const QString machine = dropFixture(u"washing-machine"_s, 400);
    QVERIFY(!machine.isEmpty());
    drawPipes(u"PPR pipe 20 (welded)"_s,
              { { { section, u"outlet-1"_s }, { machine, u"cold"_s } } });
    if (QTest::currentTestFailed())
        return;
    click(handleOf(valve));
    click(handleOf(section, 1));
    QVERIFY(simulation.isOpen(valve));
    QVERIFY(simulation.isOpen(section, 1));
    QCOMPARE(project.designation(piston), u"PRV1"_s);
    QVERIFY(simulation.dirtReaches(piston));

    openSchematic();
    QVERIFY2(schematicWarnings().contains(
                     u"⚠ PRV1: dirt reaches the piston reducer, no strainer before it"_s),
             qPrintable(schematicWarnings()));
    QVERIFY(screenshot(*named<SchematicWindow>(u"schematicWindow"_s), u"schematic-warning"_s));
    closeSchematic();

    // Past 600 L it no longer holds its setting.
    clickButton(machine);
    QVERIFY(simulation.isOn(machine));
    QVERIFY(simulation.fixtureFlow(machine) > MinShownFlow);
    QVERIFY(stepUntil([&] { return simulation.isFouled(piston); }));
    QVERIFY(simulation.fouling(piston) >= 600 - 1e-6);
    QCOMPARE(message(), u"PRV1 no longer holds its setting: dirt from the riser got into it"_s);
    QVERIFY(screenshot(*m_window, u"piston-fouled"_s));

    stopMachine(section, machine);
    clickNightPressure();
    QVERIFY(simulation.isNightPressure());
    QCOMPARE(readingOf(partItem(gauge)), u"7.5 bar"_s);
    QVERIFY(simulation.leaks().isEmpty());
    QVERIFY(screenshot(*m_window, u"piston-night"_s));
    clickNightPressure();
    QVERIFY(!simulation.isNightPressure());

    // A diaphragm reducer in its place, with a gauge, after as much water still holds 3.0 at night.
    QVERIFY(deleteFromMenu(piston));
    QVERIFY(!project.part(gauge));
    const QString diaphragm = dropBetween(u"reducer"_s, valve, strainer);
    QVERIFY(!diaphragm.isEmpty());
    QCOMPARE(project.lineParts(Line::Cold).at(1).id, diaphragm);
    QCOMPARE(project.designation(diaphragm), u"PRV1"_s);
    const QString diaphragmGauge = dropOnSidePort(u"gauge-10"_s, diaphragm);
    QVERIFY(!diaphragmGauge.isEmpty());
    click(handleOf(section, 1));
    clickButton(machine);
    QVERIFY(simulation.fixtureFlow(machine) > MinShownFlow);
    double from = simulation.meterLitres(meter);
    QVERIFY(stepUntil([&] { return simulation.meterLitres(meter) - from > 600; }));
    QVERIFY(simulation.dirtReaches(diaphragm));
    QVERIFY(!simulation.isFouled(diaphragm));
    stopMachine(section, machine);
    clickNightPressure();
    QVERIFY(simulation.isNightPressure());
    QCOMPARE(readingOf(partItem(diaphragmGauge)), u"3.0 bar"_s);
    QVERIFY(screenshot(*m_window, u"diaphragm-night"_s));
    clickNightPressure();

    // A piston reducer below the strainer: the strainer catches the dirt first.
    QVERIFY(deleteFromMenu(diaphragm));
    const QString below = dropBetween(u"piston-reducer"_s, strainer, meter);
    QVERIFY(!below.isEmpty());
    QCOMPARE(project.lineParts(Line::Cold).at(2).id, below);
    QVERIFY(!simulation.dirtReaches(below));
    const QString belowGauge = dropOnSidePort(u"gauge-10"_s, below);
    QVERIFY(!belowGauge.isEmpty());
    click(handleOf(section, 1));
    clickButton(machine);
    QVERIFY(simulation.fixtureFlow(machine) > MinShownFlow);
    from = simulation.meterLitres(meter);
    QVERIFY(stepUntil([&] { return simulation.meterLitres(meter) - from > 600; }));
    QCOMPARE(simulation.fouling(below), 0.0);
    QVERIFY(!simulation.isFouled(below));
    stopMachine(section, machine);
    clickNightPressure();
    QVERIFY(simulation.isNightPressure());
    QCOMPARE(readingOf(partItem(belowGauge)), u"3.0 bar"_s);

    openSchematic();
    QVERIFY2(!schematicWarnings().contains(u"dirt reaches"_s), qPrintable(schematicWarnings()));
    closeSchematic();
}

// 3. The kitchen mixer on 8 m of metal-plastic 16 gives a flow; both pipes switched to
// metal-plastic 20 in the properties panel give it more.
void TestCatalogExtension::scenarioSixteenAgainstTwenty()
{
    pause();
    Project &project = m_window->project();
    Simulation &simulation = m_window->simulation();
    QStringList valves;
    QStringList sections;
    for (const Line line : { Line::Cold, Line::Hot }) {
        valves << dropBelowLine(u"ball-valve"_s, line);
        sections << dropManifold(u"manifold-2"_s, line);
        QVERIFY(!dropManifold(u"manifold-cap"_s, line).isEmpty());
    }
    QVERIFY(!valves.contains(QString()) && !sections.contains(QString()));
    const QString mixer = dropFixture(u"kitchen-mixer"_s, 300);
    QVERIFY(!mixer.isEmpty());
    drawPipes(u"Metal-plastic pipe 16 (compression)"_s,
              { { { sections[0], u"outlet-1"_s }, { mixer, u"cold"_s } },
                { { sections[1], u"outlet-1"_s }, { mixer, u"hot"_s } } });
    if (QTest::currentTestFailed())
        return;
    const QStringList pipes{ project.pipeOn({ mixer, u"cold"_s })->id,
                             project.pipeOn({ mixer, u"hot"_s })->id };
    for (const QString &pipe : pipes) {
        QCOMPARE(project.pipe(pipe)->system, u"mp-16"_s);
        QCOMPARE(project.pipe(pipe)->length, 8.0);
    }
    for (int i = 0; i < 2; ++i) {
        click(handleOf(valves[i]));
        click(handleOf(sections[i], 1));
        QVERIFY(simulation.isOpen(valves[i]));
        QVERIFY(simulation.isOpen(sections[i], 1));
    }
    clickButton(mixer);
    QVERIFY(simulation.isOn(mixer));
    const double sixteen = simulation.fixtureFlow(mixer);
    QVERIFY(sixteen > MinShownFlow);
    QVERIFY(screenshot(*m_window, u"pipes-16"_s));

    for (const QString &pipe : pipes) {
        clickPipe(pipe);
        chooseComboItem(named<QComboBox>(u"pipeSystemCombo"_s),
                        u"Metal-plastic pipe 20 (compression)"_s);
        QCOMPARE(project.pipe(pipe)->system, u"mp-20"_s);
    }
    QVERIFY(simulation.isOn(mixer));
    const double twenty = simulation.fixtureFlow(mixer);
    QVERIFY2(twenty > sixteen, qPrintable(u"%1 against %2 L/min"_s.arg(twenty).arg(sixteen)));
    QVERIFY(screenshot(*m_window, u"pipes-20"_s));
}

// 4. A dirty Y-strainer isn't cleaned with the water on; with the ball valve above shut it is. A
// self-cleaning strainer in its place is flushed with the water on, and its gauge reads its inlet.
void TestCatalogExtension::scenarioStrainers()
{
    pause();
    toggleEngineeringDetails();
    Project &project = m_window->project();
    Simulation &simulation = m_window->simulation();
    QStringList cold;
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s })
        cold << dropBelowLine(type, Line::Cold);
    QVERIFY(!cold.contains(QString()));
    const QString &valve = cold[0];
    const QString &strainer = cold[1];
    const QString &meter = cold[2];
    const QString section = dropManifold(u"manifold-2"_s, Line::Cold);
    QVERIFY(!section.isEmpty());
    QVERIFY(!dropManifold(u"manifold-cap"_s, Line::Cold).isEmpty());
    const QString machine = dropFixture(u"washing-machine"_s, 400);
    QVERIFY(!machine.isEmpty());
    drawPipes(u"PPR pipe 20 (welded)"_s,
              { { { section, u"outlet-1"_s }, { machine, u"cold"_s } } });
    if (QTest::currentTestFailed())
        return;
    click(handleOf(valve));
    click(handleOf(section, 1));
    clickButton(machine);
    QVERIFY(simulation.fixtureFlow(machine) > MinShownFlow);
    QVERIFY(stepUntil([&] { return simulation.caught(strainer) > 300; }));
    QCOMPARE(project.designation(strainer), u"F1"_s);

    // With the water on, Clean is refused and the dirt stays.
    const double dirt = simulation.caught(strainer);
    QMenu *menu = openPartMenu(strainer);
    QVERIFY(menu);
    auto *clean = named<QAction>(u"cleanStrainerAction"_s);
    QVERIFY(clean && clean->isEnabled());
    clickMenuItem(menu, clean);
    QCOMPARE(message(), u"Shut the water above F1 first"_s);
    QCOMPARE(simulation.caught(strainer), dirt);
    QVERIFY(screenshot(*m_window, u"strainer-refused"_s));

    // The ball valve above shut: it is cleaned.
    click(handleOf(valve));
    QVERIFY(!simulation.isOpen(valve));
    QVERIFY(simulation.isWaterOff(strainer));
    menu = openPartMenu(strainer);
    QVERIFY(menu);
    clickMenuItem(menu, clean);
    QCOMPARE(simulation.caught(strainer), 0.0);
    click(handleOf(valve));
    QVERIFY(simulation.isOpen(valve));

    // A self-cleaning strainer in its place is flushed with the water on.
    QVERIFY(deleteFromMenu(strainer));
    const QString flushing = dropBetween(u"self-cleaning-strainer"_s, valve, meter);
    QVERIFY(!flushing.isEmpty());
    QCOMPARE(project.designation(flushing), u"F1"_s);
    QCOMPARE(simulation.catcher(Line::Cold), flushing);
    QVERIFY(stepUntil([&] { return simulation.caught(flushing) > 300; }));
    QVERIFY(!simulation.isWaterOff(flushing));
    menu = openPartMenu(flushing);
    QVERIFY(menu);
    auto *flush = named<QAction>(u"flushStrainerAction"_s);
    QVERIFY(flush && flush->isEnabled());
    clickMenuItem(menu, flush);
    QCOMPARE(simulation.caught(flushing), 0.0);
    QVERIFY(simulation.fixtureFlow(machine) > MinShownFlow);
    const auto *log = m_window->findChild<EventLog *>();
    QVERIFY(log);
    const auto *table = log->findChild<QTableWidget *>(u"logTable"_s);
    QVERIFY(table && table->rowCount() > 0);
    QCOMPARE(table->item(table->rowCount() - 1, 1)->text(), u"F1 flushed"_s);

    // Its own gauge reads the pressure at its inlet, before the mesh.
    const double inlet = simulation.pressure(flushing, u"in"_s);
    QVERIFY(inlet > simulation.pressure(flushing, u"out"_s));
    VERIFY_NEAR(simulation.gaugeReading(flushing), inlet);
    QCOMPARE(readingOf(partItem(flushing)), pressureText(inlet));
    VERIFY_NEAR(partItem(flushing)->needle(), inlet / 10);
    QVERIFY(screenshot(*m_window, u"strainer-flushed"_s));
}

// 5. The bidet and the shower placed and piped, each giving water, and the parts list with Valtec
// for the new items.
void TestCatalogExtension::scenarioFixturesAndPartsList()
{
    pause();
    toggleEngineeringDetails();
    Project &project = m_window->project();
    Simulation &simulation = m_window->simulation();
    QStringList valves;
    for (const QString &type : { u"ball-valve"_s, u"self-cleaning-strainer"_s, u"pulse-meter"_s }) {
        const QString id = dropBelowLine(type, Line::Cold);
        QVERIFY2(!id.isEmpty(), qPrintable(type));
        if (type == u"ball-valve"_s)
            valves << id;
    }
    valves << dropBelowLine(u"ball-valve"_s, Line::Hot);
    QStringList sections;
    for (const Line line : { Line::Cold, Line::Hot }) {
        sections << dropManifold(u"manifold-2"_s, line);
        QVERIFY(!dropManifold(u"manifold-cap"_s, line).isEmpty());
    }
    QVERIFY(!valves.contains(QString()) && !sections.contains(QString()));
    const QString bidet = dropFixture(u"bidet"_s, 300);
    const QString shower = dropFixture(u"shower"_s, 560);
    QVERIFY(!bidet.isEmpty() && !shower.isEmpty());
    drawPipes(u"PPR pipe 25 (welded)"_s,
              { { { sections[0], u"outlet-1"_s }, { bidet, u"cold"_s } },
                { { sections[1], u"outlet-1"_s }, { bidet, u"hot"_s } } });
    drawPipes(u"Metal-plastic pipe 20 (compression)"_s,
              { { { sections[0], u"outlet-2"_s }, { shower, u"cold"_s } },
                { { sections[1], u"outlet-2"_s }, { shower, u"hot"_s } } });
    if (QTest::currentTestFailed())
        return;
    for (const QString &port : { u"cold"_s, u"hot"_s }) {
        QCOMPARE(project.pipeOn({ bidet, port })->system, u"ppr-25"_s);
        QCOMPARE(project.pipeOn({ shower, port })->system, u"mp-20"_s);
    }
    for (int i = 0; i < 2; ++i) {
        click(handleOf(valves[i]));
        for (const int outlet : { 1, 2 })
            click(handleOf(sections[i], outlet));
    }
    for (const QString &fixture : { bidet, shower }) {
        clickButton(fixture);
        QVERIFY(simulation.isOn(fixture));
        QVERIFY2(simulation.fixtureFlow(fixture) > MinShownFlow, qPrintable(fixture));
    }
    QVERIFY(simulation.leaks().isEmpty());
    QVERIFY(screenshot(*m_window, u"fixtures"_s));

    chooseFromMenu(u"viewMenu"_s, u"partsListAction"_s);
    QVERIFY(named<QDockWidget>(u"partsListDock"_s)->isVisible());
    auto *brands = named<QComboBox>(u"plumbingBrandCombo"_s);
    QVERIFY(brands && brands->isVisible());
    chooseComboItem(brands, u"Valtec"_s);
    QCOMPARE(brands->currentText(), u"Valtec"_s);
    const QList<std::pair<QString, QString>> articles{
        { u"Self-cleaning strainer ½″"_s, u"VT.389.N.04"_s },
        { u"Water meter with pulse output ¾″"_s, u"VLF-15U-IL.110"_s },
        { u"PPR pipe 25 (welded)"_s, u"VTp.700.FB20.25"_s },
        { u"Metal-plastic pipe 20 (compression)"_s, u"V2020.100"_s },
    };
    for (const auto &[item, article] : articles)
        QCOMPARE(partsRow(item).value(ArticleColumn), article);
    QVERIFY(screenshot(*m_window, u"partslist-valtec"_s));
    // The pipes' rows are further down the list.
    auto *table = named<QTableWidget>(u"partsTable"_s);
    const QList<QTableWidgetItem *> pipeRows
            = table->findItems(u"PPR pipe 25 (welded)"_s, Qt::MatchExactly);
    QVERIFY(!pipeRows.isEmpty());
    table->scrollToItem(pipeRows.first(), QAbstractItemView::PositionAtTop);
    QVERIFY(screenshot(*m_window, u"partslist-valtec-pipes"_s));
}

QTEST_MAIN(TestCatalogExtension)
#include "tst_catalogextension.moc"
