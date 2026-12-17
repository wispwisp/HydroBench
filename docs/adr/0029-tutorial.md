# 0029. The tutorial: pages as expected actions

- **Status:** Accepted
- **Date:** 2026-12-17

## Context

F13 is the first thing a new user meets: a tutorial that walks a beginner
through building the apartment water unit, from the cold line to a pressure
test and water on. The screen must show what to do next, let only that
action through, tell when a page is done and rebuild the unit at any page
for Back and resume. Design:
`docs/superpowers/specs/2026-12-16-f13-tutorial-design.md`.

This is a port of Electricity's tutorial (its ADR 0033), as
[ADR 0007](0007-porting-from-electricity.md) allows. It rests on:
- the layers: the script, the engine and the filter in `hydrocore`, the
  panel, the controller and the rings in the app
  ([ADR 0006](0006-core-and-app-layering.md));
- the gate and `UserAction` ([ADR 0018](0018-user-actions-and-the-gate.md));
- the joints keyed by their two sides
  ([ADR 0021](0021-joints.md));
- the solve in moments, and live state beside the design
  ([ADR 0023](0023-hydraulic-simulation-engine.md),
  [ADR 0024](0024-live-state-beside-the-design.md));
- the pressure test and its two-step pump attach
  ([ADR 0028](0028-pressure-test.md)).

## Decision

- **Pages as data.** `resources/tutorial/apartment.json` is an ordered list
  of pages. Each page is an ordered list of expected actions, written in
  board terms. The one list is the filter, the completion check and what
  Next performs. Automatic actions are done by the tutorial when it reaches
  them. A page marked `ending` is where Save is allowed.
- **References.** Objects are named, never by id, and resolved at run time:
  - `cold:tee#2` is the second tee on the cold line, `#1` by default;
  - `cold:tee#1/side` is the side part on it;
  - `fixture:kitchen-mixer` and `controller`;
  - a port adds `.outlet-2` or `.cold`; a joint is its two objects, in
    either order.

  The script holds no ids and no designations.
- **Waits** run simulated time only, in `TutorialWaitStep` (10 s) amounts
  between checks, up to `TutorialMaxWait` (7200 s) from where the wait
  began. Live and on replay the amounts are the same, so an outcome never
  depends on wall time.
- **Replay on every page start.** The project and the simulation are
  emptied, the earlier pages' actions are performed (waits included), then
  the page's leading automatic actions. Start, Back, Next, resume and
  Help → Tutorial all use it, so a page always starts from the same state.
- **The filter** (`Tutorial::check`) answers the gate with a `Refusal`.
  Its rules apply in this order:
  1. Undo, Redo, New and Open: **Locked**.
  2. `Speed`: **Clock**; the tutorial owns the clock.
  3. Save: allowed on an `ending` page, **Locked** elsewhere.
  4. While a wait runs: **Waiting**.
  5. A done page: **NotNow**.
  6. Otherwise the action must be the next item's kind, else **NotNow**. A
     matching kind must hit its target, else **WrongPlace**. A pipe with
     the right ports but another system is **WrongSystem**, naming the
     system to choose.
  7. Kinds the script cannot expect (moving, flipping, editing a part,
     moving or deleting a fixture, deleting or editing a pipe, cleaning a
     strainer): **NotNow**.

  Attach the pump is asked twice (ADR 0028): with no port from the panel,
  then with the port from the board. Either passes when attaching at the
  item's port is next.
- **What the gate cannot see.** It sees only the joint key, so a wrong way
  or sealing on the right joint passes the filter. The item stays unticked
  until the model shows the scripted choice, so the page stays open.
- **Two additions to `UserAction`.** `Speed` is a clock speed button (×1,
  ×10, ×60); pause never asks. `type` on `AddPipe` is the pipe's system, as
  the filter must tell PPR from PEX. A refused speed change puts the
  previous speed button back, and the clock keeps its speed.
- **Progress** is kept in settings: the page, and whether the tutorial was
  ended. Texts are English in the script, translated in the context
  "Tutorial".

### In the app

- **The dock.** The tutorial is a dock on the right, above Properties and
  the pressure test's dock, which stay tabbed together below it. It shows
  the page number, title, text and what to do now in bold, then Back and
  Next and a flat Skip tutorial. Texts that don't fit scroll; the window
  never grows for them. A `TutorialController` is the editor's gate while
  the tutorial runs; it fills the dock and writes the refusal on the status
  bar. Instructions name parts by their board designations (BV1, PRV2).
- **The paused clock and `Speed`.** Starting checks pause; ×1, ×10 and ×60
  are refused with a line saying that the tutorial runs the clock. Ending
  the tutorial checks ×1, so the clock runs as at launch.
- **Visible waits.** A wait runs on a 50 ms timer, 60 simulated s a tick,
  so the learner sees the gauges and meters move. Next during a wait does
  the rest of the page at once. Every exit stops the timer.
- **Help → Tutorial.** While the tutorial runs it starts again at page 1
  without asking; otherwise it asks to save unsaved changes first.
  Starting clears the file path: the tutorial's unit is a new one.
- **Quitting** doesn't ask while the tutorial runs, as the page is
  remembered.
- **Finish and the unsaved mark.** Save… shows on the ending pages and goes
  through the gate like File → Save. Finish, or Skip, keeps the unit and
  empties the undo history; unless it was saved during the tutorial, the
  unit stays marked unsaved, so closing asks before it is lost.
- **The pipe tool** goes off when the next item isn't a pipe, as with it on
  a click on a valve or a fixture does nothing. Next and Back cancel a pipe
  in progress and a pump pick; after Skip or Finish they stay, like the
  unit, as nothing is rebuilt.
- **The rings.** What the instruction names is ringed in amber, and the
  ring follows the pipe tool, a selected joint and a pump pick as the
  instruction does. On the board a ring is an ellipse in the scene, above
  the parts and taking no clicks. A part to place is ringed where it will
  sit, except one that goes between two others: a drop goes after the parts
  whose centres are above it, so that ring sits between their centres,
  where a drop at its middle puts the part. A palette entry, a toolbar or panel
  button, a Properties combo, Next or Finish get theirs from an overlay over
  the window, which lets clicks through and follows the widgets as they
  move, scroll or resize. New board rings come into view once: the view
  zooms out only if they don't fit, then scrolls as little as it takes,
  rather than centring them, so the learner's view moves least; fitting
  the board keeps them in. A ringed widget in a tabbed dock brings its dock
  to the front once; a tab picked afterwards covers the ring with the
  dock. A wait has no ring.

## Rejected alternatives

- **A saved project per page** — as many files as pages, to keep in step
  with each other; a replay of earlier actions needs only the script.
- **Pages in C++** — texts and order could not be read or checked as data.
- **Separate allow rules and completion conditions** — two lists that must
  agree; one list serves as filter, check and Next.
- **Real-time waits** — outcomes would depend on the machine.

## Consequences

- Every new user-facing change adds a `UserAction` kind, so the filter must
  decide on it; a kind the script cannot expect falls under rule 7.
- A broken script is a development error, found at load by a core test and
  never in front of the learner.
- Back and resume cost a replay of all earlier pages.
