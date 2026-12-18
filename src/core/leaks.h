// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPointF>
#include <QString>

#include <cstdint>

inline constexpr double SeepResistance = 300; // bar per (L/min)²: 0.1 L/min at 3 bar
inline constexpr double LeakingFlow = 1e-6;   // L/min: less is no leak
inline constexpr double PuddleSpread = 300;   // mm across per √L
inline constexpr double MaxPuddleWidth = 600; // mm
inline constexpr double WettingLitres = 1e-6; // L: the least water that wets what it touches

enum class FixtureFault : std::uint8_t { None, BurstHose, Drip };
enum class LeakKind : std::uint8_t { Pour, Joint, Fault, JointDamage, PipeDamage, Damage };

struct Leak
{
    LeakKind kind = LeakKind::Pour;
    // "pour:<id>/<port>", "joint:<joint key>", "fault:<fixture id>"; "damage:<id>" for all three
    // kinds of damage
    QString key;
    // Pour, Damage: the part; Joint, JointDamage: the joint's key; Fault: the fixture; PipeDamage:
    // the pipe
    QString id;
    QString port;    // Pour: its open port; else ""
    double flow = 0; // L/min out
    QPointF point;   // mm, where it leaks; its water lands on the floor at point.x()
    friend bool operator==(const Leak &, const Leak &) = default;
};

struct Puddle
{
    QString source; // the key of the leak that fills it
    double x = 0;   // mm, its centre: where the water lands
    double litres = 0;
    friend bool operator==(const Puddle &, const Puddle &) = default;
};

struct Stretch // overlapping puddles, as one wet stretch of floor
{
    double left = 0, right = 0; // mm
    double litres = 0;
    friend bool operator==(const Stretch &, const Stretch &) = default;
};

[[nodiscard]] double puddleWidth(double litres); // mm: min(300·√L, 600); 0 for 0 L
// The litres a puddle centred at x needs to reach [left, right]: at least WettingLitres;
// infinity where its cap keeps it short.
[[nodiscard]] double litresToReach(double x, double left, double right);
[[nodiscard]] bool reaches(const Puddle &puddle, double left, double right);
// Puddles with water, joined where they overlap or touch, left to right.
[[nodiscard]] QList<Stretch> stretches(const QList<Puddle> &puddles);
