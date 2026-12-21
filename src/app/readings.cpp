// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/readings.h"

#include "app/language.h"

#include <QCoreApplication>
#include <QLocale>

#include <cmath>

namespace {
QString number(double value, int decimals)
{
    QLocale locale = languageLocale(currentLanguage());
    locale.setNumberOptions(QLocale::OmitGroupSeparator);
    // Half away from zero on the decimal value, as a reader expects, not on the binary one.
    const double scale = decimals == 1 ? 10 : 100;
    const double rounded = std::round(value * scale) / scale;
    return locale.toString(rounded == 0 ? 0.0 : rounded, 'f', decimals);
}
} // namespace

QString oneDecimal(double value)
{
    return number(value, 1);
}

QString exactNumber(double value)
{
    return number(value, 2);
}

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

QString exactPressureText(double bar)
{
    return QCoreApplication::translate("Readings", "%1 bar").arg(exactNumber(bar));
}
