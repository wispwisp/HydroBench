# 0031. The pressure test follows the pump's line

- **Status:** Accepted
- **Date:** 2026-12-17

## Context

[ADR 0028](0028-pressure-test.md), "The checks and the edit lock", made the
four checks cover the whole unit, both lines, with or without a pump.

F13's tutorial
([design](../superpowers/specs/2026-12-16-f13-tutorial-design.md),
[ADR 0029](0029-tutorial.md), [ADR 0030](0030-the-tutorial-unit.md)) has
the learner test the hot line. With whole-unit checks, Pump stayed refused
until the cold meter, gauges and arrestor were off and the cold line's first
valve shut too. A plumber testing one line doesn't touch the other. After
the builder check the owner chose (c): once the pump is on a line, the
checks cover that line only, in the app and not only in the tutorial
(approved for F13 on 2026-12-16).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADR
0028's "The checks and the edit lock", which stays as written.

## Decision

**With no pump attached,** the four checks cover the whole unit, as ADR 0028
built them.

**With the pump on a line,** they cover that line only:
- `meters`, `fitted` and `open` keep only parts of the pump's line: its
  parts, side parts, manifold sections and end.
- `openLines` considers that line alone.
- `plugged` stays global: one button plugs the fixtures of the whole unit.

**The edit lock follows the same line.** `guardsTest()` no longer counts any
valve off the pump's line, its first valve and its manifold outlets
included.

## Rejected alternatives

- **The learner strips the cold line too** (the owner's (a)) — a plumber
  testing one line doesn't touch the other.
- **The tutorial strips the cold line** (the owner's (b)) — the same, and
  outside the tutorial the app would still ask for both lines.

## Consequences

- Two F12 tests changed with it, as the owner's choice approves.
  `tst_pressuretest::inletCheck`: the hot line's open first valve no longer
  counts while the pump is on cold, and counts again once the pump is taken
  off. `pumpFeedsOnlyOncePlugged`: a comment only.
- The checklist can change as the pump goes on or comes off: with the pump
  on, a check can tick though the other line still has its meter.
- See the design's "Change to F12".
