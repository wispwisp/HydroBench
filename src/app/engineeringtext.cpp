// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/engineeringtext.h"

#include "app/language.h"

#include <QCoreApplication>
#include <QLocale>

QString valueName(EngineeringValue value)
{
    switch (value) {
    case EngineeringValue::DayPressure:
        return QCoreApplication::translate("Engineering", "By day");
    case EngineeringValue::NightPressure:
        return QCoreApplication::translate("Engineering", "At night");
    case EngineeringValue::DropPressure:
        return QCoreApplication::translate("Engineering", "During a drop");
    case EngineeringValue::RatedPressure:
        return QCoreApplication::translate("Engineering", "Rated pressure");
    case EngineeringValue::Loss:
        return QCoreApplication::translate("Engineering", "Loss coefficient ζ");
    case EngineeringValue::OutletLoss:
        return QCoreApplication::translate("Engineering", "Outlet loss coefficient ζ");
    case EngineeringValue::ClogLitres:
        return QCoreApplication::translate("Engineering", "Litres to clog by 10%");
    case EngineeringValue::FoulLitres:
        return QCoreApplication::translate("Engineering", "Fouls after");
    case EngineeringValue::KnockShare:
        return QCoreApplication::translate("Engineering", "Knock let through");
    case EngineeringValue::DriveTime:
    case EngineeringValue::ClosingTime:
        return QCoreApplication::translate("Engineering", "Closing time");
    case EngineeringValue::InnerDiameter:
        return QCoreApplication::translate("Engineering", "Inner diameter");
    case EngineeringValue::Friction:
        return QCoreApplication::translate("Engineering", "Friction factor λ");
    case EngineeringValue::Flow:
        return QCoreApplication::translate("Engineering", "Flow");
    case EngineeringValue::MinPressure:
        return QCoreApplication::translate("Engineering", "Minimum pressure");
    case EngineeringValue::TestPressure:
        return QCoreApplication::translate("Engineering", "Test pressure");
    case EngineeringValue::WorkingPressure:
        return QCoreApplication::translate("Engineering", "Working pressure");
    case EngineeringValue::HoldMinutes:
        return QCoreApplication::translate("Engineering", "Hold time, each stage");
    }
    return {};
}

QString valueUnit(EngineeringValue value)
{
    switch (value) {
    case EngineeringValue::DayPressure:
    case EngineeringValue::NightPressure:
    case EngineeringValue::DropPressure:
    case EngineeringValue::RatedPressure:
    case EngineeringValue::MinPressure:
    case EngineeringValue::TestPressure:
    case EngineeringValue::WorkingPressure:
        return QCoreApplication::translate("Engineering", " bar");
    case EngineeringValue::Loss:
    case EngineeringValue::OutletLoss:
    case EngineeringValue::Friction:
        return {};
    case EngineeringValue::ClogLitres:
    case EngineeringValue::FoulLitres:
        return QCoreApplication::translate("Engineering", " L");
    case EngineeringValue::KnockShare:
        return QCoreApplication::translate("Engineering", "%");
    case EngineeringValue::DriveTime:
    case EngineeringValue::ClosingTime:
        return QCoreApplication::translate("Engineering", " s");
    case EngineeringValue::InnerDiameter:
        return QCoreApplication::translate("Engineering", " mm");
    case EngineeringValue::Flow:
        return QCoreApplication::translate("Engineering", " L/min");
    case EngineeringValue::HoldMinutes:
        return QCoreApplication::translate("Engineering", " min");
    }
    return {};
}

QString valueText(EngineeringValue value, double x)
{
    QLocale locale = languageLocale(currentLanguage());
    locale.setNumberOptions(QLocale::OmitGroupSeparator); // as a spin box shows it
    return locale.toString(x, 'f', valueSpec(value).decimals) + valueUnit(value);
}
