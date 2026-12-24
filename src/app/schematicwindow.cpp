// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/schematicwindow.h"

#include "app/filesuffix.h"
#include "app/schematicprint.h"
#include "app/schematictext.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/project.h"

#include <QDate>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

// Paints the drawing fitted to the widget, at most twice true size, in the palette's colours.
class SchematicWindow::View : public QWidget
{
public:
    View(const SchematicDrawing &drawing, QWidget *parent)
        : QWidget(parent)
        , m_drawing(drawing)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QSizeF size = m_drawing.size();
        if (size.isEmpty())
            return;
        const double mmToPixels = logicalDpiX() / 25.4;
        const double scale
                = qMin(qMin(width() / size.width(), height() / size.height()), 2 * mmToPixels);
        const QSizeF drawn = size * scale;
        QPainter painter(this);
        const QPointF topLeft((width() - drawn.width()) / 2, (height() - drawn.height()) / 2);
        m_drawing.paint(painter, QRectF(topLeft, drawn), screenColors(palette()));
    }

private:
    const SchematicDrawing &m_drawing;
};

SchematicWindow::SchematicWindow(const Project &project, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , m_project(project)
    , m_drawing(project, schematicWarnings(project))
{
    setObjectName(u"schematicWindow"_s);
    m_savePdf = new QPushButton(this);
    m_savePdf->setObjectName(u"schematicPdfButton"_s);
    connect(m_savePdf, &QPushButton::clicked, this, [this] { chooseAndSave(true); });
    m_savePng = new QPushButton(this);
    m_savePng->setObjectName(u"schematicPngButton"_s);
    connect(m_savePng, &QPushButton::clicked, this, [this] { chooseAndSave(false); });
    m_warnings = new QLabel(this);
    m_warnings->setObjectName(u"schematicWarnings"_s);
    m_warnings->setTextFormat(Qt::PlainText);
    m_warnings->setWordWrap(true);
    m_view = new View(m_drawing, this);
    m_view->setObjectName(u"schematicView"_s);

    auto *top = new QHBoxLayout;
    top->addStretch();
    top->addWidget(m_savePdf);
    top->addWidget(m_savePng);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(m_warnings);
    layout->addWidget(m_view, 1);

    resize(QSize(700, 800).boundedTo(screen()->availableGeometry().size() * 0.9));
    connect(&project, &Project::changed, this, &SchematicWindow::rebuild);
    retranslateUi();
}

void SchematicWindow::setProjectName(const QString &name)
{
    m_name = name;
}

const SchematicDrawing &SchematicWindow::drawing() const
{
    return m_drawing;
}

bool SchematicWindow::savePdf(const QString &path)
{
    SchematicPrint print(m_project, exportName(), QDate::currentDate());
    const QString error = print.writePdf(path);
    if (!error.isEmpty())
        showError(path, error);
    return error.isEmpty();
}

bool SchematicWindow::savePng(const QString &path)
{
    SchematicPrint print(m_project, exportName(), QDate::currentDate());
    const QString error = print.writePng(path);
    if (!error.isEmpty())
        showError(path, error);
    return error.isEmpty();
}

void SchematicWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    else if (event->type() == QEvent::PaletteChange)
        colourWarnings();
    QWidget::changeEvent(event);
}

void SchematicWindow::showEvent(QShowEvent *event)
{
    if (!m_sized) {
        m_sized = true;
        widenForDrawing();
    }
    QWidget::showEvent(event);
}

// Widens until the drawing's width binds no sooner than its height, within the screen.
void SchematicWindow::widenForDrawing()
{
    const QSizeF drawn = m_drawing.size();
    if (drawn.isEmpty())
        return;
    const int margins = width() - m_view->width();
    const int wanted = qCeil(m_view->height() * drawn.width() / drawn.height()) + margins;
    const int available = qFloor(screen()->availableGeometry().width() * 0.9);
    resize(qMin(qMax(700, wanted), available), height());
}

void SchematicWindow::retranslateUi()
{
    setWindowTitle(tr("Unit schematic"));
    m_savePdf->setText(tr("Save as PDF…"));
    m_savePng->setText(tr("Save as PNG…"));
    rebuild();
}

void SchematicWindow::rebuild()
{
    m_drawing = SchematicDrawing(m_project, schematicWarnings(m_project));
    QStringList lines;
    for (const SchematicWarning &warning : m_drawing.warnings())
        lines << u"⚠ "_s + warningText(m_project, warning);
    m_warnings->setText(lines.isEmpty() ? noWarningsText() : lines.join(u'\n'));
    colourWarnings();
    m_view->update();
}

void SchematicWindow::colourWarnings()
{
    QPalette colours; // none set: the label takes the window's
    if (!m_drawing.warnings().isEmpty())
        colours.setColor(QPalette::WindowText, Theme::warningColor());
    m_warnings->setPalette(colours);
}

void SchematicWindow::chooseAndSave(bool pdf)
{
    const QString suffix = pdf ? u"pdf"_s : u"png"_s;
    QFileDialog dialog(this, pdf ? tr("Save as PDF") : tr("Save as PNG"),
                       Settings::savedFileFolder() + u'/' + tr("%1 - schematic").arg(exportName())
                               + u'.' + suffix,
                       pdf ? tr("PDF files (*.pdf)") : tr("PNG images (*.png)"));
    dialog.setObjectName(pdf ? u"exportSchematicPdfDialog"_s : u"exportSchematicPngDialog"_s);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString path = withSuffix(this, dialog.selectedFiles().value(0), suffix);
    if (path.isEmpty())
        return;
    if (pdf ? savePdf(path) : savePng(path))
        Settings::saveFileFolder(QFileInfo(path).absolutePath());
}

QString SchematicWindow::exportName() const
{
    return m_name.isEmpty() ? tr("Untitled") : m_name;
}

void SchematicWindow::showError(const QString &path, const QString &error)
{
    QMessageBox box(QMessageBox::Warning, u"HydroBench"_s,
                    tr("Can't save %1: %2").arg(QFileInfo(path).fileName(), error), QMessageBox::Ok,
                    this);
    box.setObjectName(u"exportErrorBox"_s);
    box.setTextFormat(Qt::PlainText); // the text holds a file name
    box.exec();
}
