// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tutorialcontroller.h"

#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/ringoverlay.h"
#include "app/sceneitems.h"
#include "app/theme.h"
#include "app/tutorialpanel.h"
#include "app/tutorialtext.h"
#include "core/tutorial.h"

#include <QAction>
#include <QDockWidget>
#include <QEvent>
#include <QGraphicsEllipseItem>
#include <QLineF>
#include <QMainWindow>
#include <QPen>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
#include <numbers>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
constexpr int kWaitTick = 50;    // ms of real time between steps of a wait
constexpr double kWaitPace = 60; // simulated s per step of a wait
static_assert(static_cast<int>(kWaitPace) % static_cast<int>(TutorialWaitStep) == 0,
              "a wait runs in whole TutorialWaitStep amounts, as on replay");
constexpr qreal kRingGap = 4;   // mm, from a ringed rect's corners to its ring
constexpr qreal kRingWidth = 3; // px at any zoom
constexpr qreal kRingZ = 3;     // above the parts, a lifted one and the pipe tool's ring

// An ellipse through the rect's corners is √2 times its size; the ring keeps kRingGap clear of
// them. Empty for an empty rect.
QRectF around(const QRectF &rect)
{
    if (rect.isEmpty())
        return {};
    const QSizeF half = rect.size() * (std::numbers::sqrt2 / 2) + QSizeF(kRingGap, kRingGap);
    return { rect.center() - QPointF(half.width(), half.height()), half * 2 };
}

QRectF circle(QPointF centre, qreal radius)
{
    return { centre - QPointF(radius, radius), QSizeF(2 * radius, 2 * radius) };
}

// Where a drop puts the part at the spot. A drop goes after the parts whose centres are above it,
// or left of it for a section (EditorScene::spotAt), so a part that goes between two others is
// ringed between their centres; elsewhere, where it will sit.
QRectF dropRect(const Project &project, const QString &type, const Spot &spot)
{
    QRectF rect = project.rectIfPlaced(type, spot);
    const PartType *part = project.catalog().part(type);
    if (!part || (part->mount != Mount::Line && part->mount != Mount::Manifold))
        return rect;
    const bool isLine = part->mount == Mount::Line;
    const QList<PlacedPart> &parts
            = isLine ? project.lineParts(spot.line) : project.manifold(spot.line);
    if (spot.index <= 0 || spot.index >= parts.size())
        return rect;
    const QPointF between = (project.partRect(parts.at(spot.index - 1).id).center()
                             + project.partRect(parts.at(spot.index).id).center())
            / 2;
    rect.moveCenter(isLine ? QPointF(rect.center().x(), between.y())
                           : QPointF(between.x(), rect.center().y()));
    return rect;
}
} // namespace

TutorialController::TutorialController(const TutorialParts &parts, QObject *parent)
    : QObject(parent)
    , m_parts(parts)
    , m_tutorial(new Tutorial(embeddedTutorial(), parts.project, parts.simulation, this))
    , m_waitTimer(new QTimer(this))
    , m_ringScene(&parts.scene)
    , m_overlay(new RingOverlay(&parts.window))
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
    connect(&scene, &EditorScene::selectionChangedTo, this, &TutorialController::layRings);
    connect(&parts.panel, &TutorialPanel::backClicked, this, [this] {
        dropGestures();
        start(m_tutorial->step() - 1);
    });
    connect(&parts.panel, &TutorialPanel::nextClicked, this, &TutorialController::next);
    connect(&parts.panel, &TutorialPanel::skipClicked, this, &TutorialController::skipRequested);
    connect(&parts.panel, &TutorialPanel::finishClicked, this,
            &TutorialController::finishRequested);
    connect(&parts.panel, &TutorialPanel::saveClicked, this, &TutorialController::saveRequested);
    connect(&parts.panel, &TutorialPanel::partsListClicked, this,
            &TutorialController::partsListRequested);
    parts.panel.installEventFilter(this); // its LanguageChange
}

// The window deletes its scene before its children.
TutorialController::~TutorialController()
{
    if (m_ringScene) {
        qDeleteAll(m_rings);
        keepInView({});
    }
    delete m_overlay;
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

// What the instruction names: the ring follows the pipe tool, a selected joint and a pump pick.
RingTargets TutorialController::ringTargets() const
{
    using Kind = TutorialAction::Kind;
    RingTargets targets;
    const TutorialAction *action = m_tutorial->nextAction();
    if (!action) {
        const bool last = m_tutorial->step() == m_tutorial->steps().size() - 1;
        targets.widgets = { last ? m_parts.panel.finishButton() : m_parts.panel.nextButton() };
        return targets;
    }
    const Project &project = m_parts.project;
    const EditorScene &scene = m_parts.scene;
    const auto id = [this](const QString &reference) { return m_tutorial->objectId(reference); };
    const auto port = [&](const QString &reference) {
        const std::optional<PortRef> ref = m_tutorial->portRef(reference);
        return ref ? circle(project.portPosition(ref->id, ref->port), EditorScene::PortRingRadius)
                   : QRectF();
    };
    const auto widget
            = [this](const QString &name) { return m_parts.window.findChild<QWidget *>(name); };
    switch (action->kind) {
    case Kind::Place:
        targets.paletteId = action->part;
        if (const std::optional<Spot> spot = m_tutorial->spot(*action))
            targets.scene = { around(dropRect(project, action->part, *spot)) };
        break;
    case Kind::PlaceFixture:
        targets.paletteId = action->part;
        targets.scene = { around(project.fixtureRectIfPlaced(action->part, action->x)) };
        break;
    case Kind::Remove:
        targets.scene = { around(project.partRect(id(action->target))) };
        break;
    case Kind::Reset:
        targets.scene = { around(project.partRect(id(u"controller"_s))) };
        break;
    case Kind::Fault:
        targets.scene = { around(project.fixtureRect(id(action->target))) };
        break;
    case Kind::Pipe: {
        const std::optional<PortRef> start = scene.pipeStart();
        if (!scene.pipeTool())
            targets.widgets = { toolButton(u"pipeAction"_s) };
        else if (start && start == m_tutorial->portRef(action->from))
            targets.scene = { port(action->to) };
        else
            targets.scene = { port(action->from) };
        break;
    }
    case Kind::Joint: {
        const QString key = m_tutorial->jointKey(action->from, action->to);
        const std::optional<Joint> joint = project.joint(key);
        if (!joint)
            break;
        if (!key.isEmpty() && scene.selectedJointKey() == key) {
            if (action->way && joint->way != *action->way) {
                targets.widgets = { widget(u"jointWayCombo"_s) };
                break;
            }
            const auto seal = std::ranges::find_if(joint->seals, [action](const Seal &s) {
                return s.kind == SealKind::Nut && !action->nutSealing.isEmpty()
                        && s.sealing != action->nutSealing;
            });
            if (seal != joint->seals.end()) {
                targets.widgets = { widget(u"sealCombo_%1"_s.arg(seal - joint->seals.begin())) };
                break;
            }
        }
        const qreal radius = QLineF(joint->from, joint->to).length() / 2 + kRingGap;
        targets.scene = { circle((joint->from + joint->to) / 2,
                                 std::max(radius, EditorScene::PortRingRadius)) };
        break;
    }
    case Kind::Valve:
        if (const PartItem *item = scene.partItem(id(action->target)))
            targets.scene = { around(item->mapRectToScene(item->handleTarget(action->outlet))) };
        break;
    case Kind::Switch:
        if (const PartItem *item = scene.partItem(id(action->target)))
            targets.scene = { around(item->mapRectToScene(item->buttonTarget())) };
        break;
    case Kind::Mop:
        if (const QList<Stretch> floor = m_parts.simulation.floor(); !floor.isEmpty())
            targets.scene
                    = { around(PuddleItem::clickArea(floor.first().left, floor.first().right)) };
        break;
    case Kind::NightPressure:
        targets.widgets = { toolButton(u"nightPressureAction"_s) };
        break;
    case Kind::PressureDrop:
        targets.widgets = { toolButton(u"pressureDropAction"_s) };
        break;
    case Kind::TestMode:
        targets.widgets = { toolButton(u"pressureTestAction"_s) };
        break;
    case Kind::Plug:
        targets.widgets = { widget(u"plugOutletsButton"_s) };
        break;
    case Kind::AttachPump:
        if (m_pumpPick)
            targets.scene = { port(action->target) };
        else
            targets.widgets = { widget(u"attachPumpButton"_s) };
        break;
    case Kind::DetachPump:
        targets.widgets = { widget(u"detachPumpButton"_s) };
        break;
    case Kind::Stroke:
        targets.widgets = { widget(u"pumpButton"_s) };
        break;
    case Kind::Release:
        targets.widgets = { widget(u"releaseButton"_s) };
        break;
    case Kind::OpenPartsList:
        targets.widgets = { m_parts.panel.partsListButton() };
        break;
    case Kind::Wait:
        break;
    }
    targets.scene.removeIf([](const QRectF &rect) { return rect.isEmpty(); });
    targets.widgets.removeAll(nullptr);
    return targets;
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
    const TutorialAction *action = m_tutorial->nextAction();
    m_parts.panel.showPartsListButton(action
                                      && action->kind == TutorialAction::Kind::OpenPartsList);
    layRings();
}

// New targets on the board come into view, and a ringed widget's dock comes to the front of the
// docks tabbed with it and its panel scrolls to it; the same targets again leave the learner's
// view, tabs and scrolling alone.
void TutorialController::layRings()
{
    const RingTargets targets = ringTargets();
    qDeleteAll(std::exchange(m_rings, {}));
    QRectF area;
    for (const QRectF &rect : targets.scene) {
        auto *ring = new QGraphicsEllipseItem(rect);
        ring->setData(PartItem::IdKey, u"tutorialRing"_s);
        ring->setZValue(kRingZ);
        ring->setAcceptedMouseButtons(Qt::NoButton);
        QPen pen(Theme::ringColor(), kRingWidth);
        pen.setCosmetic(true);
        ring->setPen(pen);
        m_parts.scene.addItem(ring);
        m_rings << ring;
        area |= ring->sceneBoundingRect();
    }
    if (targets.scene != m_ringRects) {
        m_ringRects = targets.scene;
        keepInView(area);
    }
    if (targets.widgets != m_ringWidgets) {
        m_ringWidgets = targets.widgets;
        for (QWidget *widget : targets.widgets) {
            QWidget *dock = widget;
            while (dock && !qobject_cast<QDockWidget *>(dock))
                dock = dock->parentWidget();
            if (dock
                && !m_parts.window.tabifiedDockWidgets(static_cast<QDockWidget *>(dock)).isEmpty())
                dock->raise();
            scrollTo(widget);
        }
    }
    m_overlay->setRings(targets.widgets, &m_parts.palette, targets.paletteId);
}

void TutorialController::scrollTo(QWidget *widget)
{
    for (QWidget *parent = widget->parentWidget(); parent; parent = parent->parentWidget()) {
        if (auto *scroll = qobject_cast<QScrollArea *>(parent)) {
            // Out of view, the widget comes in with room around it; just inside the viewport, Qt
            // leaves it there, so it also moves in far enough for its ring to show whole.
            const auto show = [scroll](QWidget *target) {
                scroll->ensureWidgetVisible(target);
                const int reach = RingOverlay::ringReach();
                const QPoint center = target->mapTo(scroll->widget(), target->rect().center());
                scroll->ensureVisible(center.x(), center.y(), target->width() / 2 + reach,
                                      target->height() / 2 + reach);
            };
            show(widget);
            // A dock just brought to the front, or a panel that just grew, is laid out on the
            // event loop: once it is, the widget is scrolled to where it has ended up.
            QTimer::singleShot(0, scroll, [show, target = QPointer(widget)] {
                if (target)
                    show(target);
            });
            return;
        }
    }
}

void TutorialController::keepInView(const QRectF &area)
{
    for (QGraphicsView *view : m_parts.scene.views()) {
        if (auto *canvas = qobject_cast<CanvasView *>(view))
            canvas->keepInView(area);
    }
}

QWidget *TutorialController::toolButton(const QString &action) const
{
    auto *act = m_parts.window.findChild<QAction *>(action);
    if (!act)
        return nullptr;
    for (const QToolBar *bar : m_parts.window.findChildren<QToolBar *>()) {
        if (QWidget *button = bar->widgetForAction(act))
            return button;
    }
    return nullptr;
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
    const TutorialAction *action = m_tutorial->nextAction();
    if (action && action->kind == TutorialAction::Kind::OpenPartsList) {
        emit partsListRequested(); // only the app can do it
    } else if (action) {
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
