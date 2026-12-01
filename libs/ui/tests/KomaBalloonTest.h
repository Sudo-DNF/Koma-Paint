/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMABALLOONTEST_H
#define KOMABALLOONTEST_H

#include <simpletest.h>

class KomaBalloonTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void testTailJoinsBalloon();
    void testFreehandIsClosed();
    void testBalloonLayerIsMadeOnce();
    void testTailReshapesBalloonWithUndo();
    void testCloudAndSpikyOutlines();
    void testThoughtTailBubbles();
};

#endif
