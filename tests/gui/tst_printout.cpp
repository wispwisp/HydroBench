// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/cabinetprint.h"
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
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPrinter>
#include <QRegularExpression>
#include <QTemporaryDir>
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

bool near(const QRectF &a, const QRectF &b)
{
    return std::abs(a.x() - b.x()) <= 0.01 && std::abs(a.y() - b.y()) <= 0.01
            && std::abs(a.width() - b.width()) <= 0.01 && std::abs(a.height() - b.height()) <= 0.01;
}

const QString kPpr = u"PPR pipe 20 (welded)"_s;
const QString kDash = u"—"_s;

// A white page of the given size in mm at 300 dpi.
QImage paper(QSizeF mm)
{
    constexpr qreal dotsPerMm = 300 / 25.4;
    QImage image((mm * dotsPerMm).toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    image.setDotsPerMeterX(qRound(dotsPerMm * 1000));
    image.setDotsPerMeterY(qRound(dotsPerMm * 1000));
    return image;
}

bool hasDarkPixel(const QImage &image, const QRect &rect)
{
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        for (int x = rect.left(); x <= rect.right(); ++x) {
            if (qGray(image.pixel(x, y)) < 128)
                return true;
        }
    }
    return false;
}
int darkPixels(const QImage &image, const QRect &rect)
{
    int count = 0;
    const QRect inside = rect.intersected(image.rect());
    for (int y = inside.top(); y <= inside.bottom(); ++y) {
        for (int x = inside.left(); x <= inside.right(); ++x)
            count += qGray(image.pixel(x, y)) < 128 ? 1 : 0;
    }
    return count;
}

// The PNG page's printable rect: the image less 118 px a side.
QRectF pngPrintable(const QImage &image)
{
    return QRectF(image.rect()).adjusted(118, 118, -118, -118);
}

bool showImage(const QImage &image, const QString &step)
{
    QLabel preview;
    preview.setPixmap(QPixmap::fromImage(image));
    preview.resize(image.size());
    return saveScreenshot(preview, u"f17"_s, step);
}

// The first /MediaBox's size in points; empty if there is none.
QSizeF mediaBox(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = file.readAll();
    static const QRegularExpression box(u"/MediaBox \\[0 0 ([0-9.]+) ([0-9.]+)\\]"_s);
    const auto match = box.match(QString::fromLatin1(bytes));
    return match.hasMatch() ? QSizeF(match.captured(1).toDouble(), match.captured(2).toDouble())
                            : QSizeF();
}

bool isPdf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.read(4) == "%PDF";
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
    void fixtureRowsForTheTutorialUnit();
    void unpipedFixtureGetsDashes();
    void twoOfATypeAreNumberedByName();
    void noFixturesNoRows();
    void rowsInRussianAndKazakh();
    void titleBlockLinesFollowTheLanguage();
    void tableWrapsLongCells();
    void tableStaysInsideItsRect();
    void tableCutsNoHeading();
    void narrowColumnsFitTheirWords();
    void layoutPutsThePictureAboveTheBand();
    void layoutWithoutTable();
    void tutorialUnitPrintsPortraitAndReadable();
    void pngIsA4At200Dpi();
    void pdfIsA4();
    void printPaintsThePage();
    void a4PageScalesToThePaper();
    void printOnA5ScalesTheA4Page();
    void paintFittedScalesTheA4Page();
    void writeFailureReturnsError();
    void emptyProjectExports();
    void manyFixturesFitOnePage();
    void pageIsTheSameInBothThemes();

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

void TestPrintout::fixtureRowsForTheTutorialUnit()
{
    const QList<FixtureRow> expected{
        { u"1"_s, u"Kitchen mixer"_s, u"Cold"_s, kPpr, u"8.0 m"_s },
        { {}, {}, u"Hot"_s, kPpr, u"8.0 m"_s },
        { u"2"_s, u"Washbasin mixer"_s, u"Cold"_s, kPpr, u"2.0 m"_s },
        { {}, {}, u"Hot"_s, kPpr, u"2.0 m"_s },
        { u"3"_s, u"Bath and shower mixer"_s, u"Cold"_s, kPpr, u"3.0 m"_s },
        { {}, {}, u"Hot"_s, kPpr, u"3.0 m"_s },
        { u"4"_s, u"Toilet cistern"_s, u"Cold"_s, kPpr, u"1.5 m"_s },
        { u"5"_s, u"Washing machine"_s, u"Cold"_s, kPpr, u"3.0 m"_s },
        { u"6"_s, u"Dishwasher"_s, u"Cold"_s, kPpr, u"8.0 m"_s },
    };
    QCOMPARE(fixtureRows(*m_project), expected);
    QCOMPARE(fixtureTableHeader(),
             (QStringList{ u"No."_s, u"Fixture"_s, u"Line"_s, u"Pipe"_s, u"Length"_s }));
}

void TestPrintout::unpipedFixtureGetsDashes()
{
    const QString dishwasher = fixtureOf(*m_project, u"dishwasher"_s);
    QString pipeId;
    for (const Pipe &pipe : m_project->pipes()) {
        if (pipe.inlet.id == dishwasher)
            pipeId = pipe.id;
    }
    QVERIFY(m_project->removePipe(pipeId));
    const QList<FixtureRow> rows = fixtureRows(*m_project);
    QCOMPARE(rows.size(), 9);
    QCOMPARE(rows.last(), (FixtureRow{ u"6"_s, u"Dishwasher"_s, kDash, kDash, kDash }));
}

void TestPrintout::twoOfATypeAreNumberedByName()
{
    const double x = m_project->fixtureRect(fixtureOf(*m_project, u"dishwasher"_s)).right() + 50;
    QVERIFY(!m_project->addFixture({ .id = {}, .type = u"kitchen-mixer"_s, .x = x }).isEmpty());
    const QList<FixtureRow> rows = fixtureRows(*m_project);
    QCOMPARE(rows.size(), 10);
    QCOMPARE(rows.first().fixture, u"Kitchen mixer 1"_s);
    QCOMPARE(rows.last(), (FixtureRow{ u"7"_s, u"Kitchen mixer 2"_s, kDash, kDash, kDash }));
}

void TestPrintout::noFixturesNoRows()
{
    const Project empty(embeddedCatalog());
    QCOMPARE(fixtureRows(empty), QList<FixtureRow>());
    const QImage device = paper({ 10, 10 });
    QCOMPARE(FixtureTable(fixtureRows(empty), device).height(1000), 0.0);
}

void TestPrintout::rowsInRussianAndKazakh()
{
    installLanguage(Language::Russian);
    QCOMPARE(fixtureTableHeader(),
             (QStringList{ u"№"_s, u"Сантехприбор"_s, u"Линия"_s, u"Труба"_s, u"Длина"_s }));
    QCOMPARE(fixtureRows(*m_project).value(0),
             (FixtureRow{ u"1"_s, u"Смеситель для кухни"_s, u"Холодная"_s,
                          u"Труба PPR 20 (сварка)"_s, u"8,0 м"_s }));
    QCOMPARE(fixtureRows(*m_project).value(1).line, u"Горячая"_s);

    installLanguage(Language::Kazakh);
    QCOMPARE(fixtureTableHeader(),
             (QStringList{ u"№"_s, u"Құрал"_s, u"Желі"_s, u"Құбыр"_s, u"Ұзындық"_s }));
    QCOMPARE(fixtureRows(*m_project).value(0),
             (FixtureRow{ u"1"_s, u"Ас үй араластырғышы"_s, u"Суық"_s,
                          u"PPR құбыры 20 (дәнекерлеу)"_s, u"8,0 м"_s }));
    QCOMPARE(fixtureRows(*m_project).value(1).line, u"Ыстық"_s);
}

void TestPrintout::titleBlockLinesFollowTheLanguage()
{
    const QDate date(2026, 12, 23);
    QCOMPARE(titleBlockLines(u"Flat 12"_s, date),
             (QStringList{ u"Flat 12"_s, QLocale(u"en"_s).toString(date, QLocale::ShortFormat) }));
    installLanguage(Language::Russian);
    QCOMPARE(titleBlockLines(u"Flat 12"_s, date), (QStringList{ u"Flat 12"_s, u"23.12.2026"_s }));
    installLanguage(Language::Kazakh);
    const QStringList kazakh = titleBlockLines(u"Flat 12"_s, date);
    QCOMPARE(kazakh,
             (QStringList{ u"Flat 12"_s, QLocale(u"kk"_s).toString(date, QLocale::ShortFormat) }));
    QCOMPARE(titleBlockSize(kazakh), QSizeF(80, 16));

    QImage page = paper({ 90, 26 });
    const qreal unit = page.logicalDpiX() / 25.4;
    QPainter painter(&page);
    paintTitleBlock(painter, QRectF(QPointF(5, 5) * unit, titleBlockSize(kazakh) * unit), kazakh,
                    unit);
    painter.end();
    QLabel preview;
    preview.setPixmap(QPixmap::fromImage(page));
    preview.resize(page.size());
    QVERIFY(saveScreenshot(preview, u"f17"_s, u"title-kk"_s));
    QVERIFY(hasDarkPixel(page, QRectF(8 * unit, 8 * unit, 60 * unit, 10 * unit).toRect()));
}

void TestPrintout::tableWrapsLongCells()
{
    installLanguage(Language::Kazakh);
    const QImage device = paper({ 10, 10 });
    const qreal unit = device.logicalDpiX() / 25.4;
    const FixtureTable table(fixtureRows(*m_project), device);
    QVERIFY2(table.height(95 * unit) > table.height(180 * unit),
             qPrintable(u"%1 %2"_s.arg(table.height(95 * unit)).arg(table.height(180 * unit))));
}

void TestPrintout::tableStaysInsideItsRect()
{
    installLanguage(Language::Kazakh);
    QImage page = paper({ 115, 250 });
    const qreal unit = page.logicalDpiX() / 25.4;
    const FixtureTable table(fixtureRows(*m_project), page);
    const QRectF rect(10 * unit, 10 * unit, 95 * unit, table.height(95 * unit));
    QVERIFY(rect.bottom() + 10 * unit < page.height());
    page = page.copy(0, 0, page.width(), qRound(rect.bottom() + 10 * unit));
    QPainter painter(&page);
    table.paint(painter, rect);
    painter.end();

    QLabel preview;
    preview.setPixmap(QPixmap::fromImage(page));
    preview.resize(page.size());
    QVERIFY(saveScreenshot(preview, u"f17"_s, u"table-kk"_s));

    const QRectF allowed = rect.adjusted(-0.5 * unit, -0.5 * unit, 0.5 * unit, 0.5 * unit);
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < page.width(); ++x) {
            if (page.pixel(x, y) != qRgb(255, 255, 255))
                QVERIFY2(allowed.contains(QPointF(x + 0.5, y + 0.5)),
                         qPrintable(u"%1 %2"_s.arg(x).arg(y)));
        }
    }

    // Each header cell, clear of the grid lines.
    double left = rect.left();
    for (const qreal width : table.columnWidths(rect.width())) {
        const QRectF cell(left + 0.5 * unit, rect.top() + 0.5 * unit, width - unit, 4 * unit);
        QVERIFY2(hasDarkPixel(page, cell.toRect()), qPrintable(QString::number(left / unit)));
        left += width;
    }
}

// "Ұзындық" in bold is the widest word that can't wrap: it sets the kk Length column's width.
void TestPrintout::tableCutsNoHeading()
{
    installLanguage(Language::Kazakh);
    QImage page = paper({ 115, 250 });
    const qreal unit = page.logicalDpiX() / 25.4;
    const FixtureTable table(fixtureRows(*m_project), page);
    const QRectF rect(10 * unit, 10 * unit, 95 * unit, table.height(95 * unit));
    QPainter painter(&page);
    table.paint(painter, rect);
    painter.end();

    QFont font = QApplication::font();
    font.setPointSizeF(8);
    font.setBold(true);
    const qreal word = QFontMetricsF(font, &page).tightBoundingRect(u"Ұзындық"_s).width();

    // The Length column's width, mm; above the text only grid lines are dark: its left one is
    // there, and none cuts into it.
    const qreal column = table.columnWidths(rect.width()).last() / unit;
    const auto strip = [&](qreal from, qreal to) {
        return QRectF(rect.right() - from * unit, rect.top() + 0.3 * unit, (from - to) * unit,
                      0.5 * unit)
                .toRect();
    };
    QVERIFY(hasDarkPixel(page, strip(column + 0.2, column - 0.2)));
    QVERIFY(!hasDarkPixel(page, strip(column - 0.3, 0.3)));

    // The ink's width in the Length heading, between the grid lines.
    const QRect cell = QRectF(rect.right() - (column - 0.3) * unit, rect.top() + 0.5 * unit,
                              (column - 0.6) * unit, 3.5 * unit)
                               .toRect();
    int first = cell.right();
    int last = cell.left();
    for (int x = cell.left(); x <= cell.right(); ++x) {
        if (hasDarkPixel(page, QRect(x, cell.top(), 1, cell.height()))) {
            first = std::min(first, x);
            last = std::max(last, x);
        }
    }
    // Whole, and inside the column's padding.
    const QString measured = u"ink %1..%2, word %3, padded %4..%5 px"_s.arg(first)
                                     .arg(last)
                                     .arg(word)
                                     .arg(rect.right() - (column - 1) * unit)
                                     .arg(rect.right() - unit);
    QVERIFY2(last - first + 1 >= word - 0.5 * unit, qPrintable(measured));
    QVERIFY2(first >= std::floor(rect.right() - (column - 1) * unit)
                     && last < std::ceil(rect.right() - unit),
             qPrintable(measured));
}

// A single word can't wrap, so No., Line and Length must hold their widest text.
void TestPrintout::narrowColumnsFitTheirWords()
{
    for (const Language language : kAllLanguages) {
        installLanguage(language);
        QImage page = paper({ 115, 250 });
        const qreal unit = page.logicalDpiX() / 25.4;
        const QList<FixtureRow> rows = fixtureRows(*m_project);
        const FixtureTable table(rows, page);
        const QList<qreal> widths = table.columnWidths(95 * unit);
        QCOMPARE(widths.size(), 5);
        QCOMPARE(widths[1], widths[3]);
        QVERIFY(near(widths[0] + widths[1] + widths[2] + widths[3] + widths[4], 95 * unit));

        const auto fits = [&](int column, const QString &text, bool header) {
            QFont font = QApplication::font();
            font.setPointSizeF(8);
            font.setBold(header);
            const qreal advance = QFontMetricsF(font, &page).horizontalAdvance(text);
            const qreal room = widths[column] - 2 * unit;
            if (advance > room)
                qWarning() << languageCode(language) << text << advance / unit << "mm in"
                           << room / unit;
            return advance <= room;
        };
        const QStringList header = fixtureTableHeader();
        bool all = true;
        for (const int column : { 0, 2, 4 })
            all = fits(column, header[column], true) && all;
        for (const FixtureRow &row : rows) {
            all = fits(0, row.number, false) && all;
            all = fits(2, row.line, false) && all;
            all = fits(4, row.length, false) && all;
        }
        QVERIFY2(all, qPrintable(languageCode(language)));

        QPainter painter(&page);
        table.paint(painter, QRectF(10 * unit, 10 * unit, 95 * unit, table.height(95 * unit)));
        painter.end();
        QLabel preview;
        preview.setPixmap(QPixmap::fromImage(page));
        preview.resize(page.size());
        QVERIFY(saveScreenshot(preview, u"f17"_s, u"columns-"_s + languageCode(language)));
    }
}

void TestPrintout::layoutPutsThePictureAboveTheBand()
{
    const PageLayout layout = layoutPage({ 180, 267 }, { 1400, 1300 }, 50, { 80, 16 }, 5);
    QVERIFY(near(layout.picture, QRectF(0, 0, 180, 167.1429)));
    QVERIFY(near(layout.table, QRectF(0, 217, 95, 50)));
    QVERIFY(near(layout.titleBlock, QRectF(100, 251, 80, 16)));
}

void TestPrintout::layoutWithoutTable()
{
    const PageLayout layout = layoutPage({ 180, 267 }, { 900, 1230 }, 0, { 80, 16 }, 5);
    QVERIFY(layout.table.isEmpty());
    QVERIFY(near(layout.picture, QRectF(0, 0, 180, 246)));
    QVERIFY(near(layout.titleBlock, QRectF(100, 251, 80, 16)));
}

void TestPrintout::tutorialUnitPrintsPortraitAndReadable()
{
    const CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
    QCOMPARE(print.orientation(), QPageLayout::Portrait);

    const QRectF picture = print.pictureRect();
    const QImage device = paper({ 10, 10 });
    const qreal unit = device.logicalDpiX() / 25.4;
    const PageLayout layout = print.layout(device, QRectF(0, 0, 180 * unit, 267 * unit));
    const qreal scale = layout.picture.width() / unit / picture.width();
    QVERIFY2(scale >= 0.114, qPrintable(QString::number(scale)));

    QStringList ids = m_project->partIds();
    for (const PlacedFixture &fixture : m_project->fixtures())
        ids << fixture.id;
    for (const QString &id : std::as_const(ids))
        QVERIFY2(picture.contains(print.scene().partItem(id)->sceneBoundingRect()), qPrintable(id));
    int numbers = 0;
    for (const QGraphicsItem *item : print.scene().items()) {
        if (!item->data(PartItem::IdKey).toString().startsWith(u"number:"_s))
            continue;
        QVERIFY(picture.contains(item->sceneBoundingRect()));
        ++numbers;
    }
    QCOMPARE(numbers, 6);
}

void TestPrintout::pngIsA4At200Dpi()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"page.png"_s);
    CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
    QCOMPARE(print.writePng(path), QString());

    const QImage image(path);
    QCOMPARE(image.size(), QSize(1654, 2339));
    QCOMPARE(image.pixelColor(0, 0), QColor(Qt::white));
    QCOMPARE(image.dotsPerMeterX(), 7874);
    QVERIFY(showImage(image, u"page-en"_s));
    const PageLayout layout = print.layout(image, pngPrintable(image));
    QVERIFY(darkPixels(image, layout.titleBlock.toAlignedRect()) >= 100);
    QVERIFY(darkPixels(image, layout.table.toAlignedRect()) >= 100);
}

void TestPrintout::pdfIsA4()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"page.pdf"_s);
    CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
    QCOMPARE(print.writePdf(path), QString());
    QVERIFY(isPdf(path));

    QSizeF a4(595.28, 841.89);
    if (print.orientation() == QPageLayout::Landscape)
        a4.transpose();
    const QSizeF box = mediaBox(path);
    QVERIFY2(std::abs(box.width() - a4.width()) <= 1 && std::abs(box.height() - a4.height()) <= 1,
             qPrintable(u"%1 x %2"_s.arg(box.width()).arg(box.height())));
}

void TestPrintout::printPaintsThePage()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"printed.pdf"_s);
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(path);
    CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
    QVERIFY(print.print(printer));
    QVERIFY(isPdf(path));
}

void TestPrintout::a4PageScalesToThePaper()
{
    QCOMPARE(a4FitScale({ 180, 267 }), 1.0);
    QVERIFY(std::abs(a4FitScale({ 118, 180 }) - 0.6556) <= 0.001); // A5
    QCOMPARE(a4FitScale({ 267, 180 }), 1.0);
    QVERIFY(std::abs(a4FitScale({ 185.9, 249.4 }) - 0.9341) <= 0.001); // Letter
}

void TestPrintout::printOnA5ScalesTheA4Page()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"a5.pdf"_s);
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(path);
    QVERIFY(printer.setPageSize(QPageSize(QPageSize::A5)));
    QVERIFY(printer.setPageMargins(QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter));
    CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
    QVERIFY(print.print(printer));
    QVERIFY(isPdf(path));
}

void TestPrintout::paintFittedScalesTheA4Page()
{
    // A5 at 200 dpi.
    QImage image(1165, 1654, QImage::Format_RGB32);
    image.fill(Qt::white);
    image.setDotsPerMeterX(7874);
    image.setDotsPerMeterY(7874);
    const QRectF printable = pngPrintable(image);
    CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
    QPainter painter(&image);
    print.paintFitted(painter, printable);
    painter.end();
    QVERIFY(showImage(image, u"page-a5"_s));

    // The A4 page's title block, scaled and centred into the A5 printable rect.
    const qreal unit = image.logicalDpiX() / 25.4;
    const QRectF a4(0, 0, 180 * unit, 267 * unit);
    const qreal scale = a4FitScale(printable.size() / unit);
    const QPointF origin = printable.center() - QPointF(a4.width(), a4.height()) * scale / 2;
    const QRectF block = print.layout(image, a4).titleBlock;
    const QRect expected
            = QRectF(origin + block.topLeft() * scale, block.size() * scale).toAlignedRect();

    int dark = 0;
    for (int y = expected.top(); y <= expected.bottom(); ++y)
        dark += darkPixels(image, QRect(expected.left() - 2, y, 5, 1)) > 0 ? 1 : 0;
    QVERIFY2(dark >= 0.8 * expected.height(),
             qPrintable(u"%1 of %2 rows at x %3"_s.arg(dark)
                                .arg(expected.height())
                                .arg(expected.left())));
    QVERIFY(darkPixels(image, expected) >= 100);
}

void TestPrintout::writeFailureReturnsError()
{
    const QTemporaryDir folder;
    CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
    QVERIFY(!print.writePng(folder.filePath(u"missing/x.png"_s)).isEmpty());
    QVERIFY(!print.writePdf(folder.filePath(u"missing/x.pdf"_s)).isEmpty());
}

void TestPrintout::emptyProjectExports()
{
    const QTemporaryDir folder;
    Project empty(embeddedCatalog());
    CabinetPrint print(empty, u"Empty"_s, QDate(2026, 12, 23));
    const QString path = folder.filePath(u"empty.png"_s);
    QCOMPARE(print.writePng(path), QString());
    QCOMPARE(print.writePdf(folder.filePath(u"empty.pdf"_s)), QString());

    const QImage image(path);
    QVERIFY(!image.isNull());
    QCOMPARE(image.pixelColor(0, 0), QColor(Qt::white));
    const PageLayout layout = print.layout(image, pngPrintable(image));
    QVERIFY(layout.table.isEmpty());
    QVERIFY(darkPixels(image, layout.titleBlock.toAlignedRect()) > 0);
    QVERIFY(showImage(image, u"page-empty"_s));
}

void TestPrintout::manyFixturesFitOnePage()
{
    const QStringList types{ u"kitchen-mixer"_s,  u"washbasin-mixer"_s, u"bath-mixer"_s,
                             u"toilet-cistern"_s, u"washing-machine"_s, u"dishwasher"_s };
    Project project(embeddedCatalog());
    double x = -300;
    for (;;) {
        const QString &type = types.at(project.fixtures().size() % types.size());
        const QString id = project.addFixture({ .id = {}, .type = type, .x = x });
        if (id.isEmpty())
            break;
        x = project.fixtureRect(id).right() + 1;
    }
    QVERIFY2(project.fixtures().size() >= 10,
             qPrintable(QString::number(project.fixtures().size())));

    CabinetPrint print(project, u"Many"_s, QDate(2026, 12, 23));
    const QImage device = paper({ 10, 10 });
    const qreal unit = device.logicalDpiX() / 25.4;
    for (const QSizeF size : { QSizeF(180, 267), QSizeF(267, 180) }) {
        const QRectF printable(QPointF(0, 0), size * unit);
        const PageLayout layout = print.layout(device, printable);
        const QRectF allowed = printable.adjusted(-0.01, -0.01, 0.01, 0.01);
        for (const QRectF &rect : { layout.picture, layout.table, layout.titleBlock }) {
            QVERIFY(!rect.isEmpty());
            QVERIFY(allowed.contains(rect));
        }
        QVERIFY(!layout.picture.intersects(layout.table));
        QVERIFY(!layout.picture.intersects(layout.titleBlock));
        QVERIFY(!layout.table.intersects(layout.titleBlock));
    }
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"many.png"_s);
    QCOMPARE(print.writePng(path), QString());
    const QImage image(path);
    QVERIFY(!image.isNull());
    QVERIFY(showImage(image, u"page-many"_s));
}

void TestPrintout::pageIsTheSameInBothThemes()
{
    const QTemporaryDir folder;
    const auto page = [&](const QString &name) {
        CabinetPrint print(*m_project, u"Flat 12"_s, QDate(2026, 12, 23));
        const QString path = folder.filePath(name);
        return print.writePng(path).isEmpty() ? QImage(path) : QImage();
    };
    const QImage dark = page(u"dark.png"_s);
    Theme::apply(Theme::Mode::Light);
    const QImage light = page(u"light.png"_s);
    QVERIFY(!dark.isNull());
    QVERIFY(dark == light);
}

QTEST_MAIN(TestPrintout)
#include "tst_printout.moc"
