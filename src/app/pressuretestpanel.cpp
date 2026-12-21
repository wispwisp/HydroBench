// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pressuretestpanel.h"

#include "app/conditiontext.h"
#include "app/editor.h"
#include "app/pressuretesttext.h"
#include "app/readings.h"
#include "app/valuerow.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"

#include <QCheckBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>

#include <cmath>
#include <initializer_list>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
QLabel *makeLabel(const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QPushButton *makeButton(const QString &objectName, QWidget *parent)
{
    auto *button = new QPushButton(parent);
    button->setObjectName(objectName);
    return button;
}

// "30:00" for 1800 s, the seconds rounded up.
QString clockText(double seconds)
{
    const int whole = static_cast<int>(std::ceil(seconds));
    return u"%1:%2"_s.arg(whole / 60).arg(whole % 60, 2, 10, QLatin1Char('0'));
}
} // namespace

PressureTestPanel::PressureTestPanel(Project &project, Simulation &simulation, Editor &editor,
                                     QWidget *parent)
    : QWidget(parent)
    , m_project(project)
    , m_simulation(simulation)
    , m_editor(editor)
{
    setObjectName(u"pressureTestPanel"_s);
    m_title = makeLabel(u"testTitleLabel"_s, this);
    QFont bold = m_title->font();
    bold.setBold(true);
    m_title->setFont(bold);

    // Each check's box beside its text, and what is left under the text. A check box's own text
    // would not wrap, and would widen the dock.
    auto *checks = new QGridLayout;
    checks->setColumnStretch(1, 1);
    int row = 0;
    const auto addCheck = [&](const QString &name, bool withDetail) {
        Check check;
        check.box = new QCheckBox(this);
        check.box->setObjectName(name);
        // The unit ticks it, never the user.
        check.box->setAttribute(Qt::WA_TransparentForMouseEvents);
        check.box->setFocusPolicy(Qt::NoFocus);
        check.text = makeLabel(QString(), this);
        checks->addWidget(check.box, row, 0, Qt::AlignTop);
        checks->addWidget(check.text, row++, 1);
        if (withDetail) {
            check.detail = makeLabel(name + u"Detail"_s, this);
            checks->addWidget(check.detail, row++, 1);
        }
        return check;
    };
    m_meterCheck = addCheck(u"meterCheck"_s, true);
    m_portsCheck = addCheck(u"portsCheck"_s, true);
    m_inletsCheck = addCheck(u"inletsCheck"_s, true);
    m_outletsCheck = addCheck(u"outletsCheck"_s, false);
    m_plugOutlets = makeButton(u"plugOutletsButton"_s, this);
    checks->addWidget(m_plugOutlets, row, 1);

    m_ratedBelow = makeLabel(u"ratedBelowLabel"_s, this);
    m_attachPump = makeButton(u"attachPumpButton"_s, this);
    m_pumpLabel = makeLabel(u"pumpLabel"_s, this);
    m_needle = makeLabel(u"needleLabel"_s, this);
    m_needle->setWordWrap(false);
    auto *pumpRow = new QHBoxLayout;
    pumpRow->addWidget(m_pumpLabel, 1);
    pumpRow->addWidget(m_needle);
    m_pump = makeButton(u"pumpButton"_s, this);
    m_release = makeButton(u"releaseButton"_s, this);
    auto *strokeRow = new QHBoxLayout;
    strokeRow->addWidget(m_pump);
    strokeRow->addWidget(m_release);
    m_detachPump = makeButton(u"detachPumpButton"_s, this);
    m_stage = makeLabel(u"stageLabel"_s, this);
    m_timeLeft = makeLabel(u"timeLeftLabel"_s, this);
    m_result = makeLabel(u"resultLabel"_s, this);
    m_engineeringHeading = makeLabel(u"testEngineeringHeading"_s, this);
    m_engineeringHeading->setFont(bold);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_title);
    layout->addLayout(checks);
    layout->addWidget(m_ratedBelow);
    layout->addWidget(m_attachPump);
    layout->addLayout(pumpRow);
    layout->addLayout(strokeRow);
    layout->addWidget(m_detachPump);
    layout->addWidget(m_stage);
    layout->addWidget(m_timeLeft);
    layout->addWidget(m_result);
    layout->addWidget(m_engineeringHeading);
    const auto addValue = [&](EngineeringValue value) {
        auto *valueRow = new ValueRow(value, this);
        layout->addWidget(valueRow);
        connect(valueRow, &ValueRow::committed, this, &PressureTestPanel::sendTypedValues);
        return valueRow;
    };
    m_testPressure = addValue(EngineeringValue::TestPressure);
    m_workingPressure = addValue(EngineeringValue::WorkingPressure);
    m_holdMinutes = addValue(EngineeringValue::HoldMinutes);
    layout->addStretch();

    // A button asks the gate and the test's own rules first; a refusal changes nothing.
    const auto act
            = [this](QPushButton *button, UserAction::Kind kind, bool (Simulation::*call)()) {
                  connect(button, &QPushButton::clicked, this, [this, kind, call] {
                      if (m_editor.allowed({ .kind = kind }))
                          (m_simulation.*call)();
                  });
              };
    act(m_plugOutlets, UserAction::Kind::PlugOutlets, &Simulation::plugOutlets);
    act(m_pump, UserAction::Kind::Stroke, &Simulation::stroke);
    act(m_release, UserAction::Kind::Release, &Simulation::release);
    act(m_detachPump, UserAction::Kind::DetachPump, &Simulation::detachPump);
    connect(m_attachPump, &QPushButton::clicked, this, [this] {
        if (m_editor.allowed({ .kind = UserAction::Kind::AttachPump }))
            emit attachPumpPressed();
    });
    connect(&m_simulation, &Simulation::solved, this, &PressureTestPanel::refresh);
    connect(&m_simulation, &Simulation::advanced, this, &PressureTestPanel::refresh);
    connect(&m_project, &Project::changed, this, &PressureTestPanel::refresh);
    connect(&m_project, &Project::changed, this, &PressureTestPanel::refreshValues);
    // Another unit ends the mode in its first solve, before that changed() gets here. That hides
    // the panel, which sends the focused field: by then it must not hold the last unit's number.
    connect(&m_project, &Project::replaced, this, &PressureTestPanel::refreshValues);
    refreshValues();
    refresh();
}

void PressureTestPanel::sendTypedValues()
{
    // Read before anything is sent: sending one value fills every field again from the unit.
    double test = m_testPressure->typed();
    double working = m_workingPressure->typed();
    const double minutes = m_holdMinutes->typed();
    // The working pressure can't be above the test pressure. The one just typed stops at the other,
    // and the working one if both were.
    if (working > test) {
        if (showsTheSame(EngineeringValue::WorkingPressure, working,
                         testValue(EngineeringValue::WorkingPressure)))
            test = working;
        else
            working = test;
    }
    // The test pressure twice: one below the unit's working pressure fits only once that is down.
    for (const auto &[value, x] : { std::pair{ EngineeringValue::TestPressure, test },
                                    std::pair{ EngineeringValue::WorkingPressure, working },
                                    std::pair{ EngineeringValue::TestPressure, test },
                                    std::pair{ EngineeringValue::HoldMinutes, minutes } })
        m_editor.setValue(pressureTestId(), value, x);
    refreshValues();
}

void PressureTestPanel::setEngineeringDetails(bool shown)
{
    sendTypedValues();
    m_engineeringDetails = shown;
    refreshValues();
}

void PressureTestPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        refreshValues();
        refresh();
    }
    QWidget::changeEvent(event);
}

void PressureTestPanel::refresh()
{
    // Hidden outside the mode; the solve that turns it on brings the panel up to date.
    if (!m_simulation.isTestMode())
        return;
    if (!m_simulation.pump())
        m_title->setText(tr("Pressure test"));
    else
        m_title->setText(m_simulation.pumpLine() == Line::Cold ? tr("Pressure test: cold line")
                                                               : tr("Pressure test: hot line"));
    refreshChecks();
    refreshPump();
    refreshStage();
    // Showing a widget lays the panel out at once, hiding one only later: lay it out now, so that
    // no row is cut off or sits below hidden ones until then.
    layout()->activate();
}

void PressureTestPanel::refreshChecks()
{
    const TestChecks checks = m_simulation.testChecks();
    const auto show = [](Check &check, const QString &text, const QStringList &left) {
        check.box->setChecked(left.isEmpty());
        check.text->setText(text);
        check.detail->setText(left.join(u'\n'));
        check.detail->setVisible(!left.isEmpty());
    };
    QStringList meters;
    if (!checks.meters.isEmpty())
        meters << tr("Still fitted: %1").arg(designations(checks.meters));
    QStringList ports;
    if (!checks.fitted.isEmpty())
        ports << tr("Still fitted: %1").arg(designations(checks.fitted));
    if (!checks.open.isEmpty()) {
        QStringList ids;
        for (const PortRef &port : checks.open)
            ids << port.id;
        ports << tr("Open ports: %1").arg(designations(ids));
    }
    QStringList lines;
    for (const Line line : checks.openLines)
        lines << (line == Line::Cold ? tr("The cold line is open to its riser")
                                     : tr("The hot line is open to its riser"));
    show(m_meterCheck, tr("Meter swapped for the spacer"), meters);
    show(m_portsCheck, tr("Gauges and arrestors off, ports plugged"), ports);
    show(m_inletsCheck, tr("Inlet valves closed"), lines);
    m_outletsCheck.box->setChecked(checks.plugged);
    m_outletsCheck.text->setText(tr("Fixture outlets plugged"));
    m_plugOutlets->setText(tr("Plug the outlets"));
    m_plugOutlets->setVisible(!checks.plugged);
}

void PressureTestPanel::refreshPump()
{
    const std::optional<PortRef> pump = m_simulation.pump();
    // A warning before pumping, and a build and a solve each time: not asked in the stages.
    const TestStage stage = m_simulation.testStage();
    const double pumped = pumpedTo(testValue(EngineeringValue::TestPressure));
    const QStringList rated = stage == TestStage::None || stage == TestStage::Pumping
            ? m_simulation.ratedBelow(pumped) // empty without a pump
            : QStringList();
    m_ratedBelow->setText(tr("At %1 these would be above their rating: %2")
                                  .arg(pressureText(pumped), designations(rated)));
    m_ratedBelow->setVisible(!rated.isEmpty());
    m_attachPump->setText(tr("Attach the pump"));
    m_attachPump->setVisible(!pump);
    m_pump->setText(tr("Pump"));
    m_release->setText(tr("Release"));
    m_detachPump->setText(tr("Take off the pump"));
    for (QWidget *widget :
         std::initializer_list<QWidget *>{ m_pumpLabel, m_needle, m_pump, m_release, m_detachPump })
        widget->setVisible(pump.has_value());
    if (!pump)
        return;
    m_pumpLabel->setText(tr("Pump on %1").arg(m_project.designation(pump->id)));
    m_needle->setText(pressureText(m_simulation.needle()));
}

void PressureTestPanel::refreshStage()
{
    const TestStage stage = m_simulation.testStage();
    const QString test = pressureText(testValue(EngineeringValue::TestPressure));
    const QString working = pressureText(testValue(EngineeringValue::WorkingPressure));
    QString text;
    switch (stage) {
    case TestStage::None:
    case TestStage::Pumping:
        text = tr("Pump to %1").arg(test);
        break;
    case TestStage::Holding:
        text = tr("Stage 1 of 2: hold at %1").arg(test);
        break;
    case TestStage::Lowering:
        text = tr("Let the pressure down to %1").arg(working);
        break;
    case TestStage::Working:
        text = tr("Stage 2 of 2: hold at %1").arg(working);
        break;
    case TestStage::Done:
        break;
    }
    m_stage->setText(text);
    m_stage->setVisible(m_simulation.pump().has_value() && !text.isEmpty());
    m_timeLeft->setText(tr("%1 left").arg(clockText(m_simulation.stageTimeLeft())));
    m_timeLeft->setVisible(stage == TestStage::Holding || stage == TestStage::Working);
    m_result->setText(stage == TestStage::Done ? resultText() : QString());
    m_result->setVisible(stage == TestStage::Done);
}

void PressureTestPanel::refreshValues()
{
    m_testPressure->setLimits(testValue(EngineeringValue::WorkingPressure),
                              valueSpec(EngineeringValue::TestPressure).max);
    m_workingPressure->setLimits(valueSpec(EngineeringValue::WorkingPressure).min,
                                 testValue(EngineeringValue::TestPressure));
    m_engineeringHeading->setText(tr("Engineering"));
    m_engineeringHeading->setVisible(m_engineeringDetails);
    const std::initializer_list<ValueRow *> rows{ m_testPressure, m_workingPressure,
                                                  m_holdMinutes };
    for (ValueRow *row : rows)
        row->showValue(testValue(row->value()),
                       m_project.defaultValue(pressureTestId(), row->value()));
    // Hiding the focused field sends it: only now, with the unit's numbers in all of them.
    for (ValueRow *row : rows)
        row->setVisible(m_engineeringDetails);
    layout()->activate(); // as in refresh()
}

double PressureTestPanel::testValue(EngineeringValue value) const
{
    return m_project.value(pressureTestId(), value);
}

QString PressureTestPanel::resultText() const
{
    const TestResult result = m_simulation.testResult();
    QStringList lines{ result.passed() ? tr("Passed") : tr("Failed") };
    for (const Leak &leak : result.leaks)
        lines << u"  "_s + leakText(m_project, m_simulation, leak);
    lines << tr("Sections");
    for (const TestSection &section : result.sections)
        lines << u"  %1: %2"_s.arg(sectionName(m_project, section, result.line),
                                   section.highest > 0 ? pressureText(section.highest)
                                                       : tr("untested"));
    QStringList untested;
    for (const QString &id : result.untestedParts)
        untested << m_project.designation(id);
    for (const QString &id : result.untestedPipes)
        untested << testPipeName(m_project, id);
    if (!untested.isEmpty())
        lines << tr("Untested: %1").arg(untested.join(u", "_s));
    lines << (result.line == Line::Cold ? tr("Hot line: untested") : tr("Cold line: untested"));
    return lines.join(u'\n');
}

QString PressureTestPanel::designations(const QStringList &ids) const
{
    QStringList names;
    for (const QString &id : ids) {
        const QString name = ::objectName(m_project, id);
        if (!names.contains(name))
            names << name;
    }
    return names.join(u", "_s);
}
