// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/resultstext.h"

#include "app/language.h"
#include "app/objectlabel.h"
#include "app/readings.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QLocale>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {
// Up to two decimals, without needless zeros: "16", "1.96", "2.5".
QString plainNumber(double value)
{
    QLocale locale = languageLocale(currentLanguage());
    locale.setNumberOptions(QLocale::OmitGroupSeparator);
    const double rounded = std::round(value * 100) / 100;
    int decimals = 2;
    if (std::abs(rounded * 10 - std::round(rounded * 10)) < 1e-9)
        decimals = 1;
    if (std::abs(rounded - std::round(rounded)) < 1e-9)
        decimals = 0;
    return locale.toString(rounded == 0 ? 0.0 : rounded, 'f', decimals);
}

// The leak's flow, if it is one that can be seen.
QString withFlow(const QString &word, double flow)
{
    return flow < MinShownFlow ? word : u"%1 %2"_s.arg(word, flowText(flow));
}

QString stateText(const ResultState &state)
{
    using Kind = ResultState::Kind;
    switch (state.kind) {
    case Kind::Broken:
        return QCoreApplication::translate("Results", "broken at %1, rated %2")
                .arg(pressureText(state.value), oneDecimal(state.rated));
    case Kind::Leaks:
        return withFlow(QCoreApplication::translate("Results", "leaks"), state.value);
    case Kind::BurstHose:
        return withFlow(QCoreApplication::translate("Results", "burst hose"), state.value);
    case Kind::Drips:
        return withFlow(QCoreApplication::translate("Results", "drips"), state.value);
    case Kind::Pours:
        return withFlow(QCoreApplication::translate("Results", "pours"), state.value);
    case Kind::NoWater:
        return QCoreApplication::translate("Results", "no water");
    case Kind::Weak:
        return QCoreApplication::translate("Results", "weak");
    case Kind::FlowsBack:
        return QCoreApplication::translate("Results", "flows back");
    case Kind::Fouled:
        return QCoreApplication::translate("Results", "no longer holds its setting");
    case Kind::Clogged:
        return QCoreApplication::translate("Results", "clogged");
    case Kind::MeshOpen:
        return QCoreApplication::translate("Results", "mesh %1% open")
                .arg(std::lround(state.value * 100));
    case Kind::Open:
        return QCoreApplication::translate("Results", "open");
    case Kind::Shut:
        return QCoreApplication::translate("Results", "shut");
    case Kind::OutletsOpen: {
        QStringList numbers;
        for (const int outlet : state.outlets)
            numbers << QString::number(outlet);
        return QCoreApplication::translate("Results", "open: %1").arg(numbers.join(u", "_s));
    }
    case Kind::On:
        return QCoreApplication::translate("Results", "on");
    case Kind::Off:
        return QCoreApplication::translate("Results", "off");
    case Kind::Filling:
        return QCoreApplication::translate("Results", "filling");
    case Kind::Plugged:
        return QCoreApplication::translate("Results", "plugged");
    case Kind::NightPressure:
        return QCoreApplication::translate("Results", "night pressure");
    case Kind::PressureDrop:
        return QCoreApplication::translate("Results", "pressure drop");
    }
    return {};
}

QString objectCell(const Project &project, const QString &object)
{
    const ObjectLabel label = objectLabel(project, object);
    const Catalog &catalog = project.catalog();
    if (label.kind == ObjectLabel::Kind::Pipe) {
        const QString fixture = pipeFixtureName(catalog, label);
        const FixtureType *type = catalog.fixture(label.name);
        // Only a mixer has two pipes.
        if (!type || type->ports.size() < 2)
            return QCoreApplication::translate("Results", "to %1").arg(fixture);
        return label.line == Line::Cold
                ? QCoreApplication::translate("Results", "to %1, cold").arg(fixture)
                : QCoreApplication::translate("Results", "to %1, hot").arg(fixture);
    }
    QString name = objectName(catalog, label);
    if (!name.isEmpty())
        name[0] = name.at(0).toUpper();
    return name;
}

QString pressureCell(const ResultRow &row)
{
    if (!row.pressureTo)
        return exactPressureText(row.pressure);
    // A stopped mixer's inlets are not connected: nothing flows from one to the other.
    const QString separator = row.group == ResultRow::Group::Fixtures ? u" / "_s : u" → "_s;
    return exactNumber(row.pressure) + separator + exactNumber(*row.pressureTo);
}

QString flowCell(const ResultRow &row)
{
    if (!row.flow)
        return {};
    if (!row.designFlow)
        return flowText(*row.flow);
    const QString of = QCoreApplication::translate("Results", "%1 of %2")
                               .arg(oneDecimal(*row.flow), plainNumber(*row.designFlow));
    return QCoreApplication::translate("Readings", "%1 L/min").arg(of);
}
} // namespace

QStringList resultCells(const Project &project, const ResultRow &row)
{
    QStringList states;
    for (const ResultState &state : row.states)
        states << stateText(state);
    QString limit;
    if (row.limit) {
        limit = row.group == ResultRow::Group::Fixtures
                ? QCoreApplication::translate("Results", "min %1").arg(plainNumber(*row.limit))
                : plainNumber(*row.limit);
    }
    return { objectCell(project, row.object),
             pressureCell(row),
             row.lost ? exactNumber(*row.lost) : QString(),
             limit,
             flowCell(row),
             states.join(u", "_s) };
}
