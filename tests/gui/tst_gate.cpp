// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/pressuretestpanel.h"
#include "app/sceneitems.h"
#include "app/settings.h"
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
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
#include <array>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// Every part with its spot and values, in board order: equal text means an equal model.
QStringList snapshot(const Project &project)
{
    QStringList lines;
    for (const QString &id : project.partIds()) {
        const PlacedPart *part = project.part(id);
        const Spot spot = project.spot(id).value_or(Spot{});
        lines << u"%1 %2 flip=%3 sp=%4 line=%5 index=%6 host=%7 x=%8"_s.arg(
                id, part->type, QString::number(part->flipped), QString::number(part->setPoint),
                QString::number(static_cast<int>(spot.line)), QString::number(spot.index),
                spot.host, QString::number(spot.x));
    }
    return lines;
}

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
} // namespace

class TestGate : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void everyEditAsks();
    void viewingNeverAsks();
    void refusedDropLeavesNoPreview();
    void lettingThroughWorks();
    void refusedDropPutsShiftedPartsBack();
    void refusedJointEditPutsTheComboBack();
    void fixtureAndPipeEditsAskTheGate();
    void refusedPipeEditPutsThePanelBack();
    void saveAsksTheGate();
    void newAndOpenAskTheGate();
    void openRecentAsksTheGate();
    void pressureTestActionsAsk();
    void addPipeTellsTheGateItsSystem();
    void speedAsksTheGate();

private:
    [[nodiscard]] QPoint at(QPointF scenePos) const { return viewportPoint(canvas, scenePos); }
    [[nodiscard]] QPoint centreOf(const QString &id) const
    {
        return at(window->project().partRect(id).center());
    }
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    [[nodiscard]] QList<PartItem *> previews() const; // the part items with an empty id
    [[nodiscard]] bool nothingShifted() const; // every placed part's item on the model's rect
    // Checks that the gate was asked exactly once, for the kind, and that the status bar says why.
    // Stores the action in *action.
    void askedOnce(UserAction::Kind kind, UserAction *action);

    RecordingGate gate;
    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QList<PartItem *> TestGate::previews() const
{
    QList<PartItem *> result;
    for (QGraphicsItem *item : scene->items()) {
        auto *part = dynamic_cast<PartItem *>(item);
        if (part && part->data(PartItem::IdKey).toString().isEmpty())
            result << part;
    }
    return result;
}

bool TestGate::nothingShifted() const
{
    const Project &project = window->project();
    return std::ranges::all_of(project.partIds(), [&](const QString &id) {
        return sceneItem(scene, id)->sceneBoundingRect() == project.partRect(id);
    });
}

void TestGate::askedOnce(UserAction::Kind kind, UserAction *action)
{
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked.first().kind, kind);
    *action = gate.asked.first();
    gate.asked.clear();
    QCOMPARE(message(), u"Not now."_s);
    window->statusBar()->clearMessage();
}

void TestGate::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestGate::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    gate = RecordingGate();
    window = std::make_unique<MainWindow>();
    window->setActionGate(&gate);
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = window->findChild<PaletteWidget *>(u"paletteTree"_s);
    QVERIFY(palette);
}

void TestGate::cleanup()
{
    window.reset();
}

void TestGate::everyEditAsks()
{
    Project &project = window->project();
    gate.answer = u"Not now."_s;

    // A drop.
    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    UserAction action;
    askedOnce(UserAction::Kind::PlacePart, &action);
    QCOMPARE(action.type, u"meter"_s);
    QCOMPARE(action.spot, (Spot{ .line = Line::Cold, .index = 0 }));
    QVERIFY(project.partIds().isEmpty());

    // A mouse move: the strainer goes below the meter.
    const QString valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString strainer = add(project, u"y-strainer"_s, { .line = Line::Cold, .index = 1 });
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 2 });
    const QString check = add(project, u"check-valve"_s, { .line = Line::Cold, .index = 3 });
    QVERIFY(!valve.isEmpty() && !strainer.isEmpty() && !meter.isEmpty() && !check.isEmpty());
    QStringList before = snapshot(project);
    const double belowMeter
            = (project.partRect(meter).bottom() + project.partRect(check).top()) / 2;
    mouseDrag(canvas->viewport(), centreOf(strainer), at({ Board::ColdAxis, belowMeter }));
    askedOnce(UserAction::Kind::MovePart, &action);
    QCOMPARE(action.id, strainer);
    QCOMPARE(action.spot, (Spot{ .line = Line::Cold, .index = 2 }));
    QCOMPARE(snapshot(project), before);

    // The Delete key, after a click that gives the canvas focus.
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, centreOf(meter));
    QCOMPARE(scene->selectedPartId(), meter);
    QVERIFY(gate.asked.isEmpty());
    QTest::keyClick(canvas, Qt::Key_Delete);
    askedOnce(UserAction::Kind::DeletePart, &action);
    QCOMPARE(action.id, meter);
    QCOMPARE(snapshot(project), before);

    // Edit -> Flip.
    auto *editMenu = window->findChild<QMenu *>(u"editMenu"_s);
    auto *flip = window->findChild<QAction *>(u"flipAction"_s);
    QVERIFY(editMenu && flip && flip->isEnabled());
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, flip);
    askedOnce(UserAction::Kind::FlipPart, &action);
    QCOMPARE(action.id, meter);
    QCOMPARE(snapshot(project), before);

    // A set point edit.
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 4 });
    scene->select(reducer);
    before = snapshot(project);
    auto *spin = window->findChild<QDoubleSpinBox *>(u"setPointSpin"_s);
    QVERIFY(spin);
    spin->setFocus();
    spin->selectAll();
    QTest::keyClicks(spin, u"4.5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    askedOnce(UserAction::Kind::EditPart, &action);
    QCOMPARE(action.id, reducer);
    QCOMPARE(snapshot(project), before);

    // Ctrl+Z, after an edit made with the gate off.
    gate.answer.clear();
    dropPart(canvas, palette, u"ball-valve"_s, at({ Board::HotAxis, 300 }));
    QCOMPARE(window->undoStack().count(), 1);
    before = snapshot(project);
    gate.asked.clear();
    gate.answer = u"Not now."_s;
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    askedOnce(UserAction::Kind::Undo, &action);
    QCOMPARE(snapshot(project), before);
    QCOMPARE(window->undoStack().index(), 1);

    // Ctrl+Shift+Z, after an undo made with the gate off.
    gate.answer.clear();
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(window->undoStack().index(), 0);
    before = snapshot(project);
    gate.asked.clear();
    gate.answer = u"Not now."_s;
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"gate-refused"_s));
    askedOnce(UserAction::Kind::Redo, &action);
    QCOMPARE(snapshot(project), before);
    QCOMPARE(window->undoStack().index(), 0);
}

void TestGate::saveAsksTheGate()
{
    gate.answer = u"Not now."_s;
    for (const char *name : { "saveAction", "saveAsAction" }) {
        auto *action = window->findChild<QAction *>(QString::fromLatin1(name));
        QVERIFY2(action, name);
        action->trigger(); // a dialog opening here would block: a refusal shows none
        QVERIFY(!QApplication::activeModalWidget());
        UserAction asked;
        askedOnce(UserAction::Kind::Save, &asked);
    }
}

void TestGate::newAndOpenAskTheGate()
{
    Project &project = window->project();
    add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QStringList before = snapshot(project);
    gate.answer = u"Not now."_s;
    const std::array<std::pair<const char *, UserAction::Kind>, 2> actions
            = { { { "newAction", UserAction::Kind::New },
                  { "openAction", UserAction::Kind::Open } } };
    for (const auto &[name, kind] : actions) {
        auto *action = window->findChild<QAction *>(QString::fromLatin1(name));
        QVERIFY2(action, name);
        action->trigger(); // a prompt or dialog opening here would block: a refusal shows none
        QVERIFY(!QApplication::activeModalWidget());
        UserAction asked;
        askedOnce(kind, &asked);
    }
    QCOMPARE(snapshot(project), before);
    QCOMPARE(window->undoStack().count(), 0);
}

void TestGate::openRecentAsksTheGate()
{
    Settings::saveRecentFiles({ u"/nonexistent/a.hydro"_s });
    window = std::make_unique<MainWindow>();
    window->setActionGate(&gate);
    window->show();
    Settings::saveRecentFiles({});
    Project &project = window->project();
    add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QStringList before = snapshot(project);
    gate.answer = u"Not now."_s;
    auto *recent = window->findChild<QMenu *>(u"recentMenu"_s);
    QVERIFY(recent && recent->actions().size() == 1);
    recent->actions().first()->trigger(); // a prompt or error opening here would block
    QVERIFY(!QApplication::activeModalWidget());
    UserAction asked;
    askedOnce(UserAction::Kind::Open, &asked);
    QCOMPARE(snapshot(project), before);
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(recent->actions().size(), 1);
}

void TestGate::pressureTestActionsAsk()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    // A cold line ready for the test once plugged, with the pump on the tee's side: a ball valve,
    // the tee, a manifold-2 with a cap, and a washing machine piped from outlet 1.
    add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString tee = add(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
    const QString section = add(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    add(project, u"manifold-cap"_s, { .line = Line::Cold });
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { section, u"outlet-1"_s }, { machine, u"cold"_s }, u"ppr-20"_s, 8 });
    auto *bar = window->findChild<QToolBar *>(u"pressureTestToolBar"_s);
    auto *mode = window->findChild<QAction *>(u"pressureTestAction"_s);
    QVERIFY(bar && mode);
    UserAction asked;

    gate.answer = u"Not now."_s;
    QTest::mouseClick(bar->widgetForAction(mode), Qt::LeftButton);
    askedOnce(UserAction::Kind::PressureTest, &asked);
    QVERIFY(asked.on);
    QVERIFY(!simulation.isTestMode());
    QVERIFY(!mode->isChecked());
    gate.answer.clear();
    QTest::mouseClick(bar->widgetForAction(mode), Qt::LeftButton);
    QVERIFY(simulation.isTestMode());
    gate.asked.clear();

    auto *panel = window->findChild<PressureTestPanel *>(u"pressureTestPanel"_s);
    QVERIFY(panel);
    QSignalSpy attachPressed(panel, &PressureTestPanel::attachPumpPressed);
    // A click on the panel's button that the gate refuses: it is asked once, for the kind.
    const auto refusedClick = [&](const QString &name, UserAction::Kind kind) {
        auto *button = panel->findChild<QPushButton *>(name);
        QVERIFY2(button && button->isVisible(), qPrintable(name));
        gate.answer = u"Not now."_s;
        QTest::mouseClick(button, Qt::LeftButton);
        UserAction refused;
        askedOnce(kind, &refused);
        gate.answer.clear();
    };
    // A click the gate lets through.
    const auto click = [&](const QString &name) {
        auto *button = panel->findChild<QPushButton *>(name);
        QVERIFY2(button && button->isVisible(), qPrintable(name));
        QTest::mouseClick(button, Qt::LeftButton);
        gate.asked.clear();
    };

    refusedClick(u"plugOutletsButton"_s, UserAction::Kind::PlugOutlets);
    QVERIFY(!simulation.isPlugged());
    refusedClick(u"attachPumpButton"_s, UserAction::Kind::AttachPump);
    QCOMPARE(attachPressed.count(), 0);
    QVERIFY(!simulation.pump());
    click(u"attachPumpButton"_s);
    QCOMPARE(attachPressed.count(), 1);
    click(u"plugOutletsButton"_s);
    QVERIFY(simulation.isPlugged());
    QVERIFY(simulation.attachPump({ tee, u"side"_s }));

    refusedClick(u"pumpButton"_s, UserAction::Kind::Stroke);
    QCOMPARE(simulation.needle(), 0.0);
    click(u"pumpButton"_s);
    QCOMPARE(simulation.needle(), 1.0);
    refusedClick(u"releaseButton"_s, UserAction::Kind::Release);
    QCOMPARE(simulation.needle(), 1.0);
    click(u"releaseButton"_s);
    QCOMPARE(simulation.needle(), 0.0);
    refusedClick(u"detachPumpButton"_s, UserAction::Kind::DetachPump);
    QVERIFY(simulation.pump());

    gate.answer = u"Not now."_s;
    QTest::mouseClick(bar->widgetForAction(mode), Qt::LeftButton);
    askedOnce(UserAction::Kind::PressureTest, &asked);
    QVERIFY(!asked.on);
    QVERIFY(simulation.isTestMode());
    QVERIFY(mode->isChecked());
    QVERIFY(simulation.pump());
}

void TestGate::viewingNeverAsks()
{
    Project &project = window->project();
    gate.answer = u"Not now."_s;
    const QString valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
    QVERIFY(!valve.isEmpty() && !meter.isEmpty());

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.partRect(valve).topLeft() + QPointF(22, 6)));
    QCOMPARE(scene->selectedPartId(), valve);
    scene->select(meter);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at({ 1000, 900 }));
    QVERIFY(scene->selectedPartId().isEmpty());

    wheel(canvas->viewport(), at({ Board::ColdAxis, 300 }), 120);
    window->findChild<QAction *>(u"fitAction"_s)->trigger();
    chooseLanguage(*window, u"ru"_s);
    chooseLanguage(*window, u"en"_s);
    chooseTheme(*window, u"light"_s);
    chooseTheme(*window, u"dark"_s);

    QVERIFY(gate.asked.isEmpty());
    QCOMPARE(message(), u"Ready"_s);
    QCOMPARE(window->undoStack().count(), 0);
}

void TestGate::refusedDropLeavesNoPreview()
{
    gate.answer = u"Not now."_s;
    dragPartOver(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(previews().size(), 1);
    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QVERIFY(previews().isEmpty());
    QVERIFY(window->project().partIds().isEmpty());
    QCOMPARE(message(), u"Not now."_s);
}

void TestGate::lettingThroughWorks()
{
    gate.answer.clear();
    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(window->project().partIds().size(), 1);
    QCOMPARE(window->project().part(window->project().partIds().first())->type, u"meter"_s);
    QCOMPARE(message(), u"Ready"_s);
}

// The parts made room for the drop, so a refused drop puts them back.
void TestGate::refusedDropPutsShiftedPartsBack()
{
    Project &project = window->project();
    gate.answer = u"Not now."_s;
    const QString valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
    QVERIFY(!valve.isEmpty() && !meter.isEmpty());
    const QStringList before = snapshot(project);
    const QPoint gap
            = at({ Board::ColdAxis,
                   (project.partRect(valve).bottom() + project.partRect(meter).top()) / 2 });

    dragPartOver(canvas, palette, u"check-valve"_s, gap);
    QVERIFY(sceneItem(scene, meter)->sceneBoundingRect().top() > project.partRect(meter).top());
    dropPart(canvas, palette, u"check-valve"_s, gap);
    UserAction action;
    askedOnce(UserAction::Kind::PlacePart, &action);
    QCOMPARE(snapshot(project), before);
    QVERIFY(nothingShifted());
}

void TestGate::refusedJointEditPutsTheComboBack()
{
    Project &project = window->project();
    gate.answer = u"Not now."_s;
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 0 });
    const QString tee = add(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
    const QString key = reducer + u'|' + tee;
    scene->selectJoint(key);
    QCOMPARE(scene->selectedJointKey(), key);
    auto *way = window->findChild<QComboBox *>(u"jointWayCombo"_s);
    QVERIFY(way);

    chooseComboItem(way, u"With a union"_s);
    QCOMPARE(project.joint(key).value_or(Joint{}).way, FittingWay::Plain);
    QCOMPARE(way->currentText(), u"Plain"_s);
    UserAction action;
    askedOnce(UserAction::Kind::EditJoint, &action);
    QCOMPARE(action.joint, key);
}

void TestGate::fixtureAndPipeEditsAskTheGate()
{
    Project &project = window->project();
    Editor editor(project, window->undoStack());
    editor.setActionGate(&gate);
    QSignalSpy hints(&editor, &Editor::hint);
    const QString section = add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    const QString washbasin = project.addFixture({ {}, u"washbasin-mixer"_s, 300 });
    const QString pipe = project.addPipe(
            { {}, { section, u"outlet-1"_s }, { mixer, u"cold"_s }, u"ppr-20"_s, 8 });
    QVERIFY(!section.isEmpty() && !mixer.isEmpty() && !washbasin.isEmpty() && !pipe.isEmpty());
    const auto model = [&] {
        QStringList lines;
        for (const PlacedFixture &f : project.fixtures())
            lines << f.id + f.type + QString::number(f.x);
        for (const Pipe &p : project.pipes())
            lines << p.id + p.system + QString::number(p.length) + p.outlet.port + p.inlet.port;
        return lines;
    };
    const QStringList before = model();
    const int count = window->undoStack().count();
    gate.answer = u"Not now."_s;

    // Asked once with its kind; refused, the text is the hint and nothing changes.
    const auto askedOnceAs = [&](bool result, UserAction::Kind kind) {
        QVERIFY(!result);
        QCOMPARE(gate.asked.size(), 1);
        QCOMPARE(gate.asked.first().kind, kind);
        QCOMPARE(hints.count(), 1);
        QCOMPARE(hints.takeFirst().at(0).toString(), u"Not now."_s);
        QCOMPARE(model(), before);
        QCOMPARE(window->undoStack().count(), count);
    };

    askedOnceAs(editor.placeFixture(u"toilet-cistern"_s, 600), UserAction::Kind::PlaceFixture);
    QCOMPARE(gate.asked.first().type, u"toilet-cistern"_s);
    QCOMPARE(gate.asked.first().spot.x, 600.0);
    gate.asked.clear();

    askedOnceAs(editor.moveFixture(mixer, 500), UserAction::Kind::MoveFixture);
    QCOMPARE(gate.asked.first().id, mixer);
    QCOMPARE(gate.asked.first().spot.x, 500.0);
    gate.asked.clear();

    askedOnceAs(editor.removeFixture(mixer), UserAction::Kind::DeleteFixture);
    QCOMPARE(gate.asked.first().id, mixer);
    gate.asked.clear();

    askedOnceAs(editor.addPipe({ section, u"outlet-2"_s }, { washbasin, u"cold"_s }, u"ppr-20"_s),
                UserAction::Kind::AddPipe);
    QCOMPARE(gate.asked.first().outlet, (PortRef{ section, u"outlet-2"_s }));
    QCOMPARE(gate.asked.first().inlet, (PortRef{ washbasin, u"cold"_s }));
    gate.asked.clear();

    askedOnceAs(editor.removePipe(pipe), UserAction::Kind::DeletePipe);
    QCOMPARE(gate.asked.first().id, pipe);
    gate.asked.clear();

    askedOnceAs(editor.setPipeSystem(pipe, u"pex-16"_s), UserAction::Kind::EditPipe);
    QCOMPARE(gate.asked.first().id, pipe);
    gate.asked.clear();

    askedOnceAs(editor.setPipeLength(pipe, 9), UserAction::Kind::EditPipe);
    QCOMPARE(gate.asked.first().id, pipe);
    gate.asked.clear();

    // A no-op asks nothing.
    QVERIFY(!editor.setPipeLength(pipe, 8));
    QVERIFY(!editor.setPipeSystem(pipe, u"ppr-20"_s));
    QVERIFY(gate.asked.isEmpty());
    QVERIFY(hints.isEmpty());
}

void TestGate::refusedPipeEditPutsThePanelBack()
{
    Project &project = window->project();
    const QString section = add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    const QString pipe = project.addPipe(
            { {}, { section, u"outlet-1"_s }, { mixer, u"cold"_s }, u"ppr-20"_s, 8 });
    QVERIFY(!pipe.isEmpty());
    scene->selectPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    auto *combo = window->findChild<QComboBox *>(u"pipeSystemCombo"_s);
    auto *spin = window->findChild<QDoubleSpinBox *>(u"pipeLengthSpin"_s);
    QVERIFY(combo && spin);
    gate.answer = u"Not now."_s;

    chooseComboItem(combo, u"PEX pipe 16 (axial sleeve)"_s);
    QCOMPARE(project.pipe(pipe)->system, u"ppr-20"_s);
    QCOMPARE(combo->currentText(), u"PPR pipe 20 (welded)"_s);
    QCOMPARE(message(), u"Not now."_s);
    UserAction action;
    askedOnce(UserAction::Kind::EditPipe, &action);
    QCOMPARE(action.id, pipe);

    gate.asked.clear();
    window->statusBar()->clearMessage();
    spin->setFocus();
    spin->selectAll();
    QTest::keyClicks(spin, u"5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(project.pipe(pipe)->length, 8.0);
    QCOMPARE(spin->value(), 8.0);
    QCOMPARE(message(), u"Not now."_s);
    askedOnce(UserAction::Kind::EditPipe, &action);
    QCOMPARE(action.id, pipe);
    QCOMPARE(window->undoStack().count(), 0);
}

void TestGate::addPipeTellsTheGateItsSystem()
{
    Project &project = window->project();
    const QString section = add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 300 });
    QVERIFY(!section.isEmpty() && !mixer.isEmpty());
    auto *pipeButton = window->findChild<QToolBar *>(u"mainToolBar"_s)
                               ->widgetForAction(window->findChild<QAction *>(u"pipeAction"_s));
    QVERIFY(pipeButton);
    QTest::mouseClick(pipeButton, Qt::LeftButton);
    QVERIFY(scene->pipeTool());
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.portPosition(section, u"outlet-1"_s)));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.portPosition(mixer, u"cold"_s)));
    QCOMPARE(project.pipes().size(), 1);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked.first().kind, UserAction::Kind::AddPipe);
    QCOMPARE(gate.asked.first().type, u"ppr-20"_s);
}

void TestGate::speedAsksTheGate()
{
    auto *bar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *timer = window->findChild<QTimer *>(u"simulationTimer"_s);
    auto *speed1 = window->findChild<QAction *>(u"speed1Action"_s);
    auto *speed10 = window->findChild<QAction *>(u"speed10Action"_s);
    auto *pause = window->findChild<QAction *>(u"pauseAction"_s);
    QVERIFY(bar && timer && speed1 && speed10 && pause);
    Simulation &simulation = window->simulation();
    // Seconds the clock adds on one tick.
    const auto tick = [&] {
        const double before = simulation.elapsed();
        QMetaObject::invokeMethod(timer, "timeout");
        return simulation.elapsed() - before;
    };
    QVERIFY(speed1->isChecked());
    const double one = tick();
    QVERIFY(one > 0);

    gate.answer = u"Not now."_s;
    QTest::mouseClick(bar->widgetForAction(speed10), Qt::LeftButton);
    UserAction action;
    askedOnce(UserAction::Kind::Speed, &action); // one ask, one hint
    QVERIFY(speed1->isChecked());
    QVERIFY(!speed10->isChecked());
    QVERIFY(!pause->isChecked());
    QCOMPARE(tick(), one);

    // Pause never asks.
    gate.asked.clear();
    QTest::mouseClick(bar->widgetForAction(pause), Qt::LeftButton);
    QVERIFY(pause->isChecked());
    QVERIFY(gate.asked.isEmpty());
    QVERIFY(!timer->isActive());
    // A refused change from pause goes back to pause.
    QTest::mouseClick(bar->widgetForAction(speed10), Qt::LeftButton);
    QVERIFY(pause->isChecked());
    QVERIFY(!speed10->isChecked());
    QVERIFY(!timer->isActive());

    gate.answer.clear();
    QTest::mouseClick(bar->widgetForAction(speed10), Qt::LeftButton);
    QVERIFY(speed10->isChecked());
    QVERIFY(timer->isActive());
    QCOMPARE(tick(), one * 10);
}

QTEST_MAIN(TestGate)
#include "tst_gate.moc"
