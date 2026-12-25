// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editorscene.h"

#include "app/conditiontext.h"
#include "app/editor.h"
#include "app/objectlabel.h"
#include "app/palettewidget.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/simulation.h"
#include "core/useraction.h"

#include <QActionGroup>
#include <QApplication>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsSceneDragDropEvent>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QLineF>
#include <QMenu>
#include <QMimeData>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
constexpr qreal kSceneMargin = 1000; // room to pan around the board
constexpr qreal kPreviewOpacity = 0.6;
constexpr double kPortReach = 14; // mm: a press this close to a port is on it
constexpr qreal kPortRingWidth = 3;
constexpr qreal kPipePreviewWidth = 3;
constexpr int kGaugeJump = 1000; // ms of real time a gauge shows a knock's peak
constexpr qreal kPourOffset = 4; // mm, a leak label's top-left from where it leaks, right and below
const QColor kPourColor(0xE0, 0x40, 0x40); // the no-fit red
constexpr qreal kPipeToolZ = 2;            // the ring and the line, above a lifted part
// Drops and leak labels: over the placed parts, even one made after them, and under a lifted one.
constexpr qreal kLeakZ = (PartItem::PlacedZ + PartItem::LiftedZ) / 2;
constexpr qreal kPluggedOpacity = 0.4; // a fixture disconnected for the pressure test
constexpr qreal kTextClearance = 1;    // mm, the printed board edge stops this short of a text
// mm, between the pump with its reading and the part it is on with its labels
constexpr qreal kPumpGap = 12;
constexpr qreal kPumpStep = 10; // mm, out along its side while it would cover a part or a joint
constexpr qreal kPumpOutletY = 52.5;       // mm, the hose's height in the pump's picture
constexpr double kPumpScale = 60;          // bar, the full scale of the pump's own gauge
constexpr qreal kHoseWidth = 4;            // mm
constexpr qreal kHoseDrop = 40;            // mm, straight down from a port facing down
const QColor kHoseColor(0x1e, 0x22, 0x26); // rubber, as the pictures' outlines

Line lineAt(double x)
{
    return x < Board::ColdManifoldLimit ? Line::Cold : Line::Hot;
}

// The part type a palette drag carries, or nullptr.
const PartType *draggedPart(const Catalog &catalog, const QMimeData *data)
{
    const QString format = QString::fromLatin1(PaletteWidget::PartMimeType);
    if (!data || !data->hasFormat(format))
        return nullptr;
    return catalog.part(QString::fromUtf8(data->data(format)));
}

// The fixture type a palette drag carries, or nullptr.
const FixtureType *draggedFixture(const Catalog &catalog, const QMimeData *data)
{
    const QString format = QString::fromLatin1(PaletteWidget::FixtureMimeType);
    if (!data || !data->hasFormat(format))
        return nullptr;
    return catalog.fixture(QString::fromUtf8(data->data(format)));
}

// From the point to the nearest point of the polyline.
double distanceToRoute(const QList<QPointF> &route, QPointF point)
{
    double nearest = std::numeric_limits<double>::infinity();
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QPointF from = route[i - 1];
        const QPointF along = route[i] - from;
        const double lengthSquared = QPointF::dotProduct(along, along);
        const double t = lengthSquared > 0
                ? std::clamp(QPointF::dotProduct(point - from, along) / lengthSquared, 0.0, 1.0)
                : 0.0;
        nearest = std::min(nearest, QLineF(point, from + along * t).length());
    }
    return nearest;
}

// The rect moved down below every taken rect it would cover.
QRectF clearOf(QRectF rect, const QList<QRectF> &taken)
{
    for (auto other = taken.cbegin(); other != taken.cend();) {
        if (other->intersects(rect)) {
            rect.moveTop(other->bottom());
            other = taken.cbegin();
        } else {
            ++other;
        }
    }
    return rect;
}

// The host of the nearest taken side port within reach, so that the model can say the port is
// taken; "" if none.
QString takenSideHostNear(const Project &project, QPointF point)
{
    QString nearest;
    double reach = Board::SideHostReach;
    for (const Line line : { Line::Cold, Line::Hot }) {
        for (const PlacedPart &host : project.lineParts(line)) {
            if (!project.sidePart(host.id))
                continue;
            const double distance = QLineF(project.portPosition(host.id, u"side"), point).length();
            if (distance <= reach) {
                reach = distance;
                nearest = host.id;
            }
        }
    }
    return nearest;
}
} // namespace

EditorScene::EditorScene(Project &project, Editor &editor, Simulation &simulation, QObject *parent,
                         SceneLook look)
    : QGraphicsScene(parent)
    , m_project(project)
    , m_editor(editor)
    , m_simulation(simulation)
    , m_board(new BoardItem)
    , m_look(look)
{
    m_board->setPrinted(look == SceneLook::Print);
    m_board->setZValue(-1);
    addItem(m_board);
    setSceneRect(boardRect().adjusted(-kSceneMargin, -kSceneMargin, kSceneMargin, kSceneMargin));
    m_pipeSystem = m_project.catalog().pipes.value(0).id;
    m_portRing = new QGraphicsEllipseItem(-PortRingRadius, -PortRingRadius, 2 * PortRingRadius,
                                          2 * PortRingRadius);
    m_pipePreview = new QGraphicsLineItem;
    const auto addOverlay = [this](QGraphicsItem *overlay, const QString &id) {
        overlay->setData(PartItem::IdKey, id);
        overlay->setZValue(kPipeToolZ);
        overlay->setAcceptedMouseButtons(Qt::NoButton);
        overlay->hide();
        addItem(overlay);
    };
    addOverlay(m_portRing, QStringLiteral("portRing"));
    addOverlay(m_pipePreview, QStringLiteral("pipePreview"));
    m_faultActions = new QActionGroup(this);
    for (const QString &name : { u"noFaultAction"_s, u"burstHoseAction"_s, u"dripAction"_s }) {
        QAction *action = m_faultActions->addAction(QString());
        action->setObjectName(name);
        action->setCheckable(true);
    }
    // The fixture right-clicked is the one selected.
    connect(m_faultActions, &QActionGroup::triggered, this, [this](QAction *action) {
        const auto fault = FixtureFault(m_faultActions->actions().indexOf(action));
        // The fault it already has would change nothing, so the gate isn't asked (ADR 0018).
        if (fault == m_simulation.fault(m_selectedId))
            return;
        if (m_editor.allowed(
                    { .kind = UserAction::Kind::SetFault, .id = m_selectedId, .fault = fault }))
            m_simulation.setFault(m_selectedId, fault);
    });
    m_cleanStrainerAction = new QAction(this);
    m_cleanStrainerAction->setObjectName(u"cleanStrainerAction"_s);
    m_flushStrainerAction = new QAction(this);
    m_flushStrainerAction->setObjectName(u"flushStrainerAction"_s);
    for (QAction *action : { m_cleanStrainerAction, m_flushStrainerAction }) {
        connect(action, &QAction::triggered, this, [this] {
            if (m_editor.allowed({ .kind = UserAction::Kind::CleanStrainer, .id = m_selectedId }))
                m_simulation.cleanStrainer(m_selectedId);
        });
    }
    m_replaceAction = new QAction(this);
    m_replaceAction->setObjectName(u"replaceAction"_s);
    connect(m_replaceAction, &QAction::triggered, this, [this] {
        const QString object = brokenSelection();
        if (object.isEmpty()
            || !m_editor.allowed({ .kind = UserAction::Kind::Replace, .id = object }))
            return;
        m_simulation.replaceBroken(object);
        if (m_simulation.breakOf(object))
            emit hint(brokeAgainText(m_project, m_simulation, { object }));
    });
    m_replaceAllAction = new QAction(this);
    m_replaceAllAction->setObjectName(u"replaceAllAction"_s);
    connect(m_replaceAllAction, &QAction::triggered, this, [this] {
        if (!m_editor.allowed({ .kind = UserAction::Kind::Replace }))
            return;
        m_simulation.replaceAllBroken();
        if (const QStringList again = m_simulation.broken(); !again.isEmpty())
            emit hint(brokeAgainText(m_project, m_simulation, again));
    });
    m_gaugeJumpTimer = new QTimer(this);
    m_gaugeJumpTimer->setObjectName(u"gaugeJumpTimer"_s);
    m_gaugeJumpTimer->setSingleShot(true);
    m_gaugeJumpTimer->setInterval(kGaugeJump);
    connect(m_gaugeJumpTimer, &QTimer::timeout, this, [this] {
        m_gaugeJump.clear();
        showWater();
    });
    // A knock's peak belongs to the water before: a new or opened unit, whose ids may be the old
    // ones, starts without it.
    connect(&m_project, &Project::replaced, this, [this] {
        m_gaugeJump.clear();
        m_gaugeJumpTimer->stop();
    });
    connect(&m_project, &Project::changed, this, &EditorScene::sync);
    // The page is the design: the print look never shows the water.
    if (look == SceneLook::Screen) {
        connect(&m_simulation, &Simulation::solved, this, &EditorScene::showWater);
        connect(&m_simulation, &Simulation::advanced, this, &EditorScene::showWater);
    }
    retranslate();
    sync();
}

SceneLook EditorScene::look() const
{
    return m_look;
}

QRectF EditorScene::boardRect() const
{
    QRectF rect(0, 0, Board::Width, Board::FloorBandBottom);
    for (const PlacedFixture &fixture : m_project.fixtures())
        rect |= m_project.fixtureRect(fixture.id);
    return rect;
}

QString EditorScene::selectedPartId() const
{
    return m_selectedId;
}

const PartItem *EditorScene::partItem(QStringView id) const
{
    return m_parts.value(id.toString());
}

void EditorScene::select(const QString &id)
{
    if (id == m_selectedId || (!id.isEmpty() && !m_parts.contains(id)))
        return;
    if (!id.isEmpty()) {
        selectJoint({});
        selectPipe({});
        selectRiser({});
    }
    if (PartItem *previous = m_parts.value(m_selectedId))
        previous->setSelectedLook(false);
    m_selectedId = id;
    if (PartItem *item = m_parts.value(id))
        item->setSelectedLook(true);
    emit selectionChangedTo(id);
}

QString EditorScene::selectedJointKey() const
{
    return m_selectedJoint;
}

void EditorScene::selectJoint(const QString &key)
{
    if (key == m_selectedJoint || (!key.isEmpty() && !m_joints.contains(key)))
        return;
    if (!key.isEmpty()) {
        select({});
        selectPipe({});
        selectRiser({});
    }
    if (JointItem *previous = m_joints.value(m_selectedJoint))
        previous->setSelectedLook(false);
    m_selectedJoint = key;
    if (JointItem *item = m_joints.value(key))
        item->setSelectedLook(true);
    emit jointSelectionChangedTo(key);
}

QString EditorScene::selectedPipeId() const
{
    return m_selectedPipe;
}

void EditorScene::selectPipe(const QString &id)
{
    if (id == m_selectedPipe || (!id.isEmpty() && !m_pipes.contains(id)))
        return;
    if (!id.isEmpty()) {
        select({});
        selectJoint({});
        selectRiser({});
    }
    if (PipeItem *previous = m_pipes.value(m_selectedPipe))
        previous->setSelectedLook(false);
    m_selectedPipe = id;
    if (PipeItem *item = m_pipes.value(id))
        item->setSelectedLook(true);
    emit pipeSelectionChangedTo(id);
}

void EditorScene::setRisersSelectable(bool on)
{
    m_risersSelectable = on;
    if (!on)
        selectRiser({});
}

QString EditorScene::selectedRiserId() const
{
    return m_selectedRiser;
}

void EditorScene::selectRiser(const QString &id)
{
    const std::optional<Line> line = id == riserId(Line::Cold) ? std::optional(Line::Cold)
            : id == riserId(Line::Hot)                         ? std::optional(Line::Hot)
                                                               : std::nullopt;
    if (id == m_selectedRiser || (!id.isEmpty() && !line))
        return;
    if (!id.isEmpty()) {
        select({});
        selectJoint({});
        selectPipe({});
    }
    m_selectedRiser = id;
    m_board->setSelectedRiser(line);
    emit riserSelectionChangedTo(id);
}

void EditorScene::selectObject(const QString &object)
{
    if (m_pipeTool)
        return;
    if (m_parts.contains(object))
        select(object);
    else if (m_pipes.contains(object))
        selectPipe(object);
    else if (m_joints.contains(object))
        selectJoint(object);
    else if (m_risersSelectable && (object == riserId(Line::Cold) || object == riserId(Line::Hot)))
        selectRiser(object);
}

std::optional<Spot> EditorScene::spotAt(const QString &type, QPointF centre, QStringView movingId,
                                        Placement *whyNot) const
{
    const auto noSpot = [whyNot](Placement reason) -> std::optional<Spot> {
        if (whyNot)
            *whyNot = reason;
        return std::nullopt;
    };
    const PartType *part = m_project.catalog().part(type);
    if (!part)
        return noSpot(Placement::Invalid);
    const bool onBoard = QRectF(0, 0, Board::Width, Board::Height).contains(centre);
    const Line line = lineAt(centre.x());
    switch (part->mount) {
    case Mount::Line:
    case Mount::Manifold: {
        if (!onBoard)
            return noSpot(Placement::Outside);
        // The parts above the point, or the sections left of it, come before the new one.
        const bool isLine = part->mount == Mount::Line;
        int index = 0;
        for (const PlacedPart &other :
             isLine ? m_project.lineParts(line) : m_project.manifold(line)) {
            const QPointF middle = m_project.partRect(other.id).center();
            if (other.id != movingId
                && (isLine ? middle.y() < centre.y() : middle.x() < centre.x()))
                ++index;
        }
        return Spot{ .line = line, .index = index };
    }
    case Mount::ManifoldEnd:
        if (!onBoard)
            return noSpot(Placement::Outside);
        return Spot{ .line = line };
    case Mount::Side: {
        const QStringList hosts = m_project.sideHostsNear(centre, movingId);
        if (!hosts.isEmpty())
            return Spot{ .host = hosts.first() };
        if (const QString taken = takenSideHostNear(m_project, centre); !taken.isEmpty())
            return Spot{ .host = taken };
        return noSpot(onBoard ? Placement::NoSidePort : Placement::Outside);
    }
    case Mount::Board:
        if (!onBoard)
            return noSpot(Placement::Outside);
        return Spot{};
    case Mount::Floor: {
        const QRectF band(Board::FloorLeft, Board::FloorBandTop,
                          Board::FloorRight - Board::FloorLeft,
                          Board::FloorBandBottom - Board::FloorBandTop);
        if (!band.contains(centre))
            return noSpot(Placement::OffFloor);
        const double width = part->size.width();
        return Spot{ .x = std::clamp(centre.x() - width / 2, Board::FloorLeft,
                                     Board::FloorRight - width) };
    }
    }
    return noSpot(Placement::Invalid);
}

double EditorScene::fixtureXAt(const QString &type, QPointF centre) const
{
    const FixtureType *fixture = m_project.catalog().fixture(type);
    const double width = fixture ? fixture->size.width() : 0;
    return std::clamp(centre.x() - width / 2, Board::FloorLeft, Board::FloorRight - width);
}

// Moves never start under the tool, and one whose release never arrived must not go on under it.
void EditorScene::setPipeTool(bool on)
{
    if (on == m_pipeTool)
        return;
    if (on)
        cancelPumpPick();
    m_pipeTool = on;
    m_pipeStart.reset();
    m_cursorOnCanvas = false;
    cancelMove();
    updatePipeOverlays();
    emit pipeInstructionChanged();
    emit pipeToolChanged(on);
}

bool EditorScene::pipeTool() const
{
    return m_pipeTool;
}

void EditorScene::setPipeSystem(const QString &system)
{
    m_pipeSystem = system;
}

QString EditorScene::pipeSystem() const
{
    return m_pipeSystem;
}

std::optional<PortRef> EditorScene::pipeStart() const
{
    return m_pipeStart;
}

QString EditorScene::pipeInstruction() const
{
    if (!m_pipeTool)
        return {};
    if (!m_pipeStart)
        return tr("Click a manifold outlet or a fixture inlet to start a pipe.");
    return m_project.isOutlet(*m_pipeStart) ? tr("Click a fixture inlet. Esc cancels.")
                                            : tr("Click a manifold outlet. Esc cancels.");
}

void EditorScene::dropTransientState()
{
    select({});
    selectJoint({});
    selectPipe({});
    selectRiser({});
    cancelMove();
    cancelPipe();
    cancelPumpPick();
}

void EditorScene::escapePipeTool()
{
    if (m_pipeStart)
        cancelPipe();
    else
        setPipeTool(false);
}

void EditorScene::startPumpPick()
{
    setPipeTool(false); // its press and its Esc would compete with the pick's
    m_pumpPick = true;
    lightPumpPorts();
    emit pumpPickChanged(true);
}

void EditorScene::cancelPumpPick()
{
    if (!m_pumpPick)
        return;
    m_pumpPick = false;
    lightPumpPorts();
    emit pumpPickChanged(false);
}

QString EditorScene::pumpPickInstruction() const
{
    return m_pumpPick ? tr("Click a lit port to attach the pump") : QString();
}

void EditorScene::retranslate()
{
    m_board->setRiserLabels(tr("Cold"), tr("Hot"));
    const QList<QAction *> faults = m_faultActions->actions();
    faults[0]->setText(tr("None"));
    faults[1]->setText(tr("Burst hose"));
    faults[2]->setText(tr("Drip"));
    if (m_faultMenu)
        m_faultMenu->setTitle(tr("Fault"));
    m_cleanStrainerAction->setText(tr("Clean strainer"));
    m_flushStrainerAction->setText(tr("Flush strainer"));
    m_replaceAction->setText(tr("Replace with a new one"));
    m_replaceAllAction->setText(tr("Replace everything broken"));
    showWater();
}

void EditorScene::setFlowArrowsShown(bool shown)
{
    m_arrowsShown = shown;
    showWater();
}

bool EditorScene::flowArrowsShown() const
{
    return m_arrowsShown;
}

void EditorScene::showWater()
{
    if (m_look == SceneLook::Print)
        return;
    // A failed test's leaks: joints by key, pipes, parts and fixtures by id.
    QSet<QString> flagged;
    if (m_simulation.testStage() == TestStage::Done) {
        for (const Leak &leak : m_simulation.testResult().leaks)
            flagged.insert(leak.id);
    }
    for (auto it = m_joints.cbegin(); it != m_joints.cend(); ++it)
        it.value()->setFlagged(flagged.contains(it.key()));
    const bool plugged = m_simulation.isPlugged();
    for (auto it = m_parts.cbegin(); it != m_parts.cend(); ++it) {
        const QString &id = it.key();
        PartItem *item = it.value();
        item->setFlagged(flagged.contains(id));
        if (m_project.fixture(id)) {
            const double flow = m_simulation.fixtureFlow(id);
            item->setButton(m_simulation.isOn(id));
            item->setReading(flow >= MinShownFlow ? flowText(flow) : QString(), true);
            item->setOpacity(plugged ? kPluggedOpacity : 1);
            continue;
        }
        const PlacedPart *part = m_project.part(id);
        if (!part) // the model has changed and sync() hasn't run yet
            continue;
        const PartType *type = m_project.catalog().part(part->type);
        for (int handle = type->mount == Mount::Manifold ? 1 : 0; m_simulation.hasValve(id, handle);
             ++handle)
            item->setValveClosed(handle, !m_simulation.isOpen(id, handle));
        if (type->scale) {
            const double reading = m_gaugeJump.value(id, m_simulation.gaugeReading(id));
            const double shown = std::clamp(reading, 0.0, *type->scale);
            item->setNeedle(shown / *type->scale);
            item->setReading(pressureText(shown), false);
        } else if (type->counts) {
            item->setReading(litresText(m_simulation.meterLitres(id)), false);
        }
    }
    for (PipeItem *item : std::as_const(m_pipes)) {
        item->setFlow(m_simulation.pipeFlow(item->data(PartItem::IdKey).toString()));
        item->setArrowsShown(m_arrowsShown);
        item->setCapped(plugged);
        item->setFlagged(flagged.contains(item->data(PartItem::IdKey).toString()));
    }

    QHash<QString, TextItem *> previous = std::exchange(m_leakLabels, {});
    QHash<QString, DropsItem *> previousDrops = std::exchange(m_drops, {});
    const bool shown = !m_preview && !m_lifted;
    QList<QRectF> placed; // the leak labels so far
    for (const Leak &leak : m_simulation.leaks()) {
        DropsItem *drops = previousDrops.take(leak.key);
        if (!drops) {
            drops = new DropsItem(leak.point);
            drops->setZValue(kLeakZ);
            drops->setData(PartItem::IdKey, u"drops:"_s + leak.key);
            drops->setAcceptedMouseButtons(Qt::NoButton);
            addItem(drops);
        }
        if (drops->point() != leak.point)
            drops->setPoint(leak.point);
        drops->setVisible(shown);
        m_drops.insert(leak.key, drops);
        if (leak.flow < MinShownFlow)
            continue;
        TextItem *label = previous.take(leak.key);
        if (!label) {
            label = new TextItem(PartItem::ReadingPixelSize);
            label->setZValue(kLeakZ);
            label->setColor(kPourColor);
            label->setData(PartItem::IdKey, leak.key);
            label->setData(PartItem::ReadingKey, true);
            label->setAcceptedMouseButtons(Qt::NoButton);
            addItem(label);
        }
        const QString text = flowText(leak.flow);
        if (label->text() != text)
            label->setText(text);
        // A label that would cover an earlier one moves down below it, so the leaks of
        // neighbouring outlets stack in rows, each still starting right of its own point.
        const QRectF rect = clearOf(
                { leak.point + QPointF(kPourOffset, kPourOffset), label->boundingRect().size() },
                placed);
        placed << rect;
        if (label->pos() != rect.topLeft())
            label->setPos(rect.topLeft());
        label->setVisible(shown);
        m_leakLabels.insert(leak.key, label);
    }
    qDeleteAll(previous);
    qDeleteAll(previousDrops);

    // A puddle per wet stretch of the floor, with its litres under it, clear of the fixtures'
    // readings where the model has the fixtures; shown during a move too.
    QList<QRectF> taken; // the fixtures' readings, then the litres labels so far
    for (const PlacedFixture &fixture : m_project.fixtures()) {
        const PartItem *item = m_parts.value(fixture.id);
        const TextItem *reading = item ? item->readingItem() : nullptr;
        if (reading && !reading->text().isEmpty())
            taken << reading->mapRectToParent(reading->boundingRect())
                             .translated(modelRect(fixture.id).topLeft());
    }
    const QList<Stretch> stretches = m_simulation.floor();
    while (m_puddles.size() > stretches.size()) {
        delete m_puddles.takeLast();
        delete m_litres.takeLast();
    }
    for (qsizetype n = 0; n < stretches.size(); ++n) {
        if (n == m_puddles.size()) {
            auto *puddle = new PuddleItem;
            puddle->setZValue(PuddleItem::PuddleZ);
            puddle->setData(PartItem::IdKey, u"puddle:%1"_s.arg(n + 1));
            puddle->setAcceptedMouseButtons(Qt::NoButton);
            addItem(puddle);
            m_puddles << puddle;
            auto *litres = new TextItem(PartItem::ReadingPixelSize);
            litres->setData(PartItem::IdKey, u"litres:%1"_s.arg(n + 1));
            litres->setData(PartItem::ReadingKey, true);
            litres->setAcceptedMouseButtons(Qt::NoButton);
            addItem(litres);
            m_litres << litres;
        }
        const Stretch &stretch = stretches[n];
        PuddleItem *puddle = m_puddles[n];
        if (puddle->left() != stretch.left || puddle->right() != stretch.right)
            puddle->setSpan(stretch.left, stretch.right);
        TextItem *litres = m_litres[n];
        const QString text = litresText(stretch.litres);
        if (litres->text() != text)
            litres->setText(text);
        const QSizeF size = litres->boundingRect().size();
        const QRectF rect = clearOf({ QPointF((stretch.left + stretch.right - size.width()) / 2,
                                              Board::FloorY + PartItem::ReadingGap),
                                      size },
                                    taken);
        taken << rect;
        if (litres->pos() != rect.topLeft())
            litres->setPos(rect.topLeft());
    }

    for (const PlacedPart &sensor : m_project.sensors()) {
        if (PartItem *item = m_parts.value(sensor.id))
            item->setWet(m_simulation.isWet(sensor.id));
    }
    if (const PlacedPart *controller = m_project.controller()) {
        if (PartItem *item = m_parts.value(controller->id))
            item->setAlarm(m_simulation.alarmState() != AlarmState::Watching);
    }

    if (!m_simulation.isTestMode() || m_simulation.pump())
        cancelPumpPick();
    showPump();
}

void EditorScene::setPartContextActions(const QList<QAction *> &actions)
{
    m_contextActions = actions;
}

void EditorScene::sync()
{
    QHash<QString, PartItem *> previous = std::exchange(m_parts, {});
    for (const QString &id : m_project.partIds()) {
        const PlacedPart *part = m_project.part(id);
        const PartType *type = m_project.catalog().part(part->type);
        PartItem *item = previous.take(id);
        const QString path = partPicturePath(type->picture);
        // A reused id may name a different part now.
        if (item && item->path() != path) {
            delete item;
            item = nullptr;
        }
        if (!item) {
            item = new PartItem(path, id);
            item->setPrinted(m_look == SceneLook::Print);
            addItem(item);
        }
        item->setPos(m_project.partRect(id).topLeft());
        item->setFlipped(part->flipped);
        item->setDesignation(m_project.designation(id), type->mount == Mount::Line);
        m_parts.insert(id, item);
    }
    for (const PlacedFixture &fixture : m_project.fixtures()) {
        PartItem *item = previous.take(fixture.id);
        const QString path = fixturePicturePath(m_project.catalog().fixture(fixture.type)->picture);
        if (item && item->path() != path) {
            delete item;
            item = nullptr;
        }
        if (!item) {
            item = new PartItem(path, fixture.id);
            item->setPrinted(m_look == SceneLook::Print);
            addItem(item);
        }
        item->setPos(m_project.fixtureRect(fixture.id).topLeft());
        m_parts.insert(fixture.id, item);
    }
    qDeleteAll(previous);
    QHash<QString, JointItem *> previousJoints = std::exchange(m_joints, {});
    for (const Joint &joint : m_project.joints()) {
        JointItem *item = previousJoints.take(joint.key);
        if (!item) {
            item = new JointItem(joint.key);
            item->setZValue(JointItem::JointZ);
            item->setPrinted(m_look == SceneLook::Print);
            addItem(item);
        }
        item->setJoint(joint.from, joint.to, joint.kind == JointKind::Drop, joint.fits,
                       joint.fittingComesApart);
        m_joints.insert(joint.key, item);
    }
    qDeleteAll(previousJoints);
    QHash<QString, PipeItem *> previousPipes = std::exchange(m_pipes, {});
    const QHash<QString, QList<QPointF>> routes = m_project.pipeRoutes();
    for (const Pipe &pipe : m_project.pipes()) {
        PipeItem *item = previousPipes.take(pipe.id);
        if (!item) {
            item = new PipeItem(pipe.id);
            item->setZValue(PipeItem::PipeZ);
            addItem(item);
        }
        item->setRoute(routes.value(pipe.id), m_project.pipeLine(pipe.id));
        m_pipes.insert(pipe.id, item);
    }
    qDeleteAll(previousPipes);
    m_board->setEmptyLines(m_project.lineParts(Line::Cold).isEmpty(),
                           m_project.lineParts(Line::Hot).isEmpty());
    if (!m_selectedId.isEmpty() && !m_parts.contains(m_selectedId)) {
        m_selectedId.clear();
        emit selectionChangedTo(m_selectedId);
    }
    if (!m_selectedJoint.isEmpty() && !m_joints.contains(m_selectedJoint)) {
        m_selectedJoint.clear();
        emit jointSelectionChangedTo(m_selectedJoint);
    }
    if (!m_selectedPipe.isEmpty() && !m_pipes.contains(m_selectedPipe)) {
        m_selectedPipe.clear();
        emit pipeSelectionChangedTo(m_selectedPipe);
    }
    // A change during a move or a press on the controller or a puddle, an undo or a delete say,
    // cancels it: what was pressed may be gone.
    if (!m_movingId.isEmpty() || m_stillPress)
        cancelMove();
    // The same goes for the pipe in progress's start; the port under the cursor may be taken now.
    if (m_pipeStart && !m_project.isOutlet(*m_pipeStart) && !m_project.isInlet(*m_pipeStart))
        cancelPipe();
    else
        updatePipeOverlays();
    lightPumpPorts(); // the ports that take the pump may have changed
    showWater();
    if (m_look == SceneLook::Print)
        showPrintTexts();
}

void EditorScene::showPrintTexts()
{
    qDeleteAll(m_printTexts);
    m_printTexts.clear();
    const auto add = [this](const QString &key, const QString &text) {
        auto *item = new TextItem(PartItem::ReadingPixelSize);
        item->setText(text);
        item->setColor(Qt::black);
        item->setData(PartItem::IdKey, key);
        item->setAcceptedMouseButtons(Qt::NoButton);
        addItem(item);
        m_printTexts << item;
        return item;
    };
    const QStringList order = fixturesLeftToRight(m_project);
    for (qsizetype i = 0; i < order.size(); ++i) {
        TextItem *number = add(u"number:"_s + order[i], QString::number(i + 1));
        number->setPos(modelRect(order[i]).center().x() - number->boundingRect().width() / 2,
                       Board::FloorY + BoardItem::HatchDepth + PartItem::ReadingGap);
    }
    for (const QString &id : m_project.partIds()) {
        const double bar = m_project.part(id)->setPoint;
        if (bar <= 0)
            continue;
        TextItem *setPoint = add(u"setPoint:"_s + id, pressureText(bar));
        const QRectF designation = m_parts.value(id)->designationItem()->sceneBoundingRect();
        setPoint->setPos(designation.right() - setPoint->boundingRect().width(),
                         designation.bottom());
    }
    QList<QRectF> gaps;
    const QList<QGraphicsItem *> all = items();
    for (const QGraphicsItem *item : all) {
        if (dynamic_cast<const TextItem *>(item))
            gaps << item->sceneBoundingRect().adjusted(-kTextClearance, -kTextClearance,
                                                       kTextClearance, kTextClearance);
    }
    m_board->setTextGaps(gaps);
}

void EditorScene::placeItems(const QHash<QString, QRectF> &layout)
{
    for (auto it = m_parts.cbegin(); it != m_parts.cend(); ++it) {
        // The drop would remove a part the layout lacks, such as the cap of a manifold left
        // without sections.
        it.value()->setVisible(layout.isEmpty() || layout.contains(it.key()));
        it.value()->setPos(layout.value(it.key(), modelRect(it.key())).topLeft());
    }
    showJoints();
}

// The joints and the pipes are drawn where the model has the parts, so they would hang loose while
// the parts stand elsewhere.
void EditorScene::showJoints()
{
    const bool shown = !m_preview && !m_lifted;
    for (JointItem *item : std::as_const(m_joints))
        item->setVisible(shown);
    for (PipeItem *item : std::as_const(m_pipes))
        item->setVisible(shown);
    for (TextItem *label : std::as_const(m_leakLabels))
        label->setVisible(shown);
    for (DropsItem *drops : std::as_const(m_drops))
        drops->setVisible(shown);
    if (m_pump) {
        m_pump->setVisible(shown);
        m_pumpHose->setVisible(shown);
    }
}

bool EditorScene::event(QEvent *event)
{
    if (event->type() == QEvent::GraphicsSceneLeave) {
        m_cursorOnCanvas = false;
        updatePipeOverlays();
    }
    return QGraphicsScene::event(event);
}

void EditorScene::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_pumpPick) {
        pressPumpPick(event);
        return;
    }
    if (m_pipeTool && pressPipeTool(event))
        return;
    const QString id = partAt(event->scenePos());
    const QString joint = id.isEmpty() ? jointAt(event->scenePos()) : QString();
    const QString pipe = id.isEmpty() && joint.isEmpty() ? pipeAt(event->scenePos()) : QString();
    const bool rightAlone
            = event->button() == Qt::RightButton && !(event->buttons() & Qt::LeftButton);
    // The menu takes the mouse, so with the left button held a move would never see its release.
    if (rightAlone && !id.isEmpty()) {
        cancelMove(); // one still running lost its release
        select(id);
        showContextMenu(event);
        event->accept();
        return;
    }
    // A joint doesn't move, and has a menu only while it is broken.
    if ((rightAlone || event->button() == Qt::LeftButton) && !joint.isEmpty()) {
        cancelMove(); // one still running lost its release
        selectJoint(joint);
        if (rightAlone && m_simulation.breakOf(joint))
            showContextMenu(event);
        event->accept();
        return;
    }
    if (rightAlone && !pipe.isEmpty()) {
        cancelMove(); // one still running lost its release
        selectPipe(pipe);
        showContextMenu(event);
        event->accept();
        return;
    }
    // A pipe doesn't move.
    if (event->button() == Qt::LeftButton && !pipe.isEmpty()) {
        cancelMove(); // one still running lost its release
        selectPipe(pipe);
        event->accept();
        return;
    }
    // The tools own the click; a riser has no menu.
    const std::optional<Line> riser = !m_risersSelectable || m_pipeTool || !id.isEmpty()
                    || !joint.isEmpty() || !pipe.isEmpty()
            ? std::nullopt
            : riserAt(event->scenePos());
    if (riser && (rightAlone || event->button() == Qt::LeftButton)) {
        cancelMove(); // one still running lost its release
        selectRiser(riserId(*riser));
        event->accept();
        return;
    }
    // Other buttons pressed during a move leave it running.
    if (event->button() != Qt::LeftButton) {
        QGraphicsScene::mousePressEvent(event);
        return;
    }
    cancelMove(); // one still running lost its release (to a popup, say)
    select(id);
    if (id.isEmpty()) {
        selectJoint({});
        selectPipe({});
        selectRiser({});
    }
    event->accept();
    m_pressScreenPos = event->screenPos();
    // The controller has one place, and a puddle doesn't move: a click on them acts on the release.
    const PlacedPart *part = m_project.part(id);
    if (id.isEmpty() || (part && m_project.catalog().part(part->type)->mount == Mount::Board)) {
        if (!id.isEmpty() || puddleAt(event->scenePos()))
            m_stillPress = StillPress{ id, event->scenePos().x() };
        return;
    }
    m_movingId = id;
    m_grabOffset = event->scenePos() - modelRect(id).center();
    if (const std::optional<int> handle = switchHandleAt(id, event->scenePos())) {
        m_switchId = id;
        m_switchHandle = *handle;
    }
}

// The press of a quick second click or drag arrives as a double click. Under the pipe tool the
// first press already acted, and a second would cancel the pipe it started or refuse the port.
void EditorScene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_pipeTool) {
        event->accept();
        return;
    }
    mousePressEvent(event);
}

void EditorScene::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
    QGraphicsScene::mouseMoveEvent(event);
    if (m_pipeTool) {
        m_cursor = event->scenePos();
        m_cursorOnCanvas = true;
        updatePipeOverlays();
    }
    // As on a handle, a press that moves past the drag distance is no click.
    if (m_stillPress
        && (!(event->buttons() & Qt::LeftButton)
            || (event->screenPos() - m_pressScreenPos).manhattanLength()
                    >= QApplication::startDragDistance()))
        m_stillPress.reset();
    if (m_movingId.isEmpty())
        return;
    if (!(event->buttons() & Qt::LeftButton)) { // the release went elsewhere, to a popup say
        cancelMove();
        return;
    }
    if (!m_lifted
        && (event->screenPos() - m_pressScreenPos).manhattanLength()
                < QApplication::startDragDistance())
        return;
    m_lifted = true;
    liftTo(event->scenePos() - m_grabOffset);
}

void EditorScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    QGraphicsScene::mouseReleaseEvent(event);
    if (event->button() != Qt::LeftButton)
        return;
    if (const std::optional<StillPress> press = std::exchange(m_stillPress, std::nullopt)) {
        if (press->controllerId.isEmpty())
            mopPressed({}, press->x, press->x);
        else
            controllerPressed(press->controllerId);
        return;
    }
    if (m_movingId.isEmpty())
        return;
    const QString id = m_movingId;
    const bool lifted = m_lifted;
    const QString switchId = m_switchId;
    const int switchHandle = m_switchHandle;
    // Back where the model has it; a move that goes through then syncs it to its new place.
    cancelMove();
    if (!lifted) {
        if (!switchId.isEmpty()) {
            switchPressed(switchId, switchHandle);
        } else if (m_simulation.isWet(id)) {
            const QRectF picture = m_project.partRect(id);
            mopPressed(id, picture.left(), picture.right());
        }
        return;
    }
    if (const PlacedFixture *fixture = m_project.fixture(id)) {
        const double x = fixtureXAt(fixture->type, event->scenePos() - m_grabOffset);
        if (x != fixture->x)
            m_editor.moveFixture(id, x);
        return;
    }
    const QString type = m_project.part(id)->type;
    Placement whyNot = Placement::Invalid;
    const std::optional<Spot> spot = spotAt(type, event->scenePos() - m_grabOffset, id, &whyNot);
    // Compared by rect rather than spot: a sensor's spot also holds its place in the order.
    if (!spot)
        m_editor.refuse(whyNot);
    else if (m_project.rectIfPlaced(type, *spot, id) != m_project.partRect(id))
        m_editor.move(id, *spot);
}

// Esc cancels a move.
void EditorScene::keyPressEvent(QKeyEvent *event)
{
    if (event->key() != Qt::Key_Escape || (m_movingId.isEmpty() && !m_stillPress)) {
        QGraphicsScene::keyPressEvent(event);
        return;
    }
    cancelMove();
    event->accept();
}

QString EditorScene::partAt(QPointF scenePos) const
{
    const QList<QGraphicsItem *> hits = items(scenePos);
    for (const QGraphicsItem *hit : hits) {
        const QString id = hit->data(PartItem::IdKey).toString();
        if (m_parts.value(id) == hit)
            return id;
    }
    return {};
}

QString EditorScene::jointAt(QPointF scenePos) const
{
    const QList<QGraphicsItem *> hits = items(scenePos);
    for (const QGraphicsItem *hit : hits) {
        const QString key = hit->data(PartItem::IdKey).toString();
        if (m_joints.value(key) == hit)
            return key;
    }
    return {};
}

std::optional<Line> EditorScene::riserAt(QPointF scenePos) const
{
    for (const Line line : { Line::Cold, Line::Hot }) {
        if (m_board->onRiser(line, scenePos))
            return line;
    }
    return std::nullopt;
}

// Neighbouring pipes' click areas overlap, so the nearest centre line wins.
QString EditorScene::pipeAt(QPointF scenePos) const
{
    QString nearest;
    double nearestDistance = std::numeric_limits<double>::infinity();
    const QList<QGraphicsItem *> hits = items(scenePos);
    for (const QGraphicsItem *hit : hits) {
        const QString id = hit->data(PartItem::IdKey).toString();
        const PipeItem *pipe = m_pipes.value(id);
        if (pipe != hit)
            continue;
        if (const double distance = distanceToRoute(pipe->route(), scenePos);
            distance < nearestDistance) {
            nearestDistance = distance;
            nearest = id;
        }
    }
    return nearest;
}

bool EditorScene::puddleAt(QPointF scenePos) const
{
    const QList<QGraphicsItem *> hits = items(scenePos);
    return std::ranges::any_of(hits,
                               [this](QGraphicsItem *hit) { return m_puddles.contains(hit); });
}

void EditorScene::showContextMenu(QGraphicsSceneMouseEvent *event)
{
    if (!m_contextMenu) {
        m_contextMenu = new QMenu(event->widget());
        m_contextMenu->setObjectName(QStringLiteral("partContextMenu"));
        m_faultMenu = new QMenu(tr("Fault"), m_contextMenu);
        m_faultMenu->setObjectName(QStringLiteral("faultMenu"));
        m_faultMenu->addActions(m_faultActions->actions());
    }
    m_contextMenu->clear(); // deletes only its own separator
    if (m_selectedJoint.isEmpty())
        m_contextMenu->addActions(m_contextActions);
    const PlacedPart *part = m_project.part(m_selectedId);
    const PartType *type = part ? m_project.catalog().part(part->type) : nullptr;
    if (type && (type->mesh == Mesh::Cleanable || type->mesh == Mesh::Flushable)) {
        QAction *clean
                = type->mesh == Mesh::Cleanable ? m_cleanStrainerAction : m_flushStrainerAction;
        m_contextMenu->addSeparator();
        m_contextMenu->addAction(clean);
        clean->setEnabled(m_simulation.caught(m_selectedId) > 0);
    }
    if (m_project.fixture(m_selectedId)) {
        m_contextMenu->addSeparator();
        m_contextMenu->addMenu(m_faultMenu);
        m_faultActions->actions().at(int(m_simulation.fault(m_selectedId)))->setChecked(true);
    }
    if (!brokenSelection().isEmpty()) {
        if (!m_contextMenu->isEmpty())
            m_contextMenu->addSeparator();
        m_contextMenu->addAction(m_replaceAction);
        if (m_simulation.broken().size() > 1)
            m_contextMenu->addAction(m_replaceAllAction);
    }
    m_contextMenu->popup(event->screenPos());
}

QString EditorScene::brokenSelection() const
{
    for (const QString &object : { m_selectedId, m_selectedPipe, m_selectedJoint }) {
        if (m_simulation.breakOf(object))
            return object;
    }
    return {};
}

void EditorScene::liftTo(QPointF centre)
{
    // Nothing makes room for a fixture: the rest stay where the model has them.
    if (const PlacedFixture *fixture = m_project.fixture(m_movingId)) {
        placeItems();
        const double x = fixtureXAt(fixture->type, centre);
        PartItem *item = m_parts.value(m_movingId);
        item->setZValue(PartItem::LiftedZ);
        item->setPos(m_project.fixtureRectIfPlaced(fixture->type, x).topLeft());
        item->setRefused(m_project.fixturePlacement(fixture->type, x, m_movingId)
                         != Placement::Fits);
        return;
    }
    const QString type = m_project.part(m_movingId)->type;
    const std::optional<Spot> spot = spotAt(type, centre, m_movingId);
    // Empty where the part can't go: the others then stay where the model has them.
    const QHash<QString, QRectF> layout
            = spot ? m_project.layoutIfMoved(m_movingId, *spot) : QHash<QString, QRectF>();
    placeItems(layout);
    const QRectF rect = spot ? m_project.rectIfPlaced(type, *spot, m_movingId) : QRectF();
    const QRectF from = m_project.partRect(m_movingId);
    const QPointF shift
            = (rect.isNull() ? centre - from.center() : rect.topLeft() - from.topLeft());
    const bool refused = !spot || rect.isNull()
            || m_project.placement(type, *spot, m_movingId) != Placement::Fits;
    QStringList ids{ m_movingId };
    if (const PlacedPart *side = m_project.sidePart(m_movingId))
        ids << side->id;
    for (const QString &id : ids) {
        PartItem *item = m_parts.value(id);
        item->setZValue(PartItem::LiftedZ);
        if (layout.isEmpty())
            item->setPos(m_project.partRect(id).topLeft() + shift);
        item->setRefused(refused);
    }
}

bool EditorScene::switchAt(QPointF scenePos) const
{
    if (m_pipeTool || m_pumpPick || m_lifted)
        return false;
    const QString id = partAt(scenePos);
    // A press on a joint or a pipe selects it, even over a puddle.
    if (id.isEmpty())
        return jointAt(scenePos).isEmpty() && pipeAt(scenePos).isEmpty() && puddleAt(scenePos);
    const PlacedPart *controller = m_project.controller();
    return switchHandleAt(id, scenePos) || m_simulation.isWet(id)
            || (controller && controller->id == id && m_simulation.holdsValves());
}

std::optional<int> EditorScene::switchHandleAt(const QString &id, QPointF scenePos) const
{
    const PartItem *item = m_parts.value(id);
    if (!item)
        return std::nullopt;
    const QPointF itemPos = item->mapFromScene(scenePos);
    if (m_project.fixture(id))
        return item->buttonAt(itemPos) ? std::optional(-1) : std::nullopt;
    const int handle = item->handleAt(itemPos);
    return handle >= 0 && m_simulation.hasValve(id, handle) ? std::optional(handle) : std::nullopt;
}

void EditorScene::switchPressed(const QString &id, int handle)
{
    if (handle >= 0) {
        if (m_simulation.isMotorized(id) && m_simulation.holdsValves()) {
            emit hint(holdText(m_project, m_project.controller()->id, id));
            return;
        }
        const bool open = !m_simulation.isOpen(id, handle);
        if (m_editor.allowed({ .kind = UserAction::Kind::SetValve,
                               .id = id,
                               .valveOutlet = handle,
                               .on = open }))
            m_simulation.setOpen(id, handle, open);
        return;
    }
    const PlacedFixture *fixture = m_project.fixture(id);
    const double tank = m_project.catalog().fixture(fixture->type)->tank;
    // A cistern fills on its own, and a click while it does nothing.
    if (tank > 0 && m_simulation.tankLevel(id) < tank)
        return;
    const bool on = !m_simulation.isOn(id);
    if (!m_editor.allowed({ .kind = UserAction::Kind::SwitchFixture, .id = id, .on = on })
        || !m_simulation.setOn(id, on) || on)
        return;
    const Knock &knock = m_simulation.lastKnock();
    if (knock.lines.isEmpty())
        return;
    emit hint(knockText(m_project, knock));
    m_gaugeJump.clear();
    for (const LineKnock &hit : knock.lines) {
        for (auto it = hit.felt.cbegin(); it != hit.felt.cend(); ++it)
            m_gaugeJump.insert(it.key(), it.value());
    }
    m_gaugeJumpTimer->start();
    showWater();
}

void EditorScene::mopPressed(const QString &sensorId, double left, double right)
{
    if (m_editor.allowed({ .kind = UserAction::Kind::Mop,
                           .id = sensorId,
                           .spot = { .x = (left + right) / 2 } }))
        m_simulation.mop(left, right);
}

void EditorScene::controllerPressed(const QString &id)
{
    if (!m_simulation.holdsValves())
        return;
    if (const QStringList wet = m_simulation.wetSensors(); !wet.isEmpty()) {
        emit hint(stillWetText(m_project, wet.first()));
        return;
    }
    const QStringList valves = m_simulation.valvesToReopen();
    if (!m_editor.allowed({ .kind = UserAction::Kind::ResetController, .id = id })
        || !m_simulation.resetController())
        return;
    // Empty without a motorized valve, or before the drive has shut one: nothing was opened.
    if (const QString text = reopenedText(m_project, valves, id); !text.isEmpty())
        emit hint(text);
}

void EditorScene::cancelMove()
{
    m_movingId.clear();
    m_switchId.clear();
    m_stillPress.reset();
    m_lifted = false;
    for (auto it = m_parts.cbegin(); it != m_parts.cend(); ++it) {
        it.value()->setZValue(PartItem::PlacedZ);
        it.value()->setRefused(false);
    }
    placeItems();
}

QRectF EditorScene::modelRect(QStringView id) const
{
    return m_project.part(id) ? m_project.partRect(id) : m_project.fixtureRect(id);
}

bool EditorScene::pressPipeTool(QGraphicsSceneMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_cursor = event->scenePos();
        m_cursorOnCanvas = true;
        clickPort(m_project.portNear(m_cursor, kPortReach));
        updatePipeOverlays();
    } else if (event->button() == Qt::RightButton && m_pipeStart) {
        cancelPipe();
    } else {
        return false;
    }
    event->accept();
    return true;
}

// A refused end keeps the pipe in progress, so that another end can be picked.
void EditorScene::clickPort(const std::optional<PortRef> &port)
{
    if (!port)
        return;
    const bool outlet = m_project.isOutlet(*port);
    if (!m_pipeStart) {
        if (m_project.pipeOn(*port)) {
            emit hint(Editor::pipeHint(outlet ? PipeCheck::OutletTaken : PipeCheck::InletTaken));
            return;
        }
        m_pipeStart = port;
        emit pipeInstructionChanged();
        return;
    }
    if (*port == *m_pipeStart) {
        cancelPipe();
        return;
    }
    if (outlet == m_project.isOutlet(*m_pipeStart)) {
        emit hint(tr("A pipe runs from a manifold outlet to a fixture inlet."));
        return;
    }
    const PortRef from = outlet ? *port : *m_pipeStart;
    const PortRef to = outlet ? *m_pipeStart : *port;
    // A refusal is explained by the editor.
    if (!m_editor.addPipe(from, to, m_pipeSystem))
        return;
    m_pipeStart.reset();
    if (const Pipe *pipe = m_project.pipeOn(from))
        selectPipe(pipe->id);
    emit pipeInstructionChanged();
}

void EditorScene::cancelPipe()
{
    m_pipeStart.reset();
    updatePipeOverlays();
    emit pipeInstructionChanged();
}

void EditorScene::updatePipeOverlays()
{
    const QColor highlight = QApplication::palette().color(QPalette::Highlight);
    const std::optional<PortRef> port = m_pipeTool && m_cursorOnCanvas
            ? m_project.portNear(m_cursor, kPortReach)
            : std::nullopt;
    m_portRing->setVisible(port.has_value());
    if (port) {
        m_portRing->setPos(m_project.portPosition(port->id, port->port));
        m_portRing->setPen(
                QPen(m_project.pipeOn(*port) ? Theme::refusedColor() : highlight, kPortRingWidth));
    }
    m_pipePreview->setVisible(m_pipeStart.has_value());
    if (m_pipeStart) {
        m_pipePreview->setLine(
                QLineF(m_project.portPosition(m_pipeStart->id, m_pipeStart->port), m_cursor));
        m_pipePreview->setPen(QPen(highlight, kPipePreviewWidth, Qt::DashLine));
    }
}

void EditorScene::lightPumpPorts()
{
    qDeleteAll(std::exchange(m_pumpRings, {}));
    if (!m_pumpPick)
        return;
    const QColor highlight = QApplication::palette().color(QPalette::Highlight);
    for (const PortRef &port : m_simulation.pumpPorts()) {
        auto *ring = new QGraphicsEllipseItem(-PortRingRadius, -PortRingRadius, 2 * PortRingRadius,
                                              2 * PortRingRadius);
        ring->setData(PartItem::IdKey, u"pump-port:%1/%2"_s.arg(port.id, port.port));
        ring->setZValue(kPipeToolZ);
        ring->setAcceptedMouseButtons(Qt::NoButton);
        ring->setPen(QPen(highlight, kPortRingWidth));
        ring->setPos(m_project.portPosition(port.id, port.port));
        addItem(ring);
        m_pumpRings << ring;
    }
}

void EditorScene::pressPumpPick(QGraphicsSceneMouseEvent *event)
{
    event->accept();
    std::optional<PortRef> picked; // the nearest lit port within reach
    double reach = kPortReach;
    if (event->button() == Qt::LeftButton) {
        for (const PortRef &port : m_simulation.pumpPorts()) {
            const double distance
                    = QLineF(m_project.portPosition(port.id, port.port), event->scenePos())
                              .length();
            if (distance <= reach) {
                reach = distance;
                picked = port;
            }
        }
    }
    cancelPumpPick();
    if (picked && m_editor.allowed({ .kind = UserAction::Kind::AttachPump, .outlet = *picked }))
        m_simulation.attachPump(*picked);
}

void EditorScene::showPump()
{
    const std::optional<PortRef> port = m_simulation.pump();
    if (!port) {
        delete std::exchange(m_pump, nullptr);
        delete std::exchange(m_pumpHose, nullptr);
        return;
    }
    if (!m_pump) {
        m_pump = new PartItem(u":/svg/ui/hand-pump.svg"_s, u"pump"_s);
        m_pump->setAcceptedMouseButtons(Qt::NoButton);
        addItem(m_pump);
        m_pumpHose = new QGraphicsPathItem;
        m_pumpHose->setData(PartItem::IdKey, u"pump-hose"_s);
        m_pumpHose->setZValue(PipeItem::PipeZ); // behind the part it goes to
        m_pumpHose->setPen(
                QPen(kHoseColor, kHoseWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        m_pumpHose->setAcceptedMouseButtons(Qt::NoButton);
        addItem(m_pumpHose);
    }
    const double needle = m_simulation.needle();
    m_pump->setNeedle(needle / kPumpScale);
    m_pump->setReading(pressureText(needle), true);
    const QPointF at = m_project.portPosition(port->id, port->port);
    // From a port facing down, a manifold's outlet or a line's bottom, the hose drops first: across
    // below the neighbouring ports it crosses their pipes, not their ports.
    const bool down = std::abs(at.y() - m_project.partRect(port->id).bottom()) < 0.5;
    const QPointF end = down ? at + QPointF(0, kHoseDrop) : at;
    QRectF taken(at, at);
    if (const PartItem *part = m_parts.value(port->id))
        taken = (part->boundingRect() | part->childrenBoundingRect())
                        .translated(m_project.partRect(port->id).topLeft());
    // The reading under the picture may be the wider: it keeps the gap too.
    const QRectF footprint = m_pump->boundingRect() | m_pump->childrenBoundingRect();
    const bool left = m_simulation.pumpLine() == Line::Cold;
    QRectF picture(QPointF(left ? std::min(at.x(), taken.left()) - kPumpGap - footprint.right()
                                : std::max(at.x(), taken.right()) + kPumpGap - footprint.left(),
                           end.y() - kPumpOutletY),
                   m_pump->boundingRect().size());
    // Further out along its side, where the model has the parts, until it covers none of them and
    // no joint; the hose gets longer.
    QList<QRectF> others;
    for (auto it = m_parts.cbegin(); it != m_parts.cend(); ++it)
        others << modelRect(it.key());
    for (const JointItem *joint : std::as_const(m_joints))
        others << joint->sceneBoundingRect();
    while (std::ranges::any_of(others,
                               [&](const QRectF &other) { return other.intersects(picture); }))
        picture.translate(left ? -kPumpStep : kPumpStep, 0);
    m_pump->setPos(picture.topLeft());
    QPainterPath hose(at);
    hose.lineTo(end);
    hose.lineTo(left ? picture.right() : picture.left(), end.y());
    m_pumpHose->setPath(hose);
    // As the joints, it would hang loose while the parts stand elsewhere.
    const bool shown = !m_preview && !m_lifted;
    m_pump->setVisible(shown);
    m_pumpHose->setVisible(shown);
}

void EditorScene::dragEnterEvent(QGraphicsSceneDragDropEvent *event)
{
    removePreview();
    dragMoveEvent(event);
}

// Every part or fixture drag is accepted, even where it can't go, so that the drop arrives and can
// say why.
void EditorScene::dragMoveEvent(QGraphicsSceneDragDropEvent *event)
{
    const PartType *type = draggedPart(m_project.catalog(), event->mimeData());
    const FixtureType *fixture = draggedFixture(m_project.catalog(), event->mimeData());
    if (!type && !fixture) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    if (!m_preview) {
        m_preview = new PartItem(type ? partPicturePath(type->picture)
                                      : fixturePicturePath(fixture->picture),
                                 QString());
        m_preview->setOpacity(kPreviewOpacity);
        m_preview->setZValue(PartItem::LiftedZ);
        addItem(m_preview);
    }
    // A fixture stands on the floor under the cursor, wherever that is, and nothing makes room.
    if (fixture) {
        placeItems();
        const double x = fixtureXAt(fixture->id, event->scenePos());
        m_preview->setPos(m_project.fixtureRectIfPlaced(fixture->id, x).topLeft());
        m_preview->setRefused(m_project.fixturePlacement(fixture->id, x) != Placement::Fits);
        return;
    }
    const std::optional<Spot> spot = spotAt(type->id, event->scenePos());
    // The other parts make room where the part fits, and stay where the model has them elsewhere.
    placeItems(spot ? m_project.layoutIfAdded(type->id, *spot) : QHash<QString, QRectF>());
    // Some spots have no rect, such as a cap's on a line without a manifold.
    const QRectF rect = spot ? m_project.rectIfPlaced(type->id, *spot) : QRectF();
    m_preview->setVisible(!rect.isNull());
    if (!spot || rect.isNull())
        return;
    m_preview->setPos(rect.topLeft());
    m_preview->setRefused(m_project.placement(type->id, *spot) != Placement::Fits);
}

void EditorScene::dragLeaveEvent(QGraphicsSceneDragDropEvent *)
{
    removePreview();
}

void EditorScene::dropEvent(QGraphicsSceneDragDropEvent *event)
{
    removePreview();
    const PartType *type = draggedPart(m_project.catalog(), event->mimeData());
    const FixtureType *fixture = draggedFixture(m_project.catalog(), event->mimeData());
    if (!type && !fixture) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    if (fixture) {
        m_editor.placeFixture(fixture->id, fixtureXAt(fixture->id, event->scenePos()));
        return;
    }
    Placement whyNot = Placement::Invalid;
    if (const std::optional<Spot> spot = spotAt(type->id, event->scenePos(), {}, &whyNot))
        m_editor.place(type->id, *spot);
    else
        m_editor.refuse(whyNot);
}

void EditorScene::removePreview()
{
    delete std::exchange(m_preview, nullptr);
    placeItems();
}
