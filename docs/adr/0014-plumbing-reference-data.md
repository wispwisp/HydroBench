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
engineering practice, no norm found) or *maker* (a maker's own document). Two
qualified kinds are used as well: *norm (interpreted)*, a norm's value applied
through our reading of the clause (the reading is stated where it is used),
and *norm factor x practice value*, a norm's factor applied to a practice
value.

## Decision

### Values table

Pressures are gauge pressure in bar (1 MPa = 10 bar; 1 m of water column =
0.0981 bar). Flows are litres per minute (the norm's l/s x 60).

| Item | Value | Unit | Kind | Source |
|---|---|---|---|---|
| Riser pressure, day | 4 | bar | practice | Typical apartment-building riser; no norm value found. The norm only caps the pressure at a fixture (next rows). Value from the [product design][design]: "Simulation", riser pressure, and "Builder's calls", starting values. |
| Riser pressure, night | 7.5 | bar | practice | Night rise above the day value; no norm value found. Above the norm's 4.5 bar cap, so a reducer is required. Value from the [product design][design]: "Builder's calls", starting values (its "Simulation" section says 7-8 bar). |
| Fixture pressure cap | 4.5 | bar | norm | SP 30.13330.2020, cl. 7.10 and 8.22: hydrostatic pressure at the lowest fixture at most 0.45 MPa; above that, pressure regulators are required, for static and dynamic operation. Text read from the ConsultantPlus copy at https://polus-user-doc.readthedocs.io (file "9. SP 30.13330.2020"), 2026-12-07 |
| Reducer set point | 3 | bar | practice | Below the 4.5 bar cap and above the 1.96 bar fixture minimum; no norm value found. Value from the [product design][design]: "Simulation", riser pressure, and "Builder's calls", starting values. |
| Working pressure | 6 | bar | practice | Rating class of the unit and basis of the test pressure; no norm value found. Value from the [product design][design]: "Builder's calls", starting values; "Simulation", pressure test mode. |
| Test pressure | 9 | bar | norm factor x practice value | Both clauses quoted below say 1.5 x working pressure (1.5 x 6): the factor is the norm's, the 6 bar working pressure is practice (row above). SP 40-102-2000, cl. 8.2 and 8.5 (chosen, see "The pressure test"). |
| Test hold time | 30 | min | norm | SP 40-102-2000, cl. 8.5, first stage only: the test pressure is held 0.5 h. **A second stage follows:** the pressure is lowered to working pressure, the pipe is inspected, and it is held there for not less than 0.5 h with water topped up as needed (the pass test for this stage is no visible leaks). Tasks that copy this row must model both stages. |
| Test allowed drop | none stated | - | norm | SP 40-102-2000, cl. 8.5 states no pressure-drop limit: the pipe is topped up with water until the pressure is stable, and passes if nothing bursts or leaks. The 0.02 MPa top-up trigger belongs to the final test (cl. 8.6) and is not used. |
| What a slow close leaves of a pipe's knock | 2·L / (a·t), at most 1 | share | practice | L: the pipe's length, a: the wave speed (480 m/s, [ADR 0027](0027-riser-events-water-hammer-and-clogging.md)), t: the closing time. SimScale SimWiki, "What is Water Hammer? Causes, Equation & Fixes", https://www.simscale.com/docs/simwiki/cfd-computational-fluid-dynamics/what-is-water-hammer/ (page last updated 2026-12-08), 2026-12-18. Its equation 4, Δp ≈ 2ρLv0 / t_c, holds for a closure longer than 2L/a: "Michaud's formula is a quick first estimate for a linear decrease in velocity." Its equation 1 is Joukowsky's Δp = ρ a Δv, and "Any closure faster than 2L/a counts as instantaneous and produces the full surge." The share is equation 4 over equation 1. **It is optimistic:** the page warns that real valves do most of the reduction in the last part of the stroke. |
| Gauge scale 1 | 0-6 | bar | practice | Common scales of pressure gauges for domestic water; no norm value. Value from the [product design][design]: "Builder's calls", starting values. |
| Gauge scale 2 | 0-10 | bar | practice | Same. |
| Gauge scale 3 | 0-16 | bar | practice | Same. |
| Litres whose dirt fouls a piston reducer (`FoulLitres`) | 600 | L | practice | No maker gives a figure; makers only say to fit a strainer before a reducer. Sped up as the mesh's 300 L step is, and below the 1,500 L that clog a strainer, so the cause shows first. [ADR 0038](0038-catalog-extension.md), 2026-12-24 |
| Piston reducer loss coefficient ζ | 30 | - | maker (derived) | Valtec VT.083 passport, https://valtec.ru/document/technical/VT.083-1223.pdf: «Пропускная способность при падении давления от настроечного 1,2 бара — 1,8» m³/h for DN15, so ζ = 81 · 1.2 / 1.8² ≈ 30; the same droop measure as the diaphragm reducer's 45. [ADR 0038](0038-catalog-extension.md), 2026-12-24 |

### The pressure test

Two clauses could govern the test of this unit. Texts read in full on
2026-12-07: SP 73.13330.2016 from the ConsultantPlus copy at
https://polus-user-doc.readthedocs.io (file "30. SP 73.13330.2016"); SP 40-102-2000
from https://meganorm.ru/Data2/1/4294849/4294849185.htm.

- **SP 73.13330.2016, cl. 7.2.1 and 7.2.2** (cold and hot water systems of
  buildings): "При гидростатическом методе испытания, пробное давление
  следует принимать равным 1,5 избыточного рабочего давления." and "Система
  считается выдержавшей гидростатические испытания, если в течение 10 мин
  нахождения под пробным давлением в ней не обнаружено падения давления
  более 0,05 МПа (0,5 кгс/см2) и появления утечек или капель воды в сварных
  швах, трубах, резьбовых соединениях и запорной арматуре." The same section
  says: "Требования по проведению испытаний с применением пластмассовых
  трубопроводов приведены в [8] СП 40-102-2000 ...".
- **SP 40-102-2000, cl. 8.2 and 8.5** (polymer pipelines, internal and
  external): "Предварительное испытательное (избыточное) гидравлическое
  давление при испытании на прочность ... должно быть равно расчетному
  рабочему давлению, умноженному на коэффициент 1,5." and "в трубопроводе
  создать испытательное давление и поддерживать его в течение 0,5 ч; ...
  Ввиду деформации оболочки трубопровода необходимо поддерживать в
  трубопроводе испытательное или рабочее давление подкачкой воды до полной
  стабилизации. Трубопровод считается выдержавшим предварительное
  гидравлическое испытание, если под испытательным давлением не обнаружено
  разрывов труб или стыков и соединительных деталей, а под рабочим давлением
  не обнаружено видимых утечек воды."

We use SP 40-102-2000 as the same case. Every pipe of the unit after the
manifolds is plastic, SP 73.13330 itself sends the testing of plastic
pipework to SP 40-102, and only that clause describes the stretching of plastic
under pressure and the top-up that F12 simulates. SP 73.13330.2016, cl. 7.2
stays as the rule for the metal parts: no leaks at joints and valves. The
maker's own passports (Valtec PP-R and metal-plastic pipes) add: test at 1.5 x
working pressure, not less than 6 bar, in the order of SP 73.13330.2016; our
9 bar meets that. The 2 h rest before pressurising in cl. 8.5 is not
simulated.

Fixtures. Design flow is the norm's total secondary flow q0 (hot and cold
together for a mixer), l/s x 60. SP 30.13330.2020, Annex A, Table A.1
"Calculated water flows ... for sanitary appliances", column "Second flow of
water, total" (Секундный расход воды, общий), text read from the
ConsultantPlus copy at https://polus-user-doc.readthedocs.io (file
"9. SP 30.13330.2020"), 2026-12-07.

| Fixture id | Table A.1 row | q0, l/s | Design flow, L/min | Flow kind | Min inlet pressure, bar | Pressure kind |
|---|---|---|---|---|---|---|
| `kitchen-mixer` | 4, sink with mixer | 0.12 | 7.2 | norm | 1.96 | norm (interpreted) |
| `washbasin-mixer` | 2, washbasin with mixer | 0.12 | 7.2 | norm | 1.96 | norm (interpreted) |
| `bath-mixer` | 6, bath with mixer | 0.25 | 15 | norm | 1.96 | norm (interpreted) |
| `toilet-cistern` | 16, toilet with cistern | 0.1 | 6 | norm | 1.96 | norm (interpreted) |
| `washing-machine` | 24, washing machine | 0.2 | 12 | norm | 1.96 | norm (interpreted) |
| `dishwasher` | 23, dishwasher | 0.2 | 12 | norm | 1.96 | norm (interpreted) |
| `bidet` | 13, hygienic shower (bidet) with mixer and aerator | 0.08 | 4.8 | norm | 1.96 | norm (interpreted) |
| `shower` | 10 and 11, shower cabin with a shallow or deep tray and mixer (both 0.12) | 0.12 | 7.2 | norm | 1.96 | norm (interpreted) |

The `bidet` and `shower` rows were added by
[ADR 0038](0038-catalog-extension.md), read from the same copy on 2026-12-24.
Table A.1 has no separate bidet row: row 13 is the bidet and the hygienic
shower.

Minimum inlet pressure. SP 30.13330.2020, cl. 8.21, exact text: "Свободный
напор (давление) на отметке наиболее высоко расположенного санитарного прибора
в зоне системы водоснабжения следует принимать не менее 20,0 м вод. ст. (0,2
МПа)." The text was searched for any other minimum free head: cl. 8.20, the
formula symbol Hпр ("напор (давление) перед диктующим прибором", taken per
8.21) and the Table A.1 notes were checked, and no clause or note gives a free
head at an individual fixture. The 2020 edition therefore states a zone-level figure only. **This is
our interpretation:** Hпр is the pressure in front of the dictating (worst)
fixture, so 20 m is the pressure that must reach a fixture's inlet. We apply it
to every fixture (20 m x 0.0981 = 1.96 bar), because in a one-apartment unit
each fixture can be the dictating one. The per-fixture values of SNiP
2.04.01-85 (2 to 3 m, Appendix 2) are withdrawn and are not used.

Pipes. Outer diameter and wall in mm; rated pressure at 20 degrees C in bar.

| Pipe id | Outer diameter x wall, mm | Rated pressure, bar | Kind | Source |
|---|---|---|---|---|
| `ppr-20` | 20 x 2.8 | 20 | maker | Valtec PP-R/FB/PP-R PN20, glass-fibre reinforced. Passport https://valtec.ru/document/technical/VTp.700.FB20-1026.pdf (size table "20 x 2.8", SDR 7.4, S 3.2; text extracted from the PDF) and product page https://valtec.ru/catalog/sistemy_polipropilenovyh_truboprovodov/polipropilenovye_truby/polipropilenovaya_truba_armirovannaya_steklovoloknom_valtec_pp_fiber_pn_20_vtp700fb20.html ("при транспортировке холодной воды - 20 бар", 90 degrees C: 6 bar). 2026-12-07. **The wall is 2.8 mm, not the 3.4 mm starting value:** no Valtec source gives 3.4. |
| `mp-16` | 16 x 2.0 | 10 | maker | Valtec PE-Xb/AL/PE-Xb V1620. Product page https://valtec.ru/catalog/sistemy_metallopolimernyh_i_polimernyh_truboprovodov/metallopolimernye_metalloplastikovye_truby/metalloplastikovaya_metallopolimernaya_truba_valtec_16_h_20_mm_v1620.html ("толщина стенки ... 2,0 мм") and passport https://valtec.ru/document/technical/PEX-AL-PEX-1026.pdf (outer diameter 16, wall 2.0, inner 12.0; maximum working pressure 10 bar, temperature 0...95 degrees C). The maker gives one limit for the whole temperature range and no separate 20 degrees C rating, so 10 bar is a conservative value at 20 degrees C. 2026-12-07 |
| `pex-16` | 16 x 2.2 | 16 | maker | Valtec PEX-a/EVOH. Passport https://valtec.ru/document/technical/PEXa-EVOH-0519.pdf, table for size 16: wall 2.2, inner 11.6, SDR 7.4, nominal pressure PN 16 bar (PN is the pressure at 20 degrees C over 50 years, SP 40-102-2000, cl. 3.2.1 note), working pressure 10 bar at 95 degrees C. Product page https://valtec.ru/catalog/sistemy_metallopolimernyh_i_polimernyh_truboprovodov/truby_iz_sshitogo_polietilena/truba_iz_sshitogo_polietilena_pexa_evoh_16.html lists size 16 (2,2). 2026-12-07 |
| `ppr-25` | 25 x 3.5 | 20 | maker | Valtec PP-R/FB/PP-R PN20 VTp.700.FB20.25, the `ppr-20` sources: passport https://valtec.ru/document/technical/VTp.700.FB20-1026.pdf ("25х3,5", inner 18, PN 2.0 MPa, class ХВ 20 bar) and product page https://valtec.ru/catalog/sistemy_polipropilenovyh_truboprovodov/polipropilenovye_truby/polipropilenovaya_truba_armirovannaya_steklovoloknom_valtec_pp_fiber_pn_20_vtp700fb20.html ("при транспортировке холодной воды – 20 бар"). [ADR 0038](0038-catalog-extension.md), 2026-12-24 |
| `mp-20` | 20 x 2.0 | 10 | maker | Valtec PE-Xb/AL/PE-Xb V2020, the `mp-16` basis: passport https://valtec.ru/document/technical/PEX-AL-PEX-1026.pdf (outer 20, wall 2.0, inner 16.0; maximum working pressure 10 bar) and product page https://valtec.ru/catalog/sistemy_metallopolimernyh_i_polimernyh_truboprovodov/metallopolimernye_metalloplastikovye_truby/metalloplastikovaya_metallopolimernaya_truba_valtec_20h20_mm_v2020.html. Stout SPM-0001-102020 is 20 x 2.0 too, also 10 bar. [ADR 0038](0038-catalog-extension.md), 2026-12-24 |

### The tutorial unit

Both lines (cold and hot) have, in order: ball valve, motorized valve,
Y-strainer, meter with nut connectors, check valve, reducer with a 0-10 gauge,
and a tee with the arrestor, then a 3/4" elbow into the manifold. The cold line
ends in two 3-outlet sections for the six fixtures; the hot line ends in one
3-outlet section for the three mixers. Each manifold's free end has a
manifold cap: the design allows a cap or an air vent, and the cap mates the
3/4" male end directly and has a Valtec product (VTr.590.N.0005). The air vent
(1/2" male, on a 3/4" F x 1/2" F adapter) stays in the catalog as an option.
Every joint has a correct fitting and sealing: flax with paste on threads, a
gasket under nuts. F13 may refine this.

### Not found

- СН РК 4.01-01-2011 and СП РК 4.01-101-2012 (Kazakhstan): the full text could
  not be found in the searches (adilet.zan.kz, prg.kz and other pages returned
  only references). No Kazakh value was checked. The values above come from the
  Russian SP 30.13330.2020 and SP 73.13330.2016. The 2011 Kazakh text seen
  under a similar number (СН РК 4.01-02-2011) is marked as no longer in force.
- A Kazakh equivalent of SP 73.13330 for testing.
- Per-fixture minimum free head in SP 30.13330.2020: not found (see above).
- A Valtec 20 degrees C working-pressure rating for the metal-plastic pipe:
  the passport gives only 10 bar for 0...95 degrees C.
- ГОСТ 19681-2016 (minimum 0.05 MPa for taps): seen only in a secondary
  article, not used.

## Rejected alternatives

- **SP 73.13330.2016 cl. 7.2.2 (10 min, drop up to 0.5 bar)** - written for
  steel-pipe systems; SP 73 itself defers plastic pipework to SP 40-102. We
  keep it only for joints and valves (no leaks).
- **Per-fixture minimum pressures from SNiP 2.04.01-85** - withdrawn norm.
- **Cold-water flow (q0c) for mixers** - a mixer can run on either line, so the
  total is the design flow; the cold part is 0.09 or 0.18 l/s.

## Consequences

- Fixture flows and the 1.96 bar minimum are pinned from this table; a
  Kazakh text, when found, may change them and is a new ADR.
- Washing machine and dishwasher have a norm value after all (0.2 l/s).
- The 1.5 bar pressure drop of F11 is below every fixture minimum, as intended.

### Roadmap numbers changed

- F12: "hold for 30 simulated minutes" becomes "hold for 30 simulated minutes
  at the test pressure, then at least 30 at working pressure (SP 40-102-2000,
  cl. 8.5)", the norm's second stage (test hold time row).

F12's top-up for stretching plastic agrees with SP 40-102-2000, cl. 8.5. No
norm states the 6 bar working pressure behind the 9 bar test pressure (the
norm gives only the 1.5 factor), the F08 gauge readings (4 and 3 bar) or the
F11 night pressure (7.5 bar): they stay practice values. The gauge readings
lie within the 4.5 bar cap and above the 1.96 bar fixture minimum; the night
pressure lies above the cap on purpose, so the unit needs its reducer. The
3.4 mm PPR wall of the F04 starting values is changed to 2.8 mm from the
maker's passport; the roadmap does not mention it.

[design]: ../superpowers/specs/2026-12-04-hydrobench-design.md
