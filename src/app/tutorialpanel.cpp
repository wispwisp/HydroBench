// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tutorialpanel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {
QLabel *namedLabel(const char *name, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QString::fromLatin1(name));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QPushButton *namedButton(const char *name, QWidget *parent)
{
    auto *button = new QPushButton(parent);
    button->setObjectName(QString::fromLatin1(name));
    return button;
}
} // namespace

TutorialPanel::TutorialPanel(QWidget *parent)
    : QWidget(parent)
    , m_step(namedLabel("tutorialStepLabel", this))
    , m_title(namedLabel("tutorialTitleLabel", this))
    , m_text(namedLabel("tutorialTextLabel", this))
    , m_instruction(namedLabel("tutorialInstructionLabel", this))
    , m_partsList(namedButton("tutorialPartsListButton", this))
    , m_back(namedButton("tutorialBackButton", this))
    , m_next(namedButton("tutorialNextButton", this))
    , m_save(namedButton("tutorialSaveButton", this))
    , m_finish(namedButton("tutorialFinishButton", this))
    , m_skip(namedButton("tutorialSkipButton", this))
{
    setObjectName(QStringLiteral("tutorialPanel"));
    QFont titleFont = m_title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.2);
    m_title->setFont(titleFont);
    QFont bold = m_instruction->font();
    bold.setBold(true);
    m_instruction->setFont(bold);
    m_skip->setFlat(true);
    m_partsList->hide();
    m_save->hide();
    m_finish->hide();

    // The texts scroll when the dock is too short for them; what to do now and the buttons stay
    // in view.
    auto *texts = new QWidget;
    auto *textLayout = new QVBoxLayout(texts);
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->addWidget(m_step);
    textLayout->addWidget(m_title);
    textLayout->addWidget(m_text);
    textLayout->addStretch();
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setWidget(texts);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(scroll, 1);
    layout->addSpacing(layout->spacing());
    layout->addWidget(m_instruction);
    layout->addWidget(m_partsList);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_back);
    buttons->addWidget(m_next, 1);
    layout->addLayout(buttons);
    auto *ending = new QHBoxLayout;
    ending->addWidget(m_save);
    ending->addWidget(m_finish, 1);
    layout->addLayout(ending);
    layout->addWidget(m_skip, 0, Qt::AlignLeft);

    connect(m_back, &QPushButton::clicked, this, &TutorialPanel::backClicked);
    connect(m_next, &QPushButton::clicked, this, &TutorialPanel::nextClicked);
    connect(m_save, &QPushButton::clicked, this, &TutorialPanel::saveClicked);
    connect(m_finish, &QPushButton::clicked, this, &TutorialPanel::finishClicked);
    connect(m_partsList, &QPushButton::clicked, this, &TutorialPanel::partsListClicked);
    connect(m_skip, &QPushButton::clicked, this, &TutorialPanel::skipClicked);
}

void TutorialPanel::setStep(int step, int count, const QString &title, const QString &text,
                            const QString &instruction, bool ending, bool last)
{
    m_step->setText(tr("Page %1 of %2").arg(step + 1).arg(count));
    m_title->setText(title);
    m_text->setText(text);
    m_instruction->setText(instruction);
    m_back->setText(tr("Back"));
    m_back->setEnabled(step > 0);
    m_next->setText(ending ? tr("See what can go wrong") : tr("Next"));
    m_next->setVisible(!last);
    m_partsList->setText(tr("Parts list"));
    m_save->setText(tr("Save…"));
    m_save->setVisible(ending);
    m_finish->setText(tr("Finish"));
    m_finish->setVisible(ending);
    m_skip->setText(tr("Skip tutorial"));
}

QPushButton *TutorialPanel::nextButton() const
{
    return m_next;
}

QPushButton *TutorialPanel::finishButton() const
{
    return m_finish;
}

QPushButton *TutorialPanel::saveButton() const
{
    return m_save;
}

QPushButton *TutorialPanel::partsListButton() const
{
    return m_partsList;
}

void TutorialPanel::showPartsListButton(bool shown)
{
    m_partsList->setVisible(shown);
}
