/*
 * SPDX-FileCopyrightText: 2026 Koma Paint contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KOMAFONTREGISTRYBENCHMARK_H
#define KOMAFONTREGISTRYBENCHMARK_H

#include <QObject>

/**
 * Times loading the system fonts into the font registry, which happens
 * on every start. Set KOMA_FONT_DUMP to a file path to also write out
 * every font family found, to compare two builds.
 */
class KomaFontRegistryBenchmark : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void benchmarkLoadFonts();
};

#endif
