# 0001. Record architecture decisions as ADRs

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

HydroBench is built one feature per session, often by an agent that starts
without memory of earlier sessions. A decision that is not written down gets
argued again or broken by accident.

## Decision

We record every non-obvious architectural decision as an ADR in `docs/adr/`.

- Files are named `NNNN-kebab-case-title.md` and numbered from `0001`.
  `0000-template.md` is the template.
- Each ADR has a status, a date, Context, Decision, Rejected alternatives
  and Consequences.
- `docs/adr/README.md` is the index. A new or changed ADR updates the index
  in the same commit.
- An accepted ADR is never rewritten. A changed decision gets a new ADR, and
  the old one becomes `Superseded by NNNN`.
- CLAUDE.md asks for an ADR for every non-obvious decision. Read the index
  before changing architecture.

## Rejected alternatives

- **Notes in CLAUDE.md** — that file must not be edited.
- **A wiki** — it drifts from the code. ADRs are versioned with the code.
- **One architecture document** — one decision cannot be superseded without
  rewriting the rest, and the history is lost.

## Consequences

- A session reads the index cheaply and opens only the ADRs it needs.
- Each decision costs a little writing. Obvious choices get no ADR.
