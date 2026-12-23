// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/tutorialstrings.h"

#include <QtGlobal>

QStringList tutorialTranslationSources()
{
    return {
        // NOLINTBEGIN(bugprone-suspicious-missing-comma)
        QT_TRANSLATE_NOOP("Tutorial", "The riser cabinet"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "This is the riser cabinet of a flat. The risers, cold and hot, are the "
                          "building's water pipes, shared by every flat. Your zone starts at the "
                          "first valve on each riser: everything after it is yours to build and "
                          "look after.\n\nIn this tutorial you build the flat's water unit part by "
                          "part, test it for leaks, and turn the water on."),
        QT_TRANSLATE_NOOP("Tutorial", "The ball valve"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The cold line comes first, built from the top down. Its first part shuts off all "
                "the water to the flat with a quarter turn of its handle: a ball valve.\n\nA new "
                "valve comes shut, and this one stays shut until the unit is tested, so no water "
                "reaches a joint before it has been checked. That is how a plumber works."),
        QT_TRANSLATE_NOOP("Tutorial", "The motorized valve"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The next valve is turned by a small electric drive: a motorized valve. "
                          "A leak controller can shut it by itself when a sensor on the floor gets "
                          "wet, even with nobody at home.\n\nIt stands open on its own, so for now "
                          "the ball valve above it keeps the water out."),
        QT_TRANSLATE_NOOP("Tutorial", "The strainer"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Riser water carries sand and rust. A mesh catches them before they "
                          "reach the meter and the taps: a Y-strainer, named for its shape.\n\nThe "
                          "mesh sits in its slanted leg, the sump, which must point down so the "
                          "dirt settles there. Placed as it comes, it does."),
        QT_TRANSLATE_NOOP("Tutorial", "The water meter"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The meter counts the water the flat uses. It counts right only with the "
                          "arrow on its body along the flow, from the riser toward the taps. "
                          "Placed as it comes, it points that way.\n\nIt joins the line with nut "
                          "connectors, so it can come out for checking."),
        QT_TRANSLATE_NOOP("Tutorial", "The check valve"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Water must go only one way, from the riser into the flat. A valve lets it through "
                "in the direction of its arrow and closes when it tries to flow back: a check "
                "valve.\n\nWithout it, water from the flat could run back into the riser when the "
                "building's pressure drops, and the meter would count backwards."),
        QT_TRANSLATE_NOOP("Tutorial", "A tee with a gauge"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "A tee lets the water straight through and out of a side port too. Here its side "
                "port carries a dial that shows the water's pressure in bar: a pressure "
                "gauge.\n\nThis gauge comes before the reducer, so it shows what the riser gives: "
                "about 4 bar by day, more at night. Its scale goes up to 10 bar."),
        QT_TRANSLATE_NOOP("Tutorial", "The pressure reducer"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The riser's pressure changes through the day and can jump. A valve keeps the "
                "pressure after it steady at its setting, 3 bar here, whatever the riser gives: a "
                "pressure reducer. That spares the taps, the hoses and the appliances.\n\nA second "
                "gauge on its side port shows what the flat gets."),
        QT_TRANSLATE_NOOP("Tutorial", "The water-hammer arrestor"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "When a washing machine or a lever tap shuts off fast, the moving water "
                          "stops all at once and the pipes knock: water hammer. A small chamber "
                          "with an air cushion softens the knock: a water-hammer arrestor.\n\nIt "
                          "sits on the side port of one more tee, below the reducer."),
        QT_TRANSLATE_NOOP("Tutorial", "The manifold"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "A row of outlets shares the water among the fixtures: the manifold. "
                          "Each outlet feeds one fixture through a pipe of its own and has its own "
                          "small valve, so one fixture can be shut off alone.\n\nThe cold line "
                          "feeds six fixtures, so it gets two sections of three outlets. The free "
                          "end of the last section is closed with a cap."),
        QT_TRANSLATE_NOOP("Tutorial", "The joints"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Wherever two parts screw together, the joint needs a seal. Threads are wound with "
                "flax and paste; a union nut presses a flat gasket instead.\n\nA joint with a nut "
                "that comes undone lets the part beside it come out without turning the whole "
                "line: a union. The joints above and below the meter and the reducer get one. Keep "
                "the seals the app chooses: they are right."),
        QT_TRANSLATE_NOOP("Tutorial", "The hot line"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The hot line is the same chain for hot water, from the ball valve down to the "
                "arrestor's tee, with the same unions. Its manifold has one section of three "
                "outlets, for the three mixers.\n\nThe tutorial has built it for you."),
        QT_TRANSLATE_NOOP("Tutorial", "The kitchen mixer"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Anything that uses water, such as a mixer, a toilet cistern or a "
                          "washing machine, is a fixture. Each gets a pipe of its own from a "
                          "manifold outlet, and a mixer gets two, cold and hot.\n\nYou set up the "
                          "kitchen mixer and its two pipes, welded plastic pipes called PPR 20. "
                          "Then the tutorial adds the other five fixtures with their pipes."),
        QT_TRANSLATE_NOOP("Tutorial", "The pressure test"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Before the water goes on, a plumber tests the unit: it is shut off from "
                          "the risers, pumped up by hand above its working pressure and watched. "
                          "If the needle holds, nothing leaks. This is the pressure test.\n\nThe "
                          "test mode shows a checklist of what must be ready before pumping. For "
                          "now it lists both lines; you will test the hot one."),
        QT_TRANSLATE_NOOP("Tutorial", "The hand pump"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The hand pump screws into a free port and has a gauge of its own. Here "
                          "it goes on the hot line's gauge tee, before the reducer: that gauge "
                          "comes off, and the pump takes its place.\n\nOnce the pump is on the hot "
                          "line, the checklist covers that line only."),
        QT_TRANSLATE_NOOP("Tutorial", "Meter out, spacer in"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The meter comes out for the test, so the test pressure can't harm it. A straight "
                "insert of the same length takes its place: a meter spacer.\n\nThe unions above "
                "and below the meter let it come out without turning the rest of the line."),
        QT_TRANSLATE_NOOP("Tutorial", "Plugs instead of gauges"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Only the pipes and joints are tested, and the pressure is read on the pump's "
                "gauge. So the reducer's gauge and the arrestor come off: the arrestor's air "
                "cushion would swallow the pump's water and hide a leak.\n\nThe open ports are "
                "closed with plugs: a ¼″ one on the reducer and a ½″ one on the tee."),
        QT_TRANSLATE_NOOP("Tutorial", "Shut in and plugged"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The pump's water must stay in the line. The hot ball valve at the top "
                          "is shut, and it must stay shut: open, it would let the riser's water "
                          "in, and the needle would show the riser, not your joints.\n\nYou open "
                          "the hot manifold's three outlet valves, so the pipes to the mixers are "
                          "tested too. Then you plug the outlets: in a real flat the hoses come "
                          "off the mixers and the pipe ends are capped."),
        QT_TRANSLATE_NOOP("Tutorial", "Pump to 9 bar"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The test pressure is one and a half times the working pressure of 6 "
                          "bar: 9 bar. Pump stroke by stroke until the needle reads 9.0. A sound "
                          "unit then holds it for half an hour; here that time passes in a "
                          "moment.\n\nIf a joint leaks, the needle falls, the status bar names the "
                          "joint and water drips under it. That is how the test finds a leak."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Failed: the needle fell to 0. The joint below the hot reducer leaks; it "
                          "is outlined in red."),
        QT_TRANSLATE_NOOP("Tutorial", "Fix the joint, test again"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The leaking joint is a union nut sealed with flax. A nut presses its seal flat, "
                "and flax under it lets water by: a union nut needs a gasket. Change the joint's "
                "seal to a gasket, then mop up the water.\n\nThen the test runs again: 9 bar for "
                "half an hour, then down to 6 bar, the working pressure, for another half hour."),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Passed. The parts above the check valve are listed as untested: the check valve "
                "lets no water back toward the riser, so the pump's pressure never reached them."),
        QT_TRANSLATE_NOOP("Tutorial", "Put everything back"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The test is over. The pressure goes down to 0 and the pump comes off. "
                          "Then everything goes back where it was: the gauge on the tee, the meter "
                          "instead of the spacer, the reducer's gauge and the arrestor instead of "
                          "the plugs. Leaving the test mode connects the fixtures again.\n\nIn a "
                          "real flat, the cold line gets the same test."),
        QT_TRANSLATE_NOOP("Tutorial", "Water on"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Now that the unit is tested, the water can come in. Open the ball valve "
                          "at the top of each line: it has kept the water out all along.\n\nThen "
                          "look at the gauges."),
        QT_TRANSLATE_NOOP("Tutorial",
                          "The gauges before the reducers show the riser's 4 bar, and those after "
                          "them 3 bar: the reducers hold the flat's pressure."),
        QT_TRANSLATE_NOOP("Tutorial", "Running water"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Open the kitchen mixer's cold outlet valve on the manifold; its hot one "
                          "has been open since the test. Turn the mixer on: the tutorial lets a "
                          "minute pass, and the meters count the water.\n\nThe tutorial then opens "
                          "the other outlets. Turn on two more mixers and watch the kitchen "
                          "mixer's flow drop: they share the same pipes. Then turn all three off."),
        QT_TRANSLATE_NOOP("Tutorial", "The parts list"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "Before you go shopping, look at the parts list. It shows what to buy "
                          "for this unit: parts, fittings, pipe and sealing. The three brand "
                          "selectors at the top fill in real models, and you can save the list as "
                          "PDF or CSV."),
        QT_TRANSLATE_NOOP("Tutorial", "Your water unit is ready"),
        QT_TRANSLATE_NOOP("Tutorial",
                          "You have built a flat's water unit: on each line a ball valve, a "
                          "motorized valve, a strainer, a meter, a check valve, a reducer between "
                          "two gauges and a water-hammer arrestor, then the manifolds and six "
                          "fixtures. You tested the hot line, found the badly sealed joint, fixed "
                          "it and turned the water on.\n\nSave your unit to keep it. Go on to see "
                          "what can go wrong, or finish the tutorial here."),
        QT_TRANSLATE_NOOP("Tutorial", "Pressure at night"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "At night the building uses little water, so the pressure in the risers rises, "
                "here to 7.5 bar: night pressure. Without the reducers, the taps, the hoses and "
                "the appliances would get all of it.\n\nTurn the night pressure on and look at "
                "the two gauges on the cold line. Then turn it off."),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "The gauge before the reducer shows 7.5 bar, and the one after it still 3 bar: "
                "the reducer holds."),
        QT_TRANSLATE_NOOP("Tutorial", "Water hammer"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "A washing machine takes its water through a valve that shuts in an instant. "
                "The moving water stops all at once, and the pressure in the pipes jumps for a "
                "moment: water hammer. On the cold line, the arrestor takes most of the "
                "jump.\n\nTurn the washing machine on, then off. The gauge after the cold "
                "reducer jumps, and the status bar says how high the pressure went."),
        QT_TRANSLATE_NOOP("Tutorial", "Without the arrestor"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Now the same knock without the arrestor. A part comes off a line only with its "
                "water shut off, or the open port would pour. So shut the cold ball valve, take "
                "the arrestor off its tee, close the port with a ½″ plug and open the valve "
                "again.\n\nRun the washing machine again: the knock is much bigger, nearly the "
                "10 bar the manifolds are made for. Nothing breaks this time.\n\nThen shut the "
                "valve, put the arrestor back in place of the plug, and open the valve."),
        QT_TRANSLATE_NOOP("Tutorial", "A burst hose"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "A washing machine's hose can burst while nobody is home. The tutorial has laid "
                "a sensor on the floor beside the machine and put a box on the wall that shuts "
                "the motorized valves when the sensor gets wet: the leak controller.\n\nBurst "
                "the hose and watch: the water spreads, the sensor gets wet, and seconds later "
                "both motorized valves are shut.\n\nThen fix the hose, mop the floor and reset "
                "the controller: the valves open again. A reset with the hose still burst would "
                "only shut them again."),
        QT_TRANSLATE_NOOP("Tutorial", "Without the check valve"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "Sometimes the cold riser's pressure falls, during repairs in the building for "
                "example: a pressure drop. Hot water can then push through a running mixer into "
                "the cold pipes and back into the riser. The check valve stops that.\n\nShut "
                "the cold ball valve, take the cold check valve out and open the valve again. "
                "Turn on the pressure drop and the kitchen mixer: the tutorial lets a minute "
                "pass, and the cold meter counts down.\n\nThen turn the mixer off, shut the "
                "valve, put the check valve back, open the valve and turn the drop off."),
        QT_TRANSLATE_NOOP("Tutorial", "The end"),
        QT_TRANSLATE_NOOP(
                "Tutorial",
                "That is the end of the tutorial. You have seen the reducer hold at night, the "
                "arrestor soften water hammer, the leak controller stop a burst hose and the "
                "check valve keep water from running back.\n\nSave your unit to keep it, then "
                "finish the tutorial and go on building on your own."),
        // NOLINTEND(bugprone-suspicious-missing-comma)
    };
}
