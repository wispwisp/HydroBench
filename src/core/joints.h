// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"

#include <QList>
#include <QString>

#include <cstdint>
#include <optional>

enum class FittingWay : std::uint8_t { Plain, Union, Extension };
enum class SealKind : std::uint8_t { Thread, Nut };
enum class SealingFault : std::uint8_t { None, GasketOnThread, WindingOnNut, PtfeOnThreeQuarter };
inline constexpr int MaxFittings = 5; // the longest chain the search tries

struct JointSide // one side of a joint, as the search sees it
{
    EndSpec end;
    bool takesNutConnector = false; // a ¾″ male line-part end: the meter's kit goes on it
};

struct LinkedFitting
{
    QString fitting;       // catalog fitting id
    bool reversed = false; // its ends[1] faces side a
    friend bool operator==(const LinkedFitting &, const LinkedFitting &) = default;
};

struct Seal
{
    SealKind kind = SealKind::Thread;
    QString thread; // "1/4", "1/2" or "3/4"
    int after = 0; // between item after and after + 1: 0 is side a, 1..n the fittings, n + 1 side b
    QString sealing; // sealing id
    friend bool operator==(const Seal &, const Seal &) = default;
};

[[nodiscard]] EndSpec riserEnd(); // ½″ male
// The fewest fittings joining side a to side b the given way, from a to b; nullopt if none.
[[nodiscard]] std::optional<QList<LinkedFitting>> findFittings(const Catalog &catalog,
                                                               const JointSide &a,
                                                               const JointSide &b, FittingWay way,
                                                               bool elbow);
// One seal per meeting of two threads, from a to b, each with its default sealing.
[[nodiscard]] QList<Seal> sealsOf(const Catalog &catalog, const JointSide &a, const JointSide &b,
                                  const QList<LinkedFitting> &fittings);
[[nodiscard]] QString defaultSealing(SealKind kind);
[[nodiscard]] SealingFault sealingFault(const Seal &seal);
// Whether a fitting in it, or a side, has a separable end.
[[nodiscard]] bool comesApart(const Catalog &catalog, const JointSide &a, const JointSide &b,
                              const QList<LinkedFitting> &fittings);
// Whether a fitting in the chain has a separable end.
[[nodiscard]] bool fittingsComeApart(const Catalog &catalog, const QList<LinkedFitting> &fittings);
// The pipe-to-thread fitting of that pipe whose one end mates the port: the same thread, the
// opposite gender; "" if the catalog has none.
[[nodiscard]] QString pipeFitting(const Catalog &catalog, const QString &pipe, const EndSpec &port);
