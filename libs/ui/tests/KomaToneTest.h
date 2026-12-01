/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMATONETEST_H
#define KOMATONETEST_H

#include <simpletest.h>

class KomaToneTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void testDensitySetsCoverage();
    void testSettingsRoundTrip();
    void testToneFollowsSelection();
    void testChangeWithUndo();
    void testEffectTurnsGreyIntoDots();
    void testToneSurvivesSaveAndReload();
};

#endif
