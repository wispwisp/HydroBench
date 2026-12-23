// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/cabinetprint.h"

#include "app/language.h"
#include "app/objectlabel.h"
#include "app/readings.h"
#include "core/catalog.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {
constexpr qreal kMmPerInch = 25.4;
constexpr qreal kBlockWidthMm = 80;
constexpr qreal kLineHeightMm = 6;
constexpr qreal kBlockPaddingMm = 4;
constexpr qreal kInnerPaddingMm = 3;
constexpr qreal kFrameMm = 0.3;
constexpr qreal kCellPaddingMm = 1;
constexpr qreal kGridMm = 0.2;
constexpr qreal kTableFontPt = 8;
constexpr int kColumns = 5;
constexpr int kCellFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;

using Cells = std::array<QString, kColumns>;

QString pipeSystemName(const Catalog &catalog, const QString &id)
{
    const auto type = std::ranges::find(catalog.pipes, id, &PipeType::id);
    if (type == catalog.pipes.end())
        return {};
    return QCoreApplication::translate("Catalog", type->name.toUtf8().constData());
}

// The fixture's pipes, cold first, then by inlet in the catalog's port order.
QList<const Pipe *> pipesOf(const Project &project, const PlacedFixture &fixture)
{
    const QList<PortSpec> &ports = project.catalog().fixture(fixture.type)->ports;
    const auto order = [&](const Pipe *pipe) {
        const auto port = std::ranges::find(ports, pipe->inlet.port, &PortSpec::name);
        return std::tuple(project.pipeLine(pipe->id), port - ports.begin());
    };
    QList<const Pipe *> pipes;
    for (const Pipe &pipe : project.pipes()) {
        if (pipe.inlet.id == fixture.id)
            pipes << &pipe;
    }
    std::ranges::sort(pipes, {}, order);
    return pipes;
}

QFont tableFont(bool header)
{
    QFont font = QGuiApplication::font();
    font.setPointSizeF(kTableFontPt);
    font.setBold(header);
    return font;
}

// The header's cells, then each row's.
QList<Cells> tableCells(const QList<FixtureRow> &rows)
{
    const QStringList header = fixtureTableHeader();
    QList<Cells> cells{ { header.at(0), header.at(1), header.at(2), header.at(3), header.at(4) } };
    for (const FixtureRow &row : rows)
        cells << Cells{ row.number, row.fixture, row.line, row.pipe, row.length };
    return cells;
}

// As tall as the tallest cell's wrapped text, with the padding.
qreal rowHeight(const Cells &cells, const QList<qreal> &widths, const QFontMetricsF &metrics,
                qreal unit)
{
    const qreal padding = kCellPaddingMm * unit;
    qreal text = metrics.height();
    for (int i = 0; i < kColumns; ++i) {
        const QRectF bounds(0, 0, widths[i] - 2 * padding, 1e6);
        text = std::max(text, metrics.boundingRect(bounds, kCellFlags, cells[i]).height());
    }
    return text + 2 * padding;
}
} // namespace

QList<qreal> FixtureTable::columnWidths(qreal width) const
{
    const qreal unit = m_device.logicalDpiX() / kMmPerInch;
    const QList<Cells> cells = tableCells(m_rows);
    // No., Line and Length hold their widest text: a single word can't wrap.
    QList<qreal> widths(kColumns, 0);
    qreal shared = width;
    for (const int column : { 0, 2, 4 }) {
        qreal text = 0;
        for (qsizetype i = 0; i < cells.size(); ++i) {
            const QFontMetricsF metrics(tableFont(i == 0), &m_device);
            text = std::max(text, metrics.horizontalAdvance(cells.at(i)[column]));
        }
        // Rounded up, so that "8,0 м" never wraps at its space.
        widths[column] = std::ceil(text) + 2 * kCellPaddingMm * unit;
        shared -= widths[column];
    }
    widths[1] = widths[3] = shared / 2;
    return widths;
}

QList<FixtureRow> fixtureRows(const Project &project)
{
    QList<FixtureRow> rows;
    const QStringList ids = fixturesLeftToRight(project);
    for (qsizetype i = 0; i < ids.size(); ++i) {
        const PlacedFixture &fixture = *project.fixture(ids.at(i));
        const QString number = QString::number(i + 1);
        const QString name = objectName(project.catalog(), objectLabel(project, fixture.id));
        const QList<const Pipe *> pipes = pipesOf(project, fixture);
        if (pipes.isEmpty())
            rows << FixtureRow{ number, name, u"—"_s, u"—"_s, u"—"_s };
        for (const Pipe *pipe : pipes) {
            const bool first = pipe == pipes.first();
            rows << FixtureRow{ first ? number : QString(), first ? name : QString(),
                                project.pipeLine(pipe->id) == Line::Cold ? CabinetPrint::tr("Cold")
                                                                         : CabinetPrint::tr("Hot"),
                                pipeSystemName(project.catalog(), pipe->system),
                                CabinetPrint::tr("%1 m").arg(oneDecimal(pipe->length)) };
        }
    }
    return rows;
}

QStringList fixtureTableHeader()
{
    return { CabinetPrint::tr("No."), CabinetPrint::tr("Fixture"), CabinetPrint::tr("Line"),
             CabinetPrint::tr("Pipe"), CabinetPrint::tr("Length") };
}

QStringList titleBlockLines(const QString &projectName, QDate date)
{
    return { projectName, languageLocale(currentLanguage()).toString(date, QLocale::ShortFormat) };
}

QSizeF titleBlockSize(const QStringList &lines)
{
    return { kBlockWidthMm, static_cast<qreal>(lines.size()) * kLineHeightMm + kBlockPaddingMm };
}

void paintTitleBlock(QPainter &painter, const QRectF &frame, const QStringList &lines, qreal unit)
{
    painter.save();
    painter.setPen(QPen(Qt::black, kFrameMm * unit));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(frame);

    QFont font = QGuiApplication::font();
    const qreal inner = kInnerPaddingMm * unit;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        font.setBold(i == 0);
        font.setPointSizeF(i == 0 ? 11 : 9);
        painter.setFont(font);
        const QRectF row(
                frame.left() + inner,
                frame.top() + (kBlockPaddingMm / 2 + static_cast<qreal>(i) * kLineHeightMm) * unit,
                frame.width() - 2 * inner, kLineHeightMm * unit);
        // The device's own dpi sets the font size, so the metrics are the painter's.
        const QString text = QFontMetricsF(font, painter.device())
                                     .elidedText(lines.at(i), Qt::ElideRight, row.width());
        painter.drawText(row, Qt::AlignLeft | Qt::AlignVCenter, text);
    }
    painter.restore();
}

FixtureTable::FixtureTable(QList<FixtureRow> rows, const QPaintDevice &device)
    : m_rows(std::move(rows))
    , m_device(device)
{
}

qreal FixtureTable::height(qreal width) const
{
    if (m_rows.isEmpty())
        return 0;
    const qreal unit = m_device.logicalDpiX() / kMmPerInch;
    const QList<qreal> widths = columnWidths(width);
    const QList<Cells> cells = tableCells(m_rows);
    qreal height = 0;
    for (qsizetype i = 0; i < cells.size(); ++i) {
        const QFontMetricsF metrics(tableFont(i == 0), &m_device);
        height += rowHeight(cells.at(i), widths, metrics, unit);
    }
    return height;
}

void FixtureTable::paint(QPainter &painter, const QRectF &rect) const
{
    if (m_rows.isEmpty())
        return;
    const qreal unit = m_device.logicalDpiX() / kMmPerInch;
    const qreal padding = kCellPaddingMm * unit;
    const QList<qreal> widths = columnWidths(rect.width());
    const QList<Cells> cells = tableCells(m_rows);

    painter.save();
    painter.setPen(QPen(Qt::black, kGridMm * unit));
    painter.setBrush(Qt::NoBrush);
    qreal top = rect.top();
    for (qsizetype i = 0; i < cells.size(); ++i) {
        const QFont font = tableFont(i == 0);
        painter.setFont(font);
        const qreal height = rowHeight(cells.at(i), widths, QFontMetricsF(font, &m_device), unit);
        qreal left = rect.left();
        for (int column = 0; column < kColumns; ++column) {
            const QRectF cell(left, top, widths[column], height);
            painter.drawRect(cell);
            painter.drawText(cell.adjusted(padding, padding, -padding, -padding), kCellFlags,
                             cells.at(i)[column]);
            left += widths[column];
        }
        top += height;
    }
    painter.restore();
}
