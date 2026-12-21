// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/results.h"

#include <QStringList>

class Project;

// A row's six cells in the current language: Object, Pressure, Lost, Limit, Flow, State.
[[nodiscard]] QStringList resultCells(const Project &project, const ResultRow &row);
