// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/editor.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QLabel>
#include <QMenu>
#include <QStatusBar>
#include <QTest>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <memory>

using namespace Qt::StringLiterals;

namespace {
// Refuses the kinds in refused with its answer, lets the rest through, and records every action
// it is asked about.
class KindGate : public ActionGate
{
public:
    QList<UserAction::Kind> refused;
    QList<UserAction> asked;
    QString refusal(const UserAction &action) override
    {
        asked << action;
        return refused.contains(action.kind) ? u"Not now."_s : QString();
    }
};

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

class TestWaterEvents : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void riserToolBarHoldsTheReadoutAndButtons();
    void nightPressureButtonRaisesBothRisers();
    void pressureDropButtonLowersTheColdRiser();
    void newTurnsTheEventsOff();
    void readoutFollowsTheLanguage();
    void riserEventsAskTheGate();
    void toolbarRowFitsEveryLanguage();
    void backflowIsNamed();

private:
    [[nodiscard]] QToolBar *bar() const { return window->findChild<QToolBar *>(u"riserToolBar"_s); }
    [[nodiscard]] QAction *action(const QString &name) const
    {
        return window->findChild<QAction *>(name);
    }
    void clickAction(const QString &name)
    {
        QTest::mouseClick(bar()->widgetForAction(action(name)), Qt::LeftButton);
    }
    [[nodiscard]] QString labelText(const QString &name) const
    {
        auto *label = window->findChild<QLabel *>(name);
        return label ? label->text() : QString();
    }
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    void chooseLanguage(const QString &code)
    {
        auto *menu = window->findChild<QMenu *>(u"languageMenu"_s);
        clickMenuBarItem(*window, menu);
        clickMenuItem(menu, window->findChild<QAction *>("languageAction_" + code));
    }

    std::unique_ptr<MainWindow> window;
};

void TestWaterEvents::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestWaterEvents::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
}

void TestWaterEvents::cleanup()
{
    window.reset();
}

void TestWaterEvents::riserToolBarHoldsTheReadoutAndButtons()
{
    QVERIFY(pause(*window));
    auto *risers = bar();
    auto *simulationBar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *main = window->findChild<QToolBar *>(u"mainToolBar"_s);
    QVERIFY(risers && simulationBar && main);
    QVERIFY(!risers->isMovable());
    QCOMPARE(window->toolBarArea(risers), Qt::TopToolBarArea);
    QVERIFY(!window->toolBarBreak(risers));
    QCOMPARE(risers->y(), main->y());
    QVERIFY(risers->x() > simulationBar->x());

    const QList<QAction *> actions = risers->actions();
    QCOMPARE(actions.size(), 5);
    QCOMPARE(risers->widgetForAction(actions.at(0)), window->findChild<QLabel *>(u"risersLabel"_s));
    QCOMPARE(risers->widgetForAction(actions.at(1)),
             window->findChild<QLabel *>(u"coldRiserLabel"_s));
    QCOMPARE(risers->widgetForAction(actions.at(2)),
             window->findChild<QLabel *>(u"hotRiserLabel"_s));
    QCOMPARE(actions.at(3), action(u"nightPressureAction"_s));
    QCOMPARE(actions.at(4), action(u"pressureDropAction"_s));
    for (QAction *button : { actions.at(3), actions.at(4) }) {
        QVERIFY(button->isCheckable());
        QVERIFY(!button->isChecked());
    }
    QCOMPARE(labelText(u"risersLabel"_s), u"Risers:"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 4.0 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
    QCOMPARE(actions.at(3)->text(), u"Night pressure"_s);
    QCOMPARE(actions.at(4)->text(), u"Pressure drop"_s);
    QCOMPARE(
            window->findChild<QLabel *>(u"coldRiserLabel"_s)->palette().color(QPalette::WindowText),
            Theme::coldWaterColor());
    QCOMPARE(window->findChild<QLabel *>(u"hotRiserLabel"_s)->palette().color(QPalette::WindowText),
             Theme::hotWaterColor());
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"toolbar"_s));
}

void TestWaterEvents::nightPressureButtonRaisesBothRisers()
{
    QVERIFY(pause(*window));
    clickAction(u"nightPressureAction"_s);
    const Simulation &simulation = window->simulation();
    QVERIFY(simulation.isNightPressure());
    QVERIFY(action(u"nightPressureAction"_s)->isChecked());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 7.5 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 7.5 bar"_s);
    QCOMPARE(message(), u"Night pressure: the risers are at 7.5 bar"_s);
    QVERIFY(window->findChild<QUndoStack *>()->isClean());
    QCOMPARE(window->findChild<QUndoStack *>()->count(), 0);
    QVERIFY(!window->isWindowModified());

    clickAction(u"nightPressureAction"_s);
    QVERIFY(!simulation.isNightPressure());
    QVERIFY(!action(u"nightPressureAction"_s)->isChecked());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 4.0 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
    QCOMPARE(message(), u"Ready"_s);
}

void TestWaterEvents::pressureDropButtonLowersTheColdRiser()
{
    QVERIFY(pause(*window));
    clickAction(u"pressureDropAction"_s);
    QVERIFY(window->simulation().isPressureDrop());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 1.5 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
    QCOMPARE(message(), u"Pressure drop: the cold riser is at 1.5 bar"_s);
    clickAction(u"nightPressureAction"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 1.5 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 7.5 bar"_s);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"both-events"_s));
}

void TestWaterEvents::newTurnsTheEventsOff()
{
    QVERIFY(pause(*window));
    clickAction(u"nightPressureAction"_s);
    clickAction(u"pressureDropAction"_s);
    auto *fileMenu = window->findChild<QMenu *>(u"fileMenu"_s);
    clickMenuBarItem(*window, fileMenu);
    clickMenuItem(fileMenu, action(u"newAction"_s));
    QVERIFY(!action(u"nightPressureAction"_s)->isChecked());
    QVERIFY(!action(u"pressureDropAction"_s)->isChecked());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 4.0 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
}

void TestWaterEvents::readoutFollowsTheLanguage()
{
    QVERIFY(pause(*window));
    clickAction(u"nightPressureAction"_s);
    chooseLanguage(u"ru"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"холодный 7,5 бар"_s);
    QCOMPARE(action(u"nightPressureAction"_s)->text(), u"Ночное давление"_s);
    chooseLanguage(u"kk"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"суық 7,5 бар"_s);
    chooseLanguage(u"en"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 7.5 bar"_s);
}

void TestWaterEvents::riserEventsAskTheGate()
{
    QVERIFY(pause(*window));
    KindGate gate;
    gate.refused = { UserAction::Kind::NightPressure, UserAction::Kind::PressureDrop };
    window->setActionGate(&gate);
    clickAction(u"nightPressureAction"_s);
    QVERIFY(!window->simulation().isNightPressure());
    QVERIFY(!action(u"nightPressureAction"_s)->isChecked());
    QCOMPARE(message(), u"Not now."_s);
    clickAction(u"pressureDropAction"_s);
    QVERIFY(!window->simulation().isPressureDrop());
    QVERIFY(!action(u"pressureDropAction"_s)->isChecked());
    QCOMPARE(message(), u"Not now."_s);
    QCOMPARE(gate.asked.size(), 2);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::NightPressure);
    QVERIFY(gate.asked[0].on);
    QCOMPARE(gate.asked[1].kind, UserAction::Kind::PressureDrop);
    QVERIFY(gate.asked[1].on);

    gate.refused.clear();
    clickAction(u"nightPressureAction"_s);
    QVERIFY(window->simulation().isNightPressure());
    QVERIFY(action(u"nightPressureAction"_s)->isChecked());
}

void TestWaterEvents::toolbarRowFitsEveryLanguage()
{
    QVERIFY(pause(*window));
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s }) {
        chooseLanguage(code);
        QTest::qWait(100); // the toolbars lay out again on the event loop
        auto *risers = bar();
        QVERIFY2(risers->geometry().right() <= window->width(), qPrintable(code));
        auto *extension = risers->findChild<QToolButton *>(u"qt_toolbar_ext_button"_s);
        QVERIFY2(!extension || extension->isHidden(), qPrintable(code));
        QVERIFY(saveScreenshot(*window, u"f11"_s, u"toolbar-"_s + code));
    }
}

void TestWaterEvents::backflowIsNamed()
{
    QVERIFY(pause(*window));
    auto *editor = window->findChild<Editor *>();
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    QVERIFY(editor);
    for (const Line line : { Line::Cold, Line::Hot }) {
        QVERIFY(editor->place(u"ball-valve"_s, { .line = line, .index = 0 }));
        QVERIFY(editor->place(u"meter"_s, { .line = line, .index = 1 }));
        QVERIFY(editor->place(u"manifold-2"_s, { .line = line, .index = 0 }));
        QVERIFY(editor->place(u"manifold-cap"_s, { .line = line }));
    }
    QVERIFY(editor->placeFixture(u"kitchen-mixer"_s, 900));
    const QString mixer = project.fixtures().first().id;
    for (const Line line : { Line::Cold, Line::Hot }) {
        const QString section = project.manifold(line).first().id;
        QVERIFY(editor->addPipe({ section, u"outlet-1"_s },
                                { mixer, line == Line::Cold ? u"cold"_s : u"hot"_s }, u"ppr-20"_s));
        simulation.setOpen(project.lineParts(line).first().id, 0, true);
        simulation.setOpen(section, 1, true);
    }
    QVERIFY(simulation.setOn(mixer, true));
    clickAction(u"pressureDropAction"_s);
    QCOMPARE(message(), u"Water flows back into the cold riser"_s);
}

QTEST_MAIN(TestWaterEvents)
#include "tst_waterevents.moc"
