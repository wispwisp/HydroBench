// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/schematicprint.h"

#include "app/cabinetprint.h"
#include "app/schematictext.h"
#include "core/project.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QPageSize>
#include <QPainter>

#include <cmath>

namespace {
constexpr qreal kMmPerInch = 25.4;
constexpr qreal kMarginMm = 15;
constexpr qreal kWarningGapMm = 3;
constexpr qreal kGapMm = 5;
constexpr qreal kWarningFontPt = 9;
constexpr int kWarningFlags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;

QFont warningFont()
{
    QFont font = QGuiApplication::font();
    font.setPointSizeF(kWarningFontPt);
    return font;
}

QStringList textsOf(const Project &project, const QList<SchematicWarning> &warnings)
{
    QStringList texts;
    for (const SchematicWarning &warning : warnings)
        texts << warningText(project, warning);
    if (texts.isEmpty())
        texts << noWarningsText();
    return texts;
}
} // namespace

SchematicPrint::SchematicPrint(const Project &project, const QString &projectName, QDate date)
    : m_drawing(project, schematicWarnings(project))
    , m_warningLines(textsOf(project, m_drawing.warnings()))
    , m_titleLines(titleBlockLines(projectName, date))
{
}

const SchematicDrawing &SchematicPrint::drawing() const
{
    return m_drawing;
}

QStringList SchematicPrint::warningLines() const
{
    return m_warningLines;
}

SchematicPrint::Layout SchematicPrint::layout(const QPaintDevice &device,
                                              const QRectF &printable) const
{
    const qreal unit = device.logicalDpiX() / kMmPerInch; // device units per mm
    const QFontMetricsF metrics(warningFont(), &device);
    const qreal textHeight
            = std::ceil(metrics.boundingRect(QRectF(0, 0, printable.width(), 1e6), kWarningFlags,
                                             m_warningLines.join(u'\n'))
                                .height());

    Layout layout;
    layout.warnings = QRectF(printable.topLeft(), QSizeF(printable.width(), textHeight));
    const QRectF rest = printable.adjusted(0, textHeight + kWarningGapMm * unit, 0, 0);
    const QSizeF trueSize = m_drawing.size() * unit;
    const PageLayout page = layoutPage(rest.size(), trueSize, 0,
                                       titleBlockSize(m_titleLines) * unit, kGapMm * unit);
    layout.drawing = page.picture.translated(rest.topLeft());
    // A small schematic keeps its true size: shrink the target, keeping its top and centre.
    if (layout.drawing.width() > trueSize.width()) {
        layout.drawing = QRectF(
                QPointF(layout.drawing.center().x() - trueSize.width() / 2, layout.drawing.top()),
                trueSize);
    }
    layout.titleBlock = page.titleBlock.translated(rest.topLeft());
    return layout;
}

QPageLayout::Orientation SchematicPrint::orientation() const
{
    QImage device(1, 1, QImage::Format_RGB32);
    const int dotsPerMeter = qRound(300 / kMmPerInch * 1000);
    device.setDotsPerMeterX(dotsPerMeter);
    device.setDotsPerMeterY(dotsPerMeter);
    const qreal unit = device.logicalDpiX() / kMmPerInch;
    const auto drawingWidth = [&](QPageLayout::Orientation orientation) {
        QSizeF paper = QPageSize(QPageSize::A4).size(QPageSize::Millimeter);
        if (orientation == QPageLayout::Landscape)
            paper.transpose();
        paper -= QSizeF(2 * kMarginMm, 2 * kMarginMm);
        return layout(device, QRectF(QPointF(0, 0), paper * unit)).drawing.width();
    };
    return drawingWidth(QPageLayout::Landscape) > drawingWidth(QPageLayout::Portrait)
            ? QPageLayout::Landscape
            : QPageLayout::Portrait;
}

void SchematicPrint::paint(QPainter &painter, const QRectF &printable)
{
    const QPaintDevice &device = *painter.device();
    const Layout page = layout(device, printable);
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    painter.setPen(m_drawing.warnings().isEmpty() ? paperColors().ink : paperColors().warning);
    painter.setFont(warningFont());
    painter.drawText(page.warnings, kWarningFlags, m_warningLines.join(u'\n'));
    m_drawing.paint(painter, page.drawing, paperColors());
    paintTitleBlock(painter, page.titleBlock, m_titleLines, device.logicalDpiX() / kMmPerInch);
    painter.restore();
}

QString SchematicPrint::writePdf(const QString &path)
{
    return writeA4Pdf(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}

QString SchematicPrint::writePng(const QString &path)
{
    return writeA4Png(path, orientation(), [this](QPainter &painter, const QRectF &printable) {
        paint(painter, printable);
    });
}
