// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/readings.h"

#include "app/language.h"

#include <QCoreApplication>
#include <QLocale>

#include <cmath>

namespace {
QString oneDecimal(double value)
{
    QLocale locale = languageLocale(currentLanguage());
    locale.setNumberOptions(QLocale::OmitGroupSeparator);
    // Half away from zero on the decimal value, as a reader expects, not on the binary one.
    const double rounded = std::round(value * 10) / 10;
    return locale.toString(rounded == 0 ? 0.0 : rounded, 'f', 1);
}
} // namespace

QString pressureText(double bar)
{
    return QCoreApplication::translate("Readings", "%1 bar").arg(oneDecimal(bar));
}

QString flowText(double litresPerMinute)
{
    return QCoreApplication::translate("Readings", "%1 L/min").arg(oneDecimal(litresPerMinute));
}

QString litresText(double litres)
{
    return QCoreApplication::translate("Readings", "%1 L").arg(oneDecimal(litres));
}
