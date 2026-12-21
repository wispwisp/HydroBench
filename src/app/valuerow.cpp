// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/valuerow.h"

#include "app/engineeringtext.h"
#include "app/language.h"

#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>

#include <algorithm>

using namespace Qt::StringLiterals;

// With a narrower range instead, the field would drop the digit that goes past it, and read a typed
// 11 as 1 where 9 is the most.
class LimitedSpinBox : public QDoubleSpinBox
{
public:
    using QDoubleSpinBox::QDoubleSpinBox;
    void setLimits(double min, double max)
    {
        m_min = min;
        m_max = max;
    }
    void stepBy(int steps) override
    {
        QDoubleSpinBox::stepBy(steps);
        setValue(std::clamp(value(), m_min, m_max));
    }

private:
    double m_min = 0;
    double m_max = 0;
};

ValueRow::ValueRow(EngineeringValue value, QWidget *parent)
    : QWidget(parent)
    , m_value(value)
    , m_label(new QLabel(this))
    , m_spin(new LimitedSpinBox(this))
{
    const ValueSpec &spec = valueSpec(value);
    const QString key = QLatin1StringView(spec.key);
    setObjectName(u"valueRow_"_s + key);
    m_label->setObjectName(u"valueLabel_"_s + key);
    m_label->setWordWrap(true);
    m_spin->setObjectName(u"valueSpin_"_s + key);
    m_spin->setDecimals(spec.decimals); // before the range, which it rounds
    m_spin->setRange(spec.min, spec.max);
    m_spin->setLimits(spec.min, spec.max);
    m_spin->setSingleStep(spec.step);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_label, 1); // half each, so that the fields of a panel's rows line up
    layout->addWidget(m_spin, 1);
    connect(m_spin, &QDoubleSpinBox::editingFinished, this, &ValueRow::committed);
    m_spin->installEventFilter(this);
}

EngineeringValue ValueRow::value() const
{
    return m_value;
}

void ValueRow::showValue(double inUse, double defaultValue)
{
    QString name = valueName(m_value);
    if (const qsizetype beforeLast = name.size() - 2; name.at(beforeLast) == u' ')
        name[beforeLast] = QChar::Nbsp; // a lone ζ or λ never wraps onto a line of its own
    m_label->setText(name);
    m_spin->setLocale(languageLocale(currentLanguage())); // ru and kk read "12,5"
    m_spin->setSuffix(valueUnit(m_value));
    m_spin->setValue(inUse);
    m_shownText = m_spin->text();
    m_spin->setToolTip(tr("Default: %1").arg(valueText(m_value, defaultValue)));
}

void ValueRow::setLimits(double min, double max)
{
    m_spin->setLimits(min, max);
}

double ValueRow::typed()
{
    m_spin->interpretText();
    return m_spin->value();
}

// The halves stay equal only if each can hold the wider of the two.
QSize ValueRow::minimumSizeHint() const
{
    const int half = std::max(m_label->minimumSizeHint().width(), m_spin->sizeHint().width());
    return { 2 * half + layout()->spacing(), QWidget::minimumSizeHint().height() };
}

bool ValueRow::eventFilter(QObject *watched, QEvent *event)
{
    // The field keeps the focus after Enter, and its own text undo would take the undo and redo
    // keys. With nothing typed since, they are for the window's Undo and Redo.
    if (event->type() == QEvent::ShortcutOverride && m_spin->text() == m_shownText) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo))
            return true; // not accepted, so the shortcut goes ahead
    }
    if (event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        // A step of the arrows leaves the text no history to undo: back to the number in use.
        if (key->matches(QKeySequence::Undo)
            && !m_spin->findChild<QLineEdit *>()->isUndoAvailable()) {
            m_spin->setValue(m_spin->valueFromText(m_shownText));
            return true;
        }
        // Dot and comma both type the language's decimal point: the field would drop the other one
        // and read 1.5 as 15. But where thousands fit, the other one separates them, and an English
        // 12,000 must not become 12: there the field reads both itself.
        const QString point = m_spin->locale().decimalPoint();
        if (valueSpec(m_value).max <= 1000 && key->text() != point
            && (key->text() == u"."_s || key->text() == u","_s)) {
            QKeyEvent pointKey(QEvent::KeyPress, key->key(), key->modifiers(), point);
            QCoreApplication::sendEvent(m_spin, &pointKey);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
