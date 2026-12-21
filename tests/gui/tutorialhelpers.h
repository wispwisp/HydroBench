// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QRectF>
#include <QString>

#include <functional>

class MainWindow;

// The page's index in the embedded script; -1 if it has none.
int pageOf(const QString &id);
// One gesture on the tutorial's rings, as a user makes it: a drag from the ringed palette entry to
// the ringed spot, a click on the ringed widget or spot, a choice in the ringed drop-down, or the
// ringed part's menu entry.
void gestureOnRing(MainWindow &window);
// Does the next learner item through its rings, a gesture at a time, once a wait running before it
// has played out: a pipe, a joint or the pump's port takes several, a stroke or a release repeats.
// beforeGesture, if any, runs before each gesture.
void actOnRing(MainWindow &window, const std::function<void()> &beforeGesture = {});
// The page is done and the ring is on Next, or on Finish on the last page: clicks it.
void goOn(MainWindow &window, int page);
// Each ringed widget's ring shows in the window, as the learner sees it, on all four sides.
void checkWidgetRingsShow(MainWindow &window);
// The board's rings: each ring item's rect, in scene coordinates.
QList<QRectF> sceneRings(MainWindow &window);
