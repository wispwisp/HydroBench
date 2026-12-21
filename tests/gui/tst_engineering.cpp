// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/engineeringtext.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/valuerow.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/engineering.h"
#include "core/joints.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "designcompare.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGraphicsItem>
#include <QImage>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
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
    QString joint;      // the strainer's to the meter, with a nut connector
    QString riserJoint; // the riser's to the valve, without a fitting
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
    void clickMixer();
    // The riser's pipe, or its label, with the given button.
    void clickRiser(Line line, Qt::MouseButton button = Qt::LeftButton);
    void clickRiserLabel(Line line, Qt::MouseButton button = Qt::RightButton);
    [[nodiscard]] double riserLabelGap(Line line) const; // mm of clear board between the two
    void chooseLanguage(const QString &code);
    void toggleDetails(); // Settings > Show engineering details
    // Clicks into the field and types over its number, without Enter.
    void typeInto(QDoubleSpinBox *spin, const QString &text);
    // The rows are exactly the object's values, each with its name, its number and its default.
    void checkRows(const QString &object);

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    Unit unit;
};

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

void TestEngineering::clickMixer()
{
    const QRectF rect = window->project().fixtureRect(unit.mixer);
    clickAt({ rect.center().x(), rect.bottom() - 10 });
    QCOMPARE(scene->selectedPartId(), unit.mixer);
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

QTEST_MAIN(TestEngineering)
#include "tst_engineering.moc"
