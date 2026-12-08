// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/useraction.h"

#include <QString>

// Decides whether the user may do something right now (ADR 0018).
class ActionGate
{
public:
    virtual ~ActionGate() = default;
    // The text to show the user when the action is not allowed; "" lets it through.
    [[nodiscard]] virtual QString refusal(const UserAction &action) = 0;
};
