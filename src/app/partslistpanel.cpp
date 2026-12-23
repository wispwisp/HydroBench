// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/partslistpanel.h"

#include "app/filesuffix.h"
#include "app/partslisttext.h"
#include "app/settings.h"
#include "core/project.h"

#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

PartsListPanel::PartsListPanel(const Project &project, QWidget *parent)
    : QWidget(parent)
    , m_project(project)
{
    setObjectName(u"partsListPanel"_s);
    const std::array names{ u"plumbingBrandCombo"_s, u"leakProtectionBrandCombo"_s,
                            u"sealingBrandCombo"_s };

    auto *top = new QHBoxLayout;
    for (std::size_t i = 0; i < m_selectors.size(); ++i) {
        Selector &selector = m_selectors[i];
        selector.label = new QLabel(this);
        selector.combo = new QComboBox(this);
        selector.combo->setObjectName(names[i]);
        // "Any brand" changes length with the language.
        selector.combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        selector.combo->addItem(QString(), QString());
        for (const QString &brand : productBrands(project.catalog(), selector.group))
            selector.combo->addItem(brand, brand);
        const int saved = selector.combo->findData(Settings::savedBrand(selector.group));
        selector.combo->setCurrentIndex(qMax(saved, 0));
        connect(selector.combo, &QComboBox::currentIndexChanged, this,
                [this, group = selector.group, combo = selector.combo] {
                    Settings::saveBrand(group, combo->currentData().toString());
                    rebuild();
                });
        top->addWidget(selector.label);
        top->addWidget(selector.combo);
        top->addSpacing(12);
    }
    top->addStretch();
    m_savePdf = new QPushButton(this);
    m_savePdf->setObjectName(u"savePdfButton"_s);
    connect(m_savePdf, &QPushButton::clicked, this, [this] { chooseAndSave(true); });
    top->addWidget(m_savePdf);
    m_saveCsv = new QPushButton(this);
    m_saveCsv->setObjectName(u"saveCsvButton"_s);
    connect(m_saveCsv, &QPushButton::clicked, this, [this] { chooseAndSave(false); });
    top->addWidget(m_saveCsv);

    m_table = new QTableWidget(this);
    m_table->setObjectName(u"partsTable"_s);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->verticalHeader()->hide();
    m_table->setWordWrap(true);
    m_table->viewport()->installEventFilter(this);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(m_table);

    connect(&project, &Project::changed, this, &PartsListPanel::rebuild);
    retranslateUi();
}

void PartsListPanel::setProjectName(const QString &name)
{
    m_name = name;
}

Brands PartsListPanel::brands() const
{
    const auto chosen
            = [this](std::size_t i) { return m_selectors[i].combo->currentData().toString(); };
    return { .plumbing = chosen(0), .leakProtection = chosen(1), .sealing = chosen(2) };
}

bool PartsListPanel::savePdf(const QString &path)
{
    const auto document = partsListDocument(exportName(), brands(), exportTable());
    const QString error = writePartsListPdf(path, *document);
    if (!error.isEmpty())
        showError(path, error);
    return error.isEmpty();
}

bool PartsListPanel::saveCsv(const QString &path)
{
    QSaveFile file(path);
    const QByteArray text = csvText(csvLines(exportName(), brands(), exportTable()));
    if (!file.open(QIODevice::WriteOnly) || file.write(text) < 0 || !file.commit()) {
        showError(path, file.errorString());
        return false;
    }
    return true;
}

void PartsListPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QWidget::changeEvent(event);
}

bool PartsListPanel::eventFilter(QObject *watched, QEvent *event)
{
    // Fitting can show or hide a scroll bar, which resizes the viewport again.
    if (watched == m_table->viewport() && event->type() == QEvent::Resize && !m_fitting)
        fitColumns();
    return QWidget::eventFilter(watched, event);
}

void PartsListPanel::retranslateUi()
{
    m_selectors[0].label->setText(tr("Plumbing:"));
    m_selectors[1].label->setText(tr("Leak protection:"));
    m_selectors[2].label->setText(tr("Sealing:"));
    for (const Selector &selector : m_selectors)
        selector.combo->setItemText(0, tr("Any brand"));
    m_savePdf->setText(tr("Save as PDF…"));
    m_saveCsv->setText(tr("Save as CSV…"));
    rebuild();
}

void PartsListPanel::rebuild()
{
    const PartsTable table = partsTable(m_project, partsList(m_project, brands()), true);
    m_table->clear();
    m_table->setColumnCount(static_cast<int>(table.header.size()));
    m_table->setHorizontalHeaderLabels(table.header);
    m_table->setRowCount(static_cast<int>(table.rows.size()));
    for (int row = 0; row < table.rows.size(); ++row) {
        for (int column = 0; column < table.header.size(); ++column)
            m_table->setItem(row, column, new QTableWidgetItem(table.rows[row][column]));
    }
    fitColumns();
}

// The columns after Item fit their contents, Designation and Model up to a limit, and Item takes
// the width left, so that all columns show without scrolling while the dock is wide enough.
void PartsListPanel::fitColumns()
{
    constexpr int designationColumn = 1;
    constexpr int modelColumn = 5;
    m_fitting = true;
    const int character = m_table->fontMetrics().averageCharWidth();
    int others = 0;
    for (int column = 1; column < m_table->columnCount(); ++column) {
        m_table->resizeColumnToContents(column);
        // A long list of designations or a long product name wraps instead.
        if (column == designationColumn || column == modelColumn)
            m_table->setColumnWidth(column, qMin(m_table->columnWidth(column), character * 30));
        others += m_table->columnWidth(column);
    }
    m_table->setColumnWidth(0, qMax(m_table->viewport()->width() - others, character * 24));
    m_table->resizeRowsToContents();
    m_fitting = false;
}

void PartsListPanel::chooseAndSave(bool pdf)
{
    const QString suffix = pdf ? u"pdf"_s : u"csv"_s;
    QFileDialog dialog(this, pdf ? tr("Save as PDF") : tr("Save as CSV"),
                       Settings::savedFileFolder() + u'/' + tr("%1 - parts list").arg(exportName())
                               + u'.' + suffix,
                       pdf ? tr("PDF files (*.pdf)") : tr("CSV files (*.csv)"));
    dialog.setObjectName(pdf ? u"exportPdfDialog"_s : u"exportCsvDialog"_s);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(suffix);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString path = withSuffix(this, dialog.selectedFiles().value(0), suffix);
    if (path.isEmpty())
        return;
    if (pdf ? savePdf(path) : saveCsv(path))
        Settings::saveFileFolder(QFileInfo(path).absolutePath());
}

PartsTable PartsListPanel::exportTable() const
{
    const Brands chosen = brands();
    const bool anyBrand = chosen.plumbing.isEmpty() && chosen.leakProtection.isEmpty()
            && chosen.sealing.isEmpty();
    return partsTable(m_project, partsList(m_project, chosen), !anyBrand);
}

QString PartsListPanel::exportName() const
{
    return m_name.isEmpty() ? tr("Untitled") : m_name;
}

void PartsListPanel::showError(const QString &path, const QString &error)
{
    QMessageBox box(QMessageBox::Warning, u"HydroBench"_s,
                    tr("Can't save %1: %2").arg(QFileInfo(path).fileName(), error), QMessageBox::Ok,
                    this);
    box.setObjectName(u"exportErrorBox"_s);
    box.setTextFormat(Qt::PlainText); // the text holds a file name
    box.exec();
}
