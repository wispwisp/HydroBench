// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/joints.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QScrollBar>
#include <QTest>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// The tutorial's cold line with a gauge on the reducer, an arrestor on the tee, two sections and
// a cap.
void coldUnit(Project &project)
{
    QString reducer, tee;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s }) {
        const QString id = add(project, type, { .line = Line::Cold, .index = index++ });
        if (type == u"reducer"_s)
            reducer = id;
        if (type == u"tee"_s)
            tee = id;
    }
    add(project, u"gauge-10"_s, { .host = reducer });
    add(project, u"arrestor"_s, { .host = tee });
    add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 1 });
    add(project, u"manifold-cap"_s, { .line = Line::Cold });
}

// The tutorial's other line: the line's seven parts, the gauge, the arrestor and sections.
void addLine(Project &project, Line line, int sections)
{
    QString reducer, tee;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s }) {
        const QString id = add(project, type, { .line = line, .index = index++ });
        if (type == u"reducer"_s)
            reducer = id;
        if (type == u"tee"_s)
            tee = id;
    }
    add(project, u"gauge-10"_s, { .host = reducer });
    add(project, u"arrestor"_s, { .host = tee });
    for (int i = 0; i < sections; ++i)
        add(project, u"manifold-3"_s, { .line = line, .index = i });
    add(project, u"manifold-cap"_s, { .line = line });
}

// The tutorial's unit with its six fixtures and nine pipes; returns the fixtures' ids.
QStringList ordinaryUnit(Project &project)
{
    addLine(project, Line::Cold, 2);
    addLine(project, Line::Hot, 1);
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
    return ids;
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

// The key of the joint between the parts with these designations.
QString keyOf(const Project &project, const QString &a, const QString &b)
{
    for (const Joint &joint : project.joints())
        if (project.designation(joint.a) == a && project.designation(joint.b) == b)
            return joint.key;
    qFatal("no such joint");
    return {};
}

QString idOf(const Project &project, const QString &designation)
{
    for (const QString &id : project.partIds())
        if (project.designation(id) == designation)
            return id;
    return {};
}

QStringList itemsOf(const QComboBox &combo)
{
    QStringList items;
    for (int i = 0; i < combo.count(); ++i)
        items << combo.itemText(i);
    return items;
}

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

QString translated(const char *source)
{
    return QCoreApplication::translate("PropertiesPanel", source);
}
} // namespace

class TestProperties : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void showsThePartsBasics();
    void editsTheSetPointWithUndo();
    void setPointStaysInRangeAndSkipsNoOps();
    void directionFollowsFlip();
    void panelClearsWhenItsPartGoes();
    void panelFollowsLanguage();
    void russianSetPointIsPlain();
    void windowClosesWithAnEditInProgress();
    void showsAJointsFittingsAndSeals();
    void changesTheWayWithUndo();
    void changesASealingWithUndo();
    void showsTheServicingCheck();
    void explainsAJointNoFittingCanMake();
    void jointPanelFollowsLanguage();
    void showsAPipe();
    void changesThePipesSystemAndLength();
    void showsAFixture();
    void pipePanelFollowsLanguage();
    void panelClearsWhenItsPipeGoes();
    void aScrollingDockShowsItsWholeWidth_data();
    void aScrollingDockShowsItsWholeWidth();

private:
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return window->findChild<T *>(name);
    }
    // The text of the label, "" when it is hidden.
    [[nodiscard]] QString shown(const QString &name) const
    {
        auto *label = named<QLabel>(name);
        return label && !label->isHidden() ? label->text() : QString();
    }
    // The combo box's current text, "" when it is hidden.
    [[nodiscard]] QString chosen(const QString &name) const
    {
        auto *combo = named<QComboBox>(name);
        return combo && !combo->isHidden() ? combo->currentText() : QString();
    }
    [[nodiscard]] bool visible(const QString &name) const
    {
        auto *widget = named<QWidget>(name);
        return widget && widget->isVisible();
    }
    // The name and text of every visible label in the panel.
    [[nodiscard]] QStringList visibleLabels() const
    {
        QStringList labels;
        for (const QLabel *label : named<QWidget>(u"propertiesPanel"_s)->findChildren<QLabel *>())
            if (label->isVisible())
                labels << label->objectName() + u": "_s + label->text();
        return labels;
    }
    // Clicks the pipe on the canvas, so that the panel shows it.
    void clickPipe(const QString &id)
    {
        auto *canvas = named<CanvasView>(u"canvasView"_s);
        const QPointF point = middleOfLongest(window->project().pipeRoutes().value(id));
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, point));
        QCOMPARE(scene->selectedPipeId(), id);
    }
    QString addAndSelect(const QString &type, const Spot &spot);
    void typeSetPoint(const QString &text); // select-all and type, without Enter

    std::unique_ptr<MainWindow> window;
    EditorScene *scene = nullptr;
};

void TestProperties::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestProperties::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    scene = window->findChild<EditorScene *>();
    QVERIFY(scene);
}

void TestProperties::cleanup()
{
    window.reset();
}

QString TestProperties::addAndSelect(const QString &type, const Spot &spot)
{
    const QString id = add(window->project(), type, spot);
    scene->select(id);
    return id;
}

void TestProperties::typeSetPoint(const QString &text)
{
    auto *spin = named<QDoubleSpinBox>(u"setPointSpin"_s);
    spin->setFocus();
    spin->selectAll();
    QTest::keyClicks(spin, text);
}

void TestProperties::showsThePartsBasics()
{
    QVERIFY(named<QDockWidget>(u"propertiesDock"_s));
    QVERIFY(named<QWidget>(u"propertiesPanel"_s));
    QCOMPARE(shown(u"propertiesEmpty"_s), u"Select a part or a joint to see its properties."_s);
    QVERIFY(!named<QLabel>(u"propertiesName"_s)->isVisible());

    const QString meter = addAndSelect(u"meter"_s, { .line = Line::Cold, .index = 0 });
    QCOMPARE(shown(u"propertiesEmpty"_s), QString());
    QCOMPARE(shown(u"propertiesName"_s), u"Water meter"_s);
    QCOMPARE(shown(u"propertiesDesignation"_s), window->project().designation(meter));
    QCOMPARE(shown(u"propertiesDesignation"_s), u"WM1"_s);
    QCOMPARE(shown(u"propertiesRating"_s), u"Rated pressure: 16 bar"_s);
    QCOMPARE(shown(u"propertiesScale"_s), QString());
    QCOMPARE(shown(u"propertiesDirection"_s), u"With the flow"_s);
    auto *picture = named<QLabel>(u"propertiesPicture"_s);
    QVERIFY(picture->isVisible());
    QCOMPARE(picture->pixmap().deviceIndependentSize().height(), 64.0);
    auto *spin = named<QDoubleSpinBox>(u"setPointSpin"_s);
    QVERIFY(!spin->isVisible());
    chooseTheme(*window, u"light"_s);
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"properties-meter-light"_s));
    chooseTheme(*window, u"dark"_s);

    const QString tee = add(window->project(), u"tee"_s, { .line = Line::Cold, .index = 1 });
    scene->select(add(window->project(), u"gauge-10"_s, { .host = tee }));
    QCOMPARE(shown(u"propertiesRating"_s), QString());
    QCOMPARE(shown(u"propertiesScale"_s), u"Scale: 0\u201310 bar"_s);
    QCOMPARE(shown(u"propertiesDirection"_s), QString());
    QVERIFY(!spin->isVisible());

    const QString reducer = addAndSelect(u"reducer"_s, { .line = Line::Cold, .index = 2 });
    QCOMPARE(shown(u"propertiesName"_s), u"Pressure reducer"_s);
    QCOMPARE(shown(u"propertiesDesignation"_s), window->project().designation(reducer));
    QVERIFY(spin->isVisible());
    QCOMPARE(spin->value(), 3.0);
    QCOMPARE(spin->minimum(), MinSetPoint);
    QCOMPARE(spin->maximum(), MaxSetPoint);
    QCOMPARE(spin->singleStep(), 0.1);
    QCOMPARE(spin->decimals(), 1);
    QCOMPARE(spin->suffix(), u" bar"_s);
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"properties-reducer-dark"_s));
}

void TestProperties::editsTheSetPointWithUndo()
{
    const QString reducer = addAndSelect(u"reducer"_s, { .line = Line::Cold, .index = 0 });
    auto *spin = named<QDoubleSpinBox>(u"setPointSpin"_s);
    typeSetPoint(u"4.5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(window->project().part(reducer)->setPoint, 4.5);
    QCOMPARE(spin->value(), 4.5);

    named<QAction>(u"undoAction"_s)->trigger();
    QCOMPARE(window->project().part(reducer)->setPoint, 3.0);
    QCOMPARE(spin->value(), 3.0);
}

void TestProperties::setPointStaysInRangeAndSkipsNoOps()
{
    const QString reducer = addAndSelect(u"reducer"_s, { .line = Line::Cold, .index = 0 });
    auto *spin = named<QDoubleSpinBox>(u"setPointSpin"_s);
    typeSetPoint(u"9"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    const double value = window->project().part(reducer)->setPoint;
    QVERIFY(value >= MinSetPoint && value <= MaxSetPoint);
    QVERIFY(value != 9.0);
    QVERIFY(spin->value() <= MaxSetPoint);

    const qsizetype count = window->undoStack().count();
    spin->setFocus();
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(window->undoStack().count(), count);
}

void TestProperties::directionFollowsFlip()
{
    addAndSelect(u"meter"_s, { .line = Line::Cold, .index = 0 });
    QCOMPARE(shown(u"propertiesDirection"_s), u"With the flow"_s);
    named<QAction>(u"flipAction"_s)->trigger();
    QCOMPARE(shown(u"propertiesDirection"_s), u"Against the flow"_s);
}

void TestProperties::panelClearsWhenItsPartGoes()
{
    const QString placeholder = u"Select a part or a joint to see its properties."_s;
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    QVERIFY(editor->place(u"meter"_s, { .line = Line::Cold, .index = 0 }));
    scene->select(project.partIds().first());
    QCOMPARE(shown(u"propertiesName"_s), u"Water meter"_s);
    named<QAction>(u"deleteAction"_s)->trigger();
    QVERIFY(project.partIds().isEmpty());
    QCOMPARE(shown(u"propertiesEmpty"_s), placeholder);
    QVERIFY(!named<QLabel>(u"propertiesName"_s)->isVisible());

    // Undoing the delete brings the part back; undoing its placement then takes it away again.
    named<QAction>(u"undoAction"_s)->trigger();
    scene->select(project.partIds().first());
    QCOMPARE(shown(u"propertiesName"_s), u"Water meter"_s);
    named<QAction>(u"undoAction"_s)->trigger();
    QVERIFY(project.partIds().isEmpty());
    QCOMPARE(shown(u"propertiesEmpty"_s), placeholder);
}

void TestProperties::panelFollowsLanguage()
{
    addAndSelect(u"meter"_s, { .line = Line::Cold, .index = 0 });
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(shown(u"propertiesName"_s), u"Счётчик воды"_s);
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"properties-ru"_s));

    chooseLanguage(*window, u"kk"_s);
    const QString rating = translated("Rated pressure: %1 bar").arg(16);
    QCOMPARE(shown(u"propertiesRating"_s), rating);
    QVERIFY(rating != u"Rated pressure: 16 bar"_s);
    QCOMPARE(shown(u"propertiesDirection"_s), translated("With the flow"));
    QVERIFY(shown(u"propertiesDirection"_s) != u"With the flow"_s);
    QCOMPARE(named<QDockWidget>(u"propertiesDock"_s)->windowTitle(), u"Қасиеттер"_s);
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"properties-kk"_s));

    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(named<QDockWidget>(u"propertiesDock"_s)->windowTitle(), u"Свойства"_s);
    scene->select(add(window->project(), u"reducer"_s, { .line = Line::Cold, .index = 1 }));
    QCOMPARE(named<QDoubleSpinBox>(u"setPointSpin"_s)->suffix(), u" бар"_s);
}

void TestProperties::russianSetPointIsPlain()
{
    chooseLanguage(*window, u"ru"_s);
    scene->select(add(window->project(), u"reducer"_s, { .line = Line::Cold, .index = 0 }));
    auto *label = named<QLabel>(u"propertiesSetPointLabel"_s);
    QVERIFY(label);
    QCOMPARE(label->text(), u"Заданное давление"_s);
}

// The spin box emits editingFinished when it loses focus, which can happen while the window is
// destroyed; the panel must not reach for the editor or the project by then.
void TestProperties::windowClosesWithAnEditInProgress()
{
    addAndSelect(u"reducer"_s, { .line = Line::Cold, .index = 0 });
    typeSetPoint(u"4.5"_s);
    QVERIFY(named<QDoubleSpinBox>(u"setPointSpin"_s)->hasFocus());
    window.reset();
}

void TestProperties::showsAJointsFittingsAndSeals()
{
    Project &project = window->project();
    coldUnit(project);
    scene->selectJoint(keyOf(project, u"F1"_s, u"WM1"_s));
    QCOMPARE(shown(u"jointTitle"_s), u"Joint F1 – WM1"_s);
    QCOMPARE(shown(u"jointFittings"_s), u"Fittings: Meter nut connector"_s);
    auto *way = named<QComboBox>(u"jointWayCombo"_s);
    QVERIFY(way);
    QVERIFY(way->isVisible());
    QCOMPARE(itemsOf(*way), (QStringList{ u"Plain"_s, u"With a union"_s, u"With an extension"_s }));
    QCOMPARE(way->currentText(), u"Plain"_s);
    QCOMPARE(shown(u"sealLabel_0"_s), u"F1 – Meter nut connector"_s);
    QCOMPARE(chosen(u"sealCombo_0"_s), u"Flax with paste"_s);
    QCOMPARE(shown(u"sealLabel_1"_s), u"Meter nut connector – WM1, nut"_s);
    QCOMPARE(chosen(u"sealCombo_1"_s), u"Gasket"_s);
    QVERIFY(!visible(u"sealCombo_2"_s));
    const auto &sealings = project.catalog().sealings;
    const auto gasket = std::ranges::find(sealings, u"gasket"_s, &SealingType::id);
    QVERIFY(gasket != sealings.end());
    auto *nutSeal = named<QComboBox>(u"sealCombo_1"_s);
    QCOMPARE(nutSeal->itemData(nutSeal->findText(u"Gasket"_s), Qt::ToolTipRole).toString(),
             gasket->description);
    QCOMPARE(shown(u"propertiesName"_s), QString());
    QCOMPARE(shown(u"propertiesEmpty"_s), QString());
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"panel-joint"_s));

    scene->selectJoint(keyOf(project, u"BV1"_s, u"MV1"_s));
    QCOMPARE(shown(u"jointFittings"_s), u"Screwed together directly."_s);

    scene->selectJoint(keyOf(project, QString(), u"BV1"_s)); // the riser has no designation
    QCOMPARE(shown(u"jointTitle"_s), u"Joint cold riser – BV1"_s);
}

void TestProperties::changesTheWayWithUndo()
{
    Project &project = window->project();
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    scene->selectJoint(key);
    auto *way = named<QComboBox>(u"jointWayCombo"_s);
    QVERIFY(way);
    chooseComboItem(way, u"With a union"_s);
    QCOMPARE(project.joint(key).value_or(Joint{}).way, FittingWay::Union);
    QCOMPARE(shown(u"sealLabel_1"_s), u"Nipple – Union, nut"_s);
    QCOMPARE(chosen(u"sealCombo_1"_s), u"Gasket"_s);
    for (int i = 0; i < 3; ++i) {
        QVERIFY(visible(u"sealLabel_%1"_s.arg(i)));
        QVERIFY(visible(u"sealCombo_%1"_s.arg(i)));
    }

    named<QAction>(u"undoAction"_s)->trigger();
    QCOMPARE(project.joint(key).value_or(Joint{}).way, FittingWay::Plain);
    QCOMPARE(way->currentText(), u"Plain"_s);
    for (int i = 0; i < 2; ++i) {
        QVERIFY(visible(u"sealLabel_%1"_s.arg(i)));
        QVERIFY(visible(u"sealCombo_%1"_s.arg(i)));
    }
    QVERIFY(!visible(u"sealCombo_2"_s));
}

void TestProperties::changesASealingWithUndo()
{
    Project &project = window->project();
    coldUnit(project);
    const QString key = keyOf(project, u"F1"_s, u"WM1"_s);
    scene->selectJoint(key);
    auto *nutSeal = named<QComboBox>(u"sealCombo_1"_s);
    QVERIFY(nutSeal);
    const QStringList labels = visibleLabels();
    chooseComboItem(nutSeal, u"Flax with paste"_s);
    const Seal seal = project.joint(key).value_or(Joint{}).seals.value(1);
    QCOMPARE(seal.sealing, u"flax-paste"_s);
    QCOMPARE(sealingFault(seal), SealingFault::WindingOnNut);
    QCOMPARE(visibleLabels(), labels);

    named<QAction>(u"undoAction"_s)->trigger();
    QCOMPARE(project.joint(key).value_or(Joint{}).seals.value(1).sealing, u"gasket"_s);
    QCOMPARE(nutSeal->currentText(), u"Gasket"_s);
}

void TestProperties::showsTheServicingCheck()
{
    Project &project = window->project();
    coldUnit(project);
    scene->select(idOf(project, u"PRV1"_s));
    QCOMPARE(shown(u"propertiesService"_s),
             u"Comes out for service: no. It is screwed in between two threads with no union "
             u"beside it."_s);
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"panel-service"_s));

    scene->select(idOf(project, u"WM1"_s));
    QCOMPARE(shown(u"propertiesService"_s), u"Comes out for service: yes"_s);
    scene->select(idOf(project, u"PG1"_s));
    QCOMPARE(shown(u"propertiesName"_s), u"Pressure gauge 0–10 bar"_s);
    QCOMPARE(shown(u"propertiesService"_s), QString());
}

void TestProperties::explainsAJointNoFittingCanMake()
{
    Project &project = window->project();
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 0 });
    const QString arrestor = add(project, u"arrestor"_s, { .host = reducer });
    QVERIFY(!reducer.isEmpty() && !arrestor.isEmpty());
    scene->selectJoint(reducer + u'|' + arrestor);
    QCOMPARE(shown(u"jointNoFit"_s), u"No fitting joins these threads: ¼″ female and ½″ male."_s);
    QVERIFY(!visible(u"jointWayCombo"_s));
    QVERIFY(!visible(u"sealCombo_0"_s));
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"panel-no-fit"_s));
}

void TestProperties::jointPanelFollowsLanguage()
{
    Project &project = window->project();
    coldUnit(project);
    scene->selectJoint(keyOf(project, u"PRV1"_s, u"T1"_s));
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(shown(u"jointTitle"_s), u"Соединение PRV1 – T1"_s);
    QCOMPARE(chosen(u"jointWayCombo"_s), u"Простое"_s);
    QCOMPARE(chosen(u"sealCombo_0"_s), u"Лён с пастой"_s);
    QCOMPARE(shown(u"sealLabel_0"_s), u"PRV1 – Ниппель"_s);
    QCOMPARE(shown(u"sealLabel_1"_s), u"Ниппель – T1"_s);
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"panel-ru"_s));

    scene->select(idOf(project, u"PRV1"_s));
    QVERIFY(shown(u"propertiesService"_s).startsWith(u"Снимается для обслуживания: нет"_s));
}

void TestProperties::showsAPipe()
{
    Project &project = window->project();
    const QStringList fixtures = ordinaryUnit(project);
    const QString pipe = project.pipeOn({ fixtures[0], u"cold"_s })->id;
    QCOMPARE(shown(u"pipeTitle"_s), QString());
    clickPipe(pipe);
    QCOMPARE(shown(u"pipeTitle"_s), u"Pipe"_s);
    QCOMPARE(shown(u"pipeEnds"_s), u"M1 outlet 1 \u2192 Kitchen mixer, cold"_s);
    QCOMPARE(chosen(u"pipeSystemCombo"_s), u"PPR pipe 20 (welded)"_s);
    auto *spin = named<QDoubleSpinBox>(u"pipeLengthSpin"_s);
    QVERIFY(spin->isVisible());
    QCOMPARE(spin->value(), 8.0);
    QCOMPARE(spin->minimum(), MinPipeLength);
    QCOMPARE(spin->maximum(), MaxPipeLength);
    QCOMPARE(spin->singleStep(), 0.1);
    QCOMPARE(spin->decimals(), 1);
    QCOMPARE(spin->suffix(), u" m"_s);
    QCOMPARE(shown(u"pipeFittings"_s),
             u"End fittings: PPR 20 \u00d7 \u00bd\u2033 F, PPR 20 \u00d7 \u00bd\u2033 M"_s);
    QCOMPARE(shown(u"propertiesEmpty"_s), QString());
    QVERIFY(!named<QLabel>(u"propertiesName"_s)->isVisible());
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"panel-pipe"_s));
}

void TestProperties::changesThePipesSystemAndLength()
{
    Project &project = window->project();
    const QStringList fixtures = ordinaryUnit(project);
    const QString pipe = project.pipeOn({ fixtures[0], u"cold"_s })->id;
    clickPipe(pipe);
    const QString before = shown(u"pipeFittings"_s);

    chooseComboItem(named<QComboBox>(u"pipeSystemCombo"_s), u"PEX pipe 16 (axial sleeve)"_s);
    QCOMPARE(project.pipe(pipe)->system, u"pex-16"_s);
    QCOMPARE(chosen(u"pipeSystemCombo"_s), u"PEX pipe 16 (axial sleeve)"_s);
    QVERIFY(shown(u"pipeFittings"_s) != before);
    QVERIFY(shown(u"pipeFittings"_s).startsWith(u"End fittings: "_s));

    auto *spin = named<QDoubleSpinBox>(u"pipeLengthSpin"_s);
    spin->setFocus();
    spin->selectAll();
    QTest::keyClicks(spin, u"5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(project.pipe(pipe)->length, 5.0);
    QCOMPARE(spin->value(), 5.0);

    named<QAction>(u"undoAction"_s)->trigger();
    named<QAction>(u"undoAction"_s)->trigger();
    QCOMPARE(project.pipe(pipe)->system, u"ppr-20"_s);
    QCOMPARE(project.pipe(pipe)->length, 8.0);
    QCOMPARE(spin->value(), 8.0);
    QCOMPARE(chosen(u"pipeSystemCombo"_s), u"PPR pipe 20 (welded)"_s);
    QCOMPARE(shown(u"pipeFittings"_s), before);
}

void TestProperties::showsAFixture()
{
    Project &project = window->project();
    const QStringList fixtures = ordinaryUnit(project);
    const QString &washbasin = fixtures[1];
    scene->select(washbasin);
    QCOMPARE(shown(u"propertiesName"_s), u"Washbasin mixer"_s);
    QVERIFY(named<QLabel>(u"propertiesPicture"_s)->isVisible());
    QVERIFY(!named<QLabel>(u"propertiesPicture"_s)->pixmap().isNull());
    QVERIFY(!named<QLabel>(u"propertiesDesignation"_s)->isVisible());
    QVERIFY(!named<QWidget>(u"pipeTitle"_s)->isVisible());
    // In catalog order: the mixer lists its hot inlet first.
    QCOMPARE(shown(u"fixtureInlets"_s),
             u"Hot: M3 outlet 2, PPR pipe 20 (welded), 8.0 m\n"
             u"Cold: M1 outlet 2, PPR pipe 20 (welded), 8.0 m"_s);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"panel-fixture"_s));

    project.addFixture({ {}, u"washbasin-mixer"_s, 1000 });
    QCOMPARE(shown(u"propertiesName"_s), u"Washbasin mixer 1"_s);

    const QString &toilet = fixtures[3];
    QVERIFY(project.removePipe(project.pipeOn({ toilet, u"cold"_s })->id));
    scene->select(toilet);
    QCOMPARE(shown(u"propertiesName"_s), u"Toilet cistern"_s);
    QCOMPARE(shown(u"fixtureInlets"_s), u"Cold: no pipe"_s);
}

void TestProperties::pipePanelFollowsLanguage()
{
    Project &project = window->project();
    const QStringList fixtures = ordinaryUnit(project);
    clickPipe(project.pipeOn({ fixtures[0], u"cold"_s })->id);
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(shown(u"pipeTitle"_s), u"Труба"_s);
    QCOMPARE(shown(u"pipeEnds"_s), u"M1, выход 1 \u2192 Смеситель для кухни, холодная"_s);
    const QString name = QCoreApplication::translate("Catalog", "PPR pipe 20 (welded)");
    QVERIFY(name != u"PPR pipe 20 (welded)"_s);
    QCOMPARE(chosen(u"pipeSystemCombo"_s), name);
    QCOMPARE(named<QDoubleSpinBox>(u"pipeLengthSpin"_s)->suffix(), u" м"_s);
    QVERIFY(shown(u"pipeFittings"_s).startsWith(u"Фитинги на концах: "_s));
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"panel-ru"_s));
}

void TestProperties::panelClearsWhenItsPipeGoes()
{
    Project &project = window->project();
    const QStringList fixtures = ordinaryUnit(project);
    clickPipe(project.pipeOn({ fixtures[0], u"cold"_s })->id);
    QCOMPARE(shown(u"pipeTitle"_s), u"Pipe"_s);
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    QVERIFY(editor->removeFixture(fixtures[0]));
    QCOMPARE(shown(u"propertiesEmpty"_s), u"Select a part or a joint to see its properties."_s);
    QCOMPARE(shown(u"pipeTitle"_s), QString());
    QVERIFY(!named<QWidget>(u"pipeSystemCombo"_s)->isVisible());
}

void TestProperties::aScrollingDockShowsItsWholeWidth_data()
{
    QTest::addColumn<QString>("language");
    QTest::newRow("en") << u"en"_s;
    QTest::newRow("ru") << u"ru"_s;
    QTest::newRow("kk") << u"kk"_s;
}

void TestProperties::aScrollingDockShowsItsWholeWidth()
{
    QFETCH(QString, language);
    Project &project = window->project();
    ordinaryUnit(project);
    const QString reducer = idOf(project, u"PRV1"_s);
    chooseLanguage(*window, language);
    const auto scrollOf = [this](const QString &dock) {
        return qobject_cast<QScrollArea *>(named<QDockWidget>(dock)->widget());
    };
    QScrollArea *properties = scrollOf(u"propertiesDock"_s);
    QScrollArea *test = scrollOf(u"pressureTestDock"_s);
    QVERIFY(properties && test);
    const auto scrolls = [](const QScrollArea *scroll) {
        const QScrollBar *bar = scroll->verticalScrollBar();
        return bar->isVisible() && bar->maximum() > 0;
    };
    // How much of the panel's right side lies outside what the dock shows, px.
    const auto cutOff = [](const QScrollArea *scroll) {
        const QWidget *panel = scroll->widget();
        return std::max(panel->width(), panel->minimumSizeHint().width())
                - scroll->viewport()->width();
    };

    // A window too low for either panel: each dock makes room for its bar.
    window->resize(1280, 330);
    auto *bar = named<QToolBar>(u"pressureTestToolBar"_s);
    QWidget *button = bar->widgetForAction(named<QAction>(u"pressureTestAction"_s));
    QTest::mouseClick(button, Qt::LeftButton);
    QTRY_VERIFY(scrolls(test));
    QTRY_VERIFY2(cutOff(test) <= 0, qPrintable(QString::number(cutOff(test))));
    QTest::mouseClick(button, Qt::LeftButton);
    QTRY_VERIFY(!test->isVisible());
    scene->select(reducer);
    QTRY_VERIFY(scrolls(properties));
    QTRY_VERIFY2(cutOff(properties) <= 0, qPrintable(QString::number(cutOff(properties))));

    // A bar with nothing left to scroll goes at once. It must not lie over the panel's edge until
    // the event loop runs again.
    scene->select({});
    QTest::mouseClick(button, Qt::LeftButton);
    QCOMPARE_LE(cutOff(properties), 0);
    QTest::mouseClick(button, Qt::LeftButton);
    window->resize(1280, 800);
    QTRY_VERIFY(!test->isVisible() && properties->height() > 600);
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY(test->isVisible());
    QCOMPARE_LE(cutOff(test), 0);
}

QTEST_MAIN(TestProperties)
#include "tst_properties.moc"
