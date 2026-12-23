// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/partslist.h"

#include <QHash>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// One row per part type, manifold sections per line too, in the order the board first shows each.
void addPartRows(const Project &project, QList<PartsRow> &rows)
{
    for (const QString &id : project.partIds()) {
        const QString &type = project.part(id)->type;
        std::optional<Line> line;
        if (project.catalog().part(type)->mount == Mount::Manifold)
            line = project.spot(id)->line;
        auto row = std::ranges::find_if(
                rows, [&](const PartsRow &r) { return r.item == type && r.line == line; });
        if (row == rows.end()) {
            // The hot sections' row goes right after the cold ones'.
            const auto other = std::ranges::find(rows, type, &PartsRow::item);
            row = rows.insert(other == rows.end() ? other : other + 1,
                              { .item = type, .line = line });
        }
        row->designations << project.designation(id);
        ++row->quantity;
    }
}

// The pieces counted by fitting id, in catalog order.
void addFittingRows(const Catalog &catalog, PartsRow::Kind kind, const QHash<QString, int> &counts,
                    QList<PartsRow> &rows)
{
    for (const FittingType &fitting : catalog.fittings) {
        if (const int quantity = counts.value(fitting.id))
            rows.append({ .kind = kind, .item = fitting.id, .quantity = quantity });
    }
}

// The wound threads by sealing id and thread size: every joint's seals, and one where each pipe end
// fitting screws onto its port.
QHash<QString, QMap<QString, int>> sealCounts(const Project &project)
{
    QHash<QString, QMap<QString, int>> counts;
    for (const Joint &joint : project.joints()) {
        for (const Seal &seal : joint.seals)
            ++counts[seal.sealing][seal.thread];
    }
    const QString winding = defaultSealing(SealKind::Thread);
    for (const Pipe &pipe : project.pipes()) {
        for (const QString &id : project.pipeEndFittings(pipe.id)) {
            // The fitting mates the port, so its thread is the port's.
            const auto fitting
                    = std::ranges::find(project.catalog().fittings, id, &FittingType::id);
            if (fitting != project.catalog().fittings.end())
                ++counts[winding][fitting->ends.first().thread];
        }
    }
    return counts;
}

// The amount each material needs, in the catalog order of the sealings and of their uses.
void addSealingRows(const Project &project, QList<PartsRow> &rows)
{
    const QHash<QString, QMap<QString, int>> counts = sealCounts(project);
    for (const SealingType &sealing : project.catalog().sealings) {
        const QMap<QString, int> threads = counts.value(sealing.id);
        if (threads.isEmpty())
            continue;
        for (const SealingUse &use : sealing.uses) {
            double amount = 0;
            for (const auto &[thread, seals] : threads.asKeyValueRange())
                amount += seals * use.perSeal.value(thread);
            rows.append({ .kind = PartsRow::Kind::Sealing,
                          .item = sealing.id,
                          .material = use.material,
                          .amount = amount });
        }
    }
}

// One gasket per meter nut connector, by its nut's thread size; a union brings its own.
void addGasketRows(const Project &project, const QHash<QString, int> &fittings,
                   QList<PartsRow> &rows)
{
    QMap<QString, int> threads;
    for (const FittingType &fitting : project.catalog().fittings) {
        if (fitting.id != u"nut-connector"_s || !fittings.contains(fitting.id))
            continue;
        for (const EndSpec &end : fitting.ends) {
            if (end.nut)
                threads[end.thread] += fittings.value(fitting.id);
        }
    }
    for (const auto &[thread, quantity] : threads.asKeyValueRange()) {
        rows.append({ .kind = PartsRow::Kind::Gasket,
                      .item = u"gasket"_s,
                      .thread = thread,
                      .quantity = quantity });
    }
}

} // namespace

QList<PartsRow> partsList(const Project &project, const Brands &brands)
{
    Q_UNUSED(brands)
    QList<PartsRow> rows;
    addPartRows(project, rows);

    QHash<QString, int> fittings;
    for (const Joint &joint : project.joints()) {
        for (const LinkedFitting &linked : joint.fittings)
            ++fittings[linked.fitting];
    }
    addFittingRows(project.catalog(), PartsRow::Kind::Fitting, fittings, rows);

    QHash<QString, int> hookups;
    for (const Pipe &pipe : project.pipes()) {
        for (const QString &fitting : project.pipeEndFittings(pipe.id))
            ++hookups[fitting];
    }
    addFittingRows(project.catalog(), PartsRow::Kind::Hookup, hookups, rows);

    for (const PipeType &type : project.catalog().pipes) {
        double length = 0;
        for (const Pipe &pipe : project.pipes()) {
            if (pipe.system == type.id)
                length += pipe.length;
        }
        if (length > 0)
            rows.append({ .kind = PartsRow::Kind::Pipe, .item = type.id, .amount = length });
    }

    addSealingRows(project, rows);
    addGasketRows(project, fittings, rows);
    return rows;
}
