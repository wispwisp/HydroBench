// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/propertiespanel.h"

#include "app/editor.h"
#include "app/svgpixmap.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace {
constexpr int kPictureHeight = 64;

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

QLabel *makeLabel(const char *objectName, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QLatin1String(objectName));
    label->setWordWrap(true);
    return label;
}
} // namespace

PropertiesPanel::PropertiesPanel(Project &project, Editor &editor, QWidget *parent)
    : QWidget(parent)
    , m_project(project)
    , m_editor(editor)
{
    setObjectName(QStringLiteral("propertiesPanel"));
    m_picture = makeLabel("propertiesPicture", this);
    m_picture->setAlignment(Qt::AlignCenter);
    m_name = makeLabel("propertiesName", this);
    QFont bold = m_name->font();
    bold.setBold(true);
    m_name->setFont(bold);
    m_designation = makeLabel("propertiesDesignation", this);
    m_rating = makeLabel("propertiesRating", this);
    m_scale = makeLabel("propertiesScale", this);
    m_direction = makeLabel("propertiesDirection", this);
    m_empty = makeLabel("propertiesEmpty", this);

    m_setPointLabel = new QLabel(this);
    m_setPointLabel->setObjectName(QStringLiteral("propertiesSetPointLabel"));
    m_setPoint = new QDoubleSpinBox(this);
    m_setPoint->setObjectName(QStringLiteral("setPointSpin"));
    m_setPoint->setRange(MinSetPoint, MaxSetPoint);
    m_setPoint->setSingleStep(0.1);
    m_setPoint->setDecimals(1);
    auto *setPointRow = new QHBoxLayout;
    setPointRow->addWidget(m_setPointLabel);
    setPointRow->addWidget(m_setPoint);

    auto *layout = new QVBoxLayout(this);
    for (QLabel *label : { m_picture, m_name, m_designation, m_rating, m_scale, m_direction })
        layout->addWidget(label);
    layout->addLayout(setPointRow);
    layout->addWidget(m_empty);
    layout->addStretch();

    // An unchanged or refused value puts the spin box back to the model's.
    connect(m_setPoint, &QDoubleSpinBox::editingFinished, this, [this] {
        if (!m_id.isEmpty())
            m_editor.setSetPoint(m_id, m_setPoint->value());
        refresh();
    });
    connect(&m_project, &Project::changed, this, &PropertiesPanel::refresh);
    showPart(QString());
}

void PropertiesPanel::showPart(const QString &id)
{
    m_id = id;
    refresh();
}

void PropertiesPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        refresh();
    QWidget::changeEvent(event);
}

void PropertiesPanel::refresh()
{
    const PlacedPart *part = m_project.part(m_id);
    const PartType *type = part ? m_project.catalog().part(part->type) : nullptr;
    if (!type)
        m_id.clear();

    m_empty->setText(tr("Select a part to see its properties."));
    m_empty->setVisible(!type);
    // Each widget is shown or hidden once: hiding the focused spin box and showing it again would
    // finish its edit a second time.
    for (QWidget *widget : std::initializer_list<QWidget *>{ m_picture, m_name, m_designation })
        widget->setVisible(type);
    m_rating->setVisible(type && type->ratedPressure);
    m_scale->setVisible(type && type->scale);
    m_direction->setVisible(type && type->directional);
    m_setPointLabel->setVisible(type && type->setPoint);
    m_setPoint->setVisible(type && type->setPoint);
    if (!type)
        return;

    m_picture->setPixmap(
            svgPixmap(partPicturePath(type->picture), kPictureHeight, devicePixelRatioF()));
    m_name->setText(catalogText(type->name));
    m_designation->setText(m_project.designation(m_id));

    if (type->ratedPressure)
        m_rating->setText(tr("Rated pressure: %1 bar").arg(*type->ratedPressure));
    if (type->scale)
        m_scale->setText(tr("Scale: 0–%1 bar").arg(*type->scale));
    if (type->directional)
        m_direction->setText(part->flipped ? tr("Against the flow") : tr("With the flow"));
    if (type->setPoint) {
        m_setPointLabel->setText(tr("Set point"));
        m_setPoint->setSuffix(tr(" bar"));
        m_setPoint->setValue(part->setPoint);
    }
}
