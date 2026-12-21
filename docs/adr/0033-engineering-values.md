# 0033. Engineering values

- **Status:** Accepted
- **Date:** 2026-12-18

## Context

Until F14 the simulation answers for a typical flat: risers at 4 bar, the
catalog's losses and ratings, a 9 bar test. A professional knows the real
numbers of a real flat. F14
([design](../superpowers/specs/2026-12-18-f14-engineering-values-design.md))
lets them put those in, in the same window, without a beginner seeing
anything new. There are seventeen such numbers on six kinds of object, and
each has to be checked, undone, saved and shown.

[ADR 0024](0024-live-state-beside-the-design.md),
[ADR 0026](0026-project-files.md),
[ADR 0027](0027-riser-events-water-hammer-and-clogging.md) and
[ADR 0028](0028-pressure-test.md) treat these numbers as constants of the
simulation, and the risers' day pressure as live state that a reset puts
back. ADR 0001 says accepted ADRs are never rewritten, so this ADR amends
them; they stay as written.

## Decision

**One setting,** Settings → Show engineering details, off by default and
remembered, shows the values where their objects are already edited. It
changes what is shown and nothing else.

**What belongs: does the value change what the simulation computes?** If
not, it isn't an engineering value.

**One mechanism for every value** (`core/engineering.h`):
- `EngineeringValue` names each value. One table, `ValueSpec`, gives its key
  in files, its range, its field's step and its decimals. The enum's order is
  the order of the rows.
- An object keeps only its own values, those that differ from their default,
  in an `EngineeringValues` map: on the placed part, the fixture, the pipe and
  the joint's stored choice. A value equal to its default is not kept.
- The defaults stay where they were: the catalog, the norm, or a constant
  (`RiserPressure`, `TestPressure` and the others moved to `engineering.h`,
  names and numbers unchanged).
- `Project` addresses every object by one string: a part's, pipe's or
  fixture's id, a joint's key, a riser's id or `pressureTestId()`.
  `valuesOf()` says which values it has, `value()` gives the one in use.
- `setOwnValues()` takes all of an object's values at once and is the check
  for edits of values: the object has the value, it is in range, and the
  working pressure is not above the test pressure. `setJointChoice()` checks
  the rating in a joint's choice the same way.

**A joint has one rating,** its own or its weakest fitting's. It is kept with
the joint's choice, so it follows the choice's rules
([ADR 0021](0021-joints.md)): it ends with the joint, undo brings it back,
and a choice that can't be used gives no rating either. A plain joint with
the default sealings is stored once it has a rating.

**The values are in effect while hidden.** A unit behaves the same for
everyone who opens it, and nothing marks a changed value in the basic view.

**The risers' and the pressure test's values belong to the unit,** so they
are in `Project`: undoable, saved, and not touched by `Simulation::reset()`.
Night pressure, the pressure drop, the pump and the running test stay live.

**`Project::replaced()` comes before `changed()`** when `replace()` puts
another unit in. Until F14, New and Open reset the water first and swapped
the unit after. With the pressures in the unit, that reset would solve the
old unit once more at its own 12 bar, and the damage, kept by id, would pass
to the new unit's parts. At `replaced()` the simulation forgets everything
live without a solve; the solve at `changed()` is the new unit's first. The
pressure test panel fills its fields again there too, so a number half typed
for the old unit isn't sent to the new one.

**What this amends:**
- ADR 0016: a placed part stores its own values too, beside its type,
  `flipped` and `setPoint`.
- ADR 0018: an edit of a value asks the gate as a new user action,
  `UserAction::Kind::EditValue` with the object's id, which is refused like any
  edit while the pump holds water and which the tutorial never expects.
- ADR 0021: a plain choice with the default sealings is still removed, unless
  it has a rating.
- ADR 0023: the values reach losses far below any in the catalog (ζ 0.01, a
  50 mm bore), where the rounding of a still element's pressures read as a
  flow and the solve never settled. So an element's conductance stops at
  `MaxConductance` 1·10⁸ (L/min)/bar, which no catalog loss reaches, and a flow
  reads as backward only below −`StillFlow` 1·10⁻⁵ L/min. That is ten times
  `FlowTolerance`, because a still element's rounding can exceed the latter: at
  16 bar and above even with catalog losses.
- ADR 0024: the risers' pressures are design, not live state.
- ADR 0025: a motorized valve shuts its own drive time after the alarm, so one
  drive can shut some valves before others. It ends when the last has shut;
  without a motorized valve it takes the catalog's 10 s. A time changed during
  the drive counts from the alarm. A reset during the drive opens the valves
  that alarm has already shut, and no other, so the pressure test refuses it
  too when one of them guards the pump's water. Deleting the last valve that is
  still shutting ends the drive, and bringing it back by undo leaves it open
  until the reset, as ADR 0025 leaves a valve placed while the alarm is Shut.
- ADR 0026: the file holds the values, and New and Open forget the water at
  `replaced()` instead of a reset before it.
- ADR 0027: the day, night and drop pressures, the arrestor's share and the
  litres of a clogging step are the defaults of the object's value. Of several
  arrestors in reach, the one that lets the least through counts and is the
  one named. A fast closer's closing time softens its spike (`closingShare`,
  ADR 0014).
- ADR 0028: the test pressure, the working pressure and the hold time are the
  defaults of the unit's.

## File format, version 2

A part, fixture, pipe or joint entry gets `"values": { "<key>": number }`, and
the root `"unit": { "cold-riser": {…}, "hot-riser": {…}, "pressure-test": {…} }`,
each only when it has own values. An unchanged unit's file differs from version
1 only in `version`. The upgrade step from 1 changes nothing else. The reader
sets an object's values in one `setOwnValues()` call (a joint's through
`setJointChoice()`), so a file is refused for an unknown key, a value that is
not a number, out of range or not the object's, an unknown object in `unit`,
and a working pressure above the test pressure.

## Rejected alternatives

- **A field per value on each struct** — the range check, the undo command,
  the file and the row would be written seventeen times.
- **Writing every value into every object** — bigger files, and a version 1
  file would change on its first save.
- **A separate table window, or unit-wide defaults** — the owner chose the
  panels that already edit each object (the design's approaches B and C).
- **The risers' pressures in `Simulation`, saved from there** — undo covers
  the design only.

## Consequences

- A new value is one enum entry, one table row, its default, and its use in
  the simulation.
- The keys are part of the file format: never renamed without an upgrade
  step.
- A value at its default is not in the file, so a later change of a catalog
  default changes the units that never set it.
- The add functions and `updatePipe()` take the values they are given
  unchecked, so undo puts an object back as it was. Whoever makes a new
  object's values goes through `setOwnValues()`.
