// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

#include <cstdint>

class Project;

inline constexpr int ProjectFileVersion = 2;

struct OpenResult
{
    enum class Status : std::uint8_t { Opened, NotProjectFile, NewerVersion, Refused };
    Status status = Status::Opened;
    QString reason; // "<where>: <what>", English, for tests and debugging, never shown; "" if
                    // Opened
};

// Reads a file's contents into project, which must be new. Unless Opened, project holds part of
// the file and is to be thrown away.
[[nodiscard]] OpenResult readProject(const QByteArray &data, Project &project);
// The same from a file; a file that can't be read is NotProjectFile.
[[nodiscard]] OpenResult openProject(const QString &path, Project &project);
[[nodiscard]] QByteArray writeProject(const Project &project);
// Atomic (QSaveFile). On failure: false, error = the system's reason, an existing file unchanged.
bool saveProject(const QString &path, const Project &project, QString &error);
