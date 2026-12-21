// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/engineering.h"

#include <QString>
#include <QWidget>

class LimitedSpinBox;
class QLabel;

// A label and a spin box for one engineering value (ADR 0033). It edits nothing itself.
class ValueRow : public QWidget
{
    Q_OBJECT
public:
    explicit ValueRow(EngineeringValue value, QWidget *parent = nullptr);
    [[nodiscard]] EngineeringValue value() const;
    // The number, and the texts in the current language; a half-typed number is dropped.
    void showValue(double inUse, double defaultValue);
    // Where the arrows stop, inside the value's own range. A typed number may be past them.
    void setLimits(double min, double max);
    [[nodiscard]] double typed(); // reads the text typed so far
    [[nodiscard]] QSize minimumSizeHint() const override;
signals:
    void committed(); // Enter, or the focus leaving

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    EngineeringValue m_value;
    QLabel *m_label = nullptr;
    LimitedSpinBox *m_spin = nullptr;
    QString m_shownText; // what showValue() left in the field
};
