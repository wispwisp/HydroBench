// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QList>
#include <QStringView>

#include <cstdint>

inline constexpr int OpenAir = -1;           // the open air at 0 bar, where water leaves
inline constexpr double PartBore = 15;       // mm: every part's ζ refers to it (ADR 0013)
inline constexpr double PipeFriction = 0.03; // λ: smooth plastic at household flows
inline constexpr double PourDischarge = 0.6; // an open port's discharge coefficient
inline constexpr int MaxSolveRounds = 100;

enum class ElementKind : std::uint8_t {
    Loss,    // both ways
    OneWay,  // a Loss that passes water only from `from` to `to`: a check valve
    Reducer, // a Loss while open; holding, its set point behind its resistance at `to`
};

struct Element
{
    ElementKind kind = ElementKind::Loss;
    int from = OpenAir;
    int to = OpenAir;
    double resistance = 0; // bar per (L/min)², > 0
    double setPoint = 0;   // bar; Reducer only
};

struct Network
{
    int nodes = 0;
    QHash<int, double> sources; // node -> the bar held there: the risers
    QList<Element> elements;
};

struct Solution
{
    QList<double> pressures; // bar by node; 0 where no source reaches
    QList<double> flows;     // L/min by element, positive from `from` to `to`
    bool settled = false;    // false: MaxSolveRounds ran out, and the last round is kept
};

[[nodiscard]] Solution solveNetwork(const Network &network);
[[nodiscard]] double lossResistance(double zeta, double boreMm); // ζ·ρ/(2A²), bar per (L/min)²
[[nodiscard]] double pipeResistance(double lengthM, double innerMm, double friction = PipeFriction);
[[nodiscard]] double threadBore(QStringView thread); // mm: "1/4" 8, "1/2" 15, "3/4" 20, else 15
