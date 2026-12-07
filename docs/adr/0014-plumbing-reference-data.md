# 0014. Plumbing reference data

- **Status:** Accepted
- **Date:** 2026-12-07

## Context

The catalog and the later simulation start from numbers: riser pressures,
fixture flows, pipe sizes. The owner's rule is that where a norm states a value
for the same case, the norm wins and the roadmap's dependent numbers are
updated; where norms are silent, the value stays as practice or maker data with
its source. All sources below were checked on 2026-12-07.

Each row has a **kind**: *norm* (found in the norm's text), *practice* (common
engineering practice, no norm found) or *maker* (a maker's own document).

## Decision

### Values table

Pressures are gauge pressure in bar (1 MPa = 10 bar; 1 m of water column =
0.0981 bar). Flows are litres per minute (the norm's l/s x 60).

| Item | Value | Unit | Kind | Source |
|---|---|---|---|---|
| Riser pressure, day | 4 | bar | practice | Typical apartment-building riser; no norm value found. The norm only caps the pressure at a fixture (next rows). |
| Riser pressure, night | 7.5 | bar | practice | Night rise above the day value; no norm value found. Above the norm's 4.5 bar cap, so a reducer is required. |
| Fixture pressure cap | 4.5 | bar | norm | SP 30.13330.2020, cl. 7.10 and 8.22: hydrostatic pressure at the lowest fixture at most 0.45 MPa; above that, pressure regulators are required, for static and dynamic operation. Text read from the ConsultantPlus copy at https://polus-user-doc.readthedocs.io (file "9. SP 30.13330.2020"), 2026-12-07 |
| Reducer set point | 3 | bar | practice | Below the 4.5 bar cap and above the 1.96 bar fixture minimum; no norm value found. |
| Working pressure | 6 | bar | practice | Rating class of the unit and basis of the test pressure; no norm value found. |
| Test pressure | 9 | bar | norm | SP 73.13330.2016, cl. 7.2.1: hydrostatic test pressure is 1.5 x gauge working pressure (1.5 x 6). ConsultantPlus copy at https://polus-user-doc.readthedocs.io (file "30. SP 73.13330.2016"), 2026-12-07 |
| Test hold time | 10 | min | norm | SP 73.13330.2016, cl. 7.2.2: no pressure drop above 0.05 MPa (0.5 bar) and no leaks during 10 min under test pressure. Same source. Replaces the 30 min starting value. |
| Test allowed drop | 0.5 | bar | norm | SP 73.13330.2016, cl. 7.2.2, same source. |
| Gauge scale 1 | 0-6 | bar | practice | Common scales of pressure gauges for domestic water; no norm value. |
| Gauge scale 2 | 0-10 | bar | practice | Same. |
| Gauge scale 3 | 0-16 | bar | practice | Same. |

Fixtures. Design flow is the norm's total secondary flow q0 (hot and cold
together for a mixer), l/s x 60. SP 30.13330.2020, Annex A, Table A.1
"Calculated water flows ... for sanitary appliances", column "Second flow of
water, total" (Секундный расход воды, общий) (row numbers in the table in brackets), text read from the
ConsultantPlus copy at https://polus-user-doc.readthedocs.io (file
"9. SP 30.13330.2020"), 2026-12-07.

| Fixture id | Table A.1 row | q0, l/s | Design flow, L/min | Min inlet pressure, bar | Kind |
|---|---|---|---|---|---|
| `kitchen-mixer` | 4, sink with mixer | 0.12 | 7.2 | 1.96 | norm |
| `washbasin-mixer` | 2, washbasin with mixer | 0.12 | 7.2 | 1.96 | norm |
| `bath-mixer` | 6, bath with mixer | 0.25 | 15 | 1.96 | norm |
| `toilet-cistern` | 16, toilet with cistern | 0.1 | 6 | 1.96 | norm |
| `washing-machine` | 24, washing machine | 0.2 | 12 | 1.96 | norm |
| `dishwasher` | 23, dishwasher | 0.2 | 12 | 1.96 | norm |

Minimum inlet pressure: SP 30.13330.2020, cl. 8.21 states a free pressure of at
least 20.0 m of water column (0.2 MPa) at the highest fixture of a zone. Table
A.1 has no per-fixture pressure column. We apply cl. 8.21 to every fixture
(20 m x 0.0981 = 1.96 bar), because in a one-apartment unit each fixture can be
the highest one. The old per-fixture values of SNiP 2.04.01-85 (2 to 3 m,
Appendix 2) are withdrawn and are not used.

Pipes. Outer diameter and wall in mm; rated pressure at 20 degrees C in bar.

| Pipe id | Outer diameter x wall, mm | Rated pressure, bar | Kind | Source |
|---|---|---|---|---|
| `ppr-20` | 20 x 3.4 | 20 | maker | PP-R, glass-fibre reinforced, PN20: Valtec data sheet VTp.700.FB20, https://valtec.ru/document/technical/VTp.700.FB20-0425.pdf, 2026-12-07. PN is the pressure at 20 degrees C by definition. The 3.4 mm wall was not read in the file (see "Not found"). |
| `mp-16` | 16 x 2.0 | 10 | maker | Valtec metal-plastic pipe: working pressure not above 10 bar (passport PS-360, read as a copy at https://www.enkor24.ru/u/documents/1899; Valtec's own data sheet https://valtec.ru/document/technical/VT.PE%D0%A5-AL-PE%D0%A5-0518.pdf lists 16 x 2.0 but its pressure line was not readable). 10 bar is a service limit, so it is conservative for 20 degrees C. 2026-12-07 |
| `pex-16` | 16 x 2.2 | 16 | maker | Valtec PEX-a pipe passport, nominal pressure PN 16, https://valtec.ru/document/technical/pexa-b-0521.pdf, 2026-12-07. The passport's size table was not readable, so the link of PN 16 to the 16 x 2.2 size is unverified. |

### The tutorial unit

Both lines (cold and hot) have, in order: ball valve, motorized valve,
Y-strainer, meter with nut connectors, check valve, reducer with a 0-10 gauge,
and a tee with the arrestor, then a 3/4" elbow into the manifold. The cold line
ends in two 3-outlet sections for the six fixtures; the hot line ends in one
3-outlet section for the three mixers. Each manifold's free end has an air
vent. Every joint has a correct fitting and sealing: flax with paste on
threads, a gasket under nuts. F13 may refine this.

### Not found

- СН РК 4.01-01-2011 and СП РК 4.01-101-2012 (Kazakhstan): the full text could
  not be found in the searches (adilet.zan.kz, prg.kz and other pages returned
  only references). No Kazakh value was checked. The values above come from the
  Russian SP 30.13330.2020 and SP 73.13330.2016. The 2011 Kazakh text seen
  under a similar number (СН РК 4.01-02-2011) is marked as no longer in force.
- A Kazakh equivalent of SP 73.13330 for testing.
- The Valtec PDF files' page text for wall thickness and pressure (compressed
  fonts); the pipe rows rest on search excerpts as said in the table.
- ГОСТ 19681-2016 (minimum 0.05 MPa for taps): seen only in a secondary
  article, not used.

## Rejected alternatives

- **Keep 30 min hold time** - the norm (SP 73.13330.2016, cl. 7.2.2) gives 10.
- **Per-fixture minimum pressures from SNiP 2.04.01-85** - withdrawn norm.
- **Cold-water flow (q0c) for mixers** - a mixer can run on either line, so the
  total is the design flow; the cold part is 0.09 or 0.18 l/s.

## Consequences

- Fixture flows and the 1.96 bar minimum are pinned from this table; a
  Kazakh text, when found, may change them and is a new ADR.
- Washing machine and dishwasher have a norm value after all (0.2 l/s).
- The 1.5 bar pressure drop of F11 is below every fixture minimum, as intended.

### Roadmap numbers changed

- F12: hold for 30 simulated minutes becomes 10 simulated minutes, with a
  drop of at most 0.5 bar allowed (SP 73.13330.2016, cl. 7.2.2).
- Nothing else: test pressure 9 bar (1.5 x 6), the F08 gauge readings (4 and
  3 bar) and the F11 night pressure (7.5 bar) agree with the norm's rules.
