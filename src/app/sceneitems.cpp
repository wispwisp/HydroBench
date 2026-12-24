// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/sceneitems.h"

#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/simulation.h"

#include <QApplication>
#include <QFile>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPathStroker>
#include <QPolygonF>
#include <QRegularExpression>
#include <QSvgRenderer>

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

using namespace Qt::StringLiterals;

namespace {
constexpr qreal kSelectionWidth = 4;
constexpr int kRefusedAlpha = 170;
constexpr int kMaxHandle = 4;      // a manifold section has up to four outlets
constexpr qreal kButtonInset = 15; // mm, from the picture's right and bottom to the button's centre
constexpr qreal kButtonReach = 16; // mm, a fixture button takes clicks this far from its centre
constexpr qreal kButtonRadius = 13; // mm
constexpr qreal kPowerRadius = 6;   // mm, the power symbol's broken circle
constexpr qreal kPowerWidth = 2;    // mm

QString handleId(int handle)
{
    return handle == 0 ? u"handle"_s : u"handle-%1"_s.arg(handle);
}

QRectF pictureHandleBoundsOf(QSvgRenderer &renderer, int handle)
{
    const QString id = handleId(handle);
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}
constexpr int kRiserLabelPixelSize = 25;
constexpr qreal kRiserLabelGap = 6; // between a riser's edge and its label
constexpr qreal kRiserWidth = 6;
constexpr qreal kRiserClickWidth = 14;
constexpr qreal kGuideWidth = 3;
constexpr int kGuideAlpha = 110;
constexpr qreal kFloorWidth = 3;
constexpr qreal kHatchStep = 20;
constexpr qreal kHatchWidth = 1.5;
constexpr QColor kPrintedEdgeColor(0x40, 0x40, 0x40); // the printed board's edge
constexpr qreal kPrintedEdgeWidth = 2;
constexpr QColor kPrintedJointColor(0x80, 0x80, 0x80);
constexpr QColor kNoFitColor(0xE0, 0x40, 0x40); // a joint no fitting can make
constexpr qreal kBreakLength = 8;               // the gap in the middle of such a joint
constexpr qreal kNutAcross = 16;
constexpr qreal kNutAlong = 8;
constexpr qreal kNutOutlineWidth = 2;
constexpr int kWetAlpha = 140;   // a wet sensor's film
constexpr int kHaloAlpha = 90;   // around the alarm light
constexpr qreal kHaloScale = 2;  // the halo's radius, in the light's radii
constexpr qreal kDropOffset = 6; // mm, from the leak's point to the first drop's top
constexpr qreal kDropWidth = 4;  // mm
constexpr qreal kDropHeight = 6; // mm
constexpr int kPuddleAlpha = 160;
constexpr qreal kPuddleClickAbove = 12; // mm above the floor that a puddle takes clicks
constexpr qreal kPuddleClickBelow = 4;  // mm below it
// A selected pipe: a casing as wide as the routes' 9 mm pitch, so that it never touches a
// neighbour, around a core of the pipe's colour.
constexpr qreal kSelectedPipeWidth = 9;
constexpr qreal kArrowWidth = 1.5;
constexpr qreal kSelectedPipeCoreWidth = 3;
constexpr qreal kFlagEdge = 1.5;   // mm of a flag's red showing on each side of a selected casing
constexpr qreal kCapThickness = 4; // mm, a plugged pipe's cap along the route
constexpr qreal kCapAcross = 12;   // mm, under PipeItem::ClickWidth

QFont pixelFont(int pixelSize)
{
    QFont font = QApplication::font();
    font.setPixelSize(pixelSize);
    return font;
}

// Halfway from the colour to mid grey.
QColor towardMidTone(const QColor &color)
{
    constexpr int mid = 128;
    return { (color.red() + mid) / 2, (color.green() + mid) / 2, (color.blue() + mid) / 2 };
}

// Right-aligned a gap left of the riser on the axis, centred on the riser's height.
void placeRiserLabel(TextItem *label, qreal axis)
{
    const QRectF rect = label->boundingRect();
    label->setPos(axis - kRiserWidth / 2 - kRiserLabelGap - rect.width(),
                  (Board::RiserBottom - rect.height()) / 2);
}
} // namespace

TextItem::TextItem(int pixelSize, QGraphicsItem *parent)
    : QGraphicsItem(parent)
    , m_font(pixelFont(pixelSize))
{
}

void TextItem::setText(const QString &text)
{
    prepareGeometryChange();
    m_text = text;
}

QString TextItem::text() const
{
    return m_text;
}

void TextItem::setColor(const QColor &color)
{
    m_color = color;
    update();
}

QColor TextItem::color() const
{
    return m_color;
}

QRectF TextItem::boundingRect() const
{
    const QFontMetricsF metrics(m_font);
    return { 0, 0, metrics.horizontalAdvance(m_text), metrics.height() };
}

void TextItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setFont(m_font);
    painter->setPen(m_color.isValid() ? m_color : QApplication::palette().color(QPalette::Text));
    painter->drawText(boundingRect(), Qt::AlignLeft | Qt::AlignVCenter, m_text);
}

PartItem::PartItem(const QString &path, const QString &id)
    : m_path(path)
    , m_size(svgRenderer(path).viewBoxF().size())
    , m_designation(new TextItem(DesignationPixelSize, this))
{
    setData(IdKey, id);
}

const QString &PartItem::path() const
{
    return m_path;
}

void PartItem::setFlipped(bool flipped)
{
    if (flipped == m_flipped)
        return;
    m_flipped = flipped;
    m_image = {};
    update();
}

bool PartItem::isFlipped() const
{
    return m_flipped;
}

void PartItem::setSelectedLook(bool selected)
{
    m_selected = selected;
    update();
}

void PartItem::setPrinted(bool printed)
{
    m_designation->setColor(printed ? QColor(Qt::black) : QColor());
}

void PartItem::setRefused(bool refused)
{
    if (refused == m_refused)
        return;
    m_refused = refused;
    m_image = {};
    update();
}

bool PartItem::isRefused() const
{
    return m_refused;
}

void PartItem::setFlagged(bool flagged)
{
    if (flagged == m_flagged)
        return;
    m_flagged = flagged;
    update();
}

bool PartItem::isFlagged() const
{
    return m_flagged;
}

void PartItem::setDesignation(const QString &text, bool beside)
{
    m_designation->setText(text);
    const QSizeF label = m_designation->boundingRect().size();
    if (beside)
        m_designation->setPos(-DesignationGap - label.width(),
                              (m_size.height() - label.height()) / 2);
    else
        m_designation->setPos((m_size.width() - label.width()) / 2, -label.height());
}

const TextItem *PartItem::designationItem() const
{
    return m_designation;
}

QSvgRenderer &PartItem::renderer() const
{
    return m_renderer ? *m_renderer : svgRenderer(m_path);
}

// The handle's element in the picture, which has no transform of its own.
QRectF PartItem::pictureHandleBounds(int handle) const
{
    const QString id = handleId(handle);
    if (!renderer().elementExists(id))
        return {};
    return renderer().transformForElement(id).mapRect(renderer().boundsOnElement(id));
}

int PartItem::handleAt(QPointF itemPos) const
{
    for (int handle = 0; handle <= kMaxHandle; ++handle)
        if (handleTarget(handle).contains(itemPos))
            return handle;
    return -1;
}

QRectF PartItem::handleTarget(int handle) const
{
    QRectF bounds = pictureHandleBounds(handle);
    if (bounds.isEmpty())
        return {};
    if (m_flipped)
        bounds = QRectF(bounds.left(), m_size.height() - bounds.bottom(), bounds.width(),
                        bounds.height());
    QRectF target = bounds;
    target.setWidth(std::max(bounds.width(), HandleTarget));
    target.setHeight(std::max(bounds.height(), HandleTarget));
    target.moveCenter(bounds.center());
    return target.intersected(boundingRect());
}

void PartItem::setValveClosed(int handle, bool closed)
{
    if (closed == m_closed.contains(handle))
        return;
    if (closed)
        m_closed.insert(handle);
    else
        m_closed.remove(handle);
    rebuildRenderer();
}

bool PartItem::isValveClosed(int handle) const
{
    return m_closed.contains(handle);
}

void PartItem::setNeedle(double fraction)
{
    fraction = std::clamp(fraction, 0.0, 1.0);
    if (m_needle && *m_needle == fraction)
        return;
    m_needle = fraction;
    rebuildRenderer();
}

double PartItem::needle() const
{
    return m_needle.value_or(0);
}

void PartItem::setWet(bool wet)
{
    if (wet == m_wet)
        return;
    m_wet = wet;
    update();
}

bool PartItem::isWet() const
{
    return m_wet;
}

void PartItem::setAlarm(bool on)
{
    if (on == m_alarm)
        return;
    m_alarm = on;
    update();
}

bool PartItem::alarm() const
{
    return m_alarm;
}

void PartItem::setButton(std::optional<bool> on)
{
    if (on == m_button)
        return;
    m_button = on;
    update();
}

std::optional<bool> PartItem::button() const
{
    return m_button;
}

QRectF PartItem::buttonTarget() const
{
    if (!m_button)
        return {};
    return { m_size.width() - kButtonInset - kButtonReach,
             m_size.height() - kButtonInset - kButtonReach, 2 * kButtonReach, 2 * kButtonReach };
}

bool PartItem::buttonAt(QPointF itemPos) const
{
    return m_button && QLineF(itemPos, buttonTarget().center()).length() <= kButtonReach;
}

void PartItem::setReading(const QString &text, bool below)
{
    if (!m_reading) { // made on first use: every part would otherwise carry an empty text item
        if (text.isEmpty())
            return;
        m_reading = new TextItem(ReadingPixelSize, this);
        m_reading->setData(ReadingKey, true);
    }
    if (m_reading->text() == text && m_readingBelow == below)
        return;
    m_readingBelow = below;
    m_reading->setText(text);
    m_reading->setVisible(!text.isEmpty());
    const QSizeF label = m_reading->boundingRect().size();
    if (below)
        m_reading->setPos((m_size.width() - label.width()) / 2, m_size.height() + ReadingGap);
    else
        m_reading->setPos(m_size.width() + ReadingGap, (m_size.height() - label.height()) / 2);
}

const TextItem *PartItem::readingItem() const
{
    return m_reading;
}

// Our own renderer holds the picture with the closed handles and the needle set; with none of them
// set the shared one serves.
void PartItem::rebuildRenderer()
{
    QHash<QString, QString> transforms;
    for (const int handle : m_closed) {
        const QRectF bounds = pictureHandleBoundsOf(svgRenderer(m_path), handle);
        transforms[handleId(handle)] = QStringLiteral("rotate(90 %1 %2)")
                                               .arg(bounds.center().x())
                                               .arg(bounds.center().y());
    }
    if (m_needle && *m_needle > 0) {
        // The needle's own rotation is its zero; the full scale is 270 degrees on.
        static const QRegularExpression own(QStringLiteral(
                R"(id="needle"\s+transform="rotate\(([-\d.]+)\s+([-\d.]+)\s+([-\d.]+)\))"));
        QFile file(m_path);
        const QRegularExpressionMatch match = file.open(QIODevice::ReadOnly)
                ? own.match(QString::fromUtf8(file.readAll()))
                : QRegularExpressionMatch();
        if (match.hasMatch())
            transforms[u"needle"_s] = QStringLiteral("rotate(%1 %2 %3)")
                                              .arg(match.captured(1).toDouble() + 270 * *m_needle)
                                              .arg(match.captured(2), match.captured(3));
    }
    m_renderer = transforms.isEmpty()
            ? nullptr
            : std::make_unique<QSvgRenderer>(svgWithTransforms(m_path, transforms));
    m_image = {};
    update();
}

QRectF PartItem::boundingRect() const
{
    return { QPointF(0, 0), m_size };
}

// The view only scales and translates, so the picture's device rect is axis-aligned.
void PartItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    const qreal ratio = painter->device()->devicePixelRatio();
    const QRectF device = painter->worldTransform().mapRect(boundingRect());
    const QSize pixels = (device.size() * ratio).toSize();
    if (pixels.isEmpty())
        return;
    if (m_image.size() != pixels || m_image.devicePixelRatio() != ratio) {
        QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter imagePainter(&image);
        renderer().render(&imagePainter, QRectF(image.rect()));
        if (m_refused) { // over the picture only, not the transparent rest of the rect
            QColor tint = Theme::refusedColor();
            tint.setAlpha(kRefusedAlpha);
            imagePainter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
            imagePainter.fillRect(image.rect(), tint);
        }
        imagePainter.end();
        m_image = m_flipped ? image.flipped(Qt::Vertical) : image;
        m_image.setDevicePixelRatio(ratio);
    }
    // On the device pixel grid, so the image is copied pixel for pixel instead of resampled.
    painter->save();
    painter->resetTransform();
    painter->drawImage(QPointF(std::round(device.left() * ratio), std::round(device.top() * ratio))
                               / ratio,
                       m_image);
    painter->restore();
    if (m_wet) {
        QColor film = Theme::coldWaterColor();
        film.setAlpha(kWetAlpha);
        const qreal half = m_size.height() / 2;
        painter->fillRect(QRectF(0, half, m_size.width(), half), film);
    }
    if (m_alarm) {
        const QRectF light = renderer()
                                     .transformForElement(u"light"_s)
                                     .mapRect(renderer().boundsOnElement(u"light"_s));
        QColor halo = kNoFitColor; // the alarm is the no-fit red, as leaks are
        halo.setAlpha(kHaloAlpha);
        const qreal radius = kHaloScale * light.width() / 2;
        painter->setPen(Qt::NoPen);
        painter->setBrush(halo);
        painter->drawEllipse(light.center(), radius, radius);
        painter->setBrush(kNoFitColor);
        painter->drawEllipse(light);
    }
    if (m_button) {
        const QPointF centre = buttonTarget().center();
        painter->setPen(Qt::NoPen);
        painter->setBrush(*m_button ? Theme::coldWaterColor() : QColor(u"#1e2226"_s));
        painter->drawEllipse(centre, kButtonRadius, kButtonRadius);
        // The power symbol: a circle broken at the top, and a bar down into the break.
        painter->setPen(QPen(Qt::white, kPowerWidth, Qt::SolidLine, Qt::RoundCap));
        painter->setBrush(Qt::NoBrush);
        const QPointF corner(kPowerRadius, kPowerRadius);
        painter->drawArc(QRectF(centre - corner, centre + corner), 120 * 16, 300 * 16);
        painter->drawLine(centre - QPointF(0, kPowerRadius + 2), centre - QPointF(0, 1));
    }
    // The selection goes over the flag.
    const qreal inset = kSelectionWidth / 2;
    painter->setBrush(Qt::NoBrush);
    if (m_flagged) {
        painter->setPen(QPen(kNoFitColor, kSelectionWidth));
        painter->drawRect(boundingRect().adjusted(inset, inset, -inset, -inset));
    }
    if (m_selected) {
        painter->setPen(QPen(QApplication::palette().color(QPalette::Highlight), kSelectionWidth));
        painter->drawRect(boundingRect().adjusted(inset, inset, -inset, -inset));
    }
}

BoardItem::BoardItem()
    : m_coldLabel(new TextItem(kRiserLabelPixelSize, this))
    , m_hotLabel(new TextItem(kRiserLabelPixelSize, this))
{
}

void BoardItem::setRiserLabels(const QString &cold, const QString &hot)
{
    m_coldLabel->setText(cold);
    m_hotLabel->setText(hot);
    placeRiserLabel(m_coldLabel, Board::ColdAxis);
    placeRiserLabel(m_hotLabel, Board::HotAxis);
}

void BoardItem::setPrinted(bool printed)
{
    m_printed = printed;
    for (TextItem *label : { m_coldLabel, m_hotLabel })
        label->setColor(printed ? QColor(Qt::black) : QColor());
    update();
}

void BoardItem::setEmptyLines(bool cold, bool hot)
{
    m_coldEmpty = cold;
    m_hotEmpty = hot;
    update();
}

void BoardItem::setTextGaps(const QList<QRectF> &gaps)
{
    m_textGaps = gaps;
    update();
}

bool BoardItem::onRiser(Line line, QPointF scenePos) const
{
    const qreal axis = line == Line::Cold ? Board::ColdAxis : Board::HotAxis;
    const TextItem *label = line == Line::Cold ? m_coldLabel : m_hotLabel;
    return QRectF(axis - kRiserClickWidth / 2, 0, kRiserClickWidth, Board::RiserBottom)
                   .contains(scenePos)
            || label->sceneBoundingRect().contains(scenePos);
}

void BoardItem::setSelectedRiser(std::optional<Line> line)
{
    m_selectedRiser = line;
    update();
}

std::optional<Line> BoardItem::selectedRiser() const
{
    return m_selectedRiser;
}

QRectF BoardItem::boundingRect() const
{
    return { Board::FloorLeft, 0, Board::FloorRight - Board::FloorLeft, Board::FloorBandBottom };
}

void BoardItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    const QPalette palette = QApplication::palette();
    const QRectF board(0, 0, Board::Width, Board::Height);
    if (m_printed) {
        painter->fillRect(board, Qt::white);
        // A text that sticks out past the board must not have the edge running through it.
        QPainterPath clear;
        clear.addRect(boundingRect().adjusted(-kPrintedEdgeWidth, -kPrintedEdgeWidth,
                                              kPrintedEdgeWidth, kPrintedEdgeWidth));
        for (const QRectF &gap : std::as_const(m_textGaps)) {
            QPainterPath hole;
            hole.addRect(gap);
            clear = clear.subtracted(hole); // one at a time: overlapping holes stay holes
        }
        painter->save();
        painter->setClipPath(clear, Qt::IntersectClip);
        painter->setPen(QPen(kPrintedEdgeColor, kPrintedEdgeWidth));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(board);
        painter->restore();
    } else {
        painter->fillRect(board, towardMidTone(palette.color(QPalette::Base)));
    }

    for (const auto &[line, axis, color, empty] :
         { std::tuple{ Line::Cold, Board::ColdAxis, Theme::coldWaterColor(), m_coldEmpty },
           std::tuple{ Line::Hot, Board::HotAxis, Theme::hotWaterColor(), m_hotEmpty } }) {
        const bool selected = m_selectedRiser == line; // it looks as a selected pipe does
        if (selected) {
            painter->setPen(QPen(palette.color(QPalette::Text), kSelectedPipeWidth, Qt::SolidLine,
                                 Qt::FlatCap));
            painter->drawLine(QPointF(axis, 0), QPointF(axis, Board::RiserBottom));
        }
        painter->setPen(QPen(color, selected ? kSelectedPipeCoreWidth : kRiserWidth, Qt::SolidLine,
                             Qt::FlatCap));
        painter->drawLine(QPointF(axis, 0), QPointF(axis, Board::RiserBottom));
        if (empty && !m_printed) {
            QColor faint = color;
            faint.setAlpha(kGuideAlpha);
            QPen guide(faint, kGuideWidth, Qt::CustomDashLine, Qt::FlatCap);
            guide.setDashPattern({ 6, 4 }); // in pen widths
            painter->setPen(guide);
            painter->drawLine(QPointF(axis, Board::RiserBottom), QPointF(axis, Board::BottomLimit));
        }
    }

    const QColor ink = m_printed ? QColor(Qt::black) : palette.color(QPalette::Text);
    painter->setPen(QPen(ink, kHatchWidth));
    for (qreal x = Board::FloorLeft + kHatchStep; x < Board::FloorRight; x += kHatchStep)
        painter->drawLine(QPointF(x, Board::FloorY),
                          QPointF(x - HatchDepth, Board::FloorY + HatchDepth));
    painter->setPen(QPen(ink, kFloorWidth, Qt::SolidLine, Qt::FlatCap));
    painter->drawLine(QPointF(Board::FloorLeft, Board::FloorY),
                      QPointF(Board::FloorRight, Board::FloorY));
}

JointItem::JointItem(const QString &key)
{
    setData(PartItem::IdKey, key);
}

void JointItem::setJoint(QPointF from, QPointF to, bool drop, bool fits, bool comesApart)
{
    prepareGeometryChange();
    m_from = from;
    m_to = to;
    m_drop = drop;
    m_fits = fits;
    m_comesApart = comesApart;
    const QList<QPointF> points = corners();
    QPainterPath centre(points.first());
    for (qsizetype i = 1; i < points.size(); ++i)
        centre.lineTo(points[i]);
    QPainterPathStroker stroker;
    stroker.setWidth(ClickWidth);
    stroker.setCapStyle(Qt::FlatCap);
    stroker.setJoinStyle(Qt::MiterJoin);
    // Simplified, so that the drop's corner leaves no inner edge for the selection outline.
    m_shape = stroker.createStroke(centre).simplified();
}

void JointItem::setPrinted(bool printed)
{
    m_printed = printed;
    update();
}

void JointItem::setSelectedLook(bool selected)
{
    m_selected = selected;
    update();
}

bool JointItem::fits() const
{
    return m_fits;
}

bool JointItem::comesApart() const
{
    return m_comesApart;
}

bool JointItem::isSelectedLook() const
{
    return m_selected;
}

void JointItem::setFlagged(bool flagged)
{
    if (flagged == m_flagged)
        return;
    m_flagged = flagged;
    update();
}

bool JointItem::isFlagged() const
{
    return m_flagged;
}

QRectF JointItem::boundingRect() const
{
    return m_shape.boundingRect();
}

QPainterPath JointItem::shape() const
{
    return m_shape;
}

void JointItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    const QPalette palette = QApplication::palette();
    const QColor ink = m_printed ? QColor(Qt::black) : palette.color(QPalette::Text);
    const QColor pipe = m_printed ? kPrintedJointColor : towardMidTone(ink);
    const QList<QPointF> points = corners();
    const QLineF first = firstLeg();
    const QPointF middle = first.center();
    const QPointF along
            = first.length() > 0 ? (first.p2() - first.p1()) / first.length() : QPointF(0, 1);

    painter->setBrush(Qt::NoBrush);
    if (m_fits) {
        painter->setPen(QPen(pipe, PipeWidth, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        painter->drawPolyline(points);
    } else {
        QPen pen(kNoFitColor, PipeWidth, Qt::CustomDashLine, Qt::FlatCap, Qt::MiterJoin);
        pen.setDashPattern({ 0.5, 0.375 }); // in pen widths: two dashes on each half of a gap
        painter->setPen(pen);
        // Two pieces, so that each starts with a dash.
        const QPointF half = along * kBreakLength / 2;
        painter->drawLine(points.first(), middle - half);
        QList<QPointF> rest{ middle + half };
        rest.append(points.mid(1));
        painter->drawPolyline(rest);
    }

    if (m_comesApart) {
        // Its points stick out to the sides of the piece.
        const QPointF across(-along.y(), along.x());
        const qreal side = kNutAcross / 2;
        const qreal end = kNutAlong / 2;
        const auto at = [&](qreal x, qreal y) { return middle + across * x + along * y; };
        painter->setPen(QPen(ink, kNutOutlineWidth, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        painter->setBrush(pipe);
        painter->drawPolygon(QPolygonF{ at(-side, 0), at(-side + end, -end), at(side - end, -end),
                                        at(side, 0), at(side - end, end), at(-side + end, end) });
    }

    if (!m_flagged && !m_selected)
        return;
    // Clipped to the shape, so that the outline lies inside it, as a part's inside its picture. The
    // selection goes over the flag.
    painter->setClipPath(m_shape, Qt::IntersectClip);
    painter->setBrush(Qt::NoBrush);
    if (m_flagged) {
        painter->setPen(QPen(kNoFitColor, 2 * kSelectionWidth));
        painter->drawPath(m_shape);
    }
    if (m_selected) {
        painter->setPen(QPen(palette.color(QPalette::Highlight), 2 * kSelectionWidth));
        painter->drawPath(m_shape);
    }
}

QList<QPointF> JointItem::corners() const
{
    QList<QPointF> points{ m_from };
    const QPointF turn(m_from.x(), m_to.y());
    if (m_drop && turn != m_from && turn != m_to)
        points << turn;
    points << m_to;
    return points;
}

QLineF JointItem::firstLeg() const
{
    const QList<QPointF> points = corners();
    return { points[0], points[1] };
}

PipeItem::PipeItem(const QString &id)
{
    setData(PartItem::IdKey, id);
}

void PipeItem::setRoute(const QList<QPointF> &route, Line line)
{
    prepareGeometryChange();
    m_route = route;
    m_line = line;
    m_shape = {};
    if (route.size() >= 2) {
        QPainterPath centre(route.first());
        for (qsizetype i = 1; i < route.size(); ++i)
            centre.lineTo(route[i]);
        QPainterPathStroker stroker;
        stroker.setWidth(ClickWidth);
        stroker.setCapStyle(Qt::FlatCap);
        stroker.setJoinStyle(Qt::MiterJoin);
        // Simplified, so that the bends leave no inner edges for the selection outline.
        m_shape = stroker.createStroke(centre).simplified();
    }
    update();
}

void PipeItem::setSelectedLook(bool selected)
{
    m_selected = selected;
    update();
}

void PipeItem::setFlow(double litresPerMinute)
{
    if (litresPerMinute == m_flow)
        return;
    m_flow = litresPerMinute;
    update();
}

double PipeItem::flow() const
{
    return m_flow;
}

void PipeItem::setArrowsShown(bool shown)
{
    if (shown == m_arrows)
        return;
    m_arrows = shown;
    update();
}

bool PipeItem::arrowsShown() const
{
    return m_arrows;
}

void PipeItem::setCapped(bool capped)
{
    if (capped == m_capped)
        return;
    m_capped = capped;
    update();
}

bool PipeItem::isCapped() const
{
    return m_capped;
}

// An arrow is centred every ArrowSpacing along the route from half of it, as long as it fits.
int PipeItem::arrowCount() const
{
    if (!m_arrows || std::abs(m_flow) < MinShownFlow)
        return 0;
    double length = 0;
    for (qsizetype i = 1; i < m_route.size(); ++i)
        length += QLineF(m_route[i - 1], m_route[i]).length();
    length -= ArrowLength / 2;
    return length < ArrowSpacing / 2
            ? 0
            : static_cast<int>((length - ArrowSpacing / 2) / ArrowSpacing) + 1;
}

QList<QPointF> PipeItem::route() const
{
    return m_route;
}

Line PipeItem::line() const
{
    return m_line;
}

bool PipeItem::isSelectedLook() const
{
    return m_selected;
}

QRectF PipeItem::boundingRect() const
{
    return m_shape.boundingRect();
}

void PipeItem::setFlagged(bool flagged)
{
    if (flagged == m_flagged)
        return;
    m_flagged = flagged;
    update();
}

bool PipeItem::isFlagged() const
{
    return m_flagged;
}

QPainterPath PipeItem::shape() const
{
    return m_shape;
}

void PipeItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    if (m_route.size() < 2)
        return;
    const QColor water = m_line == Line::Cold ? Theme::coldWaterColor() : Theme::hotWaterColor();
    const int points = static_cast<int>(m_route.size());
    painter->setBrush(Qt::NoBrush);
    if (!m_selected && !m_flagged) {
        painter->setPen(QPen(water, Width, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        painter->drawPolyline(m_route.constData(), points);
        paintArrows(painter);
        paintCap(painter);
        return;
    }
    // The text colour stands out from both water colours and the board in either theme, which the
    // highlight, close to the cold blue, doesn't. Round joins keep the bends' outer corners within
    // half the casing's width of the route. A flag's red edge shows around a selected pipe's
    // casing.
    if (m_flagged) {
        painter->setPen(
                QPen(kNoFitColor, kSelectedPipeWidth, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
        painter->drawPolyline(m_route.constData(), points);
    }
    if (m_selected) {
        painter->setPen(QPen(QApplication::palette().color(QPalette::Text),
                             m_flagged ? kSelectedPipeWidth - 2 * kFlagEdge : kSelectedPipeWidth,
                             Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
        painter->drawPolyline(m_route.constData(), points);
    }
    painter->setPen(QPen(water, kSelectedPipeCoreWidth, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    painter->drawPolyline(m_route.constData(), points);
    paintArrows(painter);
    paintCap(painter);
}

// Its outer side flush with the route's end, within the click shape's width.
void PipeItem::paintCap(QPainter *painter) const
{
    if (!m_capped)
        return;
    const QLineF last(m_route[m_route.size() - 2], m_route.last());
    if (last.length() == 0)
        return;
    const QPointF along = QPointF(last.dx(), last.dy()) / last.length();
    const QPointF across(-along.y(), along.x());
    const QPointF centre = last.p2() - along * (kCapThickness / 2);
    painter->setPen(QPen(QApplication::palette().color(QPalette::Text), kCapThickness,
                         Qt::SolidLine, Qt::FlatCap));
    painter->drawLine(centre - across * (kCapAcross / 2), centre + across * (kCapAcross / 2));
}

// A chevron centred at each arrow position, its tip towards the flow.
void PipeItem::paintArrows(QPainter *painter) const
{
    const int count = arrowCount();
    if (count == 0)
        return;
    painter->setPen(QPen(QApplication::palette().color(QPalette::Text), kArrowWidth, Qt::SolidLine,
                         Qt::RoundCap, Qt::RoundJoin));
    qsizetype segment = 0;
    double segmentStart = 0; // distance along the route to the segment's start
    for (int n = 0; n < count; ++n) {
        const double at = ArrowSpacing / 2 + n * ArrowSpacing;
        while (segment + 2 < m_route.size()
               && segmentStart + QLineF(m_route[segment], m_route[segment + 1]).length() < at) {
            segmentStart += QLineF(m_route[segment], m_route[segment + 1]).length();
            ++segment;
        }
        const QLineF leg(m_route[segment], m_route[segment + 1]);
        const QPointF centre = leg.pointAt((at - segmentStart) / leg.length());
        const QPointF along = (m_flow > 0 ? 1 : -1) * QPointF(leg.dx(), leg.dy()) / leg.length();
        const QPointF across(-along.y(), along.x());
        const QPointF tip = centre + along * (ArrowLength / 2);
        const QPointF back = centre - along * (ArrowLength / 2);
        const std::array<QPointF, 2> wings{ back + across * (ArrowLength / 2),
                                            back - across * (ArrowLength / 2) };
        painter->drawPolyline(QList<QPointF>{ wings[0], tip, wings[1] }.constData(), 3);
    }
}

DropsItem::DropsItem(QPointF point)
    : m_point(point)
{
}

void DropsItem::setPoint(QPointF point)
{
    prepareGeometryChange();
    m_point = point;
}

QPointF DropsItem::point() const
{
    return m_point;
}

QRectF DropsItem::boundingRect() const
{
    return { m_point.x() - kDropWidth / 2, m_point.y() + kDropOffset, kDropWidth,
             (Count - 1) * Spacing + kDropHeight };
}

// Each drop a point at the top over a round bottom.
void DropsItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    const qreal radius = kDropWidth / 2;
    const qreal x = m_point.x();
    QPainterPath drops;
    for (int n = 0; n < Count; ++n) {
        const qreal top = m_point.y() + kDropOffset + n * Spacing;
        const qreal round = top + kDropHeight - radius; // the bottom's centre
        drops.moveTo(x, top);
        drops.cubicTo(x, top + 1, x + radius, round - 2, x + radius, round);
        drops.arcTo(QRectF(x - radius, round - radius, kDropWidth, kDropWidth), 0, -180);
        drops.cubicTo(x - radius, round - 2, x, top + 1, x, top);
        drops.closeSubpath();
    }
    painter->setPen(Qt::NoPen);
    painter->setBrush(Theme::coldWaterColor());
    painter->drawPath(drops);
}

PuddleItem::PuddleItem() = default;

void PuddleItem::setSpan(double left, double right)
{
    prepareGeometryChange();
    m_left = left;
    m_right = right;
}

double PuddleItem::left() const
{
    return m_left;
}

double PuddleItem::right() const
{
    return m_right;
}

QRectF PuddleItem::clickArea(double left, double right)
{
    return { left, Board::FloorY - kPuddleClickAbove, right - left,
             kPuddleClickAbove + kPuddleClickBelow };
}

QRectF PuddleItem::boundingRect() const
{
    return clickArea(m_left, m_right);
}

void PuddleItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    QColor water = Theme::coldWaterColor();
    water.setAlpha(kPuddleAlpha);
    painter->fillRect(QRectF(m_left, Board::FloorY - Height, m_right - m_left, Height), water);
}
