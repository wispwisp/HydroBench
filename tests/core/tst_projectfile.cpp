// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "designcompare.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QtTest>

#include <functional>

using namespace Qt::StringLiterals;

Q_DECLARE_METATYPE(OpenResult::Status)

namespace {

QString addAt(Project &project, const QString &type, const Spot &spot, bool flipped = false,
              std::optional<double> setPoint = {})
{
    PlacedPart part = partFromType(*project.catalog().part(type));
    part.flipped = flipped;
    if (setPoint)
        part.setPoint = *setPoint;
    const QString id = project.addPart(part, spot);
    if (id.isEmpty())
        qFatal("cannot place %s", qPrintable(type));
    return id;
}

// At least one of every kind of thing a file holds. The two joint choices are made in the order
// given, which must not show in the file.
void buildEveryKind(Project &project, bool unionFirst = true)
{
    const auto cold = [&](const QString &type, int index, bool flipped = false,
                          std::optional<double> setPoint = {}) {
        return addAt(project, type, { .line = Line::Cold, .index = index }, flipped, setPoint);
    };
    const QString firstValve = cold(u"ball-valve"_s, 0);
    cold(u"check-valve"_s, 1, true);
    const QString reducer = cold(u"reducer"_s, 2, false, 3.5);
    const QString tee = cold(u"tee"_s, 3);
    addAt(project, u"gauge-6"_s, { .host = reducer });
    addAt(project, u"arrestor"_s, { .host = tee });
    addAt(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    addAt(project, u"ball-valve"_s, { .line = Line::Hot, .index = 0 });
    addAt(project, u"manifold-2"_s, { .line = Line::Hot, .index = 0 });
    addAt(project, u"air-vent"_s, { .line = Line::Hot });
    addAt(project, u"leak-controller"_s, {});
    addAt(project, u"floor-sensor"_s, { .x = 900 });
    addAt(project, u"floor-sensor"_s, { .x = 1000 });
    addAt(project, u"piston-reducer"_s, { .line = Line::Hot, .index = 1 });
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    const QString washer = project.addFixture({ {}, u"washing-machine"_s, 610 });
    const QString coldSection = project.manifold(Line::Cold).first().id;
    const QString hotSection = project.manifold(Line::Hot).first().id;
    project.addPipe(
            { {}, { coldSection, u"outlet-1"_s }, { mixer, u"cold"_s }, u"ppr-20"_s, 12.5 });
    project.addPipe({ {}, { hotSection, u"outlet-1"_s }, { mixer, u"hot"_s }, u"ppr-20"_s, 9 });
    project.addPipe({ {}, { coldSection, u"outlet-2"_s }, { washer, u"cold"_s }, u"mp-16"_s, 6 });

    const auto makeUnion = [&] {
        const QString key = reducer + u'|' + tee;
        project.setJointChoice(
                key,
                { FittingWay::Union, { u"sealing-thread"_s, u"gasket"_s, u"anaerobic-gel"_s } });
    };
    const auto changeSealing = [&] {
        const QString key = riserId(Line::Cold) + u'|' + firstValve;
        project.setJointChoice(key, { FittingWay::Plain, { u"sealing-thread"_s } });
    };
    if (unionFirst) {
        makeUnion();
        changeSealing();
    } else {
        changeSealing();
        makeUnion();
    }
}

// A small unit written by hand, so the refusal rows don't depend on the writer.
constexpr auto SmallUnit = R"({
  "format": "hydrobench-project",
  "version": 1,
  "lines": {
    "cold": {
      "parts": [
        { "id": "p1", "type": "ball-valve", "flipped": false, "setPoint": 0 },
        { "id": "p2", "type": "reducer", "flipped": false, "setPoint": 3 }
      ],
      "manifold": [ { "id": "p4", "type": "manifold-3", "flipped": false, "setPoint": 0 } ],
      "end": { "id": "p5", "type": "manifold-cap", "flipped": false, "setPoint": 0 }
    },
    "hot": { "parts": [], "manifold": [] }
  },
  "sides": [ { "id": "p3", "type": "gauge-6", "flipped": false, "setPoint": 0, "host": "p2" } ],
  "sensors": [ { "id": "p6", "type": "floor-sensor", "flipped": false, "setPoint": 0, "x": 900 } ],
  "fixtures": [ { "id": "f1", "type": "kitchen-mixer", "x": 20 },
                { "id": "f2", "type": "washing-machine", "x": 610 } ],
  "pipes": [
    { "id": "pipe1", "outlet": { "id": "p4", "port": "outlet-1" },
      "inlet": { "id": "f1", "port": "cold" }, "system": "ppr-20", "length": 8 },
    { "id": "pipe2", "outlet": { "id": "p4", "port": "outlet-2" },
      "inlet": { "id": "f2", "port": "cold" }, "system": "ppr-20", "length": 8 } ],
  "joints": [ { "key": "p1|p2", "way": "plain", "sealings": [ "sealing-thread" ] } ]
})";

QJsonObject smallRoot()
{
    return QJsonDocument::fromJson(QByteArray(SmallUnit)).object();
}

QByteArray toBytes(const QJsonObject &root)
{
    return QJsonDocument(root).toJson();
}

// The small unit with one change made to its JSON object.
QByteArray changed(const std::function<void(QJsonObject &)> &edit)
{
    QJsonObject root = smallRoot();
    edit(root);
    return toBytes(root);
}

// Sets item[key] of root[path...][index] to value.
void setIn(QJsonObject &root, const QStringList &path, int index, const QString &key,
           const QJsonValue &value)
{
    const std::function<QJsonValue(const QJsonValue &, qsizetype)> set
            = [&](const QJsonValue &node, qsizetype depth) -> QJsonValue {
        if (depth == path.size()) {
            QJsonArray items = node.toArray();
            QJsonObject item = items[index].toObject();
            item[key] = value;
            items[index] = item;
            return items;
        }
        QJsonObject o = node.toObject();
        o[path[depth]] = set(o[path[depth]], depth + 1);
        return o;
    };
    root = set(root, 0).toObject();
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

} // namespace

class TestProjectFile : public QObject
{
    Q_OBJECT
private slots:
    void roundTripKeepsTheDesign();
    void writesTheFormatAndVersion();
    void writingIsStable();
    void idCountersGoPastTheFile();
    void pipeCounterGoesPastTheFile();
    void fileWithTheLargestIdStillOpensAndSaves();
    void ignoresUnknownKeys();
    void refuses_data();
    void refuses();
    void savesAndOpensCyrillicPath();
    void saveFailsWithoutFolder();
    void saveFailureKeepsExistingFile();
    void openMissingFileIsNotProjectFile();
    void opensVersion1Fixture();
    void valuesRoundTrip_data();
    void valuesRoundTrip();
    void unchangedUnitWritesNoValues();
    void opensVersion2Fixture();
};

void TestProjectFile::roundTripKeepsTheDesign()
{
    Project source(embeddedCatalog());
    buildEveryKind(source);
    QVERIFY(!source.jointChoices().isEmpty());

    Project copy(embeddedCatalog());
    const OpenResult r = readProject(writeProject(source), copy);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QVERIFY2(r.reason.isEmpty(), qPrintable(r.reason));
    compareDesigns(copy, source);
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(copy.lineParts(Line::Cold).at(1).flipped, true);
    QCOMPARE(copy.lineParts(Line::Cold).at(2).setPoint, 3.5);
}

void TestProjectFile::writesTheFormatAndVersion()
{
    Project project(embeddedCatalog());
    buildEveryKind(project);
    const QJsonObject root = QJsonDocument::fromJson(writeProject(project)).object();
    QCOMPARE(root[u"format"_s].toString(), u"hydrobench-project"_s);
    QCOMPARE(root[u"version"_s].toInt(), 2);

    QList<QJsonObject> parts;
    const auto collect = [&](const QJsonValue &list) {
        for (const QJsonValue item : list.toArray())
            parts.append(item.toObject());
    };
    for (const QString &line : { u"cold"_s, u"hot"_s }) {
        const QJsonObject o = root[u"lines"_s][line].toObject();
        collect(o[u"parts"_s]);
        collect(o[u"manifold"_s]);
        if (o.contains(u"end"_s))
            parts.append(o[u"end"_s].toObject());
    }
    collect(root[u"sides"_s]);
    collect(root[u"sensors"_s]);
    parts.append(root[u"controller"_s].toObject());
    QCOMPARE(parts.size(), project.partIds().size());
    for (const QJsonObject &part : parts) {
        QVERIFY(part[u"id"_s].isString());
        QVERIFY(part[u"type"_s].isString());
        QVERIFY(part[u"flipped"_s].isBool());
        QVERIFY(part[u"setPoint"_s].isDouble());
    }
    QCOMPARE(root[u"joints"_s].toArray().size(), 2);
    QCOMPARE(root[u"pipes"_s].toArray().size(), 3);
}

void TestProjectFile::writingIsStable()
{
    Project first(embeddedCatalog()), second(embeddedCatalog());
    buildEveryKind(first, true);
    buildEveryKind(second, false);
    const QByteArray bytes = writeProject(first);
    QCOMPARE(QJsonDocument::fromJson(bytes).object()[u"format"_s].toString(),
             u"hydrobench-project"_s);
    QCOMPARE(writeProject(second), bytes);

    Project reread(embeddedCatalog());
    QCOMPARE(readProject(bytes, reread).status, OpenResult::Status::Opened);
    QCOMPARE(writeProject(reread), bytes);
}

void TestProjectFile::idCountersGoPastTheFile()
{
    const QByteArray data = changed([](QJsonObject &o) {
        o[u"lines"_s] = QJsonObject{
            { "cold",
              QJsonObject{ { "parts",
                             QJsonArray{ QJsonObject{ { "id", "p2" },
                                                      { "type", "ball-valve" },
                                                      { "flipped", false },
                                                      { "setPoint", 0 } },
                                         QJsonObject{ { "id", "p7" },
                                                      { "type", "ball-valve" },
                                                      { "flipped", false },
                                                      { "setPoint", 0 } } } },
                           { "manifold", QJsonArray{} } } },
            { "hot", QJsonObject{ { "parts", QJsonArray{} }, { "manifold", QJsonArray{} } } }
        };
        o[u"sides"_s] = QJsonArray{};
        o[u"sensors"_s] = QJsonArray{};
        o[u"fixtures"_s] = QJsonArray{ QJsonObject{
                { "id", "f3" }, { "type", "kitchen-mixer" }, { "x", 20 } } };
        o[u"pipes"_s] = QJsonArray{};
        o[u"joints"_s] = QJsonArray{};
    });
    Project project(embeddedCatalog());
    const OpenResult r = readProject(data, project);
    QVERIFY2(r.status == OpenResult::Status::Opened, qPrintable(r.reason));
    QCOMPARE(addAt(project, u"ball-valve"_s, { .line = Line::Hot, .index = 0 }), u"p8"_s);
    QCOMPARE(project.addFixture({ {}, u"washing-machine"_s, 610 }), u"f4"_s);
    const QString section = addAt(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    QCOMPARE(project.addPipe(
                     { {}, { section, u"outlet-1"_s }, { u"f4"_s, u"cold"_s }, u"ppr-20"_s, 8 }),
             u"pipe1"_s);
}

void TestProjectFile::pipeCounterGoesPastTheFile()
{
    const QByteArray data
            = changed([](QJsonObject &o) { setIn(o, { u"pipes"_s }, 1, u"id"_s, u"pipe5"_s); });
    Project project(embeddedCatalog());
    const OpenResult r = readProject(data, project);
    QVERIFY2(r.status == OpenResult::Status::Opened, qPrintable(r.reason));
    QVERIFY(project.removePipe(u"pipe5"_s));
    QCOMPARE(project.addPipe(
                     { {}, { u"p4"_s, u"outlet-2"_s }, { u"f2"_s, u"cold"_s }, u"ppr-20"_s, 8 }),
             u"pipe6"_s);
}

void TestProjectFile::fileWithTheLargestIdStillOpensAndSaves()
{
    const QByteArray data = changed([](QJsonObject &o) {
        o[u"lines"_s] = QJsonObject{
            { "cold",
              QJsonObject{ { "parts",
                             QJsonArray{ QJsonObject{ { "id", "p999999999" },
                                                      { "type", "ball-valve" },
                                                      { "flipped", false },
                                                      { "setPoint", 0 } } } },
                           { "manifold", QJsonArray{} } } },
            { "hot", QJsonObject{ { "parts", QJsonArray{} }, { "manifold", QJsonArray{} } } }
        };
        o[u"sides"_s] = QJsonArray{};
        o[u"sensors"_s] = QJsonArray{};
        o[u"fixtures"_s] = QJsonArray{};
        o[u"pipes"_s] = QJsonArray{};
        o[u"joints"_s] = QJsonArray{};
    });
    Project project(embeddedCatalog());
    const OpenResult r = readProject(data, project);
    QVERIFY2(r.status == OpenResult::Status::Opened, qPrintable(r.reason));
    QVERIFY(project.addPart(partFromType(*project.catalog().part(u"ball-valve"_s)),
                            { .line = Line::Hot, .index = 0 })
                    .isEmpty());
    const QByteArray bytes = writeProject(project);
    Project reread(embeddedCatalog());
    const OpenResult again = readProject(bytes, reread);
    QVERIFY2(again.status == OpenResult::Status::Opened, qPrintable(again.reason));
    QCOMPARE(writeProject(reread), bytes);
}

void TestProjectFile::ignoresUnknownKeys()
{
    Project plain(embeddedCatalog());
    QCOMPARE(readProject(toBytes(smallRoot()), plain).status, OpenResult::Status::Opened);

    const QByteArray data = changed([](QJsonObject &o) {
        o[u"extra"_s] = 1;
        setIn(o, { u"lines"_s, u"cold"_s, u"parts"_s }, 0, u"extra"_s, u"x"_s);
        setIn(o, { u"pipes"_s }, 0, u"extra"_s, true);
        setIn(o, { u"joints"_s }, 0, u"extra"_s, QJsonArray{});
    });
    Project project(embeddedCatalog());
    const OpenResult r = readProject(data, project);
    QVERIFY2(r.status == OpenResult::Status::Opened, qPrintable(r.reason));
    QCOMPARE(project.partIds().size(), 6);
    compareDesigns(project, plain);
    QVERIFY(!QTest::currentTestFailed());
}

void TestProjectFile::refuses_data()
{
    using S = OpenResult::Status;
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<OpenResult::Status>("status");
    QTest::addColumn<QString>("where");
    const auto row = [](const char *name, const QByteArray &json, S status, const char *where) {
        QTest::newRow(name) << json << status << QString::fromLatin1(where);
    };
    const auto part = [](QJsonObject &o, int index, const char *key, const QJsonValue &value) {
        setIn(o, { u"lines"_s, u"cold"_s, u"parts"_s }, index, QLatin1StringView(key), value);
    };

    row("not JSON", "{", S::NotProjectFile, "format");
    row("wrong format", changed([](QJsonObject &o) { o[u"format"_s] = u"electricity-panel"_s; }),
        S::NotProjectFile, "format");
    row("version missing", changed([](QJsonObject &o) { o.remove(u"version"_s); }),
        S::NotProjectFile, "version");
    row("version 0", changed([](QJsonObject &o) { o[u"version"_s] = 0; }), S::NotProjectFile,
        "version");
    row("version 1.5", changed([](QJsonObject &o) { o[u"version"_s] = 1.5; }), S::NotProjectFile,
        "version");
    row("version as text", changed([](QJsonObject &o) { o[u"version"_s] = u"1"_s; }),
        S::NotProjectFile, "version");
    row("newer", changed([](QJsonObject &o) { o[u"version"_s] = 3; }), S::NewerVersion, "version");
    const auto itemValues
            = [](QJsonObject &o, const QStringList &path, int index, const QJsonValue &value) {
                  setIn(o, path, index, u"values"_s, value);
              };
    row("value out of range", changed([&](QJsonObject &o) {
            itemValues(o, { u"lines"_s, u"cold"_s, u"parts"_s }, 0,
                       QJsonObject{ { "loss", 5000 } });
        }),
        S::Refused, "lines.cold.parts[0].values");
    row("value as text", changed([&](QJsonObject &o) {
            itemValues(o, { u"lines"_s, u"cold"_s, u"parts"_s }, 0,
                       QJsonObject{ { "loss", "0.5" } });
        }),
        S::Refused, "lines.cold.parts[0].values");
    row("unknown value key", changed([&](QJsonObject &o) {
            itemValues(o, { u"lines"_s, u"cold"_s, u"parts"_s }, 0, QJsonObject{ { "color", 1 } });
        }),
        S::Refused, "lines.cold.parts[0].values");
    row("values not an object", changed([&](QJsonObject &o) {
            itemValues(o, { u"lines"_s, u"cold"_s, u"parts"_s }, 0, 5);
        }),
        S::Refused, "lines.cold.parts[0].values");
    row("loss on a gauge", changed([&](QJsonObject &o) {
            itemValues(o, { u"sides"_s }, 0, QJsonObject{ { "loss", 1 } });
        }),
        S::Refused, "sides[0].values");
    row("rating on a joint without fittings", changed([&](QJsonObject &o) {
            setIn(o, { u"joints"_s }, 0, u"key"_s, u"cold-riser|p1"_s);
            itemValues(o, { u"joints"_s }, 0, QJsonObject{ { "ratedPressure", 20 } });
        }),
        S::Refused, "joints[0]");
    row("fixture flow out of range", changed([&](QJsonObject &o) {
            itemValues(o, { u"fixtures"_s }, 0, QJsonObject{ { "flow", 100 } });
        }),
        S::Refused, "fixtures[0].values");
    row("pipe friction out of range", changed([&](QJsonObject &o) {
            itemValues(o, { u"pipes"_s }, 0, QJsonObject{ { "friction", 0 } });
        }),
        S::Refused, "pipes[0].values");
    row("drop pressure on the hot riser", changed([&](QJsonObject &o) {
            o[u"unit"_s] = QJsonObject{ { "hot-riser", QJsonObject{ { "dropPressure", 1 } } } };
        }),
        S::Refused, "unit.hot-riser");
    row("unknown object in the unit", changed([&](QJsonObject &o) {
            o[u"unit"_s] = QJsonObject{ { "boiler", QJsonObject{ { "dayPressure", 1 } } } };
        }),
        S::Refused, "unit.boiler");
    row("working above test", changed([&](QJsonObject &o) {
            o[u"unit"_s] = QJsonObject{
                { "pressure-test", QJsonObject{ { "testPressure", 5 }, { "workingPressure", 6 } } }
            };
        }),
        S::Refused, "unit.pressure-test");
    row("unit values not an object",
        changed([&](QJsonObject &o) { o[u"unit"_s] = QJsonObject{ { "cold-riser", 4 } }; }),
        S::Refused, "unit.cold-riser");
    row("unit not an object", changed([&](QJsonObject &o) { o[u"unit"_s] = 4; }), S::Refused,
        "unit");
    row("lines missing", changed([](QJsonObject &o) { o.remove(u"lines"_s); }), S::Refused,
        "lines");
    row("unknown type", changed([&](QJsonObject &o) { part(o, 0, "type", u"no-such-part"_s); }),
        S::Refused, "lines.cold.parts[0]");
    row("bad id", changed([&](QJsonObject &o) { part(o, 0, "id", u"x1"_s); }), S::Refused,
        "lines.cold.parts[0]");
    row("ten-digit id", changed([&](QJsonObject &o) { part(o, 0, "id", u"p1234567890"_s); }),
        S::Refused, "lines.cold.parts[0]");
    row("part id past the limit",
        changed([&](QJsonObject &o) { part(o, 0, "id", u"p1000000000"_s); }), S::Refused,
        "lines.cold.parts[0]");
    row("fixture id past the limit",
        changed([](QJsonObject &o) { setIn(o, { u"fixtures"_s }, 0, u"id"_s, u"f1000000000"_s); }),
        S::Refused, "fixtures[0]");
    row("pipe id past the limit",
        changed([](QJsonObject &o) { setIn(o, { u"pipes"_s }, 0, u"id"_s, u"pipe1000000000"_s); }),
        S::Refused, "pipes[0]");
    row("id with a trailing newline", changed([&](QJsonObject &o) { part(o, 0, "id", u"p5\n"_s); }),
        S::Refused, "lines.cold.parts[0]");
    row("duplicate id", changed([&](QJsonObject &o) { part(o, 1, "id", u"p1"_s); }), S::Refused,
        "lines.cold.parts[1]");
    row("wrong mount", changed([&](QJsonObject &o) { part(o, 0, "type", u"manifold-2"_s); }),
        S::Refused, "lines.cold.parts[0]");
    row("flip without arrow", changed([&](QJsonObject &o) { part(o, 0, "flipped", true); }),
        S::Refused, "lines.cold.parts[0]");
    row("set point out of range", changed([&](QJsonObject &o) { part(o, 1, "setPoint", 9); }),
        S::Refused, "lines.cold.parts[1]");
    row("set point as text", changed([&](QJsonObject &o) { part(o, 1, "setPoint", u"3"_s); }),
        S::Refused, "lines.cold.parts[1]");
    row("set point without one", changed([&](QJsonObject &o) { part(o, 0, "setPoint", 2); }),
        S::Refused, "lines.cold.parts[0]");
    row("unknown host",
        changed([](QJsonObject &o) { setIn(o, { u"sides"_s }, 0, u"host"_s, u"p99"_s); }),
        S::Refused, "sides[0]");
    row("sensor x as text",
        changed([](QJsonObject &o) { setIn(o, { u"sensors"_s }, 0, u"x"_s, u"120"_s); }),
        S::Refused, "sensors[0]");
    row("fixtures overlap",
        changed([](QJsonObject &o) { setIn(o, { u"fixtures"_s }, 1, u"x"_s, 20); }), S::Refused,
        "fixtures[1]");
    row("taken outlet", changed([](QJsonObject &o) {
            setIn(o, { u"pipes"_s }, 1, u"outlet"_s,
                  QJsonObject{ { "id", "p4" }, { "port", "outlet-1" } });
        }),
        S::Refused, "pipes[1]");
    row("short pipe",
        changed([](QJsonObject &o) { setIn(o, { u"pipes"_s }, 0, u"length"_s, 0.1); }), S::Refused,
        "pipes[0]");
    row("unknown joint",
        changed([](QJsonObject &o) { setIn(o, { u"joints"_s }, 0, u"key"_s, u"p1|p99"_s); }),
        S::Refused, "joints[0]");
    row("unknown way",
        changed([](QJsonObject &o) { setIn(o, { u"joints"_s }, 0, u"way"_s, u"bogus"_s); }),
        S::Refused, "joints[0]");
    row("wrong seal count",
        changed([](QJsonObject &o) { setIn(o, { u"joints"_s }, 0, u"sealings"_s, QJsonArray{}); }),
        S::Refused, "joints[0]");
    row("union with one seal short", changed([](QJsonObject &o) {
            setIn(o, { u"joints"_s }, 0, u"way"_s, u"union"_s);
            setIn(o, { u"joints"_s }, 0, u"sealings"_s, QJsonArray{ u"sealing-thread"_s });
        }),
        S::Refused, "joints[0]");
    row("end without a type", changed([](QJsonObject &o) {
            QJsonObject lines = o[u"lines"_s].toObject();
            QJsonObject cold = lines[u"cold"_s].toObject();
            QJsonObject end = cold[u"end"_s].toObject();
            end.remove(u"type"_s);
            cold[u"end"_s] = end;
            lines[u"cold"_s] = cold;
            o[u"lines"_s] = lines;
        }),
        S::Refused, "lines.cold.end");
    row("controller without a type", changed([](QJsonObject &o) {
            o[u"controller"_s]
                    = QJsonObject{ { "id", "p7" }, { "flipped", false }, { "setPoint", 0 } };
        }),
        S::Refused, "controller");
    row("unknown type on the hot line", changed([](QJsonObject &o) {
            QJsonObject lines = o[u"lines"_s].toObject();
            QJsonObject hot = lines[u"hot"_s].toObject();
            hot[u"parts"_s] = QJsonArray{ QJsonObject{ { "id", "p8" },
                                                       { "type", "no-such-part" },
                                                       { "flipped", false },
                                                       { "setPoint", 0 } } };
            lines[u"hot"_s] = hot;
            o[u"lines"_s] = lines;
        }),
        S::Refused, "lines.hot.parts[0]");
}

void TestProjectFile::refuses()
{
    QFETCH(QByteArray, json);
    QFETCH(OpenResult::Status, status);
    QFETCH(QString, where);

    Project project(embeddedCatalog());
    const OpenResult r = readProject(json, project);
    QCOMPARE(r.status, status);
    QCOMPARE(r.reason.section(u": "_s, 0, 0), where);
}

void TestProjectFile::savesAndOpensCyrillicPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Project source(embeddedCatalog());
    buildEveryKind(source);
    const QString path = dir.filePath(u"ул. Абая 10.hydro"_s);

    QString error;
    QVERIFY2(saveProject(path, source, error), qPrintable(error));
    QVERIFY(!readAll(path).isEmpty());

    Project copy(embeddedCatalog());
    const OpenResult r = openProject(path, copy);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    compareDesigns(copy, source);
    QVERIFY(!QTest::currentTestFailed());
}

void TestProjectFile::saveFailsWithoutFolder()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Project project(embeddedCatalog());
    QString error;
    QVERIFY(!saveProject(dir.filePath(u"missing/a.hydro"_s), project, error));
    QVERIFY(!error.isEmpty());
}

void TestProjectFile::saveFailureKeepsExistingFile()
{
#ifdef Q_OS_WIN
    QSKIP("Folder permissions work differently on Windows");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"a.hydro"_s);
    Project first(embeddedCatalog());
    QString error;
    QVERIFY2(saveProject(path, first, error), qPrintable(error));
    const QByteArray before = readAll(path);
    QVERIFY(!before.isEmpty());

    const QFileDevice::Permissions original = QFile::permissions(dir.path());
    QVERIFY(QFile::setPermissions(dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    // Running as root, the folder stays writable.
    QFile probe(dir.filePath(u"probe"_s));
    const bool writable = probe.open(QIODevice::WriteOnly);
    probe.close();
    probe.remove();
    if (writable) {
        QFile::setPermissions(dir.path(), original);
        QSKIP("The folder is writable despite being read-only");
    }

    Project second(embeddedCatalog());
    buildEveryKind(second);
    const bool saved = saveProject(path, second, error);
    QFile::setPermissions(dir.path(), original);
    QVERIFY(!saved);
    QVERIFY(!error.isEmpty());
    QCOMPARE(readAll(path), before);
#endif
}

void TestProjectFile::openMissingFileIsNotProjectFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Project project(embeddedCatalog());
    const OpenResult r = openProject(dir.filePath(u"none.hydro"_s), project);
    QCOMPARE(r.status, OpenResult::Status::NotProjectFile);
    QVERIFY(!r.reason.isEmpty());
}

// The file is never edited or regenerated. When version 2 arrives, this test proves the upgrade
// from 1, and a version-2 fixture joins it.
void TestProjectFile::opensVersion1Fixture()
{
    Project project(embeddedCatalog());
    const OpenResult r = openProject(QStringLiteral(TEST_DATA_DIR "/v1-unit.hydro"), project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QVERIFY2(r.reason.isEmpty(), qPrintable(r.reason));

    const auto part = [](const QString &id, const QString &type, bool flipped, double setPoint) {
        return PlacedPart{ id, type, flipped, setPoint };
    };

    QCOMPARE(project.lineParts(Line::Cold),
             (QList<PlacedPart>{ part(u"p1"_s, u"ball-valve"_s, false, 0),
                                 part(u"p2"_s, u"check-valve"_s, true, 0),
                                 part(u"p3"_s, u"reducer"_s, false, 3.5),
                                 part(u"p4"_s, u"tee"_s, false, 0) }));
    QCOMPARE(project.manifold(Line::Cold),
             (QList<PlacedPart>{ part(u"p7"_s, u"manifold-3"_s, false, 0) }));
    QVERIFY(project.manifoldEnd(Line::Cold));
    QCOMPARE(*project.manifoldEnd(Line::Cold), part(u"p8"_s, u"manifold-cap"_s, false, 0));
    QCOMPARE(project.lineParts(Line::Hot),
             (QList<PlacedPart>{ part(u"p9"_s, u"ball-valve"_s, false, 0) }));
    QCOMPARE(project.manifold(Line::Hot),
             (QList<PlacedPart>{ part(u"p10"_s, u"manifold-2"_s, false, 0) }));
    QVERIFY(project.manifoldEnd(Line::Hot));
    QCOMPARE(*project.manifoldEnd(Line::Hot), part(u"p11"_s, u"air-vent"_s, false, 0));

    QVERIFY(project.sidePart(u"p3"_s));
    QCOMPARE(*project.sidePart(u"p3"_s), part(u"p5"_s, u"gauge-6"_s, false, 0));
    QVERIFY(project.sidePart(u"p4"_s));
    QCOMPARE(*project.sidePart(u"p4"_s), part(u"p6"_s, u"arrestor"_s, false, 0));
    QVERIFY(project.controller());
    QCOMPARE(*project.controller(), part(u"p12"_s, u"leak-controller"_s, false, 0));

    QCOMPARE(project.sensors().size(), 2);
    QCOMPARE(project.sensors().at(0), part(u"p13"_s, u"floor-sensor"_s, false, 0));
    QVERIFY(project.spot(u"p13"_s));
    QCOMPARE(project.spot(u"p13"_s).value_or(Spot{}).x, 900.0);
    QCOMPARE(project.sensors().at(1), part(u"p14"_s, u"floor-sensor"_s, false, 0));
    QVERIFY(project.spot(u"p14"_s));
    QCOMPARE(project.spot(u"p14"_s).value_or(Spot{}).x, 1000.0);

    QCOMPARE(project.fixtures(),
             (QList<PlacedFixture>{ { u"f1"_s, u"kitchen-mixer"_s, 20 },
                                    { u"f2"_s, u"washing-machine"_s, 610 } }));

    QCOMPARE(project.pipes(),
             (QList<Pipe>{ { u"pipe1"_s,
                             { u"p7"_s, u"outlet-1"_s },
                             { u"f1"_s, u"cold"_s },
                             u"ppr-20"_s,
                             12.5 },
                           { u"pipe2"_s,
                             { u"p10"_s, u"outlet-1"_s },
                             { u"f1"_s, u"hot"_s },
                             u"ppr-20"_s,
                             9 },
                           { u"pipe3"_s,
                             { u"p7"_s, u"outlet-2"_s },
                             { u"f2"_s, u"cold"_s },
                             u"mp-16"_s,
                             6 } }));

    QCOMPARE(project.jointChoices().size(), 2);
    QCOMPARE(project.jointChoices().value(u"cold-riser|p1"_s),
             (JointChoice{ FittingWay::Plain, { u"sealing-thread"_s } }));
    QCOMPARE(project.jointChoices().value(u"p3|p4"_s),
             (JointChoice{ FittingWay::Union,
                           { u"sealing-thread"_s, u"gasket"_s, u"anaerobic-gel"_s } }));
}

namespace {

// Gives every kind of value to some object of the unit buildEveryKind made, and returns the
// values given, by object. Numbers are away from every default.
QHash<QString, EngineeringValues> giveEveryValue(Project &project)
{
    using Value = EngineeringValue;
    const QString motorized
            = addAt(project, u"motorized-valve"_s, { .line = Line::Cold, .index = 4 });
    const QString strainer = addAt(project, u"y-strainer"_s, { .line = Line::Cold, .index = 5 });
    const QHash<QString, EngineeringValues> given{
        { riserId(Line::Cold),
          { { Value::DayPressure, 5 }, { Value::NightPressure, 8 }, { Value::DropPressure, 2 } } },
        { riserId(Line::Hot), { { Value::DayPressure, 3.5 }, { Value::NightPressure, 9 } } },
        { u"p1"_s, { { Value::RatedPressure, 25 }, { Value::Loss, 0.5 } } },
        { u"p6"_s, { { Value::KnockShare, 40 }, { Value::RatedPressure, 8 } } },
        { u"p7"_s, { { Value::OutletLoss, 12 } } },
        { u"p15"_s, { { Value::FoulLitres, 750 } } },
        { motorized, { { Value::DriveTime, 30 } } },
        { strainer, { { Value::ClogLitres, 500 } } },
        { u"f1"_s,
          { { Value::Flow, 9 }, { Value::MinPressure, 0.5 }, { Value::ClosingTime, 1.2 } } },
        { u"pipe1"_s,
          { { Value::InnerDiameter, 14.5 },
            { Value::Friction, 0.05 },
            { Value::RatedPressure, 18 } } },
        { u"p3|p4"_s, { { Value::RatedPressure, 12 } } },
    };
    for (auto it = given.cbegin(); it != given.cend(); ++it) {
        if (!project.setOwnValues(it.key(), it.value()))
            qFatal("cannot give values to %s", qPrintable(it.key()));
    }
    return given;
}

} // namespace

void TestProjectFile::valuesRoundTrip_data()
{
    QTest::addColumn<double>("test");
    QTest::addColumn<double>("working");
    QTest::addColumn<double>("hold");
    QTest::newRow("test 20, working 16") << 20.0 << 16.0 << 60.0;
    QTest::newRow("test 5, working 4") << 5.0 << 4.0 << 15.0;
}

void TestProjectFile::valuesRoundTrip()
{
    QFETCH(double, test);
    QFETCH(double, working);
    QFETCH(double, hold);
    Project source(embeddedCatalog());
    buildEveryKind(source);
    const QHash<QString, EngineeringValues> given = giveEveryValue(source);
    using Value = EngineeringValue;
    QVERIFY(source.setOwnValues(pressureTestId(),
                                { { Value::TestPressure, test },
                                  { Value::WorkingPressure, working },
                                  { Value::HoldMinutes, hold } }));

    QSet<Value> seen;
    for (const EngineeringValues &values : given)
        seen.unite(QSet<Value>(values.keyBegin(), values.keyEnd()));
    seen.insert(Value::TestPressure);
    seen.insert(Value::WorkingPressure);
    seen.insert(Value::HoldMinutes);
    QCOMPARE(seen.size(), int(Value::HoldMinutes) + 1);

    const QByteArray bytes = writeProject(source);
    Project copy(embeddedCatalog());
    const OpenResult r = readProject(bytes, copy);
    QVERIFY2(r.status == OpenResult::Status::Opened, qPrintable(r.reason));
    compareDesigns(copy, source);
    QVERIFY(!QTest::currentTestFailed());
    for (auto it = given.cbegin(); it != given.cend(); ++it)
        QVERIFY2(copy.ownValues(it.key()) == it.value(), qPrintable(it.key()));
    QCOMPARE(copy.ownValues(pressureTestId()).value(Value::TestPressure), test);
    QCOMPARE(copy.ownValues(pressureTestId()).value(Value::WorkingPressure), working);
    QCOMPARE(writeProject(copy), bytes);
}

void TestProjectFile::unchangedUnitWritesNoValues()
{
    Project project(embeddedCatalog());
    buildEveryKind(project);
    const QByteArray bytes = writeProject(project);
    QVERIFY(!bytes.contains("\"values\""));
    QVERIFY(!bytes.contains("\"unit\""));

    // Differs from the version 1 file in the version only.
    Project old(embeddedCatalog());
    const QString path = QStringLiteral(TEST_DATA_DIR "/v1-unit.hydro");
    QVERIFY(openProject(path, old).status == OpenResult::Status::Opened);
    QByteArray expected = readAll(path);
    QVERIFY(expected.contains("\"version\": 1"));
    expected.replace("\"version\": 1", "\"version\": 2");
    QCOMPARE(writeProject(old), expected);
}

// The file is never edited or regenerated. Every number is written here, not read back from a
// project that wrote it.
void TestProjectFile::opensVersion2Fixture()
{
    using Value = EngineeringValue;
    Project project(embeddedCatalog());
    const OpenResult r = openProject(QStringLiteral(TEST_DATA_DIR "/v2-unit.hydro"), project);
    QCOMPARE(r.status, OpenResult::Status::Opened);
    QVERIFY2(r.reason.isEmpty(), qPrintable(r.reason));

    QCOMPARE(project.ownValues(riserId(Line::Cold)),
             (EngineeringValues{ { Value::DayPressure, 5 },
                                 { Value::NightPressure, 8 },
                                 { Value::DropPressure, 2 } }));
    QCOMPARE(project.ownValues(riserId(Line::Hot)),
             (EngineeringValues{ { Value::DayPressure, 3.5 }, { Value::NightPressure, 9 } }));
    QCOMPARE(project.ownValues(pressureTestId()),
             (EngineeringValues{ { Value::TestPressure, 20 },
                                 { Value::WorkingPressure, 16 },
                                 { Value::HoldMinutes, 60 } }));
    QCOMPARE(project.ownValues(u"p1"_s),
             (EngineeringValues{ { Value::RatedPressure, 25 }, { Value::Loss, 0.5 } }));
    QCOMPARE(project.ownValues(u"p6"_s),
             (EngineeringValues{ { Value::RatedPressure, 8 }, { Value::KnockShare, 40 } }));
    QCOMPARE(project.ownValues(u"p7"_s), (EngineeringValues{ { Value::OutletLoss, 12 } }));
    QCOMPARE(project.ownValues(u"p15"_s), (EngineeringValues{ { Value::DriveTime, 30 } }));
    QCOMPARE(project.ownValues(u"p16"_s), (EngineeringValues{ { Value::ClogLitres, 500 } }));
    QCOMPARE(project.ownValues(u"f1"_s),
             (EngineeringValues{ { Value::Flow, 9 },
                                 { Value::MinPressure, 0.5 },
                                 { Value::ClosingTime, 1.2 } }));
    QCOMPARE(project.ownValues(u"pipe1"_s),
             (EngineeringValues{ { Value::RatedPressure, 18 },
                                 { Value::InnerDiameter, 14.5 },
                                 { Value::Friction, 0.05 } }));
    QCOMPARE(project.jointChoices().value(u"p3|p4"_s).values,
             (EngineeringValues{ { Value::RatedPressure, 12 } }));
    QCOMPARE(project.joint(u"p3|p4"_s).value_or(Joint{}).ratedPressure, 12.0);

    // Objects the file gives no values stay as they were made.
    QVERIFY(project.ownValues(u"p2"_s).isEmpty());
    QVERIFY(project.ownValues(u"f2"_s).isEmpty());
    QVERIFY(project.ownValues(u"pipe2"_s).isEmpty());
    QVERIFY(project.jointChoices().value(u"cold-riser|p1"_s).values.isEmpty());
}

QTEST_APPLESS_MAIN(TestProjectFile)
#include "tst_projectfile.moc"
