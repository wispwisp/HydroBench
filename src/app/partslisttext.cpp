// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/partslisttext.h"

#include "app/language.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QLocale>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

class PartsListText
{
    Q_DECLARE_TR_FUNCTIONS(PartsListText)
};

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

// The name with the thread size, as "Ball valve ½″", unless the name gives one already.
QString withThread(const QString &name, QString thread)
{
    if (name.contains(u'″'))
        return name;
    thread.replace(u"1/4"_s, u"¼"_s).replace(u"1/2"_s, u"½"_s).replace(u"3/4"_s, u"¾"_s);
    return name + u' ' + thread + u'″';
}

QString decimalText(double value)
{
    return languageLocale(currentLanguage()).toString(value, 'f', 1);
}

QString unitText(const QString &unit)
{
    if (unit == u"g"_s)
        return PartsListText::tr("g");
    if (unit == u"ml"_s)
        return PartsListText::tr("ml");
    return PartsListText::tr("m");
}

QString partItem(const Project &project, const QString &id)
{
    const PartType &type = *project.catalog().part(id);
    const auto in = std::ranges::find(type.ports, u"in"_s, &PortSpec::name);
    const QString name = catalogText(type.name);
    return in == type.ports.end() ? name : withThread(name, in->end.thread);
}

QStringList cells(const Project &project, const PartsRow &row)
{
    const Catalog &catalog = project.catalog();
    QString item;
    QString quantity = QString::number(row.quantity);
    QString unit = PartsListText::tr("pcs");
    switch (row.kind) {
    case PartsRow::Kind::Part:
        item = partItem(project, row.item);
        break;
    case PartsRow::Kind::Fitting:
    case PartsRow::Kind::Hookup: {
        const auto fitting = std::ranges::find(catalog.fittings, row.item, &FittingType::id);
        item = withThread(catalogText(fitting->name), fitting->ends.first().thread);
        break;
    }
    case PartsRow::Kind::Pipe:
        item = catalogText(std::ranges::find(catalog.pipes, row.item, &PipeType::id)->name);
        quantity = decimalText(row.amount);
        unit = PartsListText::tr("m");
        break;
    case PartsRow::Kind::Sealing: {
        const auto sealing = std::ranges::find(catalog.sealings, row.item, &SealingType::id);
        const auto use = std::ranges::find(sealing->uses, row.material, &SealingUse::material);
        item = catalogText(use->name);
        if (row.product) {
            unit = PartsListText::tr("pack", nullptr, row.quantity);
        } else {
            quantity = decimalText(row.amount);
            unit = unitText(use->unit);
        }
        break;
    }
    case PartsRow::Kind::Gasket: {
        const auto gasket = std::ranges::find(catalog.sealings, row.item, &SealingType::id);
        item = withThread(catalogText(gasket->name), row.thread);
        break;
    }
    }
    return { item,
             row.designations.join(u", "_s),
             quantity,
             unit,
             row.product ? row.product->brand : QString(),
             row.product ? row.product->model : QString(),
             row.product ? row.product->article : QString() };
}

} // namespace

PartsTable partsTable(const Project &project, const QList<PartsRow> &rows, bool withProducts)
{
    PartsTable table;
    table.header = { PartsListText::tr("Item"),   PartsListText::tr("Designation"),
                     PartsListText::tr("Qty"),    PartsListText::tr("Unit"),
                     PartsListText::tr("Brand"),  PartsListText::tr("Model"),
                     PartsListText::tr("Article") };
    for (const PartsRow &row : rows)
        table.rows.append(cells(project, row));
    if (!withProducts) {
        table.header.resize(4);
        for (QStringList &line : table.rows)
            line.resize(4);
    }
    return table;
}
