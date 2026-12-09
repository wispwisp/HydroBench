// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/editcommands.h"
#include "app/editor.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QSignalSpy>
#include <QUndoStack>
#include <QtTest>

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
    void editorExplainsModelRefusals();
    void editorSkipsNoOps();
    void editorNoOpsDontAskTheGate();
    void editorEditsThroughTheStack();
    void editorUndoesAFlipAndASetPoint();
    void editorRefusesAFlipOffTheBoard();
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

QTEST_MAIN(TestEditCommands)
#include "tst_editcommands.moc"
