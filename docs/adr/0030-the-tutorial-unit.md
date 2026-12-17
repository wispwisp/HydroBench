# 0030. The tutorial unit

- **Status:** Accepted
- **Date:** 2026-12-17

## Context

[ADR 0014](0014-plumbing-reference-data.md), "The tutorial unit", fixed the
unit a beginner builds: on both lines a ball valve, a motorized valve, a
Y-strainer, a meter with nut connectors, a check valve, a reducer with a
0-10 gauge and a tee with the arrestor, then a ¾″ elbow into the manifold.
It said every joint is correct and that F13 may refine this.

F13's tutorial
([design](../superpowers/specs/2026-12-16-f13-tutorial-design.md),
[ADR 0029](0029-tutorial.md)) needs more from the unit:
- With both gauges after the reducers, both read 3 bar. The learner can't
  see what the riser gives, nor that the reducer holds at night.
- The pressure test swaps the meter for a spacer and takes the gauges and
  the arrestor off, so those parts must come out without turning the line.
- The owner chose a planted mistake for the test to find (the product
  design, "Decided by the owner"; approved for F13 on 2026-12-16).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADR
0014's "The tutorial unit", which stays as written.

## Decision

**The chain.** Both lines, top to bottom:
1. ball valve;
2. motorized valve;
3. Y-strainer, sump down;
4. meter with nut connectors, arrow with the flow;
5. check valve;
6. a tee with a 0-10 gauge (new);
7. the reducer with its 0-10 gauge;
8. a tee with the arrestor;
9. the ¾″ elbow into the manifold, as the joint search puts it there
   ([ADR 0021](0021-joints.md)).

The cold line ends in two 3-outlet sections, the hot line in one. Each
manifold's free end has a cap.

**The gauge before the reducer.** It reads the riser: 4 bar by day and 7.5
bar at night pressure ([ADR 0027](0027-riser-events-water-hammer-and-clogging.md)),
while the gauge after the reducer reads 3 bar in both. So "4 and 3 bar" and
"the reducer holds at night" can be seen. A 0-10 scale covers 7.5 bar. On
the hot line its port is also where the pump goes for the test.

**Unions.** The joints above and below the meter and above and below the
reducer take the union way (`FittingWay::Union`), so either part comes out
without turning the line. The learner chooses them on the cold line; the
tutorial gives the hot line the same. Every other joint keeps the app's
plain way, and every seal is correct: flax with paste on threads, a gasket
under nuts.

**The planted mistake.** The union nut below the hot reducer (the joint
between the reducer and the arrestor's tee) is sealed with flax instead of
a gasket. It sits below the reducer, so it sees 3 bar at the pressure test
and 3 bar in use. The hot-line page does not mention it. The test finds it:
the needle falls from 9 bar to 0, a drip forms under the joint, and the
result fails naming that joint. The learner changes the seal to a gasket
and tests again.

**Water stays off until the test has passed.** Every valve starts shut
except the motorized valves ([ADR 0024](0024-live-state-beside-the-design.md)),
and the ball valve is first on each line. So the inlet ball valves keep the
water out through the build and the test, and no water reaches the planted
joint before the first stroke. The water-on page is the first to open
them, after the joint is fixed.

**The fixtures,** all on PPR 20 pipes, by floor x in mm (ADR 0022's floor):

| Fixture | x | Cold outlet | Hot outlet |
|---|---|---|---|
| Kitchen mixer | -250 | section 1, outlet 1 | outlet 1 |
| Washbasin mixer | -100 | section 1, outlet 2 | outlet 2 |
| Bath and shower mixer | 50 | section 1, outlet 3 | outlet 3 |
| Toilet cistern | 250 | section 2, outlet 1 | — |
| Washing machine | 400 | section 2, outlet 2 | — |
| Dishwasher | 700 | section 2, outlet 3 | — |

The learner places the kitchen mixer and runs its two pipes; the tutorial
places the rest.

## Rejected alternatives

- **Both gauges after the reducers, as in ADR 0014** — both read 3 bar, so
  neither the riser's pressure nor the reducer's work can be seen.
- **A 0-6 gauge before the reducer** — night pressure's 7.5 bar is off its
  scale.
- **The planted mistake on the cold line** — the test runs on the hot line,
  so the cold line's mistake would never be found.
- **The planted mistake at the meter's unions** — they sit above the check
  valve, which lets no pressure back up, so the test would never reach them
  and the leak would first show with the water on.
- **No planted mistake** — the test would only ever pass, and the learner
  would not see what it is for.

## Consequences

- The tutorial's pressure test needs the checks to follow the pump's line
  ([ADR 0031](0031-the-pressure-test-follows-the-pumps-line.md)), since the
  cold meter, gauges and arrestor stay on while the hot line is tested.
- `tst_tutorialscript` pins the readings: 4 and 3 bar on the gauges with
  water on, a failed test naming the planted joint, a passed test at 9.0
  and 3.0 bar, and no leak or puddle before the first stroke.
- The failed run costs about 930 solves, one per 0.01 bar of the falling
  needle (ADR 0028), and every replay past it repeats them.
