// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mainwindow.h"

#include <QDockWidget>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QScreen>
#include <QStatusBar>

namespace {
constexpr QSize kDefaultSize(1280, 800);
constexpr QSize kFrameAllowance(20, 60);
constexpr int kPaletteWidth = 300;
} // namespace

bool startsMaximized(const QSize &availableScreenSize)
{
    const QSize needed = kDefaultSize + kFrameAllowance;
    return availableScreenSize.width() < needed.width()
            || availableScreenSize.height() < needed.height();
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(QStringLiteral("HydroBench"));

    auto *scene = new QGraphicsScene(this);
    auto *canvas = new QGraphicsView(scene, this);
    canvas->setObjectName(QStringLiteral("canvasView"));
    setCentralWidget(canvas);

    auto *palette = new QDockWidget(tr("Components"), this);
    palette->setObjectName(QStringLiteral("paletteDock"));
    palette->setFeatures(QDockWidget::DockWidgetMovable);
    palette->setWidget(new QWidget(palette));
    addDockWidget(Qt::LeftDockWidgetArea, palette);
    resizeDocks({ palette }, { kPaletteWidth }, Qt::Horizontal);

    statusBar()->showMessage(tr("Ready"));

    resize(kDefaultSize);
    if (startsMaximized(screen()->availableGeometry().size()))
        setWindowState(Qt::WindowMaximized);
}
