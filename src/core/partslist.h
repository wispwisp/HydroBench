// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"
#include "core/project.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

// The maker groups of the three brand selectors.
enum class BrandGroup : std::uint8_t { Plumbing, LeakProtection, Sealing };

struct Brands
{
    QString plumbing{}, leakProtection{}, sealing{}; // "" is any brand
};

// A row of the parts list, as data; the app makes its text.
struct PartsRow
{
    enum class Kind : std::uint8_t { Part, Fitting, Hookup, Pipe, Sealing, Gasket };
    Kind kind = Kind::Part;
    QString item{};             // catalog id: part, fitting, pipe or sealing
    QString material{};         // Sealing: the use's material
    QString thread{};           // Gasket: its size
    std::optional<Line> line{}; // Part: a manifold section's line
    QStringList designations{}; // Part, in board order
    int quantity = 0;           // pieces; Sealing: packs, 0 without a product
    double amount = 0;          // Pipe: m, the exact sum; Sealing: needed, in the use's unit
    std::optional<Product> product{};
};

// The selector an item's product is chosen by.
[[nodiscard]] BrandGroup brandGroup(const Catalog &catalog, const QString &item);

// Every brand with a product in that group, sorted case-insensitively.
[[nodiscard]] QStringList productBrands(const Catalog &catalog, BrandGroup group);

// UTF-8 with a BOM, ';' between fields, "\r\n" after each row; a field with ';', '"', CR or LF is
// quoted, its '"' doubled.
[[nodiscard]] QByteArray csvText(const QList<QStringList> &rows);

// The rows in the order of PartsRow::Kind.
[[nodiscard]] QList<PartsRow> partsList(const Project &project, const Brands &brands);
