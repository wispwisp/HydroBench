// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

class QPaintDevice;
class QPainter;

// One table row in the current language. number and fixture are "" on a fixture's second row;
// line, pipe and length are "—" for a fixture with no pipe.
struct FixtureRow
{
    QString number, fixture, line, pipe, length;
    friend bool operator==(const FixtureRow &, const FixtureRow &) = default;
};

class CabinetPrint
{
    Q_DECLARE_TR_FUNCTIONS(CabinetPrint)
};

// Fixtures in fixturesLeftToRight() order; a fixture's pipes by line, cold first, then by inlet in
// the catalog's port order. Empty without fixtures.
[[nodiscard]] QList<FixtureRow> fixtureRows(const Project &project);
[[nodiscard]] QStringList fixtureTableHeader(); // No., Fixture, Line, Pipe, Length
// The project name, then the date in the language's short format.
[[nodiscard]] QStringList titleBlockLines(const QString &projectName, QDate date);
[[nodiscard]] QSizeF titleBlockSize(const QStringList &lines); // mm: 80 x (lines * 6 + 4)
// The frame and the lines (the first bold 11 pt, the rest 9 pt); unit = device units per mm.
void paintTitleBlock(QPainter &painter, const QRectF &frame, const QStringList &lines, qreal unit);

// The table measured for one paint device: 8 pt text, the header bold, 1 mm cell padding, a
// 0.2 mm black grid. The No., Line and Length columns are as wide as their widest text with the
// padding; Fixture and Pipe share the rest equally. Cells wrap at word boundaries.
class FixtureTable
{
public:
    FixtureTable(QList<FixtureRow> rows, const QPaintDevice &device);
    [[nodiscard]] qreal height(qreal width) const; // device units; 0 without rows
    // The five columns' widths in a table that wide, device units.
    [[nodiscard]] QList<qreal> columnWidths(qreal width) const;
    void paint(QPainter &painter,
               const QRectF &rect) const; // rect.height() == height(rect.width())

private:
    QList<FixtureRow> m_rows;
    const QPaintDevice &m_device;
};
