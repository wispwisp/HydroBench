// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/resultstable.h"

#include "app/resultstext.h"
#include "app/theme.h"
#include "core/project.h"
#include "core/results.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QHeaderView>
#include <QScrollBar>
#include <QSet>

#include <optional>

using namespace Qt::StringLiterals;

namespace {
constexpr int HeadingRole = Qt::UserRole + 1; // the group's key on a heading

QString groupName(ResultRow::Group group)
{
    switch (group) {
    case ResultRow::Group::Fixtures:
        return QCoreApplication::translate("ResultsTable", "Fixtures");
    case ResultRow::Group::Pipes:
        return QCoreApplication::translate("ResultsTable", "Pipes");
    case ResultRow::Group::Cold:
        return QCoreApplication::translate("ResultsTable", "Cold line");
    case ResultRow::Group::Hot:
        return QCoreApplication::translate("ResultsTable", "Hot line");
    }
    return {};
}

QBrush markBrush(int mark)
{
    switch (static_cast<Mark>(mark)) {
    case Mark::Warning:
        return Theme::warningColor();
    case Mark::Fault:
        return Theme::faultColor();
    case Mark::None:
        break;
    }
    return {};
}

constexpr int ColumnCount = 6;
bool isNumber(int column)
{
    return column >= 1 && column <= 4;
}
} // namespace

ResultsTable::ResultsTable(const Project &project, const Simulation &simulation, QWidget *parent)
    : QTableWidget(0, ColumnCount, parent)
    , m_project(project)
    , m_simulation(simulation)
{
    setObjectName(u"resultsTable"_s);
    verticalHeader()->hide();
    verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 10);
    setEditTriggers(NoEditTriggers);
    setSelectionBehavior(SelectRows);
    setSelectionMode(SingleSelection);
    setSortingEnabled(false);
    setHorizontalScrollMode(ScrollPerPixel);
    // Not even the last column is stretched: in the room left it would cut its text short.
    horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    horizontalHeader()->setHighlightSections(false);
    retranslate();

    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &ResultsTable::refresh);
    // Not on advanced(): a step without a solve, or a mop, changes nothing the table shows.
    connect(&simulation, &Simulation::solved, this, &ResultsTable::markStale);
    connect(&project, &Project::changed, this, &ResultsTable::markStale);
    connect(this, &QTableWidget::cellClicked, this, [this](int row) {
        const QString object = item(row, 0)->data(Qt::UserRole).toString();
        if (!object.isEmpty())
            emit objectClicked(object);
    });
}

void ResultsTable::showEvent(QShowEvent *event)
{
    QTableWidget::showEvent(event);
    if (m_stale)
        refresh();
}

void ResultsTable::changeEvent(QEvent *event)
{
    switch (event->type()) {
    case QEvent::LanguageChange:
        retranslate();
        markStale();
        break;
    // The marks' colours follow the theme, which is set after its palette.
    case QEvent::PaletteChange:
    case QEvent::StyleChange:
        markStale();
        break;
    default:
        break;
    }
    QTableWidget::changeEvent(event);
}

void ResultsTable::markStale()
{
    m_stale = true;
    if (isVisible() && !m_timer.isActive())
        m_timer.start();
}

void ResultsTable::retranslate()
{
    setHorizontalHeaderLabels({ QCoreApplication::translate("ResultsTable", "Object"),
                                QCoreApplication::translate("ResultsTable", "Pressure"),
                                QCoreApplication::translate("ResultsTable", "Lost"),
                                QCoreApplication::translate("ResultsTable", "Limit"),
                                QCoreApplication::translate("ResultsTable", "Flow"),
                                QCoreApplication::translate("ResultsTable", "State") });
    for (int column = 0; column < ColumnCount; ++column) {
        horizontalHeaderItem(column)->setTextAlignment(
                (isNumber(column) ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
    }
}

QList<ResultsTable::TableLine> ResultsTable::lines() const
{
    QList<TableLine> result;
    std::optional<ResultRow::Group> group;
    for (const ResultRow &row : resultRows(m_project, m_simulation)) {
        if (group != row.group) {
            group = row.group;
            result.append({ u"group %1"_s.arg(static_cast<int>(row.group)),
                            { groupName(row.group) },
                            0 });
        }
        result.append({ row.object, resultCells(m_project, row), static_cast<int>(mark(row)) });
    }
    return result;
}

QString ResultsTable::keyAt(int row) const
{
    const QTableWidgetItem *first = item(row, 0);
    const QString object = first->data(Qt::UserRole).toString();
    return object.isEmpty() ? first->data(HeadingRole).toString() : object;
}

void ResultsTable::insertLine(int row, const TableLine &line)
{
    insertRow(row);
    const bool heading = line.cells.size() == 1;
    for (int column = 0; column < (heading ? 1 : ColumnCount); ++column) {
        auto *cell = new QTableWidgetItem;
        // A disabled heading can't be selected or become the current row.
        cell->setFlags(heading ? Qt::NoItemFlags : Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        cell->setTextAlignment((isNumber(column) ? Qt::AlignRight : Qt::AlignLeft)
                               | Qt::AlignVCenter);
        if (column == 0) {
            if (heading) {
                QFont bold = cell->font();
                bold.setBold(true);
                cell->setFont(bold);
                cell->setData(HeadingRole, line.key);
            } else {
                cell->setData(Qt::UserRole, line.key);
            }
        }
        setItem(row, column, cell);
    }
    if (heading)
        setSpan(row, 0, 1, ColumnCount);
}

bool ResultsTable::updateLine(int row, const TableLine &line)
{
    bool changed = false;
    const int cells = line.cells.size() == 1 ? 1 : ColumnCount;
    for (int column = 0; column < cells; ++column) {
        QTableWidgetItem *cell = item(row, column);
        if (cell->text() != line.cells.at(column)) {
            cell->setText(line.cells.at(column));
            changed = true;
        }
        if (cells == 1) {
            // Disabled items would be greyed.
            if (cell->foreground() != palette().text())
                cell->setForeground(palette().text());
            continue;
        }
        if (column != 0 && column != ColumnCount - 1)
            continue;
        const QBrush brush = markBrush(line.mark);
        if (cell->foreground() != brush)
            cell->setForeground(brush);
    }
    return changed;
}

void ResultsTable::refresh()
{
    m_stale = false;
    const QList<TableLine> wanted = lines();

    QSet<QString> wantedKeys;
    for (const TableLine &line : wanted)
        wantedKeys.insert(line.key);
    const QString current = currentItem() ? keyAt(currentRow()) : QString();
    const bool wasSelected = !selectedItems().isEmpty();
    const int topRow = rowAt(0);
    const QString top = topRow >= 0 ? keyAt(topRow) : QString();

    setUpdatesEnabled(false);
    const QSignalBlocker blocker(selectionModel());
    bool changed = false;
    QSet<QString> placed;
    int row = 0;
    for (const TableLine &line : wanted) {
        // What is no longer wanted goes, and so does a second copy of what is placed already.
        while (row < rowCount()
               && (!wantedKeys.contains(keyAt(row)) || placed.contains(keyAt(row)))) {
            removeRow(row);
            changed = true;
        }
        if (row < rowCount() && keyAt(row) == line.key) {
            changed |= updateLine(row, line);
        } else {
            insertLine(row, line);
            updateLine(row, line);
            changed = true;
        }
        placed.insert(line.key);
        ++row;
    }
    while (rowCount() > row) {
        removeRow(row);
        changed = true;
    }

    // A moved row is a new one, and a removed current row passes the current place on to a
    // neighbour: the current row stays with its object, or with none.
    if (!current.isEmpty() && (!currentItem() || keyAt(currentRow()) != current)) {
        int now = -1;
        for (int r = 0; r < rowCount() && now < 0; ++r) {
            if (keyAt(r) == current)
                now = r;
        }
        selectionModel()->clear();
        if (now < 0) {
            selectionModel()->setCurrentIndex({}, QItemSelectionModel::NoUpdate);
        } else {
            const QModelIndex index = model()->index(now, 0);
            selectionModel()->setCurrentIndex(index,
                                              wasSelected ? QItemSelectionModel::ClearAndSelect
                                                              | QItemSelectionModel::Rows
                                                          : QItemSelectionModel::NoUpdate);
        }
    }
    if (changed)
        horizontalHeader()->resizeSections(QHeaderView::ResizeToContents);
    if (!top.isEmpty()) {
        for (int r = 0; r < rowCount(); ++r) {
            if (keyAt(r) == top) {
                verticalScrollBar()->setValue(r);
                break;
            }
        }
    }
    setUpdatesEnabled(true);
}
