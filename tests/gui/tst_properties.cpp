// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QCoreApplication>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QMenu>
#include <QTest>
#include <QUndoStack>

#include <memory>

using namespace Qt::StringLiterals;

namespace {
QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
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
    QCOMPARE(shown(u"propertiesEmpty"_s), u"Select a part to see its properties."_s);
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
    const QString placeholder = u"Select a part to see its properties."_s;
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

QTEST_MAIN(TestProperties)
#include "tst_properties.moc"
