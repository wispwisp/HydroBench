// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/propertiespanel.h"

#include "app/conditiontext.h"
#include "app/editor.h"
#include "app/language.h"
#include "app/svgpixmap.h"
#include "app/valuerow.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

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

// "1/2" as "½″".
QString threadName(QString thread)
{
    thread.replace(QStringLiteral("1/4"), QStringLiteral("¼"))
            .replace(QStringLiteral("1/2"), QStringLiteral("½"))
            .replace(QStringLiteral("3/4"), QStringLiteral("¾"));
    return thread + QStringLiteral("″");
}

QString endName(const EndSpec &end)
{
    return (end.gender == Gender::Female ? PropertiesPanel::tr("%1 female")
                                         : PropertiesPanel::tr("%1 male"))
            .arg(threadName(end.thread));
}

QString wayName(FittingWay way)
{
    switch (way) {
    case FittingWay::Plain:
        return PropertiesPanel::tr("Plain");
    case FittingWay::Union:
        return PropertiesPanel::tr("With a union");
    case FittingWay::Extension:
        return PropertiesPanel::tr("With an extension");
    }
    return {};
}

QString pipeName(const Catalog &catalog, const QString &id)
{
    const auto it = std::ranges::find(catalog.pipes, id, &PipeType::id);
    return it == catalog.pipes.end() ? id : catalogText(it->name);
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
    m_fixtureInlets = makeLabel("fixtureInlets", this);
    m_pipeTitle = makeLabel("pipeTitle", this);
    m_pipeTitle->setFont(bold);
    m_riserTitle = makeLabel("riserTitle", this);
    m_riserTitle->setFont(bold);
    m_pipeEnds = makeLabel("pipeEnds", this);
    m_pipeFittings = makeLabel("pipeFittings", this);
    m_pipeSystemLabel = new QLabel(this);
    m_pipeSystemLabel->setObjectName(QStringLiteral("pipeSystemLabel"));
    m_pipeSystem = new QComboBox(this);
    m_pipeSystem->setObjectName(QStringLiteral("pipeSystemCombo"));
    m_pipeLengthLabel = new QLabel(this);
    m_pipeLengthLabel->setObjectName(QStringLiteral("pipeLengthLabel"));
    m_pipeLength = new QDoubleSpinBox(this);
    m_pipeLength->setObjectName(QStringLiteral("pipeLengthSpin"));
    m_pipeLength->setRange(MinPipeLength, MaxPipeLength);
    m_pipeLength->setSingleStep(0.1);
    m_pipeLength->setDecimals(1);
    auto *lengthRow = new QHBoxLayout;
    lengthRow->addWidget(m_pipeLengthLabel);
    lengthRow->addWidget(m_pipeLength);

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
    m_service = makeLabel("propertiesService", this);

    m_jointTitle = makeLabel("jointTitle", this);
    m_jointTitle->setFont(bold);
    m_jointFittings = makeLabel("jointFittings", this);
    m_jointNoFit = makeLabel("jointNoFit", this);
    m_jointWayLabel = new QLabel(this);
    m_jointWayLabel->setObjectName(QStringLiteral("jointWayLabel"));
    m_jointWay = new QComboBox(this);
    m_jointWay->setObjectName(QStringLiteral("jointWayCombo"));
    auto *wayRow = new QHBoxLayout;
    wayRow->addWidget(m_jointWayLabel);
    wayRow->addWidget(m_jointWay, 1);
    m_jointSealsLabel = makeLabel("jointSealsLabel", this);
    m_sealLayout = new QVBoxLayout;

    auto *layout = new QVBoxLayout(this);
    for (QLabel *label : { m_picture, m_name, m_designation, m_rating, m_scale, m_direction })
        layout->addWidget(label);
    layout->addLayout(setPointRow);
    layout->addWidget(m_service);
    for (QLabel *label : { m_jointTitle, m_jointFittings, m_jointNoFit })
        layout->addWidget(label);
    layout->addLayout(wayRow);
    layout->addWidget(m_jointSealsLabel);
    layout->addLayout(m_sealLayout);
    layout->addWidget(m_fixtureInlets);
    layout->addWidget(m_pipeTitle);
    layout->addWidget(m_pipeEnds);
    layout->addWidget(m_pipeSystemLabel);
    layout->addWidget(m_pipeSystem);
    layout->addLayout(lengthRow);
    layout->addWidget(m_pipeFittings);
    layout->addWidget(m_riserTitle);
    m_engineeringHeading = makeLabel("engineeringHeading", this);
    m_engineeringHeading->setFont(bold);
    layout->addWidget(m_engineeringHeading);
    // Up to the pressure test's values, the enum's last.
    for (int i = 0; i < static_cast<int>(EngineeringValue::TestPressure); ++i) {
        auto *row = new ValueRow(static_cast<EngineeringValue>(i), this);
        layout->addWidget(row);
        connect(row, &ValueRow::committed, this, [this, row] { commitValue(row); });
        m_valueRows << row;
    }
    layout->addWidget(m_empty);
    layout->addStretch();

    // An unchanged or refused value puts the spin box back to the model's.
    connect(m_setPoint, &QDoubleSpinBox::editingFinished, this, &PropertiesPanel::commitSetPoint);
    // Only a choice the user makes is an edit; a refused one puts the combo back to the model's.
    connect(m_jointWay, &QComboBox::activated, this, [this](int index) {
        m_editor.setJointWay(m_jointKey,
                             static_cast<FittingWay>(m_jointWay->itemData(index).toInt()));
        refresh();
    });
    // The same for a pipe's length and system.
    connect(m_pipeLength, &QDoubleSpinBox::editingFinished, this,
            &PropertiesPanel::commitPipeLength);
    connect(m_pipeSystem, &QComboBox::activated, this, [this](int index) {
        m_editor.setPipeSystem(m_pipeId, m_pipeSystem->itemData(index).toString());
        refresh();
    });
    connect(&m_project, &Project::changed, this, &PropertiesPanel::refresh);
    showPart(QString());
}

void PropertiesPanel::showPart(const QString &id)
{
    m_id = id;
    m_jointKey.clear();
    m_pipeId.clear();
    m_riserId.clear();
    refresh();
}

void PropertiesPanel::commitSetPoint()
{
    if (!m_id.isEmpty())
        m_editor.setSetPoint(m_id, m_setPoint->value());
    refresh();
}

void PropertiesPanel::commitPipeLength()
{
    if (!m_pipeId.isEmpty())
        m_editor.setPipeLength(m_pipeId, m_pipeLength->value());
    refresh();
}

void PropertiesPanel::commitValue(ValueRow *row)
{
    m_editor.setValue(m_valuesObject, row->value(), row->typed());
    refresh();
}

void PropertiesPanel::sendTypedValues()
{
    // Read before anything is sent: sending one value fills every field again from the model.
    EngineeringValues typed;
    for (ValueRow *row : std::as_const(m_valueRows)) {
        if (row->isVisibleTo(this))
            typed[row->value()] = row->typed();
    }
    if (m_setPoint->isVisibleTo(this)) {
        m_setPoint->interpretText();
        commitSetPoint();
    }
    if (m_pipeLength->isVisibleTo(this)) {
        m_pipeLength->interpretText();
        commitPipeLength();
    }
    for (const auto &[value, x] : typed.asKeyValueRange())
        m_editor.setValue(m_valuesObject, value, x);
    refresh();
}

void PropertiesPanel::setEngineeringDetails(bool shown)
{
    sendTypedValues();
    m_engineeringDetails = shown;
    refresh();
}

void PropertiesPanel::showPipe(const QString &id)
{
    m_pipeId = id;
    m_id.clear();
    m_jointKey.clear();
    m_riserId.clear();
    refresh();
}

void PropertiesPanel::showRiser(const QString &id)
{
    m_riserId = id;
    m_id.clear();
    m_jointKey.clear();
    m_pipeId.clear();
    refresh();
}

void PropertiesPanel::showJoint(const QString &key)
{
    m_jointKey = key;
    m_id.clear();
    m_pipeId.clear();
    m_riserId.clear();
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
    refreshPart();
    refreshFixture();
    refreshJoint();
    refreshPipe();
    refreshRiser();
    refreshValues();
    m_empty->setText(
            m_engineeringDetails
                    ? tr("Select a part, a joint, a pipe or a riser to see its properties.")
                    : tr("Select a part or a joint to see its properties."));
    m_empty->setVisible(m_id.isEmpty() && m_jointKey.isEmpty() && m_pipeId.isEmpty()
                        && m_riserId.isEmpty());
    // Showing a widget lays the panel out at once, with the texts it had then, while hiding one or
    // changing a text lays it out only later. Lay it out now, so that no row is cut off or sits
    // below hidden ones until then.
    layout()->activate();
}

void PropertiesPanel::refreshPart()
{
    const PlacedPart *part = m_project.part(m_id);
    const PartType *type = part ? m_project.catalog().part(part->type) : nullptr;
    const bool isFixture = m_project.fixture(m_id) != nullptr;
    if (!type && !isFixture)
        m_id.clear();

    // Each widget is shown or hidden once: hiding the focused spin box and showing it again would
    // finish its edit a second time.
    for (QWidget *widget : std::initializer_list<QWidget *>{ m_picture, m_name })
        widget->setVisible(type || isFixture);
    m_designation->setVisible(type);
    m_rating->setVisible(type && type->ratedPressure && !m_engineeringDetails); // a row then
    m_scale->setVisible(type && type->scale);
    m_direction->setVisible(type && type->directional);
    m_setPointLabel->setVisible(type && type->setPoint);
    m_setPoint->setVisible(type && type->setPoint);
    m_service->setVisible(type && type->mount == Mount::Line);
    if (!type)
        return;

    m_picture->setPixmap(
            svgPixmap(partPicturePath(type->picture), kPictureHeight, devicePixelRatioF()));
    m_name->setText(catalogText(type->name));
    m_designation->setText(m_project.designation(m_id));

    if (type->ratedPressure)
        m_rating->setText(tr("Rated pressure: %1 bar")
                                  .arg(languageLocale(currentLanguage())
                                               .toString(m_project.value(
                                                       m_id, EngineeringValue::RatedPressure))));
    if (type->scale)
        m_scale->setText(tr("Scale: 0–%1 bar").arg(*type->scale));
    if (type->directional)
        m_direction->setText(part->flipped ? tr("Against the flow") : tr("With the flow"));
    if (type->setPoint) {
        m_setPointLabel->setText(tr("Set point"));
        m_setPoint->setSuffix(tr(" bar"));
        m_setPoint->setValue(part->setPoint);
    }
    if (type->mount == Mount::Line)
        m_service->setText(m_project.canComeOutForService(m_id)
                                   ? tr("Comes out for service: yes")
                                   : tr("Comes out for service: no. It is screwed in between two "
                                        "threads with no union beside it."));
}

void PropertiesPanel::refreshFixture()
{
    const PlacedFixture *placed = m_project.fixture(m_id);
    const FixtureType *type = placed ? m_project.catalog().fixture(placed->type) : nullptr;
    m_fixtureInlets->setVisible(type);
    if (!type)
        return;

    m_picture->setPixmap(
            svgPixmap(fixturePicturePath(type->picture), kPictureHeight, devicePixelRatioF()));
    m_name->setText(fixtureName(m_project, m_id));
    QStringList lines;
    for (const PortSpec &port : type->ports) {
        const QString line = port.name == u"hot" ? tr("Hot: %1") : tr("Cold: %1");
        const Pipe *pipe = m_project.pipeOn({ m_id, port.name });
        lines << line.arg(pipe ? tr("%1, %2, %3 m")
                                          .arg(outletName(pipe->outlet),
                                               pipeName(m_project.catalog(), pipe->system),
                                               QString::number(pipe->length, 'f', 1))
                               : tr("no pipe"));
    }
    m_fixtureInlets->setText(lines.join(u'\n'));
}

void PropertiesPanel::refreshPipe()
{
    const Pipe *pipe = m_project.pipe(m_pipeId);
    if (!pipe)
        m_pipeId.clear();
    for (QWidget *widget :
         std::initializer_list<QWidget *>{ m_pipeTitle, m_pipeEnds, m_pipeSystemLabel, m_pipeSystem,
                                           m_pipeLengthLabel, m_pipeLength, m_pipeFittings })
        widget->setVisible(pipe);
    if (!pipe)
        return;

    m_pipeTitle->setText(tr("Pipe"));
    const QString inlet = fixtureName(m_project, pipe->inlet.id);
    m_pipeEnds->setText(QStringLiteral("%1 → %2").arg(
            outletName(pipe->outlet),
            pipe->inlet.port == u"hot" ? tr("%1, hot").arg(inlet) : tr("%1, cold").arg(inlet)));
    m_pipeSystemLabel->setText(tr("System"));
    m_pipeSystem->clear();
    for (const PipeType &type : m_project.catalog().pipes)
        m_pipeSystem->addItem(catalogText(type.name), type.id);
    m_pipeSystem->setCurrentIndex(m_pipeSystem->findData(pipe->system));
    m_pipeSystem->setToolTip(m_pipeSystem->currentText());
    m_pipeLengthLabel->setText(tr("Length"));
    m_pipeLength->setSuffix(tr(" m"));
    m_pipeLength->setValue(pipe->length);
    const QStringList ends = m_project.pipeEndFittings(m_pipeId);
    if (ends.size() == 2)
        m_pipeFittings->setText(tr("End fittings: %1, %2")
                                        .arg(fittingName(m_project.catalog(), ends[0]),
                                             fittingName(m_project.catalog(), ends[1])));
}

void PropertiesPanel::refreshRiser()
{
    m_riserTitle->setVisible(!m_riserId.isEmpty());
    m_riserTitle->setText(m_riserId == riserId(Line::Cold) ? tr("Cold riser") : tr("Hot riser"));
}

void PropertiesPanel::refreshValues()
{
    // Hiding the focused field finishes its edit. So first the rows turn to the new object and take
    // its numbers, and only then is each shown or hidden, once: a number typed for the last object
    // is gone by then, or is for a value the new one doesn't have, which the editor refuses.
    m_valuesObject = m_engineeringDetails
            ? m_id + m_jointKey + m_pipeId + m_riserId // at most one is set
            : QString();
    const QList<EngineeringValue> values = m_project.valuesOf(m_valuesObject);
    for (ValueRow *row : std::as_const(m_valueRows)) {
        if (values.contains(row->value()))
            row->showValue(m_project.value(m_valuesObject, row->value()),
                           m_project.defaultValue(m_valuesObject, row->value()));
    }
    m_engineeringHeading->setText(tr("Engineering"));
    m_engineeringHeading->setVisible(!values.isEmpty());
    for (ValueRow *row : std::as_const(m_valueRows))
        row->setVisible(values.contains(row->value()));
}

void PropertiesPanel::refreshJoint()
{
    const std::optional<Joint> joint = m_project.joint(m_jointKey);
    if (!joint)
        m_jointKey.clear();
    const bool fits = joint && joint->fits;
    const qsizetype seals = fits ? joint->seals.size() : 0;
    while (m_sealRows.size() < seals)
        addSealRow();

    m_jointTitle->setVisible(joint.has_value());
    m_jointNoFit->setVisible(joint && !fits);
    for (QWidget *widget : std::initializer_list<QWidget *>{ m_jointFittings, m_jointWayLabel,
                                                             m_jointWay, m_jointSealsLabel })
        widget->setVisible(fits);
    for (qsizetype i = 0; i < m_sealRows.size(); ++i) {
        m_sealRows[i].label->setVisible(i < seals);
        m_sealRows[i].combo->setVisible(i < seals);
    }
    if (!joint)
        return;

    m_jointTitle->setText(tr("Joint %1 – %2").arg(sideName(joint->a), sideName(joint->b)));
    if (!fits) {
        m_jointNoFit->setText(tr("No fitting joins these threads: %1 and %2.")
                                      .arg(endName(joint->endA), endName(joint->endB)));
        return;
    }

    QStringList fittings;
    for (const LinkedFitting &fitting : joint->fittings)
        fittings << fittingName(m_project.catalog(), fitting.fitting);
    // The items a seal sits between: side a, the fittings, side b.
    const QStringList items
            = QStringList{ sideName(joint->a) } + fittings + QStringList{ sideName(joint->b) };
    m_jointFittings->setText(fittings.isEmpty()
                                     ? tr("Screwed together directly.")
                                     : tr("Fittings: %1").arg(fittings.join(QStringLiteral(", "))));

    m_jointWayLabel->setText(tr("Fitting"));
    m_jointWay->clear();
    for (FittingWay way : joint->ways)
        m_jointWay->addItem(wayName(way), static_cast<int>(way));
    m_jointWay->setCurrentIndex(m_jointWay->findData(static_cast<int>(joint->way)));

    m_jointSealsLabel->setText(tr("Seals"));
    for (qsizetype i = 0; i < seals; ++i) {
        const Seal &seal = joint->seals[i];
        const QString &before = items[seal.after];
        const QString &after = items[seal.after + 1];
        m_sealRows[i].label->setText(seal.kind == SealKind::Nut
                                             ? tr("%1 – %2, nut").arg(before, after)
                                             : tr("%1 – %2").arg(before, after));
        QComboBox *combo = m_sealRows[i].combo;
        combo->clear();
        for (const SealingType &sealing : m_project.catalog().sealings) {
            combo->addItem(catalogText(sealing.name), sealing.id);
            combo->setItemData(combo->count() - 1, catalogText(sealing.description),
                               Qt::ToolTipRole);
        }
        combo->setCurrentIndex(combo->findData(seal.sealing));
    }
}

void PropertiesPanel::addSealRow()
{
    const int seal = static_cast<int>(m_sealRows.size());
    SealRow row;
    row.label = new QLabel(this);
    row.label->setObjectName(QStringLiteral("sealLabel_%1").arg(seal));
    row.label->setWordWrap(true);
    row.combo = new QComboBox(this);
    row.combo->setObjectName(QStringLiteral("sealCombo_%1").arg(seal));
    m_sealLayout->addWidget(row.label);
    m_sealLayout->addWidget(row.combo);
    // Tab goes down the panel, though the engineering rows below were made before.
    setTabOrder(m_sealRows.isEmpty() ? m_jointWay : m_sealRows.last().combo, row.combo);
    connect(row.combo, &QComboBox::activated, this, [this, seal, combo = row.combo](int index) {
        m_editor.setSealing(m_jointKey, seal, combo->itemData(index).toString());
        refresh();
    });
    m_sealRows << row;
}

QString PropertiesPanel::outletName(const PortRef &outlet) const
{
    return tr("%1 outlet %2")
            .arg(m_project.designation(outlet.id),
                 outlet.port.mid(QStringLiteral("outlet-").size()));
}

QString PropertiesPanel::sideName(const QString &id) const
{
    if (id == riserId(Line::Cold))
        return tr("cold riser");
    if (id == riserId(Line::Hot))
        return tr("hot riser");
    return m_project.designation(id);
}
