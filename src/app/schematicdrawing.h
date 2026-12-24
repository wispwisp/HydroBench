// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"
#include "core/project.h"
#include "core/schematic.h"

#include <QColor>
#include <QHash>
#include <QLineF>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <utility>

class QPainter;
class QPalette;

struct SchematicColors
{
    QColor ink;     // symbols, labels, fixture boxes
    QColor cold;    // the cold line's pipes
    QColor hot;     // the hot line's pipes
    QColor warning; // marks
};
// The palette's WindowText, Theme::coldWaterColor(), Theme::hotWaterColor(), Theme::warningColor()
[[nodiscard]] SchematicColors screenColors(const QPalette &palette);
[[nodiscard]] SchematicColors paperColors(); // black, the same blue and red, #C00000

struct SchematicLabel
{
    QString text;
    QRectF rect; // mm
    bool bold = false;
    QString object{}; // the part, fixture or riserId it names; "" for none
};

struct SchematicSymbol
{
    QString object; // a part's id
    Symbol symbol = Symbol::None;
    QRectF rect;           // mm
    bool reversed = false; // drawn pointing up the line
};

struct SchematicRoute
{
    QString pipe;
    Line line = Line::Cold; // Project::pipeLine
    QList<QPointF> points;  // mm, from the outlet's end to the inlet; axis-parallel segments
};

// The schematic laid out in mm (ADR 0037), texts made now in the current language. Top to bottom:
// the risers' names, the chains with side parts left and labels right, the manifolds, the pipes'
// lanes, the fixtures. No warning lines: the window and the page list them.
class SchematicDrawing
{
public:
    SchematicDrawing(const Project &project, QList<SchematicWarning> warnings);
    [[nodiscard]] const QList<SchematicWarning> &warnings() const;
    [[nodiscard]] QSizeF size() const; // mm, the bounds of everything drawn
    [[nodiscard]] const QList<SchematicLabel> &labels() const;
    // every line part, side part, manifold section and end; not the controller or sensors
    [[nodiscard]] const QList<SchematicSymbol> &symbols() const;
    [[nodiscard]] const QHash<QString, QRectF> &fixtures() const; // fixture id → box, mm
    [[nodiscard]] const QList<SchematicRoute> &routes() const;
    [[nodiscard]] const QHash<QString, QRectF> &marks() const; // each warned object → mark, mm
    // At scale min(target.width() / size().width(), target.height() / size().height()),
    // top-centred in target, in device coordinates.
    void paint(QPainter &painter, const QRectF &target, const SchematicColors &colors) const;

private:
    struct Counts
    {
        qsizetype labels = 0, symbols = 0, pipes = 0, outlets = 0;
    };
    [[nodiscard]] Counts counts() const;
    // mm: the labels, symbols, pipes and outlets laid out since from, with every fixture, route and
    // mark, as they come last; with the pens' widths.
    [[nodiscard]] QRectF bounds(const Counts &from) const;
    void moveBy(QPointF offset, const Counts &from); // what bounds(from) covers
    void addLabel(const QString &text, const QRectF &rect, bool bold, const QString &object,
                  Qt::Alignment alignment = Qt::AlignLeft, qreal maxWidth = 1e6);
    // The part's designation in bold, then its name, from the point to the right and centred on
    // its y: side by side, or stacked. Returns their right edge.
    qreal addPartLabels(const Project &project, const QString &id, QPointF leftMiddle,
                        bool stacked = false);
    // The line's column with its axis at x = 0 and its riser's name at y = 0.
    void layOutLine(const Project &project, Line line);
    // The fixtures in a row centred under the columns, and the routes to them in lanes.
    void layOutFixtures(const Project &project, const QRectF &columns);
    void markWarnings();

    QList<SchematicWarning> m_warnings;
    QSizeF m_size;
    QList<SchematicLabel> m_labels;
    QList<Qt::Alignment> m_alignments; // of each label's text in its rect
    QList<qreal> m_wrapWidths;         // mm, the width each label's text was wrapped to
    QList<SchematicSymbol> m_symbols;
    QHash<QString, QRectF> m_fixtures;
    QList<SchematicRoute> m_routes;
    QHash<QString, QRectF> m_marks;
    // mm: the risers' stubs, the chains, the side branches and the feeds along the manifolds
    QList<std::pair<Line, QLineF>> m_pipes;
    QList<std::pair<PortRef, QPointF>> m_outlets; // mm, each section outlet's end
    QList<std::pair<PortRef, QPointF>> m_inlets;  // mm, each fixture inlet, on its box's top edge
};
