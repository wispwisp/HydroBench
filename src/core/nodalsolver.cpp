// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/nodalsolver.h"

#include <cmath>
#include <utility>
#include <vector>

QList<double> solveNodes(const QList<Conductance> &branches, const QList<double> &injected)
{
    const auto n = static_cast<std::size_t>(injected.size());
    std::vector<double> m(n * n);
    std::vector<double> rhs(injected.begin(), injected.end());
    const auto at
            = [&m, n](std::size_t row, std::size_t col) -> double & { return m[row * n + col]; };

    for (const Conductance &branch : branches) {
        if (branch.a == branch.b)
            continue;
        const bool hasA = branch.a != ReferenceNode;
        const bool hasB = branch.b != ReferenceNode;
        const auto a = static_cast<std::size_t>(branch.a);
        const auto b = static_cast<std::size_t>(branch.b);
        if (hasA)
            at(a, a) += branch.g;
        if (hasB)
            at(b, b) += branch.g;
        if (hasA && hasB) {
            at(a, b) -= branch.g;
            at(b, a) -= branch.g;
        }
    }
    for (std::size_t i = 0; i < n; ++i)
        at(i, i) += Gmin;

    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivot = col;
        for (std::size_t row = col + 1; row < n; ++row) {
            if (std::abs(at(row, col)) > std::abs(at(pivot, col)))
                pivot = row;
        }
        if (pivot != col) {
            for (std::size_t k = col; k < n; ++k)
                std::swap(at(pivot, k), at(col, k));
            std::swap(rhs[pivot], rhs[col]);
        }
        for (std::size_t row = col + 1; row < n; ++row) {
            if (at(row, col) == 0.0)
                continue;
            const double factor = at(row, col) / at(col, col);
            for (std::size_t k = col; k < n; ++k)
                at(row, k) -= factor * at(col, k);
            rhs[row] -= factor * rhs[col];
        }
    }

    QList<double> potentials(injected.size());
    for (std::size_t i = n; i-- > 0;) {
        double sum = rhs[i];
        for (std::size_t k = i + 1; k < n; ++k)
            sum -= at(i, k) * potentials[static_cast<qsizetype>(k)];
        potentials[static_cast<qsizetype>(i)] = sum / at(i, i);
    }
    return potentials;
}
