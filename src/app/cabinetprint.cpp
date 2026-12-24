// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/cabinetprint.h"

#include "app/language.h"
#include "app/objectlabel.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "core/catalog.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QSaveFile>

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
constexpr qreal kMarginMm = 15;
constexpr qreal kGapMm = 5;
constexpr qreal kPictureMarginMm = 20; // scene units are mm
constexpr int kPdfDpi = 300;
constexpr int kPngDpi = 200;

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

QSizeF printableMm(QPageLayout::Orientation orientation)
{
    const QSizeF page = QPageSize(QPageSize::A4).size(QPageSize::Millimeter);
    const QSizeF size = orientation == QPageLayout::Portrait ? page : page.transposed();
    return size - QSizeF(2 * kMarginMm, 2 * kMarginMm);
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

QString titleBlockText(const QString &line, const QFontMetricsF &metrics, qreal width)
{
    return metrics.elidedText(line, Qt::ElideMiddle, width);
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
        const QString text
                = titleBlockText(lines.at(i), QFontMetricsF(font, painter.device()), row.width());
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

PageLayout layoutPage(QSizeF printable, QSizeF picture, qreal tableHeight, QSizeF titleBlock,
                      qreal gap)
{
    const qreal band = std::max(tableHeight, titleBlock.height());
    const qreal scale = std::min(printable.width() / picture.width(),
                                 (printable.height() - band - gap) / picture.height());
    const QSizeF size = picture * scale;

    PageLayout layout;
    layout.picture = QRectF(QPointF((printable.width() - size.width()) / 2, 0), size);
    if (tableHeight > 0)
        layout.table = QRectF(0, printable.height() - band,
                              printable.width() - titleBlock.width() - gap, tableHeight);
    layout.titleBlock = QRectF(QPointF(printable.width() - titleBlock.width(),
                                       printable.height() - titleBlock.height()),
                               titleBlock);
    return layout;
}

QString writeA4Pdf(const QString &path, QPageLayout::Orientation orientation,
                   const PagePainter &paint)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    QPdfWriter writer(&file);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), orientation,
                                     QMarginsF(kMarginMm, kMarginMm, kMarginMm, kMarginMm),
                                     QPageLayout::Millimeter));
    writer.setResolution(kPdfDpi);
    QPainter painter;
    if (!painter.begin(&writer))
        return file.error() != QFileDevice::NoError
                ? file.errorString()
                : CabinetPrint::tr("the page couldn't be drawn");
    paint(painter, QRectF(QPointF(0, 0), writer.pageLayout().paintRectPixels(kPdfDpi).size()));
    painter.end();
    if (!file.commit())
        return file.errorString();
    return {};
}

QString writeA4Png(const QString &path, QPageLayout::Orientation orientation,
                   const PagePainter &paint)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    const QSizeF page = QPageSize(QPageSize::A4).size(QPageSize::Millimeter);
    const QSize portrait(qRound(page.width() / kMmPerInch * kPngDpi),
                         qRound(page.height() / kMmPerInch * kPngDpi));
    QImage image(orientation == QPageLayout::Portrait ? portrait : portrait.transposed(),
                 QImage::Format_RGB32);
    image.fill(Qt::white);
    const int dotsPerMeter = qRound(kPngDpi / kMmPerInch * 1000);
    image.setDotsPerMeterX(dotsPerMeter);
    image.setDotsPerMeterY(dotsPerMeter);
    const int margin = qRound(kMarginMm / kMmPerInch * kPngDpi);
    QPainter painter(&image);
    paint(painter, QRectF(image.rect()).adjusted(margin, margin, -margin, -margin));
    painter.end();
    if (!image.save(&file, "PNG"))
        return file.error() != QFileDevice::NoError
                ? file.errorString()
                : CabinetPrint::tr("the image couldn't be written");
    if (!file.commit())
        return file.errorString();
    return {};
}

qreal a4FitScale(QSizeF printable)
{
    const QSizeF a4 = printableMm(printable.width() > printable.height() ? QPageLayout::Landscape
                                                                         : QPageLayout::Portrait);
    return std::min(printable.width() / a4.width(), printable.height() / a4.height());
}

CabinetPrint::CabinetPrint(Project &project, QString projectName, QDate date)
    : m_project(project)
    , m_editor(project, m_undoStack)
    , m_simulation(project)
    , m_scene(project, m_editor, m_simulation, nullptr, SceneLook::Print)
    , m_projectName(std::move(projectName))
    , m_date(date)
{
}

const EditorScene &CabinetPrint::scene() const
{
    return m_scene;
}

QRectF CabinetPrint::pictureRect() const
{
    // The board's item reaches past boardRect() with its floor's overhang.
    QRectF bounds = m_scene.boardRect();
    for (const QGraphicsItem *item : m_scene.items()) {
        if (item->isVisible() && !dynamic_cast<const BoardItem *>(item))
            bounds = bounds.united(item->sceneBoundingRect());
    }
    return bounds.adjusted(-kPictureMarginMm, -kPictureMarginMm, kPictureMarginMm,
                           kPictureMarginMm);
}

QPageLayout::Orientation CabinetPrint::orientation() const
{
    QImage device(1, 1, QImage::Format_RGB32);
    const int dotsPerMeter = qRound(kPdfDpi / kMmPerInch * 1000);
    device.setDotsPerMeterX(dotsPerMeter);
    device.setDotsPerMeterY(dotsPerMeter);
    const qreal unit = device.logicalDpiX() / kMmPerInch;
    const auto pictureWidth = [&](QPageLayout::Orientation orientation) {
        return layout(device, QRectF(QPointF(0, 0), printableMm(orientation) * unit))
                .picture.width();
    };
    return pictureWidth(QPageLayout::Landscape) > pictureWidth(QPageLayout::Portrait)
            ? QPageLayout::Landscape
            : QPageLayout::Portrait;
}

PageLayout CabinetPrint::layout(const QPaintDevice &device, const QRectF &printable) const
{
    const qreal unit = device.logicalDpiX() / kMmPerInch; // device units per mm
    const QSizeF block = titleBlockSize(titleBlockLines(m_projectName, m_date)) * unit;
    const qreal gap = kGapMm * unit;
    const FixtureTable table(fixtureRows(m_project), device);
    PageLayout layout
            = layoutPage(printable.size(), pictureRect().size(),
                         table.height(printable.width() - block.width() - gap), block, gap);
    layout.picture.translate(printable.topLeft());
    layout.table.translate(printable.topLeft());
    layout.titleBlock.translate(printable.topLeft());
    return layout;
}

void CabinetPrint::paint(QPainter &painter, const QRectF &printable)
{
    const QPaintDevice &device = *painter.device();
    const PageLayout page = layout(device, printable);
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                           | QPainter::SmoothPixmapTransform);
    m_scene.render(&painter, page.picture, pictureRect(), Qt::KeepAspectRatio);
    FixtureTable(fixtureRows(m_project), device).paint(painter, page.table);
    paintTitleBlock(painter, page.titleBlock, titleBlockLines(m_projectName, m_date),
                    device.logicalDpiX() / kMmPerInch);
    painter.restore();
}

void CabinetPrint::paintFitted(QPainter &painter, const QRectF &printable)
{
    // Laid out as A4 and scaled, so that the table and the picture stay in proportion on any paper.
    const qreal unit = painter.device()->logicalDpiX() / kMmPerInch;
    const QSizeF paper = printable.size() / unit;
    const QSizeF a4 = printableMm(paper.width() > paper.height() ? QPageLayout::Landscape
                                                                 : QPageLayout::Portrait);
    const qreal scale = a4FitScale(paper);
    const QSizeF margin = (paper - a4 * scale) / 2;
    painter.save();
    painter.translate(printable.topLeft() + QPointF(margin.width(), margin.height()) * unit);
    painter.scale(scale, scale);
    paint(painter, QRectF(QPointF(0, 0), a4 * unit));
    painter.restore();
}

QString CabinetPrint::writePdf(const QString &path)
{
    return writeA4Pdf(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}

QString CabinetPrint::writePng(const QString &path)
{
    return writeA4Png(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}

bool CabinetPrint::print(QPrinter &printer)
{
    QPainter painter;
    if (!painter.begin(&printer))
        return false;
    paintFitted(painter,
                QRectF(QPointF(0, 0),
                       printer.pageLayout().paintRectPixels(printer.resolution()).size()));
    return painter.end();
}
