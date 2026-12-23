// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/objectlabel.h"
#include "app/sceneitems.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "editorhelpers.h"
#include "screenshot.h"
#include "testsettings.h"
#include "tutorialunit.h"

#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QTest>
#include <QUndoStack>

#include <cmath>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
template<typename T>
QList<T *> itemsOf(const QGraphicsScene &scene)
{
    QList<T *> found;
    for (QGraphicsItem *item : scene.items()) {
        if (auto *typed = dynamic_cast<T *>(item))
            found << typed;
    }
    return found;
}

QStringList idsStartingWith(const QGraphicsScene &scene, const QString &prefix)
{
    QStringList ids;
    for (const QGraphicsItem *item : scene.items()) {
        const QString id = item->data(PartItem::IdKey).toString();
        if (id.startsWith(prefix))
            ids << id;
    }
    return ids;
}

// The scene's rect at pixelsPerMm on white paper.
QImage render(QGraphicsScene &scene, const QRectF &source, qreal pixelsPerMm)
{
    QImage image((source.size() * pixelsPerMm).toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    scene.render(&painter, QRectF(image.rect()), source);
    return image;
}

bool near(qreal a, qreal b)
{
    return std::abs(a - b) <= 0.5;
}
} // namespace

class TestPrintout : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void fixturesNumberLeftToRight();
    void printSceneShowsDesignNotWater();
    void printSceneShowsNoTestOrPump();
    void printSceneIgnoresLaterWater();
    void printSceneNumbersFixtures();
    void printSceneShowsSetPoints();
    void printLookIsBlackOnWhite();
    void printSceneIsTheSameInBothThemes();

private:
    [[nodiscard]] std::unique_ptr<EditorScene> sceneOf(SceneLook look)
    {
        return std::make_unique<EditorScene>(*m_project, *m_editor, *m_simulation, nullptr, look);
    }

    std::unique_ptr<Project> m_project;
    std::unique_ptr<Simulation> m_simulation;
    std::unique_ptr<QUndoStack> m_stack;
    std::unique_ptr<Editor> m_editor;
};

void TestPrintout::initTestCase()
{
    useTemporarySettings();
}

void TestPrintout::init()
{
    clearSettings();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
    m_project = std::make_unique<Project>(embeddedCatalog());
    m_project->replace(tutorialUnit());
    m_simulation = std::make_unique<Simulation>(*m_project);
    m_stack = std::make_unique<QUndoStack>();
    m_editor = std::make_unique<Editor>(*m_project, *m_stack);
}

void TestPrintout::cleanup()
{
    m_editor.reset();
    m_stack.reset();
    m_simulation.reset();
    m_project.reset();
}

void TestPrintout::fixturesNumberLeftToRight()
{
    QStringList expected;
    for (const QString &type : { u"kitchen-mixer"_s, u"washbasin-mixer"_s, u"bath-mixer"_s,
                                 u"toilet-cistern"_s, u"washing-machine"_s, u"dishwasher"_s })
        expected << fixtureOf(*m_project, type);
    QCOMPARE(fixturesLeftToRight(*m_project), expected);

    Project empty(embeddedCatalog());
    const QString dishwasher = empty.addFixture({ .id = {}, .type = u"dishwasher"_s, .x = 700 });
    const QString mixer = empty.addFixture({ .id = {}, .type = u"kitchen-mixer"_s, .x = -250 });
    QVERIFY(!dishwasher.isEmpty() && !mixer.isEmpty());
    QCOMPARE(fixturesLeftToRight(empty), (QStringList{ mixer, dishwasher }));
}

void TestPrintout::printSceneShowsDesignNotWater()
{
    const QString kitchen = fixtureOf(*m_project, u"kitchen-mixer"_s);
    const QString machine = fixtureOf(*m_project, u"washing-machine"_s);
    const QString valve = partNamed(*m_project, u"BV2"_s);
    openEverything(*m_project, *m_simulation);
    QVERIFY(m_simulation->setOn(kitchen, true));
    QVERIFY(m_simulation->setOpen(valve, 0, false));
    QVERIFY(m_simulation->setFault(machine, FixtureFault::BurstHose));
    m_simulation->step(30);

    const auto screen = sceneOf(SceneLook::Screen);
    QVERIFY(screen->partItem(valve)->isValveClosed(0));
    QVERIFY(!itemsOf<DropsItem>(*screen).isEmpty());

    const auto print = sceneOf(SceneLook::Print);
    const QList<PartItem *> parts = itemsOf<PartItem>(*print);
    QVERIFY(!parts.isEmpty());
    for (const PartItem *item : parts) {
        const QByteArray id = item->data(PartItem::IdKey).toString().toUtf8();
        for (int handle = 0; handle <= 6; ++handle)
            QVERIFY2(!item->isValveClosed(handle), id);
        QVERIFY2(!item->button(), id);
        QVERIFY2(!item->readingItem() || item->readingItem()->text().isEmpty(), id);
        QVERIFY2(!item->isWet() && !item->alarm() && !item->isFlagged(), id);
        QCOMPARE(item->opacity(), 1.0);
    }
    QVERIFY(itemsOf<DropsItem>(*print).isEmpty());
    QVERIFY(itemsOf<PuddleItem>(*print).isEmpty());
    QCOMPARE(idsStartingWith(*print, u"litres:"_s), QStringList());
    QCOMPARE(idsStartingWith(*print, u"drops:"_s), QStringList());
    const QList<PipeItem *> pipes = itemsOf<PipeItem>(*print);
    QVERIFY(!pipes.isEmpty());
    for (const PipeItem *pipe : pipes) {
        QCOMPARE(pipe->arrowCount(), 0);
        QVERIFY(!pipe->isCapped() && !pipe->isFlagged());
    }
}

void TestPrintout::printSceneShowsNoTestOrPump()
{
    const QString dishwasher = fixtureOf(*m_project, u"dishwasher"_s);
    QString pipeId;
    for (const Pipe &pipe : m_project->pipes()) {
        if (pipe.inlet.id == dishwasher)
            pipeId = pipe.id;
    }
    QVERIFY(m_project->removePipe(pipeId));
    QVERIFY(m_simulation->setTestMode(true));
    QVERIFY(m_simulation->plugOutlets());
    QVERIFY(!m_simulation->pumpPorts().isEmpty());
    QVERIFY(m_simulation->attachPump(m_simulation->pumpPorts().first()));

    const auto screen = sceneOf(SceneLook::Screen);
    QVERIFY(sceneItem(screen.get(), u"pump"_s));
    QVERIFY(sceneItem(screen.get(), u"pump-hose"_s));

    const auto print = sceneOf(SceneLook::Print);
    QVERIFY(!sceneItem(print.get(), u"pump"_s));
    QVERIFY(!sceneItem(print.get(), u"pump-hose"_s));
    for (const PlacedFixture &fixture : m_project->fixtures())
        QCOMPARE(print->partItem(fixture.id)->opacity(), 1.0);
    for (const PipeItem *pipe : itemsOf<PipeItem>(*print))
        QVERIFY(!pipe->isCapped());
}

void TestPrintout::printSceneIgnoresLaterWater()
{
    openEverything(*m_project, *m_simulation);
    const auto print = sceneOf(SceneLook::Print);
    QVERIFY(m_simulation->setOn(fixtureOf(*m_project, u"kitchen-mixer"_s), true));
    m_simulation->step(10);
    for (const PartItem *item : itemsOf<PartItem>(*print))
        QVERIFY2(!item->readingItem() || item->readingItem()->text().isEmpty(),
                 item->data(PartItem::IdKey).toString().toUtf8());
}

void TestPrintout::printSceneNumbersFixtures()
{
    const auto print = sceneOf(SceneLook::Print);
    QCOMPARE(print->look(), SceneLook::Print);
    const QStringList order = fixturesLeftToRight(*m_project);
    QCOMPARE(order.size(), 6);
    QCOMPARE(idsStartingWith(*print, u"number:"_s).size(), 6);
    for (qsizetype i = 0; i < order.size(); ++i) {
        const auto *number
                = dynamic_cast<TextItem *>(sceneItem(print.get(), u"number:"_s + order[i]));
        QVERIFY(number);
        QCOMPARE(number->text(), QString::number(i + 1));
        QCOMPARE(number->color(), QColor(Qt::black));
        const QRectF rect = number->sceneBoundingRect();
        QVERIFY(near(rect.center().x(),
                     print->partItem(order[i])->sceneBoundingRect().center().x()));
        QVERIFY(rect.top() >= Board::FloorY + BoardItem::HatchDepth);
    }
    QCOMPARE(idsStartingWith(*sceneOf(SceneLook::Screen), u"number:"_s), QStringList());

    QLabel preview;
    const QImage image = render(*print, print->boardRect(), 1);
    preview.setPixmap(QPixmap::fromImage(image));
    preview.resize(image.size());
    QVERIFY(saveScreenshot(preview, u"f17"_s, u"print-look"_s));
}

void TestPrintout::printSceneShowsSetPoints()
{
    const QStringList reducers{ partNamed(*m_project, u"PRV1"_s),
                                partNamed(*m_project, u"PRV2"_s) };
    const auto textOf = [](EditorScene &scene, const QString &id) {
        const auto *item = dynamic_cast<TextItem *>(sceneItem(&scene, u"setPoint:"_s + id));
        return item ? item->text() : QString();
    };
    const auto print = sceneOf(SceneLook::Print);
    for (const QString &id : reducers) {
        QCOMPARE(textOf(*print, id), u"3.0 bar"_s);
        const auto *item = dynamic_cast<TextItem *>(sceneItem(print.get(), u"setPoint:"_s + id));
        const QRectF designation = print->partItem(id)->designationItem()->sceneBoundingRect();
        QVERIFY(near(item->sceneBoundingRect().right(), designation.right()));
        QVERIFY(near(item->sceneBoundingRect().top(), designation.bottom()));
        QCOMPARE(item->color(), QColor(Qt::black));
    }
    QCOMPARE(idsStartingWith(*sceneOf(SceneLook::Screen), u"setPoint:"_s), QStringList());

    PlacedPart changed = *m_project->part(reducers.first());
    changed.setPoint = 2.5;
    QVERIFY(m_project->updatePart(changed));
    QCOMPARE(textOf(*sceneOf(SceneLook::Print), reducers.first()), u"2.5 bar"_s);

    installLanguage(Language::Russian);
    QCOMPARE(textOf(*sceneOf(SceneLook::Print), reducers.last()), u"3,0 бар"_s);
}

void TestPrintout::printLookIsBlackOnWhite()
{
    const auto print = sceneOf(SceneLook::Print);
    const auto screen = sceneOf(SceneLook::Screen);
    for (const QString &id : m_project->partIds()) {
        QCOMPARE(print->partItem(id)->designationItem()->color(), QColor(Qt::black));
        QVERIFY(!screen->partItem(id)->designationItem()->color().isValid());
    }

    const QImage patch = render(*print, QRectF(1100, 1000, 40, 40), 1);
    for (int y = 0; y < patch.height(); ++y) {
        for (int x = 0; x < patch.width(); ++x)
            QCOMPARE(patch.pixelColor(x, y), QColor(Qt::white));
    }
}

void TestPrintout::printSceneIsTheSameInBothThemes()
{
    const auto shot = [this](SceneLook look) {
        const auto scene = sceneOf(look);
        return render(*scene, scene->boardRect(), 0.5);
    };
    const QImage darkPrint = shot(SceneLook::Print);
    const QImage darkScreen = shot(SceneLook::Screen);
    Theme::apply(Theme::Mode::Light);
    QVERIFY(shot(SceneLook::Screen) != darkScreen);
    QVERIFY(shot(SceneLook::Print) == darkPrint);
}

QTEST_MAIN(TestPrintout)
#include "tst_printout.moc"
