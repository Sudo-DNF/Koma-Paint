/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KomaNewFrameFolderDialog.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

#include <KConfigGroup>
#include <KSharedConfig>
#include <klocalizedstring.h>

#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <kis_color_button.h>

namespace
{
const char configGroup[] = "KomaFrameTools";
}

KomaNewFrameFolderDialog::KomaNewFrameFolderDialog(qreal xResolution, QWidget *parent)
    : QDialog(parent)
    , m_xResolution(xResolution > 0 ? xResolution : 1.0)
    , m_width(new QDoubleSpinBox(this))
    , m_color(new KisColorButton(this))
    , m_margin(new QSpinBox(this))
{
    setWindowTitle(i18nc("@title:window", "New Frame Border Folder"));
    const KomaFrameFolder::Style style = KomaFrameFolder::Style::fromConfig();

    m_width->setRange(0.0, 500.0);
    m_width->setDecimals(1);
    m_width->setSuffix(i18nc("Pixels unit suffix", " px"));
    m_width->setValue(style.lineWidth * m_xResolution);
    m_width->setToolTip(i18n("Width of the frame border line. 0 draws no line."));

    m_color->setColor(KoColor(style.color, KoColorSpaceRegistry::instance()->rgb8()));

    m_margin->setRange(0, 100000);
    m_margin->setSuffix(i18nc("Pixels unit suffix", " px"));
    m_margin->setValue(KSharedConfig::openConfig()->group(configGroup).readEntry("FolderMargin", 120));
    m_margin->setToolTip(i18n("Distance between the canvas edge and the frame."));

    QFormLayout *form = new QFormLayout();
    form->addRow(i18n("Line width:"), m_width);
    form->addRow(i18n("Line color:"), m_color);
    form->addRow(i18n("Margin:"), m_margin);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

KomaFrameFolder::Style KomaNewFrameFolderDialog::style() const
{
    KomaFrameFolder::Style style;
    style.lineWidth = m_width->value() / m_xResolution;
    style.color = m_color->color().toQColor();
    return style;
}

int KomaNewFrameFolderDialog::margin() const
{
    return m_margin->value();
}

void KomaNewFrameFolderDialog::saveSettings() const
{
    style().saveToConfig();
    KSharedConfig::openConfig()->group(configGroup).writeEntry("FolderMargin", margin());
}
