// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/partslist.h"

#include <QList>
#include <QStringList>

class Project;

struct PartsTable
{
    QStringList header;
    QList<QStringList> rows;
};

// The rows worded in the current language: Item, Designation, Qty, Unit, Brand, Model, Article;
// without products the last three are left out.
[[nodiscard]] PartsTable partsTable(const Project &project, const QList<PartsRow> &rows,
                                    bool withProducts);
