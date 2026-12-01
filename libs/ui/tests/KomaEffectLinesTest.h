/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAEFFECTLINESTEST_H
#define KOMAEFFECTLINESTEST_H

#include <simpletest.h>

class KomaEffectLinesTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void testFocusLinesLeaveTheCentreClear();
    void testSameSeedDrawsSameLines();
    void testSpeedLinesRunAlongTheAngle();
    void testGroupingLeavesGaps();
    void testSettingsRoundTrip();
    void testLayerIsAddedAndChangedWithUndo();
    void testLayerGoesInsideFrameUnderBorder();
    void testLayerSurvivesSaveAndReload();
    void testSettingsFollowImageTransforms();
    void testTransformedSettings();
    void testFlashBurstsOutwards();
    void testOutlinedFlashIsOneBurst();
};

#endif
