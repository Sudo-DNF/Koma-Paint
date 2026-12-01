/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaToneDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <kis_color_button.h>

KomaToneDialog::KomaToneDialog(Mode mode, const KomaTone::Settings &settings, QWidget *parent)
    : QDialog(parent)
    , m_mode(mode)
    , m_frequency(new QDoubleSpinBox(this))
    , m_shape(new QComboBox(this))
    , m_angle(new QDoubleSpinBox(this))
    , m_color(new KisColorButton(this))
{
    switch (mode) {
    case Mode::NewLayer:
        setWindowTitle(i18nc("@title:window", "New Tone Layer"));
        break;
    case Mode::EditLayer:
        setWindowTitle(i18nc("@title:window", "Tone"));
        break;
    case Mode::Effect:
        setWindowTitle(i18nc("@title:window", "Tone Effect"));
        break;
    }

    QFormLayout *form = new QFormLayout();
    if (mode == Mode::Effect) {
        m_enabled = new QCheckBox(i18n("Show this layer as tones"), this);
        m_enabled->setChecked(true);
        m_enabled->setToolTip(i18n("Shows the layer as screentone dots, denser where it is darker."));
        form->addRow(m_enabled);
    }

    m_frequency->setRange(5.0, 300.0);
    m_frequency->setDecimals(1);
    m_frequency->setSuffix(i18nc("Lines per inch unit suffix", " lpi"));
    m_frequency->setValue(settings.frequency);
    m_frequency->setToolTip(i18n("Lines of dots per inch. More lines make smaller dots."));
    form->addRow(i18n("Frequency:"), m_frequency);

    if (mode != Mode::Effect) {
        m_density = new QSpinBox(this);
        m_density->setRange(0, 100);
        m_density->setSuffix(i18nc("Percent unit suffix", " %"));
        m_density->setValue(qRound(settings.density * 100));
        m_density->setToolTip(i18n("How much of the tone area the dots cover."));
        form->addRow(i18n("Density:"), m_density);
    }

    m_shape->addItems(KomaTone::shapeNames());
    m_shape->setCurrentIndex(int(settings.shape));
    form->addRow(i18n("Dot shape:"), m_shape);

    m_angle->setRange(-180.0, 180.0);
    m_angle->setDecimals(1);
    m_angle->setSuffix(i18nc("Degrees unit suffix", "°"));
    m_angle->setValue(settings.angle);
    form->addRow(i18n("Angle:"), m_angle);

    m_color->setColor(KoColor(settings.color, KoColorSpaceRegistry::instance()->rgb8()));
    form->addRow(i18n("Color:"), m_color);

    if (m_enabled) {
        for (QWidget *field : QList<QWidget*>{m_frequency, m_shape, m_angle, m_color}) {
            connect(m_enabled, &QCheckBox::toggled, field, &QWidget::setEnabled);
        }
    }

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    if (mode == Mode::NewLayer) {
        QLabel *hint = new QLabel(i18n("Paint on the tone layer to add tone, and erase to take it away."), this);
        hint->setWordWrap(true);
        layout->addWidget(hint);
    }
    layout->addWidget(buttons);
}

KomaTone::Settings KomaToneDialog::settings() const
{
    KomaTone::Settings s;
    s.frequency = m_frequency->value();
    if (m_density) {
        s.density = m_density->value() / 100.0;
    }
    s.shape = KomaTone::Shape(m_shape->currentIndex());
    s.angle = m_angle->value();
    s.color = m_color->color().toQColor();
    return s;
}

bool KomaToneDialog::effectEnabled() const
{
    return m_enabled && m_enabled->isChecked();
}

void KomaToneDialog::setEffectEnabled(bool enabled)
{
    if (m_enabled) {
        m_enabled->setChecked(enabled);
        for (QWidget *field : QList<QWidget*>{m_frequency, m_shape, m_angle, m_color}) {
            field->setEnabled(enabled);
        }
    }
}
