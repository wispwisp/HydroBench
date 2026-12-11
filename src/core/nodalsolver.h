// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>

inline constexpr int ReferenceNode = -1;
inline constexpr double Gmin = 1e-9; // from every node to the reference

struct Conductance
{
    int a = ReferenceNode;
    int b = ReferenceNode;
    double g = 0;
};

// Node potentials solving G·P = I for nodes 0..injected.size()-1, with Gmin from every node to the
// reference. A branch whose ends are the same node is ignored. injected[i] flows into node i.
[[nodiscard]] QList<double> solveNodes(const QList<Conductance> &branches,
                                       const QList<double> &injected);
