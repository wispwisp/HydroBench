// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/partslisttext.h"

#include "app/language.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QDate>
#include <QFont>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>

#include <algorithm>
#include <cmath>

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
            // Up to the next tenth, so the amount shown is never less than needed; less a hair, so
            // floating error doesn't add one.
            quantity = decimalText(std::ceil(row.amount * 10 - 1e-9) / 10);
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

// What both exports say above the table: the title, then a label and its value per line.
QList<QStringList> heading(const QString &projectName, const Brands &brands)
{
    const auto brand = [](const QString &chosen) {
        return chosen.isEmpty() ? PartsListText::tr("Any brand") : chosen;
    };
    const QString date = languageLocale(currentLanguage())
                                 .toString(QDate::currentDate(), QLocale::ShortFormat);
    return { { PartsListText::tr("Parts list") },
             { PartsListText::tr("Project"), projectName },
             { PartsListText::tr("Date"), date },
             { PartsListText::tr("Plumbing"), brand(brands.plumbing) },
             { PartsListText::tr("Leak protection"), brand(brands.leakProtection) },
             { PartsListText::tr("Sealing"), brand(brands.sealing) } };
}

QString htmlRow(const QStringList &cells)
{
    QString html = u"<tr>"_s;
    for (const QString &cell : cells)
        html += u"<td>"_s + cell.toHtmlEscaped() + u"</td>"_s;
    return html + u"</tr>"_s;
}

// Each column has its share of the width: left to itself the layout squeezes the item for the model
// and breaks the short columns' words.
QString htmlHead(const QStringList &titles)
{
    const QList<int> shares = titles.size() > 4 ? QList<int>{ 20, 15, 9, 10, 11, 17, 18 }
                                                : QList<int>{ 55, 27, 9, 9 };
    QString html = u"<thead><tr>"_s;
    for (int column = 0; column < titles.size(); ++column) {
        html += u"<th width=\"%1%\">"_s.arg(shares.value(column)) + titles[column].toHtmlEscaped()
                + u"</th>"_s;
    }
    return html + u"</tr></thead>"_s;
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

QList<QStringList> csvLines(const QString &projectName, const Brands &brands,
                            const PartsTable &table)
{
    QList<QStringList> lines = heading(projectName, brands);
    lines << QStringList() << table.header;
    lines.append(table.rows);
    return lines;
}

std::unique_ptr<QTextDocument> partsListDocument(const QString &projectName, const Brands &brands,
                                                 const PartsTable &table)
{
    const QList<QStringList> lines = heading(projectName, brands);
    QStringList details;
    for (const QStringList &line : lines.mid(1))
        details << line.join(u": "_s).toHtmlEscaped();
    QString html = u"<h2>%1</h2><p>%2</p>"_s.arg(lines.first().first().toHtmlEscaped(),
                                                 details.join(u"<br>"_s));
    // clang-format off
    html += u"<table width=\"100%\" border=\"1\" cellspacing=\"0\" cellpadding=\"2\" style=\"border-collapse:collapse; border-color:#000000\">"_s;
    // clang-format on
    // A thead repeats on every page.
    html += htmlHead(table.header);
    for (const QStringList &row : table.rows)
        html += htmlRow(row);
    html += u"</table>"_s;

    auto document = std::make_unique<QTextDocument>();
    QFont font = document->defaultFont();
    font.setPointSize(7);
    document->setDefaultFont(font);
    document->setDefaultStyleSheet(u"body, h2, p, td, th { color:#000000; }"_s);
    document->setHtml(html);
    document->setPageSize(QPageSize(QPageSize::A4).size(QPageSize::Point));
    return document;
}

QString writePartsListPdf(const QString &path, QTextDocument &document)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    QPdfWriter writer(&file);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                     QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter));
    writer.setResolution(300);
    // The page the text is laid out on is the printable area, or print() scales x and y apart.
    document.setPageSize(writer.pageLayout().paintRectPoints().size());
    document.print(&writer);
    if (!file.commit())
        return file.errorString();
    return {};
}
