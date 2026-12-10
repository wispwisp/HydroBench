// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QFont>
#include <QGraphicsItem>
#include <QImage>
#include <QLineF>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QSizeF>
#include <QString>

// Text in the current palette's Text colour, read at paint time so it follows a theme switch.
class TextItem : public QGraphicsItem
{
public:
    explicit TextItem(int pixelSize, QGraphicsItem *parent = nullptr);
    void setText(const QString &text);
    [[nodiscard]] QString text() const;

    [[nodiscard]] QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_text;
    QFont m_font;
};

// A placed part: its picture at its view-box size, mirrored top to bottom when flipped, with its
// designation as a child that is never mirrored. The origin is the picture's top-left. The picture
// is drawn from one image rendered at the device size, so a flipped part is the exact mirror of an
// unflipped one.
class PartItem : public QGraphicsItem
{
public:
    static constexpr int IdKey = 0;
    static constexpr qreal PlacedZ = 0;
    static constexpr qreal LiftedZ = 1; // the drag preview and a part being moved, above the rest
    static constexpr int DesignationPixelSize = 22;
    static constexpr qreal DesignationGap = 4; // between a line part and its designation

    PartItem(const QString &path, const QString &id);
    void setFlipped(bool flipped);
    [[nodiscard]] bool isFlipped() const;
    void setSelectedLook(bool selected); // an outline in the palette's Highlight colour
    void setRefused(bool refused);       // a red tint: the part can't go where it is shown
    [[nodiscard]] bool isRefused() const;
    // Right-aligned left of the picture when beside, else centred above it.
    void setDesignation(const QString &text, bool beside);

    [[nodiscard]] QRectF boundingRect() const override; // the picture
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QString m_path;
    QSizeF m_size;
    TextItem *m_designation;
    // The picture as drawn, mirrored if flipped and tinted if refused, at the last device size and
    // ratio.
    QImage m_image;
    bool m_flipped = false;
    bool m_selected = false;
    bool m_refused = false;
};

// The cabinet board with the risers and their labels, a dashed guide down each empty line, and the
// floor with a short hatch, in scene coordinates. Colours come from the palette at paint time.
class BoardItem : public QGraphicsItem
{
public:
    BoardItem();
    void setRiserLabels(const QString &cold, const QString &hot);
    void setEmptyLines(bool cold, bool hot); // which lines show the guide

    [[nodiscard]] QRectF boundingRect() const override; // the board and the floor band
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    TextItem *m_coldLabel;
    TextItem *m_hotLabel;
    bool m_coldEmpty = true;
    bool m_hotEmpty = true;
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
    void setSelectedLook(bool selected);
    [[nodiscard]] bool fits() const;
    [[nodiscard]] bool comesApart() const;
    [[nodiscard]] bool isSelectedLook() const;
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
    [[nodiscard]] QList<QPointF> route() const;
    [[nodiscard]] Line line() const;
    [[nodiscard]] bool isSelectedLook() const;
    [[nodiscard]] QRectF boundingRect() const override;
    [[nodiscard]] QPainterPath shape() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

private:
    QList<QPointF> m_route;
    Line m_line = Line::Cold;
    bool m_selected = false;
    QPainterPath m_shape;
};
