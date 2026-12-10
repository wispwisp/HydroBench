# 0021. Joints

- **Status:** Accepted
- **Date:** 2026-12-10

## Context

Until F06 the parts on a line hung 30 mm apart with nothing in the gaps. In a
real cabinet every gap is a joint: a nipple, an adapter, the meter's nut
connectors, each sealed with flax, a gasket or something else. The
[F06 design](../superpowers/specs/2026-12-10-f06-joints-design.md) fills the
gaps: the app fits every joint by itself and seals it correctly, so a unit
that is only dragged together is right (owner, approach C of the product
design). The user can select any joint, add a union or an extension, and
change the sealing of each seal in it. The core knows which joints are wrongly
sealed or can't be made, and which parts can come out for service. Water
(F08), leaks (F09), the pressure test (F12) and the parts list (F16) build on
that.

Forces from earlier decisions: positions and designations are worked out from
the lines, not stored ([ADR 0015](0015-plumbing-model.md),
[ADR 0016](0016-placed-parts-and-designations.md)); a placed part carries no
facts about its neighbours (ADR 0016); the model refuses only what can't be
built (ADR 0015); commands capture what an edit takes away
([ADR 0017](0017-undo-and-redo.md)); every edit goes through the `Editor` and
the gate ([ADR 0018](0018-user-actions-and-the-gate.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends
[ADR 0013](0013-component-catalog.md) (the union's end, a new fitting),
ADR 0017 (the part commands capture joint choices) and ADR 0018 (a new user
action, `EditJoint`), which stay as written.

## Decision

### Joints are worked out from the lines, known by their two sides

Every place where two things on the board screw together is a joint:

| `JointKind` | Between | Exists when |
|---|---|---|
| `Riser` | the riser's end and the first line part | the line has a part |
| `Line` | two neighbouring line parts | always, for each pair |
| `Drop` | the line's last part, or the riser on an empty line, and the first manifold section, turning through the ¾″ elbow | the line has a manifold |
| `Section` | two neighbouring manifold sections | always, for each pair |
| `End` | the last section and its cap or air vent | there is a cap or vent |
| `Side` | a tee's or reducer's side port and its side part | there is a side part |

- `Project::joints()` works the list out on demand, in board order, from the
  lines, the manifolds and the side parts, as positions and designations are;
  `Project::joint(key)` gives one. Nothing about a joint is stored but the
  user's choices (below).
- A joint's key is `a + "|" + b`: the ids of its two sides, `a` above or left
  of `b`. A riser is `cold-riser` or `hot-riser` (`riserId`). Part ids are
  `p<n>`, so keys never collide with them. Flipping a part keeps its joints.
- A `Joint` carries its kind and line, its two sides and the threads facing
  each other, its two ends' positions, whether it fits, the ways offered, the
  way it is made, its fittings and seals from `a` to `b`, and whether it comes
  apart.

### Only the user's choices are stored

- `Project` keeps a `JointChoice` (the way, and one sealing per seal of that
  way, from `a` to `b`) by key, only for joints the user changed. A choice
  equal to the plain way with its default sealings is removed, never stored.
- `setJointChoice` refuses an unknown joint, a way that isn't offered, and
  sealings that aren't one known sealing per seal. Choosing another way resets
  that joint's seals to their defaults.
- `addPart`, `removePart` and `movePart` drop the choices of joints whose two
  sides are no longer neighbours; the joints that take their place start plain
  and correctly sealed. `updatePart` (flip, set point) drops nothing.
- The add, remove and move commands capture `jointChoices()` before the edit,
  and their undo puts them back with `restoreJointChoices`, so undoing the
  edit brings the old joint back with its choices. `copyStateFrom` copies the
  choices, so a preview's scratch project has them.

### The plain fitting

The plain way is the fewest fittings from the catalog that join the two ends,
so that at every meeting the threads are the same size and of opposite gender
(`findFittings`):

- The candidates are the catalog's fittings with no `pipe` and two ends.
  Pipe-to-thread fittings are never used: they are F07's.
- The search tries chains of 0 to `MaxFittings` (5) fittings, shortest first.
  At each length it tries the candidates in catalog order, each unreversed
  (its `ends[0]` facing side `a`) before reversed, and the first chain that
  joins is the answer. Catalog order breaks ties, so the fittings F19 adds work
  with no code change, and where one goes in `connections.json` decides which
  of two equal chains wins.
- **Nut connectors go on a line part's ¾″ male end, and nowhere else.** The
  meter is modelled as a G¾ body with its kit of nut connectors, and the spacer
  takes its place on them. A side that takes one has the nut connector next to
  it, its nut on the part, and no other fitting there.
- **The drop always includes the ¾″ elbow,** exactly once, because the line
  turns into the manifold there; no other joint has one.
- The catalog ids the code names are constants in `joints.cpp`: the fittings
  `nut-connector`, `elbow-3-4`, `union`, `extension`, and the sealings
  `flax-paste`, `gasket`, `ptfe-tape`.

The tutorial unit (ADR 0014) comes out as: riser–BV direct; BV–MV direct;
MV–F a nipple; F–WM and WM–CV nut connectors; CV–PRV and PRV–T nipples; the
drop a nipple, the ¾″ M × ½″ F adapter and the elbow; sections and cap direct;
PRV–gauge and T–arrestor direct.

### Union and extension ways

- **With a union** and **with an extension** are the fewest fittings that join
  the two ends with exactly one union or one extension in them, under the same
  rules. A plain nipple joint with a union becomes a nipple and a union.
- A union or extension way is offered only where a plain way exists and it
  adds no size-changing fitting (one whose two ends differ in thread) beyond
  the plain way's. The catalog's unions and extensions are ½″, so the ¾″
  joints between sections and to the cap, and the reducer's ¼″ gauge port,
  offer only the plain way.
- The ways are offered Plain first, and the plain way is the default.

### Seals and the two checks

- A seal is each meeting of two threads in a joint, from `a` to `b`. It is a
  nut seal if either end is a loose nut (`nut` in the catalog), otherwise a
  thread seal. A thread seal starts with `flax-paste`, a nut seal with
  `gasket` (owner: the automatic sealing is correct).
- **The thread check:** a joint fits when a plain way exists. One that doesn't
  has no ways, fittings or seals. It is drawn broken, in red, and the panel
  says which threads no fitting joins; it is never refused (ADR 0015).
- **The sealing check** (`sealingFault`): a thread seal is right with
  `flax-paste`, `sealing-thread` or `anaerobic-gel`, and with `ptfe-tape` on
  ¼″ and ½″; `ptfe-tape` on ¾″ (`PtfeOnThreeQuarter`) and a `gasket`
  (`GasketOnThread`) are wrong. A nut seal is right only with a `gasket`
  (`WindingOnNut` otherwise). The fault names why, for F09's leaks and F12's
  report.

### The servicing rule

- A joint comes apart when one of its fittings has a separable end (a union, a
  nut connector) or a side's port facing it is separable (the outlet of a ball
  valve with union).
- `Project::canComeOutForService(id)`: a line part can come out when the joint
  above it (riser or line joint) or below it (line joint or drop) comes apart.
  A line part with nothing screwed onto its bottom, the last part of a line
  with no manifold yet, can come out too: it unscrews. Only a part held at
  both ends by joints that don't come apart can't.
- The properties panel shows it as a row on a selected line part (owner,
  choice A, 2026-12-10). There is no command; Delete stays as it is.

### Editing a joint

- `UserAction::Kind::EditJoint` carries the joint's key in `joint`.
  `Editor::setJointWay(key, way)` and `Editor::setSealing(key, seal, sealing)`
  each ask the gate, then push a `JointChoiceCommand` that holds the joint's
  choice before and after: one undo step each.
- A choice that changes nothing (an unknown joint, seal or sealing, the same
  way or sealing, a way that isn't offered) stops before the gate: no command,
  no hint.
- Selecting a joint is not an edit. One thing is selected at a time, a part or
  a joint; with a joint selected, Flip and Delete are disabled.

### On the board

- Each joint is a `JointItem` drawn in code in its gap, above the board and
  below the parts: a short pipe piece, an L with its corner at the elbow for
  the drop, a hex nut across the piece where a fitting in it comes apart (a part's
  own union shows in the part's picture), and a break in
  red where it doesn't fit. Its click area is 24 mm across, wider than the
  piece.
- **Wrong sealing is never shown before water.** `JointItem` takes no sealing
  at all, and the panel never says whether a sealing is right; the sealing
  list's tooltips are the catalog's descriptions of each sealing. Water shows a
  wrong seal in F09, the pressure test in F12.
- **Joints are hidden during the drag preview** (ADR 0020) and while a placed
  part is moved. They are drawn where the model has the parts, so they would
  hang loose while the parts stand elsewhere; they come back with the drop,
  the release or the cancel.

### The catalog and the riser

- **The coupling** (`coupling`, ½″ F × ½″ F, 16 bar) joins the fittings, right
  after `extension` in `connections.json`, so that a ball valve straight above
  a meter reaches the meter's nut connector (a coupling, then the nut
  connector) instead of a ¾″ adapter screwed onto the meter's thread. Its
  product is Stout's «Муфта STOUT ВВ 1/2», SFT-0005-001212, 16 bar, in the
  "SFT threaded brass fittings" series, from
  [its page](https://www.stout.ru/catalog/rezbovye-fitingi/rezbovye-fitingi-latunnye-bez-pokrytiya/stout-mufta-vv-12/)
  accessed 2026-12-10 ("Тип резьбы: внутренняя", "Макс. рабочее давление,
  бар: 16"). One thread statement covers both ends of a single-size two-port
  fitting, as ADR 0013 accepted for the tee. `products.json` now holds 84
  products, Stout's 25.
- **The union's female end is a loose nut** (`"nut": true`), so a union has
  two seals, its nut and its thread. This simplifies the real union, whose nut
  sits between its two halves; what matters is that it comes apart at a nut
  that seals with a gasket.
- **The riser ends in a ½″ male thread** (`riserEnd()`), so the first ball
  valve (½″ female) screws straight on. It is a core constant, not a catalog
  part.

### What this amends

- ADR 0013: the coupling joins the fittings and the ratings table (16 bar,
  Stout SFT-0005-001212); the union's first end has `"nut": true`.
- ADR 0017: the add, remove and move commands also capture the joint choices
  an edit drops, and undo restores them; choosing a joint's way or a seal's
  sealing is an edit with its own command.
- ADR 0018: `UserAction` gains `EditJoint`, with the joint's key; the `Editor`
  gains `setJointWay` and `setSealing`.

## Rejected alternatives

- **Joints stored in the lines between the parts** (the design's approach B) —
  every insert splits a joint and every delete merges two, and moves, the cap
  and the side parts must keep them right: more code and more stale state, for
  nothing the user sees.
- **Choices stored on a part, "the joint below me"** (approach C) — a union
  would stay under the reducer after a part is inserted below it, against the
  approved behaviour, and a placed part would carry facts about its
  neighbours, which ADR 0016 keeps out.
- **Showing wrong sealing before water** — it would give away the tutorial's
  hidden wrong joint and turn sealing into a quiz instead of a consequence.
- **A "Remove for service" command** — the owner chose a check in the panel
  (choice A); a command would have to decide what happens to the fittings left
  behind and to the meter-for-spacer swap, which is F12's.

## Consequences

- A joint's choice can't go stale: it lives exactly while its two sides are
  neighbours. The price is that `joints()` runs the search again on every
  call, up to five times per joint, which is cheap for the few dozen parts a
  unit has.
- A new edit that changes who neighbours whom must drop the ended choices in
  `Project`, and its command must capture them for undo.
- New fittings are data (F19); their place in `connections.json` breaks ties,
  and a chain longer than `MaxFittings` is never found.
- A choice stays stored while its sides stay neighbours. If a flip ever
  changed the threads facing each other so that the chosen way is no longer
  offered, the joint would show plain while the choice stays stored; no part
  in today's catalog changes its ends when flipped.
- F09 and F12 read `fits` and `sealingFault`; F16 counts each joint's fittings
  and sealings (and pairs the flax and paste products); F10 saves the stored
  choices by key, which part ids keep stable.
