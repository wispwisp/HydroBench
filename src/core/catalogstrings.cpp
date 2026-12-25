// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalogstrings.h"

#include <QtGlobal>

QStringList catalogTranslationSources()
{
    return {
        // NOLINTBEGIN(bugprone-suspicious-missing-comma)
        QT_TRANSLATE_NOOP("Catalog", "Ball valve"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Opens and shuts off the water with a quarter turn of its handle. The "
                          "valve is open when the handle points along the pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Ball valve with union"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A ball valve with a union nut on its outlet, so it can be taken out "
                          "without turning the pipes."),
        QT_TRANSLATE_NOOP("Catalog", "Check valve"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Lets water through only in the direction of its arrow, so water from "
                          "the flat cannot flow back into the riser."),
        QT_TRANSLATE_NOOP("Catalog", "Y-strainer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Catches sand and rust before they reach the meter. Its mesh sits in the "
                          "slanted leg and is cleaned through the plug."),
        QT_TRANSLATE_NOOP("Catalog", "Water meter"),
        QT_TRANSLATE_NOOP(
                "Catalog",
                "Counts the water the flat uses. It goes in with its arrow along the flow."),
        QT_TRANSLATE_NOOP("Catalog", "Meter spacer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A straight insert as long as the meter. It takes the meter's place "
                          "while the meter is away for checking."),
        QT_TRANSLATE_NOOP("Catalog", "Pressure reducer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Keeps the pressure after it at its setting, however high the riser's "
                          "pressure is. A gauge screws into its side port."),
        QT_TRANSLATE_NOOP("Catalog", "Pressure gauge 0–6 bar"),
        QT_TRANSLATE_NOOP("Catalog", "Shows the water pressure where it is screwed in."),
        QT_TRANSLATE_NOOP("Catalog", "Pressure gauge 0–10 bar"),
        QT_TRANSLATE_NOOP("Catalog", "Pressure gauge 0–16 bar"),
        QT_TRANSLATE_NOOP("Catalog", "Water-hammer arrestor"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A small chamber with an air cushion. It softens the knock in the pipes "
                          "when a lever tap or a washing machine shuts off quickly. It sits on a "
                          "side port, out of the flow."),
        QT_TRANSLATE_NOOP("Catalog", "Tee"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Water goes straight through it and out of its side port too, for "
                          "example to a gauge or an arrestor."),
        QT_TRANSLATE_NOOP("Catalog", "Manifold, 2 outlets"),
        QT_TRANSLATE_NOOP(
                "Catalog",
                "Shares the water among several lines, one for each outlet; each outlet has its "
                "own ball valve to shut that line. Sections join end to end; the free end of the "
                "last one is closed with a cap or an air vent."),
        QT_TRANSLATE_NOOP("Catalog", "Manifold, 3 outlets"),
        QT_TRANSLATE_NOOP("Catalog", "Manifold, 4 outlets"),
        QT_TRANSLATE_NOOP("Catalog", "Manifold cap"),
        QT_TRANSLATE_NOOP("Catalog", "Closes the free end of the last manifold section."),
        QT_TRANSLATE_NOOP("Catalog", "Air vent"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Lets trapped air out of the manifold by itself and keeps the water in."),
        QT_TRANSLATE_NOOP("Catalog", "Plug ½″"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Closes a threaded opening that is not used, such as a side port."),
        QT_TRANSLATE_NOOP("Catalog", "Plug ¼″"),
        QT_TRANSLATE_NOOP("Catalog", "Motorized valve"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A ball valve turned by an electric drive. The leak controller shuts it "
                          "when a sensor gets wet."),
        QT_TRANSLATE_NOOP("Catalog", "Leak controller"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Watches the floor sensors and shuts the motorized valves when one of "
                          "them gets wet."),
        QT_TRANSLATE_NOOP("Catalog", "Floor sensor"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Lies on the floor under the pipes and tells the leak controller when "
                          "water reaches it."),
        QT_TRANSLATE_NOOP("Catalog", "Piston pressure reducer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Keeps the pressure after it at its setting, as the diaphragm reducer "
                          "does, and costs less. If dirt from the riser gets into it, it no longer "
                          "holds its setting, so a strainer goes above it. A gauge screws into its "
                          "side port."),
        QT_TRANSLATE_NOOP("Catalog", "Self-cleaning strainer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Catches sand and rust in a mesh inside its bowl. It is flushed through "
                          "the tap under the bowl with the water on, and its own gauge shows the "
                          "pressure before the mesh."),
        QT_TRANSLATE_NOOP("Catalog", "Water meter with pulse output"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Counts the water the flat uses, as the water meter does, and sends a "
                          "pulse down its cable for every 10 litres. It goes in with its arrow "
                          "along the flow."),
        QT_TRANSLATE_NOOP("Catalog", "Kitchen mixer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "The kitchen sink tap. One lever mixes hot and cold water, and the tall "
                          "spout swings aside. It takes a hot and a cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Washbasin mixer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "The bathroom basin tap. One lever mixes hot and cold water in a short "
                          "spout. It takes a hot and a cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Bath and shower mixer"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Hangs on the wall over the bath. One lever mixes hot and cold water, "
                          "and a switch sends it to the spout or the shower. It takes a hot and a "
                          "cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Toilet cistern"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Holds the water for a flush and refills by itself; its float valve "
                          "shuts the water off when it is full. It takes a cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Washing machine"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Fills with cold water through its hose and heats it itself. Its valve "
                          "shuts off sharply, which can knock in the pipes. It takes a cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Dishwasher"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Fills with cold water through its hose and heats it itself. Its valve "
                          "shuts off sharply, which can knock in the pipes. It takes a cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Bidet or hygienic shower"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A bidet's tap, or a hygienic shower by the toilet. One lever mixes hot "
                          "and cold water. It takes a hot and a cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Shower cabin"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A shower cabin with its own mixer and an overhead shower. One lever "
                          "mixes hot and cold water. It takes a hot and a cold pipe."),
        QT_TRANSLATE_NOOP("Catalog", "Nipple"),
        QT_TRANSLATE_NOOP("Catalog", "Joins two female ½″ threads."),
        QT_TRANSLATE_NOOP("Catalog", "Union"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Lets a line come apart at the nut without turning the pipes."),
        QT_TRANSLATE_NOOP("Catalog", "Extension"),
        QT_TRANSLATE_NOOP("Catalog", "Moves a ½″ thread further out along the line."),
        QT_TRANSLATE_NOOP("Catalog", "Coupling"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins two male ½″ threads, for example a ball valve's outlet and the "
                          "meter's nut connector."),
        QT_TRANSLATE_NOOP("Catalog", "Adapter ¾″ M × ½″ F"),
        QT_TRANSLATE_NOOP("Catalog", "Joins a ¾″ female thread to a ½″ male thread."),
        QT_TRANSLATE_NOOP("Catalog", "Adapter ¾″ F × ½″ M"),
        QT_TRANSLATE_NOOP("Catalog", "Joins a ¾″ male thread to a ½″ female thread."),
        QT_TRANSLATE_NOOP("Catalog", "Adapter ¾″ F × ½″ F"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins a ¾″ male thread to a ½″ male thread, for example the "
                          "manifold's free end to an air vent."),
        QT_TRANSLATE_NOOP("Catalog", "Bushing ½″ × ¼″"),
        QT_TRANSLATE_NOOP("Catalog", "Reduces a ½″ female thread to ¼″, for example for a gauge."),
        QT_TRANSLATE_NOOP("Catalog", "Elbow ¾″"),
        QT_TRANSLATE_NOOP("Catalog", "Turns the line through a right angle."),
        QT_TRANSLATE_NOOP("Catalog", "Meter nut connector"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A loose ¾″ nut that holds a meter to the pipe. It seals with "
                          "a gasket."),
        QT_TRANSLATE_NOOP("Catalog", "PPR 20 × ½″ M"),
        QT_TRANSLATE_NOOP("Catalog", "Joins a PPR 20 pipe by welding to a ½″ male thread."),
        QT_TRANSLATE_NOOP("Catalog", "PPR 20 × ½″ F"),
        QT_TRANSLATE_NOOP("Catalog", "Joins a PPR 20 pipe by welding to a ½″ female thread."),
        QT_TRANSLATE_NOOP("Catalog", "Metal-plastic 16 × ½″ M"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins a 16 mm metal-plastic pipe by compression to a ½″ male "
                          "thread."),
        QT_TRANSLATE_NOOP("Catalog", "Metal-plastic 16 × ½″ F"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins a 16 mm metal-plastic pipe by compression to a ½″ "
                          "female thread."),
        QT_TRANSLATE_NOOP("Catalog", "PEX 16 × ½″ M"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins a 16 mm PEX pipe by a sliding sleeve to a ½″ male "
                          "thread."),
        QT_TRANSLATE_NOOP("Catalog", "PEX 16 × ½″ F"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins a 16 mm PEX pipe by a sliding sleeve to a ½″ female "
                          "thread."),
        QT_TRANSLATE_NOOP("Catalog", "PPR 25 × ½″ M"),
        QT_TRANSLATE_NOOP("Catalog", "Joins a PPR 25 pipe by welding to a ½″ male thread."),
        QT_TRANSLATE_NOOP("Catalog", "PPR 25 × ½″ F"),
        QT_TRANSLATE_NOOP("Catalog", "Joins a PPR 25 pipe by welding to a ½″ female thread."),
        QT_TRANSLATE_NOOP("Catalog", "Metal-plastic 20 × ½″ M"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins a 20 mm metal-plastic pipe by compression to a ½″ male "
                          "thread."),
        QT_TRANSLATE_NOOP("Catalog", "Metal-plastic 20 × ½″ F"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Joins a 20 mm metal-plastic pipe by compression to a ½″ "
                          "female thread."),
        QT_TRANSLATE_NOOP("Catalog", "Flax with paste"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Flax fibre worked into a thread with a sealing paste. Seals "
                          "metal threads and can be adjusted after tightening."),
        QT_TRANSLATE_NOOP("Catalog", "Flax"),
        QT_TRANSLATE_NOOP("Catalog", "Sealing paste"),
        QT_TRANSLATE_NOOP("Catalog", "Sealing thread"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A strong synthetic thread wound onto a thread. Seals without "
                          "paste and can be adjusted after tightening."),
        QT_TRANSLATE_NOOP("Catalog", "PTFE tape"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A thin tape wound onto a thread. Cheap and quick, but easy to "
                          "over-wind, and the joint must not be turned back."),
        QT_TRANSLATE_NOOP("Catalog", "Anaerobic gel"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A gel that sets in a closed thread. It is applied to the "
                          "thread and seals without winding."),
        QT_TRANSLATE_NOOP("Catalog", "Gasket"),
        QT_TRANSLATE_NOOP("Catalog",
                          "A flat ring that seals a loose nut. Used instead of a "
                          "winding."),
        QT_TRANSLATE_NOOP("Catalog", "PPR pipe 20 (welded)"),
        QT_TRANSLATE_NOOP("Catalog", "Polypropylene pipe, 20 mm across. Joined by welding."),
        QT_TRANSLATE_NOOP("Catalog", "Metal-plastic pipe 16 (compression)"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Plastic pipe with an aluminium layer, 16 mm across. Joined by "
                          "a compression fitting."),
        QT_TRANSLATE_NOOP("Catalog", "PEX pipe 16 (axial sleeve)"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Cross-linked polyethylene pipe, 16 mm across. Joined by a "
                          "sleeve pushed along the pipe."),
        QT_TRANSLATE_NOOP("Catalog", "PPR pipe 25 (welded)"),
        QT_TRANSLATE_NOOP("Catalog", "Polypropylene pipe, 25 mm across. Joined by welding."),
        QT_TRANSLATE_NOOP("Catalog", "Metal-plastic pipe 20 (compression)"),
        QT_TRANSLATE_NOOP("Catalog",
                          "Plastic pipe with an aluminium layer, 20 mm across. Joined by "
                          "a compression fitting."),
        QT_TRANSLATE_NOOP("Catalog", "Valves"),
        QT_TRANSLATE_NOOP("Catalog", "shuts off the line"),
        QT_TRANSLATE_NOOP("Catalog", "shuts off, comes apart"),
        QT_TRANSLATE_NOOP("Catalog", "lets water flow one way"),
        QT_TRANSLATE_NOOP("Catalog", "Filter and meter"),
        QT_TRANSLATE_NOOP("Catalog", "catches sand and rust"),
        QT_TRANSLATE_NOOP("Catalog", "counts the water used"),
        QT_TRANSLATE_NOOP("Catalog", "stands in for the meter"),
        QT_TRANSLATE_NOOP("Catalog", "Pressure"),
        QT_TRANSLATE_NOOP("Catalog", "lowers the pressure"),
        QT_TRANSLATE_NOOP("Catalog", "shows the pressure"),
        QT_TRANSLATE_NOOP("Catalog", "softens water hammer"),
        QT_TRANSLATE_NOOP("Catalog", "Tees and manifolds"),
        QT_TRANSLATE_NOOP("Catalog", "adds a side branch"),
        QT_TRANSLATE_NOOP("Catalog", "shares water among lines"),
        QT_TRANSLATE_NOOP("Catalog", "closes the last section"),
        QT_TRANSLATE_NOOP("Catalog", "lets trapped air out"),
        QT_TRANSLATE_NOOP("Catalog", "closes an unused ½″ port"),
        QT_TRANSLATE_NOOP("Catalog", "closes an unused ¼″ port"),
        QT_TRANSLATE_NOOP("Catalog", "Leak protection"),
        QT_TRANSLATE_NOOP("Catalog", "shuts by electric drive"),
        QT_TRANSLATE_NOOP("Catalog", "shuts water on a leak"),
        QT_TRANSLATE_NOOP("Catalog", "feels water on the floor"),
        QT_TRANSLATE_NOOP("Catalog", "More"),
        QT_TRANSLATE_NOOP("Catalog", "cheaper, minds dirt"),
        QT_TRANSLATE_NOOP("Catalog", "flushed with the water on"),
        QT_TRANSLATE_NOOP("Catalog", "counts and sends pulses"),
        QT_TRANSLATE_NOOP("Catalog", "Fixtures"),
        QT_TRANSLATE_NOOP("Catalog", "kitchen sink tap"),
        QT_TRANSLATE_NOOP("Catalog", "basin tap"),
        QT_TRANSLATE_NOOP("Catalog", "bath and shower tap"),
        QT_TRANSLATE_NOOP("Catalog", "toilet flush tank"),
        QT_TRANSLATE_NOOP("Catalog", "washes clothes"),
        QT_TRANSLATE_NOOP("Catalog", "washes dishes"),
        QT_TRANSLATE_NOOP("Catalog", "by the toilet"),
        QT_TRANSLATE_NOOP("Catalog", "shower with its own mixer"),
        // NOLINTEND(bugprone-suspicious-missing-comma)
    };
}
