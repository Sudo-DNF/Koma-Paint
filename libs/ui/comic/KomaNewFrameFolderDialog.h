/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMANEWFRAMEFOLDERDIALOG_H
#define KOMANEWFRAMEFOLDERDIALOG_H

#include <QDialog>

#include "KomaFrameFolder.h"

class QDoubleSpinBox;
class QSpinBox;
class KisColorButton;

/**
 * Asks for the border of a new frame border folder whose panel fills the
 * canvas inside a margin. Values are in image pixels and remembered.
 */
class KomaNewFrameFolderDialog : public QDialog
{
    Q_OBJECT
public:
    explicit KomaNewFrameFolderDialog(qreal xResolution, QWidget *parent = nullptr);

    /// The border style, in document units.
    KomaFrameFolder::Style style() const;
    /// The margin between the canvas edge and the panel, in pixels.
    int margin() const;

    /// Remembers the entered values for next time.
    void saveSettings() const;

private:
    qreal m_xResolution;
    QDoubleSpinBox *m_width;
    KisColorButton *m_color;
    QSpinBox *m_margin;
};

#endif // KOMANEWFRAMEFOLDERDIALOG_H
