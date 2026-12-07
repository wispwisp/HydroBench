# 0007. Porting from Electricity

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

HydroBench builds on Electricity, an earlier app by the same author that
simulates a switchboard. Its editor, catalog, undo, files, tutorial and
quality gates solve problems that HydroBench has too. Its electrical parts do
not apply to water. The reference app lives in the `electricity/` folder,
which git ignores until F20.

## Decision

- We port one piece per feature, the piece the roadmap names under **Ports**.
- Before porting, we read the Electricity file. Then we write the HydroBench
  version: renamed, with the electrical parts dropped, and kept simple. We
  never copy a file in whole without reading it.
- A ported test goes in first. It compiles against an empty stub and fails on
  its assertion. Then the code comes over.
- HydroBench docs and code never link into or include from `electricity/`.
  Each ADR stands on its own.
- F20 checks that nothing refers to `electricity/` before it stops being
  ignored.

## Rejected alternatives

- **Copy everything, then convert** — electrical ideas would leak into the
  water model, and nobody would read the code that came over.
- **A shared library with Electricity** — it ties two products together and
  slows both.

## Consequences

- Ports take longer than a copy, but each one is understood and tested.
- The `electricity/` folder is read-only reference material.
