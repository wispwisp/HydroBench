// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/engineeringtext.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "app/valuerow.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/engineering.h"
#include "core/joints.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "designcompare.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"
#include "tutorialhelpers.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QGraphicsItem>
#include <QImage>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QUndoStack>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;
using Value = EngineeringValue;

namespace {
QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

QString keyOf(Value value)
{
    return QLatin1StringView(valueSpec(value).key);
}

// A whole cold line and a kitchen mixer on 8 m of mp-16, by id and joint key.
struct Unit
{
    QString valve, motorized, strainer, meter, reducer, gauge, arrestor, section, mixer, pipe;
    QString checkValve, toilet, machine; // the scenario's flat only
    QString joint;                       // the strainer's to the meter, with a nut connector
    QString riserJoint;                  // the riser's to the valve, without a fitting
};
} // namespace

class TestEngineering : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void everyValueHasItsTexts();
    void limitsBoundTheField();
    void detailsOffShowsNothingNew();
    void detailsOnShowsEachObjectsRows();
    void pistonReducerShowsFoulsAfter();
    void nothingSelectedNamesTheRisersWithDetailsOn();
    void theRatingLineShowsTheValueInUse();
    void typingEditsAndUndoes();
    void undoInAFieldTakesBackTheTypingFirst();
    void undoInAFieldTakesBackAStep();
    void focusAloneEditsNothing();
    void decimalCommaIsRead_data();
    void decimalCommaIsRead();
    void thousandsSeparatorIsRead_data();
    void thousandsSeparatorIsRead();
    void wholeNumberIsNeverTenTimesMore_data();
    void wholeNumberIsNeverTenTimesMore();
    void typedValueNeverLandsOnAnotherObject();
    void typedValueGoesNowhereElse_data();
    void typedValueGoesNowhereElse();
    void typedValueIsSaved_data();
    void typedValueIsSaved();
    void settingIsRemembered();
    void tabGoesDownTheJointsFields();
    void textsFitInEveryLanguage_data();
    void textsFitInEveryLanguage();
    void riserIsNotSelectableWithDetailsOff();
    void clickSelectsARiser();
    void whatIsInFrontWins();
    void detailsOffLetsTheRiserGo();
    void newLetsTheRiserGo();
    void editingTheRiserChangesTheWater();
    void typedValueBelongsToTheRiserItWasTypedFor();
    void riserTextsFitInEveryLanguage_data();
    void riserTextsFitInEveryLanguage();
    void aLongRiserReadoutFits_data();
    void aLongRiserReadoutFits();
    void testValuesShowWithDetailsOnly();
    void testPanelFollowsTheUnit();
    void ratedBelowIsAskedWhereWholeStrokesReach();
    void testAndWorkingLimitEachOther();
    void testAndWorkingTypedTogetherAreBothSent_data();
    void testAndWorkingTypedTogetherAreBothSent();
    void aTickLeavesTheTypedNumberAlone();
    void pumpedWaterKeepsTheOldTestValue();
    void typedTestValueIsSaved_data();
    void typedTestValueIsSaved();
    void typedTestValueGoesNowhereElse_data();
    void typedTestValueGoesNowhereElse();
    void newUnitTakesNoTestValueFromTheOld();
    void tutorialTakesNoTestValueFromTheOld_data();
    void tutorialTakesNoTestValueFromTheOld();
    void focusInTheTestPanelEditsNothing();
    void textsFollowTheUnit();
    void testValuesFitInEveryLanguage_data();
    void testValuesFitInEveryLanguage();
    void scenario();
    void tutorialWorksWithDetailsOn();

private:
    void createWindow();
    void buildUnit();
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return window->findChild<T *>(name);
    }
    [[nodiscard]] QDoubleSpinBox *spinOf(Value value) const
    {
        return named<QDoubleSpinBox>(u"valueSpin_"_s + keyOf(value));
    }
    [[nodiscard]] bool visible(const QString &name) const
    {
        const auto *widget = named<QWidget>(name);
        return widget && widget->isVisible();
    }
    // The panel's visible rows, from the top down.
    [[nodiscard]] QList<ValueRow *> visibleRows() const;
    [[nodiscard]] QList<Value> visibleValues() const;
    // Every object with a value of its own.
    [[nodiscard]] QStringList owners() const;
    void clickAt(QPointF scenePos);
    void clickPart(const QString &id);
    void clickJoint(const QString &key);
    void clickPipe(const QString &id);
    void clickFixture(const QString &id);
    void clickMixer() { clickFixture(unit.mixer); }
    // The riser's pipe, or its label, with the given button.
    void clickRiser(Line line, Qt::MouseButton button = Qt::LeftButton);
    void clickRiserLabel(Line line, Qt::MouseButton button = Qt::RightButton);
    [[nodiscard]] double riserLabelGap(Line line) const; // mm of clear board between the two
    void chooseLanguage(const QString &code);
    void toggleDetails(); // Settings > Show engineering details
    // Clicks into the field and types over its number, without Enter.
    void typeInto(QDoubleSpinBox *spin, const QString &text);
    void typeAndEnter(Value value, const QString &text);
    // Pause, so that only the test's own steps move time.
    void pause();
    void clickTestMode(); // the Pressure test button on its toolbar
    // Another unit in place of this one, in the test mode with the details on and the time stopped:
    // a cold line with the pump on its tee, ready to be pumped.
    void readyTest();
    [[nodiscard]] double testValue(Value value) const
    {
        return window->project().value(pressureTestId(), value);
    }
    [[nodiscard]] QString labelText(const QString &name) const
    {
        const auto *label = named<QLabel>(name);
        return label ? label->text() : QString();
    }
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    // The rows are exactly the object's values, each with its name, its number and its default.
    void checkRows(const QString &object);
    // No text of a dock's panel is cut off, nor the panel by its dock.
    void checkFits(const QWidget *panel);

    // The scenario's unit in place of init()'s, saved in the file and opened from it: both lines as
    // ADR 0014 lists them, the kitchen mixer on 8 m of cold and hot pipe, the toilet on 1.5 m and
    // the washing machine on 3 m of cold.
    void buildFlat(const QString &path);
    void openWater(); // clicks the shut valves on the pipes' way open
    void clickHandle(const QString &id, int outlet = 0);
    void clickButton(const QString &fixture);
    void clickPanelButton(const QString &name);  // the pressure test panel's
    void clickBrokenMenu(const QString &action); // on the check valve
    void undo() { QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier); }
    void openRecent();     // File > Open Recent, the first
    void restart();        // another window, with the scenario's file open
    int fillSeconds();     // flushes the toilet and counts until it is full
    double machineKnock(); // bar, the spike of the washing machine switched on and off
    [[nodiscard]] QStringList brokenNames() const;
    // Everything that reads the water: each text on the board, the risers' readout, the status bar
    // and the numbers of the latest solve.
    [[nodiscard]] QStringList readings() const;
    void shootStep(const QString &step);
    // The scenario's steps, by the design's numbers.
    void step1OffShowsNothingNew();
    void step2OnShowsTheRows();
    void step3ALongPipeTakesFlow();
    void step4ALowRiserFillsSlowly();
    void step5UndoPutsBothBack();
    void step6ASlowCloseKnocksSofter();
    void step7TwelveBarBreaksUntilReplaced();
    void step8TheTestFollowsItsValues();
    void step9TheFileAndTheSettingKeepAll();
    void step10BothStatesInBothLanguages();

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    Unit unit;
};

namespace {
const QList<Value> TestValues{ Value::TestPressure, Value::WorkingPressure, Value::HoldMinutes };

// Runs trigger and clicks that button of the "Save changes?" box it opens; whether one opened.
bool answerSaveBox(const QString &button, const std::function<void()> &trigger)
{
    bool answered = false;
    QTimer timer;
    const QDeadlineTimer deadline(5000);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *box = QApplication::activeModalWidget();
        if (box && box->objectName() == u"saveChangesBox"_s) {
            timer.stop();
            answered = true;
            QTest::mouseClick(box->findChild<QAbstractButton *>(button), Qt::LeftButton);
        } else if (deadline.hasExpired()) {
            timer.stop();
            if (box)
                box->close();
        }
    });
    timer.start(10);
    trigger();
    return answered;
}
} // namespace

void TestEngineering::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestEngineering::init()
{
    clearSettings();
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    createWindow();
    buildUnit();
}

void TestEngineering::cleanup()
{
    window.reset();
}

void TestEngineering::createWindow()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>(u"canvasView"_s);
    scene = window->findChild<EditorScene *>();
    QVERIFY(canvas && scene);
}

void TestEngineering::buildUnit()
{
    Project &project = window->project();
    const auto onLine = [&](const QString &type, int index) {
        return add(project, type, { .line = Line::Cold, .index = index });
    };
    unit.valve = onLine(u"ball-valve"_s, 0);
    unit.motorized = onLine(u"motorized-valve"_s, 1);
    unit.strainer = onLine(u"y-strainer"_s, 2);
    unit.meter = onLine(u"meter"_s, 3);
    unit.reducer = onLine(u"reducer"_s, 4);
    const QString tee = onLine(u"tee"_s, 5);
    unit.gauge = add(project, u"gauge-10"_s, { .host = unit.reducer });
    unit.arrestor = add(project, u"arrestor"_s, { .host = tee });
    unit.section = onLine(u"manifold-3"_s, 0);
    add(project, u"manifold-cap"_s, { .line = Line::Cold });
    unit.mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    unit.pipe = project.addPipe(
            { {}, { unit.section, u"outlet-1"_s }, { unit.mixer, u"cold"_s }, u"mp-16"_s, 8 });
    unit.joint = unit.strainer + u'|' + unit.meter;
    for (const Joint &joint : project.joints()) {
        if (joint.kind == JointKind::Riser)
            unit.riserJoint = joint.key;
    }
    QVERIFY(!unit.pipe.isEmpty() && !unit.arrestor.isEmpty() && !unit.riserJoint.isEmpty());
    const std::optional<Joint> joint = project.joint(unit.joint);
    QVERIFY(joint && !joint->fittings.isEmpty());
}

QList<ValueRow *> TestEngineering::visibleRows() const
{
    QList<ValueRow *> rows = named<QWidget>(u"propertiesPanel"_s)->findChildren<ValueRow *>();
    rows.removeIf([](const ValueRow *row) { return !row->isVisible(); });
    std::ranges::sort(rows, {}, &QWidget::y);
    return rows;
}

QList<Value> TestEngineering::visibleValues() const
{
    QList<Value> values;
    for (const ValueRow *row : visibleRows())
        values << row->value();
    return values;
}

QStringList TestEngineering::owners() const
{
    const Project &project = window->project();
    QStringList objects = project.partIds();
    for (const Joint &joint : project.joints())
        objects << joint.key;
    for (const PlacedFixture &fixture : project.fixtures())
        objects << fixture.id;
    for (const Pipe &pipe : project.pipes())
        objects << pipe.id;
    objects << riserId(Line::Cold) << riserId(Line::Hot) << pressureTestId();
    objects.removeIf([&](const QString &object) { return project.ownValues(object).isEmpty(); });
    return objects;
}

void TestEngineering::clickAt(QPointF scenePos)
{
    const QPoint point = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(point));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, point);
}

void TestEngineering::clickPart(const QString &id)
{
    clickAt(window->project().partRect(id).center());
    QCOMPARE(scene->selectedPartId(), id);
}

void TestEngineering::clickJoint(const QString &key)
{
    clickAt(sceneItem(scene, key)->sceneBoundingRect().center());
    QCOMPARE(scene->selectedJointKey(), key);
}

void TestEngineering::clickPipe(const QString &id)
{
    // The middle of the route's longest segment.
    const QList<QPointF> route = window->project().pipeRoutes().value(id);
    QLineF longest;
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QLineF segment(route[i - 1], route[i]);
        if (segment.length() > longest.length())
            longest = segment;
    }
    clickAt(longest.center());
    QCOMPARE(scene->selectedPipeId(), id);
}

void TestEngineering::clickFixture(const QString &id)
{
    const QRectF rect = window->project().fixtureRect(id);
    clickAt({ rect.center().x(), rect.bottom() - 10 });
    QCOMPARE(scene->selectedPartId(), id);
}

void TestEngineering::clickRiser(Line line, Qt::MouseButton button)
{
    const double axis = line == Line::Cold ? Board::ColdAxis : Board::HotAxis;
    const QPoint point = viewportPoint(canvas, { axis, Board::RiserBottom / 2 });
    QVERIFY(canvas->viewport()->rect().contains(point));
    QTest::mouseClick(canvas->viewport(), button, {}, point);
}

void TestEngineering::clickRiserLabel(Line line, Qt::MouseButton button)
{
    const QString text = line == Line::Cold ? u"Cold"_s : u"Hot"_s;
    for (QGraphicsItem *item : scene->items()) {
        const auto *label = dynamic_cast<TextItem *>(item);
        if (!label || label->text() != text)
            continue;
        const QPoint point = viewportPoint(canvas, label->sceneBoundingRect().center());
        QVERIFY(canvas->viewport()->rect().contains(point));
        QTest::mouseClick(canvas->viewport(), button, {}, point);
        return;
    }
    QFAIL("no riser label");
}

double TestEngineering::riserLabelGap(Line line) const
{
    // The riser and the end of its label, enlarged, so that no pixel is partly covered by both.
    constexpr int scale = 10; // px per mm
    const double axis = line == Line::Cold ? Board::ColdAxis : Board::HotAxis;
    const QRectF source(axis - 30, 0, 60, Board::RiserBottom);
    QImage image((source.size() * scale).toSize(), QImage::Format_RGB32);
    QPainter painter(&image);
    scene->render(&painter, image.rect(), source);
    painter.end();
    const QRgb board = image.pixel(image.width() - 1, image.height() / 2);
    const auto clear = [&](int x) {
        for (int y = 0; y < image.height(); ++y) {
            if (image.pixel(x, y) != board)
                return false;
        }
        return true;
    };
    int x = image.width() / 2;
    while (x > 0 && !clear(x))
        --x;
    int gap = 0;
    for (; x > 0 && clear(x); --x)
        ++gap;
    return static_cast<double>(gap) / scale;
}

void TestEngineering::chooseLanguage(const QString &code)
{
    auto *menu = named<QMenu>(u"languageMenu"_s);
    QTest::mouseMove(window.get(), { 1, 1 }); // as in toggleDetails()
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, named<QAction>(u"languageAction_"_s + code));
    QCOMPARE(languageCode(currentLanguage()), code);
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestEngineering::toggleDetails()
{
    auto *menu = named<QMenu>(u"settingsMenu"_s);
    auto *action = named<QAction>(u"engineeringDetailsAction"_s);
    QVERIFY(action);
    const bool on = action->isChecked();
    // A menu ignores a click where the pointer already was, as after the last test's click here.
    QTest::mouseMove(window.get(), { 1, 1 });
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
    QCOMPARE(action->isChecked(), !on);
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

void TestEngineering::typeInto(QDoubleSpinBox *spin, const QString &text)
{
    QVERIFY(spin && spin->isVisible());
    QTest::mouseClick(spin, Qt::LeftButton, {}, { spin->width() / 4, spin->height() / 2 });
    QTRY_VERIFY(spin->hasFocus());
    QTest::keyClick(spin, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(spin, text);
}

void TestEngineering::typeAndEnter(Value value, const QString &text)
{
    QDoubleSpinBox *spin = spinOf(value);
    typeInto(spin, text);
    if (QTest::currentTestFailed())
        return;
    QTest::keyClick(spin, Qt::Key_Return);
}

void TestEngineering::pause()
{
    auto *action = named<QAction>(u"pauseAction"_s);
    QTest::mouseClick(named<QToolBar>(u"simulationToolBar"_s)->widgetForAction(action),
                      Qt::LeftButton);
    QVERIFY(action->isChecked());
}

void TestEngineering::clickTestMode()
{
    const bool on = window->simulation().isTestMode();
    auto *action = named<QAction>(u"pressureTestAction"_s);
    QTest::mouseClick(named<QToolBar>(u"pressureTestToolBar"_s)->widgetForAction(action),
                      Qt::LeftButton);
    QCOMPARE(window->simulation().isTestMode(), !on);
    QCoreApplication::processEvents(); // the dock is laid out on the event loop
}

void TestEngineering::readyTest()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    pause();
    project.replace(Project(project.catalog()));
    unit = {};
    unit.valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString tee = add(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
    unit.strainer = add(project, u"y-strainer"_s, { .line = Line::Cold, .index = 2 });
    unit.section = add(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    add(project, u"manifold-cap"_s, { .line = Line::Cold });
    toggleDetails();
    clickTestMode();
    if (QTest::currentTestFailed())
        return;
    QVERIFY(simulation.attachPump({ tee, u"side"_s }));
    simulation.plugOutlets();
    QVERIFY(simulation.testChecks().ready());
}

void TestEngineering::checkRows(const QString &object)
{
    const Project &project = window->project();
    QCOMPARE(visibleValues(), project.valuesOf(object));
    QCOMPARE(visible(u"engineeringHeading"_s), !project.valuesOf(object).isEmpty());
    for (const Value value : visibleValues()) {
        const QDoubleSpinBox *spin = spinOf(value);
        QVERIFY(spin->isVisible());
        QVERIFY(showsTheSame(value, spin->value(), project.value(object, value)));
        QCOMPARE(spin->text(), valueText(value, project.value(object, value)));
        QCOMPARE(spin->toolTip(),
                 u"Default: "_s + valueText(value, project.defaultValue(object, value)));
        // A non-breaking space keeps ζ and λ with their word.
        QCOMPARE(named<QLabel>(u"valueLabel_"_s + keyOf(value))->text().simplified(),
                 valueName(value));
    }
}

void TestEngineering::checkFits(const QWidget *panel)
{
    QTest::qWait(50); // the dock is laid out on the event loop
    QCOMPARE_LE(panel->width(), panel->parentWidget()->width());
    for (const QLabel *label : panel->findChildren<QLabel *>()) {
        if (!label->isVisible())
            continue;
        QVERIFY2(label->width() >= label->minimumSizeHint().width(), qPrintable(label->text()));
        QVERIFY2(label->height() >= label->heightForWidth(label->width()),
                 qPrintable(label->text()));
    }
    for (const QDoubleSpinBox *spin : panel->findChildren<QDoubleSpinBox *>()) {
        if (spin->isVisible())
            QVERIFY2(spin->width() >= spin->sizeHint().width(), qPrintable(spin->text()));
    }
}

void TestEngineering::everyValueHasItsTexts()
{
    QCOMPARE(valueName(Value::InnerDiameter), u"Inner diameter"_s);
    QCOMPARE(valueUnit(Value::InnerDiameter), u" mm"_s);
    QCOMPARE(valueUnit(Value::Loss), QString());
    QCOMPARE(valueUnit(Value::Friction), QString());
    QCOMPARE(valueText(Value::InnerDiameter, 14.4), u"14.4 mm"_s);
    QCOMPARE(valueText(Value::Friction, 0.03), u"0.030"_s);
    QCOMPARE(valueText(Value::Flow, 12), u"12.0 L/min"_s);
    QCOMPARE(valueText(Value::KnockShare, 25), u"25%"_s);
    QCOMPARE(valueText(Value::ClogLitres, 100000), u"100000 L"_s);
    QCOMPARE(valueText(Value::FoulLitres, 600), u"600 L"_s);
    QCOMPARE(valueText(Value::HoldMinutes, 30), u"30 min"_s);
    QStringList english;
    constexpr int count = static_cast<int>(Value::HoldMinutes) + 1;
    for (int i = 0; i < count; ++i)
        english << valueName(static_cast<Value>(i));
    QVERIFY(!english.contains(QString()));
    installLanguage(Language::Russian);
    QCOMPARE(valueText(Value::InnerDiameter, 14.4), u"14,4 мм"_s);
    for (const Language language : { Language::Russian, Language::Kazakh }) {
        installLanguage(language);
        for (int i = 0; i < count; ++i)
            QVERIFY2(valueName(static_cast<Value>(i)) != english[i], qPrintable(english[i]));
    }
}

// The test and working pressures of F14's test panel limit each other.
void TestEngineering::limitsBoundTheField()
{
    ValueRow row(Value::WorkingPressure);
    auto *spin = row.findChild<QDoubleSpinBox *>(u"valueSpin_workingPressure"_s);
    QVERIFY(spin);
    QCOMPARE(spin->minimum(), 1.0);
    QCOMPARE(spin->maximum(), 16.0);
    QCOMPARE(spin->singleStep(), 0.5);
    QCOMPARE(spin->decimals(), 1);
    row.showValue(6, 6);
    QSignalSpy committed(&row, &ValueRow::committed);
    row.setLimits(1, 8);
    spin->stepBy(10);
    QCOMPARE(row.typed(), 8.0);
    QCOMPARE(committed.count(), 0);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(committed.count(), 1);
}

void TestEngineering::detailsOffShowsNothingNew()
{
    // One row for every value but the pressure test's three.
    QCOMPARE(named<QWidget>(u"propertiesPanel"_s)->findChildren<ValueRow *>().size(), 14);
    const auto *action = named<QAction>(u"engineeringDetailsAction"_s);
    QVERIFY(action);
    QCOMPARE(action->text(), u"Show engineering details"_s);
    QVERIFY(action->isCheckable() && !action->isChecked());
    const auto nothingNew = [this] {
        QVERIFY(visibleRows().isEmpty());
        QVERIFY(named<QLabel>(u"engineeringHeading"_s));
        QVERIFY(!visible(u"engineeringHeading"_s));
    };
    nothingNew();
    clickPart(unit.strainer);
    nothingNew();
    QVERIFY(visible(u"propertiesRating"_s));
    QCOMPARE(named<QLabel>(u"propertiesRating"_s)->text(), u"Rated pressure: 20 bar"_s);
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"off-part"_s));
    clickJoint(unit.joint);
    nothingNew();
    clickPipe(unit.pipe);
    nothingNew();
    clickMixer();
    nothingNew();
}

void TestEngineering::detailsOnShowsEachObjectsRows()
{
    toggleDetails();
    if (QTest::currentTestFailed())
        return;
    QVERIFY(Settings::savedEngineeringDetails());
    const auto shoot = [this](const QString &step) {
        QCoreApplication::processEvents(); // the dock widens on the event loop
        QVERIFY(saveScreenshot(*window, u"f14"_s, step));
    };
    clickPart(unit.strainer);
    checkRows(unit.strainer);
    QCOMPARE(visibleValues(), (QList{ Value::RatedPressure, Value::Loss, Value::ClogLitres }));
    QCOMPARE(named<QLabel>(u"engineeringHeading"_s)->text(), u"Engineering"_s);
    QCOMPARE(spinOf(Value::RatedPressure)->text(), u"20.0 bar"_s);
    QCOMPARE(spinOf(Value::RatedPressure)->toolTip(), u"Default: 20.0 bar"_s);
    QVERIFY(!visible(u"propertiesRating"_s));
    // Under the basic rows.
    const auto yOf = [this](const QString &name) { return named<QWidget>(name)->y(); };
    QCOMPARE_GT(yOf(u"engineeringHeading"_s), yOf(u"propertiesService"_s));
    QCOMPARE_GT(visibleRows().first()->y(), yOf(u"engineeringHeading"_s));
    shoot(u"on-part"_s);

    clickJoint(unit.joint);
    checkRows(unit.joint);
    QCOMPARE(visibleValues(), QList{ Value::RatedPressure });
    QCOMPARE_GT(yOf(u"engineeringHeading"_s), yOf(u"sealCombo_1"_s));
    shoot(u"on-joint"_s);
    clickPipe(unit.pipe);
    checkRows(unit.pipe);
    QCOMPARE(visibleValues(),
             (QList{ Value::RatedPressure, Value::InnerDiameter, Value::Friction }));
    QCOMPARE(spinOf(Value::InnerDiameter)->text(), u"12.0 mm"_s);
    QCOMPARE_GT(yOf(u"engineeringHeading"_s), yOf(u"pipeFittings"_s));
    shoot(u"on-pipe"_s);
    clickMixer();
    checkRows(unit.mixer);
    QCOMPARE(visibleValues(), (QList{ Value::Flow, Value::MinPressure, Value::ClosingTime }));
    QCOMPARE_GT(yOf(u"engineeringHeading"_s), yOf(u"fixtureInlets"_s));
    shoot(u"on-fixture"_s);

    for (const QString &part : { unit.motorized, unit.meter, unit.arrestor, unit.section }) {
        scene->select(part);
        checkRows(part);
        QVERIFY(!visibleRows().isEmpty());
    }
    // Nothing to edit: no heading either.
    clickPart(unit.gauge);
    checkRows(unit.gauge);
    QVERIFY(!visible(u"engineeringHeading"_s));
    scene->selectJoint(unit.riserJoint);
    checkRows(unit.riserJoint);
    QVERIFY(!visible(u"engineeringHeading"_s));

    clickPipe(unit.pipe);
    toggleDetails();
    QVERIFY(visibleRows().isEmpty());
    QVERIFY(!visible(u"engineeringHeading"_s));
    QVERIFY(!Settings::savedEngineeringDetails());
}

void TestEngineering::pistonReducerShowsFoulsAfter()
{
    toggleDetails();
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    const QString prv = add(project, u"piston-reducer"_s, { .line = Line::Hot, .index = 0 });
    const QString strainer
            = add(project, u"self-cleaning-strainer"_s, { .line = Line::Hot, .index = 1 });
    QVERIFY(!prv.isEmpty() && !strainer.isEmpty());
    clickPart(prv);
    checkRows(prv);
    QCOMPARE(visibleValues(), (QList{ Value::RatedPressure, Value::Loss, Value::FoulLitres }));
    QCOMPARE(named<QLabel>(u"valueLabel_foulLitres"_s)->text().simplified(), u"Fouls after"_s);
    QCOMPARE(spinOf(Value::FoulLitres)->text(), u"600 L"_s);
    QCoreApplication::processEvents(); // the dock widens on the event loop
    QVERIFY(saveScreenshot(*window, u"f19"_s, u"fouls-after"_s));

    clickPart(strainer);
    QVERIFY(visible(u"propertiesScale"_s));
    QCOMPARE(labelText(u"propertiesScale"_s), u"Scale: 0–10 bar"_s);
}

// Only while the details are on can a riser be selected.
void TestEngineering::nothingSelectedNamesTheRisersWithDetailsOn()
{
    const auto *panel = named<QWidget>(u"propertiesPanel"_s);
    const QString basic = u"Select a part or a joint to see its properties."_s;
    QVERIFY(visible(u"propertiesEmpty"_s));
    QCOMPARE(labelText(u"propertiesEmpty"_s), basic);
    toggleDetails();
    QVERIFY(visible(u"propertiesEmpty"_s));
    QCOMPARE(labelText(u"propertiesEmpty"_s),
             u"Select a part, a joint, a pipe or a riser to see its properties."_s);
    checkFits(panel);
    chooseLanguage(u"ru"_s);
    QCOMPARE(labelText(u"propertiesEmpty"_s),
             u"Выберите деталь, соединение, трубу или стояк, чтобы увидеть их свойства."_s);
    checkFits(panel);
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"empty-ru"_s));
    chooseLanguage(u"kk"_s);
    QCOMPARE(labelText(u"propertiesEmpty"_s),
             u"Қасиеттерін көру үшін бөлшекті, қосылысты, құбырды немесе тік құбырды таңдаңыз."_s);
    checkFits(panel);
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"empty-kk"_s));
    chooseLanguage(u"en"_s);
    toggleDetails();
    QCOMPARE(labelText(u"propertiesEmpty"_s), basic);
}

void TestEngineering::theRatingLineShowsTheValueInUse()
{
    toggleDetails();
    clickPart(unit.strainer);
    typeInto(spinOf(Value::RatedPressure), u"12.5"_s);
    if (QTest::currentTestFailed())
        return;
    QTest::keyClick(spinOf(Value::RatedPressure), Qt::Key_Return);
    QCOMPARE(window->project().value(unit.strainer, Value::RatedPressure), 12.5);
    toggleDetails();
    QVERIFY(visible(u"propertiesRating"_s));
    const auto *rating = named<QLabel>(u"propertiesRating"_s);
    QCOMPARE(rating->text(), u"Rated pressure: 12.5 bar"_s);
    chooseLanguage(u"ru"_s);
    QCOMPARE(rating->text(), u"Номинальное давление: 12,5 бар"_s);
}

void TestEngineering::typingEditsAndUndoes()
{
    const Project &project = window->project();
    toggleDetails();
    clickPipe(unit.pipe);
    QDoubleSpinBox *spin = spinOf(Value::InnerDiameter);
    typeInto(spin, u"9"_s);
    if (QTest::currentTestFailed())
        return;
    QCOMPARE(window->undoStack().count(), 0); // not before Enter
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(project.value(unit.pipe, Value::InnerDiameter), 9.0);
    QCOMPARE(spin->text(), u"9.0 mm"_s);
    QCOMPARE(spin->toolTip(), u"Default: 12.0 mm"_s);
    QCOMPARE(window->undoStack().count(), 1);

    QVERIFY(spin->hasFocus());
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(project.value(unit.pipe, Value::InnerDiameter), 12.0);
    QCOMPARE(spin->text(), u"12.0 mm"_s);
    QTest::keyClick(spin, Qt::Key_Y, Qt::ControlModifier);
    QCOMPARE(project.value(unit.pipe, Value::InnerDiameter), 9.0);
    QCOMPARE(spin->text(), u"9.0 mm"_s);

    // Typed as the field writes it, too.
    typeInto(spin, u"7.0"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(project.value(unit.pipe, Value::InnerDiameter), 7.0);
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(project.value(unit.pipe, Value::InnerDiameter), 9.0);

    // Typing the default puts the pipe back on it.
    typeInto(spin, u"12"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QVERIFY(project.ownValues(unit.pipe).isEmpty());
    // Out of range: the field keeps the last number that fits.
    typeInto(spin, u"3"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QVERIFY(project.ownValues(unit.pipe).isEmpty());
    QCOMPARE(spin->text(), u"12.0 mm"_s);
}

void TestEngineering::undoInAFieldTakesBackTheTypingFirst()
{
    const Project &project = window->project();
    toggleDetails();
    clickPipe(unit.pipe);
    QDoubleSpinBox *spin = spinOf(Value::InnerDiameter);
    typeInto(spin, u"9"_s);
    if (QTest::currentTestFailed())
        return;
    QTest::keyClick(spin, Qt::Key_Return);
    typeInto(spin, u"7"_s);
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(spin->text(), u"9.0 mm"_s);
    QCOMPARE(project.value(unit.pipe, Value::InnerDiameter), 9.0);
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(spin->text(), u"12.0 mm"_s);
    QCOMPARE(project.value(unit.pipe, Value::InnerDiameter), 12.0);
}

// An arrow key's or button's step is not an edit yet, so the undo stays in the field.
void TestEngineering::undoInAFieldTakesBackAStep()
{
    const Project &project = window->project();
    toggleDetails();
    clickPart(unit.strainer);
    QDoubleSpinBox *spin = spinOf(Value::RatedPressure);
    typeInto(spin, u"18"_s);
    if (QTest::currentTestFailed())
        return;
    QTest::keyClick(spin, Qt::Key_Return);
    QTest::keyClick(spin, Qt::Key_Up);
    QCOMPARE(spin->text(), u"19.0 bar"_s);
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(spin->text(), u"18.0 bar"_s);
    QCOMPARE(project.value(unit.strainer, Value::RatedPressure), 18.0);

    // The up button, and a number typed over the step: that goes first.
    QTest::mouseClick(spin, Qt::LeftButton, {}, { spin->width() - 5, spin->height() / 4 });
    QCOMPARE(spin->text(), u"19.0 bar"_s);
    QTest::keyClick(spin, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(spin, u"7"_s);
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(spin->text(), u"19.0 bar"_s);
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(spin->text(), u"18.0 bar"_s);
    QCOMPARE(window->undoStack().count(), 1);

    // Nothing left in the field: the window's turn.
    QTest::keyClick(spin, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(project.value(unit.strainer, Value::RatedPressure), 20.0);
    QCOMPARE(spin->text(), u"20.0 bar"_s);
}

void TestEngineering::focusAloneEditsNothing()
{
    toggleDetails();
    const auto clickThroughFields = [this] {
        QVERIFY(!visibleRows().isEmpty());
        for (const Value value : visibleValues()) {
            QDoubleSpinBox *spin = spinOf(value);
            QTest::mouseClick(spin, Qt::LeftButton, {}, { spin->width() / 4, spin->height() / 2 });
            QTRY_VERIFY(spin->hasFocus());
        }
    };
    for (const QString &part : { unit.strainer, unit.motorized, unit.arrestor, unit.section }) {
        scene->select(part);
        clickThroughFields();
    }
    clickJoint(unit.joint);
    clickThroughFields();
    clickPipe(unit.pipe);
    clickThroughFields();
    clickMixer();
    clickThroughFields();
    clickPart(unit.gauge);
    QVERIFY(canvas->hasFocus());
    QVERIFY(window->undoStack().isClean());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(owners(), QStringList());
}

void TestEngineering::decimalCommaIsRead_data()
{
    QTest::addColumn<QString>("language");
    QTest::newRow("ru") << u"ru"_s;
    QTest::newRow("kk") << u"kk"_s;
}

void TestEngineering::decimalCommaIsRead()
{
    QFETCH(QString, language);
    toggleDetails();
    clickPart(unit.strainer);
    chooseLanguage(language);
    QDoubleSpinBox *spin = spinOf(Value::RatedPressure);
    QVERIFY(spin);
    QCOMPARE(spin->text(), u"20,0 бар"_s);
    typeInto(spin, u"12,5"_s);
    QCOMPARE(spin->text(), u"12,5 бар"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(window->project().value(unit.strainer, Value::RatedPressure), 12.5);
    // Many keyboards only have the dot at hand; it must not make 15 of 1.5.
    typeInto(spin, u"1.5"_s);
    QCOMPARE(spin->text(), u"1,5 бар"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(window->project().value(unit.strainer, Value::RatedPressure), 1.5);
    chooseLanguage(u"en"_s);
    QCOMPARE(spin->text(), u"1.5 bar"_s);
    typeInto(spin, u"11.5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(window->project().value(unit.strainer, Value::RatedPressure), 11.5);
    typeInto(spin, u"2,5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(window->project().value(unit.strainer, Value::RatedPressure), 2.5);
}

void TestEngineering::thousandsSeparatorIsRead_data()
{
    QTest::addColumn<QString>("language");
    QTest::addColumn<QString>("typed");
    QTest::addColumn<double>("litres");
    QTest::newRow("en 100,000") << u"en"_s << u"100,000"_s << 100000.0;
    QTest::newRow("en 1,500") << u"en"_s << u"1,500"_s << 1500.0;
    QTest::newRow("en 12 000") << u"en"_s << u"12 000"_s << 12000.0;
    for (const Language language : { Language::Russian, Language::Kazakh }) {
        const QString code = languageCode(language);
        const QString grouped = u"12"_s + languageLocale(language).groupSeparator() + u"000"_s;
        QTest::newRow(qPrintable(code + u" 12.000"_s)) << code << u"12.000"_s << 12000.0;
        QTest::newRow(qPrintable(code + u" 12 000"_s)) << code << u"12 000"_s << 12000.0;
        QTest::newRow(qPrintable(code + u" grouped"_s)) << code << grouped << 12000.0;
    }
}

void TestEngineering::thousandsSeparatorIsRead()
{
    QFETCH(QString, language);
    QFETCH(QString, typed);
    QFETCH(double, litres);
    toggleDetails();
    if (language != u"en"_s)
        chooseLanguage(language);
    clickPart(unit.strainer);
    QDoubleSpinBox *spin = spinOf(Value::ClogLitres);
    typeInto(spin, typed);
    if (QTest::currentTestFailed())
        return;
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(window->project().value(unit.strainer, Value::ClogLitres), litres);
}

void TestEngineering::wholeNumberIsNeverTenTimesMore_data()
{
    QTest::addColumn<QString>("language");
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s })
        QTest::newRow(qPrintable(code)) << code;
}

// The fields without decimals that hold no thousands: 1.5 is cut to 1, not read as 15.
void TestEngineering::wholeNumberIsNeverTenTimesMore()
{
    QFETCH(QString, language);
    const Project &project = window->project();
    toggleDetails();
    if (language != u"en"_s)
        chooseLanguage(language);
    for (const auto &[part, value] : { std::pair{ unit.arrestor, Value::KnockShare },
                                       std::pair{ unit.motorized, Value::DriveTime } }) {
        scene->select(part);
        for (const QString &typed : { u"1.5"_s, u"1,5"_s }) {
            typeInto(spinOf(value), u"30"_s);
            if (QTest::currentTestFailed())
                return;
            QTest::keyClick(spinOf(value), Qt::Key_Return);
            QCOMPARE(project.value(part, value), 30.0);
            typeInto(spinOf(value), typed);
            QTest::keyClick(spinOf(value), Qt::Key_Return);
            QCOMPARE(project.value(part, value), 1.0);
        }
    }
}

void TestEngineering::typedValueNeverLandsOnAnotherObject()
{
    const Project &project = window->project();
    toggleDetails();
    clickPipe(unit.pipe);
    typeInto(spinOf(Value::RatedPressure), u"15"_s);
    if (QTest::currentTestFailed())
        return;
    scene->selectJoint(unit.joint);
    QVERIFY(visible(u"valueRow_ratedPressure"_s));
    QCOMPARE(spinOf(Value::RatedPressure)->value(),
             project.value(unit.joint, Value::RatedPressure));
    clickPart(unit.strainer);
    QCOMPARE(spinOf(Value::RatedPressure)->value(), 20.0);
    clickPart(unit.gauge);
    QVERIFY(project.ownValues(unit.joint).isEmpty());
    QVERIFY(project.ownValues(unit.strainer).isEmpty());
    QCOMPARE(owners(), QStringList());

    // A click takes the focus first, so there the number goes to the object it was typed for.
    clickPipe(unit.pipe);
    typeInto(spinOf(Value::RatedPressure), u"15"_s);
    clickJoint(unit.joint);
    clickPart(unit.strainer);
    QCOMPARE(project.value(unit.pipe, Value::RatedPressure), 15.0);
    QCOMPARE(owners(), QStringList{ unit.pipe });

    // From one part straight to another, whose row stays, focused.
    typeInto(spinOf(Value::RatedPressure), u"17"_s);
    scene->select(unit.meter);
    QCOMPARE(spinOf(Value::RatedPressure)->value(), 16.0);
    QTest::keyClick(spinOf(Value::RatedPressure), Qt::Key_Return);
    QCOMPARE(owners(), QStringList{ unit.pipe });
}

void TestEngineering::typedValueGoesNowhereElse_data()
{
    QTest::addColumn<QString>("what");
    for (const QString &what : { u"undo"_s, u"deletion"_s, u"language"_s, u"details off"_s })
        QTest::newRow(qPrintable(what)) << what;
}

// What takes the field from under a half-typed number without a click: no other object gets the
// number, and no edit is pushed in the middle of an undo.
void TestEngineering::typedValueGoesNowhereElse()
{
    QFETCH(QString, what);
    const Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    const PortRef outlet{ unit.section, u"outlet-2"_s }, inlet{ unit.mixer, u"hot"_s };
    QVERIFY(editor->addPipe(outlet, inlet, u"mp-16"_s));
    const QString pipe = project.pipeOn(inlet)->id;
    toggleDetails();
    scene->selectPipe(pipe);
    typeInto(spinOf(Value::RatedPressure), u"15"_s);
    if (QTest::currentTestFailed())
        return;
    QCOMPARE(window->undoStack().count(), 1);
    int steps = 1;
    QStringList expected; // the objects with a value of their own
    if (what == u"undo"_s) {
        QVERIFY(editor->undo());
        QVERIFY(!project.pipe(pipe));
        QVERIFY(window->undoStack().canRedo());
    } else if (what == u"deletion"_s) {
        QVERIFY(editor->removePipe(pipe));
        steps = 2;
    } else if (what == u"language"_s) {
        installLanguage(Language::Russian);
        QCoreApplication::processEvents();
        QCOMPARE(spinOf(Value::RatedPressure)->text(), u"10,0 бар"_s);
    } else {
        named<QAction>(u"engineeringDetailsAction"_s)->setChecked(false);
        QVERIFY(visibleRows().isEmpty());
        QCOMPARE(project.value(pipe, Value::RatedPressure), 15.0);
        steps = 2;
        expected = { pipe };
    }
    QCOMPARE(window->undoStack().count(), steps);
    scene->selectJoint(unit.joint);
    clickPart(unit.strainer);
    QCOMPARE(window->undoStack().count(), steps);
    QCOMPARE(owners(), expected);
}

void TestEngineering::typedValueIsSaved_data()
{
    QTest::addColumn<bool>("pipe");
    QTest::addColumn<bool>("basicField");
    // Each beside a basic field, which Save sends too.
    QTest::newRow("pipe") << true << false;
    QTest::newRow("reducer") << false << false;
    QTest::newRow("pipe's length") << true << true;
    QTest::newRow("reducer's set point") << false << true;
}

void TestEngineering::typedValueIsSaved()
{
    QFETCH(bool, pipe);
    QFETCH(bool, basicField);
    QTemporaryDir folder;
    const QString path = folder.filePath(u"unit.hydro"_s);
    QString error;
    QVERIFY(saveProject(path, window->project(), error));
    QVERIFY(window->openFile(path));
    toggleDetails();
    if (pipe)
        clickPipe(unit.pipe);
    else
        scene->select(unit.reducer);
    const QString basic = pipe ? u"pipeLengthSpin"_s : u"setPointSpin"_s;
    QDoubleSpinBox *spin = basicField ? named<QDoubleSpinBox>(basic) : spinOf(Value::RatedPressure);
    typeInto(spin, u"5"_s);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(window->undoStack().isClean());
    QTest::keyClick(spin, Qt::Key_S, Qt::ControlModifier);

    Project saved(window->project().catalog());
    QCOMPARE(openProject(path, saved).status, OpenResult::Status::Opened);
    compareDesigns(saved, window->project());
    if (basicField)
        QCOMPARE(pipe ? saved.pipe(unit.pipe)->length : saved.part(unit.reducer)->setPoint, 5.0);
    else
        QCOMPARE(saved.value(pipe ? unit.pipe : unit.reducer, Value::RatedPressure), 5.0);
    QCOMPARE(window->undoStack().count(), 1);
    QVERIFY(window->undoStack().isClean());
}

void TestEngineering::settingIsRemembered()
{
    toggleDetails();
    if (QTest::currentTestFailed())
        return;
    window.reset();
    createWindow();
    buildUnit();
    QVERIFY(named<QAction>(u"engineeringDetailsAction"_s)->isChecked());
    clickPipe(unit.pipe);
    checkRows(unit.pipe);
    QVERIFY(!visibleRows().isEmpty());
}

void TestEngineering::tabGoesDownTheJointsFields()
{
    toggleDetails();
    clickJoint(unit.joint);
    QWidget *rating = spinOf(Value::RatedPressure);
    QVERIFY(rating && rating->isVisible());
    const QList<QWidget *> fields{ named<QWidget>(u"jointWayCombo"_s),
                                   named<QWidget>(u"sealCombo_0"_s),
                                   named<QWidget>(u"sealCombo_1"_s), rating };
    fields.first()->setFocus();
    for (qsizetype i = 1; i < fields.size(); ++i) {
        QTest::keyClick(fields[i - 1], Qt::Key_Tab);
        QVERIFY2(fields[i]->hasFocus(), qPrintable(fields[i]->objectName()));
    }
}

void TestEngineering::textsFitInEveryLanguage_data()
{
    QTest::addColumn<QString>("language");
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s })
        QTest::newRow(qPrintable(code)) << code;
}

void TestEngineering::textsFitInEveryLanguage()
{
    QFETCH(QString, language);
    toggleDetails();
    if (QTest::currentTestFailed())
        return;
    chooseLanguage(language);
    const QWidget *panel = named<QWidget>(u"propertiesPanel"_s);
    const auto check = [&](const QString &step) {
        QVERIFY2(!visibleRows().isEmpty(), qPrintable(step));
        QCoreApplication::processEvents(); // the dock widens on the event loop
        QCOMPARE_LE(panel->width(), panel->parentWidget()->width());
        QList<int> lefts, rights;
        for (const ValueRow *row : visibleRows()) {
            const auto *label = row->findChild<QLabel *>();
            const auto *spin = row->findChild<QDoubleSpinBox *>();
            const QString text = step + u": "_s + label->text();
            QVERIFY2(!label->text().contains(u" ζ"_s) && !label->text().contains(u" λ"_s),
                     qPrintable(text));
            QVERIFY2(label->width() >= label->minimumSizeHint().width(), qPrintable(text));
            QVERIFY2(label->height() >= label->heightForWidth(label->width()), qPrintable(text));
            QVERIFY2(spin->width() >= spin->sizeHint().width(), qPrintable(text));
            lefts << spin->mapTo(panel, QPoint()).x();
            rights << spin->mapTo(panel, spin->rect().topRight()).x();
        }
        // The fields stand in one column.
        QCOMPARE(lefts.count(lefts.first()), lefts.size());
        QCOMPARE(rights.count(rights.first()), rights.size());
        if (language != u"en"_s)
            QVERIFY(saveScreenshot(*window, u"f14"_s, u"on-"_s + step + u'-' + language));
    };
    clickPart(unit.strainer);
    check(u"part"_s);
    clickJoint(unit.joint);
    check(u"joint"_s);
    clickPipe(unit.pipe);
    check(u"pipe"_s);
    clickMixer();
    check(u"fixture"_s);
    scene->select(unit.motorized);
    check(u"motorized"_s);
    scene->select(unit.arrestor);
    check(u"arrestor"_s);
    scene->select(unit.section);
    check(u"manifold"_s);
}

void TestEngineering::riserIsNotSelectableWithDetailsOff()
{
    clickRiser(Line::Cold);
    clickRiserLabel(Line::Hot, Qt::LeftButton);
    clickRiserLabel(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), QString());
    QVERIFY(visible(u"propertiesEmpty"_s));
}

void TestEngineering::clickSelectsARiser()
{
    const Project &project = window->project();
    toggleDetails();
    const auto *deleteAction = named<QAction>(u"deleteAction"_s);
    const auto *flipAction = named<QAction>(u"flipAction"_s);
    QSignalSpy selected(scene, &EditorScene::riserSelectionChangedTo);

    clickRiser(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    QCOMPARE(selected.size(), 1);
    QCOMPARE(named<QLabel>(u"riserTitle"_s)->text(), u"Cold riser"_s);
    QVERIFY(!visible(u"propertiesEmpty"_s));
    QCOMPARE(visibleValues(),
             (QList<Value>{ Value::DayPressure, Value::NightPressure, Value::DropPressure }));
    checkRows(riserId(Line::Cold));
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"riser"_s));
    QVERIFY(!QApplication::activePopupWidget());
    QVERIFY(!deleteAction->isEnabled() && !flipAction->isEnabled());
    const int parts = static_cast<int>(project.partIds().size());
    const qsizetype pipes = project.pipes().size();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QCOMPARE(project.partIds().size(), parts);
    QCOMPARE(project.pipes().size(), pipes);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));

    // The label takes either button; a riser at a time, and one thing at a time.
    clickRiserLabel(Line::Hot);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Hot));
    QCOMPARE(named<QLabel>(u"riserTitle"_s)->text(), u"Hot riser"_s);
    QCOMPARE(visibleValues(), (QList<Value>{ Value::DayPressure, Value::NightPressure }));
    checkRows(riserId(Line::Hot));
    QVERIFY(!QApplication::activePopupWidget());
    clickPart(unit.valve);
    QCOMPARE(scene->selectedRiserId(), QString());
    QVERIFY(!visible(u"riserTitle"_s));
    clickRiser(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    QCOMPARE(scene->selectedPartId(), QString());
    clickJoint(unit.joint);
    QCOMPARE(scene->selectedRiserId(), QString());
    clickRiser(Line::Cold);
    clickPipe(unit.pipe);
    QCOMPARE(scene->selectedRiserId(), QString());
    clickRiser(Line::Cold);
    clickAt({ 400, 500 }); // nothing there
    QCOMPARE(scene->selectedRiserId(), QString());
    QVERIFY(visible(u"propertiesEmpty"_s));
}

void TestEngineering::whatIsInFrontWins()
{
    toggleDetails();
    const QRectF rect = sceneItem(scene, unit.riserJoint)->sceneBoundingRect();
    clickAt({ rect.center().x(), rect.top() + 1 });
    QCOMPARE(scene->selectedJointKey(), unit.riserJoint);
    QCOMPARE(scene->selectedRiserId(), QString());
    clickRiser(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    QCOMPARE(scene->selectedJointKey(), QString());

    scene->dropTransientState();
    scene->setPipeTool(true);
    clickRiser(Line::Cold);
    clickRiser(Line::Cold, Qt::RightButton);
    clickRiserLabel(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), QString());
    scene->setPipeTool(false);

    // Any press ends the pick, so each button gets its own.
    for (const Qt::MouseButton button : { Qt::LeftButton, Qt::RightButton }) {
        scene->startPumpPick();
        clickRiser(Line::Cold, button);
        QCOMPARE(scene->selectedRiserId(), QString());
    }
}

void TestEngineering::detailsOffLetsTheRiserGo()
{
    toggleDetails();
    clickRiser(Line::Hot);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Hot));
    toggleDetails();
    QCOMPARE(scene->selectedRiserId(), QString());
    QVERIFY(visible(u"propertiesEmpty"_s));
    QVERIFY(!visible(u"riserTitle"_s));
    clickRiser(Line::Hot);
    QCOMPARE(scene->selectedRiserId(), QString());
}

void TestEngineering::newLetsTheRiserGo()
{
    toggleDetails();
    clickRiser(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    scene->dropTransientState();
    QCOMPARE(scene->selectedRiserId(), QString());
    QVERIFY(visible(u"propertiesEmpty"_s));
    QVERIFY(!visible(u"riserTitle"_s));
}

void TestEngineering::editingTheRiserChangesTheWater()
{
    Simulation &simulation = window->simulation();
    QVERIFY(simulation.setOpen(unit.valve, 0, true));
    const PartItem *gauge = scene->partItem(unit.gauge);
    toggleDetails();
    clickRiser(Line::Cold);
    QCOMPARE(named<QLabel>(u"coldRiserLabel"_s)->text(), u"cold 4.0 bar"_s);
    typeInto(spinOf(Value::DayPressure), u"5"_s);
    QTest::keyClick(spinOf(Value::DayPressure), Qt::Key_Return);
    QCOMPARE(simulation.riserPressure(Line::Cold), 5.0);
    QCOMPARE(named<QLabel>(u"coldRiserLabel"_s)->text(), u"cold 5.0 bar"_s);
    QCOMPARE(named<QLabel>(u"hotRiserLabel"_s)->text(), u"hot 4.0 bar"_s);
    // Below the reducer's 3 bar the gauge after it follows the riser.
    typeInto(spinOf(Value::DayPressure), u"2"_s);
    QTest::keyClick(spinOf(Value::DayPressure), Qt::Key_Return);
    QCOMPARE(named<QLabel>(u"coldRiserLabel"_s)->text(), u"cold 2.0 bar"_s);
    QVERIFY(qAbs(gauge->needle() - 0.2) < 1e-3);
    QCOMPARE(window->project().value(riserId(Line::Cold), Value::DayPressure), 2.0);
}

void TestEngineering::typedValueBelongsToTheRiserItWasTypedFor()
{
    const Project &project = window->project();
    toggleDetails();
    clickRiser(Line::Cold);
    typeInto(spinOf(Value::DayPressure), u"6"_s);
    clickRiser(Line::Hot);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Hot));
    QCOMPARE(project.value(riserId(Line::Cold), Value::DayPressure), 6.0);
    QCOMPARE(project.value(riserId(Line::Hot), Value::DayPressure), RiserPressure);
    QCOMPARE(spinOf(Value::DayPressure)->value(), RiserPressure);
    QCOMPARE(owners(), QStringList{ riserId(Line::Cold) });
}

void TestEngineering::riserTextsFitInEveryLanguage_data()
{
    QTest::addColumn<QString>("language");
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s })
        QTest::newRow(qPrintable(code)) << code;
}

void TestEngineering::riserTextsFitInEveryLanguage()
{
    QFETCH(QString, language);
    toggleDetails();
    chooseLanguage(language);
    clickRiser(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    const auto *title = named<QLabel>(u"riserTitle"_s);
    const QHash<QString, QString> expected{ { u"en"_s, u"Cold riser"_s },
                                            { u"ru"_s, u"Холодный стояк"_s },
                                            { u"kk"_s, u"Суық су тік құбыры"_s } };
    QCOMPARE(title->text(), expected.value(language));
    QVERIFY(title->width() >= title->minimumSizeHint().width());
    QCOMPARE(visibleValues().size(), 3);
    for (const ValueRow *row : visibleRows()) {
        const auto *spin = row->findChild<QDoubleSpinBox *>();
        QVERIFY(spin->width() >= spin->sizeHint().width());
    }
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"riser-"_s + language));
    for (const Line line : { Line::Cold, Line::Hot }) {
        scene->selectRiser(riserId(line));
        QCOMPARE_GE(riserLabelGap(line), 4.0); // 2 px at the window's first size
    }
    // A language change with a riser selected keeps it, with its title in the new language.
    clickRiser(Line::Cold);
    chooseLanguage(language == u"ru"_s ? u"kk"_s : u"ru"_s);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    QCOMPARE(title->text(), expected.value(language == u"ru"_s ? u"kk"_s : u"ru"_s));
}

void TestEngineering::aLongRiserReadoutFits_data()
{
    QTest::addColumn<QString>("language");
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s })
        QTest::newRow(qPrintable(code)) << code;
}

void TestEngineering::aLongRiserReadoutFits()
{
    QFETCH(QString, language);
    toggleDetails();
    chooseLanguage(language);
    for (const Line line : { Line::Cold, Line::Hot }) {
        clickRiser(line);
        typeInto(spinOf(Value::DayPressure), u"12"_s);
        if (QTest::currentTestFailed())
            return;
        QTest::keyClick(spinOf(Value::DayPressure), Qt::Key_Return);
    }
    QTest::qWait(100); // the toolbars lay out again on the event loop
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"readout-"_s + language));
    for (const QString &name : { u"coldRiserLabel"_s, u"hotRiserLabel"_s }) {
        const auto *label = named<QLabel>(name);
        QVERIFY2(label->text().contains(language == u"en"_s ? u"12.0"_s : u"12,0"_s),
                 qPrintable(label->text()));
        QVERIFY(label->isVisible());
        QVERIFY2(label->width() >= label->sizeHint().width(), qPrintable(label->text()));
    }
    // Every button stays on the row, not in its toolbar's overflow menu, down to the last.
    for (const QToolBar *bar : window->findChildren<QToolBar *>()) {
        const auto *extension = bar->findChild<QToolButton *>(u"qt_toolbar_ext_button"_s);
        QVERIFY2(!extension || extension->isHidden(), qPrintable(bar->objectName()));
    }
    const auto *last = named<QToolBar>(u"pressureTestToolBar"_s);
    QVERIFY(last->widgetForAction(named<QAction>(u"pressureTestAction"_s))->isVisible());
    QCOMPARE_LE(last->geometry().right(), window->width());
}

void TestEngineering::testValuesShowWithDetailsOnly()
{
    const QWidget *panel = named<QWidget>(u"pressureTestPanel"_s);
    const auto shown = [&] {
        QList<ValueRow *> rows = panel->findChildren<ValueRow *>();
        rows.removeIf([](const ValueRow *row) { return !row->isVisible(); });
        std::ranges::sort(rows, {}, &QWidget::y);
        QList<Value> values;
        for (const ValueRow *row : std::as_const(rows))
            values << row->value();
        return values;
    };
    clickTestMode();
    QVERIFY(panel->isVisible());
    QCOMPARE(panel->findChildren<ValueRow *>().size(), 3);
    QCOMPARE(shown(), QList<Value>());
    QVERIFY(!visible(u"testEngineeringHeading"_s));

    toggleDetails();
    QCOMPARE(shown(), TestValues);
    QVERIFY(visible(u"testEngineeringHeading"_s));
    QCOMPARE(labelText(u"testEngineeringHeading"_s), u"Engineering"_s);
    // Under the basic rows, which keep their place.
    const int heading = named<QWidget>(u"testEngineeringHeading"_s)->y();
    QCOMPARE_GT(heading, named<QWidget>(u"attachPumpButton"_s)->y());
    QCOMPARE_GT(panel->findChild<ValueRow *>()->y(), heading);
    QCOMPARE(spinOf(Value::TestPressure)->text(), u"9.0 bar"_s);
    QCOMPARE(spinOf(Value::TestPressure)->toolTip(), u"Default: 9.0 bar"_s);
    QCOMPARE(spinOf(Value::WorkingPressure)->text(), u"6.0 bar"_s);
    QCOMPARE(spinOf(Value::HoldMinutes)->text(), u"30 min"_s);

    clickTestMode();
    QCOMPARE(shown(), QList<Value>());
    clickTestMode();
    QCOMPARE(shown(), TestValues);
    toggleDetails();
    QCOMPARE(shown(), QList<Value>());
    QVERIFY(!visible(u"testEngineeringHeading"_s));
}

void TestEngineering::testPanelFollowsTheUnit()
{
    readyTest();
    if (QTest::currentTestFailed())
        return;
    Simulation &simulation = window->simulation();
    QCOMPARE(labelText(u"stageLabel"_s), u"Pump to 9.0 bar"_s);
    typeAndEnter(Value::TestPressure, u"8"_s);
    typeAndEnter(Value::WorkingPressure, u"5"_s);
    typeAndEnter(Value::HoldMinutes, u"10"_s);
    QCOMPARE(window->undoStack().count(), 3);
    QCOMPARE(testValue(Value::TestPressure), 8.0);
    QCOMPARE(testValue(Value::WorkingPressure), 5.0);
    QCOMPARE(testValue(Value::HoldMinutes), 10.0);
    QTest::keyClick(spinOf(Value::HoldMinutes), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(testValue(Value::HoldMinutes), 30.0);
    QCOMPARE(spinOf(Value::HoldMinutes)->text(), u"30 min"_s);
    QTest::keyClick(spinOf(Value::HoldMinutes), Qt::Key_Y, Qt::ControlModifier);
    QCOMPARE(spinOf(Value::HoldMinutes)->text(), u"10 min"_s);
    QCOMPARE(labelText(u"stageLabel"_s), u"Pump to 8.0 bar"_s);
    auto *pump = named<QPushButton>(u"pumpButton"_s);
    for (int stroke = 0; stroke < 8; ++stroke)
        QTest::mouseClick(pump, Qt::LeftButton);
    QCOMPARE(labelText(u"stageLabel"_s), u"Stage 1 of 2: hold at 8.0 bar"_s);
    QCOMPARE(labelText(u"timeLeftLabel"_s), u"10:00 left"_s);
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"test-stage-1"_s));
    simulation.step(600);
    QCOMPARE(labelText(u"stageLabel"_s), u"Let the pressure down to 5.0 bar"_s);
    auto *release = named<QPushButton>(u"releaseButton"_s);
    for (int click = 0; click < 9 && simulation.testStage() == TestStage::Lowering; ++click)
        QTest::mouseClick(release, Qt::LeftButton);
    QCOMPARE(labelText(u"stageLabel"_s), u"Stage 2 of 2: hold at 5.0 bar"_s);
    QCOMPARE(labelText(u"timeLeftLabel"_s), u"10:00 left"_s);
}

// A stroke adds 1 bar, so a test at 10.5 bar presses the unit to 11.
void TestEngineering::ratedBelowIsAskedWhereWholeStrokesReach()
{
    readyTest();
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    QVERIFY(!visible(u"ratedBelowLabel"_s));
    QVERIFY(project.setValue(unit.strainer, Value::RatedPressure, 10.8));
    typeAndEnter(Value::TestPressure, u"10.5"_s);
    QVERIFY(visible(u"ratedBelowLabel"_s));
    const QString text = labelText(u"ratedBelowLabel"_s);
    QVERIFY2(text.startsWith(u"At 11.0 bar these would be above their rating: "_s),
             qPrintable(text));
    QVERIFY2(text.contains(project.designation(unit.strainer)), qPrintable(text));
    typeAndEnter(Value::TestPressure, u"10"_s);
    QVERIFY(!visible(u"ratedBelowLabel"_s));
}

void TestEngineering::testAndWorkingLimitEachOther()
{
    readyTest();
    if (QTest::currentTestFailed())
        return;
    typeAndEnter(Value::TestPressure, u"8"_s);
    QDoubleSpinBox *working = spinOf(Value::WorkingPressure);
    typeAndEnter(Value::WorkingPressure, u"9"_s);
    QCOMPARE(testValue(Value::WorkingPressure), 8.0);
    QCOMPARE(working->text(), u"8.0 bar"_s);
    // Two digits, the first of which fits by itself.
    typeAndEnter(Value::WorkingPressure, u"4"_s);
    typeAndEnter(Value::WorkingPressure, u"11"_s);
    QCOMPARE(testValue(Value::WorkingPressure), 8.0);
    QCOMPARE(testValue(Value::TestPressure), 8.0);
    // The arrows stop there too.
    QTest::keyClick(working, Qt::Key_Up);
    QCOMPARE(working->text(), u"8.0 bar"_s);
    QDoubleSpinBox *test = spinOf(Value::TestPressure);
    typeAndEnter(Value::TestPressure, u"5"_s);
    QCOMPARE(testValue(Value::TestPressure), 8.0);
    QCOMPARE(testValue(Value::WorkingPressure), 8.0);
    QCOMPARE(test->text(), u"8.0 bar"_s);
    QTest::keyClick(test, Qt::Key_Down);
    QCOMPARE(test->text(), u"8.0 bar"_s);
    QTest::keyClick(test, Qt::Key_Up);
    QCOMPARE(test->text(), u"8.5 bar"_s);
}

void TestEngineering::testAndWorkingTypedTogetherAreBothSent_data()
{
    QTest::addColumn<double>("test");
    QTest::addColumn<double>("working");
    QTest::addColumn<QString>("typedTest");
    QTest::addColumn<QString>("typedWorking");
    QTest::addColumn<bool>("clicks"); // a click takes the focus, which sends the first number
    QTest::addColumn<double>("sentTest");
    QTest::addColumn<double>("sentWorking");
    QTest::newRow("up, one after the other")
            << 9.0 << 6.0 << u"12"_s << u"11"_s << true << 12.0 << 11.0;
    QTest::newRow("up") << 9.0 << 6.0 << u"12"_s << u"11"_s << false << 12.0 << 11.0;
    QTest::newRow("down") << 9.0 << 6.0 << u"5"_s << u"4"_s << false << 5.0 << 4.0;
    QTest::newRow("not legal together") << 9.0 << 6.0 << u"7"_s << u"8"_s << false << 7.0 << 7.0;
}

void TestEngineering::testAndWorkingTypedTogetherAreBothSent()
{
    QFETCH(double, test);
    QFETCH(double, working);
    QFETCH(QString, typedTest);
    QFETCH(QString, typedWorking);
    QFETCH(bool, clicks);
    QFETCH(double, sentTest);
    QFETCH(double, sentWorking);
    readyTest();
    if (QTest::currentTestFailed())
        return;
    QTemporaryDir folder;
    const QString path = folder.filePath(u"unit.hydro"_s);
    QString error;
    QVERIFY(saveProject(path, window->project(), error));
    QVERIFY(window->openFile(path));
    clickTestMode();
    QCOMPARE(testValue(Value::TestPressure), test);
    QCOMPARE(testValue(Value::WorkingPressure), working);
    QDoubleSpinBox *testSpin = spinOf(Value::TestPressure);
    QDoubleSpinBox *workingSpin = spinOf(Value::WorkingPressure);
    typeInto(testSpin, typedTest);
    if (QTest::currentTestFailed())
        return;
    if (clicks) {
        typeInto(workingSpin, typedWorking);
    } else {
        QTest::keyClick(workingSpin, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClicks(workingSpin, typedWorking);
        QCOMPARE(window->undoStack().count(), 0);
    }
    QTest::keyClick(clicks ? workingSpin : testSpin, Qt::Key_S, Qt::ControlModifier);
    Project saved(window->project().catalog());
    QCOMPARE(openProject(path, saved).status, OpenResult::Status::Opened);
    QCOMPARE(saved.value(pressureTestId(), Value::TestPressure), sentTest);
    QCOMPARE(saved.value(pressureTestId(), Value::WorkingPressure), sentWorking);
    QCOMPARE(window->undoStack().count(), 2);
    QVERIFY(window->undoStack().isClean());
}

void TestEngineering::aTickLeavesTheTypedNumberAlone()
{
    readyTest();
    if (QTest::currentTestFailed())
        return;
    Simulation &simulation = window->simulation();
    QDoubleSpinBox *spin = spinOf(Value::TestPressure);
    typeInto(spin, u"1"_s);
    if (QTest::currentTestFailed())
        return;
    const QString typed = spin->text();
    QCOMPARE(typed, u"1 bar"_s);
    QSignalSpy solved(&simulation, &Simulation::solved);
    QSignalSpy advanced(&simulation, &Simulation::advanced);
    simulation.step(1);
    QCOMPARE_GT(advanced.size() + solved.size(), 0);
    QCOMPARE(spin->text(), typed);
    QVERIFY(simulation.setNightPressure(true));
    QCOMPARE_GT(solved.size(), 0);
    QCOMPARE(spin->text(), typed);
    QVERIFY(spin->hasFocus());
    QTest::keyClicks(spin, u"2.5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(testValue(Value::TestPressure), 12.5);
}

void TestEngineering::pumpedWaterKeepsTheOldTestValue()
{
    readyTest();
    if (QTest::currentTestFailed())
        return;
    for (int stroke = 0; stroke < 3; ++stroke)
        QTest::mouseClick(named<QPushButton>(u"pumpButton"_s), Qt::LeftButton);
    QCOMPARE(labelText(u"needleLabel"_s), u"3.0 bar"_s);
    typeAndEnter(Value::TestPressure, u"7"_s);
    QCOMPARE(message(), u"Release the pressure first"_s);
    QCOMPARE(spinOf(Value::TestPressure)->text(), u"9.0 bar"_s);
    QCOMPARE(testValue(Value::TestPressure), 9.0);
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(window->simulation().needle(), 3.0);
    // An unchanged field asks nothing and drops no test.
    window->statusBar()->clearMessage();
    QTest::keyClick(spinOf(Value::TestPressure), Qt::Key_Return);
    QVERIFY(message() != u"Release the pressure first"_s);
    QCOMPARE(window->simulation().testStage(), TestStage::Pumping);

    // Both pressures changed, legal together: neither is stored, and each field is put back.
    QDoubleSpinBox *working = spinOf(Value::WorkingPressure);
    QTest::keyClick(working, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClicks(working, u"5"_s);
    typeAndEnter(Value::TestPressure, u"7"_s);
    QCOMPARE(message(), u"Release the pressure first"_s);
    QCOMPARE(spinOf(Value::TestPressure)->text(), u"9.0 bar"_s);
    QCOMPARE(working->text(), u"6.0 bar"_s);
    QCOMPARE(owners(), QStringList());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(window->simulation().testStage(), TestStage::Pumping);
}

void TestEngineering::typedTestValueIsSaved_data()
{
    QTest::addColumn<bool>("byNew");
    QTest::newRow("save") << false;
    QTest::newRow("new") << true;
}

void TestEngineering::typedTestValueIsSaved()
{
    QFETCH(bool, byNew);
    readyTest();
    if (QTest::currentTestFailed())
        return;
    QTemporaryDir folder;
    const QString path = folder.filePath(u"unit.hydro"_s);
    QString error;
    QVERIFY(saveProject(path, window->project(), error));
    QVERIFY(window->openFile(path));
    clickTestMode();
    QDoubleSpinBox *spin = spinOf(Value::TestPressure);
    typeInto(spin, u"8.5"_s);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(window->undoStack().isClean());
    if (byNew) {
        QVERIFY(answerSaveBox(u"saveChangesSave"_s,
                              [&] { QTest::keyClick(spin, Qt::Key_N, Qt::ControlModifier); }));
        QVERIFY(window->filePath().isEmpty());
        QVERIFY(window->project().partIds().isEmpty());
    } else {
        QTest::keyClick(spin, Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(testValue(Value::TestPressure), 8.5);
        QCOMPARE(window->undoStack().count(), 1);
    }
    QVERIFY(window->undoStack().isClean());
    Project saved(window->project().catalog());
    QCOMPARE(openProject(path, saved).status, OpenResult::Status::Opened);
    QCOMPARE(saved.value(pressureTestId(), Value::TestPressure), 8.5);
    if (byNew) // the new unit has none of it
        QCOMPARE(owners(), QStringList());
}

void TestEngineering::typedTestValueGoesNowhereElse_data()
{
    QTest::addColumn<QString>("what");
    for (const QString &what : { u"mode off"_s, u"mode off under pressure"_s, u"details off"_s,
                                 u"undo"_s, u"language"_s, u"open"_s })
        QTest::newRow(qPrintable(what)) << what;
}

// What takes the field from under a half-typed number without a click in the window: leaving the
// mode or the details sends it, as leaving the field does; the rest drops it, and no edit is pushed
// into another unit or in the middle of an undo.
void TestEngineering::typedTestValueGoesNowhereElse()
{
    QFETCH(QString, what);
    readyTest();
    if (QTest::currentTestFailed())
        return;
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor->setValue(riserId(Line::Cold), Value::DayPressure, 5));
    if (what == u"mode off under pressure"_s)
        QTest::mouseClick(named<QPushButton>(u"pumpButton"_s), Qt::LeftButton);
    typeInto(spinOf(Value::TestPressure), u"8"_s);
    if (QTest::currentTestFailed())
        return;
    QCOMPARE(window->undoStack().count(), 1);
    int steps = 2;
    double sent = 8;
    if (what.startsWith(u"mode off"_s)) {
        clickTestMode();
        QVERIFY(named<QDockWidget>(u"pressureTestDock"_s)->isHidden());
    } else if (what == u"details off"_s) {
        named<QAction>(u"engineeringDetailsAction"_s)->setChecked(false);
        QVERIFY(!visible(u"valueRow_testPressure"_s));
    } else {
        sent = TestPressure;
        if (what == u"undo"_s) {
            QVERIFY(editor->undo());
            QVERIFY(window->undoStack().canRedo());
            steps = 1;
        } else if (what == u"language"_s) {
            installLanguage(Language::Russian);
            QCoreApplication::processEvents();
            QCOMPARE(spinOf(Value::TestPressure)->text(), u"9,0 бар"_s);
            steps = 1;
        } else {
            QTemporaryDir folder;
            const QString path = folder.filePath(u"other.hydro"_s);
            QString error;
            QVERIFY(saveProject(path, Project(window->project().catalog()), error));
            QVERIFY(window->openFile(path));
            QVERIFY(!window->simulation().isTestMode());
            steps = 0;
        }
    }
    canvas->setFocus();
    QCOMPARE(testValue(Value::TestPressure), sent);
    QCOMPARE(window->undoStack().count(), steps);
}

// New hides the panel, which takes the focus from a field that still shows the old unit's number.
void TestEngineering::newUnitTakesNoTestValueFromTheOld()
{
    readyTest();
    if (QTest::currentTestFailed())
        return;
    typeAndEnter(Value::TestPressure, u"8"_s);
    if (QTest::currentTestFailed())
        return;
    window->undoStack().setClean();
    QDoubleSpinBox *spin = spinOf(Value::TestPressure);
    QVERIFY(spin->hasFocus());
    QTest::keyClick(spin, Qt::Key_N, Qt::ControlModifier);
    QVERIFY(window->project().partIds().isEmpty());
    QVERIFY(!window->simulation().isTestMode());
    QCOMPARE(owners(), QStringList());
    QCOMPARE(window->undoStack().count(), 0);
}

void TestEngineering::tutorialTakesNoTestValueFromTheOld_data()
{
    QTest::addColumn<bool>("saved");
    QTest::newRow("half-typed") << false; // counts as a change, so the unit is asked about
    QTest::newRow("saved") << true;
}

// The tutorial puts an empty unit in place of the old one, as New does.
void TestEngineering::tutorialTakesNoTestValueFromTheOld()
{
    QFETCH(bool, saved);
    readyTest();
    if (QTest::currentTestFailed())
        return;
    QDoubleSpinBox *spin = spinOf(Value::TestPressure);
    typeInto(spin, u"8"_s);
    if (QTest::currentTestFailed())
        return;
    if (saved) {
        QTest::keyClick(spin, Qt::Key_Return);
        window->undoStack().setClean();
    }
    const bool asked = answerSaveBox(u"saveChangesDiscard"_s, [this] {
        QTest::mouseMove(window.get(), { 1, 1 });
        auto *menu = named<QMenu>(u"helpMenu"_s);
        clickMenuBarItem(*window, menu);
        clickMenuItem(menu, named<QAction>(u"tutorialAction"_s));
    });
    QCOMPARE(asked, !saved);
    QVERIFY(window->tutorialRunning());
    QVERIFY(window->project().partIds().isEmpty());
    QVERIFY(!window->simulation().isTestMode());
    canvas->setFocus();
    QCOMPARE(owners(), QStringList());
    QCOMPARE(window->undoStack().count(), 0);
}

void TestEngineering::focusInTheTestPanelEditsNothing()
{
    readyTest();
    if (QTest::currentTestFailed())
        return;
    for (int stroke = 0; stroke < 9; ++stroke)
        QTest::mouseClick(named<QPushButton>(u"pumpButton"_s), Qt::LeftButton);
    QCOMPARE(window->simulation().testStage(), TestStage::Holding);
    for (const Value value : TestValues) {
        QDoubleSpinBox *spin = spinOf(value);
        QVERIFY(spin && spin->isVisible());
        QTest::mouseClick(spin, Qt::LeftButton, {}, { spin->width() / 4, spin->height() / 2 });
        QTRY_VERIFY(spin->hasFocus());
        QTest::keyClick(spin, Qt::Key_Return);
    }
    canvas->setFocus();
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(window->simulation().testStage(), TestStage::Holding);
    QCOMPARE(owners(), QStringList());
}

void TestEngineering::textsFollowTheUnit()
{
    pause();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    const auto tip = [this](const QString &name) { return named<QAction>(name)->toolTip(); };
    const QString night = u"nightPressureAction"_s, drop = u"pressureDropAction"_s;
    const QString test = u"pressureTestAction"_s;
    QVERIFY(tip(night).contains(u"7.5 bar"_s));
    QVERIFY(tip(drop).contains(u"1.5 bar"_s));
    QVERIFY(tip(test).contains(u"9.0 bar"_s));

    toggleDetails();
    clickRiser(Line::Cold);
    typeAndEnter(Value::NightPressure, u"8"_s);
    typeAndEnter(Value::DropPressure, u"1"_s);
    clickRiser(Line::Hot);
    typeAndEnter(Value::NightPressure, u"8"_s);
    QVERIFY(editor->setValue(pressureTestId(), Value::TestPressure, 8));
    if (QTest::currentTestFailed())
        return;
    QVERIFY(simulation.setNightPressure(true));
    QCOMPARE(message(), u"Night pressure: the risers are at 8.0 bar"_s);
    QCOMPARE(tip(night),
             u"Raises both risers to 8.0 bar, as at night when the building uses little water."_s);
    QCOMPARE(
            tip(drop),
            u"Lowers the cold riser to 1.0 bar, as when the building draws a lot of cold water."_s);
    QCOMPARE(
            tip(test),
            u"Pressure test\nPrepares the unit and tests it with a hand pump at 8.0 bar, as plumbers do before the water goes on."_s);

    typeAndEnter(Value::NightPressure, u"6"_s);
    const QString both = u"Night pressure: the cold riser is at 8.0 bar, the hot one at 6.0 bar"_s;
    const QString bothTip
            = u"Raises the cold riser to 8.0 bar and the hot one to 6.0 bar, as at night when the building uses little water."_s;
    QCOMPARE(message(), both);
    QCOMPARE(tip(night), bothTip);
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"status-night"_s));

    for (const auto &[code, nightText, coldAt, hotAt, oneAt, testAt] :
         { std::tuple{ u"ru"_s,
                       u"Ночное давление: в холодном стояке 8,0 бар, в горячем — 6,0 бар"_s,
                       u"в холодном стояке до 8,0 бар"_s, u"в горячем — до 6,0 бар"_s,
                       u"в холодном стояке до 1,0 бар"_s, u"при 8,0 бар"_s },
           std::tuple{
                   u"kk"_s,
                   u"Түнгі қысым: суық су тік құбырында 8,0 бар, ыстық су тік құбырында 6,0 бар"_s,
                   u"Суық су тік құбырындағы қысымды 8,0 бар мәніне дейін"_s,
                   u"ыстық су тік құбырындағы қысымды 6,0 бар мәніне дейін"_s,
                   u"Суық су тік құбырындағы қысымды 1,0 бар дейін"_s, u"8,0 бар қысымда"_s } }) {
        chooseLanguage(code);
        QCOMPARE(message(), nightText);
        QVERIFY2(tip(night).contains(coldAt), qPrintable(tip(night)));
        QVERIFY2(tip(night).contains(hotAt), qPrintable(tip(night)));
        QVERIFY2(tip(drop).contains(oneAt), qPrintable(tip(drop)));
        QVERIFY2(tip(test).contains(testAt), qPrintable(tip(test)));
        QVERIFY(saveScreenshot(*window, u"f14"_s, u"status-night-"_s + code));
        QToolTip::showText(window->mapToGlobal(QPoint(500, 300)), tip(night), window.get());
        const QWidgetList tops = QApplication::topLevelWidgets();
        const auto shown = std::ranges::find_if(tops, [](const QWidget *top) {
            return top->isVisible() && top->inherits("QTipLabel");
        });
        QVERIFY(shown != tops.end());
        QVERIFY(saveScreenshot(**shown, u"f14"_s, u"tooltip-night-"_s + code));
        QToolTip::hideText();
    }
    chooseLanguage(u"en"_s);
    QCOMPARE(message(), both);
    QCOMPARE(tip(night), bothTip);

    // The hot riser's 6, the test's 8, the hot one's 8, the drop and the cold one's 8, undone.
    QVERIFY(editor->undo());
    QCOMPARE(message(), u"Night pressure: the risers are at 8.0 bar"_s);
    QVERIFY(tip(night).startsWith(u"Raises both risers to 8.0 bar"_s));
    QVERIFY(editor->undo());
    QVERIFY(tip(test).contains(u"9.0 bar"_s));
    QVERIFY(editor->undo());
    QCOMPARE(message(), u"Night pressure: the cold riser is at 8.0 bar, the hot one at 7.5 bar"_s);
    QVERIFY(simulation.setPressureDrop(true));
    QCOMPARE(message(), u"Pressure drop: the cold riser is at 1.0 bar"_s);
    QVERIFY(editor->undo());
    QCOMPARE(message(), u"Pressure drop: the cold riser is at 1.5 bar"_s);
    QVERIFY(tip(drop).contains(u"1.5 bar"_s));
    QVERIFY(simulation.setPressureDrop(false));
    QVERIFY(editor->undo());
    QCOMPARE(message(), u"Night pressure: the risers are at 7.5 bar"_s);
    QVERIFY(tip(night).startsWith(u"Raises both risers to 7.5 bar"_s));
}

void TestEngineering::testValuesFitInEveryLanguage_data()
{
    QTest::addColumn<QString>("language");
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s })
        QTest::newRow(qPrintable(code)) << code;
}

void TestEngineering::testValuesFitInEveryLanguage()
{
    QFETCH(QString, language);
    readyTest();
    if (QTest::currentTestFailed())
        return;
    chooseLanguage(language);
    typeAndEnter(Value::TestPressure, language == u"en"_s ? u"10.5"_s : u"10,5"_s);
    if (QTest::currentTestFailed())
        return;
    const QString suffix = language == u"en"_s ? QString() : u'-' + language;
    const QWidget *panel = named<QWidget>(u"pressureTestPanel"_s);
    auto *area = qobject_cast<QScrollArea *>(panel->parentWidget()->parentWidget());
    QVERIFY(area);
    const auto check = [&] {
        checkFits(panel);
        for (const Value value : TestValues)
            QVERIFY(spinOf(value)->isVisible());
    };
    check();
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"test-values"_s + suffix));
    QVERIFY(!area->verticalScrollBar()->isVisible());

    // With a result in a shorter window the panel scrolls, and its bar takes room of its own.
    typeAndEnter(Value::HoldMinutes, u"1"_s);
    Simulation &simulation = window->simulation();
    for (int stroke = 0; stroke < 11; ++stroke)
        QVERIFY(simulation.stroke());
    simulation.step(60);
    while (simulation.testStage() == TestStage::Lowering)
        QVERIFY(simulation.release());
    simulation.step(60);
    QCOMPARE(simulation.testStage(), TestStage::Done);
    window->resize(window->width(), 520);
    check();
    QVERIFY(area->verticalScrollBar()->isVisible());
    area->ensureWidgetVisible(spinOf(Value::HoldMinutes));
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"test-values-scrolled"_s + suffix));
}

void TestEngineering::buildFlat(const QString &path)
{
    Project &project = window->project();
    project.replace(Project(project.catalog()));
    unit = {};
    for (const Line line : { Line::Cold, Line::Hot }) {
        QStringList ids;
        for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s,
                                     u"meter"_s, u"check-valve"_s, u"reducer"_s, u"tee"_s })
            ids << add(project, type, { .line = line, .index = static_cast<int>(ids.size()) });
        const QString gauge = add(project, u"gauge-10"_s, { .host = ids.at(5) });
        const QString arrestor = add(project, u"arrestor"_s, { .host = ids.at(6) });
        const QString section = add(project, u"manifold-3"_s, { .line = line });
        add(project, u"manifold-cap"_s, { .line = line });
        if (line == Line::Hot)
            continue;
        unit.valve = ids.at(0);
        unit.motorized = ids.at(1);
        unit.strainer = ids.at(2);
        unit.meter = ids.at(3);
        unit.checkValve = ids.at(4);
        unit.reducer = ids.at(5);
        unit.gauge = gauge;
        unit.arrestor = arrestor;
        unit.section = section;
        unit.joint = unit.strainer + u'|' + unit.meter;
    }
    unit.mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    unit.toilet = project.addFixture({ {}, u"toilet-cistern"_s, 480 });
    unit.machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    const QString hotSection = project.manifold(Line::Hot).first().id;
    const auto pipe = [&](const QString &section, const QString &outlet, const QString &fixture,
                          const QString &inlet, double length) {
        return project.addPipe(
                { {}, { section, outlet }, { fixture, inlet }, u"ppr-20"_s, length });
    };
    unit.pipe = pipe(unit.section, u"outlet-1"_s, unit.mixer, u"cold"_s, 8);
    pipe(hotSection, u"outlet-1"_s, unit.mixer, u"hot"_s, 8);
    pipe(unit.section, u"outlet-2"_s, unit.toilet, u"cold"_s, 1.5);
    pipe(unit.section, u"outlet-3"_s, unit.machine, u"cold"_s, 3);
    QCOMPARE(project.pipes().size(), 4);
    QString error;
    QVERIFY2(saveProject(path, project, error), qPrintable(error));
    QVERIFY(window->openFile(path));
    pause();
    openWater();
}

void TestEngineering::openWater()
{
    const Simulation &simulation = window->simulation();
    const Project &project = window->project();
    const auto openValve = [&](const QString &id, int outlet) {
        if (!simulation.isOpen(id, outlet))
            clickHandle(id, outlet);
        QVERIFY(simulation.isOpen(id, outlet));
    };
    for (const Line line : { Line::Cold, Line::Hot }) {
        for (const PlacedPart &part : project.lineParts(line)) {
            if (simulation.hasValve(part.id))
                openValve(part.id, 0);
        }
    }
    for (const Pipe &pipe : project.pipes())
        openValve(pipe.outlet.id, pipe.outlet.port.last(1).toInt()); // "outlet-<n>"
}

void TestEngineering::clickHandle(const QString &id, int outlet)
{
    const PartItem *item = scene->partItem(id);
    QVERIFY(item);
    clickAt(item->mapToScene(item->handleTarget(outlet).center()));
}

void TestEngineering::clickButton(const QString &fixture)
{
    const PartItem *item = scene->partItem(fixture);
    QVERIFY(item);
    clickAt(item->mapToScene(item->buttonTarget().center()));
}

void TestEngineering::clickPanelButton(const QString &name)
{
    auto *button = named<QPushButton>(name);
    QVERIFY2(button && button->isVisible(), qPrintable(name));
    QTest::mouseClick(button, Qt::LeftButton);
    QCoreApplication::processEvents(); // the panel is laid out on the event loop
}

void TestEngineering::clickBrokenMenu(const QString &action)
{
    const QPoint point
            = viewportPoint(canvas, window->project().partRect(unit.checkValve).center());
    QTest::mouseMove(canvas->viewport(), point);
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, point);
    auto *menu = named<QMenu>(u"partContextMenu"_s);
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    auto *item = named<QAction>(action);
    QVERIFY(menu->actions().contains(item));
    clickMenuItem(menu, item);
}

void TestEngineering::openRecent()
{
    auto *file = named<QMenu>(u"fileMenu"_s);
    auto *recent = named<QMenu>(u"recentMenu"_s);
    QTest::mouseMove(window.get(), { 1, 1 });
    clickMenuBarItem(*window, file);
    openSubmenu(file, recent);
    clickMenuItem(recent, recent->actions().constFirst());
}

void TestEngineering::restart()
{
    window.reset();
    createWindow();
    if (QTest::currentTestFailed())
        return;
    pause();
    openRecent();
    QCOMPARE(window->project().pipes().size(), 4);
}

int TestEngineering::fillSeconds()
{
    Simulation &simulation = window->simulation();
    clickButton(unit.toilet);
    int seconds = 0;
    for (; seconds < 600 && simulation.isOn(unit.toilet); ++seconds)
        simulation.step(1);
    return seconds;
}

double TestEngineering::machineKnock()
{
    const Simulation &simulation = window->simulation();
    clickButton(unit.machine);
    const bool ran = simulation.isOn(unit.machine);
    clickButton(unit.machine);
    const QList<LineKnock> lines = simulation.lastKnock().lines;
    return ran && !simulation.isOn(unit.machine) && lines.size() == 1 ? lines.first().spike : -1;
}

QStringList TestEngineering::brokenNames() const
{
    const Project &project = window->project();
    QStringList names;
    for (const QString &object : window->simulation().broken()) {
        const std::optional<Joint> joint = project.joint(object);
        names << (joint ? project.designation(joint->a) + u" – "_s + project.designation(joint->b)
                        : project.designation(object));
    }
    return names;
}

QStringList TestEngineering::readings() const
{
    QStringList texts{ labelText(u"coldRiserLabel"_s), labelText(u"hotRiserLabel"_s), message() };
    for (const QGraphicsItem *item : scene->items(Qt::AscendingOrder)) {
        const auto *text = dynamic_cast<const TextItem *>(item);
        if (text && text->isVisible())
            texts << text->text();
    }
    const Solution &water = window->simulation().solution();
    for (const double number : water.pressures + water.flows)
        texts << QString::number(number, 'g', QLocale::FloatingPointShortest);
    return texts;
}

void TestEngineering::shootStep(const QString &step)
{
    QTest::qWait(50); // the docks are laid out on the event loop
    QVERIFY(saveScreenshot(*window, u"f14"_s, step));
}

// The design's scenario, its ten steps in order on one unit.
void TestEngineering::scenario()
{
    QTemporaryDir folder;
    buildFlat(folder.filePath(u"flat.hydro"_s));
    for (void (TestEngineering::*step)() :
         { &TestEngineering::step1OffShowsNothingNew, &TestEngineering::step2OnShowsTheRows,
           &TestEngineering::step3ALongPipeTakesFlow, &TestEngineering::step4ALowRiserFillsSlowly,
           &TestEngineering::step5UndoPutsBothBack, &TestEngineering::step6ASlowCloseKnocksSofter,
           &TestEngineering::step7TwelveBarBreaksUntilReplaced,
           &TestEngineering::step8TheTestFollowsItsValues,
           &TestEngineering::step9TheFileAndTheSettingKeepAll,
           &TestEngineering::step10BothStatesInBothLanguages }) {
        if (QTest::currentTestFailed())
            return;
        (this->*step)();
    }
}

void TestEngineering::step1OffShowsNothingNew()
{
    const auto nothingNew = [this] {
        QVERIFY(visibleRows().isEmpty());
        QVERIFY(!visible(u"engineeringHeading"_s));
    };
    clickJoint(unit.joint);
    nothingNew();
    clickPipe(unit.pipe);
    nothingNew();
    clickFixture(unit.mixer);
    nothingNew();
    clickPart(unit.strainer);
    nothingNew();
    shootStep(u"scenario-1-off"_s);
    clickRiser(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), QString());
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(visible(u"propertiesEmpty"_s));
    nothingNew();
}

void TestEngineering::step2OnShowsTheRows()
{
    toggleDetails();
    const auto rowsOf = [this](const QString &object, const QString &kind) {
        checkRows(object);
        QVERIFY(!visibleRows().isEmpty());
        shootStep(u"scenario-2-"_s + kind);
    };
    clickPart(unit.strainer);
    rowsOf(unit.strainer, u"part"_s);
    clickJoint(unit.joint);
    rowsOf(unit.joint, u"joint"_s);
    clickPipe(unit.pipe);
    rowsOf(unit.pipe, u"pipe"_s);
    clickFixture(unit.mixer);
    rowsOf(unit.mixer, u"fixture"_s);
    clickRiser(Line::Cold);
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    rowsOf(riserId(Line::Cold), u"riser"_s);
}

void TestEngineering::step3ALongPipeTakesFlow()
{
    const Simulation &simulation = window->simulation();
    clickButton(unit.mixer);
    QCOMPARE_LE(qAbs(simulation.pipeFlow(unit.pipe) - 4.405), 0.01);
    const double tap = simulation.fixtureFlow(unit.mixer);
    QCOMPARE_LE(qAbs(tap - 8.810), 0.01);
    clickPipe(unit.pipe);
    auto *length = named<QDoubleSpinBox>(u"pipeLengthSpin"_s);
    typeInto(length, u"40"_s);
    if (QTest::currentTestFailed())
        return;
    QTest::keyClick(length, Qt::Key_Return);
    QCOMPARE(window->project().pipe(unit.pipe)->length, 40.0);
    QCOMPARE_LE(qAbs(simulation.pipeFlow(unit.pipe) - 3.618), 0.01);
    // Hot water makes up for most of it at the tap.
    QCOMPARE_LT(simulation.fixtureFlow(unit.mixer), tap - 0.01);
    shootStep(u"scenario-3-long-pipe"_s);
}

void TestEngineering::step4ALowRiserFillsSlowly()
{
    clickButton(unit.mixer); // off, or hot water would come over through it and help to fill
    QCOMPARE(fillSeconds(), 50);
    clickRiser(Line::Cold);
    typeAndEnter(Value::DayPressure, u"1"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 1.0 bar"_s);
    QCOMPARE(fillSeconds(), 87);
    shootStep(u"scenario-4-low-riser"_s);
}

void TestEngineering::step5UndoPutsBothBack()
{
    const Simulation &simulation = window->simulation();
    QCOMPARE(window->undoStack().count(), 2);
    undo();
    QCOMPARE(simulation.riserPressure(Line::Cold), 4.0);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 4.0 bar"_s);
    undo();
    QCOMPARE(window->project().pipe(unit.pipe)->length, 8.0);
    QCOMPARE(owners(), QStringList());
    clickButton(unit.mixer);
    QCOMPARE_LE(qAbs(simulation.pipeFlow(unit.pipe) - 4.405), 0.01);
    QCOMPARE_LE(qAbs(simulation.fixtureFlow(unit.mixer) - 8.810), 0.01);
    clickButton(unit.mixer);
}

void TestEngineering::step6ASlowCloseKnocksSofter()
{
    const double atOnce = machineKnock();
    QCOMPARE_LE(qAbs(atOnce - 1.658), 0.001);
    QCOMPARE(message(),
             u"Washing machine shut off: water hammer, cold line up to 4.7 bar, WA1 softened it"_s);
    clickFixture(unit.machine);
    typeAndEnter(Value::ClosingTime, u"0.05"_s);
    QCOMPARE(window->project().value(unit.machine, Value::ClosingTime), 0.05);
    QCOMPARE(machineKnock(), atOnce / 4); // 2 x 3 m / (480 m/s x 0.05 s)
    QCOMPARE(message(),
             u"Washing machine shut off: water hammer, cold line up to 3.4 bar, WA1 softened it"_s);
}

void TestEngineering::step7TwelveBarBreaksUntilReplaced()
{
    const Simulation &simulation = window->simulation();
    const QStringList broken{ u"F1 – WM1"_s, u"WM1 – CV1"_s, u"CV1"_s };
    const QString leaks = u"CV1 leaks: damaged at 12.0 bar, rated 10.0 bar"_s;
    const auto leaking = [&] {
        QList<LeakKind> kinds;
        for (const Leak &leak : simulation.leaks())
            kinds << leak.kind;
        return kinds == QList{ LeakKind::JointDamage, LeakKind::JointDamage, LeakKind::Damage };
    };
    QCOMPARE(brokenNames(), QStringList());
    clickRiser(Line::Cold);
    typeAndEnter(Value::DayPressure, u"12"_s);
    QCOMPARE(brokenNames(), broken);
    QVERIFY(leaking());
    QCOMPARE(message(), leaks);
    shootStep(u"scenario-7-broken"_s);
    clickBrokenMenu(u"replaceAction"_s);
    QCOMPARE(message(), u"CV1 broke again at 12.0 bar: lower the pressure first"_s);
    QCOMPARE(brokenNames(), broken);
    QVERIFY(leaking());
    shootStep(u"scenario-7-broke-again"_s);

    undo();
    QCOMPARE(simulation.riserPressure(Line::Cold), 4.0);
    QCOMPARE(brokenNames(), broken);
    QVERIFY(leaking());
    QCOMPARE(message(), leaks);
    clickBrokenMenu(u"replaceAllAction"_s);
    QCOMPARE(brokenNames(), QStringList());
    QVERIFY(simulation.leaks().isEmpty());
    QCOMPARE(message(), u"Ready"_s);
}

// The hot line is made ready for the test: only a running one names the hold time.
void TestEngineering::step8TheTestFollowsItsValues()
{
    const Project &project = window->project();
    const Simulation &simulation = window->simulation();
    clickTestMode();
    typeAndEnter(Value::TestPressure, u"8"_s);
    typeAndEnter(Value::HoldMinutes, u"10"_s);
    QCOMPARE(testValue(Value::TestPressure), 8.0);
    QCOMPARE(testValue(Value::HoldMinutes), 10.0);
    QVERIFY(named<QAction>(u"pressureTestAction"_s)->toolTip().contains(u"8.0 bar"_s));

    const QString section = project.manifold(Line::Hot).constFirst().id;
    clickPanelButton(u"attachPumpButton"_s);
    clickAt(project.portPosition(section, u"outlet-3"_s));
    QCOMPARE(simulation.pump(), std::optional(PortRef{ section, u"outlet-3"_s }));
    QCOMPARE(labelText(u"stageLabel"_s), u"Pump to 8.0 bar"_s);

    const int unprepared = window->undoStack().index();
    const QList<PlacedPart> hot = project.lineParts(Line::Hot);
    const QString inlet = hot.at(0).id;
    const QString reducer = hot.at(5).id;
    const QString tee = hot.at(6).id;
    const QString gauge = project.sidePart(reducer)->id;
    const QString arrestor = project.sidePart(tee)->id;
    const auto swap = [&](const QString &part, const QString &type, QPointF place) {
        clickPart(part);
        QTest::keyClick(canvas, Qt::Key_Delete);
        QVERIFY(!project.part(part));
        dropPart(canvas, named<PaletteWidget>(u"paletteTree"_s), type,
                 viewportPoint(canvas, place));
    };
    const QRectF above = project.partRect(hot.at(2).id);
    swap(hot.at(3).id, u"meter-spacer"_s, { above.center().x(), above.bottom() });
    swap(gauge, u"plug-1-4"_s, project.portPosition(reducer, u"side"_s));
    swap(arrestor, u"plug-1-2"_s, project.portPosition(tee, u"side"_s));
    QCOMPARE(window->undoStack().index(), unprepared + 6);
    clickHandle(inlet);
    clickPanelButton(u"plugOutletsButton"_s);
    clickHandle(section, 3);
    QVERIFY(simulation.testChecks().ready());
    for (int stroke = 0; stroke < 8; ++stroke)
        clickPanelButton(u"pumpButton"_s);
    QCOMPARE(labelText(u"needleLabel"_s), u"8.0 bar"_s);
    QCOMPARE(labelText(u"stageLabel"_s), u"Stage 1 of 2: hold at 8.0 bar"_s);
    QCOMPARE(labelText(u"timeLeftLabel"_s), u"10:00 left"_s);
    shootStep(u"scenario-8-test"_s);

    // Out of the test, the line as it was.
    for (int click = 0; click < 8; ++click)
        clickPanelButton(u"releaseButton"_s);
    QVERIFY(!simulation.holdsPressure());
    clickHandle(section, 3);
    clickPanelButton(u"detachPumpButton"_s);
    clickTestMode();
    while (window->undoStack().index() > unprepared)
        undo();
    clickHandle(inlet);
    QCOMPARE(project.lineParts(Line::Hot), hot);
    QVERIFY(simulation.leaks().isEmpty());
}

void TestEngineering::step9TheFileAndTheSettingKeepAll()
{
    const Project &project = window->project();
    clickPart(unit.strainer);
    typeAndEnter(Value::Loss, u"8"_s);
    clickJoint(unit.joint);
    typeAndEnter(Value::RatedPressure, u"12"_s);
    clickPipe(unit.pipe);
    typeAndEnter(Value::InnerDiameter, u"13"_s);
    clickRiser(Line::Cold);
    typeAndEnter(Value::NightPressure, u"7"_s);
    // A value on each kind of object, with the machine's and the test's from the steps before.
    QCOMPARE(owners(),
             (QStringList{ unit.strainer, unit.joint, unit.machine, unit.pipe, riserId(Line::Cold),
                           pressureTestId() }));
    Project before(project.catalog());
    before.replace(project);
    QTest::keyClick(canvas, Qt::Key_S, Qt::ControlModifier);
    QVERIFY(window->undoStack().isClean());
    QTest::keyClick(canvas, Qt::Key_N, Qt::ControlModifier);
    QVERIFY(project.partIds().isEmpty());
    QCOMPARE(owners(), QStringList());
    openRecent();
    compareDesigns(project, before);
    if (QTest::currentTestFailed())
        return;

    openWater();
    clickButton(unit.mixer);
    clickButton(unit.machine);
    QCOMPARE_GT(window->simulation().fixtureFlow(unit.machine), 0.0);
    clickPipe(unit.pipe);
    checkRows(unit.pipe);
    const QStringList shown = readings();
    toggleDetails();
    QVERIFY(visibleRows().isEmpty());
    QVERIFY(!visible(u"engineeringHeading"_s));
    QCOMPARE(readings(), shown);

    const auto remembered = [this](bool on) {
        restart();
        QCOMPARE(named<QAction>(u"engineeringDetailsAction"_s)->isChecked(), on);
        clickPipe(unit.pipe);
        QCOMPARE(!visibleRows().isEmpty(), on);
    };
    remembered(false);
    toggleDetails();
    remembered(true);
}

void TestEngineering::step10BothStatesInBothLanguages()
{
    openWater();
    window->resize(1024, 700);
    const QWidget *panel = named<QWidget>(u"propertiesPanel"_s);
    auto *area = qobject_cast<QScrollArea *>(panel->parentWidget()->parentWidget());
    QVERIFY(area);
    for (const QString &language : { u"ru"_s, u"kk"_s }) {
        chooseLanguage(language);
        for (const QString &state : { u"on"_s, u"off"_s }) {
            const auto shootSelected = [&](const QString &kind) {
                checkFits(panel);
                QCOMPARE(visibleRows().isEmpty(), state == u"off"_s);
                area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
                shootStep(language + u'-' + state + u'-' + kind);
            };
            clickPipe(unit.pipe);
            shootSelected(u"pipe"_s);
            clickPart(unit.strainer);
            shootSelected(u"part"_s);
            toggleDetails();
        }
    }
}

// The rings of a page with joints and of one with the pressure test, with the rows showing.
void TestEngineering::tutorialWorksWithDetailsOn()
{
    window->resize(1280, 700); // so low that Properties has to scroll to its fields
    toggleDetails();
    const QList<std::pair<QString, QStringList>> pages{
        { u"joints"_s, QStringList(4, u"jointWayCombo"_s) },
        { u"test-fix"_s, QStringList{ u"sealCombo_1"_s } },
    };
    for (const auto &[page, fields] : pages) {
        window->startTutorial(pageOf(page));
        auto *controller = window->findChild<TutorialController *>();
        QVERIFY(controller);
        const Tutorial &tutorial = controller->tutorial();
        QStringList ringed; // the joint's fields a ring asked for, with the rows showing
        const auto checkRings = [&] {
            checkWidgetRingsShow(*window);
            if (tutorial.nextAction()->kind != TutorialAction::Kind::Joint)
                return;
            for (const QWidget *widget : controller->ringTargets().widgets) {
                QVERIFY(!visibleValues().isEmpty());
                QCOMPARE(visibleValues(), window->project().valuesOf(scene->selectedJointKey()));
                // Whole in the scrolling dock, not only its edges, where the ring is.
                QCOMPARE(widget->visibleRegion(), QRegion(widget->rect()));
                if (ringed.isEmpty())
                    shootStep(u"tutorial-"_s + page);
                ringed << widget->objectName();
            }
        };
        while (!tutorial.isStepDone()) {
            if (tutorial.isWaiting()) {
                QTRY_VERIFY_WITH_TIMEOUT(!tutorial.isWaiting(), 60000);
                continue;
            }
            actOnRing(*window, checkRings);
            if (QTest::currentTestFailed())
                return;
        }
        QCOMPARE(ringed, fields);
    }
}

QTEST_MAIN(TestEngineering)
#include "tst_engineering.moc"
