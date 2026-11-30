/*
 *  SPDX-FileCopyrightText: 2026 Koma Paint contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMASUBTOOLGROUPPINSTEST_H
#define KOMASUBTOOLGROUPPINSTEST_H

#include <QTemporaryDir>

#include <simpletest.h>

class KomaSubToolGroupPinsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void init();
    void testPinning();
    void testMoving();
    void testCurrentGroup();
    void testLastPresets();
    void testPersistence();

private:
    QString configPath() const;

    QTemporaryDir m_dir;
    int m_round {0};
};

#endif // KOMASUBTOOLGROUPPINSTEST_H
