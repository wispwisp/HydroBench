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
                          "Fills with cold water through its hose and heats it itself. It takes a "
                          "cold pipe."),
        // NOLINTEND(bugprone-suspicious-missing-comma)
    };
}
