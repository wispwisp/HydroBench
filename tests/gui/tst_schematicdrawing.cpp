// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"
#include "app/schematicdrawing.h"
#include "app/schematicprint.h"
#include "app/schematictext.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/schematic.h"
#include "screenshot.h"
#include "testsettings.h"
#include "tutorialunit.h"

#include <QDir>
#include <QFile>
#include <QFontMetricsF>
#include <QImage>
#include <QLabel>
#include <QPaintEngine>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <climits>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// The first two labels whose rects intersect by more than the slack in mm, "" if none do
QString overlappingLabels(const SchematicDrawing &drawing, qreal slack = 0)
{
    const QList<SchematicLabel> &labels = drawing.labels();
    for (qsizetype i = 0; i < labels.size(); ++i) {
        for (qsizetype j = i + 1; j < labels.size(); ++j) {
            if (labels[i].rect.adjusted(slack, slack, -slack, -slack).intersects(labels[j].rect))
                return labels[i].text + u" / "_s + labels[j].text;
        }
    }
    return {};
}

// The first label outside the drawing's size, "" if all are inside
QString labelOutside(const SchematicDrawing &drawing)
{
    const QRectF bounds(QPointF(0, 0), drawing.size());
    for (const SchematicLabel &label : drawing.labels()) {
        if (!bounds.contains(label.rect))
            return label.text;
    }
    return {};
}

// The first symbol, fixture box, route point or mark outside the drawing's size, "" if all are
// inside
QString shapeOutside(const SchematicDrawing &drawing)
{
    const QRectF bounds(QPointF(0, 0), drawing.size());
    for (const SchematicSymbol &symbol : drawing.symbols()) {
        if (!bounds.contains(symbol.rect))
            return u"symbol "_s + symbol.object;
    }
    for (auto it = drawing.fixtures().cbegin(); it != drawing.fixtures().cend(); ++it) {
        if (!bounds.contains(it.value()))
            return u"fixture "_s + it.key();
    }
    for (const SchematicRoute &route : drawing.routes()) {
        for (const QPointF &point : route.points) {
            if (!bounds.contains(point))
                return u"route "_s + route.pipe;
        }
    }
    for (auto it = drawing.marks().cbegin(); it != drawing.marks().cend(); ++it) {
        if (!bounds.contains(it.value()))
            return u"mark "_s + it.key();
    }
    return {};
}

const SchematicSymbol *symbolOf(const SchematicDrawing &drawing, const QString &object)
{
    for (const SchematicSymbol &symbol : drawing.symbols()) {
        if (symbol.object == object)
            return &symbol;
    }
    return nullptr;
}

// The first label naming the object; a null rect if there is none
QRectF labelRect(const SchematicDrawing &drawing, const QString &object)
{
    for (const SchematicLabel &label : drawing.labels()) {
        if (label.object == object)
            return label.rect;
    }
    return {};
}

// The length two axis-parallel segments share on one line; 0 if they aren't on one line
qreal commonLength(const QLineF &a, const QLineF &b)
{
    const auto overlap = [](qreal a1, qreal a2, qreal b1, qreal b2) {
        return qMax(0.0, qMin(qMax(a1, a2), qMax(b1, b2)) - qMax(qMin(a1, a2), qMin(b1, b2)));
    };
    if (a.dx() == 0 && b.dx() == 0 && a.x1() == b.x1())
        return overlap(a.y1(), a.y2(), b.y1(), b.y2());
    if (a.dy() == 0 && b.dy() == 0 && a.y1() == b.y1())
        return overlap(a.x1(), a.x2(), b.x1(), b.x2());
    return 0;
}

// The first two routes that share a stretch longer than 0.01 mm, "" if none do
QString sharedStretch(const SchematicDrawing &drawing)
{
    const QList<SchematicRoute> &routes = drawing.routes();
    for (qsizetype i = 0; i < routes.size(); ++i) {
        for (qsizetype j = i + 1; j < routes.size(); ++j) {
            const QList<QPointF> &a = routes[i].points;
            const QList<QPointF> &b = routes[j].points;
            for (qsizetype m = 0; m + 1 < a.size(); ++m) {
                for (qsizetype n = 0; n + 1 < b.size(); ++n) {
                    if (commonLength({ a[m], a[m + 1] }, { b[n], b[n + 1] }) > 0.01)
                        return routes[i].pipe + u" / "_s + routes[j].pipe;
                }
            }
        }
    }
    return {};
}

int pixelsNear(const QImage &image, const QColor &colour)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = image.pixel(x, y);
            count += std::abs(qRed(pixel) - colour.red()) <= 40
                    && std::abs(qGreen(pixel) - colour.green()) <= 40
                    && std::abs(qBlue(pixel) - colour.blue()) <= 40;
        }
    }
    return count;
}

// A paint device of that size and dpi that draws nothing and records each run of text painted on
// it: its text and where its baseline starts, in device pixels.
class TextRecorder : public QPaintDevice
{
public:
    struct Run
    {
        QString text;
        QPointF at;
    };

    TextRecorder(QSize size, int dpi)
        : m_size(size)
        , m_dpi(dpi)
    {
    }
    [[nodiscard]] QPaintEngine *paintEngine() const override { return &m_engine; }
    [[nodiscard]] const QList<Run> &runs() const { return m_engine.runs; }

protected:
    [[nodiscard]] int metric(PaintDeviceMetric metric) const override
    {
        switch (metric) {
        case PdmWidth:
            return m_size.width();
        case PdmHeight:
            return m_size.height();
        case PdmWidthMM:
            return qRound(m_size.width() * 25.4 / m_dpi);
        case PdmHeightMM:
            return qRound(m_size.height() * 25.4 / m_dpi);
        case PdmDpiX:
        case PdmDpiY:
        case PdmPhysicalDpiX:
        case PdmPhysicalDpiY:
            return m_dpi;
        case PdmDepth:
            return 32;
        case PdmNumColors:
            return INT_MAX;
        default:
            return QPaintDevice::metric(metric);
        }
    }

private:
    // With every feature, the painter hands it the text untransformed, with its transform.
    class Engine : public QPaintEngine
    {
    public:
        Engine()
            : QPaintEngine(AllFeatures)
        {
        }
        bool begin(QPaintDevice *) override { return true; }
        bool end() override { return true; }
        void updateState(const QPaintEngineState &) override { }
        void drawPixmap(const QRectF &, const QPixmap &, const QRectF &) override { }
        void drawPath(const QPainterPath &) override { }
        void drawPolygon(const QPointF *, int, PolygonDrawMode) override { }
        void drawTextItem(const QPointF &p, const QTextItem &item) override
        {
            runs << Run{ item.text(), painter()->combinedTransform().map(p) };
        }
        [[nodiscard]] Type type() const override { return User; }
        QList<Run> runs;
    };

    QSize m_size;
    int m_dpi;
    mutable Engine m_engine;
};

// Each label's lines as paint() draws them at pixelsPerMm on a device of that dpi: its runs' texts,
// joined baseline by baseline. Empty, and error set, if a label isn't drawn whole inside its rect.
QList<QStringList> paintedLines(const SchematicDrawing &drawing, qreal pixelsPerMm, int dpi,
                                QString &error)
{
    const QSizeF size = drawing.size() * pixelsPerMm;
    TextRecorder device(size.toSize() + QSize(1, 1), dpi);
    QPainter painter(&device);
    drawing.paint(painter, QRectF(QPointF(0, 0), size), paperColors());
    painter.end();
    const auto squeezed = [](QString text) { return text.remove(QRegularExpression(uR"(\s)"_s)); };
    const QList<TextRecorder::Run> &runs = device.runs();
    QList<QStringList> lines;
    qsizetype next = 0;
    for (const SchematicLabel &label : drawing.labels()) {
        const QRectF rect(label.rect.topLeft() * pixelsPerMm, label.rect.size() * pixelsPerMm);
        const QString whole = squeezed(label.text);
        QString drawn;
        QStringList labelLines;
        qreal baseline = -1;
        // A label's runs are the next ones that spell its text.
        while (drawn != whole && next < runs.size()
               && whole.startsWith(drawn + squeezed(runs[next].text))) {
            const TextRecorder::Run &run = runs[next++];
            if (squeezed(run.text).isEmpty())
                continue;
            if (!rect.adjusted(-0.5, -0.5, 0.5, 0.5).contains(run.at)) {
                error = u"'%1' drawn outside its rect"_s.arg(run.text);
                return {};
            }
            drawn += squeezed(run.text);
            if (labelLines.isEmpty() || qAbs(run.at.y() - baseline) > 0.01) {
                baseline = run.at.y();
                labelLines << QString();
            }
            labelLines.last() += run.text;
        }
        if (drawn != whole) {
            error = u"'%1' drawn as '%2'"_s.arg(label.text, drawn);
            return {};
        }
        for (QString &line : labelLines)
            line = line.trimmed();
        lines << labelLines;
    }
    return lines;
}

// The drawing painted into an image of its size at 6 px/mm, on the background.
QImage paintedImage(const SchematicDrawing &drawing, const QColor &background,
                    const SchematicColors &colors)
{
    constexpr qreal pixelsPerMm = 6;
    const QSizeF size = drawing.size() * pixelsPerMm;
    QImage image(size.toSize() + QSize(40, 40), QImage::Format_RGB32);
    image.fill(background);
    QPainter painter(&image);
    drawing.paint(painter, QRectF(QPointF(20, 20), size), colors);
    painter.end();
    return image;
}

std::unique_ptr<QLabel> shown(const QImage &image)
{
    auto preview = std::make_unique<QLabel>();
    preview->setPixmap(QPixmap::fromImage(image));
    preview->resize(image.size());
    return preview;
}

bool showImage(const QImage &image, const QString &step)
{
    return saveScreenshot(*shown(image), u"f18"_s, step);
}

// A PNG page less its 15 mm margins
QRectF pngPrintable(const QImage &image)
{
    return QRectF(image.rect()).adjusted(118, 118, -118, -118);
}

// An image of an A4 PNG page's size and dpi, to lay the page out on
QImage pngPage(QPageLayout::Orientation orientation)
{
    const QSize portrait(1654, 2339);
    QImage image(orientation == QPageLayout::Portrait ? portrait : portrait.transposed(),
                 QImage::Format_RGB32);
    image.setDotsPerMeterX(7874);
    image.setDotsPerMeterY(7874);
    return image;
}

// The height of one line of the page's warnings on the device
qreal warningLineHeight(const QPaintDevice &device)
{
    QFont font = QGuiApplication::font();
    font.setPointSizeF(9);
    return QFontMetricsF(font, &device).height();
}

// "" if the three rects are non-empty, inside printable and apart, and the title block is in its
// lower-right corner; else what is wrong
QString layoutFault(const SchematicPrint::Layout &layout, const QRectF &printable)
{
    const QList<std::pair<QString, QRectF>> rects{ { u"warnings"_s, layout.warnings },
                                                   { u"drawing"_s, layout.drawing },
                                                   { u"titleBlock"_s, layout.titleBlock } };
    for (qsizetype i = 0; i < rects.size(); ++i) {
        const auto &[name, rect] = rects[i];
        if (rect.isEmpty())
            return name + u" is empty"_s;
        if (!printable.adjusted(-0.5, -0.5, 0.5, 0.5).contains(rect))
            return name + u" is outside"_s;
        for (qsizetype j = i + 1; j < rects.size(); ++j) {
            if (rect.intersects(rects[j].second))
                return name + u" overlaps "_s + rects[j].first;
        }
    }
    if (layout.warnings.bottom() > layout.drawing.top())
        return u"the warnings aren't above the drawing"_s;
    if (qAbs(layout.titleBlock.right() - printable.right()) > 0.5
        || qAbs(layout.titleBlock.bottom() - printable.bottom()) > 0.5)
        return u"titleBlock isn't in the corner"_s;
    return {};
}

// The first /MediaBox's size in points; empty if the file isn't a PDF or has none.
QSizeF mediaBox(const QString &path)
{
    QFile file(path);
    const QByteArray bytes = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    if (!bytes.startsWith("%PDF"))
        return {};
    static const QRegularExpression box(u"/MediaBox \\[0 0 ([0-9.]+) ([0-9.]+)\\]"_s);
    const auto match = box.match(QString::fromLatin1(bytes));
    return { match.captured(1).toDouble(), match.captured(2).toDouble() };
}

} // namespace

class TestSchematicDrawing : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        useTemporarySettings();
        Settings::saveLanguage(Language::English);
        setupApplication(*qApp); // the app's font, which the labels are measured in
    }

    void init()
    {
        clearSettings();
        installLanguage(Language::English);
        Theme::apply(Theme::Mode::Dark);
        m_project.replace(tutorialUnit());
    }

    void warningTexts()
    {
        const QString unchecked = u"WM1: no check valve after the meter"_s;
        const QString backflowTail
                = u"water can flow back into the riser through fixtures 1, 2, 3"_s;
        const QString backflow = u"Cold line: no check valve; "_s + backflowTail;

        QVERIFY(m_project.removePart(named(u"F1"_s)));
        QCOMPARE(texts(), QStringList{ u"WM1: no strainer before the meter"_s });

        m_project.replace(tutorialUnit());
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        QCOMPARE(texts(), (QStringList{ unchecked, backflow }));

        m_project.replace(tutorialUnit());
        flip(named(u"CV1"_s));
        QCOMPARE(texts(), (QStringList{ unchecked, u"CV1: fitted against the flow"_s, backflow }));

        m_project.replace(tutorialUnit());
        QVERIFY(m_project.removePart(named(u"PRV2"_s)));
        QCOMPARE(texts(), QStringList{ u"Hot line: no pressure reducer"_s });

        m_project.replace(tutorialUnit());
        unpipe(fixture(u"toilet-cistern"_s), u"cold"_s);
        QCOMPARE(texts(), QStringList{ u"Toilet cistern (4): no feed"_s });

        const QString kitchen = fixture(u"kitchen-mixer"_s);
        m_project.replace(tutorialUnit());
        unpipe(kitchen, u"hot"_s);
        QCOMPARE(texts(), QStringList{ u"Kitchen mixer (1): no hot feed"_s });

        m_project.replace(tutorialUnit());
        unpipe(kitchen, u"cold"_s);
        QCOMPARE(texts(), QStringList{ u"Kitchen mixer (1): no cold feed"_s });

        m_project.replace(tutorialUnit());
        unpipe(kitchen, u"hot"_s);
        unpipe(kitchen, u"cold"_s);
        pipe(Line::Cold, 1, { kitchen, u"hot"_s });
        pipe(Line::Hot, 1, { kitchen, u"cold"_s });
        QCOMPARE(texts(),
                 (QStringList{ u"Kitchen mixer (1): hot inlet fed from the cold line"_s,
                               u"Kitchen mixer (1): cold inlet fed from the hot line"_s }));

        m_project.replace(tutorialUnit());
        const QString toilet = fixture(u"toilet-cistern"_s);
        unpipe(fixture(u"washbasin-mixer"_s), u"hot"_s);
        unpipe(toilet, u"cold"_s);
        pipe(Line::Hot, 2, { toilet, u"cold"_s });
        QCOMPARE(texts(),
                 (QStringList{ u"Washbasin mixer (2): no hot feed"_s,
                               u"Toilet cistern (4): fed from the hot line"_s }));
    }

    void singularBackflowText()
    {
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        unpipe(fixture(u"washbasin-mixer"_s), u"hot"_s);
        unpipe(fixture(u"bath-mixer"_s), u"hot"_s); // only the kitchen's is left fed by both
        const QList<SchematicWarning> warnings = schematicWarnings(m_project);
        const auto found
                = std::find_if(warnings.cbegin(), warnings.cend(), [](const auto &warning) {
                      return warning.kind == SchematicWarning::Kind::Backflow;
                  });
        QVERIFY(found != warnings.cend());
        QCOMPARE(found->fixtures.size(), 1);

        QCOMPARE(
                warningText(m_project, *found),
                u"Cold line: no check valve; water can flow back into the riser through fixture 1"_s);
        installLanguage(Language::Russian);
        QCOMPARE(
                warningText(m_project, *found),
                u"Холодная линия: нет обратного клапана; вода может уйти обратно в стояк через прибор 1"_s);
        installLanguage(Language::Kazakh);
        QVERIFY(warningText(m_project, *found)
                        .endsWith(
                                u": кері клапан жоқ; су 1 құралы арқылы тік құбырға кері ағуы мүмкін"_s));
    }

    void namesAndPartNames()
    {
        QCOMPARE(riserName(Line::Cold), u"Cold riser"_s);
        QCOMPARE(riserName(Line::Hot), u"Hot riser"_s);
        QCOMPARE(lineName(Line::Cold), u"Cold line"_s);
        QCOMPARE(lineName(Line::Hot), u"Hot line"_s);

        const QString reducer = named(u"PRV1"_s);
        QCOMPARE(partName(m_project, reducer), u"Pressure reducer, 3.0 bar"_s);
        PlacedPart part = *m_project.part(reducer);
        part.setPoint = 2.5;
        QVERIFY(m_project.updatePart(part));
        QCOMPARE(partName(m_project, reducer), u"Pressure reducer, 2.5 bar"_s);

        QCOMPARE(partName(m_project, named(u"BV1"_s)), u"Ball valve"_s);
        QCOMPARE(partName(m_project, u"no-such-id"_s), QString());
        QCOMPARE(schematicFixtureName(m_project, fixture(u"dishwasher"_s)), u"Dishwasher (6)"_s);
        QCOMPARE(noWarningsText(), u"No warnings"_s);
    }

    void textsInRussianAndKazakh()
    {
        const SchematicWarning unchecked{ SchematicWarning::Kind::NoCheckValve, named(u"WM1"_s) };
        const SchematicWarning unfed{ SchematicWarning::Kind::NoFeed,
                                      fixture(u"toilet-cistern"_s) };
        const QString reducer = named(u"PRV1"_s);

        installLanguage(Language::Russian);
        QCOMPARE(warningText(m_project, unchecked), u"WM1: после счётчика нет обратного клапана"_s);
        QCOMPARE(warningText(m_project, unfed), u"Бачок унитаза (4): нет подводки"_s);
        QCOMPARE(partName(m_project, reducer), u"Редуктор давления, 3,0 бар"_s);
        QCOMPARE(noWarningsText(), u"Замечаний нет"_s);

        installLanguage(Language::Kazakh);
        QCOMPARE(warningText(m_project, unchecked), u"WM1: есептегіштен кейін кері клапан жоқ"_s);
        QCOMPARE(warningText(m_project, unfed), u"Унитаз бакы (4): құбыр жалғанбаған"_s);
        QCOMPARE(partName(m_project, reducer), u"Қысым редукторы, 3,0 бар"_s);
        QCOMPARE(noWarningsText(), u"Ескертулер жоқ"_s);
    }

    void everyPartHasItsSymbol()
    {
        const QString controller = add(m_project, u"leak-controller"_s, {});
        Spot floor{ Line::Cold, 0, {}, Board::FloorLeft };
        while (m_project.placement(u"floor-sensor"_s, floor) != Placement::Fits
               && floor.x < Board::FloorRight)
            floor.x += 10;
        const QString sensor = add(m_project, u"floor-sensor"_s, floor);
        const SchematicDrawing drawing = draw();
        QStringList expected = m_project.partIds();
        QVERIFY(expected.contains(controller) && expected.contains(sensor));
        expected.removeAll(controller);
        expected.removeAll(sensor);
        QStringList drawn;
        for (const SchematicSymbol &symbol : drawing.symbols())
            drawn << symbol.object;
        std::ranges::sort(expected);
        std::ranges::sort(drawn);
        QCOMPARE(drawn, expected);

        const QList<std::pair<QString, Symbol>> kinds{
            { u"BV1"_s, Symbol::BallValve },  { u"MV1"_s, Symbol::MotorizedValve },
            { u"F1"_s, Symbol::Strainer },    { u"WM1"_s, Symbol::Meter },
            { u"CV1"_s, Symbol::CheckValve }, { u"PRV1"_s, Symbol::Reducer },
            { u"M1"_s, Symbol::Manifold },    { u"C1"_s, Symbol::Cap },
            { u"PG1"_s, Symbol::Gauge },      { u"WA1"_s, Symbol::Arrestor },
            { u"T1"_s, Symbol::Tee }
        };
        for (const auto &[designation, symbol] : kinds) {
            const SchematicSymbol *drawnSymbol = symbolOf(drawing, named(designation));
            QVERIFY2(drawnSymbol, qPrintable(designation));
            QVERIFY2(drawnSymbol->symbol == symbol, qPrintable(designation));
        }
    }

    void chainsRunDown()
    {
        const SchematicDrawing drawing = draw();
        for (const Line line : { Line::Cold, Line::Hot }) {
            const QList<PlacedPart> &parts = m_project.lineParts(line);
            QVERIFY(parts.size() > 1);
            const SchematicSymbol *first = symbolOf(drawing, parts.first().id);
            QVERIFY(first);
            qreal top = first->rect.top() - 1;
            for (const PlacedPart &part : parts) {
                const SchematicSymbol *symbol = symbolOf(drawing, part.id);
                QVERIFY2(symbol, qPrintable(m_project.designation(part.id)));
                QVERIFY2(symbol->rect.top() > top, qPrintable(m_project.designation(part.id)));
                QVERIFY(qAbs(symbol->rect.center().x() - first->rect.center().x()) < 1e-9);
                top = symbol->rect.top();
            }
        }

        // every hot symbol and label right of every cold one
        const QSet<QString> cold = lineObjects(Line::Cold);
        const QSet<QString> hot = lineObjects(Line::Hot);
        qreal coldRight = -1e9, hotLeft = 1e9;
        int coldCount = 0, hotCount = 0;
        const auto take = [&](const QString &object, const QRectF &rect) {
            if (cold.contains(object)) {
                coldRight = qMax(coldRight, rect.right());
                ++coldCount;
            } else if (hot.contains(object)) {
                hotLeft = qMin(hotLeft, rect.left());
                ++hotCount;
            }
        };
        for (const SchematicSymbol &symbol : drawing.symbols())
            take(symbol.object, symbol.rect);
        for (const SchematicLabel &label : drawing.labels())
            take(label.object, label.rect);
        QVERIFY(coldCount > 20);
        QVERIFY(hotCount > 10);
        QVERIFY2(hotLeft > coldRight, qPrintable(u"%1 <= %2"_s.arg(hotLeft).arg(coldRight)));
    }

    void sidePartsHangLeft()
    {
        const SchematicDrawing drawing = draw();
        int sides = 0;
        for (const Line line : { Line::Cold, Line::Hot }) {
            for (const PlacedPart &host : m_project.lineParts(line)) {
                const PlacedPart *side = m_project.sidePart(host.id);
                if (!side)
                    continue;
                ++sides;
                const SchematicSymbol *sideSymbol = symbolOf(drawing, side->id);
                const SchematicSymbol *hostSymbol = symbolOf(drawing, host.id);
                QVERIFY(sideSymbol && hostSymbol);
                const QString name = m_project.designation(side->id);
                QVERIFY2(sideSymbol->rect.right() < hostSymbol->rect.left(), qPrintable(name));
                QVERIFY2(qAbs(sideSymbol->rect.center().y() - hostSymbol->rect.center().y())
                                 <= 0.01,
                         qPrintable(name));
            }
        }
        QVERIFY(sides >= 3);
    }

    void manifoldRunsRight()
    {
        const SchematicDrawing drawing = draw();
        QCOMPARE(m_project.manifold(Line::Cold).size(), 2);
        const SchematicSymbol *m1 = symbolOf(drawing, named(u"M1"_s));
        const SchematicSymbol *m2 = symbolOf(drawing, named(u"M2"_s));
        const SchematicSymbol *c1 = symbolOf(drawing, named(u"C1"_s));
        const SchematicSymbol *first
                = symbolOf(drawing, m_project.lineParts(Line::Cold).first().id);
        const SchematicSymbol *last = symbolOf(drawing, m_project.lineParts(Line::Cold).last().id);
        QVERIFY(m1 && m2 && c1 && first && last);
        QVERIFY(m1->rect.left() > first->rect.center().x());
        QVERIFY(m2->rect.left() > m1->rect.right());
        QVERIFY(m1->rect.top() > last->rect.bottom());
        QVERIFY(m2->rect.top() > last->rect.bottom());
        QVERIFY(c1->rect.left() > m2->rect.right());
    }

    void fixturesInARow()
    {
        const SchematicDrawing drawing = draw();
        const QStringList order = fixturesLeftToRight(m_project);
        QCOMPARE(order.size(), 6);
        QCOMPARE(drawing.fixtures().size(), 6);
        qreal left = -1e9;
        for (qsizetype i = 0; i < order.size(); ++i) {
            const QString &id = order[i];
            QVERIFY(drawing.fixtures().contains(id));
            const QRectF box = drawing.fixtures().value(id);
            QCOMPARE(box.top(), drawing.fixtures().value(order.first()).top());
            QVERIFY(box.left() > left);
            left = box.left();
            for (const SchematicSymbol &symbol : drawing.symbols())
                QVERIFY2(box.top() > symbol.rect.bottom(), qPrintable(symbol.object));

            const QString number = QString::number(i + 1);
            const QString name = m_project.catalog().fixture(m_project.fixture(id)->type)->name;
            bool numbered = false, named = false;
            for (const SchematicLabel &label : drawing.labels()) {
                if (label.object != id)
                    continue;
                if (label.text == number) {
                    numbered = true;
                    QVERIFY2(box.contains(label.rect), qPrintable(number));
                } else if (label.text == name) {
                    named = true;
                    QVERIFY2(label.rect.top() >= box.bottom(), qPrintable(name));
                    QVERIFY2(label.rect.center().x() > box.left()
                                     && label.rect.center().x() < box.right(),
                             qPrintable(name));
                }
            }
            QVERIFY2(numbered && named, qPrintable(id));
        }
    }

    void routesJoinOutletsToInlets()
    {
        const SchematicDrawing drawing = draw();
        QCOMPARE(m_project.pipes().size(), 9);
        QCOMPARE(drawing.routes().size(), 9);
        QSet<QString> routed;
        QHash<QString, qreal> inletX; // by fixture id + port
        QList<qreal> lanes;
        for (const SchematicRoute &route : drawing.routes()) {
            const Pipe *pipe = m_project.pipe(route.pipe);
            QVERIFY(pipe);
            routed << route.pipe;
            QVERIFY(route.line == m_project.pipeLine(pipe->id));
            QVERIFY(route.points.size() >= 2);
            for (qsizetype i = 0; i + 1 < route.points.size(); ++i) {
                const QPointF a = route.points[i], b = route.points[i + 1];
                QVERIFY2(a.x() == b.x() || a.y() == b.y(), qPrintable(route.pipe));
                if (a.y() == b.y() && a.x() != b.x())
                    lanes << a.y();
            }
            const SchematicSymbol *section = symbolOf(drawing, pipe->outlet.id);
            QVERIFY(section);
            const QPointF first = route.points.first();
            QVERIFY2(first.y() >= section->rect.bottom() - 0.01, qPrintable(route.pipe));
            QVERIFY2(first.x() > section->rect.left() && first.x() < section->rect.right(),
                     qPrintable(route.pipe));
            const QRectF box = drawing.fixtures().value(pipe->inlet.id);
            const QPointF last = route.points.last();
            QVERIFY2(qAbs(last.y() - box.top()) <= 0.01, qPrintable(route.pipe));
            QVERIFY2(last.x() > box.left() && last.x() < box.right(), qPrintable(route.pipe));
            inletX.insert(pipe->inlet.id + u'|' + pipe->inlet.port, last.x());
        }
        QCOMPARE(routed.size(), 9);

        int mixers = 0;
        for (const PlacedFixture &fixture : m_project.fixtures()) {
            const QString hot = fixture.id + u"|hot"_s, cold = fixture.id + u"|cold"_s;
            if (!inletX.contains(hot))
                continue;
            ++mixers;
            QVERIFY(inletX.contains(cold));
            QVERIFY(inletX.value(hot) < inletX.value(cold));
        }
        QCOMPARE(mixers, 3);

        std::ranges::sort(lanes);
        QVERIFY(std::ranges::adjacent_find(lanes, [](qreal a, qreal b) { return b - a < 0.01; })
                == lanes.end());
        QCOMPARE(sharedStretch(drawing), QString());
    }

    void labelsDontOverlapAndFit()
    {
        for (const auto &[language, code] :
             { std::pair{ Language::English, u"en"_s }, std::pair{ Language::Russian, u"ru"_s },
               std::pair{ Language::Kazakh, u"kk"_s } }) {
            installLanguage(language);
            const SchematicDrawing drawing = draw();
            QVERIFY(drawing.labels().size() > 40);
            QCOMPARE(overlappingLabels(drawing), QString());
            QCOMPARE(labelOutside(drawing), QString());
            QCOMPARE(shapeOutside(drawing), QString());
            QVERIFY(showImage(paintedImage(drawing, Qt::white, paperColors()),
                              u"drawing-"_s + code));
        }
    }

    // At the window's scales, as on the page, every label is drawn whole on the lines it was laid
    // out with.
    void labelsKeepTheirLinesAtAnyScale()
    {
        for (const Language language : { Language::English, Language::Russian, Language::Kazakh }) {
            installLanguage(language);
            const SchematicDrawing drawing = draw();
            QString error;
            // the PDF page at true size: the device the layout measures on
            const QList<QStringList> page = paintedLines(drawing, 300 / 25.4, 300, error);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            QCOMPARE(page.size(), drawing.labels().size());
            QVERIFY(std::ranges::any_of(page, [](const QStringList &lines) {
                return lines.size() > 1;
            })); // some fixture name wraps
            for (const auto &[pixelsPerMm, dpi] :
                 { std::pair{ 1.0, 96 }, std::pair{ 1.5, 96 }, std::pair{ 2.0, 96 },
                   std::pair{ 3.0, 96 }, std::pair{ 4.0, 96 }, std::pair{ 200 / 25.4, 200 } }) {
                const QString scale = u"%1 px/mm: "_s.arg(pixelsPerMm);
                const QList<QStringList> lines = paintedLines(drawing, pixelsPerMm, dpi, error);
                QVERIFY2(error.isEmpty(), qPrintable(scale + error));
                for (qsizetype i = 0; i < page.size(); ++i)
                    QVERIFY2(lines[i] == page[i],
                             qPrintable(scale + lines[i].join(u" / "_s) + u" instead of "_s
                                        + page[i].join(u" / "_s)));
            }
        }
    }

    void reversedSymbolIsTurned()
    {
        const QString check = named(u"CV1"_s);
        QVERIFY(symbolOf(draw(), check));
        QVERIFY(!symbolOf(draw(), check)->reversed);
        flip(check);
        const SchematicDrawing drawing = draw();
        QVERIFY(symbolOf(drawing, check));
        QVERIFY(symbolOf(drawing, check)->reversed);
    }

    void pistonReducerHasItsOwnSymbol()
    {
        const QColor background = QGuiApplication::palette().color(QPalette::Window);
        const SchematicColors colors = screenColors(QGuiApplication::palette());
        const auto symbolImage = [&](const QString &type, QRectF &rect) {
            Project project(embeddedCatalog());
            const QString id = add(project, type, { .line = Line::Cold, .index = 0 });
            const SchematicDrawing drawing(project, {});
            const SchematicSymbol *symbol = symbolOf(drawing, id);
            if (!symbol)
                return QImage();
            rect = symbol->rect;
            // paintedImage draws at 6 px/mm with a 20 px border
            return paintedImage(drawing, background, colors)
                    .copy(QRectF(rect.topLeft() * 6 + QPointF(20, 20), rect.size() * 6)
                                  .toAlignedRect());
        };
        QRectF diaphragmRect, pistonRect;
        const QImage diaphragm = symbolImage(u"reducer"_s, diaphragmRect);
        const QImage piston = symbolImage(u"piston-reducer"_s, pistonRect);
        QVERIFY(!diaphragm.isNull() && !piston.isNull());
        QCOMPARE(pistonRect, diaphragmRect);
        QVERIFY(piston != diaphragm);

        Project both(embeddedCatalog());
        add(both, u"reducer"_s, { .line = Line::Cold, .index = 0 });
        add(both, u"piston-reducer"_s, { .line = Line::Hot, .index = 0 });
        const SchematicDrawing drawing(both, {});
        QVERIFY(saveScreenshot(*shown(paintedImage(drawing, background, colors)), u"f19"_s,
                               u"symbols-reducers"_s));
    }

    void dirtReachesReducerText()
    {
        const QString prv = named(u"PRV1"_s);
        const SchematicWarning warning{ SchematicWarning::Kind::DirtReachesReducer, prv };
        QCOMPARE(warningText(m_project, warning),
                 u"PRV1: dirt reaches the piston reducer, no strainer before it"_s);
        installLanguage(Language::Russian);
        QCOMPARE(warningText(m_project, warning),
                 u"PRV1: грязь попадает в поршневой редуктор, перед ним нет фильтра"_s);
        installLanguage(Language::Kazakh);
        QCOMPARE(warningText(m_project, warning),
                 u"PRV1: поршеньді редукторға лас түседі, алдында сүзгі жоқ"_s);
    }

    void warningsMarkTheirObjects()
    {
        QVERIFY(draw().marks().isEmpty());
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        const SchematicDrawing drawing = draw();
        QCOMPARE(drawing.warnings(), schematicWarnings(m_project));
        const QString meter = named(u"WM1"_s);
        const QString riser = riserId(Line::Cold);
        QStringList keys = drawing.marks().keys();
        std::ranges::sort(keys);
        QStringList expected{ meter, riser };
        std::ranges::sort(expected);
        QCOMPARE(keys, expected);
        QVERIFY(symbolOf(drawing, meter));
        QVERIFY(drawing.marks().value(meter).contains(symbolOf(drawing, meter)->rect));
        QVERIFY(!labelRect(drawing, riser).isNull());
        QVERIFY(drawing.marks().value(riser).contains(labelRect(drawing, riser)));
        QCOMPARE(shapeOutside(drawing), QString());
    }

    void emptyProjectDrawsTheRisers()
    {
        const Project empty(embeddedCatalog());
        const SchematicDrawing drawing(empty, schematicWarnings(empty));
        QCOMPARE(drawing.labels().size(), 2);
        QCOMPARE(drawing.labels().at(0).object, riserId(Line::Cold));
        QCOMPARE(drawing.labels().at(0).text, riserName(Line::Cold));
        QCOMPARE(drawing.labels().at(1).object, riserId(Line::Hot));
        QCOMPARE(drawing.labels().at(1).text, riserName(Line::Hot));
        QVERIFY(drawing.symbols().isEmpty());
        QVERIFY(drawing.fixtures().isEmpty());
        QVERIFY(drawing.routes().isEmpty());
        QVERIFY(drawing.size().width() > 0 && drawing.size().height() > 0);
        QCOMPARE(overlappingLabels(drawing), QString());
        QCOMPARE(labelOutside(drawing), QString());
    }

    void paintsWithinTargetInItsColours()
    {
        const QColor blue(0, 0, 255), red(255, 0, 0), orange(255, 128, 0);
        const QRect target(100, 100, 800, 800);
        const auto painted = [&] {
            QImage image(1000, 1000, QImage::Format_RGB32);
            image.fill(Qt::white);
            QPainter painter(&image);
            draw().paint(painter, target, { Qt::black, blue, red, orange });
            painter.end();
            return image;
        };
        const auto outside = [&](const QImage &image) {
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    if (!target.contains(x, y) && image.pixel(x, y) != qRgb(255, 255, 255))
                        return u"%1, %2"_s.arg(x).arg(y);
                }
            }
            return QString();
        };
        const QImage image = painted();
        QVERIFY(pixelsNear(image, blue) > 0);
        QVERIFY(pixelsNear(image, red) > 0);
        QVERIFY(pixelsNear(image, Qt::black) > 0);
        QCOMPARE(pixelsNear(image, orange), 0);
        QCOMPARE(outside(image), QString());

        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        const QImage warned = painted();
        QVERIFY(pixelsNear(warned, orange) > 0);
        QCOMPARE(outside(warned), QString());
    }

    void screenAndPaperColours()
    {
        const QPalette dark = Theme::darkPalette();
        const SchematicColors screen = screenColors(dark);
        QCOMPARE(screen.ink, dark.color(QPalette::WindowText));
        QCOMPARE(screen.cold, Theme::coldWaterColor());
        QCOMPARE(screen.hot, Theme::hotWaterColor());
        QCOMPARE(screen.warning, Theme::warningColor());
        const SchematicColors paper = paperColors();
        QCOMPARE(paper.ink, QColor(Qt::black));
        QCOMPARE(paper.cold, Theme::coldWaterColor());
        QCOMPARE(paper.hot, Theme::hotWaterColor());
        QCOMPARE(paper.warning, QColor(0xc0, 0, 0));

        const QColor background = dark.color(QPalette::Window);
        QVERIFY(showImage(paintedImage(draw(), background, screen), u"drawing"_s));
        QVERIFY(showImage(paintedImage(draw(), Qt::white, paper), u"drawing-paper"_s));
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        QVERIFY(showImage(paintedImage(draw(), background, screen), u"drawing-warnings"_s));
        QVERIFY(showImage(paintedImage(draw(), Qt::white, paper), u"drawing-warnings-paper"_s));
    }

    void crowdedUnitDoesntOverlap()
    {
        crowd();
        QVERIFY(m_project.fixtures().size() >= 8);
        for (const PortRef &outlet : m_project.outlets())
            QVERIFY2(m_project.pipeOn(outlet), qPrintable(outlet.id + u' ' + outlet.port));
        QVERIFY(std::ranges::any_of(m_project.manifold(Line::Cold), [](const PlacedPart &part) {
            return part.type == u"manifold-4"_s;
        }));
        QCOMPARE(m_project.manifold(Line::Hot).size(), 2);
        for (const Language language : { Language::English, Language::Russian, Language::Kazakh }) {
            installLanguage(language);
            const SchematicDrawing drawing = draw();
            QCOMPARE(drawing.routes().size(), m_project.pipes().size());
            QCOMPARE(overlappingLabels(drawing), QString());
            QCOMPARE(labelOutside(drawing), QString());
            QCOMPARE(shapeOutside(drawing), QString());
            QCOMPARE(sharedStretch(drawing), QString());
        }
        installLanguage(Language::English);
        QVERIFY(showImage(paintedImage(draw(), Qt::white, paperColors()), u"drawing-crowded"_s));
    }

    void tutorialUnitPrintsPortrait() { QCOMPARE(print().orientation(), QPageLayout::Portrait); }

    void pngIsA4WhiteCorner()
    {
        QTemporaryDir folder;
        SchematicPrint page = print();
        const QString path = folder.filePath(u"page.png"_s);
        QCOMPARE(page.writePng(path), QString());
        const QImage image(path);
        QCOMPARE(image.size(), QSize(1654, 2339));
        QCOMPARE(image.pixel(0, 0), qRgb(255, 255, 255));
        const QRect drawing
                = page.layout(image, pngPrintable(image)).drawing.toAlignedRect() & image.rect();
        QVERIFY(pixelsNear(image.copy(drawing), Qt::black) > 0);
    }

    void pdfIsA4()
    {
        QTemporaryDir folder;
        const QString path = folder.filePath(u"page.pdf"_s);
        QCOMPARE(print().writePdf(path), QString());
        const QSizeF box = mediaBox(path);
        QVERIFY2(std::abs(box.width() - 595.28) <= 1 && std::abs(box.height() - 841.89) <= 1,
                 qPrintable(u"%1 x %2"_s.arg(box.width()).arg(box.height())));
    }

    void warningsSitAboveTheDrawing()
    {
        QCOMPARE(print().warningLines(), QStringList{ u"No warnings"_s });

        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        const SchematicPrint page = print();
        QCOMPARE(page.warningLines(), texts());
        QCOMPARE(page.warningLines().size(), 2);
        QCOMPARE(page.drawing().warnings(), schematicWarnings(m_project));
        const QImage image = pngPage(page.orientation());
        const SchematicPrint::Layout layout = page.layout(image, pngPrintable(image));
        QCOMPARE(layoutFault(layout, pngPrintable(image)), QString());
        QVERIFY(layout.warnings.height() >= 2 * warningLineHeight(image) - 0.5);
    }

    void warningsArePaintedInTheWarningColour()
    {
        QTemporaryDir folder;
        // the warning-coloured pixels in the warnings' block of the written page
        const auto red = [&](const QString &name) {
            SchematicPrint page = print();
            const QString path = folder.filePath(name);
            if (!page.writePng(path).isEmpty())
                return -1;
            const QImage image(path);
            const QRect block = page.layout(image, pngPrintable(image)).warnings.toAlignedRect()
                    & image.rect();
            return pixelsNear(image.copy(block), paperColors().warning);
        };
        QCOMPARE(red(u"none.png"_s), 0);
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        QVERIFY(red(u"warned.png"_s) > 0);
    }

    void drawingNeverAboveTrueSize()
    {
        Project single(embeddedCatalog());
        add(single, u"ball-valve"_s, { Line::Cold, 0 });
        m_project.replace(single);
        const SchematicPrint page = print();
        const QImage image = pngPage(page.orientation());
        const QRectF drawing = page.layout(image, pngPrintable(image)).drawing;
        const qreal unit = image.logicalDpiX() / 25.4;
        QVERIFY(drawing.width() > 0);
        QVERIFY(drawing.width() <= page.drawing().size().width() * unit + 0.01);
        QVERIFY(qAbs(drawing.center().x() - pngPrintable(image).center().x()) < 0.5);
    }

    void manyWarningsWrapAboveTheDrawing()
    {
        installLanguage(Language::Kazakh);
        // the ids first: a removal renumbers the designations
        const QStringList gone{ named(u"CV1"_s), named(u"CV2"_s), named(u"PRV1"_s),
                                named(u"PRV2"_s) };
        for (const QString &id : gone)
            QVERIFY(m_project.removePart(id));
        const QList<Pipe> pipes = m_project.pipes();
        for (const Pipe &each : pipes)
            QVERIFY(m_project.removePipe(each.id));
        const SchematicPrint page = print();
        const qsizetype count = page.warningLines().size();
        QVERIFY(count >= 10);
        const QImage image = pngPage(page.orientation());
        const QRectF printable = pngPrintable(image);
        SchematicPrint::Layout layout = page.layout(image, printable);
        QCOMPARE(layoutFault(layout, printable), QString());
        QVERIFY(layout.warnings.height() >= count * warningLineHeight(image) - 0.5);

        // on paper narrower than the backflow warning, which needs the pipes, it wraps
        m_project.replace(tutorialUnit());
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        const SchematicPrint backflow = print();
        QCOMPARE(backflow.warningLines().size(), 2);
        const QRectF narrow(printable.topLeft(), QSizeF(printable.width() / 2, printable.height()));
        layout = backflow.layout(image, narrow);
        QCOMPARE(layoutFault(layout, narrow), QString());
        QVERIFY(layout.warnings.height() > 2.5 * warningLineHeight(image));
    }

    void crowdedUnitFitsOnePage()
    {
        crowd();
        for (const Language language : { Language::English, Language::Russian, Language::Kazakh }) {
            installLanguage(language);
            const SchematicPrint page = print();
            const QImage image = pngPage(page.orientation());
            QCOMPARE(layoutFault(page.layout(image, pngPrintable(image)), pngPrintable(image)),
                     QString());
        }
    }

    void pageIsTheSameInBothThemes()
    {
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        QTemporaryDir folder;
        const auto page = [&](const QString &name) {
            const QString path = folder.filePath(name);
            return print().writePng(path).isEmpty() ? QImage(path) : QImage();
        };
        const QImage dark = page(u"dark.png"_s);
        Theme::apply(Theme::Mode::Light);
        const QImage light = page(u"light.png"_s);
        QVERIFY(!dark.isNull());
        QCOMPARE(light, dark);
    }

    void writeFailureReturnsError()
    {
        QTemporaryDir folder;
        SchematicPrint page = print();
        QVERIFY(!page.writePng(folder.filePath(u"missing/x.png"_s)).isEmpty());
        QVERIFY(!page.writePdf(folder.filePath(u"missing/x.pdf"_s)).isEmpty());
        QVERIFY(QDir(folder.path()).isEmpty());
    }

    void pageWithAWarning()
    {
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        QTemporaryDir folder;
        for (const auto &[language, code] :
             { std::pair{ Language::English, u"en"_s }, std::pair{ Language::Russian, u"ru"_s },
               std::pair{ Language::Kazakh, u"kk"_s } }) {
            installLanguage(language);
            const QString path = folder.filePath(code + u".png"_s);
            QCOMPARE(print().writePng(path), QString());
            const QImage image(path);
            QVERIFY(showImage(image, u"page-"_s + code));
        }
    }

    void oddUnitsDraw()
    {
        const QString system = embeddedCatalog().pipes.first().id;
        // a manifold on an empty line, a fixture with no pipe, an empty hot line
        Project manifoldOnly(embeddedCatalog());
        const QString section = add(manifoldOnly, u"manifold-2"_s, { Line::Cold, 0 });
        const QString washer = manifoldOnly.addFixture({ {}, u"washing-machine"_s, 0 });
        QVERIFY(!manifoldOnly.addFixture({ {}, u"toilet-cistern"_s, 300 }).isEmpty());
        QVERIFY(!manifoldOnly
                         .addPipe({ {},
                                    { section, u"outlet-1"_s },
                                    { washer, u"cold"_s },
                                    system,
                                    2 })
                         .isEmpty());
        // a line with parts and no manifold
        Project bare(embeddedCatalog());
        add(bare, u"ball-valve"_s, { Line::Cold, 0 });
        add(bare, u"reducer"_s, { Line::Cold, 1 });
        // a fixture piped to the wrong line and one with no pipe
        const QString kitchen = fixture(u"kitchen-mixer"_s);
        unpipe(fixture(u"toilet-cistern"_s), u"cold"_s);
        unpipe(kitchen, u"hot"_s);
        unpipe(kitchen, u"cold"_s);
        pipe(Line::Cold, 1, { kitchen, u"hot"_s });
        pipe(Line::Hot, 1, { kitchen, u"cold"_s });

        for (const Project *project : { &manifoldOnly, &bare, &m_project }) {
            const QList<SchematicWarning> warnings = schematicWarnings(*project);
            const SchematicDrawing drawing(*project, warnings);
            QCOMPARE(overlappingLabels(drawing), QString());
            QCOMPARE(labelOutside(drawing), QString());
            QCOMPARE(shapeOutside(drawing), QString());
            QCOMPARE(sharedStretch(drawing), QString());
            QCOMPARE(drawing.routes().size(), project->pipes().size());
            QCOMPARE(drawing.fixtures().size(), project->fixtures().size());
            QSet<QString> warned;
            for (const SchematicWarning &warning : warnings)
                warned << warning.object;
            const QList<QString> marked = drawing.marks().keys();
            QCOMPARE(QSet<QString>(marked.cbegin(), marked.cend()), warned);
        }

        const SchematicDrawing hanging(manifoldOnly, {});
        QCOMPARE(hanging.symbols().size(), 1);
        const QRectF riser = labelRect(hanging, riserId(Line::Cold));
        QVERIFY(hanging.symbols().first().rect.top() > riser.bottom());
        QVERIFY(hanging.symbols().first().rect.left() > riser.left());
        QCOMPARE(SchematicDrawing(bare, {}).symbols().size(), 2);
        QVERIFY(SchematicDrawing(bare, {}).routes().isEmpty());
    }

private:
    [[nodiscard]] SchematicDrawing draw() const
    {
        return { m_project, schematicWarnings(m_project) };
    }

    [[nodiscard]] SchematicPrint print() const
    {
        return { m_project, u"flat"_s, QDate(2026, 12, 24) };
    }

    // The line's parts, side parts, sections and end, and its riser.
    [[nodiscard]] QSet<QString> lineObjects(Line line) const
    {
        QSet<QString> objects{ riserId(line) };
        for (const PlacedPart &part : m_project.lineParts(line)) {
            objects << part.id;
            if (const PlacedPart *side = m_project.sidePart(part.id))
                objects << side->id;
        }
        for (const PlacedPart &part : m_project.manifold(line))
            objects << part.id;
        if (const PlacedPart *end = m_project.manifoldEnd(line))
            objects << end->id;
        return objects;
    }

    // The tutorial unit crowded as far as the board takes it: one more section on each line where
    // it fits, every section widened to four outlets where that fits, both lines filled with tees
    // and their side parts and valves down to the board's bottom, and every outlet piped, hot
    // ones to mixers first.
    void crowd()
    {
        const Catalog &catalog = m_project.catalog();
        const auto tryAdd = [&](const QString &type, const Spot &spot) {
            return m_project.placement(type, spot) == Placement::Fits
                    ? m_project.addPart(partFromType(*catalog.part(type)), spot)
                    : QString();
        };
        const QStringList sections{ u"manifold-4"_s, u"manifold-3"_s, u"manifold-2"_s };
        for (const Line line : { Line::Cold, Line::Hot }) {
            for (const QString &type : sections) {
                const Spot end{ line, static_cast<int>(m_project.manifold(line).size()) };
                if (!tryAdd(type, end).isEmpty())
                    break;
            }
            for (int i = 0; i < m_project.manifold(line).size(); ++i) {
                const PlacedPart old = m_project.manifold(line).at(i);
                QVERIFY(m_project.removePart(old.id));
                if (tryAdd(sections.first(), { line, i }).isEmpty())
                    QVERIFY(!tryAdd(old.type, { line, i }).isEmpty());
            }
            const QList<std::pair<QString, QString>> fill{ { u"tee"_s, u"gauge-10"_s },
                                                           { u"ball-valve"_s, {} },
                                                           { u"tee"_s, u"arrestor"_s },
                                                           { u"check-valve"_s, {} } };
            for (int i = 0;; ++i) {
                const auto &[type, side] = fill.at(i % fill.size());
                const QString host = tryAdd(
                        type, { line, static_cast<int>(m_project.lineParts(line).size()) });
                if (host.isEmpty())
                    break;
                if (!side.isEmpty())
                    tryAdd(side, { line, 0, host });
            }
        }
        const QString system = catalog.pipes.first().id;
        for (const Line line : { Line::Hot, Line::Cold }) {
            const QString port = line == Line::Hot ? u"hot"_s : u"cold"_s;
            for (const PortRef &outlet : m_project.outlets()) {
                const auto spot = m_project.spot(outlet.id);
                if (!spot || spot->line != line || m_project.pipeOn(outlet))
                    continue;
                std::optional<PortRef> inlet;
                for (const PortRef &free : m_project.inlets()) {
                    if (free.port == port && !m_project.pipeOn(free)) {
                        inlet = free;
                        break;
                    }
                }
                if (!inlet) {
                    const QString type
                            = line == Line::Hot ? u"kitchen-mixer"_s : u"toilet-cistern"_s;
                    double x = Board::FloorLeft;
                    while (x < Board::FloorRight
                           && m_project.fixturePlacement(type, x) != Placement::Fits)
                        x += 10;
                    const QString id = m_project.addFixture({ {}, type, x });
                    QVERIFY(!id.isEmpty());
                    inlet = PortRef{ id, port };
                }
                QVERIFY(!m_project.addPipe({ {}, outlet, inlet.value_or(PortRef{}), system, 2 })
                                 .isEmpty());
            }
        }
    }

    static QString add(Project &project, const QString &type, const Spot &spot)
    {
        const QString id = project.addPart(partFromType(*project.catalog().part(type)), spot);
        [&] { QVERIFY2(!id.isEmpty(), qPrintable(type)); }();
        return id;
    }

    [[nodiscard]] QStringList texts() const
    {
        QStringList result;
        for (const SchematicWarning &warning : schematicWarnings(m_project))
            result << warningText(m_project, warning);
        return result;
    }

    [[nodiscard]] QString named(const QString &designation) const
    {
        return partNamed(m_project, designation);
    }

    [[nodiscard]] QString fixture(const QString &type) const { return fixtureOf(m_project, type); }

    void flip(const QString &id)
    {
        PlacedPart part = *m_project.part(id);
        part.flipped = true;
        QVERIFY(m_project.updatePart(part));
    }

    void unpipe(const QString &id, const QString &port)
    {
        const Pipe *found = m_project.pipeOn({ id, port });
        QVERIFY(found);
        QVERIFY(m_project.removePipe(found->id));
    }

    // From an outlet of the line's first section, freeing it first.
    void pipe(Line line, int outlet, const PortRef &inlet)
    {
        const PortRef from{ m_project.manifold(line).first().id, u"outlet-%1"_s.arg(outlet) };
        if (const Pipe *taken = m_project.pipeOn(from))
            QVERIFY(m_project.removePipe(taken->id));
        const QString system = embeddedCatalog().pipes.first().id;
        QVERIFY(!m_project.addPipe({ {}, from, inlet, system, 2 }).isEmpty());
    }

    Project m_project{ embeddedCatalog() };
};

QTEST_MAIN(TestSchematicDrawing)
#include "tst_schematicdrawing.moc"
