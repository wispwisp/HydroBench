// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class Project;
class Tutorial;
struct Catalog;
struct Refusal;
struct TutorialAction;

// What the editor is set to, as far as an instruction depends on it.
struct EditorState
{
    bool pipeTool = false;
    bool pipeStarted = false; // a pipe in progress starts at the outlet the next pipe runs from
    bool pumpPick = false;
    QString selectedJoint; // its key; "" if none
};

// A page's title, text or result, translated in context "Tutorial".
QString tutorialText(const QString &source);
// What to do next, naming parts by the designations the board shows, e.g. "Open BV1: click its
// handle."
QString instructionText(const Tutorial &tutorial, const Project &project,
                        const TutorialAction &action, const EditorState &state);
// A done page's instruction: Next, or Finish (and Save) on an ending page.
QString doneText(bool ending, bool last);
// What the status bar says when the gate refuses; instruction: what the panel says now.
QString refusalText(const Refusal &refusal, const QString &instruction, const Catalog &catalog);
