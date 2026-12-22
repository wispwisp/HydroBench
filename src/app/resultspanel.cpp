// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/resultspanel.h"

#include "app/eventlog.h"
#include "app/resultstable.h"

#include <QCoreApplication>
#include <QHeaderView>
#include <QScrollBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace Qt::StringLiterals;

ResultsPanel::ResultsPanel(const Project &project, const Simulation &simulation, QWidget *parent)
    : QWidget(parent)
    , m_tabs(new QTabWidget(this))
    , m_table(new ResultsTable(project, simulation))
    , m_log(new EventLog(project, simulation))
{
    m_tabs->setObjectName(u"resultsTabs"_s);
    m_tabs->addTab(m_table, {});
    m_tabs->addTab(m_log, {});
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_tabs);
    retranslate();
    connect(m_table, &ResultsTable::objectClicked, this, &ResultsPanel::objectClicked);
    connect(m_log, &EventLog::objectClicked, this, &ResultsPanel::objectClicked);
}

QSize ResultsPanel::sizeHint() const
{
    // The sideways bar shows whenever the panel is narrower than the table's columns, as under
    // the board it often is.
    const int body = m_table->horizontalHeader()->sizeHint().height()
            + 7 * m_table->verticalHeader()->defaultSectionSize()
            + m_table->horizontalScrollBar()->sizeHint().height() + 2 * m_table->frameWidth();
    // The tab widget's own share: its tabs and the frame around a page.
    const int pages = std::max(m_table->sizeHint().height(), m_log->sizeHint().height());
    return { QWidget::sizeHint().width(), m_tabs->sizeHint().height() - pages + body };
}

void ResultsPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

void ResultsPanel::retranslate()
{
    m_tabs->setTabText(0, QCoreApplication::translate("ResultsPanel", "Table"));
    m_tabs->setTabText(1, QCoreApplication::translate("ResultsPanel", "Log"));
}
