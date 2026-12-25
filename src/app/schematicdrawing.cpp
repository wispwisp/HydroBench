// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/schematicdrawing.h"

#include "app/schematictext.h"
#include "app/theme.h"

#include <QCoreApplication>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPolygonF>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
// All in mm.
constexpr qreal kTextMm = 2.5;
constexpr qreal kLetterMm = 1.7; // the "M" on a motorized valve's drive, the "PI" in a gauge
constexpr qreal kPipeMm = 0.5;   // the risers' stubs, the chains, the side branches, the feeds
constexpr qreal kRouteMm = 0.35; // the pipes to the fixtures
constexpr qreal kInkMm = 0.25;   // symbols and boxes
constexpr qreal kMarkPenMm = 0.35;
constexpr qreal kBarMm = 1; // a manifold section's bar
constexpr qreal kGapMm = 1;
constexpr qreal kStubMm = 5;        // a riser's stub, above its first row
constexpr qreal kRowMm = 10;        // the chain's pitch: a side part and its designation fit in it
constexpr qreal kSideRightMm = 7;   // a side part's right edge, left of the axis
constexpr qreal kTurnMm = 2;        // the feed from the axis to the first section, and on
constexpr qreal kOutletMm = 7;      // an outlet's drop under its bar, with its valve
constexpr qreal kOutletPitchMm = 8; // at least
constexpr qreal kColumnGapMm = 8;
constexpr qreal kLaneMm = 2.5;
constexpr qreal kBoxWidthMm = 14;
constexpr qreal kBoxHeightMm = 8;
constexpr qreal kInletMm = 1.5;   // an inlet's stub over its box
constexpr qreal kInletGapMm = 4;  // between a mixer's inlets
constexpr qreal kMinPitchMm = 20; // between the fixtures
constexpr qreal kMarkMm = 1;      // a mark's frame around its object
constexpr qreal kSignMm = 3;
constexpr qreal kUnlimited = 1e6;

// A valve's two triangles, tip to tip on the pipe: their half width and their height.
constexpr qreal kValveHalfWidth = 2;
constexpr qreal kValveHeight = 3;
constexpr qreal kDriveX = 4; // a motorized valve's drive circle, right of the axis
constexpr qreal kDriveRadius = 1.4;
constexpr qreal kReducerHalfBase = 2.2;

// Texts are measured on a fixed device, so the layout doesn't depend on the screen. A label's rect
// is a little larger than its text, which can come out slightly wider on another device.
constexpr int kReferenceDpi = 300;
constexpr qreal kSlackFactor = 1.03;
constexpr qreal kSlackMm = 0.3;

QString catalogName(const QString &name)
{
    return QCoreApplication::translate("Catalog", name.toUtf8().constData());
}

// heightMm high on a device with pixelsPerMm device units per mm and dpi dots per inch
QFont schematicFont(qreal heightMm, bool bold, qreal pixelsPerMm, int dpi)
{
    QFont font = QGuiApplication::font();
    font.setBold(bold);
    // Unhinted advances scale with the size, so text laid out at one size fits at another.
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setPointSizeF(heightMm * pixelsPerMm * 72 / dpi);
    return font;
}

// The width in mm a label's text is wrapped to, so that its rect, with the slack, fits maxWidth.
qreal wrapWidth(qreal maxWidth)
{
    return qMax(0.0, (maxWidth - kSlackMm) / kSlackFactor);
}

// The rect a label needs, in mm: its text wrapped on words to wrapWidth(maxWidth), plus the slack.
QSizeF labelSize(const QString &text, bool bold, qreal maxWidth = kUnlimited)
{
    static QImage reference = [] {
        QImage image(1, 1, QImage::Format_RGB32);
        const int dotsPerMeter = qRound(kReferenceDpi / 0.0254);
        image.setDotsPerMeterX(dotsPerMeter);
        image.setDotsPerMeterY(dotsPerMeter);
        return image;
    }();
    const qreal unit = kReferenceDpi / 25.4;
    const QFontMetricsF metrics(schematicFont(kTextMm, bold, unit, kReferenceDpi), &reference);
    const qreal width = wrapWidth(maxWidth) * unit;
    const QSizeF size
            = metrics.boundingRect(QRectF(0, 0, width, kUnlimited), Qt::TextWordWrap, text).size()
            / unit;
    return { size.width() * kSlackFactor + kSlackMm, size.height() * kSlackFactor };
}

qreal lineHeight()
{
    return qMax(labelSize(u"0"_s, false).height(), labelSize(u"0"_s, true).height());
}

// Outlets drop on even millimetres and inlets on odd ones, so that no pipe's drop runs along
// another's; the axes and the fixture row start on even ones.
qreal evenMm(qreal x)
{
    return 2 * std::round(x / 2);
}

qreal oddMm(qreal x)
{
    return 2 * std::floor(x / 2) + 1;
}

// A symbol's box on a vertical pipe; a manifold section's width comes from its outlets.
QSizeF symbolSize(Symbol symbol)
{
    switch (symbol) {
    case Symbol::None:
    case Symbol::BallValve:
    case Symbol::CheckValve:
        return { 2 * kValveHalfWidth, 2 * kValveHeight };
    case Symbol::MotorizedValve: // its drive on the right
        return { 2 * (kDriveX + kDriveRadius), 2 * kValveHeight };
    case Symbol::Strainer:
        return { 4.4, 6 };
    case Symbol::Meter:
    case Symbol::Gauge:
        return { 5, 5 };
    case Symbol::Spacer:
        return { 2, 5 };
    case Symbol::Reducer: // its drive on the right
    case Symbol::PistonReducer:
        return { 8.4, 6 };
    case Symbol::Arrestor:
        return { 2.4, 4.5 };
    case Symbol::Tee:
        return { 1.6, 1.6 };
    case Symbol::Plug:
        return { 0.8, 3.5 };
    case Symbol::Cap:
        return { 0.8, 4 };
    case Symbol::AirVent: // its box at the bottom, its arrow up
        return { 3, 5.5 };
    case Symbol::Manifold:
        return { 2 * kOutletPitchMm, kBarMm + kOutletMm };
    }
    return { 2 * kValveHalfWidth, 2 * kValveHeight };
}

// Where a side branch meets its host, as an x from the axis.
qreal branchEnd(Symbol host)
{
    if (host == Symbol::Tee)
        return 0; // under the dot
    if (host == Symbol::Reducer || host == Symbol::PistonReducer)
        return -kReducerHalfBase / 2; // the triangle's side at mid height
    return -symbolSize(host).width() / 2;
}

QRectF withPen(const QRectF &rect, qreal width)
{
    return rect.adjusted(-width / 2, -width / 2, width / 2, width / 2);
}

// The small warning sign above-right of a mark's frame, clear of side parts and of the row above.
QRectF signRect(const QRectF &mark)
{
    return { mark.topRight() - QPointF(0, kSignMm), QSizeF(kSignMm, kSignMm) };
}

QPointF endOf(const QList<std::pair<PortRef, QPointF>> &ends, const PortRef &port)
{
    const auto it = std::ranges::find(ends, port, &std::pair<PortRef, QPointF>::first);
    return it == ends.cend() ? QPointF() : it->second;
}

// A valve's two triangles, tip to tip at the origin on a vertical pipe.
QPolygonF upperTriangle(qreal halfWidth, qreal height)
{
    return { { -halfWidth, -height }, { halfWidth, -height }, { 0, 0 }, { -halfWidth, -height } };
}

QPolygonF lowerTriangle(qreal halfWidth, qreal height)
{
    return { { -halfWidth, height }, { halfWidth, height }, { 0, 0 }, { -halfWidth, height } };
}

// The symbol's lines and filled shapes, centred on its rect, pointing down the line or, reversed,
// up it: mirrored along the pipe rather than rotated, so that a reducer's drive stays on the right,
// clear of its side part's branch.
void addSymbol(QPainterPath &lines, QPainterPath &solid, const SchematicSymbol &symbol)
{
    QPainterPath outline, filled;
    const qreal w = symbol.rect.width() / 2;
    const qreal h = symbol.rect.height() / 2;
    const QPolygonF upper = upperTriangle(kValveHalfWidth, kValveHeight);
    const QPolygonF lower = lowerTriangle(kValveHalfWidth, kValveHeight);
    switch (symbol.symbol) {
    case Symbol::BallValve:
    case Symbol::MotorizedValve:
        outline.addPolygon(upper);
        outline.addPolygon(lower);
        filled.addEllipse(QPointF(0, 0), 0.6, 0.6);
        if (symbol.symbol == Symbol::MotorizedValve) {
            outline.moveTo(0, 0);
            outline.lineTo(kDriveX - kDriveRadius, 0);
            outline.addEllipse(QPointF(kDriveX, 0), kDriveRadius, kDriveRadius);
        }
        break;
    case Symbol::CheckValve: // the water leaves by the filled triangle
        outline.addPolygon(upper);
        outline.addPolygon(lower);
        filled.addPolygon(lower);
        break;
    case Symbol::Strainer:
        outline.addPolygon(QPolygonF{ { 0, -h }, { w, 0 }, { 0, h }, { -w, 0 }, { 0, -h } });
        for (const qreal x : { -w + 0.3, -0.45, 1.0 }) { // a dashed line across
            outline.moveTo(x, 0);
            outline.lineTo(x + 0.9, 0);
        }
        break;
    case Symbol::Meter: // an arrow the way it counts
        outline.addEllipse(QPointF(0, 0), w, h);
        outline.moveTo(0, -1.5);
        outline.lineTo(0, 0.6);
        filled.addPolygon(QPolygonF{ { -0.8, 0.5 }, { 0.8, 0.5 }, { 0, 1.8 }, { -0.8, 0.5 } });
        break;
    case Symbol::Spacer:
        outline.addRect(QRectF(-w, -h, 2 * w, 2 * h));
        outline.moveTo(0, -h);
        outline.lineTo(0, h);
        break;
    case Symbol::Reducer:
    case Symbol::PistonReducer: { // its apex toward the riser, its drive on the right
        outline.addPolygon(QPolygonF{ { 0, -kValveHeight },
                                      { kReducerHalfBase, kValveHeight },
                                      { -kReducerHalfBase, kValveHeight },
                                      { 0, -kValveHeight } });
        const qreal drive = w - 1.4;
        outline.moveTo(kReducerHalfBase / 2, 0);
        outline.lineTo(drive, 0);
        if (symbol.symbol == Symbol::PistonReducer) { // a cylinder, the piston across it
            outline.lineTo(drive + 0.7, 0);
            outline.addRect(QRectF(drive, -1.4, 1.4, 2.8));
            outline.moveTo(drive + 0.7, -1.4);
            outline.lineTo(drive + 0.7, 1.4);
        } else { // a diaphragm
            outline.moveTo(drive, -1.4);
            outline.lineTo(drive, 1.4);
            outline.arcTo(QRectF(drive - 1.4, -1.4, 2.8, 2.8), -90, 180);
        }
        break;
    }
    case Symbol::Gauge:
        outline.addEllipse(QPointF(0, 0), w, h);
        break;
    case Symbol::Arrestor:
        outline.addRoundedRect(QRectF(-w, -h, 2 * w, 2 * h), w, w);
        break;
    case Symbol::Tee:
        filled.addEllipse(QPointF(0, 0), w, h);
        break;
    case Symbol::Plug:
    case Symbol::Cap:
        filled.addRect(QRectF(-w, -h, 2 * w, 2 * h));
        break;
    case Symbol::AirVent:
        outline.addRect(QRectF(-w, h - 2 * w, 2 * w, 2 * w));
        outline.moveTo(0, h - 2 * w);
        outline.lineTo(0, -h + 0.9);
        filled.addPolygon(
                QPolygonF{ { -0.7, -h + 0.9 }, { 0.7, -h + 0.9 }, { 0, -h }, { -0.7, -h + 0.9 } });
        break;
    case Symbol::Manifold: // the bar; its outlets are drawn on their own
        filled.addRect(QRectF(-w, -h, 2 * w, kBarMm));
        break;
    case Symbol::None:
        outline.addRect(QRectF(-w, -h, 2 * w, 2 * h));
        break;
    }
    QTransform transform
            = QTransform::fromTranslate(symbol.rect.center().x(), symbol.rect.center().y());
    if (symbol.reversed)
        transform.scale(1, -1);
    lines.addPath(transform.map(outline));
    solid.addPath(transform.map(filled));
}

// An outlet's drop from its bar to its end, with a small ball valve on it.
void addOutlet(QPainterPath &lines, QPainterPath &solid, QPointF end)
{
    constexpr qreal halfWidth = 1.2, height = 1.5;
    const QPointF valve = end - QPointF(0, kOutletMm / 2);
    lines.moveTo(end - QPointF(0, kOutletMm));
    lines.lineTo(valve - QPointF(0, height));
    lines.moveTo(valve + QPointF(0, height));
    lines.lineTo(end);
    lines.addPolygon(upperTriangle(halfWidth, height).translated(valve));
    lines.addPolygon(lowerTriangle(halfWidth, height).translated(valve));
    solid.addEllipse(valve, 0.4, 0.4);
}

// A line that starts where the last one ended continues its run: antialiased line ends drawn over
// each other show as dots.
void addLine(QPainterPath &path, const QLineF &line)
{
    if (path.elementCount() == 0 || path.currentPosition() != line.p1())
        path.moveTo(line.p1());
    path.lineTo(line.p2());
}

// A triangle with a "!", in the painter's round-capped pen.
void paintSign(QPainter &painter, const QRectF &sign)
{
    painter.drawPolygon(QPolygonF{ QPointF(sign.center().x(), sign.top()), sign.bottomRight(),
                                   sign.bottomLeft() });
    const qreal x = sign.center().x();
    painter.drawLine(QPointF(x, sign.top() + 0.4 * kSignMm),
                     QPointF(x, sign.top() + 0.65 * kSignMm));
    painter.drawPoint(QPointF(x, sign.top() + 0.82 * kSignMm));
}

// A pipe to a fixture: from its outlet's end down to its lane, across, and down into its inlet.
struct Run
{
    const Pipe *pipe = nullptr;
    QPointF outlet, inlet;
};

// How many drops the lanes of two runs cross when upper's lane is above lower's: upper's lane
// crosses lower's outlet drop, and lower's lane upper's inlet drop, where each passes between the
// lane's ends.
int crossings(const Run &upper, const Run &lower)
{
    const auto between = [](qreal x, const Run &run) {
        return x > qMin(run.outlet.x(), run.inlet.x()) && x < qMax(run.outlet.x(), run.inlet.x());
    };
    return int(between(lower.outlet.x(), upper)) + int(between(upper.inlet.x(), lower));
}
} // namespace

SchematicColors screenColors(const QPalette &palette)
{
    return { palette.color(QPalette::WindowText), Theme::coldWaterColor(), Theme::hotWaterColor(),
             Theme::warningColor() };
}

SchematicColors paperColors()
{
    return { Qt::black, Theme::coldWaterColor(), Theme::hotWaterColor(), QColor(0xc0, 0, 0) };
}

SchematicDrawing::SchematicDrawing(const Project &project, QList<SchematicWarning> warnings)
    : m_warnings(std::move(warnings))
{
    layOutLine(project, Line::Cold);
    const qreal coldRight = bounds({}).right();
    const Counts hot = counts();
    layOutLine(project, Line::Hot);
    const qreal hotAxis = 2 * std::ceil((coldRight + kColumnGapMm - bounds(hot).left()) / 2);
    moveBy(QPointF(hotAxis, 0), hot);
    layOutFixtures(project, bounds({}));
    markWarnings();

    // Move everything so that the drawing's bounds start at (0, 0), then take the size after the
    // move, so that every rect lies exactly inside it.
    moveBy(-bounds({}).topLeft(), {});
    const QRectF moved = bounds({});
    m_size = QSizeF(moved.right(), moved.bottom());
}

const QList<SchematicWarning> &SchematicDrawing::warnings() const
{
    return m_warnings;
}

QSizeF SchematicDrawing::size() const
{
    return m_size;
}

const QList<SchematicLabel> &SchematicDrawing::labels() const
{
    return m_labels;
}

const QList<SchematicSymbol> &SchematicDrawing::symbols() const
{
    return m_symbols;
}

const QHash<QString, QRectF> &SchematicDrawing::fixtures() const
{
    return m_fixtures;
}

const QList<SchematicRoute> &SchematicDrawing::routes() const
{
    return m_routes;
}

const QHash<QString, QRectF> &SchematicDrawing::marks() const
{
    return m_marks;
}

SchematicDrawing::Counts SchematicDrawing::counts() const
{
    return { m_labels.size(), m_symbols.size(), m_pipes.size(), m_outlets.size() };
}

QRectF SchematicDrawing::bounds(const Counts &from) const
{
    QRectF result;
    const auto take = [&result](const QRectF &rect) { result = result.united(rect); };
    for (qsizetype i = from.labels; i < m_labels.size(); ++i)
        take(m_labels[i].rect);
    for (qsizetype i = from.symbols; i < m_symbols.size(); ++i)
        take(withPen(m_symbols[i].rect, kInkMm));
    for (qsizetype i = from.pipes; i < m_pipes.size(); ++i) {
        const QLineF &line = m_pipes[i].second;
        take(withPen(QRectF(line.p1(), line.p2()).normalized(), kPipeMm));
    }
    for (const QRectF &box : m_fixtures)
        take(withPen(box, kInkMm));
    for (const auto &[port, inlet] : m_inlets)
        take(withPen(QRectF(inlet - QPointF(0, kInletMm), inlet), kInkMm));
    for (const SchematicRoute &route : m_routes) {
        for (const QPointF &point : route.points)
            take(withPen(QRectF(point, point), kRouteMm));
    }
    for (const QRectF &mark : m_marks) {
        take(withPen(mark, kMarkPenMm));
        take(withPen(signRect(mark), kMarkPenMm));
    }
    return result;
}

void SchematicDrawing::moveBy(QPointF offset, const Counts &from)
{
    for (qsizetype i = from.labels; i < m_labels.size(); ++i)
        m_labels[i].rect.translate(offset);
    for (qsizetype i = from.symbols; i < m_symbols.size(); ++i)
        m_symbols[i].rect.translate(offset);
    for (qsizetype i = from.pipes; i < m_pipes.size(); ++i)
        m_pipes[i].second.translate(offset);
    for (qsizetype i = from.outlets; i < m_outlets.size(); ++i)
        m_outlets[i].second += offset;
    for (QRectF &box : m_fixtures)
        box.translate(offset);
    for (auto &[port, inlet] : m_inlets)
        inlet += offset;
    for (SchematicRoute &route : m_routes) {
        for (QPointF &point : route.points)
            point += offset;
    }
    for (QRectF &mark : m_marks)
        mark.translate(offset);
}

void SchematicDrawing::addLabel(const QString &text, const QRectF &rect, bool bold,
                                const QString &object, Qt::Alignment alignment, qreal maxWidth)
{
    m_labels << SchematicLabel{ text, rect, bold, object };
    m_alignments << alignment;
    m_wrapWidths << wrapWidth(maxWidth);
}

qreal SchematicDrawing::addPartLabels(const Project &project, const QString &id, QPointF leftMiddle,
                                      bool stacked)
{
    const QString designation = project.designation(id);
    const QString name = partName(project, id);
    const QSizeF designationSize = labelSize(designation, true);
    const QSizeF nameSize = labelSize(name, false);
    QPointF designationAt(leftMiddle.x(), leftMiddle.y() - designationSize.height() / 2);
    QPointF nameAt(designationAt.x() + designationSize.width() + kGapMm,
                   leftMiddle.y() - nameSize.height() / 2);
    if (stacked) {
        designationAt.setY(leftMiddle.y() - (designationSize.height() + nameSize.height()) / 2);
        nameAt = designationAt + QPointF(0, designationSize.height());
    }
    addLabel(designation, QRectF(designationAt, designationSize), true, id);
    addLabel(name, QRectF(nameAt, nameSize), false, id);
    return qMax(designationAt.x() + designationSize.width(), nameAt.x() + nameSize.width());
}

void SchematicDrawing::layOutLine(const Project &project, Line line)
{
    const auto symbolOf = [&project](const PlacedPart &part) {
        return project.catalog().part(part.type)->symbol;
    };
    const QString riser = riserName(line);
    const QSizeF riserSize = labelSize(riser, false);
    addLabel(riser, QRectF(QPointF(-riserSize.width() / 2, 0), riserSize), false, riserId(line));
    const qreal pipeTop = riserSize.height() + kGapMm;
    const qreal chainTop = pipeTop + kStubMm;
    qreal pipeEnd = pipeTop; // where the pipe drawn so far ends on the axis

    // The chain: a row per part, the labels in a column right of the widest symbol and its mark.
    const QList<PlacedPart> &parts = project.lineParts(line);
    qreal labelX = 0;
    for (const PlacedPart &part : parts)
        labelX = qMax(labelX, symbolSize(symbolOf(part)).width() / 2);
    labelX += kMarkMm + kGapMm / 2;
    for (qsizetype row = 0; row < parts.size(); ++row) {
        const PlacedPart &part = parts[row];
        const qreal middle = chainTop + (static_cast<qreal>(row) + 0.5) * kRowMm;
        const Symbol symbol = symbolOf(part);
        const QSizeF size = symbolSize(symbol);
        const QRectF rect(QPointF(-size.width() / 2, middle - size.height() / 2), size);
        m_symbols << SchematicSymbol{ part.id, symbol, rect, part.flipped };
        m_pipes << std::pair{ line, QLineF(0, pipeEnd, 0, rect.top()) };
        pipeEnd = rect.bottom();
        addPartLabels(project, part.id, QPointF(labelX, middle));

        // A side part hangs on a branch to the left, its designation under it.
        const PlacedPart *side = project.sidePart(part.id);
        if (!side)
            continue;
        const Symbol sideSymbol = symbolOf(*side);
        const QSizeF sideSize = symbolSize(sideSymbol);
        const QRectF sideRect(
                QPointF(-kSideRightMm - sideSize.width(), middle - sideSize.height() / 2),
                sideSize);
        m_symbols << SchematicSymbol{ side->id, sideSymbol, sideRect };
        m_pipes << std::pair{ line, QLineF(sideRect.right(), middle, branchEnd(symbol), middle) };
        const QString designation = project.designation(side->id);
        const QSizeF designationSize = labelSize(designation, true);
        addLabel(designation,
                 QRectF(QPointF(sideRect.center().x() - designationSize.width() / 2,
                                sideRect.bottom() + kGapMm / 4),
                        designationSize),
                 true, side->id);
    }

    const QList<PlacedPart> &sections = project.manifold(line);
    if (sections.isEmpty()) {
        if (parts.isEmpty())
            m_pipes << std::pair{ line, QLineF(0, pipeTop, 0, pipeTop + kStubMm) };
        return;
    }

    // The manifold: the feed turns right under the chain into the sections, each with its labels
    // stacked over its bar and its outlets spread under it; then the end, its labels on its right.
    // Stacked, they keep the manifold narrow enough for a portrait page.
    const qreal labelsMiddle = chainTop + static_cast<qreal>(parts.size()) * kRowMm + lineHeight();
    const qreal barTop = labelsMiddle + lineHeight() + 1.5 * kGapMm;
    const qreal barMiddle = barTop + kBarMm / 2;
    m_pipes << std::pair{ line, QLineF(0, pipeEnd, 0, barMiddle) }
            << std::pair{ line, QLineF(0, barMiddle, kTurnMm, barMiddle) };
    qreal x = kTurnMm;
    for (const PlacedPart &section : sections) {
        const PartType &type = *project.catalog().part(section.type);
        QStringList outlets;
        for (const PortSpec &port : type.ports) {
            if (port.name.startsWith(u"outlet-"_s))
                outlets << port.name;
        }
        const qreal labelsRight
                = addPartLabels(project, section.id, QPointF(x, labelsMiddle), true);
        const qreal width = qMax(static_cast<qreal>(outlets.size()) * kOutletPitchMm,
                                 labelsRight - x + kGapMm);
        const QRectF rect(x, barTop, width, kBarMm + kOutletMm);
        m_symbols << SchematicSymbol{ section.id, type.symbol, rect };
        // evenly spaced on even millimetres, about the bar's middle
        const qreal pitch = 2 * std::floor(width / static_cast<qreal>(outlets.size()) / 2);
        const qreal first
                = evenMm(rect.center().x() - static_cast<qreal>(outlets.size() - 1) * pitch / 2);
        for (qsizetype i = 0; i < outlets.size(); ++i) {
            m_outlets << std::pair{ PortRef{ section.id, outlets[i] },
                                    QPointF(first + static_cast<qreal>(i) * pitch, rect.bottom()) };
        }
        x = rect.right();
        if (&section != &sections.last()) {
            m_pipes << std::pair{ line, QLineF(x, barMiddle, x + kTurnMm, barMiddle) };
            x += kTurnMm;
        }
    }
    const PlacedPart *end = project.manifoldEnd(line);
    if (!end)
        return;
    m_pipes << std::pair{ line, QLineF(x, barMiddle, x + kTurnMm, barMiddle) };
    x += kTurnMm;
    const Symbol symbol = symbolOf(*end);
    const QSizeF size = symbolSize(symbol);
    // an air vent's box sits on the bar, its arrow above
    const qreal top = symbol == Symbol::AirVent ? barMiddle + size.width() / 2 - size.height()
                                                : barMiddle - size.height() / 2;
    const QRectF rect(QPointF(x, top), size);
    m_symbols << SchematicSymbol{ end->id, symbol, rect };
    addPartLabels(project, end->id, QPointF(rect.right() + kGapMm, barMiddle), true);
}

void SchematicDrawing::layOutFixtures(const Project &project, const QRectF &columns)
{
    const Catalog &catalog = project.catalog();
    const QStringList order = fixturesLeftToRight(project);
    QList<const FixtureType *> types;
    QStringList names;
    qreal pitch = kMinPitchMm; // wide enough for every name's longest word
    for (const QString &id : order) {
        types << catalog.fixture(project.fixture(id)->type);
        names << catalogName(types.last()->name);
        for (const QString &word : names.last().split(u' ', Qt::SkipEmptyParts))
            pitch = qMax(pitch, labelSize(word, false).width() + 2 * kGapMm);
    }
    pitch = 2 * std::ceil(pitch / 2);
    const qreal left = evenMm(columns.center().x() - static_cast<qreal>(order.size()) * pitch / 2);
    const qreal lanesTop = columns.bottom() + 2 * kGapMm;
    const qsizetype lanes = project.pipes().size();
    // under the last lane, room for a mark's sign over its box's frame
    const qreal top = lanesTop + static_cast<qreal>(qMax<qsizetype>(lanes - 1, 0)) * kLaneMm
            + kSignMm + kMarkMm + 2 * kGapMm;
    for (qsizetype i = 0; i < order.size(); ++i) {
        const QString &id = order[i];
        const qreal centre = oddMm(left + (static_cast<qreal>(i) + 0.5) * pitch);
        const QRectF box(centre - kBoxWidthMm / 2, top, kBoxWidthMm, kBoxHeightMm);
        m_fixtures.insert(id, box);
        const QString number = QString::number(i + 1);
        const QSizeF numberSize = labelSize(number, true);
        addLabel(number,
                 QRectF(box.center() - QPointF(numberSize.width(), numberSize.height()) / 2,
                        numberSize),
                 true, id);
        const qreal wrap = pitch - 2 * kGapMm;
        const QSizeF nameSize = labelSize(names[i], false, wrap);
        addLabel(names[i],
                 QRectF(QPointF(centre - nameSize.width() / 2, box.bottom() + kMarkMm + kGapMm / 2),
                        nameSize),
                 false, id, Qt::AlignHCenter, wrap);
        // a mixer's hot inlet left of its cold one, as its catalog ports are
        const QList<PortSpec> &ports = types[i]->ports;
        for (qsizetype p = 0; p < ports.size(); ++p) {
            const qreal x = centre
                    + (static_cast<qreal>(p) - static_cast<qreal>(ports.size() - 1) / 2)
                            * kInletGapMm;
            m_inlets << std::pair{ PortRef{ id, ports[p].name }, QPointF(x, top) };
        }
    }

    QList<Run> runs;
    for (const Pipe &pipe : project.pipes())
        runs << Run{ &pipe, endOf(m_outlets, pipe.outlet), endOf(m_inlets, pipe.inlet) };
    // The lanes top to bottom. The pipes running right cross none of each other's drops with the
    // rightmost outlet on top, and those running left with the leftmost; then neighbours swap while
    // that crosses fewer drops.
    std::ranges::sort(runs, {}, [](const Run &run) {
        const bool right = run.inlet.x() > run.outlet.x();
        return std::pair{ !right, right ? -run.outlet.x() : run.outlet.x() };
    });
    for (bool swapped = true; swapped;) {
        swapped = false;
        for (qsizetype i = 0; i + 1 < runs.size(); ++i) {
            if (crossings(runs[i], runs[i + 1]) > crossings(runs[i + 1], runs[i])) {
                std::swap(runs[i], runs[i + 1]);
                swapped = true;
            }
        }
    }
    for (qsizetype i = 0; i < runs.size(); ++i) {
        const Run &run = runs[i];
        const qreal lane = lanesTop + static_cast<qreal>(i) * kLaneMm;
        m_routes << SchematicRoute{ run.pipe->id,
                                    project.pipeLine(run.pipe->id),
                                    { run.outlet, QPointF(run.outlet.x(), lane),
                                      QPointF(run.inlet.x(), lane), run.inlet } };
    }
}

void SchematicDrawing::markWarnings()
{
    const auto objectRect = [this](const QString &object) -> std::optional<QRectF> {
        const auto symbol = std::ranges::find(m_symbols, object, &SchematicSymbol::object);
        if (symbol != m_symbols.cend())
            return symbol->rect;
        if (m_fixtures.contains(object))
            return m_fixtures.value(object);
        const auto label = std::ranges::find(m_labels, object, &SchematicLabel::object);
        if (label != m_labels.cend()) // a riser's name
            return label->rect;
        return std::nullopt;
    };
    for (const SchematicWarning &warning : std::as_const(m_warnings)) {
        if (const std::optional<QRectF> rect = objectRect(warning.object))
            m_marks.insert(warning.object, rect->adjusted(-kMarkMm, -kMarkMm, kMarkMm, kMarkMm));
    }
}

void SchematicDrawing::paint(QPainter &painter, const QRectF &target,
                             const SchematicColors &colors) const
{
    const qreal scale = qMin(target.width() / m_size.width(), target.height() / m_size.height());
    if (!(scale > 0))
        return;
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    painter.translate(target.left() + (target.width() - m_size.width() * scale) / 2, target.top());

    // The shapes in mm: the pipes in their lines' colours, each line's in one flat-capped path.
    painter.save();
    painter.scale(scale, scale);
    painter.setBrush(Qt::NoBrush);
    for (const Line line : { Line::Cold, Line::Hot }) {
        const QColor &colour = line == Line::Cold ? colors.cold : colors.hot;
        QPainterPath pipes, routes;
        for (const auto &[pipeLine, stretch] : m_pipes) {
            if (pipeLine == line)
                addLine(pipes, stretch);
        }
        painter.setPen(QPen(colour, kPipeMm, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        painter.drawPath(pipes);
        for (const SchematicRoute &route : m_routes) {
            if (route.line != line)
                continue;
            routes.moveTo(route.points.first());
            for (qsizetype i = 1; i < route.points.size(); ++i)
                routes.lineTo(route.points[i]);
        }
        painter.setPen(QPen(colour, kRouteMm, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        painter.drawPath(routes);
    }

    // The symbols, the outlets and the fixtures in ink, round-joined so that no corner reaches
    // past the pen around its rect.
    QPainterPath lines, solid;
    solid.setFillRule(Qt::WindingFill);
    for (const SchematicSymbol &symbol : m_symbols)
        addSymbol(lines, solid, symbol);
    for (const auto &[port, end] : m_outlets)
        addOutlet(lines, solid, end);
    for (const QRectF &box : m_fixtures)
        lines.addRect(box);
    for (const auto &[port, inlet] : m_inlets) {
        lines.moveTo(inlet - QPointF(0, kInletMm));
        lines.lineTo(inlet);
    }
    painter.setPen(QPen(colors.ink, kInkMm, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
    painter.drawPath(lines);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colors.ink);
    painter.drawPath(solid);

    painter.setPen(QPen(colors.warning, kMarkPenMm, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    for (const QRectF &mark : m_marks) {
        painter.drawRect(mark);
        paintSign(painter, signRect(mark));
    }

    // The texts in the reference device's units, in the font and at the width they were measured
    // with: under the scaling, glyphs are drawn linearly scaled, so each label keeps its lines. A
    // font at the device's own size would round to whole pixels and could wrap differently.
    const qreal unit = kReferenceDpi / 25.4;
    const int dpi = painter.device()->logicalDpiY();
    painter.scale(1 / unit, 1 / unit);
    painter.setPen(colors.ink);
    for (qsizetype i = 0; i < m_labels.size(); ++i) {
        const SchematicLabel &label = m_labels[i];
        painter.setFont(schematicFont(kTextMm, label.bold, unit, dpi));
        const qreal width = m_wrapWidths[i];
        const qreal left = m_alignments[i].testFlag(Qt::AlignHCenter)
                ? label.rect.center().x() - width / 2
                : label.rect.left();
        painter.drawText(QRectF(left * unit, label.rect.top() * unit, width * unit,
                                label.rect.height() * unit),
                         static_cast<int>((m_alignments[i] | Qt::AlignTop).toInt())
                                 | Qt::TextWordWrap,
                         label.text);
    }
    // The symbols' letters after the labels, which keeps the labels' runs together.
    painter.setFont(schematicFont(kLetterMm, false, unit, dpi));
    for (const SchematicSymbol &symbol : m_symbols) {
        QPointF centre = symbol.rect.center();
        QString letters;
        if (symbol.symbol == Symbol::MotorizedValve) {
            centre += QPointF(kDriveX, 0);
            letters = u"M"_s;
        } else if (symbol.symbol == Symbol::Gauge) {
            letters = u"PI"_s;
        } else {
            continue;
        }
        const QRectF box(centre - QPointF(2.5, 2.5), QSizeF(5, 5));
        painter.drawText(QRectF(box.topLeft() * unit, box.size() * unit), Qt::AlignCenter, letters);
    }
    painter.restore();
    painter.restore();
}
