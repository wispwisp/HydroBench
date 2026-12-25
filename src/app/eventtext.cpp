// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/eventtext.h"

#include "app/conditiontext.h"
#include "app/pressuretesttext.h"
#include "app/readings.h"

#include <QCoreApplication>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {
class Log
{
    Q_DECLARE_TR_FUNCTIONS(Log)
};

QString faultSetText(const QString &fixture, FixtureFault fault)
{
    switch (fault) {
    case FixtureFault::None: // FaultRemoved
        return {};
    case FixtureFault::BurstHose:
        return Log::tr("%1: burst hose set").arg(fixture);
    case FixtureFault::Drip:
        return Log::tr("%1: drip set").arg(fixture);
    }
    return {};
}

QString nightOverText(double coldBar, double hotBar)
{
    const QString cold = pressureText(coldBar);
    const QString hot = pressureText(hotBar);
    if (cold == hot)
        return Log::tr("Night pressure over: the risers are at %1").arg(cold);
    return Log::tr("Night pressure over: the cold riser is at %1, the hot one at %2")
            .arg(cold, hot);
}

// As logText(), but a name it starts with can have a small first letter.
QString eventText(const Catalog &catalog, const LogEntry &entry)
{
    using Kind = SimulationEvent::Kind;
    const SimulationEvent &event = entry.event;
    const auto nameOf = [&](const QString &object) {
        return objectName(catalog, entry.labels.value(object));
    };
    const QString object = nameOf(event.object);
    const QString place = event.outlet == 0
            ? object
            : QCoreApplication::translate("PropertiesPanel", "%1 outlet %2")
                      .arg(object, QString::number(event.outlet));
    QStringList valves;
    for (const QString &valve : event.objects)
        valves << nameOf(valve);

    switch (event.kind) {
    case Kind::ValveOpened:
        return Log::tr("%1 opened").arg(place);
    case Kind::ValveShut:
        return Log::tr("%1 shut").arg(place);
    case Kind::SwitchedOn:
        return Log::tr("%1 switched on").arg(object);
    case Kind::SwitchedOff:
        return Log::tr("%1 switched off").arg(object);
    case Kind::KnockedOff:
        return knockText(catalog, entry.labels, event.knock);
    case Kind::Flushed:
        return Log::tr("%1 flushed").arg(object);
    case Kind::FaultSet:
        return faultSetText(object, event.fault);
    case Kind::FaultRemoved:
        return Log::tr("%1: fault removed").arg(object);
    case Kind::Mopped:
        return Log::tr("Floor mopped");
    case Kind::ControllerReset:
        return valves.isEmpty() ? Log::tr("%1: alarm over").arg(object)
                                : reopenedText(object, valves);
    case Kind::StrainerCleaned:
        // Its own entry: a cistern's "%1 flushed" is another word in Russian and Kazakh.
        return event.mesh == Mesh::Flushable ? Log::tr("%1 flushed", "a strainer").arg(object)
                                             : Log::tr("%1 cleaned").arg(object);
    case Kind::Replaced:
        return Log::tr("%1 replaced").arg(object);
    case Kind::NightOn:
        return nightText(event.bar, event.hotBar);
    case Kind::NightOff:
        return nightOverText(event.bar, event.hotBar);
    case Kind::DropOn:
        return dropText(event.bar);
    case Kind::DropOff:
        return Log::tr("Pressure drop over: the cold riser is at %1").arg(pressureText(event.bar));
    case Kind::TestModeOn:
        return Log::tr("Pressure test mode on");
    case Kind::TestModeOff:
        return Log::tr("Pressure test mode off");
    case Kind::OutletsPlugged:
        return QCoreApplication::translate("PressureTestPanel", "Fixture outlets plugged");
    case Kind::PumpAttached:
        return Log::tr("Hand pump attached to %1").arg(place);
    case Kind::PumpDetached:
        return Log::tr("Hand pump taken off");
    case Kind::TankFull:
        return Log::tr("%1 is full").arg(object);
    case Kind::ValvesShut:
        return valvesShutText(object, valves);
    case Kind::TestPumping:
        return Log::tr("Pumping started");
    case Kind::TestHolding:
        return Log::tr("Stage 1: %1 reached, the hold begins").arg(pressureText(event.bar));
    case Kind::TestLowering:
        return Log::tr("Stage 1 over: lower the pressure to %1").arg(pressureText(event.bar));
    case Kind::TestWorking:
        return Log::tr("Stage 2: %1, the hold begins").arg(pressureText(event.bar));
    case Kind::TestPassed:
        return testDoneText(event.line, true);
    case Kind::TestFailed:
        return testDoneText(event.line, false);
    case Kind::TestDropped:
        return Log::tr("Pressure test dropped");
    case Kind::LeakStarted:
        return leakText(catalog, entry.labels.value(event.object), event.leak, event.cause);
    case Kind::LeakEnded:
        return Log::tr("%1 no longer leaks").arg(object);
    case Kind::PourStarted:
        return Log::tr("Water pours from %1: %2").arg(place, flowText(event.flow));
    case Kind::PourEnded:
        return Log::tr("Water no longer pours from %1").arg(place);
    case Kind::Broke:
        return Log::tr("%1 broke at %2, rated %3")
                .arg(object, pressureText(event.bar), oneDecimal(event.limit));
    case Kind::Mended:
        return Log::tr("%1 is whole again").arg(object);
    case Kind::SensorWet:
        return wetText(object);
    case Kind::SensorDry:
        return Log::tr("%1 is dry").arg(object);
    case Kind::AlarmRaised:
        return alarmText(object);
    case Kind::BackflowStarted:
        return backflowText(event.object == riserId(Line::Cold) ? Line::Cold : Line::Hot);
    case Kind::BackflowEnded:
        return event.object == riserId(Line::Cold)
                ? Log::tr("Water no longer flows back into the cold riser")
                : Log::tr("Water no longer flows back into the hot riser");
    case Kind::Clogged:
        return cloggedText(object);
    case Kind::Unclogged:
        return Log::tr("%1 is no longer clogged").arg(object);
    case Kind::Fouled:
        return fouledText(object);
    case Kind::Unfouled:
        return Log::tr("%1 holds its setting again").arg(object);
    case Kind::WeakSupply:
        return Log::tr("%1 is weak: %2, needs %3")
                .arg(object, exactPressureText(event.bar), exactNumber(event.limit));
    case Kind::NoWater:
        return Log::tr("%1 has no water").arg(object);
    case Kind::SupplyBack:
        return Log::tr("%1 has enough pressure again: %2")
                .arg(object, exactPressureText(event.bar));
    case Kind::Removed:
        return Log::tr("%1 removed").arg(object);
    }
    return {};
}
} // namespace

QStringList namedObjects(const SimulationEvent &event)
{
    QStringList objects{ event.object };
    objects << event.objects;
    for (const LineKnock &hit : event.knock.lines)
        objects << hit.arrestor;
    objects.removeAll(QString());
    objects.removeDuplicates();
    return objects;
}

QString logText(const Catalog &catalog, const LogEntry &entry)
{
    QString text = eventText(catalog, entry);
    if (!text.isEmpty())
        text[0] = text.at(0).toUpper();
    return text;
}

QString logTime(double seconds)
{
    // The 1e-6 lets a moment cut at a whole second count.
    const auto whole = qint64(std::floor(seconds + 1e-6));
    return u"%1:%2:%3"_s.arg(whole / 3600)
            .arg(whole / 60 % 60, 2, 10, QChar(u'0'))
            .arg(whole % 60, 2, 10, QChar(u'0'));
}
