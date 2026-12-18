// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/editcommands.h"
#include "app/editor.h"
#include "core/catalog.h"
#include "core/engineering.h"
#include "core/joints.h"
#include "core/project.h"
#include "core/simulation.h"
#include "designcompare.h"

#include <QSignalSpy>
#include <QUndoStack>
#include <QtTest>

#include <limits>

using namespace Qt::StringLiterals;

namespace {

QString addAt(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

QString add(Project &project, const QString &type, Line line, int index)
{
    return addAt(project, type, { .line = line, .index = index });
}

Spot spotOf(const Project &project, QStringView id)
{
    const std::optional<Spot> spot = project.spot(id);
    if (!spot)
        qFatal("no such part");
    return *spot;
}

// Every part with its spot and values, in board order: equal text means an equal model.
QStringList snapshot(const Project &project)
{
    QStringList lines;
    for (const QString &id : project.partIds()) {
        const PlacedPart *part = project.part(id);
        const Spot spot = spotOf(project, id);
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

std::pair<QString, QString> tutorialLine(Project &project)
{
    QString reducer, tee;
    int i = 0;
    for (const char *type : { "ball-valve", "motorized-valve", "y-strainer", "meter", "check-valve",
                              "reducer", "tee" }) {
        const QString id = add(project, QString::fromLatin1(type), Line::Cold, i++);
        if (QLatin1StringView(type) == "reducer")
            reducer = id;
        if (QLatin1StringView(type) == "tee")
            tee = id;
    }
    return { reducer, tee };
}

// The tutorial's cold line with a gauge, an arrestor, two sections and a cap.
void coldUnit(Project &project)
{
    const auto [reducer, tee] = tutorialLine(project);
    addAt(project, u"gauge-10"_s, { .host = reducer });
    addAt(project, u"arrestor"_s, { .host = tee });
    addAt(project, u"manifold-3"_s, { Line::Cold, 0 });
    addAt(project, u"manifold-3"_s, { Line::Cold, 1 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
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

QString idByDesignation(const Project &project, const QString &designation)
{
    for (const QString &id : project.partIds())
        if (project.designation(id) == designation)
            return id;
    return {};
}

Joint jointOf(const Project &project, const QString &key)
{
    const std::optional<Joint> joint = project.joint(key);
    if (!joint)
        qFatal("no such joint");
    return *joint;
}

} // namespace

class TestEditCommands : public QObject
{
    Q_OBJECT
private slots:
    void addUndoRedo();
    void removeRestoresCascade();
    void removeLastSectionRestoresCap();
    void moveUndoRestoresTheCap();
    void updateUndoRedo();
    void editorAsksTheGateFirst();
    void editorRefusesWhenIdsRunOut();
    void editorExplainsModelRefusals();
    void editorSkipsNoOps();
    void editorNoOpsDontAskTheGate();
    void editorEditsThroughTheStack();
    void editorUndoesAFlipAndASetPoint();
    void editorRefusesAFlipOffTheBoard();
    void jointChoiceUndoRedo();
    void jointChoiceUndoRestoresAStaleChoice();
    void addUndoRestoresTheJointItSplit();
    void removeUndoRestoresJointChoices();
    void moveUndoRestoresJointChoices();
    void editorJointEditsAskTheGate();
    void editorJointNoOpsDontAskTheGate();
    void editorSetsASealingWithUndo();
    void editorWayResetsSeals();
    void fixtureEditsUndoAndRedo();
    void removingAFixtureTakesItsPipes();
    void multiStepUndoEmitsOneChange();
    void removingASectionTakesItsPipes();
    void pipeEditsUndoAndRedo();
    void refusedPipesPushNothing();
    void setValueIsOneUndoStep_data();
    void setValueIsOneUndoStep();
    void sameNumberIsNoEdit();
    void typingTheDefaultClearsIt();
    void refusedValuesAskNothing();
    void anotherSystemStartsFromItsDefaults();
    void anotherWayStartsFromItsDefaults();
    void anotherSealKeepsTheRating();
    void lengthKeepsThePipesValues();
    void deletingAndUndoingKeepsValues();
    void pumpedWaterRefusesAValue();
};

void TestEditCommands::addUndoRedo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    const QStringList empty = snapshot(project);

    auto *command = new AddPartCommand(project, partFromType(*project.catalog().part(u"meter"_s)),
                                       { Line::Cold, 0 });
    stack.push(command);
    const QString id = command->partId();
    QVERIFY(!id.isEmpty());
    const QStringList added = snapshot(project);
    QCOMPARE(spotOf(project, id).index, 0);

    stack.undo();
    QCOMPARE(snapshot(project), empty);
    stack.redo();
    QCOMPARE(snapshot(project), added);
    QCOMPARE(project.part(id)->type, u"meter"_s);
}

void TestEditCommands::removeRestoresCascade()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString tee = add(project, u"tee"_s, Line::Cold, 1);
    const QString arrestor = addAt(project, u"arrestor"_s, { .host = tee });
    add(project, u"meter"_s, Line::Cold, 2);
    QVERIFY(!arrestor.isEmpty());
    const QStringList before = snapshot(project);

    stack.push(new RemovePartCommand(project, tee));
    QVERIFY(!project.part(tee));
    QVERIFY(!project.part(arrestor));
    QVERIFY(snapshot(project) != before);

    stack.undo();
    QCOMPARE(snapshot(project), before);
    QCOMPARE(project.sidePart(tee)->id, arrestor);
    stack.redo();
    QVERIFY(!project.part(arrestor));
}

void TestEditCommands::removeLastSectionRestoresCap()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    const QString section = addAt(project, u"manifold-2"_s, { Line::Cold, 0 });
    const QString cap = addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    QVERIFY(!cap.isEmpty());
    const QStringList before = snapshot(project);

    stack.push(new RemovePartCommand(project, section));
    QVERIFY(!project.manifoldEnd(Line::Cold));

    stack.undo();
    QCOMPARE(snapshot(project), before);
    QCOMPARE(project.manifoldEnd(Line::Cold)->id, cap);
}

void TestEditCommands::moveUndoRestoresTheCap()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    const QString section = addAt(project, u"manifold-2"_s, { Line::Cold, 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    const QStringList before = snapshot(project);

    stack.push(new MovePartCommand(project, section, { Line::Hot, 0 }));
    QCOMPARE(spotOf(project, section).line, Line::Hot);
    QVERIFY(!project.manifoldEnd(Line::Cold));
    const QStringList moved = snapshot(project);

    stack.undo();
    QCOMPARE(snapshot(project), before);
    stack.redo();
    QCOMPARE(snapshot(project), moved);
}

void TestEditCommands::updateUndoRedo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    const QString check = add(project, u"check-valve"_s, Line::Cold, 0);
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 1);

    PlacedPart flipped = *project.part(check);
    flipped.flipped = true;
    stack.push(new UpdatePartCommand(project, flipped));
    QVERIFY(project.part(check)->flipped);
    stack.undo();
    QVERIFY(!project.part(check)->flipped);
    stack.redo();
    QVERIFY(project.part(check)->flipped);

    PlacedPart tuned = *project.part(reducer);
    tuned.setPoint = 4.5;
    stack.push(new UpdatePartCommand(project, tuned));
    QCOMPARE(project.part(reducer)->setPoint, 4.5);
    stack.undo();
    QCOMPARE(project.part(reducer)->setPoint, 3.0);
    stack.redo();
    QCOMPARE(project.part(reducer)->setPoint, 4.5);
}

void TestEditCommands::editorAsksTheGateFirst()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    RecordingGate gate;
    gate.answer = u"No."_s;
    editor.setActionGate(&gate);
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
    const QStringList before = snapshot(project);
    const int count = stack.count();
    QSignalSpy hints(&editor, &Editor::hint);

    const auto expectRefused = [&](bool result, UserAction::Kind kind) {
        QVERIFY(!result);
        QCOMPARE(hints.count(), 1);
        QCOMPARE(hints.takeFirst().at(0).toString(), u"No."_s);
        QCOMPARE(gate.asked.size(), 1);
        QCOMPARE(gate.asked.takeFirst().kind, kind);
        QCOMPARE(snapshot(project), before);
        QCOMPARE(stack.count(), count);
    };

    QVERIFY(!editor.place(u"meter"_s, { Line::Cold, 0 }));
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.takeFirst().at(0).toString(), u"No."_s);
    QCOMPARE(gate.asked.size(), 1);
    const UserAction placed = gate.asked.takeFirst();
    QCOMPARE(placed.kind, UserAction::Kind::PlacePart);
    QCOMPARE(placed.type, u"meter"_s);
    QCOMPARE(placed.id, QString());
    QCOMPARE(placed.spot, (Spot{ Line::Cold, 0 }));
    QCOMPARE(snapshot(project), before);

    expectRefused(editor.move(reducer, { Line::Hot, 0 }), UserAction::Kind::MovePart);
    expectRefused(editor.remove(reducer), UserAction::Kind::DeletePart);
    expectRefused(editor.flip(reducer), UserAction::Kind::FlipPart);
    expectRefused(editor.setSetPoint(reducer, 4.0), UserAction::Kind::EditPart);
    expectRefused(editor.undo(), UserAction::Kind::Undo);
    expectRefused(editor.redo(), UserAction::Kind::Redo);

    // The gate also sees the id and the spot of a move.
    QVERIFY(!editor.move(reducer, { Line::Hot, 0 }));
    QCOMPARE(gate.asked.at(0).id, reducer);
    QCOMPARE(gate.asked.at(0).spot, (Spot{ Line::Hot, 0 }));
}

void TestEditCommands::editorRefusesWhenIdsRunOut()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    const QString section = addAt(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    PlacedPart kept = partFromType(*project.catalog().part(u"ball-valve"_s));
    kept.id = u"p999999999"_s;
    QVERIFY(!project.addPart(kept, { .line = Line::Cold }).isEmpty());
    QVERIFY(!project.addFixture({ u"f999999999"_s, u"kitchen-mixer"_s, 20 }).isEmpty());
    QVERIFY(!section.isEmpty());
    QVERIFY(!project.addPipe({ u"pipe999999999"_s,
                               { section, u"outlet-1"_s },
                               { u"f999999999"_s, u"cold"_s },
                               u"ppr-20"_s,
                               8 })
                     .isEmpty());
    const QStringList before = snapshot(project);
    QSignalSpy hints(&editor, &Editor::hint);

    QVERIFY(!editor.place(u"meter"_s, { Line::Cold, 1 }));
    QCOMPARE(hints.count(), 1);
    QVERIFY(!editor.placeFixture(u"washing-machine"_s, 610));
    QCOMPARE(hints.count(), 2);
    QVERIFY(!editor.addPipe({ section, u"outlet-2"_s }, { u"f999999999"_s, u"cold"_s },
                            u"ppr-20"_s));
    QCOMPARE(snapshot(project), before);
    QCOMPARE(stack.count(), 0);
    QCOMPARE(project.fixtures().size(), 1);
    QCOMPARE(project.pipes().size(), 1);
}

void TestEditCommands::editorExplainsModelRefusals()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    QVERIFY(editor.place(u"leak-controller"_s, {}));
    const QStringList before = snapshot(project);
    QSignalSpy hints(&editor, &Editor::hint);

    QVERIFY(!editor.place(u"leak-controller"_s, {}));
    QCOMPARE(hints.count(), 1);
    const QString text = hints.takeFirst().at(0).toString();
    QCOMPARE(text, Editor::placementHint(Placement::SecondController));
    QCOMPARE(text, u"The unit already has a leak controller."_s);
    QCOMPARE(snapshot(project), before);
    QCOMPARE(stack.count(), 1);

    QCOMPARE(Editor::placementHint(Placement::PortTaken), u"That port is taken."_s);
    QVERIFY(Editor::placementHint(Placement::Fits).isEmpty());
    editor.refuse(Placement::OffFloor);
    QCOMPARE(hints.takeFirst().at(0).toString(), u"Floor sensors go on the floor."_s);
}

void TestEditCommands::editorSkipsNoOps()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
    const QString ball = add(project, u"ball-valve"_s, Line::Cold, 1);
    QSignalSpy changed(&project, &Project::changed);

    QVERIFY(!editor.setSetPoint(reducer, 3.0));
    QVERIFY(!editor.flip(ball));
    QVERIFY(!editor.setSetPoint(reducer, 9.0));
    QCOMPARE(stack.count(), 0);
    QCOMPARE(changed.count(), 0);
}

// A focus-out of the set point box finishes an edit that changes nothing: a refusing gate must not
// flash its text for it (ADR 0018).
void TestEditCommands::editorNoOpsDontAskTheGate()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    RecordingGate gate;
    gate.answer = u"No."_s;
    editor.setActionGate(&gate);
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
    const QString ball = add(project, u"ball-valve"_s, Line::Cold, 1);
    QSignalSpy hints(&editor, &Editor::hint);

    QVERIFY(!editor.setSetPoint(reducer, 3.0));
    QVERIFY(gate.asked.isEmpty());
    QVERIFY(!editor.setSetPoint(ball, 4.0));
    QVERIFY(gate.asked.isEmpty());
    QVERIFY(!editor.flip(ball));
    QVERIFY(gate.asked.isEmpty());
    QVERIFY(!editor.setSetPoint(u"p999"_s, 4.0));
    QVERIFY(!editor.flip(u"p999"_s));
    QVERIFY(!editor.setSetPoint(QString(), 4.0));
    QVERIFY(!editor.flip(QString()));
    QVERIFY(gate.asked.isEmpty());
    QCOMPARE(hints.count(), 0);
    QCOMPARE(stack.count(), 0);

    // The gate still comes before the model's range check.
    QVERIFY(!editor.setSetPoint(reducer, 9.0));
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked.first().kind, UserAction::Kind::EditPart);
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.first().at(0).toString(), u"No."_s);
}

void TestEditCommands::editorEditsThroughTheStack()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);

    QVERIFY(editor.place(u"reducer"_s, { Line::Cold, 0 }));
    const QString reducer = project.lineParts(Line::Cold).at(0).id;
    QVERIFY(editor.place(u"check-valve"_s, { Line::Cold, 1 }));
    const QString check = project.lineParts(Line::Cold).at(1).id;
    QVERIFY(editor.flip(check));
    QVERIFY(project.part(check)->flipped);
    QVERIFY(editor.setSetPoint(reducer, 4.0));
    QCOMPARE(project.part(reducer)->setPoint, 4.0);
    QVERIFY(editor.move(check, { Line::Hot, 0 }));
    QCOMPARE(spotOf(project, check).line, Line::Hot);
    QCOMPARE(stack.count(), 5);

    QVERIFY(editor.undo());
    QCOMPARE(spotOf(project, check).line, Line::Cold);
    QVERIFY(editor.redo());
    QCOMPARE(spotOf(project, check).line, Line::Hot);
    QVERIFY(editor.remove(check));
    QVERIFY(!project.part(check));
    QVERIFY(editor.undo());
    QVERIFY(project.part(check));
    QVERIFY(editor.redo());
    QVERIFY(!project.part(check));
    QVERIFY(!editor.redo()); // nothing above the removal

    QUndoStack empty;
    Editor idle(project, empty);
    QVERIFY(!idle.undo());
    QVERIFY(!idle.redo());
}

void TestEditCommands::editorUndoesAFlipAndASetPoint()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    const QString check = add(project, u"check-valve"_s, Line::Cold, 0);
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 1);
    QSignalSpy changed(&project, &Project::changed);

    QVERIFY(editor.flip(check));
    QCOMPARE(changed.count(), 1);
    QVERIFY(project.part(check)->flipped);
    QVERIFY(editor.undo());
    QCOMPARE(changed.count(), 2);
    QVERIFY(!project.part(check)->flipped);
    QVERIFY(editor.redo());
    QCOMPARE(changed.count(), 3);
    QVERIFY(project.part(check)->flipped);

    changed.clear();
    QVERIFY(editor.setSetPoint(reducer, 4.5));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(project.part(reducer)->setPoint, 4.5);
    QVERIFY(editor.undo());
    QCOMPARE(project.part(reducer)->setPoint, 3.0);
    QVERIFY(editor.redo());
    QCOMPARE(project.part(reducer)->setPoint, 4.5);
    QCOMPARE(changed.count(), 3);
}

void TestEditCommands::editorRefusesAFlipOffTheBoard()
{
    CatalogSources sources = embeddedCatalogSources();
    sources.parts = R"json({
        "schemaVersion": 1,
        "parts": [{
            "id": "host", "name": "Host", "description": "A tall arrowed part.",
            "picture": "host.svg", "width": 100, "height": 900,
            "mount": "line", "designation": "H", "directional": true,
            "ports": [
                {"name": "in", "x": 50, "y": 0, "thread": "1/2", "gender": "female"},
                {"name": "out", "x": 50, "y": 900, "thread": "1/2", "gender": "female"},
                {"name": "side", "x": 100, "y": 5, "thread": "1/4", "gender": "female"}
            ]
        }, {
            "id": "long", "name": "Long", "description": "A tall side part.",
            "picture": "long.svg", "width": 50, "height": 200,
            "mount": "side", "designation": "L",
            "ports": [{"name": "in", "x": 0, "y": 0, "thread": "1/4", "gender": "male"}]
        }]
    })json";
    sources.palette = R"json({"schemaVersion": 1, "groups": [{"name": "G", "entries": [
        {"part": "host", "purpose": "p"}, {"part": "long", "purpose": "p"}]}]})json";
    sources.products = R"json({"schemaVersion": 1, "brands": [], "series": []})json";
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    Project project(load.catalog);
    QUndoStack stack;
    Editor editor(project, stack);
    const QString host = add(project, u"host"_s, Line::Cold, 0);
    QVERIFY(!addAt(project, u"long"_s, { .host = host }).isEmpty());
    const QStringList before = snapshot(project);
    QSignalSpy hints(&editor, &Editor::hint);
    QSignalSpy changed(&project, &Project::changed);

    QVERIFY(!editor.flip(host));
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.takeFirst().at(0).toString(), Editor::placementHint(Placement::PastBoardBottom));
    QCOMPARE(stack.count(), 0);
    QCOMPARE(changed.count(), 0);
    QCOMPARE(snapshot(project), before);
}

void TestEditCommands::jointChoiceUndoRedo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);

    stack.push(new JointChoiceCommand(project, key, { FittingWay::Union, {} }));
    QCOMPARE(jointOf(project, key).way, FittingWay::Union);
    stack.undo();
    QCOMPARE(jointOf(project, key).way, FittingWay::Plain);
    QVERIFY(project.jointChoices().isEmpty());
    stack.redo();
    QCOMPARE(jointOf(project, key).way, FittingWay::Union);
}

void TestEditCommands::jointChoiceUndoRestoresAStaleChoice()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    // Two sealings for a way with three seals: the joint shows plain, the choice stays stored.
    project.restoreJointChoices(
            { { key, { FittingWay::Union, { u"flax-paste"_s, u"flax-paste"_s } } } });
    const QHash<QString, JointChoice> before = project.jointChoices();
    QCOMPARE(jointOf(project, key).way, FittingWay::Plain);

    stack.push(new JointChoiceCommand(
            project, key, { FittingWay::Plain, { u"sealing-thread"_s, u"flax-paste"_s } }));
    stack.undo();
    QCOMPARE(project.jointChoices(), before);
}

void TestEditCommands::addUndoRestoresTheJointItSplit()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    QVERIFY(project.setJointChoice(key, { FittingWay::Union, {} }));
    const QHash<QString, JointChoice> before = project.jointChoices();
    const int tee = spotOf(project, jointOf(project, key).b).index;

    stack.push(new AddPartCommand(project, partFromType(*project.catalog().part(u"check-valve"_s)),
                                  { Line::Cold, tee }));
    QVERIFY(project.jointChoices().isEmpty());
    stack.undo();
    QCOMPARE(project.jointChoices(), before);
}

void TestEditCommands::removeUndoRestoresJointChoices()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    coldUnit(project);
    QVERIFY(project.setJointChoice(keyOf(project, u"PRV1"_s, u"T1"_s), { FittingWay::Union, {} }));
    QVERIFY(project.setJointChoice(keyOf(project, u"CV1"_s, u"PRV1"_s), { FittingWay::Union, {} }));
    const QHash<QString, JointChoice> before = project.jointChoices();
    QCOMPARE(before.size(), 2);

    stack.push(new RemovePartCommand(project, idByDesignation(project, u"PRV1"_s)));
    QVERIFY(project.jointChoices().isEmpty());
    stack.undo();
    QCOMPARE(project.jointChoices(), before);
}

void TestEditCommands::moveUndoRestoresJointChoices()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    QVERIFY(project.setJointChoice(key, { FittingWay::Union, {} }));
    const QHash<QString, JointChoice> before = project.jointChoices();

    stack.push(new MovePartCommand(project, jointOf(project, key).b, { Line::Hot, 0 }));
    QVERIFY(project.jointChoices().isEmpty());
    stack.undo();
    QCOMPARE(project.jointChoices(), before);
}

void TestEditCommands::editorJointEditsAskTheGate()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    RecordingGate gate;
    editor.setActionGate(&gate);
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    QSignalSpy hints(&editor, &Editor::hint);

    QVERIFY(editor.setJointWay(key, FittingWay::Union));
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked.first().kind, UserAction::Kind::EditJoint);
    QCOMPARE(gate.asked.first().joint, key);

    gate.answer = u"No"_s;
    const int count = stack.count();
    QVERIFY(!editor.setSealing(key, 0, u"sealing-thread"_s));
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.first().at(0).toString(), u"No"_s);
    QCOMPARE(stack.count(), count);
}

void TestEditCommands::editorJointNoOpsDontAskTheGate()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    RecordingGate gate;
    gate.answer = u"No"_s;
    editor.setActionGate(&gate);
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    const QString sections = keyOf(project, u"M1"_s, u"M2"_s);
    const int seals = static_cast<int>(jointOf(project, key).seals.size());
    const QString current = jointOf(project, key).seals.first().sealing;
    QSignalSpy hints(&editor, &Editor::hint);

    QVERIFY(!editor.setJointWay(key, FittingWay::Plain));
    QVERIFY(!editor.setJointWay(sections, FittingWay::Union));
    QVERIFY(!editor.setJointWay(u"nope|nope"_s, FittingWay::Union));
    QVERIFY(!editor.setSealing(key, 0, current));
    QVERIFY(!editor.setSealing(key, -1, u"flax-paste"_s));
    QVERIFY(!editor.setSealing(key, seals, u"flax-paste"_s));
    QVERIFY(!editor.setSealing(key, 0, u"no-such-sealing"_s));
    QVERIFY(gate.asked.isEmpty());
    QCOMPARE(hints.count(), 0);
    QCOMPARE(stack.count(), 0);
}

void TestEditCommands::editorSetsASealingWithUndo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString key = keyOf(project, u"F1"_s, u"WM1"_s);

    QVERIFY(editor.setSealing(key, 1, u"flax-paste"_s));
    QCOMPARE(jointOf(project, key).seals.at(1).sealing, u"flax-paste"_s);
    stack.undo();
    QCOMPARE(jointOf(project, key).seals.at(1).sealing, u"gasket"_s);
}

void TestEditCommands::editorWayResetsSeals()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);

    QVERIFY(editor.setSealing(key, 0, u"sealing-thread"_s));
    QVERIFY(editor.setJointWay(key, FittingWay::Union));
    const Joint joint = jointOf(project, key);
    QCOMPARE(joint.way, FittingWay::Union);
    QCOMPARE(joint.seals,
             sealsOf(project.catalog(), { .end = joint.endA }, { .end = joint.endB },
                     joint.fittings));
}

namespace {
// Every fixture and pipe, sorted (undo re-adds at the end): equal text means an equal model.
QStringList fixturesAndPipes(const Project &project)
{
    QStringList lines;
    for (const PlacedFixture &f : project.fixtures())
        lines << u"%1 %2 x=%3"_s.arg(f.id, f.type, QString::number(f.x));
    for (const Pipe &p : project.pipes())
        lines << u"%1 %2.%3 %4.%5 %6 %7"_s.arg(p.id, p.outlet.id, p.outlet.port, p.inlet.id,
                                               p.inlet.port, p.system, QString::number(p.length));
    lines.sort();
    return lines;
}

Pipe pipeBetween(const QString &section, int outlet, const QString &fixture, const QString &port,
                 double length = 8, const QString &system = u"ppr-20"_s)
{
    return { {}, { section, u"outlet-%1"_s.arg(outlet) }, { fixture, port }, system, length };
}
} // namespace

void TestEditCommands::fixtureEditsUndoAndRedo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);

    QVERIFY(editor.placeFixture(u"kitchen-mixer"_s, 100));
    QCOMPARE(stack.count(), 1);
    QCOMPARE(project.fixtures().size(), 1);
    const QString id = project.fixtures().first().id;
    QVERIFY(!id.isEmpty());
    const QStringList placed = fixturesAndPipes(project);

    QVERIFY(editor.moveFixture(id, 400));
    QCOMPARE(project.fixture(id)->x, 400.0);
    const QStringList moved = fixturesAndPipes(project);
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), placed);
    QVERIFY(editor.redo());
    QCOMPARE(fixturesAndPipes(project), moved);

    QVERIFY(editor.removeFixture(id));
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), moved);
    QVERIFY(editor.redo());
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(editor.undo());
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), placed);
    QVERIFY(editor.undo());
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(editor.redo());
    QCOMPARE(project.fixtures().first().id, id);
}

void TestEditCommands::removingAFixtureTakesItsPipes()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString section = project.manifold(Line::Cold).first().id;
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    QVERIFY(!project.addPipe(pipeBetween(section, 1, mixer, u"cold"_s)).isEmpty());
    QVERIFY(!project.addPipe(pipeBetween(section, 2, mixer, u"hot"_s, 5, u"pex-16"_s)).isEmpty());
    const QStringList before = fixturesAndPipes(project);
    QCOMPARE(project.pipes().size(), 2);

    QVERIFY(editor.removeFixture(mixer));
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(project.pipes().isEmpty());
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), before);
    QVERIFY(editor.redo());
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(project.pipes().isEmpty());
}

void TestEditCommands::multiStepUndoEmitsOneChange()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString section = project.manifold(Line::Cold).first().id;
    const QString shower = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    const QString sink = project.addFixture({ {}, u"washbasin-mixer"_s, 300 });
    const QString bath = project.addFixture({ {}, u"kitchen-mixer"_s, 500 });
    QVERIFY(!project.addPipe(pipeBetween(section, 1, shower, u"cold"_s)).isEmpty());
    QVERIFY(!project.addPipe(pipeBetween(section, 2, sink, u"cold"_s)).isEmpty());
    QVERIFY(!project.addPipe(pipeBetween(section, 3, bath, u"cold"_s)).isEmpty());
    QSignalSpy spy(&project, &Project::changed);

    stack.push(new RemovePartCommand(project, section));
    QCOMPARE(spy.count(), 1);
    spy.clear();
    stack.undo();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(project.pipes().size(), 3);
    stack.redo();
    QCOMPARE(spy.count(), 2);
    stack.undo();

    const QString second = project.manifold(Line::Cold).last().id;
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 700 });
    QVERIFY(!project.addPipe(pipeBetween(second, 1, mixer, u"hot"_s, 5, u"pex-16"_s)).isEmpty());
    QVERIFY(!project.addPipe(pipeBetween(second, 2, mixer, u"cold"_s)).isEmpty());
    stack.push(new RemoveFixtureCommand(project, mixer));
    spy.clear();
    stack.undo();
    QCOMPARE(spy.count(), 1);
    stack.redo();
    QCOMPARE(spy.count(), 2);
}

void TestEditCommands::removingASectionTakesItsPipes()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString first = project.manifold(Line::Cold).at(0).id;
    const QString last = project.manifold(Line::Cold).at(1).id;
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    const QString washbasin = project.addFixture({ {}, u"washbasin-mixer"_s, 300 });
    QVERIFY(!project.addPipe(pipeBetween(first, 1, mixer, u"cold"_s)).isEmpty());
    QVERIFY(!project.addPipe(pipeBetween(first, 2, washbasin, u"cold"_s, 5, u"pex-16"_s))
                     .isEmpty());
    QVERIFY(!project.addPipe(pipeBetween(last, 1, mixer, u"hot"_s, 4)).isEmpty());
    QVERIFY(!project.addPipe(pipeBetween(last, 3, washbasin, u"hot"_s, 6)).isEmpty());
    const QStringList pipesBefore = fixturesAndPipes(project);
    const QStringList partsBefore = snapshot(project);

    QVERIFY(editor.remove(first));
    QCOMPARE(project.pipes().size(), 2);
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), pipesBefore);
    QCOMPARE(snapshot(project), partsBefore);
    QVERIFY(editor.redo());
    QCOMPARE(project.pipes().size(), 2);
    QVERIFY(editor.undo());

    // Now the last section: its cap goes with it, and its pipes.
    QVERIFY(editor.remove(first));
    QVERIFY(editor.undo());
    QVERIFY(editor.remove(last));
    QVERIFY(editor.remove(first));
    QVERIFY(project.pipes().isEmpty());
    QVERIFY(!project.manifoldEnd(Line::Cold));
    QVERIFY(editor.undo());
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), pipesBefore);
    QCOMPARE(snapshot(project), partsBefore);
    QVERIFY(project.manifoldEnd(Line::Cold));
}

void TestEditCommands::pipeEditsUndoAndRedo()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString section = project.manifold(Line::Cold).first().id;
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    const QStringList empty = fixturesAndPipes(project);

    QVERIFY(editor.addPipe({ section, u"outlet-1"_s }, { mixer, u"cold"_s }, u"pex-16"_s));
    QCOMPARE(stack.count(), 1);
    QCOMPARE(project.pipes().size(), 1);
    const Pipe added = project.pipes().first();
    QCOMPARE(added.system, u"pex-16"_s);
    QCOMPARE(added.length, 8.0);
    const QStringList one = fixturesAndPipes(project);

    QVERIFY(editor.setPipeSystem(added.id, u"ppr-20"_s));
    QCOMPARE(project.pipe(added.id)->system, u"ppr-20"_s);
    const QStringList system = fixturesAndPipes(project);
    QVERIFY(editor.setPipeLength(added.id, 12.5));
    QCOMPARE(project.pipe(added.id)->length, 12.5);
    const QStringList length = fixturesAndPipes(project);
    QCOMPARE(stack.count(), 3);

    const auto count = stack.count();
    QVERIFY(!editor.setPipeSystem(added.id, u"ppr-20"_s));
    QVERIFY(!editor.setPipeLength(added.id, 12.5));
    QCOMPARE(stack.count(), count);

    QVERIFY(editor.removePipe(added.id));
    QVERIFY(project.pipes().isEmpty());
    QCOMPARE(stack.count(), 4);
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), length);
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), system);
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), one);
    QVERIFY(editor.undo());
    QCOMPARE(fixturesAndPipes(project), empty);
    QVERIFY(editor.redo());
    QCOMPARE(fixturesAndPipes(project), one);
    QVERIFY(editor.redo());
    QCOMPARE(fixturesAndPipes(project), system);
    QVERIFY(editor.redo());
    QCOMPARE(fixturesAndPipes(project), length);
    QVERIFY(editor.redo());
    QVERIFY(project.pipes().isEmpty());

    QVERIFY(!editor.setPipeLength(u"nope"_s, 3));
    QVERIFY(!editor.removePipe(u"nope"_s));
}

void TestEditCommands::refusedPipesPushNothing()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString section = project.manifold(Line::Cold).first().id;
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    const QString washbasin = project.addFixture({ {}, u"washbasin-mixer"_s, 300 });
    QVERIFY(editor.addPipe({ section, u"outlet-1"_s }, { mixer, u"cold"_s }, u"ppr-20"_s));
    const QStringList before = fixturesAndPipes(project);
    const int count = stack.count();
    QSignalSpy hints(&editor, &Editor::hint);

    QVERIFY(!editor.addPipe({ section, u"outlet-1"_s }, { washbasin, u"cold"_s }, u"ppr-20"_s));
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.takeFirst().at(0).toString(), u"That outlet already has a pipe."_s);

    QVERIFY(!editor.addPipe({ section, u"outlet-2"_s }, { mixer, u"cold"_s }, u"ppr-20"_s));
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.takeFirst().at(0).toString(), u"That inlet already has a pipe."_s);

    QVERIFY(!editor.placeFixture(u"washbasin-mixer"_s, 120));
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.takeFirst().at(0).toString(), u"Something already stands there on the floor."_s);

    QCOMPARE(fixturesAndPipes(project), before);
    QCOMPARE(stack.count(), count);
    QCOMPARE(Editor::pipeHint(PipeCheck::Fits), QString());
    QCOMPARE(Editor::pipeHint(PipeCheck::Invalid), QString());
}

namespace {
using Value = EngineeringValue;

// coldUnit with a kitchen mixer piped from the first cold section. Gives the objects by name: the
// part "strainer", the nipple "joint" below the motorized valve above it, the "pipe", the
// "fixture", "cold-riser" and "test".
QHash<QString, QString> valueUnit(Project &project)
{
    coldUnit(project);
    QHash<QString, QString> unit{ { u"cold-riser"_s, riserId(Line::Cold) },
                                  { u"test"_s, pressureTestId() } };
    QString valve;
    for (const QString &id : project.partIds()) {
        if (project.part(id)->type == u"y-strainer"_s)
            unit[u"strainer"_s] = id;
        if (project.part(id)->type == u"motorized-valve"_s)
            valve = id;
    }
    unit[u"joint"_s] = valve + u'|' + unit[u"strainer"_s];
    unit[u"fixture"_s] = project.addFixture({ {}, u"kitchen-mixer"_s, 100 });
    unit[u"pipe"_s] = project.addPipe({ {},
                                        { project.manifold(Line::Cold).first().id, u"outlet-1"_s },
                                        { unit[u"fixture"_s], u"cold"_s },
                                        u"ppr-20"_s,
                                        8 });
    return unit;
}
} // namespace

void TestEditCommands::setValueIsOneUndoStep_data()
{
    QTest::addColumn<QString>("object");
    QTest::addColumn<int>("value");
    QTest::addColumn<double>("x");
    QTest::newRow("part") << u"strainer"_s << int(Value::Loss) << 77.5;
    QTest::newRow("joint") << u"joint"_s << int(Value::RatedPressure) << 7.0;
    QTest::newRow("pipe") << u"pipe"_s << int(Value::InnerDiameter) << 12.5;
    QTest::newRow("fixture") << u"fixture"_s << int(Value::Flow) << 9.9;
    QTest::newRow("riser") << u"cold-riser"_s << int(Value::DayPressure) << 5.5;
    QTest::newRow("test") << u"test"_s << int(Value::TestPressure) << 12.0;
}

void TestEditCommands::setValueIsOneUndoStep()
{
    QFETCH(QString, object);
    QFETCH(int, value);
    QFETCH(double, x);
    const auto which = static_cast<Value>(value);
    Project project(embeddedCatalog());
    Project untouched(embeddedCatalog());
    Project edited(embeddedCatalog());
    const QString id = valueUnit(project).value(object);
    valueUnit(untouched);
    QVERIFY(edited.setValue(valueUnit(edited).value(object), which, x));
    QUndoStack stack;
    Editor editor(project, stack);
    RecordingGate gate;
    editor.setActionGate(&gate);
    QVERIFY(!showsTheSame(which, project.value(id, which), x));

    QVERIFY(editor.setValue(id, which, x));
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked.first().kind, UserAction::Kind::EditValue);
    QCOMPARE(gate.asked.first().id, id);
    QCOMPARE(stack.count(), 1);
    QCOMPARE(project.value(id, which), x);
    compareDesigns(project, edited);
    stack.undo();
    compareDesigns(project, untouched);
    QVERIFY(project.ownValues(id).isEmpty());
    stack.redo();
    compareDesigns(project, edited);
    QCOMPARE(project.value(id, which), x);
}

void TestEditCommands::sameNumberIsNoEdit()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    RecordingGate gate;
    editor.setActionGate(&gate);
    const QString pipe = valueUnit(project).value(u"pipe"_s);

    QVERIFY(!editor.setValue(pipe, Value::InnerDiameter, 14.4)); // the default is 14.399...
    QVERIFY(project.ownValues(pipe).isEmpty());

    QVERIFY(project.setValue(pipe, Value::InnerDiameter, 12.04));
    QVERIFY(!editor.setValue(pipe, Value::InnerDiameter, 12.0)); // the field shows 12.0
    QCOMPARE(project.ownValues(pipe).value(Value::InnerDiameter), 12.04);
    QVERIFY(gate.asked.isEmpty());
    QCOMPARE(stack.count(), 0);
}

void TestEditCommands::typingTheDefaultClearsIt()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    const QString pipe = valueUnit(project).value(u"pipe"_s);

    QVERIFY(editor.setValue(pipe, Value::InnerDiameter, 12.0));
    QVERIFY(editor.setValue(pipe, Value::InnerDiameter, 14.4));
    QVERIFY(project.ownValues(pipe).isEmpty());
    QCOMPARE(project.value(pipe, Value::InnerDiameter),
             project.defaultValue(pipe, Value::InnerDiameter));
    QCOMPARE(stack.count(), 2);
    stack.undo();
    QCOMPARE(project.ownValues(pipe).value(Value::InnerDiameter), 12.0);
}

void TestEditCommands::refusedValuesAskNothing()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    RecordingGate gate;
    editor.setActionGate(&gate);
    const QHash<QString, QString> unit = valueUnit(project);
    QSignalSpy hints(&editor, &Editor::hint);
    const double nan = std::numeric_limits<double>::quiet_NaN();

    QVERIFY(!editor.setValue(unit[u"pipe"_s], Value::RatedPressure, 500)); // out of range
    QVERIFY(!editor.setValue(unit[u"pipe"_s], Value::InnerDiameter, nan));
    QVERIFY(!editor.setValue(unit[u"pipe"_s], Value::Loss, 5)); // a pipe has no loss
    QVERIFY(!editor.setValue(u"nope"_s, Value::Loss, 5));
    // The working pressure may not pass the test pressure.
    QVERIFY(!editor.setValue(unit[u"test"_s], Value::WorkingPressure, 12));
    QVERIFY(gate.asked.isEmpty());
    QCOMPARE(hints.count(), 0);
    QCOMPARE(stack.count(), 0);
    QVERIFY(project.ownValues(unit[u"pipe"_s]).isEmpty());
    QVERIFY(project.ownValues(unit[u"test"_s]).isEmpty());
}

void TestEditCommands::anotherSystemStartsFromItsDefaults()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    const QString pipe = valueUnit(project).value(u"pipe"_s);
    const EngineeringValues own{ { Value::InnerDiameter, 12.5 },
                                 { Value::Friction, 0.05 },
                                 { Value::RatedPressure, 30 } };
    QVERIFY(project.setOwnValues(pipe, own));

    QVERIFY(editor.setPipeSystem(pipe, u"pex-16"_s));
    QVERIFY(project.ownValues(pipe).isEmpty());
    QCOMPARE(stack.count(), 1);
    stack.undo();
    QCOMPARE(project.pipe(pipe)->system, u"ppr-20"_s);
    QCOMPARE(project.ownValues(pipe), own);
    stack.redo();
    QVERIFY(project.ownValues(pipe).isEmpty());
}

void TestEditCommands::anotherWayStartsFromItsDefaults()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    QVERIFY(editor.setJointWay(key, FittingWay::Union));
    QVERIFY(editor.setValue(key, Value::RatedPressure, 7));
    QCOMPARE(project.ownValues(key).value(Value::RatedPressure), 7.0);

    QVERIFY(editor.setJointWay(key, FittingWay::Plain));
    QVERIFY(project.ownValues(key).isEmpty());
    stack.undo();
    QCOMPARE(jointOf(project, key).way, FittingWay::Union);
    QCOMPARE(project.ownValues(key).value(Value::RatedPressure), 7.0);
}

void TestEditCommands::anotherSealKeepsTheRating()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    coldUnit(project);
    const QString key = keyOf(project, u"PRV1"_s, u"T1"_s);
    QVERIFY(editor.setJointWay(key, FittingWay::Union));
    QVERIFY(editor.setValue(key, Value::RatedPressure, 7));
    const QString old = jointOf(project, key).seals.first().sealing;
    const QString other = old == u"flax-paste"_s ? u"gasket"_s : u"flax-paste"_s;

    QVERIFY(editor.setSealing(key, 0, other));
    QCOMPARE(jointOf(project, key).seals.first().sealing, other);
    QCOMPARE(project.ownValues(key).value(Value::RatedPressure), 7.0);
    stack.undo();
    QCOMPARE(jointOf(project, key).seals.first().sealing, old);
    QCOMPARE(project.ownValues(key).value(Value::RatedPressure), 7.0);
}

void TestEditCommands::lengthKeepsThePipesValues()
{
    Project project(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    const QString pipe = valueUnit(project).value(u"pipe"_s);
    QVERIFY(editor.setValue(pipe, Value::InnerDiameter, 12.5));

    QVERIFY(editor.setPipeLength(pipe, 12));
    QCOMPARE(project.ownValues(pipe).value(Value::InnerDiameter), 12.5);
    stack.undo();
    QCOMPARE(project.ownValues(pipe).value(Value::InnerDiameter), 12.5);
}

void TestEditCommands::deletingAndUndoingKeepsValues()
{
    // The same unit twice: one is edited and restored, the other never touched.
    const auto build = [](Project &project) {
        QHash<QString, QString> unit = valueUnit(project);
        addAt(project, u"manifold-3"_s, { Line::Hot, 0 });
        unit[u"hot-pipe"_s]
                = project.addPipe({ {},
                                    { project.manifold(Line::Hot).first().id, u"outlet-1"_s },
                                    { unit[u"fixture"_s], u"hot"_s },
                                    u"pex-16"_s,
                                    5 });
        project.setValue(unit[u"strainer"_s], Value::Loss, 77.5);
        project.setValue(unit[u"fixture"_s], Value::Flow, 9.9);
        project.setValue(unit[u"pipe"_s], Value::InnerDiameter, 12.5);
        project.setValue(unit[u"hot-pipe"_s], Value::Friction, 0.05);
        return unit;
    };
    Project project(embeddedCatalog());
    Project untouched(embeddedCatalog());
    QUndoStack stack;
    Editor editor(project, stack);
    const QHash<QString, QString> unit = build(project);
    build(untouched);

    QVERIFY(editor.remove(unit[u"strainer"_s]));
    stack.undo();
    compareDesigns(project, untouched);
    QVERIFY(editor.removeFixture(unit[u"fixture"_s]));
    QVERIFY(project.pipes().isEmpty());
    stack.undo();
    compareDesigns(project, untouched);
    // Undo adds a pipe at the end of the list, so take the last one.
    QVERIFY(editor.removePipe(unit[u"hot-pipe"_s]));
    stack.undo();
    compareDesigns(project, untouched);
}

void TestEditCommands::pumpedWaterRefusesAValue()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hints(&editor, &Editor::hint);
    addAt(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString tee = addAt(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
    addAt(project, u"ball-valve"_s, { .line = Line::Cold, .index = 2 });
    QVERIFY(simulation.setTestMode(true));
    QVERIFY(simulation.attachPump({ tee, u"side"_s }));
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(simulation.stroke());
    QVERIFY(simulation.holdsPressure());

    QVERIFY(!editor.setValue(riserId(Line::Cold), Value::DayPressure, 5.5));
    QCOMPARE(hints.count(), 1);
    QCOMPARE(hints.first().at(0).toString(), u"Release the pressure first"_s);
    QCOMPARE(stack.count(), 0);
    QVERIFY(project.ownValues(riserId(Line::Cold)).isEmpty());
}

QTEST_MAIN(TestEditCommands)
#include "tst_editcommands.moc"
