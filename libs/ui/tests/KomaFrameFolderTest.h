/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAFRAMEFOLDERTEST_H
#define KOMAFRAMEFOLDERTEST_H

#include <simpletest.h>

class KomaFrameFolderTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void testShapeLayerReportsShapeChanges();
    void testClipOutlineCoversBorder();
    void testFolderClipsToPanel();
    void testClipFollowsBorderAfterReload();
    void testSplitPanelLeavesGutter();
    void testDivideKeepsFolder();
    void testDivideDuplicatesFolder();
    void testDivideMakesEmptyFolder();
    void testDivideNamesEachNewFolder();
    void testDivideLeavesLockedFrames();
};

#endif
