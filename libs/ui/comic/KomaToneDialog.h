/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMATONEDIALOG_H
#define KOMATONEDIALOG_H

#include <QDialog>

#include "KomaTone.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class KisColorButton;

/**
 * Asks for screentone settings: for a new tone layer, to change a tone
 * layer, or for a layer's Tone effect, which has no density of its own
 * (the layer's greys give it) and can be turned off.
 */
class KRITAUI_EXPORT KomaToneDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Mode {
        NewLayer,
        EditLayer,
        Effect,
    };

    KomaToneDialog(Mode mode, const KomaTone::Settings &settings, QWidget *parent = nullptr);

    KomaTone::Settings settings() const;
    /// Effect mode: whether the layer should show as tones.
    bool effectEnabled() const;
    void setEffectEnabled(bool enabled);

private:
    Mode m_mode;
    QCheckBox *m_enabled {nullptr};
    QDoubleSpinBox *m_frequency;
    QSpinBox *m_density {nullptr};
    QComboBox *m_shape;
    QDoubleSpinBox *m_angle;
    KisColorButton *m_color;
};

#endif // KOMATONEDIALOG_H
