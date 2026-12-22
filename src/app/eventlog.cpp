// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/eventlog.h"

#include "core/project.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QScrollBar>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

EventLog::EventLog(const Project &project, const Simulation &simulation, QWidget *parent)
    : QWidget(parent)
    , m_project(project)
    , m_table(new QTableWidget(0, 2, this))
    , m_clearButton(new QPushButton(this))
{
    m_table->setObjectName(u"logTable"_s);
    m_table->horizontalHeader()->hide();
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 10);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setShowGrid(false);
    m_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The longest time, so that appending a line never has to measure the column.
    m_table->setColumnWidth(
            0, fontMetrics().horizontalAdvance(logTime(999 * 3600 + 59 * 60 + 59)) + 16);
    // A line is cut at the panel's edge, not wrapped: a row's height stays the same, so that
    // the list is easy to run down in the panel's low height. The tooltip has the whole line.
    m_table->setTextElideMode(Qt::ElideRight);
    m_table->horizontalHeader()->setStretchLastSection(true);

    m_clearButton->setObjectName(u"clearLogButton"_s);
    auto *side = new QVBoxLayout;
    side->addWidget(m_clearButton);
    side->addStretch();
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_table, 1);
    layout->addLayout(side);
    m_clearButton->setText(QCoreApplication::translate("EventLog", "Clear"));

    m_followTimer.setSingleShot(true);
    m_followTimer.setInterval(0);
    connect(&m_followTimer, &QTimer::timeout, this, &EventLog::follow);
    connect(&simulation, &Simulation::logged, this, &EventLog::append);
    connect(&project, &Project::changed, this, &EventLog::relabel);
    connect(&project, &Project::replaced, this, [this] {
        clear();
        m_labels.clear();
    });
    connect(m_clearButton, &QPushButton::clicked, this, &EventLog::clear);
    connect(m_table, &QTableWidget::cellClicked, this, [this](int row) {
        const QString &object = m_entries.at(row).event.object;
        if (!object.isEmpty() && objectLabel(m_project, object).kind != ObjectLabel::Kind::None)
            emit objectClicked(object);
    });
    relabel(); // the project's objects, before the first edit
}

void EventLog::clear()
{
    m_table->setRowCount(0);
    m_entries.clear();
}

void EventLog::setReplaying(bool on)
{
    m_replaying = on;
    if (!on)
        clear();
}

void EventLog::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        m_clearButton->setText(QCoreApplication::translate("EventLog", "Clear"));
        for (int row = 0; row < m_entries.size(); ++row)
            setLine(row);
    }
    QWidget::changeEvent(event);
}

// Lines that came while it was hidden weren't scrolled to, as the list wasn't laid out.
void EventLog::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_following = m_wasAtEnd;
    m_followTimer.start();
}

void EventLog::hideEvent(QHideEvent *event)
{
    const QScrollBar *bar = m_table->verticalScrollBar();
    m_wasAtEnd = bar->value() >= bar->maximum();
    QWidget::hideEvent(event);
}

void EventLog::append(const SimulationEvent &event)
{
    if (m_replaying)
        return;
    LogEntry entry{ .event = event };
    for (const QString &object : namedObjects(event)) {
        const ObjectLabel live = objectLabel(m_project, object);
        entry.labels.insert(object,
                            live.kind != ObjectLabel::Kind::None ? live : m_labels.value(object));
    }
    // Lines that come together count as one arrival: the first one decides.
    if (!m_followTimer.isActive()) {
        const QScrollBar *bar = m_table->verticalScrollBar();
        m_following = bar->value() >= bar->maximum();
        m_followTimer.start();
    }
    const auto row = static_cast<int>(m_entries.size());
    m_entries.append(entry);
    m_table->insertRow(row);
    auto *time = new QTableWidgetItem(logTime(event.time));
    time->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_table->setItem(row, 0, time);
    m_table->setItem(row, 1, new QTableWidgetItem);
    setLine(row);
}

void EventLog::setLine(int row)
{
    const QString text = logText(m_project.catalog(), m_entries.at(row));
    QTableWidgetItem *item = m_table->item(row, 1);
    item->setText(text);
    item->setToolTip(text);
}

// The simulation has logged what this change caused by now, so the labels are the new ones.
void EventLog::relabel()
{
    QHash<QString, ObjectLabel> live;
    const auto note
            = [&](const QString &object) { live.insert(object, objectLabel(m_project, object)); };
    for (const QString &id : m_project.partIds())
        note(id);
    for (const PlacedFixture &fixture : m_project.fixtures())
        note(fixture.id);
    for (const Pipe &pipe : m_project.pipes())
        note(pipe.id);
    for (const Line line : { Line::Cold, Line::Hot })
        note(riserId(line));
    for (const Joint &joint : m_project.joints())
        live.insert(joint.key, jointLabel(m_project, joint));
    m_labels.insert(live);

    for (int row = 0; row < m_entries.size(); ++row) {
        bool differs = false;
        for (auto it = m_entries[row].labels.begin(); it != m_entries[row].labels.end(); ++it) {
            const auto found = live.constFind(it.key());
            if (found != live.constEnd() && found.value() != it.value()) {
                it.value() = found.value();
                differs = true;
            }
        }
        if (differs)
            setLine(row);
    }
}

void EventLog::follow()
{
    if (m_following)
        m_table->scrollToBottom();
}
