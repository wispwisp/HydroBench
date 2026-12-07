# 0002. License: GPL-3.0-or-later, with statically linked LGPL Qt

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

HydroBench is open source and ships as one statically linked executable that
contains Qt. The Qt modules we use are available under LGPLv3. LGPLv3 allows
static linking only if users can relink the app against a modified Qt.
Publishing the full source of the app under a compatible license gives them
that. The repo already has a GPLv3 `LICENSE` file.

## Decision

- The app is licensed **GPL-3.0-or-later**. `LICENSE` stays as it is.
- Qt is used under LGPLv3. Because the whole app source is public under
  GPLv3, the relinking requirement is met.
- Every C++ file starts with `// SPDX-License-Identifier: GPL-3.0-or-later`.
  CMake, shell and YAML files start with
  `# SPDX-License-Identifier: GPL-3.0-or-later`. JSON and Markdown files are
  exempt.
- All SVG art is original (see CLAUDE.md) and falls under the project
  license.
- The About dialog comes in F20. It states the app license, says that Qt is
  used under LGPLv3 with a link to the Qt source, and lists third-party
  assets such as the embedded font ([0004](0004-dependencies.md)).

## Rejected alternatives

- **MIT, BSD or Apache-2.0** — a closed fork could ship static Qt without
  giving users a way to relink. GPL keeps every distribution compliant.
- **LGPLv3 for the app** — nobody links against this app, so it gains
  nothing.
- **A commercial Qt license** — not needed for an open-source project, and
  it costs money.
- **Dynamic linking to avoid the question** — it breaks the single-binary
  requirement.

## Consequences

- Contributions and third-party code or assets must be GPL-compatible.
- The About dialog and the release notes are part of license compliance.
