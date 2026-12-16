# F13: tutorial, the apartment water unit (design)

Date: 2026-12-16 · Roadmap: [F13](../../roadmap.md#f13-tutorial-the-apartment-water-unit).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Users and
levels" (the beginner), "Decided by the owner" (the tutorial's planted
mistake).
Builds on:
- [ADR 0014](../../adr/0014-plumbing-reference-data.md): the tutorial unit,
  which F13 refines;
- [ADR 0018](../../adr/0018-user-actions-and-the-gate.md): `UserAction` and
  the gate;
- [ADR 0021](../../adr/0021-joints.md): joints and seals;
- [ADR 0026](../../adr/0026-project-files.md): New, Open, Save and the
  launch path;
- [ADR 0028](../../adr/0028-pressure-test.md): the pressure test.

Ported from: Electricity's tutorial (engine, controller, panel, ring overlay,
texts, tests), per [ADR 0007](../../adr/0007-porting-from-electricity.md).

## Intent

CLAUDE.md: "The app starts with a tutorial that walks the user through
assembling a basic sanitary unit; keeping that basic flow simple takes
priority over features for complex cases."

The product design: "The tutorial is for beginners, and it should give them
a feel for building their own water unit." The beginner builds the
apartment unit step by step, learning what each part does and which
mistakes leak.

So the tutorial is the first thing a new user meets. It must be finishable
by someone who has never seen a riser cabinet. Its main path ends once the
unit is built, tested and running. What the simulation can show beyond that
is offered, not imposed.

## The owner's choices

- **B, a short main path with optional pages after it.** The main path
  covers the build, the pressure test and water on. Then a stopping page
  offers Finish or Next. Next continues with night pressure, water hammer,
  the burst hose and the pressure drop. Not "one path through everything"
  (A), and not "cut the events" (C).
- **P1, the learner prepares the pressure test by hand.** The learner does
  all four checks on the hot line, then puts everything back. Not "the
  tutorial prepares the line on one page" (P2). The main path is longer, but
  the learner does the real job.
- Approved without change ("Nothing missing, go ahead"):
  - the step outline below;
  - a gauge before each reducer;
  - a file opened at launch does not start the tutorial;
  - the holds run in a moment;
  - the planted mistake is a flax-sealed union nut below the hot reducer;
  - the optional pages as listed;
  - the builder writes the wording in all three languages;
  - the engine is a port of Electricity's.
- **(c), after the builder check: the pressure test's checks narrow to the
  pump's line.** F12's checks cover both lines, so preparing only the hot
  line left Pump refused until the cold meter, gauges and arrestor were off
  too. A plumber testing one line doesn't touch the other. So, in the app
  and not only in the tutorial: with no pump attached, the checks cover the
  whole unit, as now; once the pump is on a line, they cover that line only.
  Not "the learner strips the cold line too" (a), and not "the tutorial
  strips it" (b). This changes F12's approved design. The owner's choice
  approves changing the F12 tests that assumed whole-unit checks with a pump
  on (see "Change to F12" below).

## Goals

- First launch: the language chooser, then the tutorial on an empty board.
- A main path a beginner finishes: the cold line built part by part, the
  joints, the hot line, the kitchen mixer's pipes, the pressure test failing
  on the planted joint and then passing, and water on.
- A stopping page: what they built, Save, Finish, and Next for the optional
  pages.
- The optional pages: night pressure, water hammer, the burst hose, the
  pressure drop, then Finish.
- On every page, the one thing to do next is ringed. Anything else is refused
  with a line that says what to do instead.
- Back and Next work on every page. Skip asks before ending. Help → Tutorial
  starts again. The page is remembered between launches.
- Russian, Kazakh and English, switchable live, with no text cut off.

## Non-goals

- Engineering values (F14), reading the results (F15), the parts list (F16)
  and the printout (F17). The roadmap's step 12 names the parts list "added
  in F16". F13's stopping page has Save only, and F16 adds its button.
- Free play inside the tutorial: the gate allows only the next expected
  action.
- Pictures or video in the panel. Rings point at the real palette entries,
  ports and buttons instead.
- Testing the cold line. The page says the same test applies to it in a real
  flat.

## Anti-goals

These would make F13 a failure even if every test passed:

- **A dead end.** A page whose next action is refused, unreachable,
  off-screen or hidden behind a dock, so the learner can't go on.
- **The planted mistake shows itself before the test.** No puddle may
  appear, and no leak condition may be raised, before the first stroke.
  Once the pump raises the line, the drip under the joint and the status
  bar's leak line are the test doing its job.
- **Text a beginner can't follow:** jargon without a word of what it means,
  an instruction that names a designation the board doesn't show, or a page
  that asks two things at once.
- **The user's own work lost without asking.** Starting the tutorial from
  the Help menu over an unsaved unit must ask first, as New does.
- **Results that depend on timing.** Every page's outcome is the same at any
  speed and on any machine. The waits run simulated time, not wall time.
- **A tutorial that drifts from the app.** If a page's expected action no
  longer exists, or names a part the catalog doesn't have, a test must fail,
  not the learner.

## Approaches considered

**How far the main path goes** (the owner chose B):
- **A.** One path through all twelve proposed steps. Simplest to port, but
  the longest first run, and Skip is the only way out early.
- **B.** Build, test, water on, then a stopping page with Finish or Next for
  the events. It costs one small engine feature: a page with both Finish and
  Next.
- **C.** Cut the events. The shortest, but loses what the simulation is for.

**The pressure test's preparation** (the owner chose P1):
- **P1.** The learner does the four checks on the hot line and puts
  everything back: about 20 actions.
- **P2.** The tutorial prepares the line on one page: about 6 learner
  actions.

**The engine** (one sensible way: the port). The roadmap fixes the engine:
"steps as ordered lists of expected actions, used as the filter, the
completion check and Next". Electricity built exactly that (its ADR 0033,
after its first design proved too loose). The alternative is C++ step
classes with hand-written checks. It was dropped: it duplicates the gate's
knowledge, puts the texts in code, and loses the one list that drives
filter, completion and replay alike.

## The tutorial unit (ADR 0014, refined)

Both lines, top to bottom:
1. ball valve;
2. motorized valve;
3. Y-strainer (sump down);
4. meter with nut connectors (arrow with the flow);
5. check valve;
6. **a tee with a 0-10 gauge (new)**;
7. reducer with its 0-10 gauge;
8. a tee with the arrestor;
9. the ¾″ elbow into the manifold.

The cold line ends in two 3-outlet sections for the six fixtures. The hot
line ends in one 3-outlet section for the three mixers. Each manifold's free
end has a cap.

Why the new tee: today both gauges sit after the reducers and read 3 bar. The
gauge before the reducer reads the riser's 4 bar (7.5 at night pressure), so
"4 and 3 bar" and "the reducer holds at night" can be seen. A 0-10 gauge
covers 7.5 bar. ADR 0014's tutorial-unit paragraph is amended, which is why
F13 needs an ADR.

**Joints.** Every joint is correct (flax with paste on threads, a gasket
under nuts) except the planted one. Unions sit around the meter and around
the reducer, so each can be taken out. The learner chooses those unions on
the cold line on the joints page. The tutorial gives the hot line the same.

**The planted mistake.** The union nut below the hot reducer is sealed with
flax instead of a gasket. It sits below the reducer, so it sees 3 bar at the
pressure test and 3 bar in use.

**Water stays off until the test has passed.** Every valve starts closed
except the motorized valves (ADR 0024). The ball valve is first on each
line, so the inlet ball valves keep the water out through the build and
the test. No water reaches the planted joint before the test. The water-on page
is the first to open them, after the joint is fixed. The pages say this is
how a plumber works.

The leak controller and the floor sensors are not on the main path. The
burst-hose page places them.

## The pages

One expected action per line below unless marked "the tutorial". Each page
says what the part or action is for in a sentence or two. Designations come
from the board as built, never from the script.

### Main path

1. **The cabinet.** The two risers and where "your zone" starts: the first
   valve on each riser. Next only.
2. **The cold line, one page per part, top to bottom.** On each page the
   learner places the part from the palette at the ringed spot, and the text
   says what it does:
   1. ball valve: shuts the line off;
   2. motorized valve: the leak controller shuts it;
   3. Y-strainer, sump down: catches sand and rust;
   4. meter, arrow with the flow: counts the water;
   5. check valve: water only one way;
   6. tee with its gauge: what the riser gives;
   7. reducer with its gauge: lowers the pressure for the flat;
   8. tee with the arrestor: softens water hammer;
   9. manifold: shares water among the fixtures.

   Each side part (gauge, arrestor) is its own action on the same page as its
   host. The manifold page places both 3-outlet sections and the cap.
3. **The joints.** The learner opens the joints above and below the meter
   and the reducer and chooses the union way. The page explains: flax and
   paste on threads, a gasket under a union nut, unions so a part can come
   out. Seals stay as the app chooses them, which is correct.
4. **The hot line.** The tutorial builds it: the same chain, one 3-outlet
   section, the same unions, and the planted joint. One page says it is the
   same chain for hot water. The planted joint is not mentioned.
5. **The kitchen mixer.** The learner places it on the floor and runs its
   two pipes: cold manifold outlet to cold inlet, hot outlet to hot inlet.
   The tutorial then places the other fixtures with their pipes.
6. **The pressure test, on the hot line** (P1, checks narrowed by (c)).
   One page per stage:
   1. Turn the test mode on. The checklist shows the checks for both lines,
      unticked.
   2. Take the gauge off the hot gauge tee, before the reducer, and attach
      the pump on that free port. The checklist now covers the hot line only.
   3. Swap the hot meter for the spacer: take the meter out, place the
      spacer.
   4. Take off the reducer's gauge and the arrestor, and plug both ports.
   5. The inlet: the hot ball valve is already shut, and the page says why
      it must be. Open the hot manifold's three outlet valves, so the pipes
      are tested too. Then Plug the outlets.
   6. Pump to 9.0 bar. Strokes repeat until the needle reads 9.0 or more,
      and a stroke after that is refused. The needle falls at once. The
      status bar names the leaking joint and a drip shows under it: that is
      how the test finds a leak. The tutorial runs both half hours. The
      needle is at 0 well before the end, so there is nothing to release.
      The result is Failed, naming the joint below the reducer, outlined in
      red. This page is mostly watching.
   7. Open the named joint and change its seal to a gasket. Mop the floor.
      Pump to 9.0 again. The tutorial runs the first half hour, the learner
      releases to 6.0, the tutorial runs the second half hour, and the
      result is Passed. The page explains why the parts above the check
      valve are listed as untested: the check valve lets no pressure back
      up.
   8. Put it back: release to 0, take off the pump, put the meter, the two
      gauges and the arrestor back (removing the spacer and the plugs), and
      leave the test mode.
7. **Water on.**
   - Open both inlet ball valves. The gauges read 4 bar before the reducers
     and 3 after.
   - Open the kitchen mixer's cold outlet valve; its hot outlet is already
     open from the test. Turn the mixer on. The tutorial runs a minute, and
     the meters count.
   - The tutorial opens the other outlets. The learner turns on two more
     fixtures and sees the flow at the mixer drop.
   - Turn them off.
8. **The stopping page.** What was built and tested, in a few lines. Buttons:
   Save…, Finish, and Next ("See what can go wrong"). Finish ends the
   tutorial here.

### Optional pages (after Next on the stopping page)

Each page starts from the finished unit, with water on, and ends by
putting the unit back as it began. So the pages chain in order and replay
stays a single list.

A part taken out or put back with water on is done the way a plumber does
it: shut that line's inlet ball valve first, and open it again after.
Otherwise the open port pours (about 36 L/min from the arrestor's tee).

1. **Night pressure.** Turn it on. The gauge before the reducer reads 7.5
   bar, the one after still 3: the reducer holds. Turn it off.
2. **Water hammer.**
   - Turn the washing machine on, then off: the knock shows on the gauges.
   - Shut the cold inlet, swap the arrestor for a plug, and open it again.
     Do the washing machine again: a bigger knock. Without the arrestor it
     peaks near 9.6 bar, so nothing is damaged.
   - Shut the inlet, put the arrestor back, and open it.
3. **A burst hose.**
   - The tutorial places the leak controller and a floor sensor under the
     washing machine.
   - The learner bursts the washing machine's hose. Water reaches the
     sensor, and after the drive time the controller shuts both motorized
     valves.
   - Fix the hose, mop the floor, then reset the controller: the valves open
     again. A reset with the hose still burst would only shut them again.
4. **A pressure drop without the cold check valve.**
   - Shut the cold inlet, take out the cold check valve, and open it again.
   - Turn on the pressure drop, and open the kitchen mixer: hot water runs
     back into the cold riser and the cold meter counts down.
   - Turn the mixer off. Shut the inlet, put the check valve back, open it,
     and turn the drop off.
5. **The end.** Save…, and Finish.

## The engine (the port)

- **Steps as data.** `resources/tutorial/apartment.json` holds an ordered list
  of pages. Each page has an id, a title, a text, an optional result line,
  and an ordered list of expected actions. An action is one `UserAction` kind
  with its arguments, written in the board's terms: catalog ids for what is
  placed; designations and port names for parts, joints, outlets and
  fixtures; a line and a position for where a part goes. These are resolved
  to object ids at run time.
- **Two kinds of actions besides the learner's:**
  - **automatic:** the tutorial does it when it is reached, like building
    the hot line;
  - **waits:** simulated time runs in steps until a condition holds or a
    duration passes. Examples: until the test's stage ends, until the
    controller has shut, until the test is done. Waits never use wall time.
- **The clock.** During the tutorial the clock is paused, and the speed
  buttons are refused. Time moves only in the tutorial's waits. At any real
  speed, the planted seep drains the needle about 0.037 bar per simulated
  second, so at ×60 a beginner's strokes could never reach 9 bar. With time
  moving only in waits, every page comes out the same on any machine. A wait
  plays out visibly, as a short run of time, and the builder sets its pace.
- **Repeats.** Where the learner repeats one action until a reading holds
  (strokes to 9.0 bar, releases to 6.0 or 0), the step is written as
  "repeat until", not as a fixed count. A stroke once the needle reads 9.0
  or more is refused, so overpumping can't damage the unit in the tutorial.
- **The filter.** The tutorial is the app's `ActionGate` (ADR 0018). Only the
  next expected action passes. Anything else is refused with a line naming
  what to do next.
  - New, Open, Undo and Redo are refused during the tutorial.
  - Save passes only where Save is expected.
  - Clicks that change nothing, like selecting, panning and zooming, are
    not actions and always work. The speed buttons are refused (see the
    clock).
  - Attach the pump asks the gate twice (ADR 0028): first without a port
    (the panel's button), then with the port (the board's click). Both pass
    when the next expected action is attaching at that port.
- **Completion and Next.** The learner's matching action ticks off the next
  item. A page is done when every item is ticked. Next is ringed then.
  Pressing Next on an unfinished page performs the rest of its actions, so
  the learner can watch instead of doing. Nothing advances on its own except
  automatic actions and waits inside a page.
- **Replay.** Every page starts by rebuilding from an empty project:
  1. reset the live state (valves, the test, faults, puddles, events);
  2. empty the undo stack;
  3. perform every earlier page's actions.

  Start, Back, Next, resuming and Help → Tutorial all use it. So a page
  always starts from the same state, whatever happened before.
- **Validation.** The script is checked against the catalog and the engine
  when loaded. A broken script fails a core test with every error listed.
  It never fails in front of the learner.
- **Progress** is kept in settings: the current page, and whether the
  tutorial has ended.

## Where it shows

- **The tutorial dock.**
  - Placement: on the right, above the Properties dock and the pressure
    test's dock. Movable, not closable.
  - Content: "Page N of M", the title, the text, a bold instruction line
    (what to do now), Back and Next, and a flat Skip tutorial button.
  - On the stopping page: Save…, Finish and Next. On the last page: Save…
    and Finish.
  - Labels wrap, scroll if long, and never cut words in any language.
- **Rings.**
  - What they mark: whatever the next action targets: a palette entry, a
    spot on the board, a port, a joint, a valve handle, a fixture, a
    toolbar button, a panel button or Next.
  - How: rings on widgets are drawn by an overlay that lets clicks through.
    Rings on the board are scene items.
  - The view: a ringed board target out of view is brought into view once,
    and the learner's own panning is not undone.
- **The status bar** shows the refusal line, as every other refusal does.
- **First launch:** the language chooser, then the tutorial on an empty
  board.
  - Later launches resume the remembered page, until the tutorial ends by
    Skip or Finish.
  - A file given at launch opens instead, and the tutorial waits for the
    next plain launch.
- **The Help menu** (new): Tutorial starts the tutorial from page 1. Over a
  unit with unsaved changes it asks first, as New does.
- **Ending:** Skip (after asking), Finish, or Finish on the stopping page.
  The board keeps the built unit, the gate is gone, and the user can carry
  on, save, or start a new unit.

## Texts

- The script holds English. Every text is registered for translation under
  the context "Tutorial". A core test checks that every script text is
  registered.
- Instruction lines and refusals are made in code under their own context,
  from the action and the board's designations. Example: "Place the ball
  valve at the ringed spot on the cold line."
- The builder writes the Russian and Kazakh texts. The Kazakh waits for a
  native review, as the rest does.
- Words: plain words first, then the trade term once, the way a plumber
  would explain it to a flat owner.

## Testing

- **Core:**
  - the script loads and validates;
  - a broken script is rejected with its errors;
  - every page replays from empty;
  - the filter passes only the next action and refuses the rest with the
    right reason;
  - the waits use simulated time only;
  - the planted joint leaks nothing before the test page;
  - the failed test names that joint, and the passed test passes;
  - every text is registered.
- **GUI:**
  - refusals, Back, Next performing the rest, Skip, Finish on the stopping
    page and at the end;
  - resuming at the remembered page;
  - first launch with and without a file;
  - Help → Tutorial over unsaved work;
  - a live language switch;
  - the rings sit on their targets and let clicks through.
- **Scenario test:** walk the whole tutorial, main path and optional pages,
  by real clicks and drags on the ringed targets. Assert each page's
  completion and the model after it. Save a screenshot of every page in
  Russian, and spot-check pages in Kazakh and English.
- Screenshots are looked at.
- The smoke test and the quality gates, as every feature.

## Change to F12 (the owner's choice c)

The pressure test's four checks narrow to the pump's line:
- **With no pump attached,** the checks cover the whole unit, as F12 built
  them.
- **With the pump on a line,** they cover that line only:
  - no meter on it;
  - no gauge or arrestor on it, and none of its ports open to the air;
  - its first valve shut;
  - the fixture outlets plugged (one button for the whole unit, as now).
- **The lock above 0 bar** (`guardsTest`) follows the same line.
- **ADR 0028** is amended.
- **F12 tests** whose expected values assume whole-unit checks with a pump on
  are changed. The owner's choice approves exactly those, and the plan lists
  each one.

## Calls made after the builder check

The builder check ran every page against the app's own simulation. These
calls followed it; the owner can change any of them:
- The clock is paused in the tutorial, and time moves only in its waits
  (see the engine).
- The failed run is watched, not driven. The needle falls to 0 inside stage
  1, so there is nothing to release. The leak line in the status bar and the
  drip during the test are how the test finds the joint.
- The learner opens the hot manifold's outlet valves before pumping, so the
  pipes are tested and only the parts above the check valve stay untested.
- A part swapped with water on is swapped with that line's inlet shut first.
- The burst-hose page has the learner fix the hose before the reset.
- Optional pages chain in order, each ending as it began.
- Taking the meter or check valve out drops the union choices on its
  joints. Putting it back restores them as automatic actions, so the unit
  stays as built.

## Left to the builder

- The JSON's exact shape and the names of the action kinds.
- The wording of every page in all three languages.
- Where exactly rings sit, and the dock's size.
- Which outlet each fixture uses.
- The order in which the tutorial places the other fixtures.
- Whether a page's automatic actions run before or after its text appears.
- How Next performs a page's remaining actions.
- Where the floor sensor sits.
- Whether the water-hammer page's knock damages anything follows F11's rules
  as they are. The page says what happens; the values are not tuned for the
  tutorial.
- New ADRs: the tutorial engine and steps, and the amendment to ADR 0014's
  tutorial unit.
