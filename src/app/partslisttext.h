// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/partslist.h"

#include <QList>
#include <QStringList>

#include <memory>

class Project;
class QTextDocument;

struct PartsTable
{
    QStringList header;
    QList<QStringList> rows;
};

// The rows worded in the current language: Item, Designation, Qty, Unit, Brand, Model, Article;
// without products the last three are left out.
[[nodiscard]] PartsTable partsTable(const Project &project, const QList<PartsRow> &rows,
                                    bool withProducts);

// The CSV's lines: the PDF's heading as two-field lines, an empty line, the header and the rows.
[[nodiscard]] QList<QStringList> csvLines(const QString &projectName, const Brands &brands,
                                          const PartsTable &table);

// The heading and the table, black on white whatever the theme.
[[nodiscard]] std::unique_ptr<QTextDocument>
partsListDocument(const QString &projectName, const Brands &brands, const PartsTable &table);

// Writes the document to A4 portrait pages; returns the error, "" on success.
[[nodiscard]] QString writePartsListPdf(const QString &path, QTextDocument &document);
