// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QGraphicsItem>
#include <QHash>
#include <QImage>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QSet>
#include <QSizeF>
#include <QString>
#include <QSvgRenderer>

#include <memory>
#include <optional>

// Text in the current palette's Text colour, read at paint time so it follows a theme switch.
class TextItem : public QGraphicsItem
{
public:
    explicit TextItem(int pixelSize, QGraphicsItem *parent = nullptr);
    void setText(const QString &text);
    [[nodiscard]] QString text() const;
    void setColor(const QColor &color); // an invalid colour: the palette's Text colour
    [[nodiscard]] QColor color() const; // invalid: the palette's Text colour

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_text;
    QFont m_font;
    QColor m_color;
};

// A placed part: its picture at its view-box size, mirrored top to bottom when flipped, with its
// designation as a child that is never mirrored. The origin is the picture's top-left. The picture
// is drawn from one image rendered at the device size, so a flipped part is the exact mirror of an
// unflipped one.
class PartItem : public QGraphicsItem
{
public:
    static constexpr int IdKey = 0;
    static constexpr int ReadingKey = 1; // data of an instrument reading's text: true
    static constexpr qreal PlacedZ = 0;
    static constexpr qreal LiftedZ = 1; // the drag preview and a part being moved, above the rest
    static constexpr int DesignationPixelSize = 22;
    static constexpr qreal DesignationGap = 4; // between a line part and its designation

    PartItem(const QString &path, const QString &id);
    [[nodiscard]] const QString &path() const; // the picture it was made with
    void setFlipped(bool flipped);
    [[nodiscard]] bool isFlipped() const;
    void setSelectedLook(bool selected); // an outline in the palette's Highlight colour
    void setPrinted(bool printed);       // the designation in Qt::black
    void setRefused(bool refused);       // a red tint: the part can't go where it is shown
    [[nodiscard]] bool isRefused() const;
    void setFlagged(bool flagged); // an outline in the no-fit red: it leaked in a failed test
    [[nodiscard]] bool isFlagged() const;
    // Right-aligned left of the picture when beside, else centred above it.
    void setDesignation(const QString &text, bool beside);

    static constexpr int ReadingPixelSize = 22;
    static constexpr qreal ReadingGap = 4; // mm, between the picture and its reading
    static constexpr qreal HandleTarget
            = 18; // mm, the least width and height a handle takes clicks
    // 0 is the picture's "handle", n its "handle-<n>"; -1 if the point takes no handle's click.
    [[nodiscard]] int handleAt(QPointF itemPos) const;
    [[nodiscard]] QRectF handleTarget(int handle) const; // item coordinates; empty if none
    void setValveClosed(int handle, bool closed);        // drawn a quarter turn round
    [[nodiscard]] bool isValveClosed(int handle) const;
    void setNeedle(double fraction); // 0 at zero, 1 at full scale; clamped to 0..1
    [[nodiscard]] double needle() const;
    void setWet(bool wet); // a floor sensor's water: a film over its lower half
    [[nodiscard]] bool isWet() const;
    void setAlarm(bool on); // the controller's "light" element drawn lit red, with a halo
    [[nodiscard]] bool alarm() const;
    void setButton(std::optional<bool> on); // a fixture's on/off button; nullopt: none
    [[nodiscard]] std::optional<bool> button() const;
    // The square around the circle that takes the button's clicks, in item coordinates; empty
    // without a button.
    [[nodiscard]] QRectF buttonTarget() const;
    [[nodiscard]] bool buttonAt(QPointF itemPos) const; // in that circle
    // Right of the picture, centred on its height, or under it, centred; "" hides it.
    void setReading(const QString &text, bool below);
    [[nodiscard]] const TextItem *readingItem() const; // nullptr until a reading is first set

    [[nodiscard]] const TextItem *designationItem() const;
    [[nodiscard]] QRectF boundingRect() const override; // the picture
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    [[nodiscard]] QSvgRenderer &renderer() const; // ours if any handle or needle is set
    [[nodiscard]] QRectF pictureHandleBounds(int handle) const; // empty if there is none
    void rebuildRenderer();

    QString m_path;
    QSizeF m_size;
    TextItem *m_designation;
    TextItem *m_reading = nullptr;
    bool m_readingBelow = false;
    QSet<int> m_closed;
    std::optional<double> m_needle;
    std::optional<bool> m_button;
    bool m_wet = false;
    bool m_alarm = false;
    std::unique_ptr<QSvgRenderer> m_renderer; // the picture with handles and needle set; else null
    // The picture as drawn, mirrored if flipped and tinted if refused, at the last device size and
    // ratio.
    QImage m_image;
    bool m_flipped = false;
    bool m_selected = false;
    bool m_refused = false;
    bool m_flagged = false;
};

// The cabinet board with the risers and their labels, a dashed guide down each empty line, and the
// floor with a short hatch, in scene coordinates. Colours come from the palette at paint time.
class BoardItem : public QGraphicsItem
{
public:
    static constexpr qreal HatchDepth = 12; // mm, the floor hatch below Board::FloorY
    BoardItem();
    void setPrinted(bool printed); // a white board with a dark edge; labels, floor and hatch black
    void setRiserLabels(const QString &cold, const QString &hot);
    void setEmptyLines(bool cold, bool hot); // which lines show the guide; never when printed
    // Scene rects of the texts that the printed edge leaves a gap for.
    void setTextGaps(const QList<QRectF> &gaps);
    // Whether the point is on the line's riser, its click area 14 mm wide, or on its label.
    [[nodiscard]] bool onRiser(Line line, QPointF scenePos) const;
    void setSelectedRiser(std::optional<Line> line); // drawn as a selected pipe is
    [[nodiscard]] std::optional<Line> selectedRiser() const;

    [[nodiscard]] QRectF boundingRect() const override; // the board and the floor band
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    TextItem *m_coldLabel;
    TextItem *m_hotLabel;
    bool m_coldEmpty = true;
    bool m_hotEmpty = true;
    std::optional<Line> m_selectedRiser;
    bool m_printed = false;
    QList<QRectF> m_textGaps;
};

// A joint in its gap (F06): a pipe piece from one port to the other, an L turning at
// (from.x, to.y) for the drop; a hex nut at its middle where it comes apart; broken and red where
// no fitting can make it. It knows nothing of sealing. Colours come from the palette at paint time.
// Its shape, which takes clicks, is the whole gap, wider than the piece.
class JointItem : public QGraphicsItem
{
public:
    static constexpr qreal JointZ = -0.5;   // above the board, below the parts
    static constexpr qreal PipeWidth = 8;   // mm
    static constexpr qreal ClickWidth = 24; // mm, across the piece
    explicit JointItem(const QString &key); // data(PartItem::IdKey) is the key
    void setJoint(QPointF from, QPointF to, bool drop, bool fits, bool comesApart);
    void setPrinted(bool printed); // a mid-grey piece and a nut with a black outline
    void setSelectedLook(bool selected);
    void setFlagged(bool flagged); // an outline in the no-fit red: it leaked in a failed test
    [[nodiscard]] bool fits() const;
    [[nodiscard]] bool comesApart() const;
    [[nodiscard]] bool isSelectedLook() const;
    [[nodiscard]] bool isFlagged() const;
    [[nodiscard]] QRectF boundingRect() const override;
    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    [[nodiscard]] QList<QPointF> corners() const; // from, the drop's turn, to; no point twice
    // The piece, or the drop's vertical leg: where the nut or the break goes.
    [[nodiscard]] QLineF firstLeg() const;

    QPointF m_from;
    QPointF m_to;
    bool m_drop = false;
    bool m_fits = false;
    bool m_comesApart = false;
    bool m_selected = false;
    bool m_flagged = false;
    bool m_printed = false;
    QPainterPath m_shape;
};

// A pipe (F07): its route as a polyline in its line's water colour, read at paint time; selected,
// a casing in the text colour around a thin core of that colour. Its shape, which takes clicks, is
// ClickWidth wide along the route.
class PipeItem : public QGraphicsItem
{
public:
    static constexpr qreal PipeZ = -0.4;    // above the joints, below the parts
    static constexpr qreal Width = 6;       // mm
    static constexpr qreal ClickWidth = 14; // mm
    explicit PipeItem(const QString &id);   // data(PartItem::IdKey) is the id
    void setRoute(const QList<QPointF> &route, Line line);
    void setSelectedLook(bool selected);
    static constexpr qreal ArrowSpacing = 80; // mm along the route, the first at half of it
    static constexpr qreal ArrowLength = 8;   // mm
    void setFlow(double litresPerMinute);     // positive from the outlet to the inlet
    [[nodiscard]] double flow() const;
    void setArrowsShown(bool shown);
    [[nodiscard]] bool arrowsShown() const;
    // A cap across the route's last point, the fixture end, in the text colour.
    void setCapped(bool capped);
    [[nodiscard]] bool isCapped() const;
    void setFlagged(bool flagged); // in the no-fit red: it leaked in a failed test
    [[nodiscard]] bool isFlagged() const;
    [[nodiscard]] int arrowCount() const; // drawn now: 0 if hidden or under MinShownFlow
    [[nodiscard]] QList<QPointF> route() const;
    [[nodiscard]] Line line() const;
    [[nodiscard]] bool isSelectedLook() const;
    [[nodiscard]] QRectF boundingRect() const override;
    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    void paintArrows(QPainter *painter) const;
    void paintCap(QPainter *painter) const;

    QList<QPointF> m_route;
    Line m_line = Line::Cold;
    double m_flow = 0;
    bool m_arrows = true;
    bool m_selected = false;
    bool m_capped = false;
    bool m_flagged = false;
    QPainterPath m_shape;
};

// Drops falling from a leak's point, in scene coordinates, in the cold water's colour.
class DropsItem : public QGraphicsItem
{
public:
    static constexpr int Count = 3;
    static constexpr qreal Spacing = 12; // mm
    explicit DropsItem(QPointF point);
    void setPoint(QPointF point);
    [[nodiscard]] QPointF point() const;
    [[nodiscard]] QRectF boundingRect() const override; // the drops
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QPointF m_point;
};

// A wet stretch of floor, in scene coordinates: a strip in the cold water's colour along the
// floor line.
class PuddleItem : public QGraphicsItem
{
public:
    static constexpr qreal Height = 4;     // mm, above Board::FloorY
    static constexpr qreal PuddleZ = -0.6; // above the board, below joints and parts
    PuddleItem();
    void setSpan(double left, double right); // mm
    [[nodiscard]] double left() const;
    [[nodiscard]] double right() const;
    // The span from FloorY − 12 to FloorY + 4: the area that takes clicks.
    [[nodiscard]] static QRectF clickArea(double left, double right);
    [[nodiscard]] QRectF boundingRect() const override; // the click area
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    double m_left = 0;
    double m_right = 0;
};
