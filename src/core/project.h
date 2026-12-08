// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"

#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <array>
#include <cstdint>
#include <optional>

enum class Line : std::uint8_t { Cold, Hot };

// Where a part goes; each kind of part reads only its own fields.
struct Spot
{
    Line line = Line::Cold; // line parts, manifold sections, caps and vents
    int index = 0;          // line parts and sections: position in the list, counted without
                            // the part being moved
    QString host{};         // side parts: the tee's or reducer's id
    double x = 0;           // floor sensors: the picture's left edge
    friend bool operator==(const Spot &, const Spot &) = default;
};

struct PlacedPart
{
    QString id;           // stable "p<n>"; empty until added
    QString type;         // catalog part id
    bool flipped = false; // fitted against the flow; arrowed parts only
    double setPoint = 0;  // bar; a part type with a set point, else 0
    friend bool operator==(const PlacedPart &, const PlacedPart &) = default;
};
[[nodiscard]] PlacedPart partFromType(const PartType &type); // not flipped, the type's set point

enum class Placement : std::uint8_t {
    Fits,
    PastBoardBottom,
    ManifoldTooWide,
    NoSidePort,
    PortTaken,
    NoManifold,
    EndClosed,
    SecondController,
    OffFloor,
    OnSensor,
    Outside, // set by the scene: dropped away from the board and the floor
    Invalid  // unknown type, a fixture, or an index outside the list
};

class Project : public QObject
{
    Q_OBJECT
public:
    explicit Project(const Catalog &catalog, QObject *parent = nullptr);
    [[nodiscard]] const Catalog &catalog() const;
    [[nodiscard]] const QList<PlacedPart> &lineParts(Line line) const; // top to bottom
    [[nodiscard]] const PlacedPart *part(QStringView id) const;        // nullptr if absent
    [[nodiscard]] std::optional<Spot> spot(QStringView id) const;
    // Whether the type fits at the spot, with movingId (and what it carries) taken off first.
    [[nodiscard]] Placement placement(const QString &type, const Spot &spot,
                                      QStringView movingId = {}) const;
    QString addPart(PlacedPart part, const Spot &spot); // keeps a non-empty id; "" if refused
    bool removePart(QStringView id);
    bool movePart(QStringView id, const Spot &to);
    [[nodiscard]] QRectF partRect(QStringView id) const; // the picture, mm; empty if absent
    [[nodiscard]] QPointF portPosition(QStringView id, QStringView port) const;
    // The picture rect the type would get at the spot, with movingId taken off first.
    [[nodiscard]] QRectF rectIfPlaced(const QString &type, const Spot &spot,
                                      QStringView movingId = {}) const;
signals:
    void changed(); // after every successful mutation

private:
    using Parts = QList<PlacedPart>;
    [[nodiscard]] Parts lineWithout(Line line, QStringView movingId) const;
    [[nodiscard]] double lineTop(const Parts &parts, int index) const;

    const Catalog &m_catalog;
    std::array<Parts, 2> m_lines; // by Line
    int m_nextId = 1;             // only grows, so an id is never reused
};
