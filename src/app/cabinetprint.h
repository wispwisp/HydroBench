// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/editor.h"
#include "app/editorscene.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QDate>
#include <QList>
#include <QPageLayout>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QUndoStack>

#include <functional>

class QFontMetricsF;
class QPaintDevice;
class QPainter;
class QPrinter;

// One table row in the current language. number and fixture are "" on a fixture's second row;
// line, pipe and length are "—" for a fixture with no pipe.
struct FixtureRow
{
    QString number, fixture, line, pipe, length;
    friend bool operator==(const FixtureRow &, const FixtureRow &) = default;
};

// Fixtures in fixturesLeftToRight() order; a fixture's pipes by line, cold first, then by inlet in
// the catalog's port order. Empty without fixtures.
[[nodiscard]] QList<FixtureRow> fixtureRows(const Project &project);
[[nodiscard]] QStringList fixtureTableHeader(); // No., Fixture, Line, Pipe, Length
// The project name, then the date in the language's short format.
[[nodiscard]] QStringList titleBlockLines(const QString &projectName, QDate date);
[[nodiscard]] QSizeF titleBlockSize(const QStringList &lines); // mm: 80 x (lines * 6 + 4)
// A title block line cut to the width, as paintTitleBlock draws it.
[[nodiscard]] QString titleBlockText(const QString &line, const QFontMetricsF &metrics,
                                     qreal width);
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

struct PageLayout
{
    QRectF picture;    // aspect kept, centred horizontally, at the top
    QRectF table;      // the band's left: printable.width - titleBlock.width - gap wide
    QRectF titleBlock; // the lower-right corner
};

// All in one unit. The band under the picture is max(tableHeight, titleBlock.height) high, with gap
// above it; the table at the band's top-left (height tableHeight; empty when 0); the picture scaled
// to fit the rest.
[[nodiscard]] PageLayout layoutPage(QSizeF printable, QSizeF picture, qreal tableHeight,
                                    QSizeF titleBlock, qreal gap);
using PagePainter = std::function<void(QPainter &painter, const QRectF &printable)>;
// A4, 15 mm margins, 300 dpi, through QSaveFile; "" on success, else the reason.
[[nodiscard]] QString writeA4Pdf(const QString &path, QPageLayout::Orientation orientation,
                                 const PagePainter &paint);
// 200 dpi, white, RGB32, 7874 dots per metre, printable = the image less 118 px a side.
[[nodiscard]] QString writeA4Png(const QString &path, QPageLayout::Orientation orientation,
                                 const PagePainter &paint);
// The scale that fits the A4 page (15 mm margins, in the orientation of printableMm's shape) into
// printableMm.
[[nodiscard]] qreal a4FitScale(QSizeF printableMm);

// The cabinet drawn for paper (ADR 0036): a print scene of the project, never the live one.
class CabinetPrint
{
    Q_DECLARE_TR_FUNCTIONS(CabinetPrint)
public:
    CabinetPrint(Project &project, QString projectName, QDate date);
    [[nodiscard]] const EditorScene &scene() const;
    // boardRect() united with every visible top-level item's scene rect, its children's included,
    // except the board's own; 20 mm more on every side.
    [[nodiscard]] QRectF pictureRect() const;
    // A4 with 15 mm margins: whichever gives the picture the larger scale in layoutPage, with a 5
    // mm gap and the table measured on a 300 dpi QImage; portrait on a tie.
    [[nodiscard]] QPageLayout::Orientation orientation() const;
    // The layout in device units for that device's printable rect (mm x logicalDpiX / 25.4), in the
    // coordinates of printable.
    [[nodiscard]] PageLayout layout(const QPaintDevice &device, const QRectF &printable) const;
    void paint(QPainter &painter, const QRectF &printable);
    // The A4 page, in the orientation of printable's shape, scaled by a4FitScale to fit printable
    // (device units) and centred in it.
    void paintFitted(QPainter &painter, const QRectF &printable);
    // "" on success, else the reason.
    [[nodiscard]] QString writePdf(const QString &path);
    [[nodiscard]] QString writePng(const QString &path);
    // The A4 page scaled to fit the printer's page as it is set now, centred.
    bool print(QPrinter &printer);

private:
    Project &m_project;
    QUndoStack m_undoStack; // before m_editor
    Editor m_editor;
    Simulation m_simulation;
    EditorScene m_scene; // SceneLook::Print
    QString m_projectName;
    QDate m_date;
};
