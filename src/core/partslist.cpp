// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/partslist.h"

#include <QHash>

#include <algorithm>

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
    return rows;
}
