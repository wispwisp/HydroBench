// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tutorialcontroller.h"

#include "app/editorscene.h"
#include "app/tutorialpanel.h"
#include "app/tutorialtext.h"
#include "core/tutorial.h"

#include <QEvent>
#include <QTimer>
#include <QUndoStack>

namespace {
constexpr int kWaitTick = 50;    // ms of real time between steps of a wait
constexpr double kWaitPace = 60; // simulated s per step of a wait
static_assert(static_cast<int>(kWaitPace) % static_cast<int>(TutorialWaitStep) == 0,
              "a wait runs in whole TutorialWaitStep amounts, as on replay");
} // namespace

TutorialController::TutorialController(const TutorialParts &parts, QObject *parent)
    : QObject(parent)
    , m_parts(parts)
    , m_tutorial(new Tutorial(embeddedTutorial(), parts.project, parts.simulation, this))
    , m_waitTimer(new QTimer(this))
{
    setObjectName(QStringLiteral("tutorialController"));
    m_waitTimer->setObjectName(QStringLiteral("tutorialWaitTimer"));
    m_waitTimer->setInterval(kWaitTick);
    connect(m_waitTimer, &QTimer::timeout, this, [this] {
        if (!m_tutorial->runWait(kWaitPace))
            m_waitTimer->stop(); // it gave up; Next still does the page
    });
    connect(m_tutorial, &Tutorial::progressed, this, &TutorialController::progressed);
    EditorScene &scene = parts.scene;
    connect(&scene, &EditorScene::pipeToolChanged, this, &TutorialController::pipeToolSwitched);
    connect(&scene, &EditorScene::pipeInstructionChanged, this, &TutorialController::refresh);
    connect(&scene, &EditorScene::pumpPickChanged, this, [this](bool on) {
        m_pumpPick = on;
        refresh();
    });
    connect(&scene, &EditorScene::jointSelectionChangedTo, this, &TutorialController::refresh);
    connect(&parts.panel, &TutorialPanel::backClicked, this, [this] {
        dropGestures();
        start(m_tutorial->step() - 1);
    });
    connect(&parts.panel, &TutorialPanel::nextClicked, this, &TutorialController::next);
    connect(&parts.panel, &TutorialPanel::skipClicked, this, &TutorialController::skipRequested);
    connect(&parts.panel, &TutorialPanel::finishClicked, this,
            &TutorialController::finishRequested);
    connect(&parts.panel, &TutorialPanel::saveClicked, this, &TutorialController::saveRequested);
    parts.panel.installEventFilter(this); // its LanguageChange
}

// goTo() shows the page through progressed().
void TutorialController::start(int step)
{
    m_waitTimer->stop();
    m_saved = false;
    emit rebuilding();
    m_tutorial->goTo(step);
    m_parts.undoStack.clear();
    emit stepChanged(step);
}

Tutorial &TutorialController::tutorial()
{
    return *m_tutorial;
}

QString TutorialController::instruction() const
{
    if (const TutorialAction *action = m_tutorial->nextAction()) {
        const EditorScene &scene = m_parts.scene;
        const std::optional<PortRef> start = scene.pipeStart();
        const EditorState state{
            .pipeTool = scene.pipeTool(),
            .pipeStarted = start && start == m_tutorial->portRef(action->from),
            .pumpPick = m_pumpPick,
            .selectedJoint = scene.selectedJointKey(),
        };
        return instructionText(*m_tutorial, m_parts.project, *action, state);
    }
    return doneInstruction();
}

// On a done page the refusal points at Next, where the panel shows the page's result.
QString TutorialController::refusal(const UserAction &action)
{
    QString next;
    if (m_tutorial->isStepDone()) {
        const QList<TutorialStep> &steps = m_tutorial->steps();
        const int step = m_tutorial->step();
        next = doneText(steps.at(step).ending, step == steps.size() - 1);
    } else {
        next = instruction();
    }
    return refusalText(m_tutorial->check(action), next, m_parts.project.catalog());
}

bool TutorialController::savedHere() const
{
    return m_saved;
}

void TutorialController::markSaved()
{
    m_saved = true;
}

void TutorialController::stopWaiting()
{
    m_waitTimer->stop();
    disconnect(m_tutorial, nullptr, this, nullptr);
    disconnect(&m_parts.scene, nullptr, this, nullptr);
}

bool TutorialController::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        refresh();
    return QObject::eventFilter(watched, event);
}

QString TutorialController::doneInstruction() const
{
    const QList<TutorialStep> &steps = m_tutorial->steps();
    const int step = m_tutorial->step();
    const TutorialStep &current = steps.at(step);
    if (!current.result.isEmpty())
        return tutorialText(current.result);
    return doneText(current.ending, step == steps.size() - 1);
}

// The wait timer runs while a wait is next; the pipe tool goes off where no pipe is.
void TutorialController::progressed()
{
    const TutorialAction *action = m_tutorial->nextAction();
    if (action && action->kind != TutorialAction::Kind::Pipe && m_parts.scene.pipeTool())
        m_parts.scene.setPipeTool(false);
    if (!m_tutorial->isWaiting())
        m_waitTimer->stop();
    else if (!m_waitTimer->isActive())
        m_waitTimer->start();
    refresh();
}

void TutorialController::refresh()
{
    const QList<TutorialStep> &steps = m_tutorial->steps();
    const int step = m_tutorial->step();
    // The page number of the ending ahead: the stopping page on the main path, then the last.
    const auto ending = std::find_if(steps.begin() + step, steps.end(),
                                     [](const TutorialStep &s) { return s.ending; });
    const TutorialStep &current = steps.at(step);
    m_parts.panel.setStep(step, static_cast<int>(ending - steps.begin()) + 1,
                          tutorialText(current.title), tutorialText(current.text), instruction(),
                          current.ending, step == steps.size() - 1);
}

// A pipe started, or a port being picked for the pump, goes with the page it was for.
void TutorialController::dropGestures()
{
    if (m_parts.scene.pipeStart())
        m_parts.scene.escapePipeTool(); // the tool stays on
    m_parts.scene.cancelPumpPick();
}

// Next does what is left of a page first, so that its result is seen, and goes on after.
void TutorialController::next()
{
    dropGestures();
    if (!m_tutorial->isStepDone()) {
        m_waitTimer->stop();
        m_tutorial->finishStep();
    } else {
        start(m_tutorial->step() + 1);
    }
}

// Turned on where the next item isn't a pipe, the tool goes off again: with it on, a click on a
// valve or a fixture switches nothing. The status bar says why.
void TutorialController::pipeToolSwitched(bool on)
{
    const TutorialAction *action = m_tutorial->nextAction();
    if (on && action && action->kind != TutorialAction::Kind::Pipe) {
        m_parts.scene.setPipeTool(false); // refreshes
        emit hint(
                refusalText({ Refusal::Reason::NotNow }, instruction(), m_parts.project.catalog()));
        return;
    }
    refresh();
}
