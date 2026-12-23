// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QLabel;
class QPushButton;

// The Tutorial dock's contents: the page, its title and text, what to do next, and the buttons.
class TutorialPanel : public QWidget
{
    Q_OBJECT
public:
    explicit TutorialPanel(QWidget *parent = nullptr);
    // step is 0-based, count the page number of the ending ahead; an ending page shows Save… and
    // Finish, and its Next reads "See what can go wrong"; the last page has no Next
    void setStep(int step, int count, const QString &title, const QString &text,
                 const QString &instruction, bool ending, bool last);
    [[nodiscard]] QPushButton *nextButton() const;
    [[nodiscard]] QPushButton *finishButton() const;
    [[nodiscard]] QPushButton *saveButton() const;
    [[nodiscard]] QPushButton *partsListButton() const;
    void showPartsListButton(bool shown);

signals:
    void backClicked();
    void nextClicked();
    void finishClicked();
    void saveClicked();
    void partsListClicked();
    void skipClicked();

private:
    QLabel *m_step;
    QLabel *m_title;
    QLabel *m_text;
    QLabel *m_instruction;
    QPushButton *m_partsList;
    QPushButton *m_back;
    QPushButton *m_next;
    QPushButton *m_save;
    QPushButton *m_finish;
    QPushButton *m_skip;
};
