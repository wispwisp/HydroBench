// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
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
#include "core/useraction.h"
#include "editorhelpers.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QTest>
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

// The designation, or the riser's id.
QString nameOf(const Project &project, const QString &id)
{
    const QString designation = project.designation(id);
    return designation.isEmpty() ? id : designation;
}

QString idOf(const Project &project, const QString &designation)
{
    for (const QString &id : project.partIds())
        if (project.designation(id) == designation)
            return id;
    return {};
}

// Where a click picks the joint: the middle of the piece, of its vertical leg for the drop.
QPointF middleOf(const Joint &joint)
{
    if (joint.kind == JointKind::Drop)
        return { joint.from.x(), (joint.from.y() + joint.to.y()) / 2 };
    return (joint.from + joint.to) / 2;
}

// A mouse move with the left button held, as during a drag.
void moveHeld(QWidget *viewport, QPoint pos)
{
    QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                     Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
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
} // namespace

class TestJointing : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void drawsEveryJoint();
    void jointNoFittingCanMakeIsDrawnBroken();
    void clickSelectsAJoint();
    void rightClickSelectsAJointWithoutAMenu();
    void jointsFollowEdits();
    void selectedJointThatEndsIsCleared();
    void jointsHideWhileDragging();
    void deleteWithAJointSelectedDoesNothing();
    void noNutUnderABallValveWithUnion();
    void f06Scenario();

private:
    [[nodiscard]] QPoint at(QPointF scenePos) const; // the viewport point over the scene point
    void click(QPointF scenePos, Qt::MouseButton button = Qt::LeftButton);
    [[nodiscard]] QList<JointItem *> jointItems() const;
    [[nodiscard]] JointItem *jointItem(const QString &key) const;
    [[nodiscard]] QStringList jointItemKeys() const; // sorted
    [[nodiscard]] QStringList jointKeys() const;     // the model's, sorted
    [[nodiscard]] bool jointsShown() const;          // every joint item visible
    [[nodiscard]] bool jointsHidden() const;         // some joint items, none visible
    // The joint whose sides have these designations (or "cold-riser"); an empty Joint if none.
    [[nodiscard]] Joint jointBetween(const QString &nameA, const QString &nameB) const;
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return window->findChild<T *>(name);
    }

    RecordingGate gate;
    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QPoint TestJointing::at(QPointF scenePos) const
{
    return viewportPoint(canvas, scenePos);
}

void TestJointing::click(QPointF scenePos, Qt::MouseButton button)
{
    QTest::mouseClick(canvas->viewport(), button, {}, at(scenePos));
}

QList<JointItem *> TestJointing::jointItems() const
{
    QList<JointItem *> result;
    for (QGraphicsItem *item : scene->items()) {
        if (auto *joint = dynamic_cast<JointItem *>(item))
            result << joint;
    }
    return result;
}

JointItem *TestJointing::jointItem(const QString &key) const
{
    for (JointItem *item : jointItems()) {
        if (item->data(PartItem::IdKey).toString() == key)
            return item;
    }
    return nullptr;
}

QStringList TestJointing::jointItemKeys() const
{
    QStringList keys;
    for (const JointItem *item : jointItems())
        keys << item->data(PartItem::IdKey).toString();
    keys.sort();
    return keys;
}

QStringList TestJointing::jointKeys() const
{
    QStringList keys;
    for (const Joint &joint : window->project().joints())
        keys << joint.key;
    keys.sort();
    return keys;
}

bool TestJointing::jointsShown() const
{
    const QList<JointItem *> items = jointItems();
    return std::ranges::all_of(items, [](const JointItem *item) { return item->isVisible(); });
}

bool TestJointing::jointsHidden() const
{
    const QList<JointItem *> items = jointItems();
    return !items.isEmpty()
            && std::ranges::none_of(items, [](const JointItem *item) { return item->isVisible(); });
}

Joint TestJointing::jointBetween(const QString &nameA, const QString &nameB) const
{
    const Project &project = window->project();
    for (const Joint &joint : project.joints())
        if (nameOf(project, joint.a) == nameA && nameOf(project, joint.b) == nameB)
            return joint;
    return {};
}

void TestJointing::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestJointing::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    gate = RecordingGate();
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>(u"canvasView"_s);
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = named<PaletteWidget>(u"paletteTree"_s);
    QVERIFY(palette);
}

void TestJointing::cleanup()
{
    window.reset();
}

void TestJointing::drawsEveryJoint()
{
    Project &project = window->project();
    coldUnit(project);
    const QList<Joint> joints = project.joints();
    QCOMPARE(joints.size(), 12);
    QCOMPARE(jointItems().size(), joints.size());
    for (const Joint &joint : joints) {
        const JointItem *item = jointItem(joint.key);
        QVERIFY2(item, qPrintable(joint.key));
        QVERIFY2(item->fits(), qPrintable(joint.key));
        QCOMPARE(item->zValue(), JointItem::JointZ);
    }
    const Joint nutConnector = jointBetween(u"F1"_s, u"WM1"_s);
    const Joint nipple = jointBetween(u"MV1"_s, u"F1"_s);
    QVERIFY(jointItem(nutConnector.key));
    QVERIFY(jointItem(nutConnector.key)->comesApart());
    QVERIFY(jointItem(nipple.key));
    QVERIFY(!jointItem(nipple.key)->comesApart());

    QVERIFY(saveScreenshot(*window, u"f06"_s, u"joints-dark"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"joints-light"_s));
}

void TestJointing::noNutUnderABallValveWithUnion()
{
    Project &project = window->project();
    const QString valve = add(project, u"ball-valve-union"_s, { .line = Line::Cold, .index = 0 });
    const QString motor = add(project, u"motorized-valve"_s, { .line = Line::Cold, .index = 1 });
    QVERIFY(!valve.isEmpty() && !motor.isEmpty());

    const Joint joint = project.joint(valve + u'|' + motor).value_or(Joint{});
    QVERIFY(joint.fits);
    QVERIFY(joint.comesApart);
    QVERIFY(!joint.fittingComesApart);
    const JointItem *item = jointItem(joint.key);
    QVERIFY(item);
    QVERIFY(!item->comesApart());
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"no-nut-under-union-valve"_s));
}

void TestJointing::jointNoFittingCanMakeIsDrawnBroken()
{
    Project &project = window->project();
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 0 });
    const QString arrestor = add(project, u"arrestor"_s, { .host = reducer });
    QVERIFY(!reducer.isEmpty() && !arrestor.isEmpty());

    const JointItem *item = jointItem(reducer + u'|' + arrestor);
    QVERIFY(item);
    QVERIFY(!item->fits());
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"no-fitting"_s));
}

void TestJointing::clickSelectsAJoint()
{
    Project &project = window->project();
    coldUnit(project);
    auto *flip = named<QAction>(u"flipAction"_s);
    auto *del = named<QAction>(u"deleteAction"_s);
    QVERIFY(flip && del);
    const QString meter = idOf(project, u"WM1"_s);
    const Joint nipple = jointBetween(u"MV1"_s, u"F1"_s);
    const Joint drop = jointBetween(u"T1"_s, u"M1"_s);
    QVERIFY(!meter.isEmpty() && !nipple.key.isEmpty() && !drop.key.isEmpty());
    QCOMPARE(drop.kind, JointKind::Drop);
    // Both selection signals in the order they come; the connections end with the test.
    QStringList signalled;
    const QObject recorder;
    connect(scene, &EditorScene::selectionChangedTo, &recorder,
            [&](const QString &id) { signalled << u"part:"_s + id; });
    connect(scene, &EditorScene::jointSelectionChangedTo, &recorder,
            [&](const QString &key) { signalled << u"joint:"_s + key; });
    QSignalSpy jointSpy(scene, &EditorScene::jointSelectionChangedTo);

    click(project.partRect(meter).center());
    QCOMPARE(scene->selectedPartId(), meter);
    QVERIFY(flip->isEnabled() && del->isEnabled());

    signalled.clear();
    click(middleOf(nipple));
    QCOMPARE(scene->selectedJointKey(), nipple.key);
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(jointItem(nipple.key)->isSelectedLook());
    QVERIFY(!flip->isEnabled());
    QVERIFY(!del->isEnabled());
    QCOMPARE(signalled, (QStringList{ u"part:"_s, u"joint:"_s + nipple.key }));

    jointSpy.clear();
    signalled.clear();
    click(project.partRect(meter).center());
    QCOMPARE(scene->selectedJointKey(), QString());
    QCOMPARE(jointSpy.size(), 1);
    QCOMPARE(jointSpy.first().first().toString(), QString());
    QCOMPARE(scene->selectedPartId(), meter);
    QVERIFY(!jointItem(nipple.key)->isSelectedLook());
    QCOMPARE(signalled, (QStringList{ u"joint:"_s, u"part:"_s + meter }));

    click(middleOf(drop));
    QCOMPARE(scene->selectedJointKey(), drop.key);
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"drop-selected"_s));

    const QPointF empty(Board::HotAxis + 200, 600);
    QVERIFY(std::ranges::all_of(scene->items(empty), [](const QGraphicsItem *item) {
        return dynamic_cast<const BoardItem *>(item) != nullptr;
    }));
    click(empty);
    QCOMPARE(scene->selectedJointKey(), QString());
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(!jointItem(drop.key)->isSelectedLook());

    // The click area is wider than the piece.
    click(middleOf(nipple) + QPointF(JointItem::ClickWidth / 2 - 2, 0));
    QCOMPARE(scene->selectedJointKey(), nipple.key);
    QCOMPARE(window->undoStack().count(), 0); // selecting is not an edit
}

void TestJointing::rightClickSelectsAJointWithoutAMenu()
{
    Project &project = window->project();
    coldUnit(project);
    const Joint joint = jointBetween(u"F1"_s, u"WM1"_s);
    QVERIFY(!joint.key.isEmpty());

    click(middleOf(joint), Qt::RightButton);
    QCOMPARE(scene->selectedJointKey(), joint.key);
    QCOMPARE(scene->selectedPartId(), QString());
    const auto *menu = named<QMenu>(u"partContextMenu"_s);
    QVERIFY(!menu || !menu->isVisible());
}

void TestJointing::jointsFollowEdits()
{
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(!add(project, u"meter"_s, { .line = Line::Cold, .index = 1 }).isEmpty());
    QCOMPARE(jointItems().size(), 2);
    QCOMPARE(jointItemKeys(), jointKeys());

    QVERIFY(editor->place(u"y-strainer"_s, { .line = Line::Cold, .index = 1 }));
    const QString strainer = idOf(project, u"F1"_s);
    QVERIFY(!strainer.isEmpty());
    QCOMPARE(jointItems().size(), 3);
    QCOMPARE(jointItemKeys(), jointKeys());
    QVERIFY(jointItem(jointBetween(u"BV1"_s, u"F1"_s).key));

    QVERIFY(editor->remove(strainer));
    QCOMPARE(jointItems().size(), 2);
    QCOMPARE(jointItemKeys(), jointKeys());
    QVERIFY(std::ranges::none_of(jointItemKeys(),
                                 [&](const QString &key) { return key.contains(strainer); }));
}

void TestJointing::selectedJointThatEndsIsCleared()
{
    Project &project = window->project();
    coldUnit(project);
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    const Joint joint = jointBetween(u"PRV1"_s, u"T1"_s);
    QVERIFY(!joint.key.isEmpty());
    click(middleOf(joint));
    QCOMPARE(scene->selectedJointKey(), joint.key);
    QSignalSpy jointSpy(scene, &EditorScene::jointSelectionChangedTo);

    QVERIFY(editor->remove(idOf(project, u"T1"_s)));
    QVERIFY(!project.joint(joint.key));
    QVERIFY(!jointItem(joint.key));
    QCOMPARE(scene->selectedJointKey(), QString());
    QCOMPARE(jointSpy.size(), 1);
    QCOMPARE(jointSpy.first().first().toString(), QString());

    QVERIFY(editor->undo());
    QVERIFY(project.joint(joint.key));
    QVERIFY(jointItem(joint.key));
    QVERIFY(!jointItem(joint.key)->isSelectedLook());
    QCOMPARE(scene->selectedJointKey(), QString());
    QCOMPARE(jointItemKeys(), jointKeys());
}

void TestJointing::jointsHideWhileDragging()
{
    Project &project = window->project();
    coldUnit(project);
    QVERIFY(jointsShown());
    QVERIFY(!jointItems().isEmpty());

    dragPartOver(canvas, palette, u"check-valve"_s, at({ Board::ColdAxis, 55 }));
    QVERIFY(jointsHidden());
    moveDrag(canvas, at({ Board::ColdAxis, 300 }));
    QVERIFY(jointsHidden());
    leaveDrag(canvas);
    QVERIFY(jointsShown());

    const QString meter = idOf(project, u"WM1"_s);
    QWidget *viewport = canvas->viewport();
    const QPoint from = at(project.partRect(meter).center());
    const QPoint to = from + QPoint(0, 4 * QApplication::startDragDistance());
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    QVERIFY(jointsShown()); // pressed, not yet lifted
    constexpr int moves = 5;
    for (int i = 1; i <= moves; ++i)
        moveHeld(viewport, from + (to - from) * i / moves);
    QVERIFY(jointsHidden());
    QTest::keyClick(canvas, Qt::Key_Escape);
    QVERIFY(jointsShown());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, to);
    QVERIFY(jointsShown());
    QCOMPARE(window->undoStack().count(), 0);

    // They come back with a drop and with a move's release.
    dropPart(canvas, palette, u"check-valve"_s, at({ Board::ColdAxis, 55 }));
    QCOMPARE(window->undoStack().count(), 1);
    QVERIFY(jointsShown());
    QCOMPARE(jointItemKeys(), jointKeys());
    mouseDrag(viewport, at(project.partRect(meter).center()),
              at({ Board::ColdAxis, project.partRect(idOf(project, u"BV1"_s)).top() }));
    QCOMPARE(window->undoStack().count(), 2);
    QVERIFY(jointsShown());
    QCOMPARE(jointItemKeys(), jointKeys());
}

void TestJointing::deleteWithAJointSelectedDoesNothing()
{
    window->setActionGate(&gate);
    Project &project = window->project();
    coldUnit(project);
    const QStringList before = project.partIds();
    const QString meter = idOf(project, u"WM1"_s);
    const Joint joint = jointBetween(u"MV1"_s, u"F1"_s);
    QVERIFY(!meter.isEmpty() && !joint.key.isEmpty());
    click(project.partRect(meter).center()); // Delete would now take the meter

    click(middleOf(joint));
    QCOMPARE(scene->selectedJointKey(), joint.key);
    QCOMPARE(QApplication::focusWidget(), canvas);
    QTest::keyClick(canvas->viewport(), Qt::Key_Delete);
    QCOMPARE(project.partIds(), before);
    QVERIFY(gate.asked.isEmpty());
}

void TestJointing::f06Scenario()
{
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    const auto fittingIds = [](const Joint &joint) {
        QStringList ids;
        for (const LinkedFitting &fitting : joint.fittings)
            ids << fitting.fitting;
        return ids;
    };
    const auto text = [this](const QString &label) {
        const auto *widget = named<QLabel>(label);
        return widget && widget->isVisible() ? widget->text() : QString();
    };
    const QString serviceNo = u"Comes out for service: no. It is screwed in between two threads "
                              u"with no union beside it."_s;

    // 1. The tutorial's cold line, placed through the editor as the user's placements would be.
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s })
        QVERIFY(editor->place(type, { .line = Line::Cold, .index = index++ }));
    const QString reducer = idOf(project, u"PRV1"_s);
    const QString tee = idOf(project, u"T1"_s);
    QVERIFY(!reducer.isEmpty() && !tee.isEmpty());
    QVERIFY(editor->place(u"gauge-10"_s, { .host = reducer }));
    QVERIFY(editor->place(u"arrestor"_s, { .host = tee }));
    QVERIFY(editor->place(u"manifold-3"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-3"_s, { .line = Line::Cold, .index = 1 }));
    QVERIFY(editor->place(u"manifold-cap"_s, { .line = Line::Cold }));
    QCOMPARE(window->undoStack().count(), 12);
    QCOMPARE(project.joints().size(), 12);
    QCOMPARE(jointItemKeys(), jointKeys());
    // The view updates its scroll bars, and so its zoom, only when events are processed; settle it
    // now, so that every step's board is drawn at the same zoom.
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"scenario-1-built"_s));

    // 2. The joint between two female threads: a nipple, both its seals flax with paste.
    const Joint nipple = jointBetween(u"MV1"_s, u"F1"_s);
    QVERIFY(!nipple.key.isEmpty());
    click(middleOf(nipple));
    QCOMPARE(scene->selectedJointKey(), nipple.key);
    QVERIFY(jointItem(nipple.key)->isSelectedLook());
    const Joint shownNipple = project.joint(nipple.key).value_or(Joint{});
    QCOMPARE(fittingIds(shownNipple), QStringList{ u"nipple"_s });
    QCOMPARE(shownNipple.seals.size(), 2);
    for (const Seal &seal : shownNipple.seals) {
        QCOMPARE(seal.kind, SealKind::Thread);
        QCOMPARE(seal.sealing, u"flax-paste"_s);
    }
    QCOMPARE(text(u"jointFittings"_s), u"Fittings: Nipple"_s);
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"scenario-2-nipple"_s));

    // 3. The joint above the meter: a nut connector, a gasket under its nut.
    const Joint above = jointBetween(u"F1"_s, u"WM1"_s);
    QVERIFY(!above.key.isEmpty());
    click(middleOf(above));
    QCOMPARE(scene->selectedJointKey(), above.key);
    QVERIFY(jointItem(above.key)->isSelectedLook());
    const Joint shownAbove = project.joint(above.key).value_or(Joint{});
    QCOMPARE(fittingIds(shownAbove), QStringList{ u"nut-connector"_s });
    QCOMPARE(shownAbove.seals.size(), 2);
    QCOMPARE(shownAbove.seals[0].kind, SealKind::Thread);
    QCOMPARE(shownAbove.seals[0].sealing, u"flax-paste"_s);
    QCOMPARE(shownAbove.seals[1].kind, SealKind::Nut);
    QCOMPARE(shownAbove.seals[1].sealing, u"gasket"_s);
    auto *nutSeal = named<QComboBox>(u"sealCombo_1"_s);
    QVERIFY(nutSeal && nutSeal->isVisible());
    QCOMPARE(nutSeal->currentText(), u"Gasket"_s);
    QVERIFY(jointItem(above.key)->fits());
    QVERIFY(jointItem(above.key)->comesApart());
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"scenario-3-nut-connector"_s));

    // 4. Flax under the nut: the core knows it is wrong, the board shows nothing.
    chooseComboItem(nutSeal, u"Flax with paste"_s);
    const Seal flaxOnTheNut = project.joint(above.key).value_or(Joint{}).seals.value(1);
    QCOMPARE(flaxOnTheNut.sealing, u"flax-paste"_s);
    QCOMPARE(sealingFault(flaxOnTheNut), SealingFault::WindingOnNut);
    QCOMPARE(scene->selectedJointKey(), above.key);
    QVERIFY(jointItem(above.key));
    QVERIFY(jointItem(above.key)->fits());
    QVERIFY(jointItem(above.key)->comesApart());
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"scenario-4-flax-on-the-nut"_s));

    // 5. The reducer sits between nipples: it can't come out for service.
    click(project.partRect(reducer).center());
    QCOMPARE(scene->selectedPartId(), reducer);
    QVERIFY(!project.canComeOutForService(reducer));
    QCOMPARE(text(u"propertiesService"_s), serviceNo);
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"scenario-5-reducer-stuck"_s));

    // 6. A union in the joint below it: now it can.
    const Joint below = jointBetween(u"PRV1"_s, u"T1"_s);
    QVERIFY(!below.key.isEmpty());
    click(middleOf(below));
    QCOMPARE(scene->selectedJointKey(), below.key);
    auto *way = named<QComboBox>(u"jointWayCombo"_s);
    QVERIFY(way && way->isVisible());
    chooseComboItem(way, u"With a union"_s);
    QCOMPARE(fittingIds(project.joint(below.key).value_or(Joint{})),
             (QStringList{ u"nipple"_s, u"union"_s }));
    click(project.partRect(reducer).center());
    QCOMPARE(scene->selectedPartId(), reducer);
    QVERIFY(project.canComeOutForService(reducer));
    QCOMPARE(text(u"propertiesService"_s), u"Comes out for service: yes"_s);
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"scenario-6-union"_s));

    // 7. Undo takes the union away, and the reducer is stuck again.
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    const Joint undone = project.joint(below.key).value_or(Joint{});
    QCOMPARE(undone.way, FittingWay::Plain);
    QCOMPARE(fittingIds(undone), QStringList{ u"nipple"_s });
    QVERIFY(!project.canComeOutForService(reducer));
    QCOMPARE(text(u"propertiesService"_s), serviceNo);
    QVERIFY(saveScreenshot(*window, u"f06"_s, u"scenario-7-undo"_s));
}

QTEST_MAIN(TestJointing)
#include "tst_jointing.moc"
