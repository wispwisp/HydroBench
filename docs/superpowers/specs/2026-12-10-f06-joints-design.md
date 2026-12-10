# F06: joints, fittings and sealing (design)

Date: 2026-12-10 · Approved by the owner on 2026-12-10 · Roadmap: [F06](../../roadmap.md#f06-joints-fittings-and-sealing).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Joints (approach C)".
Builds on: [F05](2026-12-08-f05-cabinet-editor-design.md),
[F05a](2026-12-09-f05a-editor-questions-design.md).

## Intent

Today the parts on a line hang 30 mm apart, and nothing is in the gaps. In a
real cabinet every gap is a joint: a nipple, an adapter, the meter's nut
connectors, each sealed with flax, a gasket or something else. Joints are where
a beginner's unit leaks and where a professional's parts list gets long.

F06 fills the gaps. The app fits every joint by itself and seals it correctly,
so a unit that is only dragged together is right (owner, approach C). The user
can select any joint, add a union or an extension, and change the sealing of
each seal in it. The core knows which joints are wrongly sealed or can't be
made, and which parts can come out for service. Water (F08), leaks (F09) and
the pressure test (F12) build on that.

Why: beginners get a feel for unions and sealing without fitting every nipple
by hand, and professionals get real joints, which the parts list (F16) will
count. The tutorial (F13) teaches with it: unions around the meter and the
reducer so they can come out, flax on threads and a gasket under nuts, and a
hidden wrong joint that the pressure test finds.

## Goals

### Which joints

Every place where two things on the board screw together is a joint (proposed,
the owner did not object):

| Joint | Between | Exists when |
|---|---|---|
| Riser joint | the riser's end and the first line part | the line has a part |
| Line joint | two neighbouring line parts | always, for each pair |
| The drop | the line's last part, or the riser on an empty line, and the first manifold section, turning through the ¾″ elbow | the line has a manifold |
| Section joint | two neighbouring manifold sections | always, for each pair |
| End joint | the last section and its cap or air vent | there is a cap or vent |
| Side joint | a tee's or reducer's side port and its side part | there is a side part |

Manifold outlets and pipes are F07's.

### On the board

```
 Cold ┃
      │         riser joint: BV1 screwed straight onto the riser
 BV1 [ ]
      │         plain thread
 MV1 [ ]
      ╪         nipple
  F1 [ ]
      ⬢         nut connector: comes apart here
 WM1 [ ]
      ⬢         nut connector
 CV1 [ ]
      ╪         nipple
PRV1 [ ]─PG1
      ╪
  T1 [ ]─WA1
      │
      └──[ M1 ][ M2 ]C     the drop, with the ¾″ elbow at the corner
```

- **Each joint is drawn in its gap,** in code, with no new pictures: a short
  pipe piece along the line, horizontal on side and manifold joints, and an L
  with its corner at the elbow for the drop. It fills the gap and stays within
  the 30 mm the layout already leaves; the layout doesn't change.
- **A hex nut across the piece** marks where a fitting lets the line come
  apart: a union, or a nut connector. (A ball valve with union already shows
  its union in its own picture.)
- **A joint that no fitting can make** is drawn broken, in red: for example an
  arrestor (½″) on the reducer's ¼″ gauge port. It is never refused (ADR
  0015: the model refuses only what can't be built, and threads are a check
  that tells the user).
- **Clicking a joint selects it,** with the same highlight as a part, and the
  properties panel shows it. One thing is selected at a time, a part or a
  joint. Its click area is the whole gap, wider than the drawn piece, so a
  beginner can hit it at the default zoom (the gap is about 17 px long there).
- **Wrong sealing shows nowhere** (proposed, the owner did not object): the
  joint looks the same however it is sealed. The core knows; water shows it
  in F09, and the pressure test in F12. Showing it earlier would give away the
  tutorial's hidden wrong joint and turn sealing into a quiz instead of a
  consequence.
- Colours come from the palette at paint time, readable in the dark and the
  light theme, like the board's.

### In the properties panel

A selected joint:

```
 Joint F1 – WM1
 Fittings: nut connector
 Fitting  [Plain               ▾]     Plain / With a union / With an extension
 Seals    F1 – nut connector      [Flax with paste ▾]
          nut connector – WM1, nut [Gasket          ▾]
```

- **The title** names the two sides by designation, the riser as the cold or
  hot riser.
- **Fittings** lists what is in the joint, in order, or says the two are
  screwed together directly.
- **Fitting** offers the ways the app can make this joint (below). Choosing
  one is an edit, undoable.
- **Seals** has one row per place where two threads meet, each with its own
  sealing: flax with paste, sealing thread, PTFE tape, anaerobic gel, gasket.
  Each choice is an edit, undoable. The list's tooltips are the catalog's
  descriptions of each sealing, which say what it is for; the panel never
  says whether the choice is right.
- **A joint no fitting can make** shows why, for example "No fitting joins a
  ¼″ female port to a ½″ male thread", and no Fitting or Seals rows.

A selected line part gets one more row, the servicing check (the owner's
choice A):

```
 Comes out for service: no. It is screwed in between two threads with no
 union beside it.
```

or "Comes out for service: yes". There is no "Remove for service" command;
Delete stays as it is.

### The automatic fitting

The **plain** way to make a joint is the fewest fittings from the catalog
that join the two ends, so that at every meeting the threads are the same size
and of opposite gender. The roadmap's examples come out of this: a nipple
between two female ½″ threads, nothing between a male and a female ½″, an
adapter between ½″ and ¾″, a bushing under a gauge on a tee. Two rules come on
top:

- **The meter and the spacer always sit on nut connectors.** A ¾″ male end of a
  line part takes a nut connector, its nut on the part: the meter is modelled
  as a G¾ body with its kit of nut connectors (product design), and the spacer
  takes its place on them. Nut connectors are used nowhere else.
- **The drop always includes the ¾″ elbow,** because the line turns into the
  manifold there (ADR 0014's tutorial unit).

Pipe-to-thread fittings are never used: they are F07's.

**With a union** and **with an extension** are the fewest fittings that join
the two ends and include one union or one extension, under the same rules.
The Fitting list offers only the ways that exist for the joint; the plain one
is the default. So a nipple joint "with a union" becomes a nipple and a union.

A union or extension way is offered only where it needs no more adapters and
bushings than the plain way (builder's call). The catalog's unions and
extensions are ½″, so on the ¾″ joints between manifold sections and to the
cap, and on the reducer's ¼″ gauge port, they would need an adapter down and
another back up: the run would narrow to ½″ for no gain, and a joint with one
seal would get four. Those joints offer only the plain way. The riser joint,
the line joints, the drop, the air vent's joint and the tee's side joint offer
all three where they exist.

The tutorial unit (ADR 0014) comes out as: riser–BV direct; BV–MV direct; MV–F
nipple; F–WM and WM–CV nut connectors; CV–PRV and PRV–T nipples; the drop
nipple, ¾″ M × ½″ F adapter and elbow; sections and cap direct; PRV–gauge
direct; T–arrestor direct.

### Seals and their sealing

- **A seal** is each place in a joint where two threads meet. It is a **nut
  seal** if one of them is a loose nut (a nut connector's nut, a union's nut),
  otherwise a **thread seal**.
- **By default** a thread seal gets flax with paste and a nut seal a gasket
  (owner: the automatic sealing is correct).
- **The core's sealing check:** a thread seal is right with flax with paste,
  sealing thread or anaerobic gel, and with PTFE tape on ¼″ and ½″ but not on
  ¾″ ("PTFE tape alone on ¾″", product design); a gasket on a thread seal is
  wrong. A nut seal is right only with a gasket. The check names each wrong
  seal and why, for F09's leaks and F12's report.
- **The core's thread check:** a joint "fits" when a plain way exists. One that
  doesn't has no fittings and no seals.

### Keeping the user's choices

- A joint keeps the chosen fitting and sealing while its two sides stay
  neighbours (proposed, approved).
- Inserting, moving or deleting a part so that the two are no longer
  neighbours ends that joint; the new joints start plain and correctly sealed.
  Undoing that edit brings the old joint back with its choices.
- Flipping a part keeps its joints.
- Choosing another fitting resets that joint's seals to their defaults.

### The servicing check

A line part can come out for service when the joint above it or the joint
below it comes apart. A joint comes apart when one of its fittings has a
separable end (a union, a nut connector) or a part's port facing it is
separable (the outlet of a ball valve with union). The meter, on its nut
connectors, always can. The reducer between two nipples can't, and can once
either of its joints has a union.

A line part with nothing screwed onto its bottom end, the last part of a line
that has no manifold yet, can come out too: it unscrews (builder's call).
Only a part held at both ends by joints that don't come apart gets the "no".

### Edits, undo and the gate

- Choosing a joint's fitting and choosing a seal's sealing are edits: each is
  one undo step and asks the action gate first, as a new kind of user action
  (ADR 0018). A choice that changes nothing pushes nothing and asks nothing.
- Selecting a joint is not an edit.
- With a joint selected, Flip and Delete are disabled.
- While a part is dragged or moved over the board (the F05a preview), the
  joints are hidden, and they come back with the drop or the cancel.

## Non-goals

- Showing wrong sealing anywhere in the UI (F09, F12 show it by water).
- A "Remove for service" command (owner, choice A), and removing a part while
  leaving its fittings in place (F12 decides the meter-for-spacer swap).
- Joints of their own length: the gap stays 30 mm, and fittings never move
  parts.
- Pictures of fittings, or each fitting drawn separately on the board.
- Choosing fittings one by one, or a fitting that doesn't fit (approach A of
  the product design, rejected by the owner).
- "No sealing" as a choice.
- Fitting ratings in the panel, and anything for "Show engineering details"
  (F14).
- Pipes, manifold outlets and pipe-to-thread fittings (F07); the parts list and
  the pairing of flax and paste products (F16); saving joints (F10).

## Anti-goals

- A unit dragged together with a joint wrongly sealed, or without a fitting
  where the catalog has one.
- An edit refused because threads don't meet.
- A wrong seal that the board or the panel gives away before there is water.
- A joint that keeps a choice after its neighbours change, or an undo that
  doesn't bring a choice back.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). Joints,
  fittings, seals and the checks live in `hydrocore` with no GUI (ADR 0006).
- Red/green TDD (ADR 0008); GUI tests offscreen, driven by clicks on the board
  and the panel's widgets by object name; screenshots inspected.
- The MSVC rules in `docs/windows-ci.md`, starting with no raw `u"…"` literal
  where a `QStringView` is expected.
- Every new text in Russian, Kazakh and English; the translation check stays
  green.
- Each joint edit ships a command and an undo/redo test (ADR 0017); edits that
  end joints capture the choices they drop, so their undo restores them.
- **Two existing tests change,** and approving this design approves both:
  - `tst_catalog::connectionsMatchSpec` pins the fittings' ids and ends. It
    gains the coupling (id, ends and rating) and the union's female end as a
    nut.
  - `tst_properties` pins the empty panel's text, "Select a part to see its
    properties.", in two tests. Joints can be selected now, so the text becomes
    "Select a part or a joint to see its properties.", in Russian and Kazakh
    too.

  No other expected value changes. If another existing test turns out to pin
  something F06 changes, the builder stops and asks.

## Approaches

How joints live in the model (builder's pick; the owner left code design to the
builder):

- ***A. Worked out from the lines, only the user's choices stored:***
  **chosen.** The list of joints is derived on demand from the lines, the
  manifolds and the side parts, like positions and designations (ADRs 0015,
  0016). A joint is known by the two things it joins. The plain fitting is
  found by a small search over the catalog's fittings, so F19's additions work
  without code changes. Only joints the user changed are stored, keyed by
  their two sides; an edit that ends a joint drops its choice, and the edit's
  command keeps it for undo. Nothing can go stale.
- *B. Joints stored in the lines between the parts.* Every insert splits a
  joint, every delete merges two, and moves, the cap and the side parts must
  keep them right. More code and more stale state, for nothing the user sees.
- *C. Choices stored on a part, "the joint below me".* A union would stay under
  the reducer after a part is inserted, against the approved behaviour, and a
  placed part would carry facts about its neighbours, which ADR 0016 keeps out.

## Decided by the owner

- Every joint is visible and selectable; the app fits it and seals it
  correctly; the user changes the fitting (plain, union, extension) and each
  seal's sealing, undoably (roadmap, product design).
- The servicing check is a row in the properties panel, with no command
  (choice A, 2026-12-10).
- The look of joints is the builder's (2026-12-10).
- Approved as proposed (2026-12-10): all joints listed above; the coupling; a
  joint no fitting can make is drawn and explained, never refused; wrong
  sealing shows nowhere until water; choices kept while the neighbours stay
  and dropped when they change, undo restoring them; only fitting ways that
  exist are offered and changing one resets its seals; a union has two seals,
  its nut and its thread; the meter and spacer on nut connectors; the riser
  ends in a ½″ male thread.

## Builder's calls

- **The riser ends in a ½″ male thread,** so the first ball valve (½″ female)
  screws straight on. It is a core constant, not a catalog part.
- **A ½″ coupling (F × F) joins the catalog's fittings,** so that a ball valve
  straight above a meter reaches the meter's nut connector (coupling, then nut
  connector) instead of a ¾″ adapter screwed onto the meter's thread. If a
  maker's page for a ½″ F × F coupling can be verified under ADR 0013's rules
  (the Stout SFT series is the first place to look), it comes in as a product
  with its rating; otherwise it takes the derived rating of fittings without a
  product, 10 bar, and joins the list of gaps.
- **The union's female end is a loose nut** (`"nut": true` in
  `connections.json`), so a union has two seals, its nut and its thread, as the
  product design says. This simplifies the real union, whose nut sits between
  its two halves; what matters here is that it comes apart at a nut that seals
  with a gasket.
- PTFE tape is wrong on ¾″, from the product design's examples.
- Union and extension ways only where they need no extra adapters, so the ¾″
  manifold joints and the reducer's gauge port offer only the plain way.
- The last part of a line with no manifold can come out for service.
- The empty panel's text mentions joints.
- Joints are hidden during the drag preview rather than laid out with it.
- An ADR records the joint model: derived joints and their identity, the
  stored choices and how edits drop them, the plain fitting and its rules,
  seals and the sealing and thread checks, the servicing rule, and the catalog
  changes above.
- The roadmap's F06 entry is updated: the servicing bullet and the scenario
  follow choice A, and it gets its design and plan links.

## Scenario test

Adapted from the roadmap to choice A:

1. Build the cold line of the tutorial unit (ADR 0014) through the editor.
2. Click the joint between MV1 and F1, both female: the model and the panel
   show a nipple with two thread seals of flax with paste.
3. Click the joint above the meter: a nut connector, its nut seal with a
   gasket and its thread seal with flax with paste.
4. Choose flax with paste for the nut seal in the panel: the core reports the
   joint wrongly sealed, and the joint looks the same on the board.
5. Click the reducer: the panel says it can't come out for service, and so
   does the core.
6. Click the joint below it and choose "With a union": a nipple and a union;
   the reducer can now come out.
7. Undo: the union is gone and the reducer can't come out.

Screenshots at each step, plus the whole tutorial unit's joints in the dark and
light themes and a joint no fitting can make.

## Left to the builder

The data structures and the key of a joint, the search and how far it looks,
the drawing's sizes and colours, the panel's layout and wording, the order the
joints are listed in, and the tests beyond the scenario.
