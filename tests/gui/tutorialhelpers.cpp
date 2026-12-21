// SPDX-License-Identifier: GPL-3.0-or-later
#include "tutorialhelpers.h"

#include "app/canvasview.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "app/tutorialpanel.h"
#include "core/board.h"
#include "core/tutorial.h"
#include "editorhelpers.h"
#include "menuclicks.h"

#include <QAction>
#include <QComboBox>
#include <QGraphicsEllipseItem>
#include <QGraphicsScene>
#include <QImage>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QTreeWidgetItem>

#include <utility>

using namespace Qt::StringLiterals;

namespace {
using Kind = TutorialAction::Kind;

constexpr int kWaitTimeout = 60000; // ms: a wait plays out on the controller's timer
constexpr int kRingReach = 8;       // px, from a ringed widget's edge past its ring

TutorialController *controllerOf(MainWindow &window)
{
    return window.findChild<TutorialController *>();
}

CanvasView *canvasOf(MainWindow &window)
{
    return window.findChild<CanvasView *>(u"canvasView"_s);
}

// The pointer goes there first, as a user's does: a menu ignores a click that lands where the
// pointer was when it opened. Nullptr if no menu shows.
QMenu *openContextMenu(MainWindow &window, QPointF scenePos)
{
    CanvasView *canvas = canvasOf(window);
    const QPoint point = viewportPoint(canvas, scenePos);
    QTest::mouseMove(canvas->viewport(), point);
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, point);
    auto *menu = window.findChild<QMenu *>(u"partContextMenu"_s);
    if (!menu || !QTest::qWaitFor([menu] { return menu->isVisible(); }))
        return nullptr;
    return menu;
}

QString faultActionName(FixtureFault fault)
{
    switch (fault) {
    case FixtureFault::BurstHose:
        return u"burstHoseAction"_s;
    case FixtureFault::Drip:
        return u"dripAction"_s;
    case FixtureFault::None:
        break;
    }
    return u"noFaultAction"_s;
}

// The way the item asks for in the way drop-down, else its sealing in a seal's.
void chooseFor(QComboBox *combo, const TutorialAction &item)
{
    const int row = combo->objectName() == u"jointWayCombo" && item.way
            ? combo->findData(static_cast<int>(*item.way))
            : combo->findData(item.nutSealing);
    QVERIFY2(row >= 0, qPrintable(combo->objectName()));
    chooseComboItem(combo, combo->itemText(row));
}
} // namespace

int pageOf(const QString &id)
{
    const QList<TutorialStep> &steps = embeddedTutorial();
    for (int i = 0; i < steps.size(); ++i) {
        if (steps.at(i).id == id)
            return i;
    }
    return -1;
}

void gestureOnRing(MainWindow &window)
{
    TutorialController *controller = controllerOf(window);
    QVERIFY(controller);
    const TutorialAction *item = controller->tutorial().nextAction();
    const RingTargets targets = controller->ringTargets();
    const QList<QRectF> rings = sceneRings(window);
    QCOMPARE(rings, targets.scene);
    QCOMPARE(rings.size() + targets.widgets.size(), 1); // the one thing to do next

    if (!targets.widgets.isEmpty()) {
        QWidget *widget = targets.widgets.first();
        // Seen: a tabbed dock behind another stays visible, covered.
        QVERIFY2(widget->isVisible() && !widget->visibleRegion().isEmpty(),
                 qPrintable(widget->objectName()));
        if (auto *combo = qobject_cast<QComboBox *>(widget)) {
            QVERIFY(item);
            chooseFor(combo, *item);
        } else {
            QTest::mouseClick(widget, Qt::LeftButton);
        }
        return;
    }

    QVERIFY(item);
    CanvasView *canvas = canvasOf(window);
    const QRectF ring = rings.first();
    QVERIFY2(fullyVisible(canvas, ring), "the ring is out of view");
    const QPoint centre = viewportPoint(canvas, ring.center());
    if (!targets.paletteId.isEmpty()) {
        auto *palette = window.findChild<PaletteWidget *>(u"paletteTree"_s);
        QVERIFY(palette);
        const QTreeWidgetItem *entry = paletteItem(palette, targets.paletteId);
        QVERIFY(entry);
        QVERIFY2(palette->viewport()->rect().contains(palette->visualItemRect(entry)),
                 "the palette entry is out of view");
        dropPart(canvas, palette, targets.paletteId, centre);
        return;
    }
    switch (item->kind) {
    case Kind::Remove: {
        QMenu *menu = openContextMenu(window, ring.center());
        auto *remove = window.findChild<QAction *>(u"deleteAction"_s);
        QVERIFY(menu && remove && menu->actions().contains(remove));
        clickMenuItem(menu, remove);
        return;
    }
    case Kind::Fault: {
        QMenu *menu = openContextMenu(window, ring.center());
        auto *faults = window.findChild<QMenu *>(u"faultMenu"_s);
        QVERIFY(menu && faults && menu->actions().contains(faults->menuAction()));
        openSubmenu(menu, faults);
        auto *choice = window.findChild<QAction *>(faultActionName(item->fault));
        QVERIFY(choice && faults->actions().contains(choice));
        clickMenuItem(faults, choice);
        return;
    }
    case Kind::Mop:
        // On the floor line, under any fixture standing in the puddle, and still in the band that
        // takes the click.
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                          viewportPoint(canvas, QPointF(ring.center().x(), Board::FloorY + 2)));
        return;
    default:
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, centre);
        return;
    }
}

void actOnRing(MainWindow &window, const std::function<void()> &beforeGesture)
{
    TutorialController *controller = controllerOf(window);
    QVERIFY(controller);
    Tutorial &tutorial = controller->tutorial();
    QTRY_VERIFY_WITH_TIMEOUT(!tutorial.isWaiting(), kWaitTimeout);
    QVERIFY2(tutorial.nextAction(), "the page is done");
    QSignalSpy ticked(&tutorial, &Tutorial::progressed);
    for (int i = 0; i <= TutorialMaxRepeats && ticked.isEmpty(); ++i) {
        if (beforeGesture) {
            beforeGesture();
            if (QTest::currentTestFailed())
                return;
        }
        gestureOnRing(window);
        if (QTest::currentTestFailed())
            return;
    }
    QVERIFY2(!ticked.isEmpty(), "the item wasn't ticked off");
}

void goOn(MainWindow &window, int page)
{
    TutorialController *controller = controllerOf(window);
    auto *panel = window.findChild<TutorialPanel *>();
    QVERIFY(controller && panel);
    const Tutorial &tutorial = controller->tutorial();
    QCOMPARE(tutorial.step(), page);
    QVERIFY(tutorial.isStepDone());
    const bool last = page == tutorial.steps().size() - 1;
    QPushButton *button = last ? panel->finishButton() : panel->nextButton();
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ button });
    QVERIFY(sceneRings(window).isEmpty());
    QVERIFY(button->isVisible() && !button->visibleRegion().isEmpty());
    QTest::mouseClick(button, Qt::LeftButton);
    if (!last)
        QCOMPARE(controller->tutorial().step(), page + 1);
}

void checkWidgetRingsShow(MainWindow &window)
{
    TutorialController *controller = controllerOf(window);
    QVERIFY(controller);
    const RingTargets targets = controller->ringTargets();
    if (targets.widgets.isEmpty())
        return;
    QCoreApplication::processEvents();
    const Tutorial &tutorial = controller->tutorial();
    const QString page = tutorial.steps().at(tutorial.step()).id;
    for (const QWidget *widget : targets.widgets) {
        const QRect rect(widget->mapTo(&window, QPoint()), widget->size());
        const QRect around
                = rect.adjusted(-kRingReach, -kRingReach, kRingReach, kRingReach) & window.rect();
        // The window's own rendering, the overlay included, docks and all in their order.
        const QImage shot = window.grab(around).toImage();
        const auto ringIn = [&](const QRect &band) {
            const QRect inShot = band.translated(-around.topLeft()) & shot.rect();
            for (int y = inShot.top(); y <= inShot.bottom(); ++y) {
                for (int x = inShot.left(); x <= inShot.right(); ++x) {
                    if (shot.pixelColor(x, y) == Theme::ringColor())
                        return true;
                }
            }
            return false;
        };
        const QList<std::pair<const char *, QRect>> sides = {
            { "above",
              QRect(QPoint(rect.left(), around.top()), QPoint(rect.right(), rect.top() - 1)) },
            { "below",
              QRect(QPoint(rect.left(), rect.bottom() + 1),
                    QPoint(rect.right(), around.bottom())) },
            { "left",
              QRect(QPoint(around.left(), rect.top()), QPoint(rect.left() - 1, rect.bottom())) },
            { "right",
              QRect(QPoint(rect.right() + 1, rect.top()), QPoint(around.right(), rect.bottom())) },
        };
        for (const auto &[side, band] : sides) {
            QVERIFY2(ringIn(band),
                     qPrintable(u"%1: no ring %2 %3"_s.arg(page, QLatin1StringView(side),
                                                           widget->objectName())));
        }
    }
}

QList<QRectF> sceneRings(MainWindow &window)
{
    QList<QRectF> rings;
    const CanvasView *canvas = canvasOf(window);
    if (!canvas || !canvas->scene())
        return rings;
    for (const QGraphicsItem *item : canvas->scene()->items(Qt::AscendingOrder)) {
        const auto *ring = qgraphicsitem_cast<const QGraphicsEllipseItem *>(item);
        if (ring && ring->data(0).toString() == u"tutorialRing")
            rings << ring->mapRectToScene(ring->rect());
    }
    return rings;
}
