// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QSvgRenderer>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace {
void chooseLanguage(MainWindow &window, const QString &code)
{
    auto *menu = window.findChild<QMenu *>(u"languageMenu"_s);
    clickMenuBarItem(window, menu);
    clickMenuItem(menu, window.findChild<QAction *>("languageAction_" + code));
}

QRectF mappedBounds(QSvgRenderer &renderer, const QString &id)
{
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}

constexpr int kPixelsPerMm = 10;

// The item alone, drawn at kPixelsPerMm on transparency.
QImage draw(PartItem &item)
{
    QGraphicsScene scene;
    scene.addItem(&item);
    const QRectF box = item.boundingRect();
    QImage image((box.size() * kPixelsPerMm).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, QRectF(image.rect()), box);
    painter.end();
    scene.removeItem(&item);
    return image;
}

QColor pixelAt(const QImage &image, QPointF mm)
{
    return image.pixelColor((mm * kPixelsPerMm).toPoint());
}

bool isRed(const QColor &color)
{
    return color.alpha() > 200 && color.red() > 150 && color.green() < 100;
}
} // namespace

class TestSimulating : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void closedHandleTurnsAQuarter();
    void handleTargetsAreLargeEnough();
    void flippedHandleTargetsAreMirrored();
    void needleTurnsToTheReading();
    void buttonSitsClearOfTheInlets();
    void readingsFollowLanguage();
    void readingPlacement();
    void screenshots();

private:
    std::unique_ptr<MainWindow> window;
};

void TestSimulating::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestSimulating::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
}

void TestSimulating::cleanup()
{
    window.reset();
}

void TestSimulating::closedHandleTurnsAQuarter()
{
    const QString path = partPicturePath(u"ball-valve.svg"_s);
    const QRectF open = mappedBounds(svgRenderer(path), u"handle"_s);
    QSvgRenderer turned(svgWithTransforms(path, { { u"handle"_s, u"rotate(90 22 25.5)"_s } }));
    QVERIFY(turned.isValid());
    const QRectF closed = mappedBounds(turned, u"handle"_s);
    QCOMPARE(closed.width(), open.height());
    QCOMPARE(closed.height(), open.width());
    QCOMPARE(closed.center(), open.center());

    PartItem item(path, u"v"_s);
    QVERIFY(!item.isValveClosed(0));
    QVERIFY(!isRed(pixelAt(draw(item), { 7, 25.5 })));
    item.setValveClosed(0, true);
    QVERIFY(item.isValveClosed(0));
    QVERIFY(isRed(pixelAt(draw(item), { 7, 25.5 })));
    item.setValveClosed(0, false);
    QVERIFY(!isRed(pixelAt(draw(item), { 7, 25.5 })));
}

void TestSimulating::handleTargetsAreLargeEnough()
{
    PartItem manifold(partPicturePath(u"manifold-3.svg"_s), u"m"_s);
    const QRectF picture = manifold.boundingRect();
    QList<QRectF> targets;
    for (int handle = 1; handle <= 3; ++handle) {
        const QRectF target = manifold.handleTarget(handle);
        QVERIFY(target.width() >= PartItem::HandleTarget);
        QVERIFY(target.height() >= PartItem::HandleTarget);
        QVERIFY(picture.contains(target));
        for (const QRectF &other : targets)
            QVERIFY(!target.intersects(other));
        targets << target;
        QCOMPARE(manifold.handleAt(target.center()), handle);
    }
    QCOMPARE(manifold.handleAt(picture.center()), -1);
    QVERIFY(manifold.handleTarget(0).isEmpty());

    PartItem valve(partPicturePath(u"ball-valve.svg"_s), u"v"_s);
    QCOMPARE(valve.handleAt({ 22, 25.5 }), 0);
    QCOMPARE(valve.handleAt({ 22, 6 }), -1);

    PartItem meter(partPicturePath(u"meter.svg"_s), u"w"_s);
    for (qreal x = 0; x < meter.boundingRect().width(); x += 5)
        for (qreal y = 0; y < meter.boundingRect().height(); y += 5)
            QCOMPARE(meter.handleAt({ x, y }), -1);
}

void TestSimulating::flippedHandleTargetsAreMirrored()
{
    PartItem manifold(partPicturePath(u"manifold-3.svg"_s), u"m"_s);
    const qreal height = manifold.boundingRect().height();
    QList<QRectF> upright;
    for (int handle = 1; handle <= 3; ++handle)
        upright << manifold.handleTarget(handle);
    manifold.setFlipped(true);
    for (int handle = 1; handle <= 3; ++handle) {
        const QRectF target = manifold.handleTarget(handle);
        const QRectF &was = upright[handle - 1];
        QCOMPARE(target.size(), was.size());
        QCOMPARE(target.center(), QPointF(was.center().x(), height - was.center().y()));
        QCOMPARE(manifold.handleAt(target.center()), handle);
    }

    PartItem valve(partPicturePath(u"ball-valve.svg"_s), u"v"_s);
    valve.setFlipped(true);
    valve.setValveClosed(0, true);
    // The handle centre (22, 25.5) mirrors to (22, 54 - 25.5); closed, it lies across the pipe.
    const qreal mirroredY = valve.boundingRect().height() - 25.5;
    QCOMPARE(valve.handleTarget(0).center(), QPointF(22, mirroredY));
    QCOMPARE(valve.handleAt({ 22, mirroredY }), 0);
    QCOMPARE(valve.handleAt({ 22, 18 }), -1);
    const QImage image = draw(valve);
    QVERIFY(isRed(pixelAt(image, { 7, mirroredY })));
    QVERIFY(valve.handleTarget(0).contains(QPointF(7, mirroredY)));
}

void TestSimulating::needleTurnsToTheReading()
{
    PartItem gauge(partPicturePath(u"gauge.svg"_s), u"g"_s);
    gauge.setNeedle(0.5);
    QCOMPARE(gauge.needle(), 0.5);
    gauge.setNeedle(1.7);
    QCOMPARE(gauge.needle(), 1.0);
    gauge.setNeedle(-1);
    QCOMPARE(gauge.needle(), 0.0);

    // Half way the needle points straight up from the pivot (51, 30), full scale to the lower
    // right.
    gauge.setNeedle(0.5);
    const QImage half = draw(gauge);
    QVERIFY(isRed(pixelAt(half, { 51, 18 })));
    QVERIFY(!isRed(pixelAt(half, { 51 + 4.5, 30 + 8 })));
    gauge.setNeedle(1);
    const QImage full = draw(gauge);
    QVERIFY(!isRed(pixelAt(full, { 51, 18 })));
    QVERIFY(isRed(pixelAt(full, { 51 + 7, 30 + 7 })));
}

void TestSimulating::buttonSitsClearOfTheInlets()
{
    const Catalog &catalog = window->project().catalog();
    QVERIFY(!catalog.fixtures.isEmpty());
    for (const FixtureType &type : catalog.fixtures) {
        PartItem item(fixturePicturePath(type.picture), u"f"_s);
        QVERIFY(item.buttonTarget().isEmpty());
        QVERIFY(!item.button());
        item.setButton(false);
        QCOMPARE(item.button(), std::optional<bool>(false));
        const QRectF target = item.buttonTarget();
        const QSizeF size = item.boundingRect().size();
        QCOMPARE(target, QRectF(size.width() - 24, size.height() - 24, 24, 24));
        QVERIFY2(!target.contains(item.boundingRect().center()), qPrintable(type.id));
        for (const PortSpec &port : type.ports)
            QVERIFY2(!target.contains(port.position), qPrintable(type.id + u"/"_s + port.name));
    }
}

void TestSimulating::readingsFollowLanguage()
{
    QCOMPARE(pressureText(3), u"3.0 bar"_s);
    QCOMPARE(flowText(8.85), u"8.9 L/min"_s);
    QCOMPARE(litresText(-8.84), u"-8.8 L"_s);
    QCOMPARE(litresText(1234.5), u"1234.5 L"_s);
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(pressureText(3), u"3,0 бар"_s);
    QCOMPARE(flowText(8.85), u"8,9 л/мин"_s);
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(pressureText(3), u"3,0 бар"_s);
    chooseLanguage(*window, u"en"_s);
    QCOMPARE(pressureText(3), u"3.0 bar"_s);
}

void TestSimulating::readingPlacement()
{
    PartItem item(partPicturePath(u"meter.svg"_s), u"w"_s);
    const QRectF picture = item.boundingRect();
    item.setReading(u"3.0 bar"_s, false);
    const TextItem *reading = item.readingItem();
    QVERIFY(reading->isVisible());
    QCOMPARE(reading->text(), u"3.0 bar"_s);
    const QRectF beside = reading->boundingRect();
    QCOMPARE(reading->pos().x(), picture.right() + PartItem::ReadingGap);
    QCOMPARE(reading->pos().y() + beside.height() / 2, picture.center().y());
    item.setReading(u"3.0 bar"_s, true);
    QCOMPARE(reading->pos().y(), picture.bottom() + PartItem::ReadingGap);
    QCOMPARE(reading->pos().x() + beside.width() / 2, picture.center().x());
    item.setReading(QString(), false);
    QVERIFY(!reading->isVisible());
}

void TestSimulating::screenshots()
{
    QGraphicsScene scene; // owns the items
    scene.setBackgroundBrush(QColor(u"#2b2f33"_s));
    auto *valve = new PartItem(partPicturePath(u"ball-valve.svg"_s), u"v"_s);
    auto *gauge = new PartItem(partPicturePath(u"gauge.svg"_s), u"g"_s);
    auto *fixture = new PartItem(fixturePicturePath(u"washbasin-mixer.svg"_s), u"f"_s);
    for (PartItem *item : { valve, gauge, fixture })
        scene.addItem(item);
    valve->setValveClosed(0, true);
    valve->setReading(u"0.0 bar"_s, true);
    gauge->setPos(80, 0);
    gauge->setNeedle(0.5);
    gauge->setReading(pressureText(2), false);
    fixture->setPos(0, 120);
    fixture->setButton(true);
    fixture->setReading(flowText(8.9), false);
    QGraphicsView view(&scene);
    view.resize(900, 650);
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    view.fitInView(scene.itemsBoundingRect().adjusted(-5, -5, 5, 5), Qt::KeepAspectRatio);
    QVERIFY(saveScreenshot(view, u"f08"_s, u"pictures"_s));
}

QTEST_MAIN(TestSimulating)
#include "tst_simulating.moc"
