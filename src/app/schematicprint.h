// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/schematicdrawing.h"

#include <QDate>
#include <QPageLayout>
#include <QRectF>
#include <QString>
#include <QStringList>

class Project;
class QPaintDevice;
class QPainter;

// The schematic on one A4 page (ADR 0037): the warning lines at 9 pt at the top, the drawing in
// paperColors() at min(1, fit) under them, F17's title block in the lower-right corner.
class SchematicPrint
{
public:
    SchematicPrint(const Project &project, const QString &projectName, QDate date);
    [[nodiscard]] const SchematicDrawing &drawing() const;
    [[nodiscard]] QStringList warningLines() const; // the warnings' texts, or {noWarningsText()}
    struct Layout
    {
        QRectF warnings, drawing, titleBlock; // device units, in printable's coordinates
    };
    [[nodiscard]] Layout layout(const QPaintDevice &device, const QRectF &printable) const;
    // Whichever gives the drawing the larger scale on A4 with 15 mm margins; portrait on a tie.
    [[nodiscard]] QPageLayout::Orientation orientation() const;
    void paint(QPainter &painter, const QRectF &printable);
    [[nodiscard]] QString writePdf(const QString &path); // "" on success, else the reason
    [[nodiscard]] QString writePng(const QString &path);

private:
    SchematicDrawing m_drawing;
    QStringList m_warningLines;
    QStringList m_titleLines;
};
