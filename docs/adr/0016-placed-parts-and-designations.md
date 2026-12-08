# 0016. Placed parts and designations

- **Status:** Accepted
- **Date:** 2026-12-08

## Context

A cabinet holds placed parts ([ADR 0015](0015-plumbing-model.md)). The user
needs to tell them apart in the editor, and later in printed lists and
schematics: "ball valve BV2" must name the same part on screen and on paper.
The user may flip an arrowed part against the flow and set the reducer's
pressure.

## Decision

### Ids

A placed part has an id `p<n>`, taken from a counter that only grows. An id is
never reused, even after the part is deleted; an undo restores a part under
its old id. Ids are internal and never shown.

### What a placed part stores

Its catalog type id, `flipped` and `setPoint`. Nothing else: not its
position (computed from the lists, ADR 0015), not its designation, and no
product. The owner chose generic parts, so brand and model are not part of
the placed part.

`flipped` is allowed only on parts with an arrow (`directional`); `setPoint`
only on a type with a catalog set point (the reducer), within
`MinSetPoint`..`MaxSetPoint`. `Project::updatePart` refuses anything else and
emits one `changed()`, or none when nothing differs.

### Designations

A designation is the catalog `designation` prefix plus a number per prefix,
counted in board order:

1. the cold line's parts from top to bottom, each followed by its side part;
2. the cold manifold's sections from left to right, then its cap or vent;
3. the hot line in the same order;
4. the controller;
5. the floor sensors from left to right (by x, not by the order placed).

They are worked out on demand by `Project::designation`, so deleting or
moving a part renumbers the others by itself. The prefixes (`BV`, `F`, `WM`,
`CV`, `PRV`, `T`, `PG`, `WA`, `P`, `M`, `C`, `AV`, `LC`, `LS`, ...) are the
catalog's `designation` field, one to three uppercase Latin letters.

They are Latin and never translated, so that a printed list, a schematic and
the screen agree whatever language the interface is in.

## Rejected alternatives

- **Stored designations** — they would go stale or leave gaps after a delete
  or a move, and an undo would have to restore them. Computing them from the
  order has no state to keep in step.
- **Translated abbreviations** — the Kazakh ones would be invented, and a list
  printed in one language would not match a schematic in another.
- **IEC 81346-2 codes** — they can't be checked without the paid standard.

## Consequences

- A part's designation can change when others are edited; nothing may keep it
  as an identity (use the id).
- Flipping a part with a side port moves the side part, because the port's y
  is mirrored; a flip that would carry the side part past `BottomLimit` is
  refused.
- Reading a designation costs a walk over the board; with a cabinet this size
  that is negligible.
