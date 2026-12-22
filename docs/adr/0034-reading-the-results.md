# 0034. Reading the results

- **Status:** Accepted
- **Date:** 2026-12-22

## Context

A professional's unit misbehaves: a fixture runs weakly, something broke, the
alarm went off. Until F15 a pressure shows only where a gauge is fitted, no
reading is compared with its limit, the status bar names only the newest
problem and forgets it when it ends, and nothing shows simulated time.
[ADR 0025](0025-leaks-leak-controller-and-events.md) says "There is no log of
past events (a results dock is F15)". F15
([design](../superpowers/specs/2026-12-21-f15-reading-the-results-design.md))
adds a Results panel with a table of every object's pressures and flow against
its limits, and a timed log of what happened in the running unit.

A log is only worth reading if it agrees with the simulation: no line for
something that didn't happen, none missing, no effect before its cause, no
pressure the unit doesn't have. At ×60 several things happen within one tick,
and a click is only an attempt.

## Decision

**The simulation reports what happens.** `Simulation` has one new signal,
`logged(SimulationEvent)`. Each action on the running unit (a valve, a
fixture, a fault, a mop, a reset, a riser event, the pressure test's steps),
what the unit does by itself (a full tank, the controller's shut valves, the
test's stages) and each problem's start and end is an event with the moment's
simulated time. The events are queued as they take effect, down to the moment
within a step, and emitted together after the solve, so the order is the
order of cause and effect. What gets a line, its numbers and its order are
worked out in the core (ADR 0006); the app only words them (`eventtext`).

**Problems are compared in `watch()`.** After every solve the simulation works
out its problems: leaks, pours, what is broken, wet sensors, the alarm,
backflow at a riser, clogged meshes, then weak and dry fixtures. It logs what
ended, then what started, against the list of the previous `watch()`. Its
rules:
- **Each thing once.** An event whose own line says that a problem ended takes
  that problem off the list, so it gets no line of its own: "F1 cleaned",
  "M1 replaced", "Dishwasher switched off", "LC1 opened MV1, MV2". If the
  problem is still there, it starts again.
- **A fault and its leak are two things:** a hose can burst behind a shut
  valve and leak only when it opens. When both come at once, the fault's line
  is first.
- **A break has its line when it happens,** even where no water can leak yet.
- **A problem whose object is gone** (deleted, or taken away by an undo) ends
  with one "M1 removed" line for all its problems, as "no longer leaks" would
  not be true. Deleting something without a problem is a design edit and has
  no line.
- **The controller's valves** that shut at the same moment get one line.
- **An action comes before what it causes,** also within the same second, and
  what ended comes before what started.
- **An action that changes nothing has no line,** nor one that was refused,
  nor a design edit, undo, redo, a single pump stroke, a mesh's single step,
  the speed or the pause.

**A line's numbers are frozen in its event:** the pressure, the limit, the
flow, the knock and the leak's cause of that moment. A rating edited later
doesn't rewrite the past, and the risers' lines name what each riser really
has then.

**Names are kept as labels, not text.** The log keeps, with each event, an
`ObjectLabel` for every object its line names: the kind, the designation or
the fixture's catalog id, the fixture's number and the line. The line is
worded when it is shown, so a language switch rewrites every line, and an
edit that moves a designation renames the object in its lines, as the board
names it now. When the object is gone, its lines keep the last label it had:
"M1 removed" still says M1. The log records while the panel is closed and
while details are off, and starts over on New, Open and each tutorial page;
the replay that rebuilds a page leaves no lines. Clear empties it and leaves
the time alone.

**The table is a core function,** `resultRows(project, simulation)`: the rows,
their order (fixtures by floor x, their pipes, then each line from the riser
down), pressures, losses, limits, flows, states and marks. `resultCells()`
words a row in the app. The table works it out only while it can be seen: a
change marks it stale, and one refresh on the event loop takes several
changes together. A refresh updates rows in place, so the scroll and the
current row stay with their objects.

**The panel** is a dock along the bottom of the board only; the component list
and Properties keep their full height. It exists only while "Show engineering
details" is on, can be closed, and View → Results brings it back; the dock's
own item in the window's right-click menu is hidden, so View → Results is the
only way in. The side docks own the board's bottom corners only while it
shows, so with details off the window is laid out as before. Whether it is
open is remembered, between launches and when details go off and on; its height
and its tab are not, and the Table tab is in front. It opens high enough for
the table's header, the "Fixtures" heading and six fixture rows with the
sideways scroll bar and the tab frame, so that a weak fixture never needs a
scroll: a third of the board at 1280 × 800.

**The table's columns are as wide as their widest text,** the last one too, and
the panel scrolls sideways when they don't fit. Words are shortened where a
fixture's State would otherwise leave the view at the default window size. The
log follows its newest line unless the user has scrolled up, also when lines
came while it was hidden.

**What this amends:** ADR 0025's "There is no log of past events". The status
bar is unchanged: `conditions()` gets no new kinds, and it still names only the
newest problem going.

## Rejected alternatives

- **The window writes lines from the user's clicks** — a click is only an
  attempt: a click that changes nothing would get a line, and the order of
  what it caused would be guessed.
- **The window compares the unit before and after each tick** — at ×60 several
  things happen within one tick, and their times and order would be lost.
- **Lines kept as text** — they would not follow a language switch or a
  designation that moves.
- **A table row with only the pressure that counts against the limit** — the
  owner chose both sides and the loss between them, which show why a fixture
  is weak.
- **A stretched last column** — in a narrow panel it takes only the room left
  and cuts its own text short.

## Consequences

- `tst_eventlog` and `tst_results` pin the lines, their order and times, and the
  table's rows and numbers in the core; `tst_resultsgui` covers the words, the
  widgets and the spec's scenario.
- A new action on the running unit needs its event kind and its line, and a new
  kind of problem needs its place in `problems()`, its start and end and the
  "each thing once" rule of the action that ends it.
- A new kind of object needs its `ObjectLabel` and its rows.
- The log has no limit on its length within a session.
- The table costs nothing while the panel is closed or shows the log. With
  the table in front, it works its rows out only after a solve or an edit:
  a step that solves nothing, and a mop, change nothing it shows. A refresh
  takes about 4 ms on the tutorial's unit; a tick at ×60 that solves nothing
  costs about 0.2 ms, as with details off.
