# 0032. Pipes and fittings break, and broken things are replaced

- **Status:** Accepted
- **Date:** 2026-12-18

## Context

[ADR 0025](0025-leaks-leak-controller-and-events.md) let a part break above
its rating and said "Fittings, pipes and fixtures keep no damage";
[ADR 0027](0027-riser-events-water-hammer-and-clogging.md) and
[ADR 0028](0028-pressure-test.md) repeated it for a knock and for the pump.
F14 ([design](../superpowers/specs/2026-12-18-f14-engineering-values-design.md))
lets the owner raise a riser to 16 bar, and the catalog rates pipes and
fittings. A unit then has weak joints and pipes, and a user who made a
mistake needs a way to put it right without a restart.

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADR
0025's "Fittings, pipes and fixtures keep no damage" (fixtures still keep
none), ADR 0027's and ADR 0028's repetitions of it, which stay as written.

## Decision

**What breaks.** A joint's fitting when the pressure in the joint goes
strictly above its rating, a pipe when the pressure at either end does, a
part as before. This holds for a steady pressure, the hand pump and a knock.
A joint has one rating, its weakest fitting's.

**Damage is kept by how the object is made now,** not by its id: a part by
its id, a pipe by id and system, a joint by key and fitting ids. Another pipe
system or fitting way is a new, whole object; going back brings the broken
one back, as does deleting and undoing. Damage of something no longer in the
unit stays in the map and isn't in `broken()`.

**Order.** When several things break in one solve, joints come first, then
pipes, then parts, so the newest broken thing is a part when there is one,
as the status bar and ADR 0025's condition list already assumed. `broken()`
and `leaks()` follow it.

**What a knock reaches.** Every joint between two parts it reaches and every
pipe of the line whose outlet valve is open; each feels the pressure there
plus the line's spike, after the arrestor. The peak shown stays the parts'
highest.

**The text** names the rating the object broke at: raising the rating
afterwards doesn't mend it and doesn't change the text.

**Replacing** (`replaceBroken(object)`, `replaceAllBroken()`) is a live
action on the simulation, as cleaning a strainer is:
- It is `UserAction::Kind::Replace` (`id` the object, "" for everything
  broken), asked of the gate, refused while the pump holds water ("Release
  the pressure first") and otherwise dropping the test as an edit does.
- It is never undoable and never marks the file changed; undoing a pressure
  doesn't mend what it broke either.
- A new one is whole: a mesh clean, a meter at 0. Valves, settings, joints
  and pipes stay, and the puddle stays until mopped.
- `replaceAllBroken()` takes only `broken()`, the unit's own.
- It solves at once, so what is still above its rating breaks again; the
  scene compares `breakOf` before and after and says so ("CV1 broke again at
  12.0 bar: lower the pressure first").
- The menu of a broken part, pipe or joint has "Replace with a new one", and
  "Replace everything broken" when two or more things are broken. A whole
  joint still has no menu; a broken one has only these.

## Rejected alternatives

- **Damage by id only** — a pipe changed to a stronger system would stay
  broken, and a broken one could be mended by an edit.
- **Replacing as an undoable edit** — damage is live and undo covers the
  design (ADR 0024).
- **Replace only what the user clicked** — a unit broken at 12 bar has
  several things broken; one click for all is the way back.

## Consequences

- Two existing tests changed in the F14 plan's first task, as the owner
  approved; this task changed none.
- A pipe leaks in its middle and a joint where it is.
