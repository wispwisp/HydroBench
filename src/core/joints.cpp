// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/joints.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

const QString NutConnector = u"nut-connector"_s;
const QString Elbow = u"elbow-3-4"_s;
const QString Union = u"union"_s;
const QString Extension = u"extension"_s;
const QString FlaxPaste = u"flax-paste"_s;
const QString Gasket = u"gasket"_s;
const QString PtfeTape = u"ptfe-tape"_s;

bool meets(const EndSpec &x, const EndSpec &y)
{
    return x.thread == y.thread && x.gender != y.gender;
}

const EndSpec &nearEnd(const FittingType &f, bool reversed)
{
    return f.ends[reversed ? 1 : 0];
}
const EndSpec &farEnd(const FittingType &f, bool reversed)
{
    return f.ends[reversed ? 0 : 1];
}

bool changesSize(const FittingType &f)
{
    return f.ends[0].thread != f.ends[1].thread;
}

struct Search
{
    const JointSide &a, &b;
    QString wayFitting; // "union", "extension" or empty
    bool elbow;
    QList<const FittingType *> candidates;
    QList<LinkedFitting> chain;
    int length = 0;

    [[nodiscard]] bool allowed(const FittingType &f, int position) const
    {
        const bool first = position == 0, last = position == length - 1;
        if (f.id == NutConnector)
            return (first && a.takesNutConnector) || (last && b.takesNutConnector);
        if ((first && a.takesNutConnector) || (last && b.takesNutConnector))
            return false;
        if (f.id == Union || f.id == Extension)
            return f.id == wayFitting;
        if (f.id == Elbow)
            return elbow;
        return true;
    }

    [[nodiscard]] bool countsRight() const
    {
        const auto count = [this](const QString &id) {
            return std::ranges::count(chain, id, &LinkedFitting::fitting);
        };
        if (!wayFitting.isEmpty() && count(wayFitting) != 1)
            return false;
        return count(Elbow) == (elbow ? 1 : 0);
    }

    bool extend(const EndSpec &facing)
    {
        const int position = int(chain.size());
        if (position == length)
            return meets(facing, b.end) && countsRight();
        for (const FittingType *f : candidates) {
            if (!allowed(*f, position))
                continue;
            for (const bool reversed : { false, true }) {
                if (!meets(facing, nearEnd(*f, reversed)))
                    continue;
                chain.append({ f->id, reversed });
                if (extend(farEnd(*f, reversed)))
                    return true;
                chain.removeLast();
            }
        }
        return false;
    }
};

std::optional<QList<LinkedFitting>> search(const Catalog &catalog, const JointSide &a,
                                           const JointSide &b, const QString &wayFitting,
                                           bool elbow)
{
    Search s{ a, b, wayFitting, elbow, {}, {}, 0 };
    for (const FittingType &f : catalog.fittings)
        if (f.pipe.isEmpty() && f.ends.size() == 2)
            s.candidates.append(&f);
    // A side that takes a nut connector always gets one, so it never joins directly.
    s.length = a.takesNutConnector || b.takesNutConnector ? 1 : 0;
    for (; s.length <= MaxFittings; ++s.length) {
        s.chain.clear();
        if (s.extend(a.end))
            return s.chain;
    }
    return std::nullopt;
}

int sizeChanges(const Catalog &catalog, const QList<LinkedFitting> &fittings)
{
    int n = 0;
    for (const LinkedFitting &l : fittings)
        for (const FittingType &f : catalog.fittings)
            if (f.id == l.fitting && f.ends.size() == 2 && changesSize(f))
                ++n;
    return n;
}

const FittingType *fittingById(const Catalog &catalog, const QString &id)
{
    const auto it = std::ranges::find(catalog.fittings, id, &FittingType::id);
    return it == catalog.fittings.end() ? nullptr : &*it;
}

} // namespace

EndSpec riserEnd()
{
    return { u"1/2"_s, Gender::Male };
}

std::optional<QList<LinkedFitting>> findFittings(const Catalog &catalog, const JointSide &a,
                                                 const JointSide &b, FittingWay way, bool elbow)
{
    auto plain = search(catalog, a, b, {}, elbow);
    if (way == FittingWay::Plain || !plain)
        return plain;
    auto result = search(catalog, a, b, way == FittingWay::Union ? Union : Extension, elbow);
    if (!result || sizeChanges(catalog, *result) > sizeChanges(catalog, *plain))
        return std::nullopt;
    return result;
}

QList<Seal> sealsOf(const Catalog &catalog, const JointSide &a, const JointSide &b,
                    const QList<LinkedFitting> &fittings)
{
    // Each meeting: the far end of one item, then the near end of the next.
    EndSpec far = a.end;
    QList<Seal> seals;
    const auto meet = [&seals](const EndSpec &x, const EndSpec &y) {
        const SealKind kind = x.nut || y.nut ? SealKind::Nut : SealKind::Thread;
        seals.append({ kind, x.thread, int(seals.size()), defaultSealing(kind) });
    };
    for (const LinkedFitting &l : fittings) {
        const FittingType *f = fittingById(catalog, l.fitting);
        if (!f || f->ends.size() != 2)
            return {};
        meet(far, nearEnd(*f, l.reversed));
        far = farEnd(*f, l.reversed);
    }
    meet(far, b.end);
    return seals;
}

QString defaultSealing(SealKind kind)
{
    return kind == SealKind::Nut ? Gasket : FlaxPaste;
}

SealingFault sealingFault(const Seal &seal)
{
    if (seal.kind == SealKind::Nut)
        return seal.sealing == Gasket ? SealingFault::None : SealingFault::WindingOnNut;
    if (seal.sealing == Gasket)
        return SealingFault::GasketOnThread;
    if (seal.sealing == PtfeTape && seal.thread == u"3/4"_s)
        return SealingFault::PtfeOnThreeQuarter;
    return SealingFault::None;
}

bool comesApart(const Catalog &catalog, const JointSide &a, const JointSide &b,
                const QList<LinkedFitting> &fittings)
{
    return a.end.separable || b.end.separable || fittingsComeApart(catalog, fittings);
}

bool fittingsComeApart(const Catalog &catalog, const QList<LinkedFitting> &fittings)
{
    return std::ranges::any_of(fittings, [&catalog](const LinkedFitting &l) {
        const FittingType *f = fittingById(catalog, l.fitting);
        return f && std::ranges::any_of(f->ends, &EndSpec::separable);
    });
}

QString pipeFitting(const Catalog &catalog, const QString &pipe, const EndSpec &port)
{
    for (const FittingType &f : catalog.fittings) {
        if (f.pipe != pipe || f.ends.size() != 1)
            continue;
        const EndSpec &end = f.ends.first();
        if (end.thread == port.thread && end.gender != port.gender)
            return f.id;
    }
    return {};
}
